# OpenAM-NL1 — Hardware-Level Lead 1 Synthesizer Emulator (VST3 / AU / Standalone)
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NL1_VERSION LIMIT_COUNT 1)
string(STRIP "${NL1_VERSION}" NL1_VERSION)

project(OpenAMNL1 VERSION ${NL1_VERSION} LANGUAGES C CXX)

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/Zc:lambda>)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    link_libraries(atomic)
endif()
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(OpenAMSuite)
include(CTest)

# Pure C++17 hardware emulator core (zero UI/JUCE dependencies)
add_library(nl1_core STATIC
    emu/Cpu68331.cpp
    emu/Dsp56002.cpp
    emu/NordLead1Board.cpp)
set_target_properties(nl1_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(nl1_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/emu)
if(MSVC)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(nl1_core PRIVATE /O2 /clang:-O3 /W3)
    else()
        target_compile_options(nl1_core PRIVATE /O2 /Oi /Ot /W3)
    endif()
else()
    target_compile_options(nl1_core PRIVATE -O3 -Wall -Wextra)
endif()

option(NL1_BUILD_TESTS "Build CPU, DSP56002, and Lead 1 hardware tests" ON)
if(NL1_BUILD_TESTS)
    add_executable(test_68331 tests/test_68331.cpp)
    target_link_libraries(test_68331 PRIVATE nl1_core)
    add_test(NAME test_68331 COMMAND test_68331)

    add_executable(test_dsp56002 tests/test_dsp56002.cpp)
    target_link_libraries(test_dsp56002 PRIVATE nl1_core)
    add_test(NAME test_dsp56002 COMMAND test_dsp56002)

    add_executable(test_nl1_hw tests/test_nl1_hw.cpp)
    target_link_libraries(test_nl1_hw PRIVATE nl1_core)
    file(GLOB NL1_LOCAL_ROMS "${CMAKE_CURRENT_SOURCE_DIR}/roms/*.bin" "${CMAKE_CURRENT_SOURCE_DIR}/roms/*.rom")
    if(NL1_LOCAL_ROMS)
        list(GET NL1_LOCAL_ROMS 0 NL1_DEFAULT_TEST_ROM)
        add_test(NAME test_nl1_hw COMMAND test_nl1_hw "${NL1_DEFAULT_TEST_ROM}" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    add_executable(test_presets tests/test_presets.cpp)
    add_test(NAME test_presets COMMAND test_presets WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_executable(test_dual_board tests/test_dual_board.cpp)
    target_link_libraries(test_dual_board PRIVATE nl1_core)
    add_test(NAME test_dual_board COMMAND test_dual_board)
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
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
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

    juce_add_binary_data(OpenAMNL1Presets
        NAMESPACE nl1presets
        HEADER_NAME NL1Presets.h
        SOURCES
            presets/Alan_M_NL1_Bank_A.syx
            presets/Alan_M_NL1_Bank_A_names.txt)

    set(NL1_PLUGIN_SOURCES
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
        src/ui/NordLead1Panel.cpp)

    target_sources(OpenAMNL1 PRIVATE ${NL1_PLUGIN_SOURCES})
    if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(OpenAMNL1 PRIVATE $<$<NOT:$<CONFIG:Debug>>:/clang:-O3>)
    endif()
    target_include_directories(OpenAMNL1 PRIVATE src)
    target_compile_definitions(OpenAMNL1 PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_APP_USAGE=0)
    add_library(nl1_opt_flags INTERFACE)
    if(MSVC)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(nl1_opt_flags INTERFACE $<$<NOT:$<CONFIG:Debug>>:/O2 /clang:-O3>)
        else()
            target_compile_options(nl1_opt_flags INTERFACE $<$<NOT:$<CONFIG:Debug>>:/O2>)
        endif()
    else()
        target_compile_options(nl1_opt_flags INTERFACE $<$<NOT:$<CONFIG:Debug>>:-O3>)
    endif()

    target_link_libraries(OpenAMNL1
        PRIVATE
            nl1_core
            OpenAMNL1Fonts
            OpenAMNL1Presets
            juce::juce_audio_utils
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            nl1_opt_flags)

    openam_configure_audio_drivers(OpenAMNL1)
    openam_attach_low_latency_standalone(OpenAMNL1 "${CMAKE_CURRENT_SOURCE_DIR}/src/suite/LowLatencyStandaloneApp.cpp")
    openam_add_clap_target(OpenAMNL1 "com.alanmarcero.openamnl1" instrument synthesizer polyphonic stereo)
    openam_sign_macos_bundles(OpenAMNL1)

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
            JucePlugin_VersionString="${NL1_VERSION}"
            JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(OpenAMNL1Shot PRIVATE
            nl1_core
            OpenAMNL1Fonts
            OpenAMNL1Presets
            juce::juce_audio_utils
            juce::juce_gui_extra
            juce::juce_recommended_config_flags)
        if(MSVC)
            target_link_options(OpenAMNL1Shot PRIVATE /STACK:16777216)
        endif()
        add_test(NAME nl1_ui_suite_checks COMMAND OpenAMNL1Shot --verify-ui)
        file(GLOB NL1_UI_ROMS "${CMAKE_CURRENT_SOURCE_DIR}/roms/*.bin" "${CMAKE_CURRENT_SOURCE_DIR}/roms/*.rom")
        if(NL1_UI_ROMS)
            list(GET NL1_UI_ROMS 0 NL1_UI_TEST_ROM)
            set_tests_properties(nl1_ui_suite_checks PROPERTIES ENVIRONMENT "NL1_TEST_ROM=${NL1_UI_TEST_ROM}")
        endif()
    endif()
endif()
