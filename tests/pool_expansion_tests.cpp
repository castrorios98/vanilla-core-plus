#include "vcp/pool_expansion.hpp"

#include <cstdint>
#include <cstdio>
#include <future>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using vcp::PoolExpansion;
using vcp::PoolExpansionCallbacks;
using vcp::PoolExpansionRequest;
using vcp::PoolExpandStatus;
using vcp::PoolExpansionState;
using vcp::PoolPatch;

namespace {

struct FakeMemory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    std::map<std::uint64_t, std::uint64_t> allocs; // handle -> size
    std::uint64_t next_handle = 100;
    std::uint64_t next_reg = 500;
    std::uint64_t next_lease = 9000;

    bool fail_acquire = false;
    bool fail_allocate = false;
    bool fail_preregister = false;
    bool fail_commit_registration = false;
    bool fail_read = false;
    bool fail_write = false;
    bool fail_write_on_nth = false;
    std::size_t fail_write_n = 0;
    std::size_t write_count = 0;

    bool lease_held = false;
    int release_attempts = 0;
    std::uint64_t lease_token = 0;
    bool storage_freed = false;
    bool registration_rolled_back = false;
    bool registration_committed = false;
    std::uint64_t committed_reg = 0;
    std::uint64_t committed_handle = 0;
    std::uint64_t committed_bytes = 0;
    std::uint32_t committed_pool = 0;
};

std::uint8_t memGet(FakeMemory& m, std::uint64_t a) {
    auto it = m.bytes.find(a);
    return it == m.bytes.end() ? 0 : it->second;
}

bool cbAcquire(std::uint32_t, std::uint64_t& token, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    if (m.fail_acquire) return false;
    if (m.lease_held) return false; // non-reentrant / exclusion
    m.lease_held = true;
    token = ++m.next_lease;
    m.lease_token = token;
    return true;
}
bool cbRelease(std::uint32_t, std::uint64_t token, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    if (!m.lease_held || m.lease_token != token) return false;
    m.lease_held = false;
    return true;
}
bool cbAlloc(std::uint64_t bytes, std::uint64_t alignment, std::uint64_t& storage_handle, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    if (m.fail_allocate) return false;
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) return false;
    storage_handle = ++m.next_handle;
    m.allocs[storage_handle] = bytes;
    return true;
}
void cbFree(std::uint64_t storage_handle, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.allocs.erase(storage_handle);
    m.storage_freed = true;
}
bool cbPreReg(std::uint32_t pool_id, std::uint64_t storage_handle,
              std::uint64_t new_capacity_bytes, std::uint64_t& reg_token, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    if (m.fail_preregister) return false;
    reg_token = ++m.next_reg;
    m.committed_pool = pool_id;
    m.committed_handle = storage_handle;
    m.committed_bytes = new_capacity_bytes;
    return true;
}
void cbRollbackReg(std::uint32_t, std::uint64_t, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.registration_rolled_back = true;
    m.committed_pool = 0;
    m.committed_handle = 0;
    m.committed_bytes = 0;
}
bool cbCommitReg(std::uint32_t pool_id, std::uint64_t reg_token, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    if (m.fail_commit_registration) return false;
    m.registration_committed = true;
    m.committed_reg = reg_token;
    m.committed_pool = pool_id;
    return true;
}
bool cbRead(std::uint64_t address, std::uint8_t* dst, std::size_t size, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    if (m.fail_read) return false;
    for (std::size_t i = 0; i < size; ++i) dst[i] = memGet(m, address + i);
    return true;
}
bool cbWrite(std::uint64_t address, const std::uint8_t* src, std::size_t size, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.write_count++;
    if (m.fail_write) return false;
    if (m.fail_write_on_nth && m.write_count == m.fail_write_n) return false;
    for (std::size_t i = 0; i < size; ++i) m.bytes[address + i] = src[i];
    return true;
}

PoolExpansionCallbacks makeCb(FakeMemory& m) {
    PoolExpansionCallbacks cb;
    cb.acquire_reader_exclusion = cbAcquire;
    cb.release_reader_exclusion = cbRelease;
    cb.allocate_storage = cbAlloc;
    cb.free_storage = cbFree;
    cb.pre_register_expansion = cbPreReg;
    cb.rollback_registration = cbRollbackReg;
    cb.commit_registration = cbCommitReg;
    cb.read_bytes = cbRead;
    cb.write_bytes = cbWrite;
    cb.ctx = &m;
    return cb;
}

PoolExpansionRequest makeReq() {
    PoolExpansionRequest r;
    r.pool_id = 7;
    r.original_capacity = 10;
    r.requested_capacity = 20;
    r.element_size = 16;
    r.alignment = 8;
    r.memory_budget_bytes = 1024;
    r.max_index = 0x7fffffff;
    return r;
}

std::vector<PoolPatch> makePatches() {
    return {
        PoolPatch{0x1000, {0xAA, 0xBB, 0xCC, 0xDD}, {0x10, 0x20, 0x30, 0x40}},
        PoolPatch{0x2000, {0x01, 0x02}, {0xF1, 0xF2}},
    };
}

void seedMemory(FakeMemory& m, const std::vector<PoolPatch>& patches) {
    for (const auto& p : patches) {
        for (std::size_t i = 0; i < p.expected_original.size(); ++i) {
            m.bytes[p.address + i] = p.expected_original[i];
        }
    }
}

int g_fail = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "CHECK FAILED: %s (%s:%d)\n", #expr, __FILE__, __LINE__); ++g_fail; } } while(0)
#define CHECK_EQ(a,b) do { auto _a=(a); auto _b=(b); if (!(_a==_b)) { std::fprintf(stderr, "CHECK_EQ FAILED: %s != %s (%s:%d)\n", #a, #b, __FILE__, __LINE__); ++g_fail; } } while(0)

void testSuccess() {
    FakeMemory m;
    auto patches = makePatches();
    seedMemory(m, patches);
    PoolExpansion tx;
    auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::Ok);
    CHECK_EQ(res.state, PoolExpansionState::Committed);
    CHECK(res.registration_committed);
    CHECK(!m.lease_held);
    CHECK(m.registration_committed);
    CHECK(!m.storage_freed);
    CHECK_EQ(res.storage_handle, m.committed_handle);
    CHECK_EQ(m.bytes[0x1000], 0x10);
    CHECK_EQ(m.bytes[0x1003], 0x40);
    CHECK_EQ(m.bytes[0x2001], 0xF2);
    CHECK_EQ(res.patches_applied, static_cast<std::size_t>(2));
}

void testBudgetReject() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto req = makeReq(); req.memory_budget_bytes = 100; // need 320
    PoolExpansion tx; auto res = tx.execute(req, patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::BudgetExceeded);
    CHECK(!m.lease_held);
    CHECK(m.allocs.empty());
    CHECK_EQ(m.bytes[0x1000], 0xAA);
}

void testAlignmentReject() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto req = makeReq(); req.alignment = 3;
    PoolExpansion tx; auto res = tx.execute(req, patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::AlignmentInvalid);
}

void testOverflowReject() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto req = makeReq(); req.requested_capacity = static_cast<std::uint64_t>(-1); req.element_size = 2; req.max_index = 0;
    PoolExpansion tx; auto res = tx.execute(req, patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::ArithmeticOverflow);
}

void testAlreadyExpanded() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    auto req = makeReq();
    {
        PoolExpansion tx;
        CHECK_EQ(tx.execute(req, patches, cb).status, PoolExpandStatus::Ok);
        CHECK_EQ(tx.execute(req, patches, cb).status, PoolExpandStatus::AlreadyExpanded);
    }
    const auto lease_count = m.next_lease;
    PoolExpansion fresh;
    CHECK_EQ(fresh.execute(req, patches, cb).status, PoolExpandStatus::AlreadyExpanded);
    ++req.pool_id;
    CHECK_EQ(fresh.execute(req, patches, cb).status, PoolExpandStatus::PatchConflict);
    CHECK_EQ(m.next_lease, lease_count);
    CHECK_EQ(m.write_count, std::size_t{2});
    CHECK_EQ(m.allocs.size(), std::size_t{1});
    CHECK(!PoolExpansion::sealForShutdown());
}

void testMissingLeaseToken() {
    FakeMemory m;
    auto cb = makeCb(m);
    cb.acquire_reader_exclusion = [](std::uint32_t, std::uint64_t&, void* ctx) {
        static_cast<FakeMemory*>(ctx)->lease_held = true;
        return true;
    };
    PoolExpansion tx;
    const auto result = tx.execute(makeReq(), makePatches(), cb);
    CHECK_EQ(result.status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(result.storage_handle, std::uint64_t{0});
    CHECK(m.lease_held);
    CHECK(m.allocs.empty());
    CHECK_EQ(m.write_count, std::size_t{0});
    CHECK(!PoolExpansion::sealForShutdown());
}

void testReaderExclusionFailure() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.fail_acquire = true;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::ReaderExclusionFailed);
    CHECK_EQ(m.bytes[0x1000], 0xAA);
    CHECK(m.allocs.empty());
}

void testAllocationFailure() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.fail_allocate = true;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::AllocationFailed);
    CHECK(!m.lease_held);
    CHECK(m.allocs.empty());
    CHECK_EQ(m.bytes[0x1000], 0xAA);
}

void testSnapshotMismatch() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.bytes[0x1001] = 0x00; // mismatch
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::PatchConflict);
    CHECK(!m.lease_held);
    CHECK(m.storage_freed);
    CHECK(m.registration_rolled_back);
    CHECK_EQ(res.storage_handle, std::uint64_t{0});
    CHECK_EQ(m.bytes[0x1000], 0xAA); // untouched
}

void testWriteFailureRollsBack() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.fail_write_on_nth = true; m.fail_write_n = 2; // fail on second patch write
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::WriteFailed);
    CHECK_EQ(res.state, PoolExpansionState::RolledBack);
    CHECK(!m.lease_held);
    CHECK(m.registration_rolled_back);
    CHECK(m.storage_freed);
    CHECK_EQ(m.bytes[0x1000], 0xAA); // first write rolled back
    CHECK_EQ(m.bytes[0x2000], 0x01);
}

static bool cbWritePartialThenFail(std::uint64_t address, const std::uint8_t* src, std::size_t size, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.write_count++;
    if (m.write_count == 2) {
        // Partial write: mutate first byte then report failure.
        if (size > 0) m.bytes[address] = src[0];
        return false;
    }
    for (std::size_t i = 0; i < size; ++i) m.bytes[address + i] = src[i];
    return true;
}

static void testPartialWriteFailureRollsBack() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    cb.write_bytes = cbWritePartialThenFail;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, cb);
    CHECK_EQ(res.status, PoolExpandStatus::WriteFailed);
    CHECK_EQ(res.state, PoolExpansionState::RolledBack);
    CHECK(!m.lease_held);
    CHECK(m.registration_rolled_back);
    CHECK(m.storage_freed);
    // both patches restored despite partial mutation on patch 2
    CHECK_EQ(m.bytes[0x1000], 0xAA);
    CHECK_EQ(m.bytes[0x1001], 0xBB);
    CHECK_EQ(m.bytes[0x2000], 0x01);
    CHECK_EQ(m.bytes[0x2001], 0x02);
}

static bool g_corrupt_after_write = false;
static bool cbWriteCorrupt(std::uint64_t address, const std::uint8_t* src, std::size_t size, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.write_count++;
    for (std::size_t i = 0; i < size; ++i) m.bytes[address + i] = src[i];
    if (g_corrupt_after_write && m.write_count == 1) {
        m.bytes[address] ^= 0xFF; // corrupt after write so verify fails
    }
    return true;
}

static bool g_fail_rollback_write = false;
static bool cbWriteFailRollback(std::uint64_t address, const std::uint8_t* src, std::size_t size, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.write_count++;
    // write 1 ok, write 2 fails, write 3 is rollback -> fail
    if (m.fail_write_on_nth && m.write_count == m.fail_write_n) return false;
    if (g_fail_rollback_write && m.write_count >= 3) return false;
    for (std::size_t i = 0; i < size; ++i) m.bytes[address + i] = src[i];
    return true;
}

static void testForeignBytesQuarantine() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    cb.write_bytes = cbWriteCorrupt;
    g_corrupt_after_write = true;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, cb);
    g_corrupt_after_write = false;
    CHECK_EQ(res.status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(res.state, PoolExpansionState::Quarantined);
    CHECK(m.lease_held);
    CHECK(!m.storage_freed);
    CHECK(!m.registration_rolled_back);
    CHECK_EQ(m.bytes[0x1000], 0xEF);
    CHECK_EQ(m.write_count, std::size_t{1});
}

static void testRollbackFailureQuarantines_real() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.fail_write_on_nth = true; m.fail_write_n = 2;
    auto cb = makeCb(m);
    cb.write_bytes = cbWriteFailRollback;
    g_fail_rollback_write = true;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, cb);
    g_fail_rollback_write = false;
    CHECK_EQ(res.status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(res.state, PoolExpansionState::Quarantined);
    CHECK(res.quarantine_retained);
    CHECK(m.lease_held);
    CHECK(!m.storage_freed); // storage retained/quarantined
    CHECK(!m.registration_committed);
}

static void testCommitRegistrationFailureRollsBack() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.fail_commit_registration = true;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::PreRegistrationFailed);
    CHECK_EQ(res.state, PoolExpansionState::RolledBack);
    CHECK_EQ(m.bytes[0x1000], 0xAA);
    CHECK_EQ(m.bytes[0x2000], 0x01);
    CHECK(m.storage_freed);
    CHECK(!m.registration_committed);
    CHECK(!m.lease_held);
}

static void testOverlapRejected() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    patches[1].address = 0x1002; // overlaps first (0x1000..0x1004)
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::PatchConflict);
    CHECK(!m.lease_held);
}

static void testMaxIndexPolicy() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto req = makeReq();
    req.max_index = 15;
    req.requested_capacity = 17; // index 16 > 15
    PoolExpansion tx; auto res = tx.execute(req, patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::InvalidRequest);
}

static void testReaderLeaseHeldDuringCallbacks() {
    // Verify acquire happens before alloc and release happens after commit.
    struct Order { std::vector<std::string> ev; FakeMemory* m; };
    FakeMemory m; Order o; o.m = &m;
    auto patches = makePatches(); seedMemory(m, patches);
    PoolExpansionCallbacks cb{};
    cb.acquire_reader_exclusion = [](std::uint32_t, std::uint64_t& token, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); oo.ev.push_back("acquire"); oo.m->lease_held = true; token = ++oo.m->next_lease; oo.m->lease_token = token; return true; };
    cb.release_reader_exclusion = [](std::uint32_t, std::uint64_t, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); oo.ev.push_back("release"); oo.m->lease_held = false; return true; };
    cb.allocate_storage = [](std::uint64_t bytes, std::uint64_t, std::uint64_t& h, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); oo.ev.push_back(oo.m->lease_held ? "alloc-held" : "alloc-no-lease"); h = ++oo.m->next_handle; oo.m->allocs[h]=bytes; return true; };
    cb.free_storage = [](std::uint64_t storage_handle, void* ctx) { auto& oo = *static_cast<Order*>(ctx); oo.m->allocs.erase(storage_handle); oo.m->storage_freed = true; };
    cb.pre_register_expansion = [](std::uint32_t, std::uint64_t, std::uint64_t, std::uint64_t& reg_token, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); reg_token = ++oo.m->next_reg; return true; };
    cb.rollback_registration = [](std::uint32_t, std::uint64_t, void* ctx) { auto& oo = *static_cast<Order*>(ctx); oo.m->registration_rolled_back = true; };
    cb.commit_registration = [](std::uint32_t, std::uint64_t, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); oo.ev.push_back(oo.m->lease_held ? "commit-held" : "commit-no-lease"); oo.m->registration_committed = true; return true; };
    cb.read_bytes = [](std::uint64_t address, std::uint8_t* dst, std::size_t size, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); for (std::size_t i = 0; i < size; ++i) dst[i] = memGet(*oo.m, address + i); return true; };
    cb.write_bytes = [](std::uint64_t address, const std::uint8_t* src, std::size_t size, void* ctx)->bool {
        auto& oo = *static_cast<Order*>(ctx); oo.m->write_count++; for (std::size_t i = 0; i < size; ++i) oo.m->bytes[address + i] = src[i]; return true; };
    cb.ctx = &o;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, cb);
    CHECK_EQ(res.status, PoolExpandStatus::Ok);
    CHECK(o.ev.size() == 4);
    CHECK(o.ev[0] == "acquire");
    CHECK(o.ev[1] == "alloc-held");
    CHECK(o.ev[2] == "commit-held");
    CHECK(o.ev[3] == "release");
}

static bool cbWriteThrow(std::uint64_t, const std::uint8_t*, std::size_t, void* ctx) {
    auto& m = *static_cast<FakeMemory*>(ctx);
    m.write_count++;
    throw std::runtime_error("boom");
}

static void testExceptionDuringWriteFailsClosed() {
    // The callback throws before mutation. Readback proves there is nothing to restore.
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    cb.write_bytes = cbWriteThrow;
    PoolExpansion tx;
    auto res = tx.execute(makeReq(), patches, cb);
    CHECK_EQ(res.status, PoolExpandStatus::WriteFailed);
    CHECK_EQ(res.state, PoolExpansionState::RolledBack);
    CHECK(!res.quarantine_retained);
    CHECK(!m.lease_held);
    CHECK(m.storage_freed);
    CHECK_EQ(m.write_count, std::size_t{1});
    CHECK(!m.registration_committed);
}

static bool cbAllocThrow(std::uint64_t, std::uint64_t, std::uint64_t&, void*) {
    throw std::runtime_error("alloc boom");
}
static bool cbPreRegThrow(std::uint32_t, std::uint64_t, std::uint64_t, std::uint64_t&, void*) {
    throw std::runtime_error("prereg boom");
}
static bool cbCommitThrow(std::uint32_t, std::uint64_t, void*) {
    throw std::runtime_error("commit boom");
}

static void testExceptionDuringAllocFailsClosed() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    cb.allocate_storage = cbAllocThrow;
    PoolExpansion tx;
    auto res = tx.execute(makeReq(), patches, cb);
    CHECK_EQ(res.status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(res.state, PoolExpansionState::Quarantined);
    CHECK(m.lease_held);
    CHECK(m.allocs.empty());
}

static void testExceptionDuringPreRegFailsClosed() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    cb.pre_register_expansion = cbPreRegThrow;
    PoolExpansion tx;
    auto res = tx.execute(makeReq(), patches, cb);
    CHECK_EQ(res.status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(res.state, PoolExpansionState::Quarantined);
    CHECK(m.lease_held);
    CHECK(!m.storage_freed);
}

static void testExceptionDuringCommitQuarantines() {
    // Commit threw: publication state is unknown, so fail closed to quarantine.
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto cb = makeCb(m);
    cb.commit_registration = cbCommitThrow;
    PoolExpansion tx;
    auto res = tx.execute(makeReq(), patches, cb);
    CHECK_EQ(res.status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(res.state, PoolExpansionState::Quarantined);
    CHECK(res.quarantine_retained);
    CHECK(m.lease_held);
    CHECK(!m.storage_freed);
    CHECK(!m.registration_committed);
}

static void testZeroAlignmentMeansOne() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    auto req = makeReq(); req.alignment = 0;
    PoolExpansion tx; auto res = tx.execute(req, patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::Ok);
}

static void testRejectsNoPatches() {
    FakeMemory m; std::vector<PoolPatch> patches;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::InvalidRequest);
}

static void testPreRegistrationFailureRollsBack() {
    FakeMemory m; auto patches = makePatches(); seedMemory(m, patches);
    m.fail_preregister = true;
    PoolExpansion tx; auto res = tx.execute(makeReq(), patches, makeCb(m));
    CHECK_EQ(res.status, PoolExpandStatus::PreRegistrationFailed);
    CHECK(!m.lease_held);
    CHECK(m.storage_freed);
    CHECK(!m.registration_committed);
    CHECK_EQ(m.bytes[0x1000], 0xAA);
}


void testReleaseQuarantine(bool publication) {
    FakeMemory m;
    const auto patches = makePatches();
    seedMemory(m, patches);
    m.fail_allocate = !publication;
    auto cb = makeCb(m);
    cb.release_reader_exclusion = [](std::uint32_t, std::uint64_t, void* ctx) {
        ++static_cast<FakeMemory*>(ctx)->release_attempts;
        return false;
    };
    {
        PoolExpansion tx;
        const auto result = tx.execute(makeReq(), patches, cb);
        CHECK_EQ(result.status, PoolExpandStatus::RollbackFailedQuarantined);
        CHECK_EQ(result.registration_committed, publication);
        CHECK_EQ(tx.execute(makeReq(), patches, cb).status, PoolExpandStatus::RollbackFailedQuarantined);
    }
    PoolExpansion fresh;
    auto other = makeReq();
    ++other.pool_id;
    CHECK_EQ(fresh.execute(other, patches, cb).status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK_EQ(fresh.execute(makeReq(), patches, cb).status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK(m.lease_held);
    CHECK_EQ(m.release_attempts, 1);
    CHECK(!m.storage_freed);
    CHECK(!PoolExpansion::sealForShutdown());
}

void testCleanupQuarantine(bool registration) {
    FakeMemory m;
    const auto patches = makePatches();
    seedMemory(m, patches);
    m.fail_read = true;
    auto cb = makeCb(m);
    if (registration) {
        cb.rollback_registration = [](std::uint32_t, std::uint64_t, void*) {
            throw std::runtime_error("ambiguous registration rollback");
        };
    } else {
        cb.free_storage = [](std::uint64_t, void*) {
            throw std::runtime_error("ambiguous storage free");
        };
    }
    PoolExpansion tx;
    CHECK_EQ(tx.execute(makeReq(), patches, cb).status, PoolExpandStatus::RollbackFailedQuarantined);
    CHECK(m.lease_held);
    CHECK_EQ(m.registration_rolled_back, !registration);
    CHECK(!m.storage_freed);
    CHECK_EQ(m.write_count, std::size_t{0});
}

void testReservationExhausted() {
    for (std::size_t i = 0; i <= PoolExpansion::kQuarantineSlots; ++i) {
        FakeMemory m;
        auto patches = makePatches();
        for (auto& patch : patches) patch.address += i * 0x10000u;
        seedMemory(m, patches);
        auto request = makeReq();
        request.pool_id += static_cast<std::uint32_t>(i);
        auto cb = makeCb(m);
        cb.commit_registration = cbCommitThrow;
        PoolExpansion tx;
        const auto result = tx.execute(request, patches, cb);
        if (i < PoolExpansion::kQuarantineSlots) {
            CHECK_EQ(result.status, PoolExpandStatus::RollbackFailedQuarantined);
            CHECK(m.lease_held);
        } else {
            CHECK_EQ(result.status, PoolExpandStatus::QuarantineCapacityExceeded);
            CHECK(!m.lease_held);
            CHECK(m.allocs.empty());
            CHECK_EQ(m.write_count, std::size_t{0});
        }
    }
}

void testShutdownDuringExecute() {
    struct Context {
        FakeMemory memory;
        PoolExpansion tx;
        std::promise<void> entered;
        std::promise<void> proceed;
        std::future<void> resume{proceed.get_future()};
    } context;
    const auto patches = makePatches();
    seedMemory(context.memory, patches);
    auto cb = makeCb(context.memory);
    cb.acquire_reader_exclusion = [](std::uint32_t, std::uint64_t&, void* ctx) {
        auto& active = *static_cast<Context*>(ctx);
        const auto nested = active.tx.execute(makeReq(), makePatches(), makeCb(active.memory));
        CHECK_EQ(nested.status, PoolExpandStatus::Busy);
        active.entered.set_value();
        active.resume.wait();
        return false;
    };
    cb.ctx = &context;
    vcp::PoolExpansionResult result;
    auto entered = context.entered.get_future();
    std::thread work([&] { result = context.tx.execute(makeReq(), patches, cb); });
    entered.wait();
    const bool may_unload = PoolExpansion::sealForShutdown();
    PoolExpansion other;
    const auto rejected = other.execute(makeReq(), patches, makeCb(context.memory));
    context.proceed.set_value();
    work.join();

    CHECK(!may_unload);
    CHECK_EQ(rejected.status, PoolExpandStatus::Shutdown);
    CHECK_EQ(result.status, PoolExpandStatus::ReaderExclusionFailed);
    CHECK(PoolExpansion::sealForShutdown());
    CHECK_EQ(other.execute(makeReq(), patches, makeCb(context.memory)).status, PoolExpandStatus::Shutdown);
    CHECK(context.memory.allocs.empty());
}

} // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "rollback") testRollbackFailureQuarantines_real();
    else if (mode == "write-throw") testExceptionDuringWriteFailsClosed();
    else if (mode == "allocate-throw") testExceptionDuringAllocFailsClosed();
    else if (mode == "register-throw") testExceptionDuringPreRegFailsClosed();
    else if (mode == "commit-throw") testExceptionDuringCommitQuarantines();
    else if (mode == "release-before-publication") testReleaseQuarantine(false);
    else if (mode == "release-after-publication") testReleaseQuarantine(true);
    else if (mode == "registration-cleanup") testCleanupQuarantine(true);
    else if (mode == "storage-cleanup") testCleanupQuarantine(false);
    else if (mode == "reservation-exhausted") testReservationExhausted();
    else if (mode == "shutdown-during-execute") testShutdownDuringExecute();
    else if (mode == "published-ownership") testAlreadyExpanded();
    else if (mode == "zero-lease") testMissingLeaseToken();
    else if (mode == "foreign-bytes") testForeignBytesQuarantine();
    else if (mode == "lease-order") testReaderLeaseHeldDuringCallbacks();
    else if (mode == "zero-alignment") testZeroAlignmentMeansOne();
    else if (mode.empty()) {
        testBudgetReject();
        testAlignmentReject();
        testOverflowReject();
        testReaderExclusionFailure();
        testAllocationFailure();
        testSnapshotMismatch();
        testWriteFailureRollsBack();
        testPartialWriteFailureRollsBack();
        testCommitRegistrationFailureRollsBack();
        testOverlapRejected();
        testMaxIndexPolicy();
        testRejectsNoPatches();
        testPreRegistrationFailureRollsBack();
        testSuccess();
    } else return 2;

    if (g_fail == 0) {
        std::printf("pool_expansion_tests: OK\n");
        return 0;
    }
    std::fprintf(stderr, "pool_expansion_tests: %d failure(s)\n", g_fail);
    return 1;
}
