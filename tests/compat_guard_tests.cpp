// CORE-046 — portable conflict prevention: authority, suspension, features.
// Host only. No game memory, no RenderWare, no ASI.

#include "vcp/compat_guard.hpp"

#include <cstdlib>
#include <iostream>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expression)                                                  \
    do {                                                                    \
        ++g_checks;                                                         \
        if (!(expression)) {                                                \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "   \
                      << #expression << '\n';                               \
            ++g_failures;                                                   \
        }                                                                   \
    } while (false)

using namespace vcp;

constexpr std::uint32_t kGas = 3;
constexpr std::uint32_t kOwner = 6;
constexpr std::uint32_t kPhysics = 7;

PropertySpec spec(std::uint32_t owner, std::uint8_t budget = 4,
                  bool authorship = false) {
    PropertySpec value{};
    value.owner_mod = owner;
    value.write_budget = budget;
    value.authorship_accredited = authorship;
    return value;
}

Observation seen(std::uint32_t value, std::uint32_t revision = 1,
                 bool credited = false) {
    Observation observation{};
    observation.value = value;
    observation.revision = revision;
    observation.revision_accredited = credited;
    return observation;
}

void authorityChecks() {
    CompatGuard guard;
    const PropertySpec specs[3] = {spec(kGas), spec(kOwner), spec(0)};
    VCP_CK(!guard.configure(nullptr, 3));
    VCP_CK(!guard.configure(specs, 0));
    PropertySpec zero_budget = spec(kGas, 0);
    VCP_CK(!guard.configure(&zero_budget, 1));
    VCP_CK(guard.configure(specs, 3));
    VCP_CK(guard.propertyCount() == 3);

    // No epoch, no consent: nothing is writable.
    VCP_CK(guard.intend(0, kGas, 10) == Outcome::Denied);
    VCP_CK(!guard.beginEpoch(0));
    VCP_CK(guard.beginEpoch(1));
    VCP_CK(!guard.beginEpoch(1));
    VCP_CK(guard.setConsent(kGas, Consent::Allowed));
    VCP_CK(!guard.setConsent(0, Consent::Allowed));
    VCP_CK(guard.consentOf(kOwner) == Consent::Unknown);
    VCP_CK(guard.consentOf(kGas) == Consent::Allowed);

    // Authority belongs to the owner.
    VCP_CK(guard.intend(0, kOwner, 10) == Outcome::Denied);
    VCP_CK(guard.intend(0, kGas, 10) == Outcome::Recorded);

    // Observation is separate: the base is what the world shows.
    VCP_CK(guard.observe(0, seen(5)) == Outcome::Recorded);
    VCP_CK(guard.baseKnown(0) && guard.baseValue(0) == 5);
    std::uint32_t value = 0;
    VCP_CK(guard.evaluate(0, &value) == Outcome::Apply && value == 10);
    VCP_CK(guard.conclude(0, CompatGuard::WriteResult::Success) == Outcome::Applied);
    VCP_CK(guard.baseValue(0) == 10);

    // A second mod cannot take an owned property.
    VCP_CK(guard.setConsent(kPhysics, Consent::Allowed));
    VCP_CK(guard.intend(0, kPhysics, 99) == Outcome::Denied);
    VCP_CK(guard.intend(2, kGas, 7) == Outcome::Recorded);  // unowned
    VCP_CK(guard.intend(2, kPhysics, 8) == Outcome::Denied); // contradiction
    VCP_CK(guard.withdraw(2, kGas) != Outcome::Denied);
    VCP_CK(guard.intend(2, kPhysics, 8) == Outcome::Recorded); // no owner, no rival
}

void revocationChecks() {
    CompatGuard guard;
    const PropertySpec specs[1] = {spec(kGas)};
    VCP_CK(guard.configure(specs, 1));
    VCP_CK(guard.setConsent(kGas, Consent::Allowed));
    VCP_CK(guard.beginEpoch(7));
    VCP_CK(guard.intend(0, kGas, 42) == Outcome::Recorded);
    // Consent withdrawn before the write: the decision is refused.
    VCP_CK(guard.setConsent(kGas, Consent::Unknown));
    std::uint32_t value = 0;
    VCP_CK(guard.evaluate(0, &value) == Outcome::Denied);
    VCP_CK(guard.intend(0, kGas, 43) == Outcome::Denied);
    VCP_CK(guard.setConsent(kGas, Consent::Denied));
    VCP_CK(guard.intend(0, kGas, 44) == Outcome::Denied);
    VCP_CK(guard.setConsent(kGas, Consent::Allowed));
    VCP_CK(guard.evaluate(0, &value) == Outcome::Apply && value == 42);
    // Withdraw validates the identity that recorded the intention.
    VCP_CK(guard.withdraw(0, kOwner) == Outcome::Denied);
    VCP_CK(guard.withdraw(0, kGas) == Outcome::Recorded);
}

void failureAndUncertaintyChecks() {
    CompatGuard guard;
    const PropertySpec specs[2] = {spec(kGas, 2), spec(kOwner, 2)};
    VCP_CK(guard.configure(specs, 2));
    VCP_CK(guard.setConsent(kGas, Consent::Allowed));
    VCP_CK(guard.setConsent(kOwner, Consent::Allowed));
    VCP_CK(guard.beginEpoch(3));
    VCP_CK(guard.observe(0, seen(1)) == Outcome::Recorded);
    VCP_CK(guard.intend(0, kGas, 2) == Outcome::Recorded);
    std::uint32_t value = 0;
    VCP_CK(guard.evaluate(0, &value) == Outcome::Apply);
    VCP_CK(guard.conclude(0, CompatGuard::WriteResult::Failed) == Outcome::Suspended);
    VCP_CK(guard.stateOf(0) == CompatGuard::State::Suspended);
    VCP_CK(guard.reasonOf(0) == SuspendReason::Failed);
    VCP_CK(guard.budgetOf(0) == 1);
    // A failure is not retried automatically.
    VCP_CK(guard.evaluate(0, &value) == Outcome::Suspended);
    VCP_CK(guard.intend(0, kGas, 3) == Outcome::Suspended);

    // Unknown outcome: never treated as applied, never retried.
    VCP_CK(guard.resume(0) == Outcome::Recorded);
    VCP_CK(guard.intend(0, kGas, 3) == Outcome::Recorded);
    VCP_CK(guard.evaluate(0, &value) == Outcome::Apply && value == 3);
    VCP_CK(guard.conclude(0, CompatGuard::WriteResult::Unknown) == Outcome::Suspended);
    VCP_CK(guard.reasonOf(0) == SuspendReason::Uncertain);
    VCP_CK(!guard.baseKnown(0));
    VCP_CK(guard.intend(0, kGas, 4) == Outcome::Suspended);

    // Budget saturation: attempts run out and the property stays blocked.
    VCP_CK(guard.resume(1) == Outcome::Denied); // not suspended: no evidence path
    VCP_CK(guard.observe(1, seen(0)) == Outcome::Recorded);
    VCP_CK(guard.intend(1, kOwner, 9) == Outcome::Recorded);
    VCP_CK(guard.evaluate(1, &value) == Outcome::Apply);
    VCP_CK(guard.conclude(1, CompatGuard::WriteResult::Failed) == Outcome::Suspended);
    VCP_CK(guard.budgetOf(1) == 1);
    // Evidence grants one fresh attempt, not the whole budget again.
    VCP_CK(guard.resume(1) == Outcome::Recorded);
    VCP_CK(guard.budgetOf(1) == 1);
    VCP_CK(guard.intend(1, kOwner, 10) == Outcome::Recorded);
    VCP_CK(guard.evaluate(1, &value) == Outcome::Apply);
    VCP_CK(guard.conclude(1, CompatGuard::WriteResult::Failed) == Outcome::Suspended);
    VCP_CK(guard.budgetOf(1) == 0);
    VCP_CK(guard.evaluate(1, &value) == Outcome::Suspended);
}

void externalChangeChecks() {
    CompatGuard guard;
    const PropertySpec specs[2] = {spec(kGas, 4, true), spec(kOwner)};
    VCP_CK(guard.configure(specs, 2));
    VCP_CK(guard.setConsent(kGas, Consent::Allowed));
    VCP_CK(guard.setConsent(kOwner, Consent::Allowed));
    VCP_CK(guard.beginEpoch(11));
    VCP_CK(guard.observe(0, seen(100, 5, true)) == Outcome::Recorded);
    VCP_CK(guard.observe(1, seen(200, 5, true)) == Outcome::Recorded);
    VCP_CK(guard.intend(0, kGas, 150) == Outcome::Recorded);
    std::uint32_t value = 0;
    VCP_CK(guard.evaluate(0, &value) == Outcome::Apply);
    VCP_CK(guard.conclude(0, CompatGuard::WriteResult::Success) == Outcome::Applied);

    // An external writer changes the value: only that property is suspended.
    VCP_CK(guard.observe(0, seen(120, 6, true)) == Outcome::Suspended);
    VCP_CK(guard.reasonOf(0) == SuspendReason::External);
    VCP_CK(guard.stateOf(1) == CompatGuard::State::Idle);
    VCP_CK(guard.intend(0, kGas, 130) == Outcome::Suspended);
    VCP_CK(guard.intend(1, kOwner, 210) == Outcome::Recorded);
    // The last base is kept, but our own write had no accredited revision, so a
    // restore cannot be attributed and is refused.
    VCP_CK(guard.restore(0) == Outcome::Suspended);

    // A new intention does not prove the external writer is gone, and property 1
    // has no accredited authorship at all.
    VCP_CK(guard.stateOf(0) == CompatGuard::State::Suspended);
    VCP_CK(guard.restore(1) == Outcome::Suspended);

    // A fresh credited base, then an external change, allows a restore: the write
    // must still be confirmed like any other.
    VCP_CK(guard.observe(0, seen(300, 7, true)) == Outcome::Recorded);
    VCP_CK(guard.baseValue(0) == 300);
    VCP_CK(guard.observe(0, seen(320, 8, true)) == Outcome::Suspended);
    VCP_CK(guard.restore(0) == Outcome::Apply);
    VCP_CK(guard.conclude(0, CompatGuard::WriteResult::Success) == Outcome::Applied);
    VCP_CK(guard.baseValue(0) == 300);

    // ABA: the value comes back to the recorded base without a credited
    // revision. Equality alone does not authorize a restore.
    VCP_CK(guard.observe(1, seen(999, 9, true)) == Outcome::Suspended);
    VCP_CK(guard.observe(1, seen(200, 10, false)) == Outcome::Recorded);
    VCP_CK(guard.baseValue(1) == 200);
    VCP_CK(guard.restore(1) == Outcome::Suspended);
}

void epochChecks() {
    CompatGuard guard;
    const PropertySpec specs[1] = {spec(kGas)};
    VCP_CK(guard.configure(specs, 1));
    VCP_CK(guard.setConsent(kGas, Consent::Allowed));
    VCP_CK(guard.beginEpoch(20));
    VCP_CK(guard.observe(0, seen(1, 1, true)) == Outcome::Recorded);
    VCP_CK(guard.intend(0, kGas, 2) == Outcome::Recorded);
    VCP_CK(guard.beginEpoch(21));
    VCP_CK(!guard.baseKnown(0));
    std::uint32_t value = 0;
    VCP_CK(guard.evaluate(0, &value) == Outcome::Denied); // intention dropped
    VCP_CK(guard.intend(0, kGas, 3) == Outcome::Recorded);
    VCP_CK(guard.observe(0, seen(1, 2, true)) == Outcome::Recorded);
    VCP_CK(guard.evaluate(0, &value) == Outcome::Apply && value == 3);
    VCP_CK(guard.events() > 0 && guard.writesAttempted() == 1);
}

void featureChecks() {
    FeatureGate gate;
    FeatureSpec fuel{};
    fuel.id = 1;
    fuel.provider_mod = kGas;
    fuel.required_capabilities = kVcpCapTick | kVcpCapFuelState;

    ProviderInfo providers[3]{};
    FeatureSpec anonymous = fuel;
    anonymous.provider_mod = 0;
    VCP_CK(gate.evaluate(anonymous, providers, 0).reason == FeatureReason::NoManifest);
    VCP_CK(!gate.evaluate(anonymous, providers, 0).allowed());
    VCP_CK(gate.evaluate(fuel, providers, 0).reason == FeatureReason::NoProvider);

    providers[0].mod = kGas;
    providers[0].present = true;
    providers[0].capabilities = kVcpCapTick;            // fuel capability missing
    providers[0].consent = Consent::Allowed;
    VCP_CK(gate.evaluate(fuel, providers, 1).reason == FeatureReason::MissingCapability);
    providers[0].capabilities = kVcpCapTick | kVcpCapFuelState;
    VCP_CK(gate.evaluate(fuel, providers, 1).state == FeatureState::Enabled);

    // Consent unknown or denied keeps the feature off.
    providers[0].consent = Consent::Unknown;
    VCP_CK(gate.evaluate(fuel, providers, 1).reason == FeatureReason::ConsentUnknown);
    providers[0].consent = Consent::Denied;
    VCP_CK(!gate.evaluate(fuel, providers, 1).allowed());
    providers[0].consent = Consent::Allowed;

    // Declared conflict disables only this feature.
    FeatureSpec radar = fuel;
    radar.id = 2;
    radar.required_capabilities = kVcpCapTick;
    FeatureSpec guarded = fuel;
    guarded.id = 3;
    guarded.conflicts_with_mod = kPhysics;
    providers[1].mod = kPhysics;
    providers[1].present = true;
    providers[1].consent = Consent::Allowed;
    VCP_CK(gate.evaluate(guarded, providers, 2).reason == FeatureReason::ConfirmedConflict);
    VCP_CK(gate.evaluate(radar, providers, 2).state == FeatureState::Enabled);

    // Optional dependency: missing isolates, incompatible isolates, present works.
    FeatureSpec optional = radar;
    optional.id = 4;
    optional.optional_dependency_mod = kOwner;
    FeatureDecision decision = gate.evaluate(optional, providers, 2);
    VCP_CK(decision.state == FeatureState::Isolated &&
           decision.reason == FeatureReason::OptionalMissing && decision.allowed());
    VCP_CK(decision.optional_available == 0);

    providers[2].mod = kOwner;
    providers[2].present = true;
    providers[2].consent = Consent::Unknown; // late but not consented
    decision = gate.evaluate(optional, providers, 3);
    VCP_CK(decision.state == FeatureState::Isolated &&
           decision.reason == FeatureReason::OptionalIncompatible);
    providers[2].consent = Consent::Allowed;
    decision = gate.evaluate(optional, providers, 3);
    VCP_CK(decision.state == FeatureState::Enabled && decision.optional_available == kOwner);

    // Removal of a provider is re-evaluated: no stale "enabled".
    providers[0].present = false;
    VCP_CK(gate.evaluate(radar, providers, 3).reason == FeatureReason::NoProvider);
    VCP_CK(gate.evaluations() >= 10);

    // Unknown provider is not a confirmed incompatibility.
    FeatureSpec unknown_owner = radar;
    unknown_owner.provider_mod = 999;
    VCP_CK(gate.evaluate(unknown_owner, providers, 3).reason == FeatureReason::NoProvider);
}

} // namespace

int main() {
    authorityChecks();
    revocationChecks();
    failureAndUncertaintyChecks();
    externalChangeChecks();
    epochChecks();
    featureChecks();

    if (g_failures != 0) {
        std::cerr << "CORE-046: " << g_failures << " failed of " << g_checks << " checks\n";
        return EXIT_FAILURE;
    }
    std::cout << "CORE-046: ok - " << g_checks << " checks, 0 failed\n";
    std::cout << "sizeof(CompatGuard)=" << sizeof(vcp::CompatGuard)
              << " sizeof(FeatureGate)=" << sizeof(vcp::FeatureGate) << '\n';
    return EXIT_SUCCESS;
}
