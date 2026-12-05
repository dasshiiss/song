cmake_minimum_required(VERSION 3.22)
project(MonkTune VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically the first time you configure.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.8
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MonkTune
    COMPANY_NAME                "MonkTune"
    PLUGIN_MANUFACTURER_CODE    Mnkt
    PLUGIN_CODE                 Mnk1
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "MonkTune"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Pitch\ Shift)

target_sources(MonkTune PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PitchCorrector.h)

target_compile_definitions(MonkTune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MonkTune
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Optional: standalone DSP test (no JUCE needed).   cmake -DMONKTUNE_BUILD_TESTS=ON
option(MONKTUNE_BUILD_TESTS "Build the offline DSP test" OFF)
if(MONKTUNE_BUILD_TESTS)
    add_executable(monktune_dsp_test Tests/dsp_test.cpp)
    target_include_directories(monktune_dsp_test PRIVATE Source)
endif()
