cmake_minimum_required(VERSION 3.20)

project(VanillaCorePlus LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VCP_BUILD_ASI "Build the inert Windows x86 ASI entry point" ${WIN32})

add_library(vcp_core STATIC
    src/config.cpp
    src/executable_identity.cpp
    src/frame_time_window.cpp
    src/log_buffer.cpp
    src/patch_registry.cpp
    src/tick_broker.cpp
    src/pe_image.cpp
    src/sha256.cpp
)
target_include_directories(vcp_core PUBLIC include)

if(MSVC)
    target_compile_options(vcp_core PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(vcp_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(VCP_BUILD_ASI)
    if(NOT WIN32)
        message(FATAL_ERROR "The ASI target can only be built on Windows.")
    endif()
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
        message(FATAL_ERROR "Vanilla Core Plus supports Windows x86 only; configure with -A Win32.")
    endif()

    add_library(VanillaCorePlus SHARED src/asi_entry.cpp src/host_executable_win32.cpp)
    target_link_libraries(VanillaCorePlus PRIVATE vcp_core)
    if(MSVC)
        target_compile_options(VanillaCorePlus PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(VanillaCorePlus PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    set_target_properties(VanillaCorePlus PROPERTIES PREFIX "" SUFFIX ".asi")
    if(BUILD_TESTING)
        add_executable(vcp_asi_smoke_host tests/asi_smoke_host.cpp)
        target_include_directories(vcp_asi_smoke_host PRIVATE include)
        add_dependencies(vcp_asi_smoke_host VanillaCorePlus)
        if(MSVC)
            target_compile_options(vcp_asi_smoke_host PRIVATE /W4 /WX /permissive-)
        endif()
        add_test(NAME vcp_asi_load_unload COMMAND vcp_asi_smoke_host "$<TARGET_FILE:VanillaCorePlus>")
        set_tests_properties(vcp_asi_load_unload PROPERTIES TIMEOUT 60)
        add_executable(vcp_host_file_tests tests/host_file_tests.cpp src/host_executable_win32.cpp)
        target_link_libraries(vcp_host_file_tests PRIVATE vcp_core)
        if(MSVC)
            target_compile_options(vcp_host_file_tests PRIVATE /W4 /WX /permissive-)
        endif()
        add_test(NAME vcp_host_file_tests COMMAND vcp_host_file_tests)
    endif()
endif()

if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    add_executable(vcp_core_tests tests/core_tests.cpp)
    target_link_libraries(vcp_core_tests PRIVATE vcp_core Threads::Threads)
    if(MSVC)
        target_compile_options(vcp_core_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(vcp_core_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME vcp_core_tests COMMAND vcp_core_tests)
endif()

if(BUILD_TESTING)
    add_executable(vcp_tick_tests tests/tick_broker_tests.cpp)
    target_link_libraries(vcp_tick_tests PRIVATE vcp_core)
    add_test(NAME vcp_tick_tests COMMAND vcp_tick_tests)
endif()

# Synthetic DLL host only; never loaded into GTA.
if(BUILD_TESTING AND WIN32)
    add_library(vcp_tick_client_a SHARED tests/interop/client.cpp tests/interop/client.def)
    add_library(vcp_tick_client_b SHARED tests/interop/client.cpp tests/interop/client.def)
    add_executable(vcp_interop_host tests/interop/host.cpp)
    target_link_libraries(vcp_interop_host PRIVATE vcp_core)
    add_dependencies(vcp_interop_host vcp_tick_client_a vcp_tick_client_b)
    add_test(NAME vcp_interop_host COMMAND vcp_interop_host
        "$<TARGET_FILE:vcp_tick_client_a>" "$<TARGET_FILE:vcp_tick_client_b>")
endif()

if(BUILD_TESTING)
    add_executable(vcp_boot_tests tests/bootstrap_tests.cpp)
    target_link_libraries(vcp_boot_tests PRIVATE vcp_core)
    if(MSVC)
        target_compile_options(vcp_boot_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(vcp_boot_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME vcp_boot_tests COMMAND vcp_boot_tests)
endif()

# Pure synthetic byte-buffer safety model. Not linked into the ASI.
if(BUILD_TESTING)
    add_executable(vcp_patch_model_tests tests/patch_model_tests.cpp)
    target_include_directories(vcp_patch_model_tests PRIVATE tests)
    if(MSVC)
        target_compile_options(vcp_patch_model_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(vcp_patch_model_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME vcp_patch_model_tests COMMAND vcp_patch_model_tests)
endif()

if(BUILD_TESTING)
    add_executable(vcp_parser_mutation_tests tests/parser_mutation_tests.cpp)
    target_link_libraries(vcp_parser_mutation_tests PRIVATE vcp_core)
    if(MSVC)
        target_compile_options(vcp_parser_mutation_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(vcp_parser_mutation_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME vcp_parser_mutation_tests COMMAND vcp_parser_mutation_tests)
endif()
