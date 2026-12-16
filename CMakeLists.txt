cmake_minimum_required(VERSION 3.22)
project(Vocal2MIDI VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
endif()

# JUCE 8 lives in ext/JUCE (build.sh downloads it)
if(APPLE)
    set(V2M_FORMATS AU VST3)
else()
    set(V2M_FORMATS VST3)
endif()
add_subdirectory(ext/JUCE)

juce_add_plugin(Vocal2MIDI
    COMPANY_NAME "Vocal2MIDI"
    PRODUCT_NAME "Vocal2MIDI"
    PLUGIN_MANUFACTURER_CODE Vc2m
    PLUGIN_CODE V2md
    FORMATS ${V2M_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Analyzer
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Vocal2MIDI PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Vocal2MIDI PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Vocal2MIDI
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# DSP tests (no JUCE needed): ctest or ./build/core_test
add_executable(core_test tests/core_test.cpp)

# Host test: loads the built VST3 and renders the editor (Linux/macOS dev only)
option(V2M_HOST_TEST "Build the VST3 host test" OFF)
if(V2M_HOST_TEST)
    juce_add_console_app(host_test PRODUCT_NAME "host_test")
    target_sources(host_test PRIVATE tests/host_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(host_test PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Vocal2MIDI" JUCE_STANDALONE_APPLICATION=0)
    target_link_libraries(host_test PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
