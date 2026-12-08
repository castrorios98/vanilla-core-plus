#include "vcp/pool_expansion.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace vcp {
namespace {

bool isPowerOfTwo(std::uint64_t v) {
    return v != 0 && (v & (v - 1)) == 0;
}

bool mulOverflow(std::uint64_t a, std::uint64_t b, std::uint64_t& out) {
    if (a != 0 && b > (std::numeric_limits<std::uint64_t>::max)() / a) return true;
    out = a * b;
    return false;
}

bool addOverflow(std::uint64_t a, std::uint64_t b, std::uint64_t& out) {
    if (a > (std::numeric_limits<std::uint64_t>::max)() - b) return true;
    out = a + b;
    return false;
}

bool validCallbacks(const PoolExpansionCallbacks& cb) {
    return cb.acquire_reader_exclusion && cb.release_reader_exclusion && cb.allocate_storage &&
           cb.free_storage && cb.pre_register_expansion && cb.rollback_registration &&
           cb.commit_registration && cb.read_bytes && cb.write_bytes;
}


constexpr unsigned kBusy = 1;
constexpr unsigned kSealed = 2;
constexpr unsigned kUncertain = 4;
constexpr unsigned kPublished = 8;
std::atomic<unsigned> lifecycle{0};

struct TerminalRecord {
    std::uint32_t pool = 0;
    std::uint64_t lease = 0;
    std::uint64_t storage = 0;
    std::uint64_t registration = 0;
    bool quarantined = false;
    std::vector<PoolPatchJournalEntry> journal;
};

// This host-only registry lives outside individual transaction handles.
// Both published and quarantined ranges survive the transaction handle.
// Entries are accessed only while the process-wide transaction is reserved.
std::array<TerminalRecord, PoolExpansion::kQuarantineSlots> terminal_records;

struct TransactionReservation {
    ~TransactionReservation() { lifecycle.fetch_and(~kBusy); }
};

bool overlapsAttempt(const TerminalRecord& record, const std::vector<PoolPatch>& patches) noexcept {
    for (const auto& entry : record.journal) {
        // A registration/publication failure can affect the entire submitted plan.
        const auto end = entry.address + entry.original.size();
        for (const auto& patch : patches) {
            if (patch.address < end && entry.address < patch.address + patch.expected_original.size()) {
                return true;
            }
        }
    }
    return false;
}

bool releaseLease(TerminalRecord& record, const PoolExpansionCallbacks& cb) noexcept {
    try {
        if (!cb.release_reader_exclusion(record.pool, record.lease, cb.ctx)) return false;
        record.lease = 0;
        return true;
    } catch (...) {
        return false;
    }
}

bool cleanup(TerminalRecord& record, const PoolExpansionCallbacks& cb) noexcept {
    try {
        if (record.registration != 0) {
            cb.rollback_registration(record.pool, record.registration, cb.ctx);
            record.registration = 0;
        }
        if (record.storage != 0) {
            cb.free_storage(record.storage, cb.ctx);
            record.storage = 0;
        }
    } catch (...) {
        // A failing callback may have acted. Preserve the record and stop here.
        return false;
    }
    return releaseLease(record, cb);
}

bool rollbackWrites(TerminalRecord& record, std::vector<std::uint8_t>& scratch,
                    const PoolExpansionCallbacks& cb) noexcept {
    try {
        for (auto it = record.journal.rbegin(); it != record.journal.rend(); ++it) {
            const auto& entry = *it;
            if (!entry.written_ok) continue;
            const auto bytes = entry.original.size();
            if (!cb.read_bytes(entry.address, scratch.data(), bytes, cb.ctx)) return false;
            if (std::equal(entry.original.begin(), entry.original.end(), scratch.begin())) continue;
            for (std::size_t i = 0; i < bytes; ++i) {
                if (scratch[i] != entry.original[i] && scratch[i] != entry.written[i]) return false;
            }
            if (!cb.write_bytes(entry.address, entry.original.data(), bytes, cb.ctx) ||
                !cb.read_bytes(entry.address, scratch.data(), bytes, cb.ctx) ||
                !std::equal(entry.original.begin(), entry.original.end(), scratch.begin())) {
                return false;
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

bool PoolExpansion::sealForShutdown() noexcept {
    return (lifecycle.fetch_or(kSealed) & (kBusy | kUncertain | kPublished)) == 0;
}

PoolExpandStatus PoolExpansion::validateRequest(const PoolExpansionRequest& request,
                                                const std::vector<PoolPatch>& patches,
                                                std::uint64_t& old_bytes,
                                                std::uint64_t& new_bytes) const {
    old_bytes = 0;
    new_bytes = 0;
    if (request.pool_id == 0) return PoolExpandStatus::InvalidRequest;
    if (request.original_capacity == 0 || request.requested_capacity == 0 ||
        request.element_size == 0) {
        return PoolExpandStatus::InvalidRequest;
    }
    if (request.requested_capacity <= request.original_capacity) {
        return PoolExpandStatus::InvalidRequest;
    }
    const std::uint64_t align = request.alignment == 0 ? 1 : request.alignment;
    if (!isPowerOfTwo(align)) return PoolExpandStatus::AlignmentInvalid;
    if (request.max_index != 0 && request.requested_capacity - 1 > request.max_index) {
        return PoolExpandStatus::InvalidRequest;
    }

    if (mulOverflow(request.original_capacity, request.element_size, old_bytes)) {
        return PoolExpandStatus::ArithmeticOverflow;
    }
    if (mulOverflow(request.requested_capacity, request.element_size, new_bytes)) {
        return PoolExpandStatus::ArithmeticOverflow;
    }
    if (new_bytes > request.memory_budget_bytes) return PoolExpandStatus::BudgetExceeded;

    // Patches must be non-empty, unique, non-overlapping, and have matching sizes.
    if (patches.empty() || patches.size() > kMaxPatches) return PoolExpandStatus::InvalidRequest;
    std::size_t journal_bytes = 0;
    for (std::size_t i = 0; i < patches.size(); ++i) {
        const auto& p = patches[i];
        if (p.expected_original.empty() || p.expected_original.size() != p.replacement.size()) {
            return PoolExpandStatus::InvalidRequest;
        }
        if (p.expected_original.size() > kMaxJournalBytes - journal_bytes) {
            return PoolExpandStatus::InvalidRequest;
        }
        journal_bytes += p.expected_original.size();
        std::uint64_t end = 0;
        if (addOverflow(p.address, static_cast<std::uint64_t>(p.expected_original.size()), end)) {
            return PoolExpandStatus::ArithmeticOverflow;
        }
        for (std::size_t j = i + 1; j < patches.size(); ++j) {
            const auto& q = patches[j];
            std::uint64_t end_q = 0;
            if (addOverflow(q.address, static_cast<std::uint64_t>(q.expected_original.size()), end_q)) {
                return PoolExpandStatus::ArithmeticOverflow;
            }
            const bool overlap = !(end <= q.address || end_q <= p.address);
            if (overlap) return PoolExpandStatus::PatchConflict;
        }
    }
    return PoolExpandStatus::Ok;
}


PoolExpansionResult PoolExpansion::execute(const PoolExpansionRequest& request,
                                           const std::vector<PoolPatch>& patches,
                                           const PoolExpansionCallbacks& cb) {
    PoolExpansionResult result;
    result.state = state();

    auto flags = lifecycle.load();
    if ((flags & (kSealed | kBusy)) != 0 ||
        !lifecycle.compare_exchange_strong(flags, flags | kBusy)) {
        result.status = (flags & kSealed) != 0 ? PoolExpandStatus::Shutdown : PoolExpandStatus::Busy;
        return result;
    }
    const TransactionReservation reservation;
    result.state = state();
    if (result.state == PoolExpansionState::Quarantined) {
        result.status = PoolExpandStatus::RollbackFailedQuarantined;
        result.quarantine_retained = true;
        return result;
    }
    if (result.state == PoolExpansionState::Committed) {
        result.status = PoolExpandStatus::AlreadyExpanded;
        return result;
    }
    if (result.state == PoolExpansionState::RolledBack || !validCallbacks(cb)) return result;
    result.status = validateRequest(request, patches, result.old_capacity_bytes, result.requested_bytes);
    if (result.status != PoolExpandStatus::Ok) return result;

    TerminalRecord* reserved = nullptr;
    for (auto& record : terminal_records) {
        if (record.pool == 0) {
            if (!reserved) reserved = &record;
        } else if (record.pool == request.pool_id || overlapsAttempt(record, patches)) {
            if (record.quarantined) {
                result.status = PoolExpandStatus::RollbackFailedQuarantined;
                result.state = PoolExpansionState::Quarantined;
                result.quarantine_retained = true;
            } else {
                result.status = record.pool == request.pool_id ? PoolExpandStatus::AlreadyExpanded
                                                               : PoolExpandStatus::PatchConflict;
            }
            return result;
        }
    }
    if (!reserved) {
        result.status = PoolExpandStatus::QuarantineCapacityExceeded;
        return result;
    }

    TerminalRecord record;
    record.pool = request.pool_id;
    std::vector<std::uint8_t> scratch;
    try {
        record.journal.reserve(patches.size());
        std::size_t max_bytes = 0;
        for (const auto& patch : patches) {
            record.journal.push_back({patch.address, patch.expected_original, patch.replacement, false});
            max_bytes = (std::max)(max_bytes, patch.expected_original.size());
        }
        result.journal = record.journal;
        scratch.resize(max_bytes);
    } catch (...) {
        result.status = PoolExpandStatus::InternalError;
        return result;
    }

    pool_id_ = request.pool_id;
    auto finish = [&](PoolExpandStatus status, PoolExpansionState next) {
        state_ = next;
        result.state = next;
        result.status = status;
        return std::move(result);
    };
    auto quarantine = [&] {
        record.quarantined = true;
        *reserved = std::move(record);
        lifecycle.fetch_or(kUncertain);
        result.quarantine_retained = true;
        return finish(PoolExpandStatus::RollbackFailedQuarantined, PoolExpansionState::Quarantined);
    };
    auto fail = [&](PoolExpandStatus status) {
        if (!rollbackWrites(record, scratch, cb) || !cleanup(record, cb)) return quarantine();
        pool_id_ = 0;
        return finish(status, PoolExpansionState::RolledBack);
    };

    try {
        if (!cb.acquire_reader_exclusion(record.pool, record.lease, cb.ctx)) {
            if (record.lease != 0) return quarantine();
            pool_id_ = 0;
            return finish(PoolExpandStatus::ReaderExclusionFailed, PoolExpansionState::Idle);
        }
        if (record.lease == 0) return quarantine();
        state_ = PoolExpansionState::ReadersExcluded;
        const auto alignment = request.alignment == 0 ? 1 : request.alignment;
        if (!cb.allocate_storage(result.requested_bytes, alignment, record.storage, cb.ctx)) {
            if (record.storage != 0) return quarantine();
            return fail(PoolExpandStatus::AllocationFailed);
        }
        if (record.storage == 0) return quarantine();
        state_ = PoolExpansionState::Allocated;
        if (!cb.pre_register_expansion(record.pool, record.storage, result.requested_bytes,
                                       record.registration, cb.ctx)) {
            if (record.registration != 0) return quarantine();
            return fail(PoolExpandStatus::PreRegistrationFailed);
        }
        if (record.registration == 0) return quarantine();
        state_ = PoolExpansionState::PreRegistered;
    } catch (...) {
        return quarantine();
    }

    for (const auto& entry : record.journal) {
        try {
            if (!cb.read_bytes(entry.address, scratch.data(), entry.original.size(), cb.ctx)) {
                return fail(PoolExpandStatus::SnapshotFailed);
            }
        } catch (...) {
            return fail(PoolExpandStatus::SnapshotFailed);
        }
        if (!std::equal(entry.original.begin(), entry.original.end(), scratch.begin())) {
            return fail(PoolExpandStatus::PatchConflict);
        }
    }
    state_ = PoolExpansionState::Snapshotted;

    for (std::size_t i = 0; i < record.journal.size(); ++i) {
        auto& entry = record.journal[i];
        entry.written_ok = true; // A failure can leave a partial write.
        result.journal[i].written_ok = true;
        try {
            if (!cb.write_bytes(entry.address, entry.written.data(), entry.written.size(), cb.ctx)) {
                return fail(PoolExpandStatus::WriteFailed);
            }
        } catch (...) {
            return fail(PoolExpandStatus::WriteFailed);
        }
        ++result.patches_applied;
        try {
            if (!cb.read_bytes(entry.address, scratch.data(), entry.written.size(), cb.ctx) ||
                !std::equal(entry.written.begin(), entry.written.end(), scratch.begin())) {
                return fail(PoolExpandStatus::VerificationFailed);
            }
        } catch (...) {
            return fail(PoolExpandStatus::VerificationFailed);
        }
    }
    state_ = PoolExpansionState::Patched;

    try {
        if (!cb.commit_registration(record.pool, record.registration, cb.ctx)) {
            return fail(PoolExpandStatus::PreRegistrationFailed);
        }
    } catch (...) {
        return quarantine();
    }
    result.registration_committed = true;
    if (!releaseLease(record, cb)) return quarantine();
    result.storage_handle = record.storage;
    *reserved = std::move(record);
    lifecycle.fetch_or(kPublished);
    return finish(PoolExpandStatus::Ok, PoolExpansionState::Committed);
}

} // namespace vcp
