cmake_minimum_required(VERSION 3.20)

project(VanillaCorePlus LANGUAGES CXX)

include(CTest)

if(BUILD_TESTING)
    add_test(NAME vcp_pre_gta_protocol
        COMMAND "${CMAKE_COMMAND}" "-Dsource_dir=${CMAKE_CURRENT_SOURCE_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_pre_gta_protocol.cmake")
    add_test(NAME vcp_pre_gta_protocol_rejections
        COMMAND "${CMAKE_COMMAND}" "-Dfixtures=${CMAKE_CURRENT_BINARY_DIR}/protocol-fixtures/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_pre_gta_protocol_rejections.cmake")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VCP_BUILD_ASI "Build the inert Windows x86 ASI entry point" ${WIN32})

function(vcp_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

add_library(vcp_core STATIC
    src/capacity_limit.cpp
    src/compat_guard.cpp
    src/config.cpp
    src/distant_lights.cpp
    src/distant_lights_pool.cpp
    src/executable_identity.cpp
    src/frame_rate_correction.cpp
    src/game_timer.cpp
    src/frame_time_window.cpp
    src/game_diagnostics.cpp
    src/diagnostics_sources.cpp
    src/diagnostics_session.cpp
    src/gta_diagnostics_adapter.cpp
    src/gta_diagnostics_native.cpp
    src/log_buffer.cpp
    src/aim_sensitivity.cpp
    src/frame_pacing.cpp
    src/module_adapters.cpp
    src/native_binding.cpp
    src/patch_registry.cpp
    src/tick_broker.cpp
    src/pe_image.cpp
    src/render_state_scope.cpp
    src/sha256.cpp
    src/streaming_budget.cpp
    src/streaming_scheduler.cpp
)
target_include_directories(vcp_core PUBLIC include)

vcp_enable_warnings(vcp_core)

if(VCP_BUILD_ASI)
    if(NOT WIN32)
        message(FATAL_ERROR "The ASI target can only be built on Windows.")
    endif()
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
        message(FATAL_ERROR "Vanilla Core Plus supports Windows x86 only; configure with -A Win32.")
    endif()

    add_library(VanillaCorePlus SHARED src/asi_entry.cpp src/host_executable_win32.cpp)
    target_link_libraries(VanillaCorePlus PRIVATE vcp_core)
    vcp_enable_warnings(VanillaCorePlus)
    set_target_properties(VanillaCorePlus PROPERTIES PREFIX "" SUFFIX ".asi")
    if(BUILD_TESTING)
        # Failure fixture uses the real entry point with a different inspector.
        add_library(vcp_bootstrap_failure_fixture SHARED
            src/asi_entry.cpp tests/bootstrap_failure_fixture.cpp)
        target_link_libraries(vcp_bootstrap_failure_fixture PRIVATE vcp_core)
        vcp_enable_warnings(vcp_bootstrap_failure_fixture)
        add_executable(vcp_asi_smoke_host tests/asi_smoke_host.cpp)
        target_include_directories(vcp_asi_smoke_host PRIVATE include)
        add_dependencies(vcp_asi_smoke_host VanillaCorePlus vcp_bootstrap_failure_fixture)
        vcp_enable_warnings(vcp_asi_smoke_host)
        add_test(NAME vcp_asi_load_unload COMMAND vcp_asi_smoke_host
            "$<TARGET_FILE:VanillaCorePlus>" "$<TARGET_FILE:vcp_bootstrap_failure_fixture>")
        set_tests_properties(vcp_asi_load_unload PROPERTIES TIMEOUT 60)
        add_executable(vcp_host_file_tests tests/host_file_tests.cpp src/host_executable_win32.cpp)
        target_include_directories(vcp_host_file_tests PRIVATE src)
        target_link_libraries(vcp_host_file_tests PRIVATE vcp_core)
        vcp_enable_warnings(vcp_host_file_tests)
        add_test(NAME vcp_host_file_tests COMMAND vcp_host_file_tests)

        # CORE-050 end-to-end: the ASI accredits this synthetic host by digest,
        # samples passively, writes the bounded log and tears down cleanly.
        add_executable(vcp_asi_diagnostics_host tests/asi_diagnostics_host.cpp
            src/host_executable_win32.cpp)
        target_include_directories(vcp_asi_diagnostics_host PRIVATE src)
        target_link_libraries(vcp_asi_diagnostics_host PRIVATE vcp_core)
        vcp_enable_warnings(vcp_asi_diagnostics_host)
        add_dependencies(vcp_asi_diagnostics_host VanillaCorePlus)
        add_test(NAME vcp_asi_diagnostics_host COMMAND vcp_asi_diagnostics_host
            "$<TARGET_FILE:VanillaCorePlus>")
        set_tests_properties(vcp_asi_diagnostics_host PROPERTIES TIMEOUT 60)
    endif()
endif()

if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    add_executable(vcp_core_tests tests/core_tests.cpp)
    target_link_libraries(vcp_core_tests PRIVATE vcp_core Threads::Threads)
    vcp_enable_warnings(vcp_core_tests)
    add_test(NAME vcp_core_tests COMMAND vcp_core_tests)
endif()

if(BUILD_TESTING)
    add_executable(vcp_tick_tests tests/tick_broker_tests.cpp)
    target_link_libraries(vcp_tick_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_tick_tests)
    add_test(NAME vcp_tick_tests COMMAND vcp_tick_tests)
endif()

# Synthetic DLL host only; never loaded into GTA.
if(BUILD_TESTING AND WIN32)
    add_library(vcp_tick_client_a SHARED tests/interop/client.cpp tests/interop/client.def)
    add_library(vcp_tick_client_b SHARED tests/interop/client.cpp tests/interop/client.def)
    vcp_enable_warnings(vcp_tick_client_a)
    vcp_enable_warnings(vcp_tick_client_b)
    add_executable(vcp_interop_host tests/interop/host.cpp)
    target_link_libraries(vcp_interop_host PRIVATE vcp_core Threads::Threads)
    vcp_enable_warnings(vcp_interop_host)
    add_dependencies(vcp_interop_host vcp_tick_client_a vcp_tick_client_b)
    add_test(NAME vcp_interop_host COMMAND vcp_interop_host
        "$<TARGET_FILE:vcp_tick_client_a>" "$<TARGET_FILE:vcp_tick_client_b>")
    set_tests_properties(vcp_interop_host PROPERTIES TIMEOUT 60)
endif()

# The COMPAT-001 coordinator deals only with synthetic site byte arrays.
if(BUILD_TESTING)
    add_library(vcp_compat_fixture STATIC tests/compat/coordinator.cpp)
    target_link_libraries(vcp_compat_fixture PUBLIC vcp_core Threads::Threads)
    vcp_enable_warnings(vcp_compat_fixture)
    add_executable(vcp_compat_tests tests/compat/coordinator_tests.cpp)
    target_link_libraries(vcp_compat_tests PRIVATE vcp_compat_fixture)
    vcp_enable_warnings(vcp_compat_tests)
    add_test(NAME vcp_compat_tests COMMAND vcp_compat_tests)
endif()

if(BUILD_TESTING AND WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_library(vcp_compat_client_a SHARED tests/compat/client.cpp tests/compat/client.def)
    add_library(vcp_compat_client_b SHARED tests/compat/client.cpp tests/compat/client.def)
    vcp_enable_warnings(vcp_compat_client_a)
    vcp_enable_warnings(vcp_compat_client_b)
    add_executable(vcp_compat_host tests/compat/host.cpp)
    target_link_libraries(vcp_compat_host PRIVATE vcp_compat_fixture)
    vcp_enable_warnings(vcp_compat_host)
    add_dependencies(vcp_compat_host vcp_compat_client_a vcp_compat_client_b)
    add_test(NAME vcp_compat_host COMMAND vcp_compat_host
        "$<TARGET_FILE:vcp_compat_client_a>" "$<TARGET_FILE:vcp_compat_client_b>")
    set_tests_properties(vcp_compat_host PROPERTIES TIMEOUT 60)

    set(compat_profile_id 0)
    set(compat_consumers)
    set(compat_consumer_paths)
    foreach(profile IN ITEMS traffic gas gps police owner)
        math(EXPR compat_profile_id "${compat_profile_id} + 1")
        set(consumer vcp_consumer_${profile})
        add_library(${consumer} SHARED tests/compat/consumer.cpp tests/compat/consumer.def)
        target_compile_definitions(${consumer} PRIVATE VCP_PROFILE_ID=${compat_profile_id})
        vcp_enable_warnings(${consumer})
        list(APPEND compat_consumers ${consumer})
        list(APPEND compat_consumer_paths "$<TARGET_FILE:${consumer}>")
    endforeach()
    add_executable(vcp_consumer_host tests/compat/consumer_host.cpp)
    target_link_libraries(vcp_consumer_host PRIVATE vcp_compat_fixture)
    vcp_enable_warnings(vcp_consumer_host)
    add_dependencies(vcp_consumer_host ${compat_consumers})
    add_test(NAME vcp_consumer_host COMMAND vcp_consumer_host ${compat_consumer_paths})
    set_tests_properties(vcp_consumer_host PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING AND WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    enable_language(C)
    add_executable(vcp_abi_layout_c tests/compat_abi/layout.c)
    target_include_directories(vcp_abi_layout_c PRIVATE include)
    set_target_properties(vcp_abi_layout_c PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES)
    vcp_enable_warnings(vcp_abi_layout_c)
    add_test(NAME vcp_abi_layout_c COMMAND vcp_abi_layout_c)

    add_executable(vcp_abi_layout_cpp tests/compat_abi/layout.cpp)
    target_include_directories(vcp_abi_layout_cpp PRIVATE include)
    vcp_enable_warnings(vcp_abi_layout_cpp)
    add_test(NAME vcp_abi_layout_cpp COMMAND vcp_abi_layout_cpp)

    add_library(vcp_abi_fixture STATIC tests/compat_abi/gateway.cpp)
    target_link_libraries(vcp_abi_fixture PUBLIC vcp_compat_fixture)
    vcp_enable_warnings(vcp_abi_fixture)
    add_executable(vcp_abi_gateway_tests tests/compat_abi/gateway_test.cpp)
    target_link_libraries(vcp_abi_gateway_tests PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_abi_gateway_tests)
    add_test(NAME vcp_abi_gateway_tests COMMAND vcp_abi_gateway_tests)

    # CORE-041 cooperative interop: load order, duplicates, revocation, late
    # callbacks, receipts before the first tick and the disabled handoff policy.
    add_executable(vcp_abi_interop_tests tests/compat_abi/field_interop_041_test.cpp)
    target_link_libraries(vcp_abi_interop_tests PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_abi_interop_tests)
    add_test(NAME vcp_abi_interop_tests COMMAND vcp_abi_interop_tests)

    add_executable(vcp_abi_interop_bench tests/compat_abi/interop_bench.cpp)
    target_link_libraries(vcp_abi_interop_bench PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_abi_interop_bench)

    add_executable(vcp_abi_fault_recovery_tests tests/compat_abi/fault_recovery_test.cpp)
    target_link_libraries(vcp_abi_fault_recovery_tests PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_abi_fault_recovery_tests)
    add_test(NAME vcp_abi_fault_recovery_tests COMMAND vcp_abi_fault_recovery_tests)
    set_tests_properties(vcp_abi_fault_recovery_tests PROPERTIES TIMEOUT 30)

    add_executable(vcp_native_clock_host tests/compat_abi/native_clock_host.cpp
        tests/compat_abi/traffic_frame_adapter.cpp)
    target_link_libraries(vcp_native_clock_host PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_native_clock_host)
    add_test(NAME vcp_native_clock_host COMMAND vcp_native_clock_host)
    set_tests_properties(vcp_native_clock_host PROPERTIES TIMEOUT 30)

    add_executable(vcp_hook_ownership_host tests/compat_abi/hook_ownership_host.cpp
        tests/compat_abi/traffic_frame_adapter.cpp)
    target_link_libraries(vcp_hook_ownership_host PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_hook_ownership_host)
    add_test(NAME vcp_hook_ownership_host COMMAND vcp_hook_ownership_host)
    set_tests_properties(vcp_hook_ownership_host PROPERTIES TIMEOUT 30)

    add_library(vcp_abi_client_c SHARED tests/compat_abi/client_c.c tests/compat_abi/client.def)
    target_include_directories(vcp_abi_client_c PRIVATE include)
    set_target_properties(vcp_abi_client_c PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES)
    vcp_enable_warnings(vcp_abi_client_c)
    add_library(vcp_abi_client_cpp SHARED tests/compat_abi/client_cpp.cpp tests/compat_abi/client.def)
    target_include_directories(vcp_abi_client_cpp PRIVATE include)
    vcp_enable_warnings(vcp_abi_client_cpp)
    add_executable(vcp_abi_host tests/compat_abi/host.cpp tests/compat_abi/host.def)
    set_target_properties(vcp_abi_host PROPERTIES ENABLE_EXPORTS TRUE)
    target_link_libraries(vcp_abi_host PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_abi_host)
    add_dependencies(vcp_abi_host vcp_abi_client_c vcp_abi_client_cpp)
    add_test(NAME vcp_abi_host COMMAND vcp_abi_host
        "$<TARGET_FILE:vcp_abi_client_c>" "$<TARGET_FILE:vcp_abi_client_cpp>")
    set_tests_properties(vcp_abi_host PROPERTIES TIMEOUT 60)

    add_library(vcp_traffic_passive_client SHARED
        tests/compat_abi/traffic_passive.cpp tests/compat_abi/traffic_passive.def)
    target_include_directories(vcp_traffic_passive_client PRIVATE include)
    vcp_enable_warnings(vcp_traffic_passive_client)
    add_executable(vcp_traffic_passive_host tests/compat_abi/traffic_passive_host.cpp)
    target_link_libraries(vcp_traffic_passive_host PRIVATE vcp_abi_fixture)
    vcp_enable_warnings(vcp_traffic_passive_host)
    add_dependencies(vcp_traffic_passive_host vcp_traffic_passive_client)
    add_test(NAME vcp_traffic_passive_host COMMAND vcp_traffic_passive_host
        "$<TARGET_FILE:vcp_traffic_passive_client>")
    set_tests_properties(vcp_traffic_passive_host PROPERTIES TIMEOUT 60)

    set(VCP_MODULE_PILOT_ROOT "" CACHE PATH "Local source inputs for the optional module pilot")
    if(VCP_MODULE_PILOT_ROOT)
        include(tests/compat_abi/module_pilot.cmake)
    endif()
    set(VCP_TRAFFIC_D3_ROOT "" CACHE PATH "Local pinned Traffic D3 sources for the optional callback test")
    if(VCP_TRAFFIC_D3_ROOT)
        include(tests/compat_abi/traffic_frame_adapter.cmake)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(vcp_boot_tests tests/bootstrap_tests.cpp)
    target_link_libraries(vcp_boot_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_boot_tests)
    add_test(NAME vcp_boot_tests COMMAND vcp_boot_tests)
endif()

# Pure synthetic byte-buffer safety model. Not linked into the ASI.
if(BUILD_TESTING)
    add_executable(vcp_patch_model_tests tests/patch_model_tests.cpp)
    target_include_directories(vcp_patch_model_tests PRIVATE tests)
    vcp_enable_warnings(vcp_patch_model_tests)
    add_test(NAME vcp_patch_model_tests COMMAND vcp_patch_model_tests)
endif()

if(BUILD_TESTING)
    add_executable(vcp_parser_mutation_tests tests/parser_mutation_tests.cpp)
    target_link_libraries(vcp_parser_mutation_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_parser_mutation_tests)
    add_test(NAME vcp_parser_mutation_tests COMMAND vcp_parser_mutation_tests)
endif()



option(VCP_BUILD_RESILIENCE_TESTS "Enable the bounded experimental resilience suite" OFF)
if(BUILD_TESTING AND VCP_BUILD_RESILIENCE_TESTS)
    add_executable(vcp_resilience_tests tests/resilience_tests.cpp)
    target_link_libraries(vcp_resilience_tests PRIVATE vcp_compat_fixture)
    vcp_enable_warnings(vcp_resilience_tests)
    add_test(NAME vcp_resilience_portable COMMAND vcp_resilience_tests)
    set_tests_properties(vcp_resilience_portable PROPERTIES LABELS resilience TIMEOUT 90)

    if(TARGET vcp_asi_smoke_host)
        add_test(NAME vcp_resilience_resource_controls COMMAND vcp_asi_smoke_host --resource-controls)
        add_test(NAME vcp_resilience_asi_host COMMAND vcp_asi_smoke_host --resilience
            "$<TARGET_FILE:VanillaCorePlus>" "$<TARGET_FILE:vcp_bootstrap_failure_fixture>")
        set_tests_properties(vcp_resilience_resource_controls PROPERTIES LABELS resilience TIMEOUT 30)
        set_tests_properties(vcp_resilience_asi_host PROPERTIES LABELS resilience TIMEOUT 120)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(vcp_coop_producer_model prototypes/cooperative/coop_producer_test.cpp)
    target_link_libraries(vcp_coop_producer_model PRIVATE Threads::Threads)
    vcp_enable_warnings(vcp_coop_producer_model)
    add_test(NAME vcp_coop_producer_model COMMAND vcp_coop_producer_model)
endif()

# CORE-026 portable identity/integrity conformance suite. Contract-only and
# self-contained: it includes no production header and links nothing into the ASI.
if(BUILD_TESTING)
    add_executable(vcp_core026_identity_tests tests/core026/core_026_tests.cpp)
    target_include_directories(vcp_core026_identity_tests PRIVATE tests/core026)
    vcp_enable_warnings(vcp_core026_identity_tests)
    add_test(NAME vcp_core026_identity_tests COMMAND vcp_core026_identity_tests)
    set_tests_properties(vcp_core026_identity_tests PROPERTIES TIMEOUT 60)
endif()

# FPS-001 frame-rate correction. Portable math only: no hook, no game memory,
# and nothing in this target is called by the ASI entry point. The correction is
# part of vcp_core so a future authorized adapter links one implementation.
if(BUILD_TESTING)
    add_executable(vcp_fps001_tests tests/fps001_tests.cpp)
    target_link_libraries(vcp_fps001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_fps001_tests)
    add_test(NAME vcp_fps001_tests COMMAND vcp_fps001_tests)
    set_tests_properties(vcp_fps001_tests PROPERTIES TIMEOUT 60)
endif()

# FIX-001 corrected game timer. Portable only: no hook, no game memory, and the
# ASI entry point never calls it.
if(BUILD_TESTING)
    add_executable(vcp_fix001_tests tests/fix001_tests.cpp)
    target_link_libraries(vcp_fix001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_fix001_tests)
    add_test(NAME vcp_fix001_tests COMMAND vcp_fix001_tests)
    set_tests_properties(vcp_fix001_tests PROPERTIES TIMEOUT 60)
endif()

# MEM-001 streaming budget. Pure arithmetic: no allocation and no game memory.
if(BUILD_TESTING)
    add_executable(vcp_mem001_tests tests/mem001_tests.cpp)
    target_link_libraries(vcp_mem001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_mem001_tests)
    add_test(NAME vcp_mem001_tests COMMAND vcp_mem001_tests)
    set_tests_properties(vcp_mem001_tests PROPERTIES TIMEOUT 60)
endif()

# LIMIT-001 reversible capacity limit. Synthetic pools and allocator only.
if(BUILD_TESTING)
    add_executable(vcp_limit001_tests tests/limit001_tests.cpp)
    target_link_libraries(vcp_limit001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_limit001_tests)
    add_test(NAME vcp_limit001_tests COMMAND vcp_limit001_tests)
    set_tests_properties(vcp_limit001_tests PROPERTIES TIMEOUT 60)
endif()

# RENDER-001 distant lights/LOD selector. Pure math: no RenderWare, no hook.
if(BUILD_TESTING)
    add_executable(vcp_render001_tests tests/render001_tests.cpp)
    target_link_libraries(vcp_render001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_render001_tests)
    add_test(NAME vcp_render001_tests COMMAND vcp_render001_tests)
    set_tests_properties(vcp_render001_tests PROPERTIES TIMEOUT 60)

    # CORE-042 distant light pool: fade clock, fixed pool, deterministic selection.
    # The RENDER-001 suite above stays untouched.
    add_executable(vcp_distant_pool_tests tests/distant_pool_tests.cpp)
    target_link_libraries(vcp_distant_pool_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_distant_pool_tests)
    add_test(NAME vcp_distant_pool_tests COMMAND vcp_distant_pool_tests)
    set_tests_properties(vcp_distant_pool_tests PROPERTIES TIMEOUT 60)

    add_executable(vcp_distant_pool_bench tests/distant_pool_bench.cpp)
    target_link_libraries(vcp_distant_pool_bench PRIVATE vcp_core)
    vcp_enable_warnings(vcp_distant_pool_bench)

    # CORE-046 portable conflict prevention: per-property authority, consent,
    # selective suspension, uncertainty without retries, per-feature gate.
    # Host only, no hook, no game memory. The suites above stay untouched.
    add_executable(vcp_compat_guard_tests tests/compat_guard_tests.cpp)
    target_link_libraries(vcp_compat_guard_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_compat_guard_tests)
    add_test(NAME vcp_compat_guard_tests COMMAND vcp_compat_guard_tests)
    set_tests_properties(vcp_compat_guard_tests PROPERTIES TIMEOUT 60)

    add_executable(vcp_compat_guard_bench tests/compat_guard_bench.cpp)
    target_link_libraries(vcp_compat_guard_bench PRIVATE vcp_core)
    vcp_enable_warnings(vcp_compat_guard_bench)
endif()

# RENDER-002 alpha-test state scope. Mock sink only: no RenderWare, no hook.
if(BUILD_TESTING)
    add_executable(vcp_render002_tests tests/render002_tests.cpp)
    target_link_libraries(vcp_render002_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_render002_tests)
    add_test(NAME vcp_render002_tests COMMAND vcp_render002_tests)
    set_tests_properties(vcp_render002_tests PROPERTIES TIMEOUT 60)
endif()

# CORE-028 adapter gating and INI integration. No hooks, no native calls.
if(BUILD_TESTING)
    add_executable(vcp_adapter_tests tests/adapter_tests.cpp)
    target_link_libraries(vcp_adapter_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_adapter_tests)
    add_test(NAME vcp_adapter_tests COMMAND vcp_adapter_tests)
    set_tests_properties(vcp_adapter_tests PROPERTIES TIMEOUT 60)
endif()

# STREAM-001 bounded streaming scheduler. No disk, no game memory, no hook.
if(BUILD_TESTING)
    add_executable(vcp_stream001_tests tests/streaming001_tests.cpp)
    target_link_libraries(vcp_stream001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_stream001_tests)
    add_test(NAME vcp_stream001_tests COMMAND vcp_stream001_tests)
    set_tests_properties(vcp_stream001_tests PROPERTIES TIMEOUT 60)
endif()

# NATIVE-001 admission/rollback contract. Synthetic memory only: no game.
if(BUILD_TESTING)
    add_executable(vcp_native001_tests tests/native001_tests.cpp)
    target_link_libraries(vcp_native001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_native001_tests)
    add_test(NAME vcp_native001_tests COMMAND vcp_native001_tests)
    set_tests_properties(vcp_native001_tests PROPERTIES TIMEOUT 60)
endif()

# FREEBUFF-CORE-047 passive automatic diagnostics. Synthetic frames only:
# no hook, no game memory, no disk write and no player input.
if(BUILD_TESTING)
    add_executable(vcp_diagnostics_tests tests/game_diagnostics_tests.cpp)
    target_link_libraries(vcp_diagnostics_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_diagnostics_tests)
    add_test(NAME vcp_diagnostics_tests COMMAND vcp_diagnostics_tests)
    set_tests_properties(vcp_diagnostics_tests PROPERTIES TIMEOUT 60)

    add_executable(vcp_diagnostics_bench tests/game_diagnostics_bench.cpp)
    target_link_libraries(vcp_diagnostics_bench PRIVATE vcp_core)
    vcp_enable_warnings(vcp_diagnostics_bench)

    # FREEBUFF-CORE-048 session, bounded log, rotation and incident reuse.
    add_executable(vcp_diagnostics_session_tests tests/diagnostics_session_tests.cpp)
    target_link_libraries(vcp_diagnostics_session_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_diagnostics_session_tests)
    add_test(NAME vcp_diagnostics_session_tests COMMAND vcp_diagnostics_session_tests)
    set_tests_properties(vcp_diagnostics_session_tests PROPERTIES TIMEOUT 120)

    # FREEBUFF-CORE-049 passive GTA diagnostics adapter: accreditation gate,
    # caller-supplied frames, verified streaming view, isolated stutter detection.
    add_executable(vcp_gta_diagnostics_adapter_tests tests/gta_diagnostics_adapter_tests.cpp)
    target_link_libraries(vcp_gta_diagnostics_adapter_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_gta_diagnostics_adapter_tests)
    add_test(NAME vcp_gta_diagnostics_adapter_tests COMMAND vcp_gta_diagnostics_adapter_tests)
    set_tests_properties(vcp_gta_diagnostics_adapter_tests PROPERTIES TIMEOUT 120)

    # CORE-050 accredited passive native source: fingerprint gate, read-only
    # sampling through an injected reader, sustained-pressure tracker.
    add_executable(vcp_gta_diagnostics_native_tests tests/gta_diagnostics_native_tests.cpp)
    target_link_libraries(vcp_gta_diagnostics_native_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_gta_diagnostics_native_tests)
    add_test(NAME vcp_gta_diagnostics_native_tests COMMAND vcp_gta_diagnostics_native_tests)
    set_tests_properties(vcp_gta_diagnostics_native_tests PROPERTIES TIMEOUT 60)
endif()

# VIGIL-001 precise frame pacing and AIM-001 vertical sensitivity.
if(BUILD_TESTING)
    add_executable(vcp_framepacing001_tests tests/framepacing001_tests.cpp)
    target_link_libraries(vcp_framepacing001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_framepacing001_tests)
    add_test(NAME vcp_framepacing001_tests COMMAND vcp_framepacing001_tests)
    set_tests_properties(vcp_framepacing001_tests PROPERTIES TIMEOUT 60)

    add_executable(vcp_aim001_tests tests/aim001_tests.cpp)
    target_link_libraries(vcp_aim001_tests PRIVATE vcp_core)
    vcp_enable_warnings(vcp_aim001_tests)
    add_test(NAME vcp_aim001_tests COMMAND vcp_aim001_tests)
    set_tests_properties(vcp_aim001_tests PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING AND WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_library(vcp_private_traffic_receiver SHARED
        tests/coop_private/receiver.cpp tests/coop_private/receiver.def)
    target_include_directories(vcp_private_traffic_receiver PRIVATE include "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(vcp_private_traffic_receiver PRIVATE Threads::Threads)
    vcp_enable_warnings(vcp_private_traffic_receiver)

    add_executable(vcp_private_traffic_host tests/coop_private/host.cpp)
    target_include_directories(vcp_private_traffic_host PRIVATE include)
    target_link_libraries(vcp_private_traffic_host PRIVATE Threads::Threads)
    add_dependencies(vcp_private_traffic_host vcp_private_traffic_receiver)
    vcp_enable_warnings(vcp_private_traffic_host)

    add_executable(vcp_private_traffic_layout_c tests/coop_private/layout.c)
    target_include_directories(vcp_private_traffic_layout_c PRIVATE include)
    set_target_properties(vcp_private_traffic_layout_c PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES)
    vcp_enable_warnings(vcp_private_traffic_layout_c)

    add_test(NAME vcp_private_traffic_layout_c COMMAND vcp_private_traffic_layout_c)
    add_test(NAME vcp_private_traffic_host COMMAND vcp_private_traffic_host
        "$<TARGET_FILE:vcp_private_traffic_receiver>")
    set_tests_properties(vcp_private_traffic_host PROPERTIES TIMEOUT 30)
endif()
