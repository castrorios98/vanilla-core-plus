#include "client_fixture.h"
#include "gateway.hpp"
#include "../compat/win32_module.hpp"

#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

struct Client {
    Win32Module module;
    AbiTestAttach attach{};
    AbiTestDetach detach{};
    bool load(const wchar_t* path) {
        if (!module.load(path)) return false;
        attach = module.exported<AbiTestAttach>("AbiAttach");
        detach = module.exported<AbiTestDetach>("AbiDetach");
        return attach && detach;
    }
    bool unload() { return detach() == VCP_ABI_OK && module.unload(); }
};

struct RecordedEvent { uint32_t owner; VcpAbiEventV1 payload; };
std::array<RecordedEvent, 8> events{};
std::size_t eventCount{};
VcpAbiUnregisterV1 realUnsubscribe{};
bool refuseOnce{};

void VCP_ABI_CALL trace(uint32_t owner, const VcpAbiEventV1* event) noexcept {
    if (eventCount < events.size()) events[eventCount] = {owner, *event};
    ++eventCount;
}

bool recorded(std::size_t index, uint32_t owner, uint32_t site, uint64_t epoch,
              uint64_t sequence) noexcept {
    const auto& event = events[index];
    return index < eventCount && event.owner == owner && event.payload.site == site &&
           event.payload.epoch == epoch && event.payload.sequence == sequence &&
           event.payload.struct_size == sizeof(VcpAbiEventV1);
}

void VCP_ABI_CALL quiet(void*, const VcpAbiEventV1*) noexcept {}

VcpAbiResult VCP_ABI_CALL failUnsubscribeOnce(const VcpAbiSubscriptionV1* token) noexcept {
    if (refuseOnce) {
        refuseOnce = false;
        return VCP_ABI_BUSY;
    }
    return realUnsubscribe(token);
}

VcpAbiResult VCP_ABI_CALL queryWithRollbackFault(uint32_t major, uint32_t minMinor,
                                                VcpAbiTableV1* out, uint32_t size) noexcept {
    const auto result = VanillaPlus_QueryAbi(major, minMinor, out, size);
    if (result == VCP_ABI_OK) {
        realUnsubscribe = out->unsubscribe;
        out->unsubscribe = failUnsubscribeOnce;
    }
    return result;
}

VcpAbiQuery queryExport() noexcept {
    const auto address = GetProcAddress(GetModuleHandleW(nullptr), VCP_ABI_QUERY_SYMBOL);
    VcpAbiQuery query{};
    static_assert(sizeof(query) == sizeof(address));
    std::memcpy(&query, &address, sizeof(query));
    return query;
}

bool scenario(const wchar_t* cPath, const wchar_t* cppPath, VcpAbiQuery query,
              uint64_t generation, bool reverse) {
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator provider(ledger, generation, 1, VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART);
    Client c, cpp;
    auto& first = reverse ? cpp : c;
    auto& second = reverse ? c : cpp;
    CHECK(first.load(reverse ? cppPath : cPath) && second.load(reverse ? cPath : cppPath));
    CHECK(c.module.handle() != cpp.module.handle());
    CHECK(first.attach(query, trace) == VCP_ABI_ABSENT && second.attach(query, trace) == VCP_ABI_ABSENT);
    CHECK(provider.start() == Result::Ok && host.mount(provider) == VCP_ABI_OK);

    VcpAbiTableV1 api{};
    CHECK(query(VCP_ABI_MAJOR, VCP_ABI_MINOR, &api, sizeof(api)) == VCP_ABI_OK);
    const VcpAbiSubscribeV1 blocker{
        sizeof(blocker), 0, generation, VCP_ABI_RESTART, 10, quiet, nullptr};
    VcpAbiSubscriptionV1 token{};
    CHECK(api.subscribe(&blocker, &token, sizeof(token)) == VCP_ABI_OK);
    refuseOnce = true;
    CHECK(cpp.attach(queryWithRollbackFault, trace) == VCP_ABI_BUSY && !refuseOnce);
    eventCount = 0;
    CHECK(host.publish(generation, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK);
    CHECK(eventCount == 0 && host.retire(generation) == VCP_ABI_BUSY);
    CHECK(cpp.attach(query, trace) == VCP_ABI_INVALID);
    CHECK(cpp.detach() == VCP_ABI_OK && api.unsubscribe(&token) == VCP_ABI_OK);

    CHECK(first.attach(query, trace) == VCP_ABI_OK && second.attach(query, trace) == VCP_ABI_OK);
    CHECK(first.attach(query, trace) == VCP_ABI_INVALID && second.attach(query, trace) == VCP_ABI_INVALID);
    CHECK(host.publish(generation, VCP_ABI_TICK, {1, 2}) == VCP_ABI_OK);
    CHECK(eventCount == 2 && recorded(0, 10, VCP_ABI_TICK, 1, 2) &&
          recorded(1, 20, VCP_ABI_TICK, 1, 2));
    CHECK(host.publish(generation, VCP_ABI_RESTART, {2, 1}) == VCP_ABI_OK);
    CHECK(eventCount == 3 && recorded(2, 10, VCP_ABI_RESTART, 2, 1));
    CHECK(host.publish(generation, VCP_ABI_TICK, {1, 3}) == VCP_ABI_INVALID && eventCount == 3);
    CHECK(cpp.unload());
    CHECK(host.publish(generation, VCP_ABI_TICK, {2, 1}) == VCP_ABI_OK);
    CHECK(eventCount == 4 && recorded(3, 20, VCP_ABI_TICK, 2, 1));
    CHECK(c.unload() && host.retire(generation) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&token) == VCP_ABI_STALE);
    std::cout << (reverse ? "C++ then C" : "C then C++")
              << ": cdecl exchange, rollback, restart and cooperative unload passed\n";
    return true;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return EXIT_FAILURE;
    (void)gateway();
    const auto query = queryExport();
    return query && scenario(argv[1], argv[2], query, 1, false) &&
                   scenario(argv[1], argv[2], query, 2, true) ? EXIT_SUCCESS : EXIT_FAILURE;
}
