cmake_minimum_required(VERSION 3.22)
project(MultiSpectrum VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MultiSpectrum
    PRODUCT_NAME "Multi Spectrum Analyzer"
    COMPANY_NAME "MasterCut"
    PLUGIN_MANUFACTURER_CODE Mcut
    PLUGIN_CODE Msa1
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer)

target_sources(MultiSpectrum PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/SharedHub.h
    Source/SpectrumEngine.h)

target_compile_definitions(MultiSpectrum PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MultiSpectrum
    PRIVATE
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

if(UNIX AND NOT APPLE)
    target_link_libraries(MultiSpectrum PRIVATE rt)
endif()

# Optional: core self-test (no JUCE needed)  ->  cmake -DMSA_TESTS=ON
option(MSA_TESTS "Build core tests" OFF)
if(MSA_TESTS AND UNIX)
    add_executable(core_test Tests/core_test.cpp)
    target_link_libraries(core_test PRIVATE rt pthread)
endif()
