function(vcp_check_traffic_d3_header relative expected)
    set(input "${VCP_TRAFFIC_D3_ROOT}/${relative}")
    if(NOT EXISTS "${input}")
        message(FATAL_ERROR "COMPAT-008 input missing: ${relative}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(READ "${input}" contents)
    string(REPLACE "\r\n" "\n" contents "${contents}")
    string(SHA256 actual "${contents}")
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "COMPAT-008 input differs from the pinned source: ${relative}")
    endif()
endfunction()

vcp_check_traffic_d3_header("src/core/window_log.hpp"
    "730e80cdba615335c25e4211a2ec12a2db4f2ee8ab5fab0cb845614626b8bc59")
vcp_check_traffic_d3_header("src/core/geometric_candidate.hpp"
    "db0fa09eb64f67ca10059a054135134d65a2e24ca9e18c1cc04c9f905f8f3720")

add_executable(vcp_traffic_frame_adapter_host
    tests/compat_abi/traffic_frame_adapter.cpp
    tests/compat_abi/traffic_frame_adapter_host.cpp)
target_link_libraries(vcp_traffic_frame_adapter_host PRIVATE vcp_abi_fixture)
target_include_directories(vcp_traffic_frame_adapter_host SYSTEM PRIVATE "${VCP_TRAFFIC_D3_ROOT}")
target_compile_definitions(vcp_traffic_frame_adapter_host PRIVATE NOMINMAX)
vcp_enable_warnings(vcp_traffic_frame_adapter_host)
add_test(NAME vcp_traffic_frame_adapter_host COMMAND vcp_traffic_frame_adapter_host)
set_tests_properties(vcp_traffic_frame_adapter_host PROPERTIES TIMEOUT 30)
