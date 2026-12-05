#pragma once
// CORE-026 - Contract-only declarations for the independent identity/integrity tests.
//
// Scope and limits
// ----------------
// This is TEST HARNESS CODE. It is not linked into the ASI, it never touches GTA,
// hooks, memory or the ABI, and it does not describe a published provider: the
// CORE-025 prototype was unreleased when these tests were written. The types here
// state the evidence a coordination provider must supply before Police or
// Traffic may act on a driver, and every rule fails closed on unknown input.
//
// Independence: these tests include no production header. They drive the
// CoordinationPort interface below. The reference implementation shipped beside
// them is an independent restatement of the contract, used to prove that the
// checks can fail (see the mutation controls in core_026_tests.cpp).

#include <cstdint>
#include <memory>

namespace vcp::core026 {

// Engine-facing limits. The GTA pool reference carries a 7-bit generation, so
// identity must never rely on it alone (CORE-019/020 evidence audit).
constexpr std::uint16_t kSlotCapacity = 64;
constexpr std::uint8_t kGenerationFirst = 1;
constexpr std::uint8_t kGenerationLast = 126;
constexpr std::uint8_t kGenerationReserved = 127;          // never issued: fail closed
constexpr std::uint8_t kGenerationPeriod = kGenerationLast; // slot reuses before a generation repeats
constexpr std::uint64_t kCounterReserved = UINT64_MAX;      // reserved: fail closed before wrap
constexpr std::uint8_t kMaxGenerationWraps = 3;             // a slot is retired after this many wraps

// Every rejection is named so a caller can tell "we proved it is gone" from
// "we do not know what this is". Both are rejections; only one is evidence.
enum class Result : std::uint32_t {
    Ok = 0,
    InvalidArgument = 1,  // malformed or reserved identifier: cannot be evaluated
    UnknownSubject = 2,   // identity cannot be resolved at all
    AbsentSubject = 3,    // identity resolved and the entity is gone
    StaleIdentity = 4,    // resolved to a different lifetime (slot reuse / ABA)
    BatchMismatch = 5,    // batch token does not match the event or producer
    DuplicateEvent = 6,   // event already seen inside the batch
    IncompleteBatch = 7,  // accepted events do not cover the declared batch
    SequenceExhausted = 8,
    GenerationExhausted = 9,
    Replay = 10,           // producer presented events the consumer already has
    NoContinuity = 11,     // information continuity with the producer is lost
    Revoked = 12,          // authorization existed and was withdrawn
    Denied = 13,           // mission/script association vetoes the action
};

inline const char* to_string(Result r) {
    switch (r) {
    case Result::Ok: return "Ok";
    case Result::InvalidArgument: return "InvalidArgument";
    case Result::UnknownSubject: return "UnknownSubject";
    case Result::AbsentSubject: return "AbsentSubject";
    case Result::StaleIdentity: return "StaleIdentity";
    case Result::BatchMismatch: return "BatchMismatch";
    case Result::DuplicateEvent: return "DuplicateEvent";
    case Result::IncompleteBatch: return "IncompleteBatch";
    case Result::SequenceExhausted: return "SequenceExhausted";
    case Result::GenerationExhausted: return "GenerationExhausted";
    case Result::Replay: return "Replay";
    case Result::NoContinuity: return "NoContinuity";
    case Result::Revoked: return "Revoked";
    case Result::Denied: return "Denied";
    }
    return "Unrecognized";
}

inline bool rejected(Result r) { return r != Result::Ok; }

enum class Resource : std::uint8_t { Ped = 1, Vehicle = 2 };

// Three states, never two. "No driver observed" and "cannot tell" are different
// facts and a consumer must be able to separate them.
enum class Presence : std::uint8_t { Present = 1, Absent = 2, Unknown = 3 };

enum class ContinuityCause : std::uint8_t {
    EpochMismatch = 1,
    ChainChanged = 2,
    ProducerSilent = 3,
    IdentityUnresolvable = 4,
};

// A handle as the provider reports it: pool, slot, trusted generation and
// trusted lifetime epoch. The caller never supplies generation or epoch from
// itself; both come from the provider that owns the pool.
struct EntityRef {
    Resource resource = Resource::Ped;
    std::uint16_t slot = 0;
    std::uint8_t generation = 0;
    std::uint64_t epoch = 0;
};

inline bool operator==(const EntityRef& a, const EntityRef& b) {
    return a.resource == b.resource && a.slot == b.slot &&
           a.generation == b.generation && a.epoch == b.epoch;
}
inline bool operator!=(const EntityRef& a, const EntityRef& b) { return !(a == b); }

// Composite identity of one actor: the bare slot is never enough.
struct ActorKey {
    Resource resource = Resource::Ped;
    std::uint16_t slot = 0;
    std::uint8_t generation = 0;
    std::uint64_t epoch = 0;
    std::uint64_t subject = 0;
};

inline bool operator==(const ActorKey& a, const ActorKey& b) {
    return a.resource == b.resource && a.slot == b.slot &&
           a.generation == b.generation && a.epoch == b.epoch &&
           a.subject == b.subject;
}
inline bool operator!=(const ActorKey& a, const ActorKey& b) { return !(a == b); }

// Authorization handed back for a validated driver. Re-validate it at decision
// time: a positive observation is not a permanent permission.
struct ActorClaim {
    ActorKey vehicle{};
    ActorKey driver{};
    std::uint64_t claim = 0;
    std::uint64_t authority_epoch = 0;
    bool has_driver = false;
};

// One producer snapshot. Presence is asserted, never inferred here.
struct DriverObservation {
    EntityRef vehicle{};
    EntityRef driver{};
    Presence presence = Presence::Unknown;
    bool mission_veto = false;
    bool script_veto = false;
    std::uint64_t authority_epoch = 0;
};

// Batch framing. The identifiers are what bind an event to a producer and a
// generation; counts alone never prove completeness.
struct BatchToken {
    std::uint64_t producer_session = 0;
    std::uint64_t batch_id = 0;
    std::uint64_t authority_epoch = 0;
    std::uint64_t first_sequence = 0;
    std::uint32_t event_count = 0;
};

struct StreamEvent {
    std::uint64_t batch_id = 0;
    std::uint64_t authority_epoch = 0;
    std::uint64_t sequence = 0;
    std::uint32_t site = 0;
};

// The contract under test. A future CORE-025 implementation can be plugged in
// through PortFactory without editing any suite below.
class CoordinationPort {
public:
    virtual ~CoordinationPort() = default;

    // Establish a trusted lifetime. Must be strictly newer than the last one;
    // a lost epoch is never reclaimable.
    virtual Result rebind(std::uint64_t authority_epoch) = 0;

    // Producer announces an allocation or a release in a pool slot. The port
    // owns the generation; the caller only names the slot.
    virtual Result publish_allocation(Resource resource, std::uint16_t slot,
                                      std::uint64_t epoch, EntityRef& out) = 0;
    virtual Result publish_removal(const EntityRef& entity) = 0;

    virtual Result identify_driver(const DriverObservation& observation,
                                   ActorClaim& out) = 0;

    // Decision-time re-validation of a previously issued claim.
    virtual Result authorize(const ActorClaim& claim) const = 0;

    virtual Result begin_batch(const BatchToken& token) = 0;
    virtual Result submit_event(const StreamEvent& event) = 0;
    virtual Result commit_batch() = 0;

    virtual Result reconnect(std::uint64_t producer_session,
                             std::uint64_t authority_epoch,
                             std::uint64_t last_sequence) = 0;

    virtual Result invalidate_continuity(ContinuityCause cause) = 0;

    virtual std::uint64_t committed_sequence() const = 0;
    virtual std::uint64_t authority_epoch() const = 0;

    // Test-only: declare an already acknowledged stream position so exhaustion
    // limits are reachable without billions of events. Equivalent to having
    // committed every sequence up to and including `value`.
    virtual Result seed_committed_sequence(std::uint64_t value) = 0;
};

using PortFactory = std::unique_ptr<CoordinationPort> (*)();

} // namespace vcp::core026
