cmake_minimum_required(VERSION 3.15)
project(NesoraVoiceManager VERSION 0.22.0 LANGUAGES C CXX)
include(shared/cmake/NesoraSourcePaths.cmake)

set(wxBUILD_SHARED OFF CACHE BOOL "Link wxWidgets into the manager" FORCE)
if(MSVC)
    set(wxBUILD_USE_STATIC_RUNTIME ON CACHE BOOL "Build wxWidgets with the static MSVC runtime" FORCE)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
# The default build (including packaging) needs only the linked wxWidgets targets.
add_subdirectory(lib/wxWidgets EXCLUDE_FROM_ALL)

set(NESORA_APP_COMMON "${CMAKE_CURRENT_SOURCE_DIR}/shared")
foreach(template NesoraFuru prosody)
    set(path "${CMAKE_CURRENT_SOURCE_DIR}/resources/templates/${template}.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," ${template}_bytes "${bytes}")
endforeach()
configure_file(src/Templates.h.in Templates.h @ONLY)

add_executable(NesoraVoiceManager WIN32
    src/NesoraVoiceManager.cpp
    src/InstallationLocation.cpp
    src/CharacterDialog.cpp
    src/CharacterTerms.cpp
    src/CharacterBrowser.cpp
    src/ManagerMenus.cpp
    src/ManagerPreview.cpp
    src/PreviewWorker.cpp
    src/CharacterStore.cpp
    src/VoiceCatalog.cpp)
target_include_directories(NesoraVoiceManager PRIVATE lib "${NESORA_APP_COMMON}/include" ${CMAKE_CURRENT_BINARY_DIR})
if(WIN32)
    set(zlib_dir "${CMAKE_CURRENT_SOURCE_DIR}/lib/wxWidgets/src/zlib")
    set(minizip_dir "${zlib_dir}/contrib/minizip")
    add_library(PackageStore STATIC src/Packages.cpp src/SelfUpdate.cpp src/Updates.cpp src/GitHubReleases.cpp
        ${minizip_dir}/unzip.c ${minizip_dir}/zip.c ${minizip_dir}/ioapi.c ${minizip_dir}/iowin32.c)
    target_include_directories(PackageStore PUBLIC src PRIVATE lib "${NESORA_APP_COMMON}/include" ${minizip_dir} ${zlib_dir})
    target_compile_features(PackageStore PUBLIC cxx_std_17)
    target_compile_definitions(PackageStore PRIVATE NOUNCRYPT NOCRYPT)
    add_library(CharacterArchive STATIC src/CharacterArchive.cpp src/DistributionPrivacy.cpp)
    target_include_directories(CharacterArchive PRIVATE lib "${NESORA_APP_COMMON}/include" ${minizip_dir} ${zlib_dir})
    target_link_libraries(CharacterArchive PUBLIC PackageStore)
    if(MSVC)
        target_compile_options(CharacterArchive PRIVATE /utf-8)
    endif()
    if(MSVC)
        target_compile_options(PackageStore PRIVATE /utf-8)
    endif()
    target_link_libraries(PackageStore PRIVATE wxzlib bcrypt user32 winhttp)
    target_sources(NesoraVoiceManager PRIVATE resources/app.rc src/PackagePages.cpp src/UpdateDialog.cpp src/CharacterDistribution.cpp
        src/Diagnostics.cpp src/EnvironmentInfo.cpp src/DiagnosticsDialog.cpp)
    target_include_directories(NesoraVoiceManager PRIVATE "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_CURRENT_SOURCE_DIR}/resources>")
    set_property(SOURCE resources/app.rc APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/manager.ico")
    target_link_libraries(NesoraVoiceManager CharacterArchive advapi32 shell32)
endif()
if(MSVC)
    target_compile_options(NesoraVoiceManager PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

target_link_libraries(NesoraVoiceManager wx::core wx::base)

target_compile_features(NesoraVoiceManager PUBLIC cxx_std_17)

# Localized MSVC /showIncludes output may omit shared headers from Ninja's dependency graph.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set_property(SOURCE src/CharacterArchive.cpp src/DistributionPrivacy.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/DistributionPrivacy.h")
    set_property(SOURCE src/CharacterArchive.cpp src/CharacterDistribution.cpp tests/CharacterArchiveHarness.cpp
        APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/CharacterArchive.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/VoiceCatalog.h" "${NESORA_APP_COMMON}/include/NesoraDataLicense.h")
    set_property(SOURCE src/CharacterDistribution.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/NesoraVoiceManager.h")
    set_property(SOURCE src/CharacterStore.cpp src/CharacterDialog.cpp tests/VoiceCatalogTests.cpp
        APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/CharacterStore.h")
    set_property(SOURCE src/CharacterStore.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraDirectoryLock.h")
    set_property(SOURCE src/VoiceCatalog.cpp src/CharacterDialog.cpp src/CharacterStore.cpp src/CharacterTerms.cpp tests/VoiceCatalogTests.cpp
        APPEND PROPERTY OBJECT_DEPENDS "${NESORA_APP_COMMON}/include/NesoraDataLicense.h")
    set_property(SOURCE src/Diagnostics.cpp src/EnvironmentInfo.cpp src/DiagnosticsDialog.cpp tests/PackageHarness.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Diagnostics.h")
    set_property(SOURCE src/EnvironmentInfo.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Packages.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/PackageVersion.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/VoiceCatalog.h" "${CMAKE_CURRENT_BINARY_DIR}/NesoraAppInfo.h")
    set_property(SOURCE src/Diagnostics.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Packages.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/VoiceCatalog.h"
        "${CMAKE_CURRENT_BINARY_DIR}/Templates.h" "${NESORA_APP_COMMON}/include/NesoraEngineSelection.h"
        "${NESORA_APP_COMMON}/include/NesoraVoiceFormat.h")
    set_property(SOURCE src/DiagnosticsDialog.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ManagerMenus.h"
        "${NESORA_APP_COMMON}/include/NesoraTheme.h" "${NESORA_APP_COMMON}/include/NesoraUserDirectory.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/PackagePages.cpp src/ManagerMenus.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ManagerMenus.h" "${NESORA_APP_COMMON}/include/NesoraFeedback.h")
    set_property(SOURCE src/Packages.cpp src/SelfUpdate.cpp src/NesoraVoiceManager.cpp src/PackagePages.cpp src/UpdateDialog.cpp src/Updates.cpp
                        src/GitHubReleases.cpp tests/PackageHarness.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Packages.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/SelfUpdate.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/Updates.h")
    set_property(SOURCE src/Packages.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraEngineSelection.h"
        "${NESORA_APP_COMMON}/include/NesoraVoiceFormat.h")
endif()

include("${NESORA_APP_COMMON}/cmake/NesoraApplication.cmake")
nesora_application_info(NesoraVoiceManager "音諳零号機四型 ボイスマネージャー" "NesoraFuruVoiceManager" APP)
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/CharacterDialog.cpp src/CharacterBrowser.cpp src/CharacterTerms.cpp
                        src/VoiceCatalog.cpp src/CharacterStore.cpp tests/VoiceCatalogTests.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/VoiceCatalog.h")
    set_property(SOURCE src/CharacterTerms.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraLicenseViewer.h" "${NESORA_APP_COMMON}/include/NesoraTheme.h"
        "${NESORA_APP_COMMON}/include/NesoraFeedback.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/ManagerMenus.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/CharacterDialog.cpp src/CharacterBrowser.cpp src/CharacterTerms.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/NesoraVoiceManager.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/CharacterBrowser.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/ManagerPreview.cpp src/PreviewWorker.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ManagerPreview.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/VoiceCatalog.h")
    set_property(SOURCE src/ManagerPreview.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraTheme.h" "${NESORA_APP_COMMON}/include/NesoraFeedback.h")
    set_property(SOURCE src/ManagerPreview.cpp src/PreviewWorker.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraPreviewChannel.h" "${NESORA_APP_COMMON}/include/NesoraPreviewPcm.h")
    set_property(SOURCE src/PreviewWorker.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraPreviewDictionary.h"
        "${NESORA_APP_COMMON}/include/NesoraEngineLoader.h" "${NESORA_APP_COMMON}/include/NesoraVoiceFormat.h"
        "${NESORA_APP_COMMON}/include/NesoraEngineSelection.h")
    set_property(SOURCE src/InstallationLocation.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraUserDirectory.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/PackagePages.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraPreferences.h" "${NESORA_APP_COMMON}/include/NesoraUserDirectory.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraAbout.h" "${NESORA_APP_COMMON}/include/NesoraLicenseViewer.h"
        "${CMAKE_CURRENT_BINARY_DIR}/NesoraAppInfo.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/CharacterDialog.cpp src/CharacterDistribution.cpp src/PackagePages.cpp src/UpdateDialog.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraDialogs.h" "${NESORA_APP_COMMON}/include/NesoraDocumentFile.h")
    set_property(SOURCE src/NesoraVoiceManager.cpp src/CharacterDialog.cpp src/CharacterBrowser.cpp src/PackagePages.cpp src/UpdateDialog.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraFeedback.h"
        "${NESORA_APP_COMMON}/include/NesoraTheme.h")
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(VoiceCatalogTests EXCLUDE_FROM_ALL tests/VoiceCatalogTests.cpp src/VoiceCatalog.cpp src/CharacterStore.cpp)
    target_include_directories(VoiceCatalogTests PRIVATE lib src "${NESORA_APP_COMMON}/include" ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_features(VoiceCatalogTests PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(VoiceCatalogTests PRIVATE /utf-8)
    endif()
    add_test(NAME VoiceCatalog COMMAND VoiceCatalogTests)
endif()

if(WIN32)
    include("${NESORA_APP_COMMON}/cmake/NesoraPackage.cmake")
    nesora_packages(manager NesoraVoiceManager "${CMAKE_CURRENT_SOURCE_DIR}/lib/wxWidgets")
    if(BUILD_TESTING)
        add_executable(DocumentFileTests EXCLUDE_FROM_ALL tests/DocumentFileTests.cpp)
        target_include_directories(DocumentFileTests PRIVATE "${NESORA_APP_COMMON}/include")
        target_compile_features(DocumentFileTests PRIVATE cxx_std_17)
        if(MSVC)
            target_compile_options(DocumentFileTests PRIVATE /utf-8)
            set_property(SOURCE tests/DocumentFileTests.cpp APPEND PROPERTY OBJECT_DEPENDS
                "${NESORA_APP_COMMON}/include/NesoraDocumentFile.h")
        endif()
        add_test(NAME DocumentFile COMMAND DocumentFileTests)

        add_executable(WaveExportTests EXCLUDE_FROM_ALL tests/WaveExportTests.cpp)
        target_include_directories(WaveExportTests PRIVATE "${NESORA_APP_COMMON}/include")
        target_compile_features(WaveExportTests PRIVATE cxx_std_17)
        if(MSVC)
            target_compile_options(WaveExportTests PRIVATE /utf-8)
        endif()
        add_test(NAME WaveExport COMMAND WaveExportTests)

        add_executable(CharacterArchiveHarness EXCLUDE_FROM_ALL tests/CharacterArchiveHarness.cpp src/VoiceCatalog.cpp)
        target_include_directories(CharacterArchiveHarness PRIVATE lib "${NESORA_APP_COMMON}/include")
        target_link_libraries(CharacterArchiveHarness PRIVATE CharacterArchive)
        if(MSVC)
            target_compile_options(CharacterArchiveHarness PRIVATE /utf-8)
        endif()
        add_test(NAME CharacterArchive COMMAND "${NESORA_PYTHON}" -B -I -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/CharacterArchive.py" "$<TARGET_FILE:CharacterArchiveHarness>")

        add_executable(PackageHarness EXCLUDE_FROM_ALL tests/PackageHarness.cpp src/Diagnostics.cpp
            src/EnvironmentInfo.cpp src/VoiceCatalog.cpp)
        target_include_directories(PackageHarness PRIVATE lib "${NESORA_APP_COMMON}/include" ${CMAKE_CURRENT_BINARY_DIR})
        if(MSVC)
            target_compile_options(PackageHarness PRIVATE /utf-8)
        endif()
        target_link_libraries(PackageHarness PRIVATE PackageStore)
        add_test(NAME Diagnostics COMMAND "${NESORA_PYTHON}" -I -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/Diagnostics.py" "$<TARGET_FILE:PackageHarness>")
        add_test(NAME EnvironmentInfo COMMAND "${NESORA_PYTHON}" -I -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/EnvironmentInfo.py" "$<TARGET_FILE:PackageHarness>" "${PROJECT_VERSION}")
        add_test(NAME OnlineUpdateCheck COMMAND "${NESORA_PYTHON}" -I -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/OnlineUpdates.py" "$<TARGET_FILE:PackageHarness>")
        add_test(NAME ManagerSelfUpdate COMMAND "${NESORA_PYTHON}" -I -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/ManagerSelfUpdate.py" "$<TARGET_FILE:PackageHarness>")
        set_tests_properties(ManagerSelfUpdate PROPERTIES TIMEOUT 90)
        add_test(NAME PackageInstallation COMMAND "${NESORA_PYTHON}" -I -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/PackageInstallation.py" "$<TARGET_FILE:PackageHarness>")
    endif()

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
