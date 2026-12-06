#include "vcp/pool_expansion.hpp"

#include <limits>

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

} // namespace

PoolExpansion::~PoolExpansion() {
    // Destructor cannot report status. If we still own resources, keep them
    // quarantined rather than releasing potentially-published memory.
    if (state_ == PoolExpansionState::Quarantined) return;
    if (state_ == PoolExpansionState::Committed || state_ == PoolExpansionState::RolledBack ||
        state_ == PoolExpansionState::Idle) {
        return;
    }
    // Unexpected destruction mid-transaction: do not free storage/registration.
    state_ = PoolExpansionState::Quarantined;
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
    if (patches.empty()) return PoolExpandStatus::InvalidRequest;
    for (std::size_t i = 0; i < patches.size(); ++i) {
        const auto& p = patches[i];
        if (p.expected_original.empty() || p.expected_original.size() != p.replacement.size()) {
            return PoolExpandStatus::InvalidRequest;
        }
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

bool PoolExpansion::acquireLease(const PoolExpansionCallbacks& cb) {
    std::uint64_t token = 0;
    if (!cb.acquire_reader_exclusion(pool_id_, token, cb.ctx)) return false;
    has_lease_ = true;
    lease_token_ = token;
    state_ = PoolExpansionState::ReadersExcluded;
    return true;
}

void PoolExpansion::releaseLease(const PoolExpansionCallbacks& cb) noexcept {
    if (!has_lease_) return;
    try {
        cb.release_reader_exclusion(pool_id_, lease_token_, cb.ctx);
        has_lease_ = false;
        lease_token_ = 0;
    } catch (...) {
        // Cannot safely release; keep token marked as held and quarantine by caller.
        // Leave has_lease_ true so destructor/caller knows it was not cleanly released.
    }
}

bool PoolExpansion::rollbackWrites(const PoolExpansionCallbacks& cb,
                                   const std::vector<PoolPatchJournalEntry>& journal) noexcept {
    // Restore in reverse order. Verify after each write.
    try {
        for (std::size_t i = journal.size(); i > 0; --i) {
            const auto& e = journal[i - 1];
            if (!e.written_ok) continue;
            if (!cb.write_bytes(e.address, e.original.data(), e.original.size(), cb.ctx)) return false;
            std::vector<std::uint8_t> verify(e.original.size(), 0);
            if (!cb.read_bytes(e.address, verify.data(), verify.size(), cb.ctx)) return false;
            if (verify != e.original) return false;
        }
        return true;
    } catch (...) {
        return false;
    }
}

void PoolExpansion::cleanupAfterFailure(const PoolExpansionCallbacks& cb,
                                        bool keep_storage_quarantined) noexcept {
    if (has_registration_) {
        try {
            cb.rollback_registration(pool_id_, reg_token_, cb.ctx);
        } catch (...) {
            // Best effort: keep registration marked; caller should quarantine.
        }
        has_registration_ = false;
        reg_token_ = 0;
    }
    if (has_storage_ && !keep_storage_quarantined) {
        try {
            cb.free_storage(storage_handle_, cb.ctx);
        } catch (...) {
            // If free throws, keep handle marked to avoid reuse.
            has_storage_ = true;
            releaseLease(cb);
            return;
        }
        has_storage_ = false;
        storage_handle_ = 0;
    }
    // Keep lease until the very end (it was held for the whole transaction).
    releaseLease(cb);
}

PoolExpansionResult PoolExpansion::execute(const PoolExpansionRequest& request,
                                           const std::vector<PoolPatch>& patches,
                                           const PoolExpansionCallbacks& cb) {
    PoolExpansionResult result;
    result.state = state_;

    if (state_ == PoolExpansionState::Quarantined) {
        result.status = PoolExpandStatus::RollbackFailedQuarantined;
        result.quarantine_retained = true;
        return result;
    }
    if (state_ == PoolExpansionState::Committed || state_ == PoolExpansionState::Allocated ||
        state_ == PoolExpansionState::PreRegistered || state_ == PoolExpansionState::Snapshotted ||
        state_ == PoolExpansionState::Patched || state_ == PoolExpansionState::ReadersExcluded) {
        result.status = PoolExpandStatus::AlreadyExpanded;
        return result;
    }
    // RolledBack/Idle: allow a fresh transaction only if no pool was ever committed.
    if (pool_id_ != 0 && state_ == PoolExpansionState::RolledBack) {
        // Same object previously rolled back for a pool; require a fresh object for clarity.
        result.status = PoolExpandStatus::InvalidRequest;
        return result;
    }
    if (!validCallbacks(cb)) {
        result.status = PoolExpandStatus::InvalidRequest;
        return result;
    }

    std::uint64_t old_bytes = 0;
    std::uint64_t new_bytes = 0;
    const auto vr = validateRequest(request, patches, old_bytes, new_bytes);
    if (vr != PoolExpandStatus::Ok) {
        result.status = vr;
        result.old_capacity_bytes = old_bytes;
        result.requested_bytes = new_bytes;
        return result;
    }

    pool_id_ = request.pool_id;
    result.old_capacity_bytes = old_bytes;
    result.requested_bytes = new_bytes;

    std::vector<PoolPatchJournalEntry> journal;
    try {
        // 1) Reader exclusion for the whole transaction.
        if (!acquireLease(cb)) {
            result.status = PoolExpandStatus::ReaderExclusionFailed;
            result.state = state_;
            return result;
        }

        // 2) Allocate new storage before touching live bytes.
        std::uint64_t storage = 0;
        const std::uint64_t align = request.alignment == 0 ? 1 : request.alignment;
        bool alloc_ok = false;
        try {
            alloc_ok = cb.allocate_storage(new_bytes, align, storage, cb.ctx) && storage != 0;
        } catch (...) {
            alloc_ok = false;
        }
        if (!alloc_ok) {
            cleanupAfterFailure(cb, false);
            state_ = PoolExpansionState::RolledBack;
            result.status = PoolExpandStatus::AllocationFailed;
            result.state = state_;
            return result;
        }
        has_storage_ = true;
        storage_handle_ = storage;
        result.storage_handle = storage;
        state_ = PoolExpansionState::Allocated;

        // 3) Pre-register ownership before publication. This must be reversible.
        std::uint64_t reg = 0;
        bool prereg_ok = false;
        try {
            prereg_ok = cb.pre_register_expansion(pool_id_, storage_handle_, new_bytes, reg, cb.ctx) && reg != 0;
        } catch (...) {
            prereg_ok = false;
        }
        if (!prereg_ok) {
            cleanupAfterFailure(cb, false);
            state_ = PoolExpansionState::RolledBack;
            result.status = PoolExpandStatus::PreRegistrationFailed;
            result.state = state_;
            return result;
        }
        has_registration_ = true;
        reg_token_ = reg;
        state_ = PoolExpansionState::PreRegistered;

        // 4) Snapshot and verify expected original bytes before any write.
        journal.reserve(patches.size());
        for (const auto& p : patches) {
            PoolPatchJournalEntry entry;
            entry.address = p.address;
            entry.original.assign(p.expected_original.size(), 0);
            bool read_ok = false;
            try {
                read_ok = cb.read_bytes(p.address, entry.original.data(), entry.original.size(), cb.ctx);
            } catch (...) {
                read_ok = false;
            }
            if (!read_ok) {
                cleanupAfterFailure(cb, false);
                state_ = PoolExpansionState::RolledBack;
                result.status = PoolExpandStatus::SnapshotFailed;
                result.state = state_;
                return result;
            }
            if (entry.original != p.expected_original) {
                cleanupAfterFailure(cb, false);
                state_ = PoolExpansionState::RolledBack;
                result.status = PoolExpandStatus::PatchConflict;
                result.state = state_;
                return result;
            }
            entry.written = p.replacement;
            entry.written_ok = false;
            journal.push_back(entry);
        }
        state_ = PoolExpansionState::Snapshotted;

        // 5) Apply patches with local journal. Any failure rolls back written bytes.
        for (std::size_t i = 0; i < patches.size(); ++i) {
            const auto& p = patches[i];
            bool wrote = false;
            try {
                wrote = cb.write_bytes(p.address, p.replacement.data(), p.replacement.size(), cb.ctx);
            } catch (...) {
                // Treat as partial write failure: mark and attempt rollback.
                wrote = false;
            }
            if (!wrote) {
                // Write may be partial: mark as written_ok so rollback attempts restore.
                journal[i].written_ok = true;
                const bool rolled = rollbackWrites(cb, journal);
                result.journal = journal;
                result.patches_applied = i;
                if (!rolled) {
                    // Quarantine: never free storage, never commit registration.
                    has_registration_ = false; // cannot safely roll back after partial unknown state
                    has_storage_ = false;      // retained, not owned/freed
                    releaseLease(cb);
                    state_ = PoolExpansionState::Quarantined;
                    result.status = PoolExpandStatus::RollbackFailedQuarantined;
                    result.state = state_;
                    result.quarantine_retained = true;
                    return result;
                }
                cleanupAfterFailure(cb, false);
                state_ = PoolExpansionState::RolledBack;
                result.status = PoolExpandStatus::WriteFailed;
                result.state = state_;
                return result;
            }
            journal[i].written_ok = true;
            std::vector<std::uint8_t> verify(p.replacement.size(), 0);
            bool verify_ok = false;
            try {
                verify_ok = cb.read_bytes(p.address, verify.data(), verify.size(), cb.ctx) && verify == p.replacement;
            } catch (...) {
                verify_ok = false;
            }
            if (!verify_ok) {
                // The write may be partial; attempt rollback.
                const bool rolled = rollbackWrites(cb, journal);
                result.journal = journal;
                result.patches_applied = i + 1;
                if (!rolled) {
                    has_registration_ = false;
                    has_storage_ = false;
                    releaseLease(cb);
                    state_ = PoolExpansionState::Quarantined;
                    result.status = PoolExpandStatus::RollbackFailedQuarantined;
                    result.state = state_;
                    result.quarantine_retained = true;
                    return result;
                }
                cleanupAfterFailure(cb, false);
                state_ = PoolExpansionState::RolledBack;
                result.status = PoolExpandStatus::VerificationFailed;
                result.state = state_;
                return result;
            }
        }
        state_ = PoolExpansionState::Patched;
        result.journal = journal;
        result.patches_applied = journal.size();

        // 6) Commit registration (publication). If this fails, roll back bytes.
        bool commit_ok = false;
        bool commit_threw = false;
        try {
            commit_ok = cb.commit_registration(pool_id_, reg_token_, cb.ctx);
        } catch (...) {
            commit_ok = false;
            commit_threw = true;
        }
        if (!commit_ok) {
            if (commit_threw) {
                // Commit callback threw: publication state unknown. Quarantine.
                has_registration_ = false;
                has_storage_ = false;
                releaseLease(cb);
                state_ = PoolExpansionState::Quarantined;
                result.status = PoolExpandStatus::RollbackFailedQuarantined;
                result.state = state_;
                result.quarantine_retained = true;
                result.journal = journal;
                result.patches_applied = journal.size();
                return result;
            }
            const bool rolled = rollbackWrites(cb, journal);
            result.patches_applied = journal.size();
            if (!rolled) {
                has_registration_ = false;
                has_storage_ = false;
                releaseLease(cb);
                state_ = PoolExpansionState::Quarantined;
                result.status = PoolExpandStatus::RollbackFailedQuarantined;
                result.state = state_;
                result.quarantine_retained = true;
                return result;
            }
            cleanupAfterFailure(cb, false);
            state_ = PoolExpansionState::RolledBack;
            result.status = PoolExpandStatus::PreRegistrationFailed;
            result.state = state_;
            return result;
        }
        has_registration_ = false; // ownership transferred
        result.registration_committed = true;
        state_ = PoolExpansionState::Committed;

        // 7) Release reader exclusion last. Storage remains owned by the registry/caller side.
        releaseLease(cb);
        if (has_lease_) {
            // Lease release failed; cannot guarantee readers are unblocked safely.
            // Ownership was already transferred on commit, so do not free storage.
            state_ = PoolExpansionState::Quarantined;
            result.status = PoolExpandStatus::RollbackFailedQuarantined;
            result.state = state_;
            result.quarantine_retained = true;
            return result;
        }
        result.status = PoolExpandStatus::Ok;
        result.state = state_;
        return result;
    } catch (...) {
        // Unexpected exception from validation/callback path. Fail closed.
        bool any_written = false;
        for (const auto& e : journal) {
            if (e.written_ok) { any_written = true; break; }
        }
        if (any_written) {
            const bool rolled = rollbackWrites(cb, journal);
            result.journal = journal;
            if (!rolled) {
                has_registration_ = false;
                has_storage_ = false;
                releaseLease(cb);
                state_ = PoolExpansionState::Quarantined;
                result.status = PoolExpandStatus::RollbackFailedQuarantined;
                result.state = state_;
                result.quarantine_retained = true;
                return result;
            }
        }
        // No writes committed to live state (or rolled back). Keep storage quarantined if uncertain.
        const bool keep_storage = has_storage_ && (state_ >= PoolExpansionState::PreRegistered);
        if (keep_storage) {
            has_registration_ = false;
            has_storage_ = false;
            releaseLease(cb);
            state_ = PoolExpansionState::Quarantined;
            result.status = PoolExpandStatus::RollbackFailedQuarantined;
            result.state = state_;
            result.quarantine_retained = true;
            return result;
        }
        cleanupAfterFailure(cb, false);
        state_ = PoolExpansionState::RolledBack;
        result.status = PoolExpandStatus::InternalError;
        result.state = state_;
        return result;
    }
}

} // namespace vcp
