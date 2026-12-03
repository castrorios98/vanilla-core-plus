#pragma once

#include "vcp/compat_abi.h"

#include <array>

namespace vcp::compat::abi {

// Symbolic measurements supplied by the isolated owner. No native addresses,
// live pointers, binary discovery or permission to modify any call site.
enum class HookNode { End, Original, Traffic, SilentPatch, Unknown };
using HookPath = std::array<HookNode, 4>;
using HookPaths = std::array<HookPath, 3>;

struct ChainProof {
    uint64_t revision{};
    uint32_t build{}, loader{};
    HookPaths paths{};
    HookNode publisher{};
    bool restartBoundary{};
};

class HookOwnership final {
public:
    // The synthetic manifest is reviewed once. A revision represents one
    // immutable observation on the serialized owner thread.
    explicit HookOwnership(ChainProof manifest) noexcept : manifest_(manifest) {}

    VcpAbiResult admit(const ChainProof& proof) noexcept {
        if (state_ != State::Idle) return VCP_ABI_BUSY;
        if (!proof.revision || proof.revision <= lastRevision_) return VCP_ABI_STALE;
        lastRevision_ = proof.revision;
        if (!matches(proof)) return VCP_ABI_CONFLICT;
        state_ = State::Connected;
        return VCP_ABI_OK;
    }

    bool allows(const ChainProof& proof) noexcept {
        if (state_ != State::Connected) return false;
        if (proof.revision == lastRevision_ && matches(proof)) return true;
        if (proof.revision > lastRevision_) lastRevision_ = proof.revision;
        suspend();
        return false;
    }

    void suspend() noexcept {
        if (state_ == State::Connected) state_ = State::Draining;
    }
    bool draining() const noexcept { return state_ == State::Draining; }
    void confirmRemoval(VcpAbiResult result) noexcept {
        if (draining() && result == VCP_ABI_OK) state_ = State::Idle;
    }

private:
    enum class State { Idle, Connected, Draining };

    bool matches(const ChainProof& proof) const noexcept {
        return proof.build == manifest_.build && proof.loader == manifest_.loader &&
               proof.publisher == HookNode::Traffic && proof.restartBoundary &&
               proof.paths == manifest_.paths;
    }

    const ChainProof manifest_;
    uint64_t lastRevision_{};
    State state_ = State::Idle;
};

} // namespace vcp::compat::abi
