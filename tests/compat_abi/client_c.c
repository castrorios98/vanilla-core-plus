#include "client_fixture.h"

static VcpAbiTableV1 table;
static VcpAbiSubscriptionV1 token;
static AbiTestTrace trace_event;

static void VCP_ABI_CALL callback(void* userdata, const VcpAbiEventV1* event) {
    if (userdata == &token && event->struct_size >= sizeof(*event)) trace_event(20, event);
}

VcpAbiResult VCP_ABI_CALL AbiAttach(VcpAbiQuery query, AbiTestTrace trace) {
    VcpAbiProviderV1 provider;
    VcpAbiSubscribeV1 request = {sizeof(request), 0, 0, VCP_ABI_TICK, 20, callback, &token};
    VcpAbiResult result;
    if (token.serial || !query || !trace) return VCP_ABI_INVALID;
    result = query(VCP_ABI_MAJOR, VCP_ABI_MINOR, &table, sizeof(table));
    if (result != VCP_ABI_OK) return result;
    result = table.discover(VCP_ABI_CAP_TICK, 0, &provider, sizeof(provider));
    if (result != VCP_ABI_OK) return result;
    request.generation = provider.generation;
    result = table.subscribe(&request, &token, sizeof(token));
    if (result == VCP_ABI_OK) trace_event = trace;
    return result;
}

VcpAbiResult VCP_ABI_CALL AbiDetach(void) {
    VcpAbiResult result;
    if (!token.serial) return VCP_ABI_OK;
    result = table.unsubscribe(&token);
    if (result == VCP_ABI_OK) {
        token.generation = 0;
        token.serial = 0;
        trace_event = NULL;
    }
    return result;
}
