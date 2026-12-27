cmake_minimum_required(VERSION 3.15)
project(NesoraVoiceManager VERSION 0.1.0 LANGUAGES C CXX)

set(wxBUILD_SHARED OFF CACHE BOOL "Link wxWidgets into the manager" FORCE)
if(MSVC)
    set(wxBUILD_USE_STATIC_RUNTIME ON CACHE BOOL "Build wxWidgets with the static MSVC runtime" FORCE)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
# The default build (including packaging) needs only the linked wxWidgets targets.
add_subdirectory(lib/wxWidgets EXCLUDE_FROM_ALL)

set(NESORA_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../NesoraFuru" CACHE PATH "Nesora engine sources")
foreach(template NesoraFuru prosody)
    set(path "${NESORA_SOURCE}/${template}.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," ${template}_bytes "${bytes}")
endforeach()
configure_file(src/Templates.h.in Templates.h @ONLY)

add_executable(NesoraVoiceManager WIN32
    src/NesoraVoiceManager.cpp
    src/InstallationLocation.cpp
    src/CharacterDialog.cpp
    src/CharacterStore.cpp
    src/VoiceCatalog.cpp)
target_include_directories(NesoraVoiceManager PRIVATE lib ${NESORA_SOURCE}/src ${CMAKE_CURRENT_BINARY_DIR})
if(WIN32)
    target_sources(NesoraVoiceManager PRIVATE lib/wxWidgets/include/wx/msw/wx.rc)
endif()
if(MSVC)
    target_compile_options(NesoraVoiceManager PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

target_link_libraries(NesoraVoiceManager wx::core wx::base)

target_compile_features(NesoraVoiceManager PUBLIC cxx_std_17)

include(CTest)
if(BUILD_TESTING)
    add_executable(VoiceCatalogTests EXCLUDE_FROM_ALL tests/VoiceCatalogTests.cpp src/VoiceCatalog.cpp src/CharacterStore.cpp)
    target_include_directories(VoiceCatalogTests PRIVATE lib src ${NESORA_SOURCE}/src ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_features(VoiceCatalogTests PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(VoiceCatalogTests PRIVATE /utf-8)
    endif()
    add_test(NAME VoiceCatalog COMMAND VoiceCatalogTests)
endif()

if(WIN32)
    include("${NESORA_SOURCE}/cmake/NesoraPackage.cmake")
    nesora_packages(manager NesoraVoiceManager "${CMAKE_CURRENT_SOURCE_DIR}/lib/wxWidgets")

    # Assemble selected release archives independently of the local app build.
    set(NESORA_BUNDLE_VOICES "$ENV{NESORA_BUNDLE_VOICES}" CACHE PATH "Character source (voices directory)")
    set(NESORA_BUNDLE_ARCHIVES "" CACHE PATH "Optional single directory containing the five ZIPs and checksums")
    set(NESORA_BUNDLE_INPUTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/bundle-inputs.json" CACHE FILEPATH "Full release selection")
    set(NESORA_BUNDLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/out/bundle" CACHE PATH "Full ZIP output directory")
    add_custom_target(nesora-bundle
        COMMAND "${NESORA_PYTHON}" -I -X utf8 "${CMAKE_CURRENT_SOURCE_DIR}/packaging/build_bundle.py"
                "--inputs=${NESORA_BUNDLE_INPUTS}" "--voices=${NESORA_BUNDLE_VOICES}"
                "--archives=${NESORA_BUNDLE_ARCHIVES}" "--output=${NESORA_BUNDLE_DIR}"
        COMMENT "Assembling and verifying the full NesoraFuru ZIP" VERBATIM)
endif()
