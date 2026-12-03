#include "gateway.hpp"

#include <Windows.h>

#include <cstdlib>
#include <iostream>
#include <new>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return EXIT_FAILURE; } } while (false)

struct Callback {
    const VcpAbiTableV1& api;
    VcpAbiSubscriptionV1 token{};
    unsigned count{};
    VcpAbiResult unsubscribeResult = VCP_ABI_INVALID;
    VcpAbiResult retireResult = VCP_ABI_INVALID;
};

void VCP_ABI_CALL observe(void* userdata, const VcpAbiEventV1* event) noexcept {
    auto& callback = *static_cast<Callback*>(userdata);
    if (event->struct_size == sizeof(*event) && event->site == VCP_ABI_TICK &&
        event->epoch == 1 && event->sequence == 1) {
        ++callback.count;
    }
    callback.unsubscribeResult = callback.api.unsubscribe(&callback.token);
    callback.retireResult = gateway().retire(callback.token.generation);
}

void VCP_ABI_CALL discard(void*, const VcpAbiEventV1*) noexcept {}

} // namespace

int main() {
    auto& host = gateway();
    struct TableBuffer { VcpAbiTableV1 table{}; uint32_t tail = 0xA5A5; } tableBuffer;
    auto& api = tableBuffer.table;
    CHECK(VanillaPlus_QueryAbi(1, 0, nullptr, 0) == VCP_ABI_INVALID);
    CHECK(VanillaPlus_QueryAbi(1, 0, &api, 27) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(VanillaPlus_QueryAbi(2, 0, &api, sizeof(api)) == VCP_ABI_VERSION);
    CHECK(VanillaPlus_QueryAbi(1, 2, &api, sizeof(api)) == VCP_ABI_VERSION);
    CHECK(VanillaPlus_QueryAbi(1, 1, &api, sizeof(api)) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(api.struct_size == 0 && tableBuffer.tail == 0xA5A5);
    CHECK(VanillaPlus_QueryAbi(1, 0, &api, sizeof(tableBuffer)) == VCP_ABI_OK);
    CHECK(api.struct_size == 28 && api.major == 1 && api.minor == 0 && api.reserved == 0);
    CHECK(tableBuffer.tail == 0xA5A5);
    struct ExtendedBuffer { VcpAbiTableV1_1 table{}; uint32_t tail = 0xFACE; } extendedBuffer;
    auto& extendedApi = extendedBuffer.table;
    CHECK(VanillaPlus_QueryAbi(1, 1, &extendedApi.v1, sizeof(extendedBuffer)) == VCP_ABI_OK);
    CHECK(extendedApi.v1.struct_size == 32 && extendedApi.v1.minor == 1 &&
          extendedApi.discover_project && extendedBuffer.tail == 0xFACE);

    struct ProviderBuffer { VcpAbiProviderV1 provider{}; uint32_t tail = 0xCAFE; } providerBuffer;
    auto& description = providerBuffer.provider;
    description.generation = 99;
    CHECK(api.discover(0, 0, &description, sizeof(description)) == VCP_ABI_ABSENT);
    CHECK(description.generation == 99);
    CHECK(api.discover(0, 0, &description, 23) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(api.discover(0, 0, nullptr, 24) == VCP_ABI_INVALID);

    Sites bytes{};
    const Sites original{};
    SiteLedger ledger(bytes, original), otherLedger(original, original);
    constexpr auto limited = VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART;
    void* region = VirtualAlloc(nullptr, sizeof(Coordinator), MEM_COMMIT | MEM_RESERVE,
                                PAGE_READWRITE);
    CHECK(region);
    auto* first = new(region) Coordinator(ledger, 1, 1, limited);
    Coordinator second(otherLedger, 2, 1);
    CHECK(first->start() == Result::Ok && host.mount(*first) == VCP_ABI_OK);
    CHECK(host.mount(*first) == VCP_ABI_STALE);
    CHECK(second.start() == Result::Ok && host.mount(second, VCP_ABI_PROJECT_GPS) == VCP_ABI_OK);
    CHECK(extendedApi.discover_project(VCP_ABI_PROJECT_CORE_PLUS, 0, 0, &description,
                                       sizeof(description)) == VCP_ABI_AMBIGUOUS);
    CHECK(api.discover(VCP_ABI_CAP_TICK, 0, &description, sizeof(description)) == VCP_ABI_AMBIGUOUS);
    VcpAbiSubscribeV1 request{sizeof(request), 0, 1, VCP_ABI_TICK, 10, discard, nullptr};
    VcpAbiSubscriptionV1 output{99, 77};
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_AMBIGUOUS);
    CHECK(host.publish(1, VCP_ABI_TICK, {1, 1}) == VCP_ABI_AMBIGUOUS);
    CHECK(host.retire(2) == VCP_ABI_OK);
    CHECK(api.discover(VCP_ABI_CAP_RADAR_MAP, 0, &description, sizeof(description)) ==
          VCP_ABI_UNSUPPORTED);
    CHECK(api.discover(0x80000000u, 0, &description, sizeof(description)) == VCP_ABI_UNSUPPORTED);
    CHECK(api.discover(VCP_ABI_CAP_TICK, VCP_ABI_CAP_RESTART | 0x80000000u, &description,
                       sizeof(providerBuffer)) == VCP_ABI_OK);
    CHECK(description.struct_size == 24 && description.reserved == 0 &&
          description.generation == 1 && description.capabilities == limited &&
          description.negotiated == limited && providerBuffer.tail == 0xCAFE);
    CHECK(extendedApi.discover_project(0, 0, 0, &description, sizeof(description)) == VCP_ABI_INVALID);
    CHECK(extendedApi.discover_project(VCP_ABI_PROJECT_GPS, 0, 0, &description,
                                       sizeof(description)) == VCP_ABI_UNSUPPORTED);
    CHECK(extendedApi.discover_project(VCP_ABI_PROJECT_CORE_PLUS, limited, 0, &description,
                                       sizeof(description)) == VCP_ABI_OK);
    request.generation = description.generation;
    request.site = VCP_ABI_RADAR_MAP;
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_UNSUPPORTED);
    request.site = VCP_ABI_TICK;
    request.struct_size = 4;
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_BUFFER_TOO_SMALL);
    request.struct_size = sizeof(request);
    request.reserved = 1;
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_INVALID);
    request.reserved = 0;
    CHECK(api.subscribe(&request, &output, 15) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(output.generation == 99 && output.serial == 77);

    Callback callback{api};
    request.callback = observe;
    request.userdata = &callback;
    struct RequestExtension { VcpAbiSubscribeV1 prefix; uint64_t tail; };
    RequestExtension extension{request, 0x11223344};
    extension.prefix.struct_size = sizeof(extension);
    CHECK(api.subscribe(&extension.prefix, &callback.token, sizeof(callback.token)) == VCP_ABI_OK);
    CHECK(extension.tail == 0x11223344 && callback.token.generation == 1 && callback.token.serial);
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_DUPLICATE);
    CHECK(output.generation == 99 && output.serial == 77);

    VcpAbiResult wrongDetach = VCP_ABI_OK, wrongPublish = VCP_ABI_OK, wrongDiscover = VCP_ABI_OK;
    std::thread worker([&] {
        wrongDetach = api.unsubscribe(&callback.token);
        wrongPublish = host.publish(1, VCP_ABI_TICK, {1, 1});
        wrongDiscover = extendedApi.discover_project(VCP_ABI_PROJECT_CORE_PLUS, 0, 0,
                                                       &description, sizeof(description));
    });
    worker.join();
    CHECK(wrongDetach == VCP_ABI_WRONG_THREAD && wrongPublish == VCP_ABI_WRONG_THREAD &&
          wrongDiscover == VCP_ABI_WRONG_THREAD);
    CHECK(host.retire(1) == VCP_ABI_BUSY);
    CHECK(host.publish(1, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK);
    CHECK(callback.count == 1 && callback.unsubscribeResult == VCP_ABI_BUSY &&
          callback.retireResult == VCP_ABI_BUSY);

    bytes[VCP_ABI_RADAR_MAP][0] = 0xAC;
    CHECK(api.discover(0, 0, &description, sizeof(description)) == VCP_ABI_CONFLICT);
    bytes = original;
    CHECK(host.publish(1, VCP_ABI_TICK, {1, 2}) == VCP_ABI_CONFLICT && callback.count == 1);
    CHECK(api.unsubscribe(&callback.token) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&callback.token) == VCP_ABI_STALE);
    CHECK(host.retire(1) == VCP_ABI_OK);
    first->~Coordinator();
    CHECK(VirtualFree(region, 0, MEM_RELEASE));
    CHECK(api.unsubscribe(&callback.token) == VCP_ABI_STALE);
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_STALE);
    CHECK(host.publish(1, VCP_ABI_TICK, {1, 2}) == VCP_ABI_STALE);
    CHECK(api.discover(0, 0, &description, sizeof(description)) == VCP_ABI_ABSENT);
    Coordinator replacement(ledger, 3, 1, limited);
    CHECK(replacement.start() == Result::Ok && host.mount(replacement) == VCP_ABI_OK);
    CHECK(api.discover(VCP_ABI_CAP_TICK, 0, &description, sizeof(description)) == VCP_ABI_OK);
    CHECK(description.generation == 3 && api.unsubscribe(&callback.token) == VCP_ABI_STALE);
    CHECK(host.retire(3) == VCP_ABI_OK);
    constexpr auto limit = UINT64_MAX;
    Coordinator exhaustedGeneration(otherLedger, limit, 1, limited);
    CHECK(exhaustedGeneration.start() == Result::Ok);
    CHECK(host.mount(exhaustedGeneration) == VCP_ABI_CAPACITY);
    CHECK(exhaustedGeneration.close() == Result::Ok);
    Coordinator lastProvider(ledger, limit - 1, 1, limited, limit - 1);
    CHECK(lastProvider.start() == Result::Ok && host.mount(lastProvider) == VCP_ABI_OK);
    request.generation = limit - 1;
    request.callback = discard;
    request.userdata = nullptr;
    VcpAbiSubscriptionV1 lastToken{};
    CHECK(api.subscribe(&request, &lastToken, sizeof(lastToken)) == VCP_ABI_OK);
    CHECK(lastToken.generation == limit - 1 && lastToken.serial == limit - 1);
    ++request.consumer;
    CHECK(api.subscribe(&request, &output, sizeof(output)) == VCP_ABI_CAPACITY);
    CHECK(output.generation == 99 && output.serial == 77);
    CHECK(api.unsubscribe(&lastToken) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&lastToken) == VCP_ABI_STALE);
    CHECK(host.retire(limit - 1) == VCP_ABI_OK);
    // Give the wrapped candidate a fresh ledger so only the gateway rejects it.
    SiteLedger freshLedger(original, original);
    Coordinator wrappedCandidate(freshLedger, 4, 1, limited);
    CHECK(wrappedCandidate.start() == Result::Ok && host.mount(wrappedCandidate) == VCP_ABI_STALE);
    CHECK(wrappedCandidate.close() == Result::Ok);
    std::cout << "ABI negotiation, bounds, stale references, ownership and safe retry passed\n";
}
