#pragma once

// CORE-046 — portable guard against conflicts between cooperative mods.
//
// Everything here is a host contract. It installs no hook, reads no game
// memory, writes nothing, and is not called by the ASI. It reuses the consent
// enum of CORE-041 (`vcp/coop_handoff.hpp`) instead of defining a second one.
//
// Three things stay separate on purpose: what the world shows (observe), what a
// mod wants (intend) and what actually gets written (apply). Only a credited
// result turns a write into "applied"; an uncertain result is never retried.
//
// Every capability that needs a native contract stays off: a mod that is not
// listed as a cooperative provider, or whose consent is not explicit, is
// treated as unknown, and unknown never enables anything.

#include <cstddef>
#include <cstdint>

#include "vcp/coop_handoff.hpp"

namespace vcp {

// Fixed budgets. No heap, no growth, no polling: the caller pushes events.
constexpr std::size_t kMaxProperties = 64;
constexpr std::size_t kMaxFeatures = 32;
constexpr std::size_t kMaxProviders = 8;

// A logical property (one engine value, one shared setting, ...). Opaque value.
struct PropertySpec {
    std::uint32_t owner_mod{0};      // 0 = nobody owns it
    bool authorship_accredited{false}; // restore requires an attributable contract
    std::uint8_t write_budget{4};    // attempts, including failures and uncertainty
};

enum class Outcome : std::uint8_t {
    Recorded = 0,
    Denied,      // not the owner, conflict, stale epoch, no consent
    Unchanged,   // intention already matches the base
    Apply,       // caller may perform the write now
    Applied,     // confirmed by the caller after the write
    Failed,      // write refused; the property is suspended
    Uncertain,   // write result unknown; the property is suspended, no retry
    Suspended,   // the property is not writable until explicit evidence
    Restored,    // previous base restored by an accredited author
};

enum class SuspendReason : std::uint8_t {
    None = 0,
    External,    // someone else changed the value
    Failed,
    Uncertain,
    Exhausted,   // write budget spent
    EpochChange, // evidence from the old epoch is void
    Revoked,     // consent withdrawn
};

struct Observation {
    std::uint32_t value{0};
    std::uint32_t revision{0};
    // False when no attributable revision contract exists. Restoration is then
    // refused instead of guessed from value equality.
    bool revision_accredited{false};
};

class CompatGuard {
public:
    static constexpr std::uint64_t kNoEpoch = 0;
    enum class State : std::uint8_t { Idle = 0, Pending, Suspended, Exhausted };
    enum class WriteResult : std::uint8_t { Success = 0, Failed, Unknown };

    // `properties` is copied into a fixed array. Returns false for a bad size or
    // a budget of zero.
    bool configure(const PropertySpec* properties, std::size_t count) noexcept;
    std::size_t propertyCount() const noexcept { return count_; }
    std::uint64_t epoch() const noexcept { return epoch_; }

    // A new epoch voids every base, revision and previous evidence, and drops
    // intentions that belonged to the old epoch.
    bool beginEpoch(std::uint64_t epoch) noexcept;

    // Explicit consent for a cooperative mod. Consent::Unknown disables writes
    // for every property that mod owns.
    bool setConsent(std::uint32_t mod, Consent consent) noexcept;
    Consent consentOf(std::uint32_t mod) const noexcept;

    // Observation event. An external change (a value the guard did not write)
    // suspends only the affected property.
    Outcome observe(std::size_t property, const Observation& observed) noexcept;

    // Intention. Validates consent, ownership, identity and epoch.
    Outcome intend(std::size_t property, std::uint32_t mod, std::uint32_t value) noexcept;

    // Decision to write. Revalidates consent, ownership, suspension and epoch,
    // and returns the value to write; never performs the write.
    Outcome evaluate(std::size_t property, std::uint32_t* value_out) noexcept;

    // Result of the write. Only a credited success becomes Applied. A failure or
    // an uncertain result suspends the property and is never retried.
    Outcome conclude(std::size_t property, WriteResult result) noexcept;

    // Dropping an intention keeps the suspension and the spent budget.
    Outcome withdraw(std::size_t property, std::uint32_t mod) noexcept;

    // Restoration requires accredited authorship, a suspended property whose
    // base is still known, and a confirmed write. Without authorship: abstain.
    Outcome restore(std::size_t property) noexcept;

    // Explicit evidence that the external writer is gone. Only this reactivates
    // a suspended property; a timer never does.
    Outcome resume(std::size_t property) noexcept;

    // Read-only state for tests and diagnostics.
    State stateOf(std::size_t property) const noexcept;
    SuspendReason reasonOf(std::size_t property) const noexcept;
    std::uint8_t budgetOf(std::size_t property) const noexcept;
    bool baseKnown(std::size_t property) const noexcept;
    std::uint32_t baseValue(std::size_t property) const noexcept;
    bool authorshipsCredited(std::size_t property) const noexcept;

    // Work accounting: one increment per event, none in idle.
    std::uint64_t events() const noexcept { return events_; }
    std::uint64_t writesAttempted() const noexcept { return writes_; }
    std::uint64_t refusals() const noexcept { return refusals_; }

private:
    struct Property {
        PropertySpec spec{};
        std::uint32_t base{0};
        std::uint32_t revision{0};
        bool base_known{false}; // the base matches the current world
        bool has_base{false};   // a base was ever adopted or written
        bool revision_accredited{false};
        bool intent{false};
        std::uint32_t intent_mod{0};
        std::uint32_t intent_value{0};
        bool seen_external{false};
        State state{State::Idle};
        SuspendReason reason{SuspendReason::None};
        std::uint8_t budget{0};
    };

    Property* at(std::size_t property) noexcept;
    const Property* at(std::size_t property) const noexcept;
    bool writableBy(const Property& property, std::uint32_t mod) const noexcept;
    Outcome suspend(Property& property, SuspendReason reason) noexcept;

    Property properties_[kMaxProperties]{};
    std::size_t count_{0};
    std::uint64_t epoch_{kNoEpoch};
    struct ConsentSlot {
        std::uint32_t mod{0};
        Consent consent{Consent::Unknown};
    } consents_[kMaxProviders]{};
    std::size_t consent_count_{0};
    std::uint64_t events_{0};
    std::uint64_t writes_{0};
    std::uint64_t refusals_{0};
};

// ---------------------------------------------------------------------------
// Preventive compatibility, per feature.
//
// A feature is enabled only when its own required capabilities are present in a
// provider with explicit consent. An incompatible optional dependency isolates
// that subfunction: the main feature keeps working. An absent manifest, an
// unknown provider or a changed version is not evidence of compatibility.
// ---------------------------------------------------------------------------

struct ProviderInfo {
    std::uint32_t mod{0};
    std::uint32_t capabilities{0};
    std::uint64_t generation{0};
    Consent consent{Consent::Unknown};
    bool present{false};
    std::uint32_t version{0};
};

struct FeatureSpec {
    std::uint32_t id{0};
    std::uint32_t provider_mod{0};            // who provides the feature
    std::uint32_t required_capabilities{0};
    std::uint32_t optional_dependency_mod{0}; // 0 = none
    std::uint32_t conflicts_with_mod{0};      // 0 = none
    bool primary{true};                       // false = subfunction only
};

enum class FeatureState : std::uint8_t {
    Enabled = 0,
    Disabled,  // not enough evidence or an explicit conflict
    Isolated,  // optional dependency unusable; the feature stays without it
};

enum class FeatureReason : std::uint8_t {
    None = 0,
    NoManifest,
    NoProvider,
    ConsentUnknown,
    MissingCapability,
    ConfirmedConflict,
    OptionalMissing,
    OptionalIncompatible,
};

struct FeatureDecision {
    FeatureState state{FeatureState::Disabled};
    FeatureReason reason{FeatureReason::NoManifest};
    // Optional dependency id actually available, or 0.
    std::uint32_t optional_available{0};
    bool allowed() const noexcept { return state != FeatureState::Disabled; }
};

class FeatureGate {
public:
    // Deterministic, allocation free, O(features * providers).
    FeatureDecision evaluate(const FeatureSpec& feature, const ProviderInfo* providers,
                             std::size_t count) const noexcept;

    // Re-evaluation trigger count: only real events increment it.
    std::uint64_t evaluations() const noexcept { return evaluations_; }
    void resetCounters() noexcept { evaluations_ = 0; }

private:
    mutable std::uint64_t evaluations_{0};
};

// Capability bits used by the cooperative manifests. They are project-defined,
// not read from the executable.
enum : std::uint32_t {
    kVcpCapTick = 1u << 0,
    kVcpCapRadarMap = 1u << 1,
    kVcpCapRadarMinimap = 1u << 2,
    kVcpCapRestart = 1u << 3,
    kVcpCapFuelState = 1u << 4,
    kVcpCapMissionGuard = 1u << 5,
};

} // namespace vcp
