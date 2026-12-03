function(expect_rejection fixture diagnostic)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-Dsource_dir=${fixture}"
            -P "${CMAKE_CURRENT_LIST_DIR}/check_pre_gta_protocol.cmake"
        RESULT_VARIABLE status
        ERROR_VARIABLE output)
    if(NOT status STREQUAL "1" OR NOT output MATCHES "${diagnostic}")
        message(FATAL_ERROR "Expected '${diagnostic}' (exit 1), got '${status}':\n${output}")
    endif()
endfunction()

file(MAKE_DIRECTORY "${fixtures}/missing/docs" "${fixtures}/empty/docs")
file(WRITE "${fixtures}/empty/docs/PROTOCOLO_VALIDACION_PRE_GTA.md" "")

expect_rejection("${fixtures}/missing" "Missing pre-GTA validation protocol")
expect_rejection("${fixtures}/empty" "Empty pre-GTA validation protocol")
