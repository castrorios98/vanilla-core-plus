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
    src/pe_image.cpp
    src/patch_registry.cpp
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

    add_library(VanillaCorePlus SHARED
        src/asi_entry.cpp
        src/host_executable_win32.cpp
    )
    target_link_libraries(VanillaCorePlus PRIVATE vcp_core)
    target_compile_options(VanillaCorePlus PRIVATE /W4 /WX /permissive-)
    set_target_properties(VanillaCorePlus PROPERTIES PREFIX "" SUFFIX ".asi")

    if(BUILD_TESTING)
        add_executable(vcp_asi_smoke_host tests/asi_smoke_host.cpp)
        target_include_directories(vcp_asi_smoke_host PRIVATE include)
        target_compile_options(vcp_asi_smoke_host PRIVATE /W4 /WX /permissive-)
        add_test(NAME vcp_asi_load_unload
                 COMMAND vcp_asi_smoke_host $<TARGET_FILE:VanillaCorePlus>)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(vcp_core_tests tests/core_tests.cpp)
    target_link_libraries(vcp_core_tests PRIVATE vcp_core)
    if(MSVC)
        target_compile_options(vcp_core_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(vcp_core_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME vcp_core_tests COMMAND vcp_core_tests)
endif()
