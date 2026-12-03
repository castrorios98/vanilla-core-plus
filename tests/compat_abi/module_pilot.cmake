function(vcp_check_module_header relative expected)
    set(input "${VCP_MODULE_PILOT_ROOT}/${relative}")
    if(NOT EXISTS "${input}")
        message(FATAL_ERROR "COMPAT-007 input missing: ${relative}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(READ "${input}" contents)
    string(REPLACE "\r\n" "\n" contents "${contents}")
    string(SHA256 actual "${contents}")
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "COMPAT-007 input differs from the pinned source: ${relative}")
    endif()
endfunction()

vcp_check_module_header("traffic/src/core/geometric_candidate.hpp"
    "db0fa09eb64f67ca10059a054135134d65a2e24ca9e18c1cc04c9f905f8f3720")
vcp_check_module_header("gps/GPS_Vanilla_Plus_U8/src/util/LineGeometry.h"
    "bda587ab81c8aa79ef31e667ae35b310e81d11d1bcc21b422e5d7597a7d83c81")
vcp_check_module_header("gas/src/AdaptiveFuel.h"
    "f16bc58828ca895fda21713e0b6be67720b83679409b14b93c9aa9d63d5c2c54")
vcp_check_module_header("gas/src/FuelCore.h"
    "5f902832793b6d8f805bf99f15c8170d742ecb191f9453abd85f7ce861ec225a")
vcp_check_module_header("gas/src/FuelEngine.h"
    "09da8e937b68e94cdef67d781cd41df3c9a08a7866e3cb51a9cb87d5b2863186")

add_executable(vcp_module_integration_host tests/compat_abi/module_integration_host.cpp)
target_link_libraries(vcp_module_integration_host PRIVATE vcp_abi_fixture)
target_include_directories(vcp_module_integration_host SYSTEM PRIVATE "${VCP_MODULE_PILOT_ROOT}")
target_compile_definitions(vcp_module_integration_host PRIVATE NOMINMAX)
vcp_enable_warnings(vcp_module_integration_host)
add_test(NAME vcp_module_integration_host COMMAND vcp_module_integration_host)
set_tests_properties(vcp_module_integration_host PROPERTIES TIMEOUT 30)
