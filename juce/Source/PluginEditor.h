/**
 * @file PluginEditor.h
 * @brief Main JUCE AudioProcessorEditor faceplate layout for SEQ Lens.
 *
 * Hosts the brushed-steel & walnut stereo chassis, the 60fps CRT `MidiLensComponent`,
 * optional expandable Chord Progression Grid, optional Ricochet 4-Wall customizer,
 * and three recessed hardware control sections wired via APVTS attachments.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "AnalogLookAndFeel.h"
#include "MidiLensComponent.h"
#include "ChordTrack.h"
#include <array>
#include <memory>

namespace dazcorp {

/**
 * Resizable hardware-styled plugin GUI editor for SEQ Lens.
 * Caches the static brushed-steel and walnut chassis backdrop into an offscreen
 * `juce::Image` (`chassisBgCache`) so repaints remain fast and lightweight.
 */
class SEQLensAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit SEQLensAudioProcessorEditor(SEQLensAudioProcessor& processor);
    ~SEQLensAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    /** Composite rotary dial with engraved label and APVTS parameter attachment. */
    struct LabeledKnob
    {
        RangedRotarySlider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct LabeledCombo
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };

    struct WallControlGroup
    {
        int engineWallIndex = 0; // 0=Top, 1=Right, 2=Bottom, 3=Left
        juce::String title;
        bool isAmberAccent = true;
        juce::TextButton enableButton { "ON" };
        juce::ComboBox octaveBox;
        juce::ComboBox orderBox;
        juce::TextButton allKeysButton { "All" };
        juce::TextButton triadKeysButton { "Triad" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> octaveAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> orderAtt;
    };

    void setupKnob(LabeledKnob& target,
                   const juce::String& paramId,
                   const juce::String& title,
                   const juce::String& suffix = {},
                   int rangeSlotIndex = -1);
    void setupCombo(LabeledCombo& target, const juce::String& paramId, const juce::String& title, const juce::StringArray& items);
    void setupWallGroup(WallControlGroup& group,
                        int engineWallIdx,
                        const juce::String& title,
                        bool amberAccent,
                        const juce::String& onParamId,
                        const juce::String& octParamId,
                        const juce::String& orderParamId);
    void setKnobEnabled(LabeledKnob& target, bool enabled);
    void updateControlAvailability();
    void updateContextTooltips();
    void syncTooltipWindowState();
    void updateRangeSummaryButton();
    void updateWallControlStates();
    void clearAllParameterRanges();
    void rebuildChassisBackground(float backingScale);

    SEQLensAudioProcessor& processorRef;
    /** Shared LookAndFeel instance registered both globally and per-editor so AU hosts never fall back to default JUCE styling. */
    juce::SharedResourcePointer<AnalogLookAndFeel> sharedLnf;

    MidiLensComponent lensComponent;

    // Top Header Controls
    juce::ToggleButton tooltipsToggle { "Tooltips" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> tooltipsAtt;
    LabeledCombo engineCombo;
    juce::TextButton clearRangesButton { "Clear Ranges" };

    // Section 1 Header Inline Selectors
    LabeledCombo durationCombo;
    LabeledCombo rootCombo;
    LabeledCombo scaleCombo;
    juce::TextButton chordFollowButton { "Follow Chords" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chordFollowAtt;
    ChordTrackComponent chordTrackComponent;

    // Section 1: Clock, Pitch & Physics Controls
    juce::ToggleButton syncDawToggle { "DAW SYNC" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncDawAtt;
    LabeledKnob bpmKnob;
    LabeledKnob speedKnob;
    LabeledKnob noteCountKnob;
    LabeledKnob baseOctKnob;
    LabeledKnob octRangeKnob;
    LabeledKnob gravityKnob;
    LabeledKnob frictionKnob;
    LabeledKnob chaosKnob;

    // Section 2 (Bottom-Left): Articulation & Expression
    LabeledKnob gateKnob;
    LabeledKnob velKnob;
    LabeledKnob velVarKnob;
    LabeledKnob ratchetProbKnob;
    LabeledKnob glideKnob;
    LabeledCombo ratchetCombo;
    juce::ToggleButton accentToggle { "ACCENT MODE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> accentAtt;

    // Section 3 (Bottom-Right): Evolution, Loop Capture, Boolean Logic & Voicing
    LabeledKnob mutationKnob;
    LabeledCombo loopBarsCombo;
    LabeledCombo logicModeCombo;
    LabeledCombo gateTypeCombo;
    LabeledCombo voicingCombo;
    juce::ToggleButton loopFreezeToggle { "FREEZE LOOP" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> loopFreezeAtt;
    juce::TextButton clearLoopButton { "CLEAR" };

    // Ricochet Chamber 4-Wall Perimeter Keyboard Customizer
    std::array<WallControlGroup, 4> wallGroups;

    // Cached panel geometry computed in resized() and painted in paint()
    juce::Image chassisBgCache;
    float chassisBgScale = 1.0f;
    int headerDividerY = 54;
    bool showRicochetPanel = false;
    bool showChordPanel = false;
    juce::Rectangle<float> ricochetPanelBounds;
    std::array<juce::Rectangle<float>, 4> wallCardBounds;
    juce::Rectangle<float> sec1Bounds;
    juce::Rectangle<float> sec2Bounds;
    juce::Rectangle<float> sec3Bounds;
    float sec2InnerDividerY = 0.0f;
    float sec3InnerDividerY = 0.0f;

    /** Lazily instantiated while Tooltips are enabled; reset when unchecked so hover popups stop immediately. */
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SEQLensAudioProcessorEditor)
};

} // namespace dazcorp
