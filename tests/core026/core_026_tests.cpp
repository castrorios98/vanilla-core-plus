// CORE-026 - Independent identity and integrity regression tests (C++17).
//
// Self-contained: g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror
//                     tests/core026/core_026_tests.cpp -o core026
//
// No production header is included, nothing is linked into the ASI and no GTA,
// hook or ABI code is involved. Every check is written with VCP_CK, which is
// unconditional and never uses assert(), so the same checks run in Debug and in
// Release with NDEBUG defined. Two proofs accompany that claim:
//   * suite T00 verifies at runtime that a false condition is counted in this
//     exact build;
//   * the runner requires every deliberately broken mutant to be caught, so a
//     suite that silently stopped checking fails the build.
//
// The reference model is a second, independent reading of the contract. It
// accredits nothing: it does not validate CORE-025 and grants no native authority.

#include "core_026_contract.hpp"
#include "core_026_reference_port.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#define VCP_CK(ctx, condition)                                                    \
    do {                                                                          \
        ++(ctx).checks;                                                           \
        if (!(condition)) {                                                       \
            ++(ctx).failures;                                                     \
            if (!(ctx).quiet) {                                                   \
                std::printf("      FAIL %s:%d: %s\n", __FILE__, __LINE__,         \
                            #condition);                                          \
            }                                                                     \
        }                                                                         \
    } while (0)

namespace {

using namespace vcp::core026;

struct SuiteContext {
    const char* name = "";
    unsigned checks = 0;
    unsigned failures = 0;
    bool quiet = false;
};

// Fixture: keeps the continuity epoch and the per-slot lifetime epochs separate,
// because they are different facts. A slot's generation/epoch is the lifetime of
// the entity; the continuity epoch belongs to the provider's information stream.
struct World {
    SuiteContext& ctx;
    CoordinationPort& port;
    std::uint64_t epoch = 1;
    std::uint64_t slot_epoch = 0;
    std::uint64_t session = 7;

    void bind() {
        VCP_CK(ctx, port.rebind(epoch) == Result::Ok);
        VCP_CK(ctx, port.reconnect(session, epoch, 0) == Result::Ok);
    }

    void rebind_to(std::uint64_t next_epoch) {
        epoch = next_epoch;
        VCP_CK(ctx, port.rebind(epoch) == Result::Ok);
        VCP_CK(ctx, port.reconnect(session, epoch, 0) == Result::Ok);
    }

    EntityRef alloc(Resource resource, std::uint16_t slot_index) {
        EntityRef out{};
        ++slot_epoch;
        VCP_CK(ctx, port.publish_allocation(resource, slot_index, slot_epoch, out) ==
                        Result::Ok);
        return out;
    }

    DriverObservation look(const EntityRef& vehicle, const EntityRef& driver) const {
        DriverObservation observation{};
        observation.vehicle = vehicle;
        observation.driver = driver;
        observation.presence = Presence::Present;
        observation.authority_epoch = epoch;
        return observation;
    }
};

// T00 ---------------------------------------------------------------- harness
// If the checks could be compiled out, this suite would not report exactly one
// failure. It runs in the same translation unit and the same build as the rest.
void suite_t00_harness(SuiteContext& ctx, CoordinationPort&) {
    SuiteContext probe;
    probe.quiet = true;
    VCP_CK(probe, false);
    VCP_CK(probe, true);
    VCP_CK(ctx, probe.checks == 2);
    VCP_CK(ctx, probe.failures == 1);
    VCP_CK(ctx, true); // the counter itself is active
}

// T01 -------------------------------------------------- valid driver identity
void suite_t01_valid_driver(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    const EntityRef driver = w.alloc(Resource::Ped, 3);
    VCP_CK(ctx, vehicle.resource == Resource::Vehicle);
    VCP_CK(ctx, vehicle.slot == 7);
    VCP_CK(ctx, vehicle.generation == kGenerationFirst);
    VCP_CK(ctx, vehicle.epoch != 0);
    VCP_CK(ctx, driver.generation == kGenerationFirst);
    VCP_CK(ctx, driver.epoch != 0);

    ActorClaim claim{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, driver), claim) == Result::Ok);
    VCP_CK(ctx, claim.has_driver);
    VCP_CK(ctx, claim.claim != 0);
    VCP_CK(ctx, claim.authority_epoch == w.epoch);
    VCP_CK(ctx, claim.vehicle.resource == Resource::Vehicle);
    VCP_CK(ctx, claim.vehicle.slot == 7);
    VCP_CK(ctx, claim.vehicle.generation == vehicle.generation);
    VCP_CK(ctx, claim.vehicle.epoch == vehicle.epoch);
    VCP_CK(ctx, claim.vehicle.subject != 0);
    VCP_CK(ctx, claim.driver.resource == Resource::Ped);
    VCP_CK(ctx, claim.driver.slot == 3);
    VCP_CK(ctx, claim.driver.generation == driver.generation);
    VCP_CK(ctx, claim.driver.subject != 0);
    VCP_CK(ctx, claim.driver.subject != claim.vehicle.subject);

    // Decision-time re-validation is stable while the snapshot is unchanged.
    VCP_CK(ctx, port.authorize(claim) == Result::Ok);
    VCP_CK(ctx, port.authorize(claim) == Result::Ok);

    // A claim the port never issued is never authorized.
    ActorClaim forged{};
    VCP_CK(ctx, rejected(port.authorize(forged)));

    // A positive mission/script association is a veto, never an authorization.
    ActorClaim vetoed_claim{};
    DriverObservation vetoed = w.look(vehicle, driver);
    vetoed.mission_veto = true;
    VCP_CK(ctx, port.identify_driver(vetoed, vetoed_claim) == Result::Denied);
    VCP_CK(ctx, vetoed_claim.claim == 0);
    vetoed.mission_veto = false;
    vetoed.script_veto = true;
    VCP_CK(ctx, port.identify_driver(vetoed, vetoed_claim) == Result::Denied);
    VCP_CK(ctx, vetoed_claim.claim == 0);

    // The veto did not damage the genuine authorization.
    VCP_CK(ctx, port.authorize(claim) == Result::Ok);
}

// T02 ---------------------------------- driver change keeps the same vehicle
void suite_t02_driver_change(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    const EntityRef first_driver = w.alloc(Resource::Ped, 3);
    const EntityRef second_driver = w.alloc(Resource::Ped, 4);

    ActorClaim first{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, first_driver), first) == Result::Ok);
    VCP_CK(ctx, port.authorize(first) == Result::Ok);

    const std::uint64_t vehicle_subject = first.vehicle.subject;
    const std::uint16_t vehicle_slot = first.vehicle.slot;
    const std::uint8_t vehicle_generation = first.vehicle.generation;

    ActorClaim second{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, second_driver), second) == Result::Ok);

    // The vehicle is the same object with the same identity: slot, generation,
    // lifetime epoch and internal subject all survive the driver change.
    VCP_CK(ctx, second.vehicle == first.vehicle);
    VCP_CK(ctx, second.vehicle.slot == vehicle_slot);
    VCP_CK(ctx, second.vehicle.generation == vehicle_generation);
    VCP_CK(ctx, second.vehicle.subject == vehicle_subject);

    // The driver is a different actor.
    VCP_CK(ctx, second.driver != first.driver);
    VCP_CK(ctx, second.driver.slot == 4);
    VCP_CK(ctx, second.driver.subject != first.driver.subject);
    VCP_CK(ctx, second.claim != first.claim);
    VCP_CK(ctx, second.authority_epoch == first.authority_epoch);

    // Nothing reallocated the vehicle: a second allocation must be refused.
    EntityRef again{};
    VCP_CK(ctx, port.publish_allocation(Resource::Vehicle, 7, w.slot_epoch + 1, again) ==
                    Result::InvalidArgument);
    VCP_CK(ctx, again.generation == 0);

    // The previous driver's permission died with the change.
    VCP_CK(ctx, port.authorize(first) == Result::Revoked);
    VCP_CK(ctx, port.authorize(second) == Result::Ok);
    VCP_CK(ctx, port.authorize(first) == Result::Revoked); // still revoked later

    // Changing back is a new claim, not a resurrection of the old one.
    ActorClaim back{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, first_driver), back) == Result::Ok);
    VCP_CK(ctx, back.claim != first.claim);
    VCP_CK(ctx, port.authorize(first) == Result::Revoked);
    VCP_CK(ctx, port.authorize(back) == Result::Ok);
    VCP_CK(ctx, port.authorize(second) == Result::Revoked);
}

// T03 ------------------------------- slot deletion, reuse and 7-bit ABA
void suite_t03_slot_reuse(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    const EntityRef first_driver = w.alloc(Resource::Ped, 3);

    ActorClaim first{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, first_driver), first) == Result::Ok);

    // The producer reports the ped slot released.
    VCP_CK(ctx, port.publish_removal(first_driver) == Result::Ok);

    // A released identity is absent, not unknown, and the claim dies with it.
    ActorClaim probe{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, first_driver), probe) ==
                    Result::AbsentSubject);
    VCP_CK(ctx, probe.claim == 0);
    VCP_CK(ctx, port.authorize(first) == Result::Revoked);
    VCP_CK(ctx, port.publish_removal(first_driver) == Result::AbsentSubject);

    // Reuse of the very same slot under a new lifetime.
    const EntityRef reused = w.alloc(Resource::Ped, 3);
    VCP_CK(ctx, reused.slot == first_driver.slot);
    VCP_CK(ctx, reused.generation != first_driver.generation);
    VCP_CK(ctx, reused.epoch != first_driver.epoch);

    // The stale handle never becomes valid again; the reused slot is a new actor.
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, first_driver), probe) ==
                    Result::StaleIdentity);
    VCP_CK(ctx, probe.claim == 0);
    ActorClaim reused_claim{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, reused), reused_claim) == Result::Ok);
    VCP_CK(ctx, reused_claim.driver.subject != first.driver.subject);
    VCP_CK(ctx, reused_claim.vehicle.subject == first.vehicle.subject);
    VCP_CK(ctx, port.authorize(first) == Result::Revoked);
    VCP_CK(ctx, port.authorize(reused_claim) == Result::Ok);

    // ABA: the 7-bit generation repeats after a full reuse period, so identity
    // must never rest on the generation alone.
    EntityRef cursor = reused;
    for (std::uint16_t i = 0; i < kGenerationPeriod; ++i) {
        VCP_CK(ctx, port.publish_removal(cursor) == Result::Ok);
        cursor = w.alloc(Resource::Ped, 3);
    }
    VCP_CK(ctx, cursor.generation == reused.generation); // the generation wrapped
    VCP_CK(ctx, cursor.epoch != reused.epoch);           // the lifetime did not
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, reused), probe) ==
                    Result::StaleIdentity);
    VCP_CK(ctx, probe.claim == 0);

    ActorClaim wrapped_claim{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, cursor), wrapped_claim) ==
                    Result::Ok);
    VCP_CK(ctx, port.authorize(reused_claim) == Result::Revoked);
    VCP_CK(ctx, port.authorize(wrapped_claim) == Result::Ok);
}

// T04 --------------------------- absent driver versus unknown driver
void suite_t04_absent_vs_unknown(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    const EntityRef driver = w.alloc(Resource::Ped, 3);

    const Result absent = Result::AbsentSubject;
    const Result unknown = Result::UnknownSubject;
    VCP_CK(ctx, absent != unknown);

    {
        // An empty seat is a proven fact: the entity exists, the driver does not.
        ActorClaim claim{};
        DriverObservation observation = w.look(vehicle, driver);
        observation.presence = Presence::Absent;
        VCP_CK(ctx, port.identify_driver(observation, claim) == Result::AbsentSubject);
        VCP_CK(ctx, claim.claim == 0);
        VCP_CK(ctx, !claim.has_driver);
    }

    {
        // Not knowing the driver is a different fact and must not be reported as
        // an absent driver, nor as an authorization.
        ActorClaim claim{};
        DriverObservation unknown_obs = w.look(vehicle, driver);
        unknown_obs.presence = Presence::Unknown;
        const Result result = port.identify_driver(unknown_obs, claim);
        VCP_CK(ctx, result == Result::UnknownSubject);
        VCP_CK(ctx, result != Result::AbsentSubject);
        VCP_CK(ctx, claim.claim == 0);
    }

    {
        // A present body the provider cannot attribute is unknown, not valid.
        ActorClaim claim{};
        DriverObservation unattributed = w.look(vehicle, driver);
        unattributed.driver.slot = 42; // never allocated
        VCP_CK(ctx, port.identify_driver(unattributed, claim) == Result::UnknownSubject);
        VCP_CK(ctx, claim.claim == 0);
    }

    {
        // An absent driver whose reported ped handle is meaningless stays absent:
        // the vehicle assertion is what proved the fact.
        ActorClaim claim{};
        DriverObservation observation = w.look(vehicle, driver);
        observation.presence = Presence::Absent;
        observation.driver = EntityRef{};
        VCP_CK(ctx, port.identify_driver(observation, claim) == Result::AbsentSubject);
        VCP_CK(ctx, claim.claim == 0);
    }

    {
        // The same distinction at the vehicle: a missing vehicle is absent, an
        // unresolvable vehicle is unknown.
        ActorClaim claim{};
        DriverObservation missing_vehicle = w.look(vehicle, driver);
        const EntityRef released_vehicle = w.alloc(Resource::Vehicle, 9);
        VCP_CK(ctx, port.publish_removal(released_vehicle) == Result::Ok);
        missing_vehicle.vehicle = released_vehicle;
        VCP_CK(ctx, port.identify_driver(missing_vehicle, claim) == Result::AbsentSubject);
        VCP_CK(ctx, claim.claim == 0);

        missing_vehicle.vehicle.slot = 11; // never allocated
        VCP_CK(ctx, port.identify_driver(missing_vehicle, claim) == Result::UnknownSubject);
        VCP_CK(ctx, claim.claim == 0);
    }
}

// T05 ---------------------------------------- wrong batch identifiers
void suite_t05_batch_identifiers(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    BatchToken token{};
    token.producer_session = w.session;
    token.batch_id = 42;
    token.authority_epoch = w.epoch;
    token.first_sequence = 1;
    token.event_count = 2;
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);

    StreamEvent event{};
    event.batch_id = 43; // another batch
    event.authority_epoch = w.epoch;
    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::BatchMismatch);

    event.batch_id = 42;
    event.authority_epoch = w.epoch + 1; // another generation of the stream
    VCP_CK(ctx, port.submit_event(event) == Result::BatchMismatch);

    // Rejected submissions accepted nothing: the batch cannot be committed.
    VCP_CK(ctx, rejected(port.commit_batch()));
    VCP_CK(ctx, port.committed_sequence() == 0);

    // Frames that name a different producer or generation never open.
    BatchToken wrong_session = token;
    wrong_session.producer_session = w.session + 1;
    VCP_CK(ctx, port.begin_batch(wrong_session) == Result::BatchMismatch);

    BatchToken wrong_epoch = token;
    wrong_epoch.authority_epoch = w.epoch + 1;
    VCP_CK(ctx, port.begin_batch(wrong_epoch) == Result::NoContinuity);

    BatchToken zero_batch = token;
    zero_batch.batch_id = 0;
    VCP_CK(ctx, port.begin_batch(zero_batch) == Result::InvalidArgument);

    BatchToken zero_session = token;
    zero_session.producer_session = 0;
    VCP_CK(ctx, port.begin_batch(zero_session) == Result::InvalidArgument);

    // One batch at a time: an overlapping batch is a framing error.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    VCP_CK(ctx, port.begin_batch(token) == Result::BatchMismatch);
    VCP_CK(ctx, rejected(port.commit_batch()));
    VCP_CK(ctx, port.committed_sequence() == 0);

    // A well-formed batch on the right identifiers still works.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    event.batch_id = 42;
    event.authority_epoch = w.epoch;
    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = 2;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    VCP_CK(ctx, port.commit_batch() == Result::Ok);
    VCP_CK(ctx, port.committed_sequence() == 2);
}

// T06 ------------------------------------ duplicate events inside a batch
void suite_t06_duplicates(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    BatchToken token{};
    token.producer_session = w.session;
    token.batch_id = 7;
    token.authority_epoch = w.epoch;
    token.first_sequence = 1;
    token.event_count = 3;
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);

    StreamEvent event{};
    event.batch_id = 7;
    event.authority_epoch = w.epoch;
    event.site = 0;

    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);

    event.sequence = 1; // repeated sequence
    VCP_CK(ctx, port.submit_event(event) == Result::DuplicateEvent);

    event.sequence = 1; // repeated again, different payload
    event.site = 9;
    VCP_CK(ctx, port.submit_event(event) == Result::DuplicateEvent);

    // The duplicated batch publishes nothing.
    VCP_CK(ctx, port.commit_batch() == Result::DuplicateEvent);
    VCP_CK(ctx, port.committed_sequence() == 0);

    // A count overrun is also a duplicate, never a silent extension.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    event.site = 0;
    for (std::uint64_t sequence = 1; sequence <= 3; ++sequence) {
        event.sequence = sequence;
        VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    }
    event.sequence = 4;
    VCP_CK(ctx, port.submit_event(event) == Result::DuplicateEvent);
    VCP_CK(ctx, port.commit_batch() == Result::DuplicateEvent);
    VCP_CK(ctx, port.committed_sequence() == 0);

    // A clean batch afterwards is accepted, so the rejection was not a lockout.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    for (std::uint64_t sequence = 1; sequence <= 3; ++sequence) {
        event.sequence = sequence;
        VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    }
    VCP_CK(ctx, port.commit_batch() == Result::Ok);
    VCP_CK(ctx, port.committed_sequence() == 3);
}

// T07 ------------------------------------------ missing events in a batch
void suite_t07_missing(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    BatchToken token{};
    token.producer_session = w.session;
    token.batch_id = 8;
    token.authority_epoch = w.epoch;
    token.first_sequence = 1;
    token.event_count = 3;

    StreamEvent event{};
    event.batch_id = 8;
    event.authority_epoch = w.epoch;
    event.site = 0;

    // A gap in the middle is refused immediately.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = 3;
    VCP_CK(ctx, port.submit_event(event) == Result::IncompleteBatch);
    VCP_CK(ctx, port.commit_batch() == Result::IncompleteBatch);
    VCP_CK(ctx, port.committed_sequence() == 0);

    // A batch that stops short does not commit, even without a gap.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = 2;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    VCP_CK(ctx, port.commit_batch() == Result::IncompleteBatch);
    VCP_CK(ctx, port.committed_sequence() == 0);

    // A claimed count of zero proves nothing and cannot be committed.
    BatchToken empty = token;
    empty.event_count = 0;
    VCP_CK(ctx, port.begin_batch(empty) == Result::InvalidArgument);

    // The full batch commits and only then advances the acknowledged position.
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    for (std::uint64_t sequence = 1; sequence <= 3; ++sequence) {
        event.sequence = sequence;
        VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    }
    VCP_CK(ctx, port.commit_batch() == Result::Ok);
    VCP_CK(ctx, port.committed_sequence() == 3);
}

// T08 ----------------------- sequence and generation counter exhaustion
void suite_t08_exhaustion(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    // Sequence: the reserved value is never handed out, and a batch that would
    // reach it is refused before any event is accepted.
    VCP_CK(ctx, port.begin_batch(BatchToken{0, 1, w.epoch, 0, 1}) ==
                    Result::InvalidArgument);
    VCP_CK(ctx, port.seed_committed_sequence(kCounterReserved) == Result::InvalidArgument);
    VCP_CK(ctx, port.seed_committed_sequence(kCounterReserved - 3) == Result::Ok);

    BatchToken near_end{};
    near_end.producer_session = w.session;
    near_end.batch_id = 21;
    near_end.authority_epoch = w.epoch;
    near_end.first_sequence = kCounterReserved - 2;
    near_end.event_count = 2;
    VCP_CK(ctx, port.begin_batch(near_end) == Result::Ok);

    StreamEvent event{};
    event.batch_id = 21;
    event.authority_epoch = w.epoch;
    event.sequence = kCounterReserved - 2;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = kCounterReserved - 1;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    VCP_CK(ctx, port.commit_batch() == Result::Ok);
    VCP_CK(ctx, port.committed_sequence() == kCounterReserved - 1);

    BatchToken overflow{};
    overflow.producer_session = w.session;
    overflow.batch_id = 22;
    overflow.authority_epoch = w.epoch;
    overflow.first_sequence = kCounterReserved - 1;
    overflow.event_count = 2; // would end on the reserved value
    VCP_CK(ctx, port.begin_batch(overflow) == Result::SequenceExhausted);

    BatchToken reserved{};
    reserved.producer_session = w.session;
    reserved.batch_id = 23;
    reserved.authority_epoch = w.epoch;
    reserved.first_sequence = kCounterReserved;
    reserved.event_count = 1;
    VCP_CK(ctx, port.begin_batch(reserved) == Result::InvalidArgument);

    // Generation: repeated reuse of one slot eventually repeats the 7-bit
    // generation. The slot must be retired instead of wrapping forever.
    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    EntityRef cursor = w.alloc(Resource::Ped, 5);
    unsigned reuses = 0;
    Result last = Result::Ok;
    EntityRef next{};
    while (reuses < static_cast<unsigned>(kGenerationPeriod) * (kMaxGenerationWraps + 2)) {
        VCP_CK(ctx, port.publish_removal(cursor) == Result::Ok);
        next = EntityRef{};
        ++w.slot_epoch;
        last = port.publish_allocation(Resource::Ped, 5, w.slot_epoch, next);
        if (last != Result::Ok) break;
        cursor = next;
        ++reuses;
    }
    VCP_CK(ctx, last == Result::GenerationExhausted);
    VCP_CK(ctx, next.generation == 0); // no handle was produced
    VCP_CK(ctx, next.epoch == 0);
    VCP_CK(ctx, reuses >= static_cast<unsigned>(kGenerationPeriod));

    // The retired slot stays retired and cannot be resurrected.
    EntityRef retry{};
    ++w.slot_epoch;
    VCP_CK(ctx, port.publish_allocation(Resource::Ped, 5, w.slot_epoch, retry) ==
                    Result::GenerationExhausted);
    VCP_CK(ctx, retry.generation == 0);
    ActorClaim gone{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, cursor), gone) ==
                    Result::AbsentSubject);

    // Exhausting one slot does not damage the rest of the provider.
    const EntityRef fresh = w.alloc(Resource::Ped, 6);
    ActorClaim after{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, fresh), after) == Result::Ok);
    VCP_CK(ctx, after.driver.slot == 6);
}

// T09 -------------------------------- producer reconnects with old events
void suite_t09_reconnect(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    BatchToken token{};
    token.producer_session = w.session;
    token.batch_id = 31;
    token.authority_epoch = w.epoch;
    token.first_sequence = 1;
    token.event_count = 2;

    StreamEvent event{};
    event.batch_id = 31;
    event.authority_epoch = w.epoch;

    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);
    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = 2;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    VCP_CK(ctx, port.commit_batch() == Result::Ok);
    VCP_CK(ctx, port.committed_sequence() == 2);

    // A producer that claims an older position is replaying.
    VCP_CK(ctx, port.reconnect(w.session, w.epoch, 1) == Result::Replay);
    VCP_CK(ctx, port.reconnect(w.session, w.epoch, 0) == Result::Replay);
    // A producer that claims events nobody received is not credible either.
    VCP_CK(ctx, port.reconnect(w.session, w.epoch, 3) == Result::IncompleteBatch);
    // A producer from a previous generation cannot resume this stream.
    VCP_CK(ctx, port.reconnect(w.session, w.epoch + 1, 2) == Result::Replay);

    // The honest position resumes.
    VCP_CK(ctx, port.reconnect(w.session, w.epoch, 2) == Result::Ok);

    // Old events are still refused after the reconnect.
    VCP_CK(ctx, port.begin_batch(token) == Result::Replay);
    VCP_CK(ctx, port.committed_sequence() == 2);

    // A batch that starts correctly but replays inside it fails closed.
    BatchToken resumed = token;
    resumed.batch_id = 32;
    resumed.first_sequence = 3;
    resumed.event_count = 2;
    VCP_CK(ctx, port.begin_batch(resumed) == Result::Ok);
    event.batch_id = 32;
    event.sequence = 3;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = 2; // old event smuggled into a new batch
    VCP_CK(ctx, port.submit_event(event) == Result::DuplicateEvent);
    VCP_CK(ctx, port.commit_batch() == Result::DuplicateEvent);
    VCP_CK(ctx, port.committed_sequence() == 2);

    // A new session id is a new producer, and it must still resume the position.
    VCP_CK(ctx, port.reconnect(w.session + 1, w.epoch, 2) == Result::Ok);
    resumed.producer_session = w.session + 1;
    VCP_CK(ctx, port.begin_batch(resumed) == Result::Ok);
    event.sequence = 3;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    event.sequence = 4;
    VCP_CK(ctx, port.submit_event(event) == Result::Ok);
    VCP_CK(ctx, port.commit_batch() == Result::Ok);
    VCP_CK(ctx, port.committed_sequence() == 4);
}

// T10 ------------------------ revocation when information continuity is lost
void suite_t10_revocation(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};
    w.bind();

    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    const EntityRef driver = w.alloc(Resource::Ped, 3);

    ActorClaim claim{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, driver), claim) == Result::Ok);
    VCP_CK(ctx, port.authorize(claim) == Result::Ok);

    BatchToken token{};
    token.producer_session = w.session;
    token.batch_id = 41;
    token.authority_epoch = w.epoch;
    token.first_sequence = 1;
    token.event_count = 2;
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);

    VCP_CK(ctx, port.invalidate_continuity(ContinuityCause::ChainChanged) == Result::Ok);

    // Everything derived from the lost stream dies at once.
    VCP_CK(ctx, port.authorize(claim) == Result::Revoked);
    StreamEvent event{};
    event.batch_id = 41;
    event.authority_epoch = w.epoch;
    event.sequence = 1;
    VCP_CK(ctx, port.submit_event(event) == Result::BatchMismatch);
    VCP_CK(ctx, port.commit_batch() == Result::BatchMismatch);
    VCP_CK(ctx, port.committed_sequence() == 0);
    ActorClaim lost{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, driver), lost) ==
                    Result::NoContinuity);
    VCP_CK(ctx, lost.claim == 0);
    EntityRef blocked{};
    VCP_CK(ctx, port.publish_allocation(Resource::Ped, 12, w.slot_epoch + 1, blocked) ==
                    Result::NoContinuity);
    VCP_CK(ctx, port.begin_batch(token) == Result::NoContinuity);
    VCP_CK(ctx, port.reconnect(w.session, w.epoch, 0) == Result::NoContinuity);

    // A lost generation is never reclaimable, only superseded.
    const std::uint64_t lost_epoch = w.epoch;
    VCP_CK(ctx, port.rebind(lost_epoch) == Result::StaleIdentity);
    VCP_CK(ctx, port.rebind(0) == Result::InvalidArgument);
    ActorClaim stale{};
    DriverObservation old_epoch = w.look(vehicle, driver);
    old_epoch.authority_epoch = lost_epoch;
    VCP_CK(ctx, port.identify_driver(old_epoch, stale) == Result::NoContinuity);
    VCP_CK(ctx, stale.claim == 0);

    // A strictly newer generation restores continuity, never the old claim.
    w.rebind_to(lost_epoch + 1);
    ActorClaim renewed{};
    VCP_CK(ctx, port.identify_driver(w.look(vehicle, driver), renewed) == Result::Ok);
    VCP_CK(ctx, renewed.claim != claim.claim);
    VCP_CK(ctx, renewed.authority_epoch == lost_epoch + 1);
    VCP_CK(ctx, port.authorize(renewed) == Result::Ok);
    VCP_CK(ctx, port.authorize(claim) == Result::Revoked);

    // Any of the four continuity causes behaves the same way.
    const ContinuityCause causes[] = {ContinuityCause::EpochMismatch,
                                      ContinuityCause::ProducerSilent,
                                      ContinuityCause::IdentityUnresolvable};
    std::uint64_t next_epoch = lost_epoch + 1;
    for (const ContinuityCause cause : causes) {
        VCP_CK(ctx, port.invalidate_continuity(cause) == Result::Ok);
        VCP_CK(ctx, port.authorize(renewed) == Result::Revoked);
        next_epoch += 1;
        w.rebind_to(next_epoch);
        VCP_CK(ctx, port.identify_driver(w.look(vehicle, driver), renewed) == Result::Ok);
        VCP_CK(ctx, port.authorize(renewed) == Result::Ok);
    }

    // An unrecognized cause is not a way to skip revocation.
    VCP_CK(ctx, port.invalidate_continuity(static_cast<ContinuityCause>(0)) ==
                    Result::InvalidArgument);
    VCP_CK(ctx, port.authorize(renewed) == Result::Ok);
}

// T11 ---------------------------------- unknown conditions fail closed
void suite_t11_unknown(SuiteContext& ctx, CoordinationPort& port) {
    World w{ctx, port};

    // Nothing is trusted before a lifetime exists.
    ActorClaim claim{};
    DriverObservation nothing{};
    VCP_CK(ctx, port.identify_driver(nothing, claim) == Result::NoContinuity);
    VCP_CK(ctx, rejected(port.authorize(claim)));
    VCP_CK(ctx, rejected(port.commit_batch()));
    VCP_CK(ctx, rejected(port.begin_batch(BatchToken{})));
    VCP_CK(ctx, rejected(port.reconnect(1, 1, 0)));

    w.bind();
    const EntityRef vehicle = w.alloc(Resource::Vehicle, 7);
    const EntityRef driver = w.alloc(Resource::Ped, 3);

    const auto probe = [&port](const DriverObservation& observation) {
        ActorClaim result{};
        return port.identify_driver(observation, result);
    };

    // An observation that asserts nothing authorizes nothing.
    VCP_CK(ctx, rejected(port.identify_driver(DriverObservation{}, claim)));
    VCP_CK(ctx, claim.claim == 0);

    // Unrecognized enum values are malformed input, not a permissive default.
    DriverObservation observation = w.look(vehicle, driver);
    observation.presence = static_cast<Presence>(0);
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);
    observation.presence = static_cast<Presence>(9);
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);

    // Reserved and impossible identifiers.
    observation = w.look(vehicle, driver);
    observation.vehicle.generation = kGenerationReserved;
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);
    observation = w.look(vehicle, driver);
    observation.vehicle.generation = 0;
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);
    observation = w.look(vehicle, driver);
    observation.vehicle.epoch = 0;
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);
    observation = w.look(vehicle, driver);
    observation.vehicle.resource = Resource::Ped;
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);
    observation = w.look(vehicle, driver);
    observation.vehicle.resource = static_cast<Resource>(7);
    VCP_CK(ctx, probe(observation) == Result::InvalidArgument);
    observation = w.look(vehicle, driver);
    observation.vehicle.slot = kSlotCapacity;
    VCP_CK(ctx, rejected(probe(observation)));

    // Unknown slot, unknown generation of the stream, unknown producer.
    observation = w.look(vehicle, driver);
    observation.driver.slot = 42;
    VCP_CK(ctx, probe(observation) == Result::UnknownSubject);
    observation = w.look(vehicle, driver);
    observation.authority_epoch = w.epoch + 5;
    VCP_CK(ctx, probe(observation) == Result::NoContinuity);

    BatchToken token{};
    token.producer_session = w.session;
    token.batch_id = 51;
    token.authority_epoch = w.epoch;
    token.first_sequence = 1;
    token.event_count = 1;
    VCP_CK(ctx, port.begin_batch(token) == Result::Ok);

    StreamEvent unknown_event{}; // no batch id, no epoch, no sequence
    VCP_CK(ctx, port.submit_event(unknown_event) == Result::BatchMismatch);
    VCP_CK(ctx, rejected(port.commit_batch()));
    VCP_CK(ctx, port.committed_sequence() == 0);

    // An event cannot authorize itself without a batch.
    StreamEvent orphan{};
    orphan.batch_id = 51;
    orphan.authority_epoch = w.epoch;
    orphan.sequence = 1;
    VCP_CK(ctx, port.submit_event(orphan) == Result::BatchMismatch);

    // Sequences the protocol reserves are never valid identities.
    BatchToken zero_sequence = token;
    zero_sequence.batch_id = 52;
    zero_sequence.first_sequence = 0;
    VCP_CK(ctx, port.begin_batch(zero_sequence) == Result::InvalidArgument);

    VCP_CK(ctx, port.invalidate_continuity(static_cast<ContinuityCause>(0)) ==
                    Result::InvalidArgument);
    VCP_CK(ctx, port.authorize(claim) != Result::Ok);
}

// --------------------------------------------------------------- mutation set
std::unique_ptr<CoordinationPort> make_reference() {
    return std::unique_ptr<CoordinationPort>(new ReferencePort());
}

std::unique_ptr<CoordinationPort> make_ignore_generation() {
    Faults faults;
    faults.ignore_generation = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_ignore_presence() {
    Faults faults;
    faults.ignore_presence = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_ignore_batch_id() {
    Faults faults;
    faults.ignore_batch_id = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_accept_duplicates() {
    Faults faults;
    faults.accept_duplicates = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_skip_revoke() {
    Faults faults;
    faults.skip_revoke = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_wrap_sequence() {
    Faults faults;
    faults.wrap_sequence = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_accept_replay() {
    Faults faults;
    faults.accept_replay = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

std::unique_ptr<CoordinationPort> make_ignore_veto() {
    Faults faults;
    faults.ignore_veto = true;
    return std::unique_ptr<CoordinationPort>(new ReferencePort(faults));
}

struct Mutant {
    const char* name;
    PortFactory factory;
};

struct Suite {
    const char* name;
    void (*run)(SuiteContext&, CoordinationPort&);
};

const Suite kSuites[] = {
    {"T00 harness self-test (checks active under NDEBUG)", suite_t00_harness},
    {"T01 valid driver identification", suite_t01_valid_driver},
    {"T02 driver change without replacing the vehicle", suite_t02_driver_change},
    {"T03 driver slot deletion and reuse (7-bit ABA)", suite_t03_slot_reuse},
    {"T04 absent driver versus unknown driver", suite_t04_absent_vs_unknown},
    {"T05 wrong batch identifiers", suite_t05_batch_identifiers},
    {"T06 duplicate events inside a batch", suite_t06_duplicates},
    {"T07 missing events in a batch", suite_t07_missing},
    {"T08 sequence and generation exhaustion", suite_t08_exhaustion},
    {"T09 producer reconnect with old events", suite_t09_reconnect},
    {"T10 revocation on lost information continuity", suite_t10_revocation},
    {"T11 unknown conditions fail closed", suite_t11_unknown},
};

const std::size_t kSuiteCount = sizeof(kSuites) / sizeof(kSuites[0]);

struct RunResult {
    unsigned checks = 0;
    unsigned failures = 0;
    std::vector<unsigned> per_suite;
};

RunResult run_all(PortFactory factory, bool quiet) {
    RunResult total;
    total.per_suite.assign(kSuiteCount, 0u);
    for (std::size_t i = 0; i < kSuiteCount; ++i) {
        SuiteContext ctx;
        ctx.name = kSuites[i].name;
        ctx.quiet = quiet;
        std::unique_ptr<CoordinationPort> port = factory();
        if (port) {
            kSuites[i].run(ctx, *port);
        } else {
            ++ctx.checks;
            ++ctx.failures;
        }
        total.checks += ctx.checks;
        total.failures += ctx.failures;
        total.per_suite[i] = ctx.failures;
        if (!quiet) {
            std::printf("  %-56s %5u checks, %u failed\n", ctx.name, ctx.checks,
                        ctx.failures);
        }
    }
    return total;
}

} // namespace

int main() {
    std::printf("CORE-026 - independent identity and integrity tests (C++17)\n");
#if defined(NDEBUG)
    std::printf("build: NDEBUG defined (Release-style)\n\n");
#else
    std::printf("build: NDEBUG undefined (Debug)\n\n");
#endif

    unsigned problems = 0;

    std::printf("reference model (independent fail-closed restatement)\n");
    const RunResult reference = run_all(&make_reference, false);
    if (reference.checks == 0u) {
        std::printf("  HARNESS FAILURE: no checks ran\n");
        ++problems;
    }
    if (reference.failures != 0u) {
        std::printf("  REFERENCE FAILED: %u of %u checks\n", reference.failures,
                    reference.checks);
        ++problems;
    } else {
        std::printf("  reference ok: %u checks\n", reference.checks);
    }

    const Mutant mutants[] = {
        {"ignore_generation", &make_ignore_generation},
        {"ignore_presence", &make_ignore_presence},
        {"ignore_batch_id", &make_ignore_batch_id},
        {"accept_duplicates", &make_accept_duplicates},
        {"skip_revoke", &make_skip_revoke},
        {"wrap_sequence", &make_wrap_sequence},
        {"accept_replay", &make_accept_replay},
        {"ignore_veto", &make_ignore_veto},
    };

    std::printf("\nmutation controls (each mutant must be caught)\n");
    for (const Mutant& mutant : mutants) {
        const RunResult run = run_all(mutant.factory, true);
        if (run.checks == 0u) {
            std::printf("  %-20s HARNESS FAILURE: no checks ran\n", mutant.name);
            ++problems;
            continue;
        }
        if (run.failures == 0u) {
            std::printf("  %-20s SURVIVED (no check detected it)\n", mutant.name);
            ++problems;
            continue;
        }
        std::printf("  %-20s caught by", mutant.name);
        for (std::size_t i = 0; i < run.per_suite.size(); ++i) {
            if (run.per_suite[i] != 0u) std::printf(" T%02u", static_cast<unsigned>(i));
        }
        std::printf(" (%u failed checks)\n", run.failures);
    }

    std::printf("\n");
    if (problems != 0u) {
        std::printf("CORE-026: FAILED (%u problem(s))\n", problems);
        return 1;
    }
    std::printf("CORE-026: ok - %u checks, 0 failed, %u mutants caught\n",
                reference.checks,
                static_cast<unsigned>(sizeof(mutants) / sizeof(mutants[0])));
    return 0;
}
