# OpenAM-NL1 — Hardware-Level Clavia Nord Lead 1 Emulator (VST3 / AU / Standalone)
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NL1_VERSION LIMIT_COUNT 1)
string(STRIP "${NL1_VERSION}" NL1_VERSION)

project(OpenAMNL1 VERSION ${NL1_VERSION} LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pure C++17 hardware emulator core (zero UI/JUCE dependencies)
add_library(nl1_core STATIC
    emu/Cpu68331.cpp
    emu/Dsp56002.cpp
    emu/NordLead1Board.cpp)
target_include_directories(nl1_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/emu)
if(MSVC)
    target_compile_options(nl1_core PRIVATE /O2 /W3)
else()
    target_compile_options(nl1_core PRIVATE -O3 -Wall -Wextra)
endif()

option(NL1_BUILD_TESTS "Build CPU, DSP56002, and Nord Lead 1 hardware tests" ON)
if(NL1_BUILD_TESTS)
    add_executable(test_68331 tests/test_68331.cpp)
    target_link_libraries(test_68331 PRIVATE nl1_core)
    add_executable(test_dsp56002 tests/test_dsp56002.cpp)
    target_link_libraries(test_dsp56002 PRIVATE nl1_core)
    add_executable(test_nl1_hw tests/test_nl1_hw.cpp)
    target_link_libraries(test_nl1_hw PRIVATE nl1_core)
endif()

option(NL1_BUILD_PLUGIN "Build JUCE 8 VST3 & Standalone synthesizer plugin" ON)
if(NL1_BUILD_PLUGIN)
    set(NL1_JUCE_DIR "" CACHE PATH "Path to local JUCE 8 source tree (empty: fetch from GitHub)")
    if(NL1_JUCE_DIR AND EXISTS "${NL1_JUCE_DIR}/CMakeLists.txt")
        message(STATUS "Using local JUCE at: ${NL1_JUCE_DIR}")
        add_subdirectory("${NL1_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(juce
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.9
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(juce)
    endif()

    set(NL1_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND NL1_FORMATS AU)
    elseif(UNIX)
        list(APPEND NL1_FORMATS LV2)
    endif()

    juce_add_plugin(OpenAMNL1
        PRODUCT_NAME "OpenAM-NL1"
        COMPANY_NAME "Alan Marcero"
        COMPANY_WEBSITE "https://github.com/alanmarcero/OpenAM-NL1"
        BUNDLE_ID "com.alanmarcero.openamnl1"
        LV2URI "https://github.com/alanmarcero/OpenAM-NL1"
        PLUGIN_MANUFACTURER_CODE Amrc
        PLUGIN_CODE Onl1
        FORMATS ${NL1_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        MICROPHONE_PERMISSION_ENABLED FALSE)

    juce_add_binary_data(OpenAMNL1Fonts
        NAMESPACE nl1fonts
        HEADER_NAME NL1Fonts.h
        SOURCES
            fonts/ArchivoCondensed-Bold.ttf
            fonts/ArchivoSemiCondensed-Bold.ttf
            fonts/Jost-Medium.ttf
            fonts/Jost-SemiBold.ttf
            fonts/JetBrainsMono-Medium.ttf
            fonts/Michroma-Regular.ttf)

    set(NL1_PLUGIN_SOURCES
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
        src/ui/NordLead1Panel.cpp)

    target_sources(OpenAMNL1 PRIVATE ${NL1_PLUGIN_SOURCES})
    target_include_directories(OpenAMNL1 PRIVATE src)
    target_compile_definitions(OpenAMNL1 PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_APP_USAGE=0)
    target_link_libraries(OpenAMNL1
        PRIVATE
            nl1_core
            OpenAMNL1Fonts
            juce::juce_audio_utils
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags)

    if(APPLE)
        # Re-sign after JUCE generates bundle resources (e.g. VST3 moduleinfo.json) so codesign --verify passes
        foreach(_nl1_bundle_target OpenAMNL1_VST3 OpenAMNL1_AU OpenAMNL1_Standalone)
            if(TARGET ${_nl1_bundle_target})
                add_custom_command(TARGET ${_nl1_bundle_target} POST_BUILD
                    COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:${_nl1_bundle_target}>"
                    COMMENT "Ad-hoc re-signing ${_nl1_bundle_target} bundle"
                    VERBATIM)
            endif()
        endforeach()
    endif()

    option(NL1_SNAPSHOT "Build offscreen PNG UI screenshot renderer" ON)
    if(NL1_SNAPSHOT)
        juce_add_console_app(OpenAMNL1Shot PRODUCT_NAME "OpenAMNL1Shot")
        target_sources(OpenAMNL1Shot PRIVATE tools/snapshot.cpp ${NL1_PLUGIN_SOURCES})
        target_include_directories(OpenAMNL1Shot PRIVATE src)
        target_compile_definitions(OpenAMNL1Shot PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_REPORT_APP_USAGE=0
            JUCE_STANDALONE_APPLICATION=1
            JucePlugin_Build_Standalone=0
            JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(OpenAMNL1Shot PRIVATE
            nl1_core
            OpenAMNL1Fonts
            juce::juce_audio_utils
            juce::juce_gui_extra
            juce::juce_recommended_config_flags)
    endif()
endif()
