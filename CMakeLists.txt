cmake_minimum_required(VERSION 3.22)
project(NATCOM_DataDegrader VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

if (APPLE)
    set(NATCOM_FORMATS VST3 AU Standalone)
else()
    set(NATCOM_FORMATS VST3 Standalone)
endif()

juce_add_plugin(NATCOM
    COMPANY_NAME "NATCOM"
    PLUGIN_MANUFACTURER_CODE Ntcm
    PLUGIN_CODE Ndgr
    FORMATS ${NATCOM_FORMATS}
    PRODUCT_NAME "NATCOM Data Degrader"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect
    BUNDLE_ID com.natcom.datadegrader)

juce_add_binary_data(NatcomAssets SOURCES Assets/chassis.jpg Assets/chassis_vapor.jpg Assets/vapor_cap.png Assets/ShareTechMono-Regular.ttf Assets/VT323-Regular.ttf)

file(GLOB NATCOM_REF_C CONFIGURE_DEPENDS
    Source/DSP/ref/g72x/*.c Source/DSP/ref/gsm/*.c Source/DSP/ref/lpc10/*.c)
set_source_files_properties(${NATCOM_REF_C} PROPERTIES LANGUAGE C COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w>")
target_sources(NATCOM PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/RefCodecs.cpp
    ${NATCOM_REF_C})
target_include_directories(NATCOM PRIVATE Source/DSP/ref/g72x Source/DSP/ref/gsm Source/DSP/ref/lpc10)

target_compile_definitions(NATCOM PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(NATCOM
    PRIVATE
        NatcomAssets
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if (MSVC)
    target_compile_options(NATCOM PRIVATE /O2 /fp:fast)
else()
    target_compile_options(NATCOM PRIVATE -O3 -Wno-deprecated-declarations)
endif()

# Offline DSP test (no JUCE): cmake --build . --target natcom_dsp_test
add_executable(natcom_dsp_test EXCLUDE_FROM_ALL tests/dsp_test.cpp Source/DSP/RefCodecs.cpp ${NATCOM_REF_C})
target_include_directories(natcom_dsp_test PRIVATE Source/DSP/ref/g72x Source/DSP/ref/gsm Source/DSP/ref/lpc10)
