# SPDX-License-Identifier: MIT
# Included after the binary target. Ordinary builds do not require Python.
set(NESORA_DIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/out/dist" CACHE PATH "Output directory for individual ZIPs")
option(NESORA_PACKAGE_ON_BUILD "Run nesora-package as part of the default Release build" OFF)
set(_nesora_script "${CMAKE_CURRENT_LIST_DIR}/../tools/nesora_package.py")
find_program(NESORA_PYTHON NAMES python python3 DOC "64-bit Python 3.9+ for distribution targets")
if(NOT NESORA_PYTHON)
    set(NESORA_PYTHON python)
endif()

function(nesora_packages kind binary)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}")
    if(kind STREQUAL "engine")
        set(source "${NESORA_SOURCE}")
    endif()
    set(common "${NESORA_PYTHON}" -I -X utf8 "${_nesora_script}"
        --config "$<CONFIG>" --output "${NESORA_DIST_DIR}" --source "${source}")
    set(components)
    if(kind STREQUAL "engine")
        set(NESORA_DICTIONARY_DIR "$ENV{NESORA_DICTIONARY_DIR}" CACHE PATH
            "Path to open_jtalk_dic_utf_8-1.11 (required only to package the dictionary)")
        set(NESORA_DICTIONARY_VERSION "1.0.2" CACHE STRING "Release version of the dictionary ZIP")
        add_custom_target(nesora-package-dictionary
            COMMAND ${common} --id dictionary --version "${NESORA_DICTIONARY_VERSION}"
                    --dictionary-dir "${NESORA_DICTIONARY_DIR}"
            COMMENT "Packaging Open JTalk dictionary" VERBATIM)
        list(APPEND components nesora-package-dictionary)
        set(extra --version "0-4.${PROJECT_VERSION}")
    else()
        set(extra --version "${PROJECT_VERSION}" --wx "${ARGV2}")
        if(kind STREQUAL "prosody-maker")
            list(APPEND extra --json-license "${NESORA_SOURCE}/lib/json/LICENSE.MIT")
        endif()
    endif()
    add_custom_target(nesora-package-${kind}
        COMMAND ${common} --id "${kind}" --binary "$<TARGET_FILE:${binary}>" ${extra}
        DEPENDS ${binary}
        COMMENT "Packaging ${kind}" VERBATIM)
    list(APPEND components nesora-package-${kind})
    add_custom_target(nesora-package)
    add_dependencies(nesora-package ${components})
    if(NESORA_PACKAGE_ON_BUILD)
        add_custom_target(nesora-distribution ALL)
        add_dependencies(nesora-distribution nesora-package)
    endif()
endfunction()
