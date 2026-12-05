#pragma once
// CORE-026 - Independent, fail-closed reference model of the coordination
// contract in core_026_contract.hpp.
//
// This is not CORE-025 and not production code. It is a second, independent
// reading of the contract written only to give the tests a subject and to prove
// the checks are not vacuous: Faults deliberately breaks one rule at a time and
// the test runner requires every mutant to be caught.
//
// Default state trusts nothing: continuity is off and every call is rejected
// until rebind() establishes a lifetime.

#include "core_026_contract.hpp"

#include <array>
#include <cstdint>

namespace vcp::core026 {

// One deliberately broken rule per flag. Used only by the mutation controls.
struct Faults {
    bool ignore_generation = false;   // accepts a reused slot / ABA
    bool ignore_presence = false;     // treats an unknown driver as present
    bool ignore_batch_id = false;     // accepts events from another batch
    bool accept_duplicates = false;   // accepts a repeated sequence
    bool skip_revoke = false;         // authorization survives revocation
    bool wrap_sequence = false;       // wraps the sequence instead of failing closed
    bool accept_replay = false;       // accepts a producer's old events
    bool ignore_veto = false;         // ignores the mission/script veto
};

class ReferencePort final : public CoordinationPort {
public:
    explicit ReferencePort(Faults faults = Faults{}) : faults_(faults) {}

    Result rebind(std::uint64_t epoch) override {
        if (epoch == 0 || epoch == kCounterReserved) return Result::InvalidArgument;
        if (epoch <= authority_epoch_) return Result::StaleIdentity;
        authority_epoch_ = epoch;
        continuity_ok_ = true;
        highest_sequence_ = 0;
        reset_batch();
        return Result::Ok;
    }

    Result publish_allocation(Resource resource, std::uint16_t slot_index,
                              std::uint64_t epoch, EntityRef& out) override {
        if (!continuity_ok_) return Result::NoContinuity;
        if (resource != Resource::Ped && resource != Resource::Vehicle) {
            return Result::InvalidArgument;
        }
        if (slot_index >= kSlotCapacity) return Result::InvalidArgument;
        if (epoch == 0 || epoch == kCounterReserved) return Result::InvalidArgument;

        SlotState& s = slot_mut(resource, slot_index);
        if (s.allocated && s.alive) return Result::InvalidArgument; // double allocation
        if (s.allocated && epoch <= s.epoch) return Result::StaleIdentity;

        std::uint8_t generation = kGenerationFirst;
        if (s.allocated) {
            if (s.generation >= kGenerationLast) {
                if (s.wraps >= kMaxGenerationWraps) return Result::GenerationExhausted;
                ++s.wraps;
                generation = kGenerationFirst;
            } else {
                generation = static_cast<std::uint8_t>(s.generation + 1);
            }
        }

        s.allocated = true;
        s.resource = resource;
        s.generation = generation;
        s.alive = true;
        s.epoch = epoch;
        s.subject = next_subject();
        out = EntityRef{resource, slot_index, generation, epoch};
        return Result::Ok;
    }

    Result publish_removal(const EntityRef& entity) override {
        if (!continuity_ok_) return Result::NoContinuity;
        if (!valid_ref(entity)) return Result::InvalidArgument;
        SlotState& s = slot_mut(entity.resource, entity.slot);
        if (!s.allocated) return Result::UnknownSubject;
        if (!faults_.ignore_generation &&
            (s.generation != entity.generation || s.epoch != entity.epoch)) {
            return Result::StaleIdentity;
        }
        if (!s.alive) return Result::AbsentSubject;
        s.alive = false;
        return Result::Ok;
    }

    Result identify_driver(const DriverObservation& observation,
                           ActorClaim& out) override {
        out = ActorClaim{};
        if (!continuity_ok_) return Result::NoContinuity;
        if (observation.authority_epoch != authority_epoch_) return Result::NoContinuity;

        if (observation.vehicle.resource != Resource::Vehicle) {
            return Result::InvalidArgument;
        }
        if (!valid_ref(observation.vehicle)) return Result::InvalidArgument;
        const Result vehicle_state = inspect(observation.vehicle);
        if (rejected(vehicle_state)) return vehicle_state;

        if (observation.presence == Presence::Absent) return Result::AbsentSubject;
        if (observation.presence == Presence::Unknown) {
            if (!faults_.ignore_presence) return Result::UnknownSubject;
        } else if (observation.presence != Presence::Present) {
            return Result::InvalidArgument;
        }

        if (observation.driver.resource != Resource::Ped) return Result::InvalidArgument;
        if (!valid_ref(observation.driver)) return Result::InvalidArgument;
        const Result driver_state = inspect(observation.driver);
        if (rejected(driver_state)) return driver_state;

        if ((observation.mission_veto || observation.script_veto) &&
            !faults_.ignore_veto) {
            return Result::Denied;
        }

        const SlotState& vehicle = slot(Resource::Vehicle, observation.vehicle.slot);
        const SlotState& driver = slot(Resource::Ped, observation.driver.slot);

        out.has_driver = true;
        out.claim = next_claim();
        out.authority_epoch = authority_epoch_;
        out.vehicle = ActorKey{Resource::Vehicle, observation.vehicle.slot,
                               vehicle.generation, vehicle.epoch, vehicle.subject};
        out.driver = ActorKey{Resource::Ped, observation.driver.slot,
                              driver.generation, driver.epoch, driver.subject};
        // A new claim for the same vehicle supersedes the previous one: a driver
        // change must not leave the old permission usable.
        vehicle_claim_[observation.vehicle.slot] = out.claim;
        return Result::Ok;
    }

    Result authorize(const ActorClaim& claim) const override {
        if (!continuity_ok_) return Result::Revoked;
        if (claim.claim == 0 || claim.claim > claim_counter_) {
            return Result::InvalidArgument;
        }
        if (!faults_.skip_revoke && claim.claim <= revoked_through_) {
            return Result::Revoked;
        }
        if (claim.authority_epoch != authority_epoch_) return Result::NoContinuity;
        if (!claim.has_driver) return Result::InvalidArgument;
        if (claim.vehicle.resource != Resource::Vehicle) return Result::InvalidArgument;
        if (claim.driver.resource != Resource::Ped) return Result::InvalidArgument;
        if (claim.vehicle.slot >= kSlotCapacity || claim.driver.slot >= kSlotCapacity) {
            return Result::InvalidArgument;
        }
        if (vehicle_claim_[claim.vehicle.slot] != claim.claim) return Result::Revoked;
        if (rejected(resolve(slot(Resource::Vehicle, claim.vehicle.slot), claim.vehicle))) {
            return Result::Revoked;
        }
        if (rejected(resolve(slot(Resource::Ped, claim.driver.slot), claim.driver))) {
            return Result::Revoked;
        }
        return Result::Ok;
    }

    Result begin_batch(const BatchToken& token) override {
        if (!continuity_ok_) return Result::NoContinuity;
        if (token.authority_epoch != authority_epoch_) return Result::NoContinuity;
        if (open_.open) return Result::BatchMismatch;
        if (token.producer_session == 0 || token.batch_id == 0) {
            return Result::InvalidArgument;
        }
        if (token.event_count == 0) return Result::InvalidArgument;
        if (token.first_sequence == 0 || token.first_sequence == kCounterReserved) {
            return Result::InvalidArgument;
        }
        if (token.producer_session != session_) return Result::BatchMismatch;

        // A batch must end strictly before the reserved value; wrapping would
        // hand out an identifier the protocol already spent.
        if (!faults_.wrap_sequence) {
            const std::uint64_t usable = kCounterReserved - token.first_sequence;
            if (static_cast<std::uint64_t>(token.event_count) > usable) {
                return Result::SequenceExhausted;
            }
        }

        if (!faults_.accept_replay) {
            if (token.first_sequence <= highest_sequence_) return Result::Replay;
            if (token.first_sequence > highest_sequence_ + 1) return Result::IncompleteBatch;
        }

        open_ = OpenBatch{true, token, 0u, false, Result::Ok};
        return Result::Ok;
    }

    Result submit_event(const StreamEvent& event) override {
        if (!open_.open) return Result::BatchMismatch;
        if (!faults_.ignore_batch_id && event.batch_id != open_.token.batch_id) {
            return flag_anomaly(Result::BatchMismatch);
        }
        if (event.authority_epoch != open_.token.authority_epoch) {
            return flag_anomaly(Result::BatchMismatch);
        }
        if (event.sequence == 0 || event.sequence == kCounterReserved) {
            return Result::InvalidArgument;
        }
        if (open_.accepted >= open_.token.event_count) {
            return flag_anomaly(Result::DuplicateEvent);
        }

        const std::uint64_t expected = expected_sequence();
        if (event.sequence != expected) {
            const Result anomaly = event.sequence < expected ? Result::DuplicateEvent
                                                             : Result::IncompleteBatch;
            if (anomaly == Result::DuplicateEvent && faults_.accept_duplicates) {
                return Result::Ok;
            }
            return flag_anomaly(anomaly);
        }

        ++open_.accepted;
        return Result::Ok;
    }

    Result commit_batch() override {
        if (!open_.open) return Result::BatchMismatch;
        const Result anomaly = open_.anomaly_result;
        const bool had_anomaly = open_.anomaly;
        const bool complete = open_.accepted == open_.token.event_count;
        const std::uint64_t last =
            complete ? open_.token.first_sequence + open_.token.event_count - 1u : 0u;
        reset_batch();
        if (had_anomaly) return anomaly;
        if (!complete) return Result::IncompleteBatch;
        highest_sequence_ = last;
        ++committed_batches_;
        return Result::Ok;
    }

    Result reconnect(std::uint64_t producer_session, std::uint64_t epoch,
                     std::uint64_t last_sequence) override {
        if (!continuity_ok_) return Result::NoContinuity;
        if (epoch != authority_epoch_) return Result::Replay;
        if (producer_session == 0) return Result::InvalidArgument;
        if (last_sequence > highest_sequence_) return Result::IncompleteBatch;
        if (!faults_.accept_replay && last_sequence < highest_sequence_) {
            return Result::Replay;
        }
        reset_batch();
        session_ = producer_session;
        return Result::Ok;
    }

    Result invalidate_continuity(ContinuityCause cause) override {
        switch (cause) {
        case ContinuityCause::EpochMismatch:
        case ContinuityCause::ChainChanged:
        case ContinuityCause::ProducerSilent:
        case ContinuityCause::IdentityUnresolvable:
            break;
        default:
            return Result::InvalidArgument;
        }
        continuity_ok_ = false;
        revoked_through_ = claim_counter_;
        reset_batch();
        return Result::Ok;
    }

    std::uint64_t committed_sequence() const override { return highest_sequence_; }
    std::uint64_t authority_epoch() const override { return authority_epoch_; }

    Result seed_committed_sequence(std::uint64_t value) override {
        if (!continuity_ok_) return Result::NoContinuity;
        if (value == kCounterReserved) return Result::InvalidArgument;
        highest_sequence_ = value;
        return Result::Ok;
    }

private:
    struct SlotState {
        bool allocated = false;
        Resource resource = Resource::Ped;
        std::uint8_t generation = 0;
        bool alive = false;
        std::uint64_t epoch = 0;
        std::uint64_t subject = 0;
        std::uint8_t wraps = 0;
    };

    struct OpenBatch {
        bool open = false;
        BatchToken token{};
        std::uint32_t accepted = 0;
        bool anomaly = false;
        Result anomaly_result = Result::Ok;
    };

    static bool valid_ref(const EntityRef& ref) {
        if (ref.resource != Resource::Ped && ref.resource != Resource::Vehicle) {
            return false;
        }
        if (ref.slot >= kSlotCapacity) return false;
        if (ref.generation < kGenerationFirst || ref.generation > kGenerationLast) {
            return false;
        }
        if (ref.epoch == 0 || ref.epoch == kCounterReserved) return false;
        return true;
    }

    const SlotState& slot(Resource resource, std::uint16_t index) const {
        return resource == Resource::Vehicle ? vehicles_[index] : peds_[index];
    }
    SlotState& slot_mut(Resource resource, std::uint16_t index) {
        return resource == Resource::Vehicle ? vehicles_[index] : peds_[index];
    }

    Result inspect(const EntityRef& ref) const {
        const SlotState& s = slot(ref.resource, ref.slot);
        if (!s.allocated) return Result::UnknownSubject;
        if (!faults_.ignore_generation &&
            (s.generation != ref.generation || s.epoch != ref.epoch)) {
            return Result::StaleIdentity;
        }
        if (!s.alive) return Result::AbsentSubject;
        return Result::Ok;
    }

    static Result resolve(const SlotState& s, const ActorKey& key) {
        if (!s.allocated) return Result::UnknownSubject;
        if (s.generation != key.generation || s.epoch != key.epoch ||
            s.subject != key.subject) {
            return Result::StaleIdentity;
        }
        if (!s.alive) return Result::AbsentSubject;
        return Result::Ok;
    }

    Result flag_anomaly(Result anomaly) {
        open_.anomaly = true;
        open_.anomaly_result = anomaly;
        return anomaly;
    }

    std::uint64_t expected_sequence() const {
        std::uint64_t value = open_.token.first_sequence + open_.accepted;
        if (faults_.wrap_sequence && value >= kCounterReserved) {
            value = value - kCounterReserved + 1u;
        }
        return value;
    }

    void reset_batch() { open_ = OpenBatch{}; }

    std::uint64_t next_subject() { return ++subject_counter_; }
    std::uint64_t next_claim() { return ++claim_counter_; }

    Faults faults_{};
    std::array<SlotState, kSlotCapacity> peds_{};
    std::array<SlotState, kSlotCapacity> vehicles_{};
    std::array<std::uint64_t, kSlotCapacity> vehicle_claim_{};
    OpenBatch open_{};
    std::uint64_t subject_counter_ = 0;
    std::uint64_t claim_counter_ = 0;
    std::uint64_t revoked_through_ = 0;
    std::uint64_t authority_epoch_ = 0;
    std::uint64_t highest_sequence_ = 0;
    std::uint64_t committed_batches_ = 0;
    std::uint64_t session_ = 0;
    bool continuity_ok_ = false;
};

} // namespace vcp::core026
