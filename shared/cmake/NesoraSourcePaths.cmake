# SPDX-License-Identifier: MIT
# Apply before add_subdirectory so linked static dependencies also use relative __FILE__.
if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    foreach(_source IN ITEMS "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
                             "${NESORA_SOURCE}" "${NESORA_APP_COMMON}" "${WX_SOURCE}" "${JSON_INCLUDE}")
        if(_source)
            get_filename_component(_prefix "${_source}" ABSOLUTE)
            add_compile_options("$<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:C,CXX>>:/d1trimfile:${_prefix}/>")
        endif()
    endforeach()
    unset(_prefix)
    unset(_source)
endif()
