#pragma once
// CORE-041: portable policy model for the cooperative handoff between
// Vehicle Physics, Gas Station and Car Owner.
//
// This is NOT a hook, NOT an ABI and NOT an accreditation. It reads no game
// state and every capability is disabled by default. Fuel level and mission
// state have no accredited contract in this repository (issue #40 lists the
// field evidence only: 10 damage events, 4 switch-offs on exit, 0 recorded
// switch-ons). A caller must therefore supply the facts and must treat
// "Unknown" as "do not act"; a missing value never becomes permission.
#include <cstdint>

namespace vcp {

enum class Consent : std::uint8_t {
    // No usable fact: the caller must keep vanilla behaviour.
    Unknown = 0,
    Allowed,
    Denied,
};

enum class Denial : std::uint8_t {
    None = 0,
    Absent,     // no cooperating provider for this project
    FuelZero,   // tank empty: never request ignition
    Mission,    // scripted/mission context: vanilla behaviour wins
    Conflict,   // another provider owns the site
};

struct HandoffFacts {
    bool provider_present = false;
    bool fuel_known = false;
    bool fuel_zero = false;
    bool mission_protected = false;
    bool conflict = false;
};

struct HandoffDecision {
    Consent consent = Consent::Unknown;
    Denial denial = Denial::None;
    bool allows_action() const noexcept { return consent == Consent::Allowed; }
};

// Pure and ordered. Conflict and absence first, then mission protection, then
// the fuel facts. An unknown fuel leaves the decision Unknown, not Allowed.
constexpr HandoffDecision decide_handoff(const HandoffFacts& facts) noexcept {
    if (facts.conflict) return {Consent::Denied, Denial::Conflict};
    if (!facts.provider_present) return {Consent::Denied, Denial::Absent};
    if (facts.mission_protected) return {Consent::Denied, Denial::Mission};
    if (!facts.fuel_known) return {Consent::Unknown, Denial::None};
    if (facts.fuel_zero) return {Consent::Denied, Denial::FuelZero};
    return {Consent::Allowed, Denial::None};
}

// Capability switches for a future native adapter. All off: host validation of
// project-scoped discovery is not adoption by Physics, Gas Station or Car Owner,
// and no fuel or mission contract is accredited. See docs/FREEBUFF-CORE-041.md.
struct CooperatingCapabilities {
    bool provider_selection = false;
    bool fuel_state_handoff = false;
    bool ignition_request = false;
    bool mission_override = false;
};

constexpr CooperatingCapabilities kDisabledCapabilities{};

constexpr bool any_capability_enabled(const CooperatingCapabilities& caps) noexcept {
    return caps.provider_selection || caps.fuel_state_handoff || caps.ignition_request ||
           caps.mission_override;
}

static_assert(!any_capability_enabled(kDisabledCapabilities),
              "CORE-041 ships with every cooperative capability disabled");

} // namespace vcp
