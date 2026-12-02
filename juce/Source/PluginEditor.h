/**
 * @file PluginEditor.h
 * @brief JUCE 8 WebBrowserComponent editor hosting the embedded offline
 *        React/Tailwind SEQ Lens UI directly from plugin binary data.
 *
 * All HTML, CSS, and JavaScript assets are compiled into `SEQLensWebUI` via
 * `juce_add_binary_data` and served exclusively from memory through JUCE 8's
 * `ResourceProvider` (zero external network requests, zero `file://` loads),
 * ensuring identical UI rendering inside macOS AUHostingService sandboxes and
 * Windows WebView2 DAW hosts.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace dazcorp {

/**
 * Resizable JUCE 8 WebView plugin editor that embeds the offline React/Tailwind
 * SEQ Lens hardware UI and bridges it bidirectionally with `SEQLensAudioProcessor`.
 */
class SEQLensAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::AudioProcessorValueTreeState::Listener,
                                    private juce::Timer
{
public:
    explicit SEQLensAudioProcessorEditor(SEQLensAudioProcessor& processor);
    ~SEQLensAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    /** Builds JUCE 8 WebBrowserComponent options, offline ResourceProvider, and Windows WebView2 config. */
    juce::WebBrowserComponent::Options makeWebViewOptions();

    /** Registers or removes APVTS parameter listeners for host-automation -> WebView synchronization. */
    void registerParamListeners(bool shouldAttach);

    /** APVTS callback triggered when DAW automation or preset recall modifies a parameter. */
    void parameterChanged(const juce::String& parameterID, float newValue) override;

    /** 30 Hz message-thread loop streaming physics snapshots, MIDI events, and lookahead predictions. */
    void timerCallback() override;

    /** Pushes the complete APVTS state, dial ranges, Ricochet wall masks, and Chord Track to React. */
    void pushFullStateToWebView();

    /** Pushes a live physics + MIDI + lookahead telemetry frame to React (`telemetry` event). */
    void pushTelemetryToWebView();

    /** Runs the deterministic scratch physics lookahead off the audio thread for upcoming piano-roll bars. */
    void recomputeUpcomingEvents(const LookaheadSnapshot& ctx);

    // JS -> C++ bridge event handlers
    void handleSetParamFromWeb(const juce::var& payload);
    void handleSetParamRangeFromWeb(const juce::var& payload);
    void handleClearAllRangesFromWeb();
    void handleSetWallKeyMaskFromWeb(const juce::var& payload);
    void handleSetChordsFromWeb(const juce::var& payload);
    void handleInjectImpulseFromWeb(const juce::var& payload);

    SEQLensAudioProcessor& processorRef;
    std::unique_ptr<juce::WebBrowserComponent> webView;

    // Scratch simulation engine for deterministic upcoming MIDI lookahead on the GUI thread
    SequencerEngineBank lookaheadEngine;
    LookaheadSnapshot cachedCtx {};
    ChordTrackSnapshot cachedChordSnap {};

    static constexpr size_t kMaxUpcoming = 48;
    std::array<UpcomingLensEvent, kMaxUpcoming> upcoming {};
    size_t upcomingCount = 0;
    float upcomingElapsedSec = 0.0f;
    int lookaheadRefreshCounter = 0;
    double displaySimTimeSec = 0.0;
    float smoothedVu = 0.0f;

    // Synchronization guards between React UI edits and DAW host automation / preset recall
    bool uiReadyReceived = false;
    std::atomic<bool> hostStateDirty { false };
    std::atomic<bool> applyingFromWebView { false };
    uint64_t lastSyncedHostRevision = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SEQLensAudioProcessorEditor)
};

} // namespace dazcorp
