#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "AnalogLookAndFeel.h"
#include "MidiLensComponent.h"
#include <memory>
#include <vector>

namespace dazcorp {

class SEQLensAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit SEQLensAudioProcessorEditor(SEQLensAudioProcessor& processor);
    ~SEQLensAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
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

    void setupKnob(LabeledKnob& target,
                   const juce::String& paramId,
                   const juce::String& title,
                   const juce::String& suffix = {},
                   int rangeSlotIndex = -1);
    void setupCombo(LabeledCombo& target, const juce::String& paramId, const juce::String& title, const juce::StringArray& items);
    void setKnobEnabled(LabeledKnob& target, bool enabled);
    void updateControlAvailability();
    void updateContextTooltips();

    SEQLensAudioProcessor& processorRef;
    AnalogLookAndFeel analogLnf;

    MidiLensComponent lensComponent;

    // Top Selector Bar
    LabeledCombo engineCombo;
    LabeledCombo durationCombo;
    LabeledCombo rootCombo;
    LabeledCombo scaleCombo;
    juce::ToggleButton syncDawToggle { "DAW SYNC" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncDawAtt;

    // Row 1: Clock, Pitch & Physics Knobs
    LabeledKnob bpmKnob;
    LabeledKnob speedKnob;
    LabeledKnob noteCountKnob;
    LabeledKnob baseOctKnob;
    LabeledKnob octRangeKnob;
    LabeledKnob gravityKnob;
    LabeledKnob frictionKnob;
    LabeledKnob chaosKnob;

    // Row 2: Articulation & Expression Knobs + Toggles
    LabeledKnob gateKnob;
    LabeledKnob velKnob;
    LabeledKnob velVarKnob;
    LabeledKnob ratchetProbKnob;
    LabeledKnob glideKnob;
    LabeledCombo ratchetCombo;
    juce::ToggleButton accentToggle { "ACCENT" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> accentAtt;

    // Row 3: Evolution, Loop Capture, Boolean Logic & Voicing
    LabeledKnob mutationKnob;
    LabeledCombo loopBarsCombo;
    LabeledCombo logicModeCombo;
    LabeledCombo gateTypeCombo;
    LabeledCombo voicingCombo;
    juce::ToggleButton loopFreezeToggle { "FREEZE LOOP" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> loopFreezeAtt;
    juce::TextButton clearLoopButton { "CLEAR BUF" };

    juce::TooltipWindow tooltipWindow { this, 420 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SEQLensAudioProcessorEditor)
};

} // namespace dazcorp
