cmake_minimum_required(VERSION 3.22)

project(SEQLens VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
    set(SEQLENS_FORMATS AU VST3 Standalone)
else()
    set(SEQLENS_FORMATS VST3 Standalone)
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SEQLens
    COMPANY_NAME "Daz Corp"
    COMPANY_WEBSITE "https://dazcorp.audio"
    COMPANY_EMAIL "support@dazcorp.audio"
    BUNDLE_ID "com.dazcorp.seqlens"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE DazC
    PLUGIN_CODE Seql
    FORMATS ${SEQLENS_FORMATS}
    PRODUCT_NAME "SEQ Lens"
    AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
    VST3_CATEGORIES "Fx" "Tools" "Generator"
)

target_sources(SEQLens
    PRIVATE
        Source/ScaleQuantizer.h
        Source/ChordTrack.h
        Source/LoopCaptureBuffer.h
        Source/SequencerEngines.h
        Source/SequencerEngines.cpp
        Source/AnalogLookAndFeel.h
        Source/AnalogLookAndFeel.cpp
        Source/MidiLensComponent.h
        Source/MidiLensComponent.cpp
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
)

target_compile_definitions(SEQLens
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JucePlugin_Name="SEQ Lens"
        JucePlugin_Desc="SEQ Lens Analog Physics MIDI FX Sequencer"
        JucePlugin_Manufacturer="Daz Corp"
)

target_link_libraries(SEQLens
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
