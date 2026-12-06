#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vcp {

// Portable transactional pool-expansion contract (OPENCODE-CORE-LIMIT-001).
// No game addresses, no hooks, no GTA memory access. A real native adapter
// (only after verified evidence + protocol gates) would supply callbacks; this
// module enforces fail-closed validation and transactional rollback/quarantine.

enum class PoolExpandStatus : std::uint8_t {
    Ok = 0,
    InvalidRequest,
    ArithmeticOverflow,
    AlignmentInvalid,
    BudgetExceeded,
    AlreadyExpanded,
    ReaderExclusionFailed,
    AllocationFailed,
    SnapshotFailed,
    PreRegistrationFailed,
    PatchConflict,
    WriteFailed,
    VerificationFailed,
    RollbackFailedQuarantined,
    InternalError,
};

struct PoolExpansionRequest {
    std::uint32_t pool_id = 0;
    std::uint64_t original_capacity = 0;    // N (elements)
    std::uint64_t requested_capacity = 0;   // M, total desired capacity (elements)
    std::uint64_t element_size = 0;         // S (bytes)
    std::uint64_t alignment = 0;            // A, power-of-two; 0 means 1
    std::uint64_t memory_budget_bytes = 0;  // B (max bytes allowed for this tx)
    std::uint64_t max_index = 0;            // policy cap (e.g. 0x7fffffff); 0 = no extra cap
};

struct PoolPatch {
    std::uint64_t address = 0;      // abstract address/key; no real GTA address baked in
    std::vector<std::uint8_t> expected_original;
    std::vector<std::uint8_t> replacement;
};

struct PoolPatchJournalEntry {
    std::uint64_t address = 0;
    std::vector<std::uint8_t> original;
    std::vector<std::uint8_t> written;
    bool written_ok = false;
};

enum class PoolExpansionState : std::uint8_t {
    Idle = 0,
    ReadersExcluded,
    Allocated,
    PreRegistered,
    Snapshotted,
    Patched,
    Committed,
    RolledBack,
    Quarantined,
};

// Callbacks supplied by the adapter/test harness. They must be deterministic.
// Returning false fails closed.
struct PoolExpansionCallbacks {
    // Acquire non-revocable exclusion for the whole transaction. Token is
    // released by release_reader_exclusion when the transaction ends.
    bool (*acquire_reader_exclusion)(std::uint32_t pool_id, std::uint64_t& token, void* ctx) = nullptr;
    bool (*release_reader_exclusion)(std::uint32_t pool_id, std::uint64_t token, void* ctx) = nullptr;

    // Allocate storage for requested total bytes. Returns handle/id.
    bool (*allocate_storage)(std::uint64_t bytes, std::uint64_t alignment,
                             std::uint64_t& storage_handle, void* ctx) = nullptr;
    void (*free_storage)(std::uint64_t storage_handle, void* ctx) = nullptr;

    // Pre-register ownership/record before commit publishes pointers. Must be
    // reversible if commit never happens.
    bool (*pre_register_expansion)(std::uint32_t pool_id, std::uint64_t storage_handle,
                                   std::uint64_t new_capacity_bytes, std::uint64_t& reg_token, void* ctx) = nullptr;
    void (*rollback_registration)(std::uint32_t pool_id, std::uint64_t reg_token, void* ctx) = nullptr;
    bool (*commit_registration)(std::uint32_t pool_id, std::uint64_t reg_token, void* ctx) = nullptr;

    // Byte patch access. read_bytes must fill dst with current bytes.
    bool (*read_bytes)(std::uint64_t address, std::uint8_t* dst, std::size_t size, void* ctx) = nullptr;
    bool (*write_bytes)(std::uint64_t address, const std::uint8_t* src, std::size_t size, void* ctx) = nullptr;

    void* ctx = nullptr;
};

struct PoolExpansionResult {
    PoolExpandStatus status = PoolExpandStatus::InvalidRequest;
    PoolExpansionState state = PoolExpansionState::Idle;
    std::uint64_t requested_bytes = 0;
    std::uint64_t old_capacity_bytes = 0;
    std::uint64_t storage_handle = 0;
    std::size_t patches_applied = 0;
    bool registration_committed = false;
    bool quarantine_retained = false; // true => leaked/retained on purpose, do not reuse
    std::vector<PoolPatchJournalEntry> journal;
};

class PoolExpansion {
public:
    PoolExpansion() = default;
    PoolExpansion(const PoolExpansion&) = delete;
    PoolExpansion& operator=(const PoolExpansion&) = delete;
    PoolExpansion(PoolExpansion&&) = delete;
    PoolExpansion& operator=(PoolExpansion&&) = delete;
    ~PoolExpansion();

    PoolExpansionResult execute(const PoolExpansionRequest& request,
                                const std::vector<PoolPatch>& patches,
                                const PoolExpansionCallbacks& cb);

    PoolExpansionState state() const noexcept { return state_; }
    std::uint32_t expandedPoolId() const noexcept { return pool_id_; }
    bool hasQuarantine() const noexcept { return state_ == PoolExpansionState::Quarantined; }

private:
    PoolExpandStatus validateRequest(const PoolExpansionRequest& request,
                                     const std::vector<PoolPatch>& patches,
                                     std::uint64_t& old_bytes,
                                     std::uint64_t& new_bytes) const;

    bool acquireLease(const PoolExpansionCallbacks& cb);
    void releaseLease(const PoolExpansionCallbacks& cb) noexcept;
    void cleanupAfterFailure(const PoolExpansionCallbacks& cb, bool keep_storage_quarantined) noexcept;
    bool rollbackWrites(const PoolExpansionCallbacks& cb, const std::vector<PoolPatchJournalEntry>& journal) noexcept;

    PoolExpansionState state_ = PoolExpansionState::Idle;
    std::uint32_t pool_id_ = 0;
    bool has_lease_ = false;
    std::uint64_t lease_token_ = 0;
    bool has_storage_ = false;
    std::uint64_t storage_handle_ = 0;
    bool has_registration_ = false;
    std::uint64_t reg_token_ = 0;
};

} // namespace vcp
