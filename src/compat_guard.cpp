#include "vcp/compat_guard.hpp"

namespace vcp {
namespace {

// Explicit evidence grants exactly one fresh attempt, never the full budget.
constexpr std::uint8_t kEvidenceBudget = 1;

} // namespace

CompatGuard::Property* CompatGuard::at(std::size_t property) noexcept {
    return property < count_ ? &properties_[property] : nullptr;
}

const CompatGuard::Property* CompatGuard::at(std::size_t property) const noexcept {
    return property < count_ ? &properties_[property] : nullptr;
}

bool CompatGuard::configure(const PropertySpec* properties, std::size_t count) noexcept {
    if (!properties || count == 0 || count > kMaxProperties) return false;
    for (std::size_t i = 0; i < count; ++i) {
        if (properties[i].write_budget == 0) return false;
    }
    for (auto& slot : properties_) slot = Property{};
    for (auto& consent : consents_) consent = ConsentSlot{};
    for (std::size_t i = 0; i < count; ++i) {
        properties_[i].spec = properties[i];
        properties_[i].budget = properties[i].write_budget;
    }
    count_ = count;
    consent_count_ = 0;
    epoch_ = kNoEpoch;
    events_ = 0;
    writes_ = 0;
    refusals_ = 0;
    return true;
}

bool CompatGuard::beginEpoch(std::uint64_t epoch) noexcept {
    if (epoch == kNoEpoch || epoch == epoch_) return false;
    epoch_ = epoch;
    for (std::size_t i = 0; i < count_; ++i) {
        Property& property = properties_[i];
        // Evidence from the old world is void. The spent budget is kept: a new
        // epoch is not a licence to retry.
        property.base_known = false;
        property.has_base = false;
        property.revision = 0;
        property.revision_accredited = false;
        property.intent = false;
        property.intent_mod = 0;
        property.intent_value = 0;
        property.seen_external = false;
        property.state = State::Idle;
        property.reason = SuspendReason::None;
    }
    return true;
}

bool CompatGuard::setConsent(std::uint32_t mod, Consent consent) noexcept {
    if (mod == 0) return false;
    for (std::size_t i = 0; i < consent_count_; ++i) {
        if (consents_[i].mod != mod) continue;
        consents_[i].consent = consent;
        return true;
    }
    if (consent_count_ == kMaxProviders) return false;
    consents_[consent_count_].mod = mod;
    consents_[consent_count_].consent = consent;
    ++consent_count_;
    return true;
}

Consent CompatGuard::consentOf(std::uint32_t mod) const noexcept {
    for (std::size_t i = 0; i < consent_count_; ++i) {
        if (consents_[i].mod == mod) return consents_[i].consent;
    }
    return Consent::Unknown; // no manifest, no consent
}

bool CompatGuard::writableBy(const Property& property, std::uint32_t mod) const noexcept {
    if (mod == 0) return false;
    if (consentOf(mod) != Consent::Allowed) return false;
    return property.spec.owner_mod == 0 || property.spec.owner_mod == mod;
}

Outcome CompatGuard::suspend(Property& property, SuspendReason reason) noexcept {
    property.state = State::Suspended;
    property.reason = reason;
    return Outcome::Suspended;
}

Outcome CompatGuard::observe(std::size_t property_index,
                                          const Observation& observed) noexcept {
    Property* property = at(property_index);
    if (!property) return Outcome::Denied;
    ++events_;

    if (property->base_known && observed.value != property->base) {
        // Someone else changed the value. Only this property is affected, and a
        // later intention is not proof that the external writer is gone. The
        // last base and its accredited revision are kept: they are the only
        // evidence that could justify a restore.
        property->seen_external = true;
        property->base_known = false;
        return suspend(*property, SuspendReason::External);
    }

    if (!property->base_known) {
        // Adopt the observation as the new base, but a suspended property stays
        // suspended until explicit evidence.
        property->base = observed.value;
        property->revision = observed.revision;
        property->revision_accredited = observed.revision_accredited;
        property->base_known = true;
        property->has_base = true;
        if (property->state == State::Idle && property->intent) {
            property->state = State::Pending;
        }
        return Outcome::Recorded;
    }

    if (observed.revision_accredited) {
        property->revision = observed.revision;
        property->revision_accredited = true;
    }
    return Outcome::Unchanged;
}

Outcome CompatGuard::intend(std::size_t property_index, std::uint32_t mod,
                                         std::uint32_t value) noexcept {
    Property* property = at(property_index);
    if (!property) return Outcome::Denied;
    ++events_;
    if (epoch_ == kNoEpoch || !writableBy(*property, mod)) {
        ++refusals_;
        return Outcome::Denied;
    }
    if (property->state == State::Suspended || property->state == State::Exhausted) {
        ++refusals_;
        return Outcome::Suspended;
    }
    if (property->intent && property->intent_mod != mod && property->intent_value != value) {
        // Two cooperative mods want different values on the same property. The
        // first intention stays, the contradictory one is refused.
        ++refusals_;
        return Outcome::Denied;
    }
    if (property->base_known && property->base == value) {
        property->intent = false;
        property->state = State::Idle;
        return Outcome::Unchanged;
    }
    property->intent = true;
    property->intent_mod = mod;
    property->intent_value = value;
    property->state = State::Pending;
    return Outcome::Recorded;
}

Outcome CompatGuard::evaluate(std::size_t property_index,
                                           std::uint32_t* value_out) noexcept {
    Property* property = at(property_index);
    if (!property || !value_out) return Outcome::Denied;
    ++events_;
    // Consent, ownership, epoch and suspension are revalidated here, not trusted
    // from the moment the intention was recorded.
    if (epoch_ == kNoEpoch || !property->intent || !writableBy(*property, property->intent_mod)) {
        ++refusals_;
        return Outcome::Denied;
    }
    if (property->state != State::Pending) {
        // A suspended property reports the suspension, not a generic refusal.
        ++refusals_;
        const bool blocked = property->state == State::Suspended ||
                             property->state == State::Exhausted;
        return blocked ? Outcome::Suspended : Outcome::Denied;
    }
    if (property->base_known && property->base == property->intent_value) {
        property->intent = false;
        property->state = State::Idle;
        return Outcome::Unchanged;
    }
    if (property->budget == 0) {
        property->state = State::Exhausted;
        property->reason = SuspendReason::Exhausted;
        ++refusals_;
        return Outcome::Suspended;
    }
    --property->budget;
    ++writes_;
    *value_out = property->intent_value;
    return Outcome::Apply;
}

Outcome CompatGuard::conclude(std::size_t property_index,
                                           WriteResult result) noexcept {
    Property* property = at(property_index);
    if (!property) return Outcome::Denied;
    ++events_;
    if (!property->intent) {
        ++refusals_;
        return Outcome::Denied;
    }
    if (result == WriteResult::Success) {
        // Only a credited success updates the base.
        property->base = property->intent_value;
        property->base_known = true;
        property->has_base = true;
        property->revision_accredited = false; // the new revision is unknown here
        property->revision = 0;
        property->intent = false;
        property->state = State::Idle;
        property->reason = SuspendReason::None;
        return Outcome::Applied;
    }
    if (result == WriteResult::Failed) return suspend(*property, SuspendReason::Failed);
    // Unknown outcome: the base is no longer trustworthy and the write is never
    // retried from here. Authorship of the base is void, so no restore either.
    property->base_known = false;
    property->has_base = false;
    property->revision = 0;
    property->revision_accredited = false;
    return suspend(*property, SuspendReason::Uncertain);
}

Outcome CompatGuard::withdraw(std::size_t property_index,
                                           std::uint32_t mod) noexcept {
    Property* property = at(property_index);
    if (!property) return Outcome::Denied;
    ++events_;
    if (epoch_ == kNoEpoch || !property->intent || property->intent_mod != mod) {
        ++refusals_;
        return Outcome::Denied;
    }
    // Dropping the intention keeps the suspension and the spent budget.
    property->intent = false;
    property->intent_mod = 0;
    property->intent_value = 0;
    if (property->state == State::Pending) property->state = State::Idle;
    return Outcome::Recorded;
}

Outcome CompatGuard::restore(std::size_t property_index) noexcept {
    Property* property = at(property_index);
    if (!property) return Outcome::Denied;
    ++events_;
    // Restoration needs an attributable author and an attributable revision.
    // Value equality alone does not prove ownership and does not catch ABA.
    if (!property->spec.authorship_accredited || !property->revision_accredited ||
        property->revision == 0 || !property->has_base) {
        ++refusals_;
        return Outcome::Suspended;
    }
    if (property->state != State::Suspended) {
        ++refusals_;
        return Outcome::Denied;
    }
    if (property->budget == 0) {
        property->state = State::Exhausted;
        property->reason = SuspendReason::Exhausted;
        ++refusals_;
        return Outcome::Suspended;
    }
    --property->budget;
    ++writes_;
    property->intent = true;
    property->intent_mod = property->spec.owner_mod;
    property->intent_value = property->base;
    property->state = State::Pending;
    return Outcome::Apply;
}

Outcome CompatGuard::resume(std::size_t property_index) noexcept {
    Property* property = at(property_index);
    if (!property) return Outcome::Denied;
    ++events_;
    if (property->state != State::Suspended && property->state != State::Exhausted) {
        ++refusals_;
        return Outcome::Denied;
    }
    // Only explicit evidence reaches this point. One fresh attempt is granted;
    // the old budget is not silently restored.
    property->state = property->intent ? State::Pending : State::Idle;
    property->reason = SuspendReason::None;
    property->budget = kEvidenceBudget;
    return Outcome::Recorded;
}

CompatGuard::State CompatGuard::stateOf(std::size_t property_index) const noexcept {
    const Property* property = at(property_index);
    return property ? property->state : State::Idle;
}

SuspendReason CompatGuard::reasonOf(std::size_t property_index) const noexcept {
    const Property* property = at(property_index);
    return property ? property->reason : SuspendReason::None;
}

std::uint8_t CompatGuard::budgetOf(std::size_t property_index) const noexcept {
    const Property* property = at(property_index);
    return property ? property->budget : 0;
}

bool CompatGuard::baseKnown(std::size_t property_index) const noexcept {
    const Property* property = at(property_index);
    return property && property->base_known;
}

std::uint32_t CompatGuard::baseValue(std::size_t property_index) const noexcept {
    const Property* property = at(property_index);
    return property ? property->base : 0;
}

bool CompatGuard::authorshipsCredited(std::size_t property_index) const noexcept {
    const Property* property = at(property_index);
    return property && property->spec.authorship_accredited;
}

FeatureDecision FeatureGate::evaluate(const FeatureSpec& feature, const ProviderInfo* providers,
                                      std::size_t count) const noexcept {
    ++evaluations_;
    FeatureDecision decision{};
    if (feature.provider_mod == 0) {
        decision.reason = FeatureReason::NoManifest;
        return decision;
    }
    const ProviderInfo* owner = nullptr;
    const ProviderInfo* optional = nullptr;
    const ProviderInfo* rival = nullptr;
    for (std::size_t i = 0; i < count; ++i) {
        const ProviderInfo& provider = providers[i];
        if (!provider.present || provider.mod == 0) continue;
        if (provider.mod == feature.provider_mod && !owner) owner = &provider;
        if (feature.optional_dependency_mod != 0 && provider.mod == feature.optional_dependency_mod) {
            optional = &provider;
        }
        if (feature.conflicts_with_mod != 0 && provider.mod == feature.conflicts_with_mod) {
            rival = &provider;
        }
    }
    if (!owner) {
        decision.reason = FeatureReason::NoProvider;
        return decision;
    }
    if (owner->consent != Consent::Allowed) {
        // Unknown consent is not permission.
        decision.reason = FeatureReason::ConsentUnknown;
        return decision;
    }
    if ((feature.required_capabilities & owner->capabilities) != feature.required_capabilities) {
        decision.reason = FeatureReason::MissingCapability;
        return decision;
    }
    if (rival && rival->consent == Consent::Allowed) {
        // A declared conflict only disables the affected feature.
        decision.reason = FeatureReason::ConfirmedConflict;
        return decision;
    }
    if (feature.optional_dependency_mod != 0) {
        if (!optional) {
            // Isolation, not failure: the main feature keeps working.
            decision.state = FeatureState::Isolated;
            decision.reason = FeatureReason::OptionalMissing;
            return decision;
        }
        if (optional->consent != Consent::Allowed) {
            decision.state = FeatureState::Isolated;
            decision.reason = FeatureReason::OptionalIncompatible;
            return decision;
        }
        decision.optional_available = optional->mod;
    }
    decision.state = FeatureState::Enabled;
    decision.reason = FeatureReason::None;
    return decision;
}

} // namespace vcp
