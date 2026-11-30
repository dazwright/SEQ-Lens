#include "PluginEditor.h"
#include "ScaleQuantizer.h"

namespace dazcorp {

SEQLensAudioProcessorEditor::SEQLensAudioProcessorEditor(SEQLensAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processorRef(p),
      lensComponent(p.getEngineBank(),
                    p.getMidiVisualFifo(),
                    p.getLookaheadStateBuffer(),
                    p.getVuLevelAtomic(),
                    p.getLoopFrozenAtomic(),
                    [&p](float nx, float ny) { p.getEngineBank().injectImpulse(nx, ny); })
{
    setLookAndFeel(&analogLnf);
    addAndMakeVisible(lensComponent);

    setupCombo(engineCombo,   "sequencerEngine", "SEQUENCER ENGINE", SequencerEngineBank::getEngineNames());
    setupCombo(durationCombo, "durationDiv",     "DURATION",         { "1/64", "1/32", "1/16", "1/16T", "1/8", "1/8T", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" });
    setupCombo(rootCombo,     "rootNote",        "ROOT",             ScaleQuantizer::getRootNames());
    setupCombo(scaleCombo,    "scaleType",       "SCALE",            ScaleQuantizer::getScaleNames());

    addAndMakeVisible(syncDawToggle);
    syncDawAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "syncToDaw", syncDawToggle);

    // Clock, Pitch & Physics (Right-drag sets random range)
    setupKnob(bpmKnob,       "tempoBpm",        "TEMPO",     " BPM", static_cast<int>(RangeParamSlot::TempoBpm));
    setupKnob(speedKnob,     "speedMult",       "SPEED",     "x",    static_cast<int>(RangeParamSlot::SpeedMult));
    setupKnob(noteCountKnob, "noteCount",       "NOTES",     {},     static_cast<int>(RangeParamSlot::NoteCount));
    setupKnob(baseOctKnob,   "baseOctave",      "OCTAVE",    {},     static_cast<int>(RangeParamSlot::BaseOctave));
    setupKnob(octRangeKnob,  "octaveRange",     "OCT SPAN",  {},     static_cast<int>(RangeParamSlot::OctaveRange));
    setupKnob(gravityKnob,   "physicsGravity",  "GRAVITY",   {},     static_cast<int>(RangeParamSlot::Gravity));
    setupKnob(frictionKnob,  "physicsFriction", "DAMPING",   {},     static_cast<int>(RangeParamSlot::Friction));
    setupKnob(chaosKnob,     "physicsChaos",    "CHAOS",     {},     static_cast<int>(RangeParamSlot::Chaos));

    // Articulation & Expression (Right-drag sets random range)
    setupKnob(gateKnob,        "gateLengthPct",   "GATE LEN",   "%", static_cast<int>(RangeParamSlot::GateLengthPct));
    setupKnob(velKnob,         "velocityBase",    "VELOCITY",   {},  static_cast<int>(RangeParamSlot::VelocityBase));
    setupKnob(velVarKnob,      "velocityVariety", "HUMANIZE",   {},  static_cast<int>(RangeParamSlot::VelocityVariety));
    setupKnob(ratchetProbKnob, "ratchetProb",     "RATCH PROB", {},  static_cast<int>(RangeParamSlot::RatchetProb));
    setupKnob(glideKnob,       "glideAmount",     "GLIDE",      {},  static_cast<int>(RangeParamSlot::GlideAmount));
    setupCombo(ratchetCombo,   "ratchetCount",    "RATCHETS",   { "1x (Off)", "2x", "3x", "4x" });

    addAndMakeVisible(accentToggle);
    accentAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "accentMode", accentToggle);

    // Evolution, Loop Capture, Logic & Voicing
    setupKnob(mutationKnob,    "mutationRate", "MUTATION");
    setupCombo(loopBarsCombo,  "loopBars",     "CAPTURE",     { "1 Bar", "2 Bars", "4 Bars", "8 Bars" });
    setupCombo(logicModeCombo, "logicMode",    "LOGIC GATE",  { "Off", "AND", "OR", "XOR" });
    setupCombo(gateTypeCombo,  "gateType",     "GATE TYPE",   { "Single", "Multiple", "Hold" });
    setupCombo(voicingCombo,   "voicingMode",  "VOICING",     { "Polyphonic", "Monophonic" });

    addAndMakeVisible(loopFreezeToggle);
    loopFreezeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "loopFreeze", loopFreezeToggle);

    addAndMakeVisible(clearLoopButton);
    clearLoopButton.onClick = [this] { processorRef.triggerClearLoopCapture(); };

    engineCombo.box.onChange = [this] { updateControlAvailability(); };
    syncDawToggle.onClick = [this] { updateControlAvailability(); };
    updateControlAvailability();

    setResizable(true, true);
    setResizeLimits(920, 620, 1440, 960);
    setSize(1060, 680);
}

SEQLensAudioProcessorEditor::~SEQLensAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void SEQLensAudioProcessorEditor::setupKnob(LabeledKnob& target,
                                            const juce::String& paramId,
                                            const juce::String& title,
                                            const juce::String& suffix,
                                            int rangeSlotIndex)
{
    target.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    target.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
    target.slider.setTextValueSuffix(suffix);
    target.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xff1e2022));
    target.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);

    if (rangeSlotIndex >= 0)
    {
        const auto slot = static_cast<RangeParamSlot>(rangeSlotIndex);
        target.slider.setRangeSupportEnabled(true);
        target.slider.setRangeEndNormalized(processorRef.getParamRangeEndNormalized(slot),
                                            processorRef.isParamRangeActive(slot));
        target.slider.onRangeChanged = [this, slot](bool active, float endNorm) {
            processorRef.setParamRange(slot, active, endNorm);
        };
    }

    addAndMakeVisible(target.slider);

    target.label.setText(title, juce::dontSendNotification);
    target.label.setJustificationType(juce::Justification::centred);
    target.label.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    target.label.setColour(juce::Label::textColourId, juce::Colour(0xff2c2f33));
    addAndMakeVisible(target.label);

    target.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.apvts, paramId, target.slider);
}

void SEQLensAudioProcessorEditor::setupCombo(LabeledCombo& target,
                                             const juce::String& paramId,
                                             const juce::String& title,
                                             const juce::StringArray& items)
{
    target.box.addItemList(items, 1);
    addAndMakeVisible(target.box);

    target.label.setText(title, juce::dontSendNotification);
    target.label.setJustificationType(juce::Justification::centredLeft);
    target.label.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    target.label.setColour(juce::Label::textColourId, juce::Colour(0xff2c2f33));
    addAndMakeVisible(target.label);

    target.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processorRef.apvts, paramId, target.box);
}

void SEQLensAudioProcessorEditor::setKnobEnabled(LabeledKnob& target, bool enabled)
{
    target.slider.setEnabled(enabled);
    target.slider.setInterceptsMouseClicks(enabled, enabled);
    target.label.setAlpha(enabled ? 1.0f : 0.36f);
}

void SEQLensAudioProcessorEditor::updateControlAvailability()
{
    const bool syncDaw = syncDawToggle.getToggleState();
    const auto engine = static_cast<SequencerEngineType>(juce::jmax(0, engineCombo.box.getSelectedItemIndex()));

    setKnobEnabled(bpmKnob, !syncDaw);

    bool useGravity = true;
    bool useFriction = true;
    bool useChaos = true;

    switch (engine)
    {
        case SequencerEngineType::TuringOrbit:
            useGravity = false;
            break;
        case SequencerEngineType::RozetaPendulum:
            useChaos = false;
            break;
        case SequencerEngineType::SQ64Kinetic:
            useFriction = false;
            useChaos = false;
            break;
        case SequencerEngineType::HapaxVector:
            useFriction = false;
            break;
        case SequencerEngineType::T1Euclidean:
            useGravity = false;
            useFriction = false;
            useChaos = false;
            break;
        case SequencerEngineType::StochasMarkov:
            useGravity = false;
            useFriction = false;
            break;
        default:
            break;
    }

    setKnobEnabled(gravityKnob, useGravity);
    setKnobEnabled(frictionKnob, useFriction);
    setKnobEnabled(chaosKnob, useChaos);
}

void SEQLensAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto full = getLocalBounds();
    const int cheekW = 24;

    AnalogLookAndFeel::drawWalnutSideCheek(g, full.withWidth(cheekW), true);
    AnalogLookAndFeel::drawWalnutSideCheek(g, full.withLeft(full.getRight() - cheekW), false);

    const auto plate = full.reduced(cheekW, 0);
    AnalogLookAndFeel::drawBrushedSteelFaceplate(g, plate);

    // Corner machined chassis screws
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getX() + 14), 16.0f, 5.5f);
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getRight() - 14), 16.0f, 5.5f);
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getX() + 14), static_cast<float>(plate.getBottom() - 16), 5.5f);
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getRight() - 14), static_cast<float>(plate.getBottom() - 16), 5.5f);

    // Top engraved Daz Corp / SEQ Lens nameplate
    g.setColour(juce::Colour(0xff1e2022));
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText("SEQ LENS", plate.getX() + 30, 10, 150, 26, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff4a4f55));
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("DAZ CORP", plate.getX() + 145, 16, 200, 18, juce::Justification::centredLeft);

    // Engraved hairline dividers between stereo console sections
    g.setColour(juce::Colour(0xff8e949c));
    g.drawHorizontalLine(44, static_cast<float>(plate.getX() + 16), static_cast<float>(plate.getRight() - 16));
    g.drawHorizontalLine(312, static_cast<float>(plate.getX() + 16), static_cast<float>(plate.getRight() - 16));
    g.drawHorizontalLine(452, static_cast<float>(plate.getX() + 16), static_cast<float>(plate.getRight() - 16));
    g.drawHorizontalLine(570, static_cast<float>(plate.getX() + 16), static_cast<float>(plate.getRight() - 16));

    // Engraved section captions
    g.setColour(juce::Colour(0xff3c4046));
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText("CLOCK, SCALE & PHYSICS DYNAMICS", plate.getX() + 20, 316, 260, 14, juce::Justification::centredLeft);
    g.drawText("ARTICULATION & EXPRESSION", plate.getX() + 20, 456, 260, 14, juce::Justification::centredLeft);
    g.drawText("EVOLUTION, LOOP CAPTURE & BOOLEAN LOGIC", plate.getX() + 20, 574, 340, 14, juce::Justification::centredLeft);
}

void SEQLensAudioProcessorEditor::resized()
{
    const auto plate = getLocalBounds().reduced(24, 0).reduced(18, 0);

    // Top Selector Row (y: 50..94)
    auto topBar = juce::Rectangle<int>(plate.getX(), 50, plate.getWidth(), 42);
    auto placeCombo = [](LabeledCombo& c, juce::Rectangle<int> r) {
        c.label.setBounds(r.removeFromTop(14));
        c.box.setBounds(r.reduced(0, 1));
    };

    placeCombo(engineCombo,   topBar.removeFromLeft(270)); topBar.removeFromLeft(10);
    placeCombo(durationCombo, topBar.removeFromLeft(110)); topBar.removeFromLeft(10);
    placeCombo(rootCombo,     topBar.removeFromLeft(76));  topBar.removeFromLeft(10);
    placeCombo(scaleCombo,    topBar.removeFromLeft(155)); topBar.removeFromLeft(12);
    syncDawToggle.setBounds(topBar.removeFromLeft(130).withTrimmedTop(14));

    // Real-Time Physics & MIDI Lens Window (y: 100..304)
    lensComponent.setBounds(plate.getX(), 100, plate.getWidth(), 204);

    // Row 1: 8 Rotary Knobs (y: 332..446)
    auto row1 = juce::Rectangle<int>(plate.getX(), 332, plate.getWidth(), 112);
    const int k1W = row1.getWidth() / 8;
    LabeledKnob* r1Knobs[8] = {
        &bpmKnob, &speedKnob, &noteCountKnob, &baseOctKnob,
        &octRangeKnob, &gravityKnob, &frictionKnob, &chaosKnob
    };
    for (int i = 0; i < 8; ++i)
    {
        auto cell = row1.removeFromLeft(k1W).reduced(4, 0);
        r1Knobs[i]->label.setBounds(cell.removeFromTop(15));
        r1Knobs[i]->slider.setBounds(cell);
    }

    // Row 2: Articulation & Expression (y: 472..564)
    auto row2 = juce::Rectangle<int>(plate.getX(), 472, plate.getWidth(), 92);
    LabeledKnob* r2Knobs[5] = { &gateKnob, &velKnob, &velVarKnob, &ratchetProbKnob, &glideKnob };
    const int k2W = 104;
    for (int i = 0; i < 5; ++i)
    {
        auto cell = row2.removeFromLeft(k2W).reduced(4, 0);
        r2Knobs[i]->label.setBounds(cell.removeFromTop(14));
        r2Knobs[i]->slider.setBounds(cell);
    }
    row2.removeFromLeft(14);
    placeCombo(ratchetCombo, row2.removeFromLeft(135).withHeight(44).withY(row2.getY() + 18));
    row2.removeFromLeft(16);
    accentToggle.setBounds(row2.removeFromLeft(120).withHeight(28).withY(row2.getY() + 30));

    // Row 3: Evolution, Loop Capture, Logic & Voicing (y: 590..668)
    auto row3 = juce::Rectangle<int>(plate.getX(), 590, plate.getWidth(), 78);
    {
        auto mutCell = row3.removeFromLeft(98).reduced(4, 0);
        mutationKnob.label.setBounds(mutCell.removeFromTop(14));
        mutationKnob.slider.setBounds(mutCell);
    }
    row3.removeFromLeft(10);
    placeCombo(loopBarsCombo,  row3.removeFromLeft(106).withHeight(44).withY(row3.getY() + 14)); row3.removeFromLeft(10);
    placeCombo(logicModeCombo, row3.removeFromLeft(104).withHeight(44).withY(row3.getY() + 14)); row3.removeFromLeft(10);
    placeCombo(gateTypeCombo,  row3.removeFromLeft(104).withHeight(44).withY(row3.getY() + 14)); row3.removeFromLeft(10);
    placeCombo(voicingCombo,   row3.removeFromLeft(116).withHeight(44).withY(row3.getY() + 14)); row3.removeFromLeft(12);

    loopFreezeToggle.setBounds(row3.removeFromLeft(134).withHeight(28).withY(row3.getY() + 26));
    row3.removeFromLeft(8);
    clearLoopButton.setBounds(row3.removeFromLeft(96).withHeight(30).withY(row3.getY() + 25));
}

} // namespace dazcorp
