# ==============================================================================
# SEQ Lens — CMake Build Configuration (MIT Open Source, Copyright (c) 2026 Daz Corp)
#
# Builds the SEQ Lens MIDI FX plugin using JUCE 8 (fetched automatically via
# CMake FetchContent) in AU, VST3, and Standalone formats on macOS, and VST3 +
# Standalone on Windows / Linux.
#
# Embeds the compiled offline React/Tailwind UI (`juce/WebUI/`) directly into
# the plugin binary via `juce_add_binary_data` so macOS AUHostingService and
# Windows WebView2 DAW sandboxes run 100% offline from memory.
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

# On Windows, locate or fetch the Microsoft.Web.WebView2 NuGet package required by JUCE 8 WebView2
if(WIN32 AND NOT DEFINED JUCE_WEBVIEW2_PACKAGE_LOCATION)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../_deps/Nuget")
        set(JUCE_WEBVIEW2_PACKAGE_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/../_deps/Nuget" CACHE PATH "WebView2 NuGet root")
    else()
        set(_SEQLENS_NUGET_DIR "${CMAKE_BINARY_DIR}/_deps/Nuget")
        find_program(_NUGET_EXE nuget)
        if(_NUGET_EXE AND NOT EXISTS "${_SEQLENS_NUGET_DIR}")
            message(STATUS "Installing Microsoft.Web.WebView2 NuGet package into ${_SEQLENS_NUGET_DIR}...")
            execute_process(
                COMMAND "${_NUGET_EXE}" install Microsoft.Web.WebView2 -OutputDirectory "${_SEQLENS_NUGET_DIR}" -NonInteractive
            )
        endif()
        if(EXISTS "${_SEQLENS_NUGET_DIR}")
            set(JUCE_WEBVIEW2_PACKAGE_LOCATION "${_SEQLENS_NUGET_DIR}" CACHE PATH "WebView2 NuGet root")
        endif()
    endif()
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

# Embed the offline React/Tailwind bundle (`npm run build:plugin`) directly into the binary
juce_add_binary_data(SEQLensWebUI
    HEADER_NAME "WebUIData.h"
    NAMESPACE WebUIData
    SOURCES
        WebUI/index.html
        WebUI/app.js
        WebUI/app.css
)
set_target_properties(SEQLensWebUI PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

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
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 TRUE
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

# Enable JUCE 8 WebView (WKWebView on macOS, statically-linked WebView2 on Windows)
target_compile_definitions(SEQLens
    PUBLIC
        JUCE_WEB_BROWSER=1
        JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JucePlugin_Name="SEQ Lens"
        JucePlugin_Desc="SEQ Lens Analog Physics MIDI FX Sequencer"
        JucePlugin_Manufacturer="Daz Corp"
)

# Link embedded WebUI binary data, core JUCE audio/GUI/WebView utilities, and recommended flags
target_link_libraries(SEQLens
    PRIVATE
        SEQLensWebUI
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
