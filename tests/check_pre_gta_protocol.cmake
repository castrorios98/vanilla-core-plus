set(protocol "${source_dir}/docs/PROTOCOLO_VALIDACION_PRE_GTA.md")

if(NOT EXISTS "${protocol}" OR IS_DIRECTORY "${protocol}")
    message(FATAL_ERROR "Missing pre-GTA validation protocol: ${protocol}")
endif()

file(SIZE "${protocol}" protocol_size)
if(protocol_size EQUAL 0)
    message(FATAL_ERROR "Empty pre-GTA validation protocol: ${protocol}")
endif()
