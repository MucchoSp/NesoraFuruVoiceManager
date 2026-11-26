cmake_minimum_required(VERSION 3.10.0)
project(NesoraVoiceManager VERSION 0.1.0 LANGUAGES C CXX)

add_subdirectory(lib/wxWidgets)

add_executable(NesoraVoiceManager WIN32
    src/NesoraVoiceManager.cpp
    src/InstallationLocation.cpp
    src/VoiceCatalog.cpp)
target_include_directories(NesoraVoiceManager PRIVATE lib)
if(MSVC)
    target_compile_options(NesoraVoiceManager PRIVATE /utf-8)
endif()

target_link_libraries(NesoraVoiceManager wx::core wx::base)
if(WIN32 AND wxBUILD_SHARED)
    add_custom_command(TARGET NesoraVoiceManager POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:wx::core>" "$<TARGET_FILE:wx::base>"
            "$<TARGET_FILE_DIR:NesoraVoiceManager>" VERBATIM)
endif()

target_compile_features(NesoraVoiceManager PUBLIC cxx_std_17)
