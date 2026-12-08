#include "vcp/ptr_node_double_pool.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>

using vcp::sa::PtrNodeDoubleLinkAdapterConfig;
using vcp::sa::PtrNodeDoubleLinkAdapterStatus;
using vcp::sa::PtrNodeDoubleLinkPoolInfo;
using vcp::sa::buildPtrNodeDoubleLinkPlan;

namespace {
int g_fail = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "CHECK FAILED: %s (%s:%d)\n", #expr, __FILE__, __LINE__); ++g_fail; } } while(0)
#define CHECK_EQ(a,b) do { auto _a=(a); auto _b=(b); if (!(_a==_b)) { std::fprintf(stderr, "CHECK_EQ FAILED: %s != %s (%s:%d)\n", #a, #b, __FILE__, __LINE__); ++g_fail; } } while(0)

void testDisabledByDefault() {
    PtrNodeDoubleLinkAdapterConfig cfg;
    auto plan = buildPtrNodeDoubleLinkPlan(cfg);
    CHECK_EQ(plan.status, PtrNodeDoubleLinkAdapterStatus::Disabled);
    CHECK_EQ(plan.request.pool_id, PtrNodeDoubleLinkPoolInfo::kPoolId);
    CHECK_EQ(plan.request.original_capacity, static_cast<std::uint64_t>(3200));
    CHECK_EQ(plan.request.element_size, static_cast<std::uint64_t>(12));
}

void testRejectsWhenEnabledButInvalid() {
    PtrNodeDoubleLinkAdapterConfig cfg;
    cfg.enabled = true;
    cfg.requested_capacity = 3200;
    cfg.memory_budget_bytes = 100000;
    auto plan = buildPtrNodeDoubleLinkPlan(cfg);
    CHECK_EQ(plan.status, PtrNodeDoubleLinkAdapterStatus::InvalidConfig);
}

void testBuildsPlanWhenEnabledAndValid() {
    PtrNodeDoubleLinkAdapterConfig cfg;
    cfg.enabled = true;
    cfg.requested_capacity = 6400;
    cfg.memory_budget_bytes = 6400 * 12;
    auto plan = buildPtrNodeDoubleLinkPlan(cfg);
    CHECK_EQ(plan.status, PtrNodeDoubleLinkAdapterStatus::Ok);
    CHECK_EQ(plan.request.requested_capacity, static_cast<std::uint64_t>(6400));
    CHECK_EQ(plan.request.original_capacity, static_cast<std::uint64_t>(3200));
    CHECK_EQ(plan.request.element_size, static_cast<std::uint64_t>(12));
    CHECK_EQ(plan.request.alignment, static_cast<std::uint64_t>(4));
    CHECK_EQ(plan.request.memory_budget_bytes, static_cast<std::uint64_t>(6400 * 12));
}

void testValidationBoundaries() {
    PtrNodeDoubleLinkAdapterConfig cfg;
    cfg.enabled = true;
    cfg.requested_capacity = 6400;
    cfg.memory_budget_bytes = 6400 * 12 - 1;
    CHECK_EQ(buildPtrNodeDoubleLinkPlan(cfg).status, PtrNodeDoubleLinkAdapterStatus::InvalidConfig);
    ++cfg.memory_budget_bytes;
    cfg.max_index_policy = 6398;
    CHECK_EQ(buildPtrNodeDoubleLinkPlan(cfg).status, PtrNodeDoubleLinkAdapterStatus::InvalidConfig);
    ++cfg.max_index_policy;
    CHECK_EQ(buildPtrNodeDoubleLinkPlan(cfg).status, PtrNodeDoubleLinkAdapterStatus::Ok);

    cfg.max_index_policy = 0;
    cfg.memory_budget_bytes = (std::numeric_limits<std::uint64_t>::max)();
    cfg.requested_capacity = (std::numeric_limits<std::uint32_t>::max)() /
        PtrNodeDoubleLinkPoolInfo::kElementSizeBytes;
    CHECK_EQ(buildPtrNodeDoubleLinkPlan(cfg).status, PtrNodeDoubleLinkAdapterStatus::Ok);
    ++cfg.requested_capacity;
    CHECK_EQ(buildPtrNodeDoubleLinkPlan(cfg).status, PtrNodeDoubleLinkAdapterStatus::InvalidConfig);
    cfg.requested_capacity = cfg.memory_budget_bytes;
    CHECK_EQ(buildPtrNodeDoubleLinkPlan(cfg).status, PtrNodeDoubleLinkAdapterStatus::InvalidConfig);
}

} // namespace

int main() {
    testDisabledByDefault();
    testRejectsWhenEnabledButInvalid();
    testBuildsPlanWhenEnabledAndValid();
    testValidationBoundaries();
    if (g_fail == 0) {
        std::printf("ptr_node_double_pool_tests: OK\n");
        return 0;
    }
    std::fprintf(stderr, "ptr_node_double_pool_tests: %d failure(s)\n", g_fail);
    return 1;
}
