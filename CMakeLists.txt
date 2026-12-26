cmake_minimum_required(VERSION 3.15)
project(NesoraVoiceManager VERSION 0.1.0 LANGUAGES C CXX)

set(wxBUILD_SHARED OFF CACHE BOOL "Link wxWidgets into the manager" FORCE)
if(MSVC)
    set(wxBUILD_USE_STATIC_RUNTIME ON CACHE BOOL "Build wxWidgets with the static MSVC runtime" FORCE)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_subdirectory(lib/wxWidgets)

add_executable(NesoraVoiceManager WIN32
    src/NesoraVoiceManager.cpp
    src/InstallationLocation.cpp
    src/VoiceCatalog.cpp)
target_include_directories(NesoraVoiceManager PRIVATE lib)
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
    add_executable(VoiceCatalogTests EXCLUDE_FROM_ALL tests/VoiceCatalogTests.cpp src/VoiceCatalog.cpp)
    target_include_directories(VoiceCatalogTests PRIVATE lib src)
    target_compile_features(VoiceCatalogTests PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(VoiceCatalogTests PRIVATE /utf-8)
    endif()
    add_test(NAME VoiceCatalog COMMAND VoiceCatalogTests)
endif()
