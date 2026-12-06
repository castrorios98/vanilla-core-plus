#include "vcp/ptr_node_double_pool.hpp"

namespace vcp::sa {

PtrNodeDoubleLinkAdapterPlan buildPtrNodeDoubleLinkPlan(
    const PtrNodeDoubleLinkAdapterConfig& config) noexcept {
    PtrNodeDoubleLinkAdapterPlan plan;
    plan.status = PtrNodeDoubleLinkAdapterStatus::Disabled;

    if (!config.enabled) {
        // Fail closed: disabled by default. Still return a descriptive request shape
        // for tests/diagnostics, but caller must not execute it as an active patch.
        plan.request.pool_id = PtrNodeDoubleLinkPoolInfo::kPoolId;
        plan.request.original_capacity = PtrNodeDoubleLinkPoolInfo::kOriginalCapacity;
        plan.request.requested_capacity = config.requested_capacity;
        plan.request.element_size = PtrNodeDoubleLinkPoolInfo::kElementSizeBytes;
        plan.request.alignment = PtrNodeDoubleLinkPoolInfo::kDefaultAlignment;
        plan.request.memory_budget_bytes = config.memory_budget_bytes;
        plan.request.max_index = config.max_index_policy;
        return plan;
    }

    if (config.requested_capacity <= PtrNodeDoubleLinkPoolInfo::kOriginalCapacity ||
        config.memory_budget_bytes == 0) {
        plan.status = PtrNodeDoubleLinkAdapterStatus::InvalidConfig;
        return plan;
    }

    plan.request.pool_id = PtrNodeDoubleLinkPoolInfo::kPoolId;
    plan.request.original_capacity = PtrNodeDoubleLinkPoolInfo::kOriginalCapacity;
    plan.request.requested_capacity = config.requested_capacity;
    plan.request.element_size = PtrNodeDoubleLinkPoolInfo::kElementSizeBytes;
    plan.request.alignment = PtrNodeDoubleLinkPoolInfo::kDefaultAlignment;
    plan.request.memory_budget_bytes = config.memory_budget_bytes;
    plan.request.max_index = config.max_index_policy;
    plan.status = PtrNodeDoubleLinkAdapterStatus::Ok;
    return plan;
}

} // namespace vcp::sa
