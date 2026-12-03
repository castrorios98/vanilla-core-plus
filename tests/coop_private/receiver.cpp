#include "private_abi.h"
#include "prototypes/cooperative/coop_producer.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <thread>

namespace {

static_assert(static_cast<VcpAbiResult>(cop::R::Ok) == VCP_ABI_OK);
static_assert(static_cast<VcpAbiResult>(cop::R::Invalid) == VCP_ABI_INVALID);
static_assert(static_cast<VcpAbiResult>(cop::R::Absent) == VCP_ABI_ABSENT);
static_assert(static_cast<VcpAbiResult>(cop::R::Stale) == VCP_ABI_STALE);
static_assert(static_cast<VcpAbiResult>(cop::R::Busy) == VCP_ABI_BUSY);
static_assert(static_cast<VcpAbiResult>(cop::R::WrongThread) == VCP_ABI_WRONG_THREAD);
static_assert(static_cast<VcpAbiResult>(cop::R::Duplicate) == VCP_ABI_DUPLICATE);
static_assert(static_cast<VcpAbiResult>(cop::R::Capacity) == VCP_ABI_CAPACITY);
static_assert(static_cast<VcpAbiResult>(cop::R::Rejected) == VCP_ABI_REJECTED);
static_assert(cop::kAll == VCP_COOP_ALL_ROUTES);

VcpAbiResult result(cop::R code) noexcept {
    return static_cast<VcpAbiResult>(code);
}

cop::Grant model_grant(const VcpCoopGrant& g) noexcept {
    return {g.instance, g.profile, g.generation, g.revision, g.chain, g.coverage};
}

bool valid_identity(const VcpCoopGrant& g) noexcept {
    return g.instance && g.profile && g.generation && g.generation != UINT64_MAX &&
           g.revision && g.chain && g.publisher && g.publisher != UINT64_MAX;
}

bool same_grant(const VcpCoopGrant& a, const VcpCoopGrant& b) noexcept {
    return a.project == b.project && a.publisher == b.publisher &&
           model_grant(a) == model_grant(b);
}

class Receiver final {
public:
    VcpAbiResult configure(const VcpCoopGrant* grants, uint32_t count) noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (model_) return VCP_ABI_BUSY;
        if (!grants || !count || count > allowed_.size()) return VCP_ABI_INVALID;
        cop::Manifest manifest;
        for (uint32_t i = 0; i < count; ++i) {
            const auto& g = grants[i];
            if (!valid_identity(g) || g.project != VCP_ABI_PROJECT_TRAFFIC_AI ||
                g.coverage != VCP_COOP_ALL_ROUTES) return VCP_ABI_REJECTED;
            for (uint32_t j = 0; j < i; ++j) {
                if (same_grant(grants[j], g)) return VCP_ABI_DUPLICATE;
            }
            const auto m = model_grant(g);
            if (!manifest.has(m) && !manifest.add(m)) return VCP_ABI_CAPACITY;
        }
        std::copy_n(grants, count, allowed_.begin());
        allowedCount_ = count;
        model_.emplace(manifest);
        model_->set_sink(deliver, this);
        return VCP_ABI_OK;
    }

    VcpAbiResult link(const VcpCoopLink* request, uint32_t size,
                      VcpCoopLease* out, uint32_t outSize) noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (!request || !out) return VCP_ABI_INVALID;
        if (size < sizeof(*request) || outSize < sizeof(*out)) return VCP_ABI_BUFFER_TOO_SMALL;
        if (size != sizeof(*request) || request->struct_size != sizeof(*request) ||
            request->reserved || !request->callback || !valid_identity(request->grant)) {
            return VCP_ABI_INVALID;
        }
        const auto& g = request->grant;
        if (g.project != VCP_ABI_PROJECT_TRAFFIC_AI || g.coverage != VCP_COOP_ALL_ROUTES ||
            !model_ || !admitted(g)) return VCP_ABI_REJECTED;

        if (model_->source() == cop::Source::Draining) return VCP_ABI_BUSY;
        if (model_->source() == cop::Source::Cooperative) {
            if (!(model_grant(g) == activeGrant_)) return VCP_ABI_BUSY;
            if (g.publisher == lease_.publisher && request->callback == callback_ &&
                request->userdata == userdata_) return VCP_ABI_DUPLICATE;
            model_->revoke(cop::Why::Duplicate);
            return VCP_ABI_CONFLICT;
        }
        const auto grant = model_grant(g);
        if (auto code = model_->link(grant); code != cop::R::Ok) return result(code);
        if (auto code = model_->attach(); code != cop::R::Ok) {
            model_->revoke(cop::Why::Capacity);
            return result(code);
        }
        activeGrant_ = grant;
        lease_ = {g.generation, g.publisher};
        callback_ = request->callback;
        userdata_ = request->userdata;
        *out = lease_;
        return VCP_ABI_OK;
    }

    VcpAbiResult observe(VcpCoopLease lease, uint64_t profile, uint64_t revision,
                         uint64_t chain) noexcept {
        if (auto code = active(lease); code != VCP_ABI_OK) return code;
        const auto code = model_->observe(profile, chain, revision);
        return code == cop::R::Ok && model_->source() == cop::Source::Draining
                   ? static_cast<VcpAbiResult>(VCP_ABI_REJECTED) : result(code);
    }

    VcpAbiResult restart(VcpCoopLease lease) noexcept {
        if (auto code = active(lease); code != VCP_ABI_OK) return code;
        return result(model_->restart_notice());
    }

    VcpAbiResult world_usable(VcpCoopLease lease) noexcept {
        if (auto code = active(lease); code != VCP_ABI_OK) return code;
        return result(model_->world_usable());
    }

    VcpAbiResult tick(VcpCoopLease lease, uint64_t frame) noexcept {
        if (auto code = active(lease); code != VCP_ABI_OK) return code;
        if (!frame || frame == UINT64_MAX) return VCP_ABI_INVALID;
        frame_ = frame;
        deliveryFailed_ = false;
        dispatching_ = true;
        const auto code = model_->tick(frame);
        dispatching_ = false;
        if (deliveryFailed_ || code == cop::R::Capacity) {
            model_->revoke(deliveryFailed_ ? cop::Why::Operator : cop::Why::Capacity);
            if (deliveryFailed_) return VCP_ABI_REJECTED;
        }
        return result(code);
    }

    VcpAbiResult revoke(VcpCoopLease lease) noexcept {
        if (auto code = verify(lease); code != VCP_ABI_OK) return code;
        if (model_->source() == cop::Source::Draining) return VCP_ABI_OK;
        return result(model_->revoke(cop::Why::Operator));
    }

    VcpAbiResult detach(VcpCoopLease lease) noexcept {
        if (auto code = verify(lease); code != VCP_ABI_OK) return code;
        if (model_->source() != cop::Source::Draining) return VCP_ABI_BUSY;
        if (auto code = model_->detach(); code != cop::R::Ok) return result(code);
        lease_ = {};
        callback_ = nullptr;
        userdata_ = nullptr;
        return VCP_ABI_OK;
    }

private:
    VcpAbiResult guard() const noexcept {
        if (std::this_thread::get_id() != owner_) return VCP_ABI_WRONG_THREAD;
        return dispatching_ ? VCP_ABI_BUSY : VCP_ABI_OK;
    }

    VcpAbiResult verify(VcpCoopLease lease) const noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (!lease.generation || !lease.publisher) return VCP_ABI_INVALID;
        if (lease.generation != lease_.generation || lease.publisher != lease_.publisher) {
            return VCP_ABI_STALE;
        }
        return VCP_ABI_OK;
    }

    VcpAbiResult active(VcpCoopLease lease) const noexcept {
        if (auto code = verify(lease); code != VCP_ABI_OK) return code;
        return model_->source() == cop::Source::Cooperative ? VCP_ABI_OK : VCP_ABI_STALE;
    }

    bool admitted(const VcpCoopGrant& grant) const noexcept {
        const auto end = allowed_.begin() + allowedCount_;
        return std::any_of(allowed_.begin(), end,
                           [&grant](const auto& g) { return same_grant(g, grant); });
    }

    static void deliver(void* data, const cop::Event& source) noexcept {
        auto& self = *static_cast<Receiver*>(data);
        if (self.deliveryFailed_) return;
        uint32_t kind = VCP_COOP_TICK;
        if (source.site == cop::Site::Restart) {
            kind = source.epoch == 1 ? VCP_COOP_SESSION_START : VCP_COOP_RESTART;
        }
        const VcpCoopEvent event{sizeof(VcpCoopEvent), kind, self.lease_.generation,
                                 source.epoch, source.sequence, self.frame_};
        try {
            self.callback_(self.userdata_, &event);
        } catch (...) {
            self.deliveryFailed_ = true;
        }
    }

    const std::thread::id owner_ = std::this_thread::get_id();
    std::array<VcpCoopGrant, 8> allowed_{};
    std::size_t allowedCount_{};
    std::optional<cop::Producer> model_;
    cop::Grant activeGrant_{};
    VcpCoopLease lease_{};
    VcpCoopCallback callback_{};
    void* userdata_{};
    uint64_t frame_{};
    bool deliveryFailed_{};
    bool dispatching_{};
};

std::atomic<Receiver*> published{nullptr};

Receiver* receiver() noexcept {
    return published.load(std::memory_order_acquire);
}

VcpAbiResult VCP_ABI_CALL link(const VcpCoopLink* req, uint32_t size,
                              VcpCoopLease* out, uint32_t outSize) noexcept {
    auto* target = receiver();
    return target ? target->link(req, size, out, outSize) : VCP_ABI_REJECTED;
}
VcpAbiResult VCP_ABI_CALL observe(VcpCoopLease key, uint64_t p, uint64_t r, uint64_t c) noexcept {
    auto* target = receiver();
    return target ? target->observe(key, p, r, c) : VCP_ABI_ABSENT;
}
VcpAbiResult VCP_ABI_CALL restart(VcpCoopLease key) noexcept {
    auto* target = receiver();
    return target ? target->restart(key) : VCP_ABI_ABSENT;
}
VcpAbiResult VCP_ABI_CALL world_usable(VcpCoopLease key) noexcept {
    auto* target = receiver();
    return target ? target->world_usable(key) : VCP_ABI_ABSENT;
}
VcpAbiResult VCP_ABI_CALL tick(VcpCoopLease key, uint64_t frame) noexcept {
    auto* target = receiver();
    return target ? target->tick(key, frame) : VCP_ABI_ABSENT;
}
VcpAbiResult VCP_ABI_CALL revoke(VcpCoopLease key) noexcept {
    auto* target = receiver();
    return target ? target->revoke(key) : VCP_ABI_ABSENT;
}
VcpAbiResult VCP_ABI_CALL detach(VcpCoopLease key) noexcept {
    auto* target = receiver();
    return target ? target->detach(key) : VCP_ABI_ABSENT;
}

} // namespace

extern "C" VcpAbiResult VCP_ABI_CALL VcpCoopQuery(uint32_t major, uint32_t minMinor,
                                               VcpCoopApi* out, uint32_t size) noexcept {
    if (!out) return VCP_ABI_INVALID;
    if (size < sizeof(*out)) return VCP_ABI_BUFFER_TOO_SMALL;
    if (major != VCP_COOP_MAJOR || minMinor > VCP_COOP_MINOR) return VCP_ABI_VERSION;
    *out = {sizeof(VcpCoopApi), VCP_COOP_MAJOR, VCP_COOP_MINOR, 0,
            link, observe, restart, world_usable, tick, revoke, detach};
    return VCP_ABI_OK;
}

extern "C" VcpAbiResult VCP_ABI_CALL VcpCoopFixtureConfigure(const VcpCoopGrant* grants,
                                                          uint32_t count) noexcept {
    static std::mutex initialization;
    static std::optional<Receiver> state;
    const std::lock_guard lock(initialization);
    if (auto* existing = receiver()) return existing->configure(grants, count);

    state.emplace();
    const auto code = state->configure(grants, count);
    if (code == VCP_ABI_OK) {
        published.store(&*state, std::memory_order_release);
    } else {
        state.reset();
    }
    return code;
}
