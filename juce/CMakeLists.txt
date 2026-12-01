# ==============================================================================
# SEQ Lens — CMake Build Configuration (MIT Open Source, Copyright (c) 2026 Daz Corp)
#
# Builds the SEQ Lens MIDI FX plugin using JUCE 8 (fetched automatically via
# CMake FetchContent) in AU, VST3, and Standalone formats on macOS, and VST3 +
# Standalone on Windows / Linux.
# ==============================================================================

cmake_minimum_required(VERSION 3.22)

# Patch version can be overridden by CI (-DSEQLENS_PATCH_VERSION=N) so macOS
# AudioComponentRegistrar always invalidates cached Audio Unit UI bundles on upgrade
set(SEQLENS_PATCH_VERSION "0" CACHE STRING "Patch version for AU/VST3 cache invalidation")
project(SEQLens VERSION 1.1.${SEQLENS_PATCH_VERSION} LANGUAGES C CXX)

# Enforce C++17 across all compilers without vendor-specific extensions
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Platform-specific plugin formats (Audio Unit is macOS-only)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
    set(SEQLENS_FORMATS AU VST3 Standalone)
else()
    set(SEQLENS_FORMATS VST3 Standalone)
endif()

# Fetch pinned JUCE 8.0.4 release directly during configure so no local SDK install is required
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# Attach the Daz Corp logo as the Standalone app icon when installer assets are present
set(SEQLENS_ICON_ARGS)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../installer/assets/daz-corp-logo.png")
    set(SEQLENS_ICON_ARGS
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/../installer/assets/daz-corp-logo.png"
        ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/../installer/assets/daz-corp-logo.png"
    )
endif()

# Register the MIDI Effect plugin target and its host metadata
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
    AU_EXPORT_PREFIX SEQLensAU
    VST3_CATEGORIES "Fx" "Tools" "Generator"
    ${SEQLENS_ICON_ARGS}
)

# All plugin headers and translation units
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

# Disable unused JUCE modules (web browser / curl) and define host-visible metadata strings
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

# Link core JUCE audio/GUI utilities and recommended compiler warning/LTO flags
target_link_libraries(SEQLens
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
