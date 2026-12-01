/**
 * @file PluginEditor.cpp
 * @brief Implementation of the SEQ Lens brushed-steel stereo faceplate editor,
 *        context-aware tooltips, dynamic control dimming, and responsive layout.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#include "PluginEditor.h"
#include "ScaleQuantizer.h"

namespace dazcorp {

/** Constructs all faceplate widgets, APVTS attachments, and context tooltips. */
SEQLensAudioProcessorEditor::SEQLensAudioProcessorEditor(SEQLensAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processorRef(p),
      lensComponent(p.getEngineBank(),
                    p.getMidiVisualFifo(),
                    p.getLookaheadStateBuffer(),
                    p.getChordTrackBuffer(),
                    p.getVuLevelAtomic(),
                    p.getLoopFrozenAtomic(),
                    [&p](float nx, float ny) { p.getEngineBank().queueImpulse(nx, ny); }),
      chordTrackComponent(p.getChordTrackBuffer(), p.apvts, p.getBeatPositionAtomic())
{
    processorRef.setEditorOpen(true);
    // Register AnalogLookAndFeel as both the global default (safe via SharedResourcePointer) and editor LookAndFeel
    juce::LookAndFeel::setDefaultLookAndFeel(&sharedLnf.get());
    setLookAndFeel(&sharedLnf.get());
    lensComponent.setLookAndFeel(&sharedLnf.get());
    chordTrackComponent.setLookAndFeel(&sharedLnf.get());
    addAndMakeVisible(lensComponent);

    // Top Header Controls
    tooltipsToggle.getProperties().set("checkboxStyle", true);
    addAndMakeVisible(tooltipsToggle);
    tooltipsAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, "showTooltips", tooltipsToggle);
    tooltipsToggle.onClick = [this] { syncTooltipWindowState(); };

    setupCombo(engineCombo,   "sequencerEngine", "SEQUENCER", SequencerEngineBank::getEngineNames());
    engineCombo.label.setJustificationType(juce::Justification::centredRight);

    clearRangesButton.getProperties().set("amberButton", true);
    clearRangesButton.onClick = [this] { clearAllParameterRanges(); };
    addChildComponent(clearRangesButton);

    // Inline Scale, Root, Duration & Chord Follow controls (placed inside Section 1 header bar)
    setupCombo(durationCombo, "durationDiv", "Duration", ScaleQuantizer::getDurationLabels());
    setupCombo(rootCombo,     "rootNote",    "Root",     ScaleQuantizer::getRootNames());
    setupCombo(scaleCombo,    "scaleType",   "Scale",    ScaleQuantizer::getScaleNames());
    durationCombo.label.setJustificationType(juce::Justification::centredRight);
    rootCombo.label.setJustificationType(juce::Justification::centredRight);
    scaleCombo.label.setJustificationType(juce::Justification::centredRight);

    chordFollowButton.setClickingTogglesState(true);
    chordFollowButton.getProperties().set("darkActiveStyle", true);
    addAndMakeVisible(chordFollowButton);
    chordFollowAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, "chordFollowOn", chordFollowButton);

    // Hidden by default until Follow Chords is selected
    addChildComponent(chordTrackComponent);

    // Section 1: Clock, Pitch & Physics Controls
    syncDawToggle.getProperties().set("stackedSwitch", true);
    syncDawToggle.getProperties().set("onText", "SYNC");
    syncDawToggle.getProperties().set("offText", "FREE");
    addAndMakeVisible(syncDawToggle);
    syncDawAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "syncToDaw", syncDawToggle);

    setupKnob(bpmKnob,       "tempoBpm",        "TEMPO",     " bpm", static_cast<int>(RangeParamSlot::TempoBpm));
    setupKnob(speedKnob,     "speedMult",       "SPEED",     "x",    static_cast<int>(RangeParamSlot::SpeedMult));
    setupKnob(noteCountKnob, "noteCount",       "NOTES",     {},     static_cast<int>(RangeParamSlot::NoteCount));
    setupKnob(baseOctKnob,   "baseOctave",      "BASE OCT",  {},     static_cast<int>(RangeParamSlot::BaseOctave));
    setupKnob(octRangeKnob,  "octaveRange",     "OCT RANGE", {},     static_cast<int>(RangeParamSlot::OctaveRange));
    setupKnob(gravityKnob,   "physicsGravity",  "GRAVITY",   {},     static_cast<int>(RangeParamSlot::Gravity));
    setupKnob(frictionKnob,  "physicsFriction", "DAMPING",   {},     static_cast<int>(RangeParamSlot::Friction));
    setupKnob(chaosKnob,     "physicsChaos",    "CHAOS",     {},     static_cast<int>(RangeParamSlot::Chaos));

    // Section 2 (Bottom-Left): Articulation & Expression
    setupKnob(gateKnob,        "gateLengthPct",   "GATE LEN",    "%", static_cast<int>(RangeParamSlot::GateLengthPct));
    setupKnob(velKnob,         "velocityBase",    "VELOCITY",    {},  static_cast<int>(RangeParamSlot::VelocityBase));
    setupKnob(velVarKnob,      "velocityVariety", "VEL VARIETY", {},  static_cast<int>(RangeParamSlot::VelocityVariety));
    setupKnob(ratchetProbKnob, "ratchetProb",     "RATCH PROB",  {},  static_cast<int>(RangeParamSlot::RatchetProb));
    setupKnob(glideKnob,       "glideAmount",     "GLIDE",       {},  static_cast<int>(RangeParamSlot::GlideAmount));
    setupCombo(ratchetCombo,   "ratchetCount",    "RATCHETS",    { "1x (Off)", "2x", "3x", "4x" });
    ratchetCombo.label.setJustificationType(juce::Justification::centredRight);

    accentToggle.getProperties().set("onText", "BINARY");
    accentToggle.getProperties().set("offText", "HUMAN");
    addAndMakeVisible(accentToggle);
    accentAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "accentMode", accentToggle);

    // Section 3 (Bottom-Right): Evolution, Loop Capture, Boolean Logic & Voicing
    setupKnob(mutationKnob,    "mutationRate", "MUTATION");
    setupCombo(loopBarsCombo,  "loopBars",     "LOOPER WINDOW", { "1 Bar", "2 Bars", "4 Bars", "8 Bars" });
    setupCombo(logicModeCombo, "logicMode",    "LOGIC",         { "Off", "AND", "OR", "XOR" });
    setupCombo(gateTypeCombo,  "gateType",     "GATE TYPE",     { "Single", "Multiple", "Hold" });
    setupCombo(voicingCombo,   "voicingMode",  "VOICING",       { "Polyphonic", "Monophonic" });

    loopFreezeToggle.getProperties().set("stackedSwitch", true);
    loopFreezeToggle.getProperties().set("onText", "LOCKED");
    loopFreezeToggle.getProperties().set("offText", "LIVE");
    addAndMakeVisible(loopFreezeToggle);
    loopFreezeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "loopFreeze", loopFreezeToggle);

    addAndMakeVisible(clearLoopButton);
    clearLoopButton.onClick = [this] { processorRef.triggerClearLoopCapture(); };

    // Ricochet Chamber 4-Wall Independent Keyboards (displayed in Top, Bottom, Left, Right card order)
    setupWallGroup(wallGroups[0], 0, "TOP WALL",    true,  "wallTopOn",    "wallTopOct",    "wallTopOrder");
    setupWallGroup(wallGroups[1], 2, "BOTTOM WALL", true,  "wallBottomOn", "wallBottomOct", "wallBottomOrder");
    setupWallGroup(wallGroups[2], 3, "LEFT WALL",   false, "wallLeftOn",   "wallLeftOct",   "wallLeftOrder");
    setupWallGroup(wallGroups[3], 1, "RIGHT WALL",  false, "wallRightOn",  "wallRightOct",  "wallRightOrder");

    // Wire dynamic state updates
    engineCombo.box.onChange = [this] {
        updateControlAvailability();
        updateContextTooltips();
        resized();
        repaint();
    };
    syncDawToggle.onClick       = [this] { updateControlAvailability(); updateContextTooltips(); };
    chordFollowButton.onClick   = [this] {
        updateControlAvailability();
        updateContextTooltips();
        resized();
        repaint();
    };
    accentToggle.onClick        = [this] { updateContextTooltips(); };
    loopFreezeToggle.onClick    = [this] { updateContextTooltips(); };
    ratchetCombo.box.onChange   = [this] { updateContextTooltips(); };
    logicModeCombo.box.onChange = [this] { updateContextTooltips(); };
    gateTypeCombo.box.onChange  = [this] { updateContextTooltips(); };
    voicingCombo.box.onChange   = [this] { updateContextTooltips(); };

    // Propagate custom AnalogLookAndFeel to every child, slider value box, and combo label
    sendLookAndFeelChange();

    updateControlAvailability();
    updateWallControlStates();
    updateRangeSummaryButton();
    updateContextTooltips();
    syncTooltipWindowState();

    setResizable(true, true);
    setResizeLimits(980, 660, 1560, 1040);
    setSize(1160, 740);
}

SEQLensAudioProcessorEditor::~SEQLensAudioProcessorEditor()
{
    processorRef.setEditorOpen(false);
    if (tooltipWindow != nullptr)
    {
        tooltipWindow->setLookAndFeel(nullptr);
        tooltipWindow.reset();
    }
    lensComponent.setLookAndFeel(nullptr);
    chordTrackComponent.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

/** Creates or destroys the editor TooltipWindow to match the Tooltips checkbox state. */
void SEQLensAudioProcessorEditor::syncTooltipWindowState()
{
    const bool enabled = tooltipsToggle.getToggleState();
    if (enabled && tooltipWindow == nullptr)
    {
        tooltipWindow = std::make_unique<juce::TooltipWindow>(this, 420);
        tooltipWindow->setLookAndFeel(&sharedLnf.get());
    }
    else if (!enabled && tooltipWindow != nullptr)
    {
        tooltipWindow->setLookAndFeel(nullptr);
        tooltipWindow.reset();
    }
}

void SEQLensAudioProcessorEditor::setupKnob(LabeledKnob& target,
                                            const juce::String& paramId,
                                            const juce::String& title,
                                            const juce::String& suffix,
                                            int rangeSlotIndex)
{
    addAndMakeVisible(target.slider);
    target.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    target.slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                      juce::MathConstants<float>::pi * 2.75f,
                                      true);
    target.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 17);
    if (suffix.isNotEmpty())
        target.slider.setTextValueSuffix(suffix);

    if (rangeSlotIndex >= 0)
    {
        const auto slot = static_cast<RangeParamSlot>(rangeSlotIndex);
        target.slider.setRangeSupportEnabled(true);
        target.slider.setRangeEndNormalized(processorRef.getParamRangeEndNormalized(slot),
                                            processorRef.isParamRangeActive(slot));
        target.slider.onRangeChanged = [this, slot](bool active, float endNorm) {
            processorRef.setParamRange(slot, active, endNorm);
            updateRangeSummaryButton();
        };
    }

    target.label.setText(title, juce::dontSendNotification);
    target.label.setJustificationType(juce::Justification::centred);
    target.label.setFont(AnalogLookAndFeel::makeSansFont(10.0f, juce::Font::bold));
    target.label.setColour(juce::Label::textColourId, juce::Colour(0xff282b30));
    addAndMakeVisible(target.label);

    target.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.apvts, paramId, target.slider);

    if (auto* rangedParam = processorRef.apvts.getParameter(paramId))
    {
        const double defaultDenorm = static_cast<double>(rangedParam->convertFrom0to1(rangedParam->getDefaultValue()));
        target.slider.setDoubleClickReturnValue(true, defaultDenorm);
    }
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
    target.label.setFont(AnalogLookAndFeel::makeSansFont(10.0f, juce::Font::bold));
    target.label.setColour(juce::Label::textColourId, juce::Colour(0xff2c3035));
    addAndMakeVisible(target.label);

    target.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processorRef.apvts, paramId, target.box);
}

void SEQLensAudioProcessorEditor::setupWallGroup(WallControlGroup& group,
                                                 int engineWallIdx,
                                                 const juce::String& title,
                                                 bool amberAccent,
                                                 const juce::String& onParamId,
                                                 const juce::String& octParamId,
                                                 const juce::String& orderParamId)
{
    group.engineWallIndex = engineWallIdx;
    group.title = title;
    group.isAmberAccent = amberAccent;

    group.enableButton.setClickingTogglesState(true);
    group.enableButton.getProperties().set("darkActiveStyle", true);
    group.enableButton.onClick = [this] { updateWallControlStates(); repaint(); };
    addChildComponent(group.enableButton);

    group.octaveBox.addItemList({ "-2 Oct", "-1 Oct", "0 Oct", "+1 Oct", "+2 Oct" }, 1);
    addChildComponent(group.octaveBox);

    group.orderBox.addItemList({ "Low -> Hi", "Hi -> Low", "Center" }, 1);
    addChildComponent(group.orderBox);

    group.allKeysButton.onClick = [this, engineWallIdx] {
        processorRef.getEngineBank().setWallKeyMask(engineWallIdx, 0xFFFFu);
    };
    group.triadKeysButton.onClick = [this, engineWallIdx] {
        processorRef.getEngineBank().setWallKeyMask(engineWallIdx, 0x5555u);
    };
    addChildComponent(group.allKeysButton);
    addChildComponent(group.triadKeysButton);

    group.enableAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processorRef.apvts, onParamId, group.enableButton);
    group.octaveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processorRef.apvts, octParamId, group.octaveBox);
    group.orderAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processorRef.apvts, orderParamId, group.orderBox);
}

void SEQLensAudioProcessorEditor::setKnobEnabled(LabeledKnob& target, bool enabled)
{
    target.slider.setEnabled(enabled);
    target.slider.setInterceptsMouseClicks(enabled, enabled);
    target.slider.repaint();
    target.label.setAlpha(enabled ? 1.0f : 0.36f);
}

void SEQLensAudioProcessorEditor::updateWallControlStates()
{
    for (auto& wg : wallGroups)
    {
        const bool on = wg.enableButton.getToggleState();
        wg.enableButton.setButtonText(on ? "ON" : "MUTE");
        wg.octaveBox.setEnabled(on);
        wg.orderBox.setEnabled(on);
        wg.allKeysButton.setEnabled(on);
        wg.triadKeysButton.setEnabled(on);
    }
}

void SEQLensAudioProcessorEditor::updateRangeSummaryButton()
{
    int activeCount = 0;
    for (int i = 0; i < static_cast<int>(RangeParamSlot::Count); ++i)
    {
        if (processorRef.isParamRangeActive(static_cast<RangeParamSlot>(i)))
            ++activeCount;
    }

    const bool shouldShow = (activeCount > 0);
    clearRangesButton.setButtonText("Clear " + juce::String(activeCount) + (activeCount == 1 ? " Range" : " Ranges"));
    if (clearRangesButton.isVisible() != shouldShow)
    {
        clearRangesButton.setVisible(shouldShow);
        resized();
    }
    else
    {
        clearRangesButton.repaint();
    }
}

void SEQLensAudioProcessorEditor::clearAllParameterRanges()
{
    LabeledKnob* rangedKnobs[] = {
        &bpmKnob, &speedKnob, &noteCountKnob, &baseOctKnob, &octRangeKnob,
        &gravityKnob, &frictionKnob, &chaosKnob,
        &gateKnob, &velKnob, &velVarKnob, &ratchetProbKnob, &glideKnob
    };
    for (int i = 0; i < static_cast<int>(RangeParamSlot::Count); ++i)
        processorRef.setParamRange(static_cast<RangeParamSlot>(i), false, 0.5f);
    for (auto* k : rangedKnobs)
        k->slider.setRangeEndNormalized(static_cast<float>(k->slider.valueToProportionOfLength(k->slider.getValue())), false);
    updateRangeSummaryButton();
}

/**
 * Updates visibility of expandable panels (Ricochet 4-Wall & Chord Grid) and
 * dims physics knobs that are unused by the currently selected sequencer engine.
 */
void SEQLensAudioProcessorEditor::updateControlAvailability()
{
    const bool syncDaw = syncDawToggle.getToggleState();
    const auto engine = static_cast<SequencerEngineType>(juce::jmax(0, engineCombo.box.getSelectedItemIndex()));
    showRicochetPanel = (engine == SequencerEngineType::RicochetChamber);
    showChordPanel = chordFollowButton.getToggleState();

    chordFollowButton.setButtonText(showChordPanel ? "Chord Follow ON" : "Follow Chords");
    chordTrackComponent.setVisible(showChordPanel);

    for (auto& wg : wallGroups)
    {
        wg.enableButton.setVisible(showRicochetPanel);
        wg.octaveBox.setVisible(showRicochetPanel);
        wg.orderBox.setVisible(showRicochetPanel);
        wg.allKeysButton.setVisible(showRicochetPanel);
        wg.triadKeysButton.setVisible(showRicochetPanel);
    }

    setKnobEnabled(bpmKnob, !syncDaw);

    bool useGravity = true;
    bool useFriction = true;
    bool useChaos = true;

    switch (engine)
    {
        case SequencerEngineType::FlywheelRegister:
            useGravity = false;
            break;
        case SequencerEngineType::DoublePendulum:
            useChaos = false;
            break;
        case SequencerEngineType::BallisticRails:
            useFriction = false;
            useChaos = false;
            break;
        case SequencerEngineType::LissajousLoom:
            useFriction = false;
            break;
        case SequencerEngineType::PlanetaryGears:
            useGravity = false;
            useFriction = false;
            useChaos = false;
            break;
        case SequencerEngineType::MarkovWeb:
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

/** Refreshes context-aware hover tooltips for every dial, switch, and menu on the faceplate. */
void SEQLensAudioProcessorEditor::updateContextTooltips()
{
    const auto engine = static_cast<SequencerEngineType>(juce::jmax(0, engineCombo.box.getSelectedItemIndex()));
    const bool syncDaw = syncDawToggle.getToggleState();
    const bool accentOn = accentToggle.getToggleState();
    const bool loopFrozen = loopFreezeToggle.getToggleState();
    const int ratchetIdx = juce::jmax(0, ratchetCombo.box.getSelectedItemIndex());
    const int logicIdx = juce::jmax(0, logicModeCombo.box.getSelectedItemIndex());
    const int gateIdx = juce::jmax(0, gateTypeCombo.box.getSelectedItemIndex());
    const bool monoMode = voicingCombo.box.getSelectedItemIndex() == 1;

    auto setKnobTip = [](LabeledKnob& k, const juce::String& tip) {
        k.slider.setTooltip(tip);
        k.label.setTooltip(tip);
    };
    auto setComboTip = [](LabeledCombo& c, const juce::String& tip) {
        c.box.setTooltip(tip);
        c.label.setTooltip(tip);
    };

    juce::String engTip, gravTip, fricTip, chaosTip, notesTip, speedTip;
    switch (engine)
    {
        case SequencerEngineType::VectorPlane:
            engTip   = "Vector Plane: Magnetic cursor orbits a 4x4 Cartesian pitch matrix.";
            gravTip  = "Gravity: Magnetic spring attraction pulling the cursor toward center. Right-drag for random range.";
            fricTip  = "Damping: Viscous drag calming orbital cursor velocity. Right-drag for random range.";
            chaosTip = "Chaos: Rotational curl force carving wider paths across the grid. Right-drag for random range.";
            notesTip = "Notes: Quantized scale degrees mapped across the 16 matrix cells. Right-drag for random range.";
            speedTip = "Speed: Scales cursor velocity and clock step rate. Right-drag for random range.";
            break;
        case SequencerEngineType::GaltonDrop:
            engTip   = "Galton Drop: Weighted spheres fall through a pinboard into 16 pitch-memory bins.";
            gravTip  = "Gravity: Downward acceleration on falling spheres. Right-drag for random range.";
            fricTip  = "Damping: Absorbs bounce energy on peg and wall collisions. Right-drag for random range.";
            chaosTip = "Chaos: Lateral peg scatter and memory-bin overwrite probability. Right-drag for random range.";
            notesTip = "Notes: Active memory loop length and scale degree pool. Right-drag for random range.";
            speedTip = "Speed: Accelerates sphere drop physics and clock playback. Right-drag for random range.";
            break;
        case SequencerEngineType::FlywheelRegister:
            engTip   = "Flywheel Register: Rotating 16-bit magnetic shift register under a read head.";
            gravTip  = "Gravity (Inactive): Not used by Flywheel Register.";
            fricTip  = "Damping: Rotational stabilization pulling the flywheel toward target speed. Right-drag for random range.";
            chaosTip = "Chaos: Bit-flip mutation chance per step to evolve the locked register loop. Right-drag for random range.";
            notesTip = "Notes: Quantized scale note pool decoded from the register byte. Right-drag for random range.";
            speedTip = "Speed: Rotor angular velocity and shift-register clock speed. Right-drag for random range.";
            break;
        case SequencerEngineType::DoublePendulum:
            engTip   = "Double Pendulum: Coupled Lagrangian two-arm pendulum triggering on center-axis crossings.";
            gravTip  = "Gravity: Gravitational pull driving faster, punchier pendulum swings. Right-drag for random range.";
            fricTip  = "Damping: Pivot friction to calm chaotic high-energy flips. Right-drag for random range.";
            chaosTip = "Chaos (Inactive): Not used by Double Pendulum — chaos emerges naturally from arm physics.";
            notesTip = "Notes: Quantized scale degrees spanned by lower bob height. Right-drag for random range.";
            speedTip = "Speed: Scales pendulum simulation speed and clock stepping. Right-drag for random range.";
            break;
        case SequencerEngineType::GravityFlock:
            engTip   = "Gravity Flock: Eight harmonic particles drifting around six attractor wells.";
            gravTip  = "Gravity: Pull drawing particles closer to their harmonic wells. Right-drag for random range.";
            fricTip  = "Damping: Orbital drag smoothing drift velocity. Right-drag for random range.";
            chaosTip = "Chaos: Tangential swirl slingshotting particles into wider orbits. Right-drag for random range.";
            notesTip = "Notes: Scale degrees mapped vertically across the drift field. Right-drag for random range.";
            speedTip = "Speed: Multiplies particle orbital velocity and step cadence. Right-drag for random range.";
            break;
        case SequencerEngineType::BallisticRails:
            engTip   = "Ballistic Rails: Four kinetic runners ricocheting between elastic bumpers.";
            gravTip  = "Gravity: Drives runner travel velocity along all four lanes. Right-drag for random range.";
            fricTip  = "Damping (Inactive): Not used by Ballistic Rails — rebounds stay elastic.";
            chaosTip = "Chaos (Inactive): Not used by Ballistic Rails — rail motion stays deterministic.";
            notesTip = "Notes: Quantized note pool distributed along the four rails. Right-drag for random range.";
            speedTip = "Speed: Scales runner speed and step rate. Right-drag for random range.";
            break;
        case SequencerEngineType::RippleTank:
            engTip   = "Ripple Tank: 4x4 elastic membrane propagating ripples across neighboring cells.";
            gravTip  = "Gravity: Membrane spring tension for faster wave propagation. Right-drag for random range.";
            fricTip  = "Damping: Wave decay rate controlling how long ripples resonate. Right-drag for random range.";
            chaosTip = "Chaos: Random cell trigger chance and wave excitation. Right-drag for random range.";
            notesTip = "Notes: Quantized scale degrees mapped to wave peak elevation. Right-drag for random range.";
            speedTip = "Speed: Scales wave propagation and step clock speed. Right-drag for random range.";
            break;
        case SequencerEngineType::LissajousLoom:
            engTip   = "Lissajous Loom: Dual harmonic phase oscillators tracing continuous vector ribbons.";
            gravTip  = "Gravity: Horizontal harmonic frequency shaping pitch contour sweeps. Right-drag for random range.";
            fricTip  = "Damping (Inactive): Not used by Lissajous Loom — ribbons remain lossless.";
            chaosTip = "Chaos: Vertical harmonic tension for polyrhythmic Lissajous figures. Right-drag for random range.";
            notesTip = "Notes: Quantized note range spanned by the vector ribbon. Right-drag for random range.";
            speedTip = "Speed: Multiplies Lissajous sweep speed and step rate. Right-drag for random range.";
            break;
        case SequencerEngineType::PlanetaryGears:
            engTip   = "Planetary Gears: Concentric Euclidean striker rings distributing even rhythmic pulses.";
            gravTip  = "Gravity (Inactive): Not used by Planetary Gears — Euclidean pulses are geometric.";
            fricTip  = "Damping (Inactive): Not used by Planetary Gears — gear speed stays clock-locked.";
            chaosTip = "Chaos (Inactive): Not used by Planetary Gears — pulse spacing stays exact.";
            notesTip = "Notes: Sets Euclidean cycle step count and scale degree pool. Right-drag for random range.";
            speedTip = "Speed: Multiplies gear rotation and rhythmic pulse rate. Right-drag for random range.";
            break;
        case SequencerEngineType::MarkovWeb:
            engTip   = "Markov Web: Probabilistic 8-node spring-filament state graph.";
            gravTip  = "Gravity (Inactive): Not used by Markov Web.";
            fricTip  = "Damping (Inactive): Not used by Markov Web.";
            chaosTip = "Chaos: Probability of random long jumps vs stepwise neighbor moves. Right-drag for random range.";
            notesTip = "Notes: Scale note pool mapped around the 8-node graph. Right-drag for random range.";
            speedTip = "Speed: Controls transition cadence between Markov nodes. Right-drag for random range.";
            break;
        case SequencerEngineType::RicochetChamber:
        default:
            engTip   = "Ricochet Chamber: 4-wall customizable perimeter keyboard — click wall keys to toggle notes, drag inside to launch balls.";
            gravTip  = "Gravity: Adds downward gravitational arc pulling bouncing balls toward the bottom keyboard. Right-drag for random range.";
            fricTip  = "Damping: Controls wall bounce energy absorption. Right-drag for random range.";
            chaosTip = "Chaos: Random deflection angle on wall impacts to vary bounce trajectories. Right-drag for random range.";
            notesTip = "Wall Keys (Notes): Number of keys arranged along each of the 4 perimeter walls (2-16). Right-drag for random range.";
            speedTip = "Speed: Controls bouncing ball travel speed across the chamber. Right-drag for random range.";
            break;
    }

    tooltipsToggle.setTooltip("Tooltips: Check to show context-aware hover help popups for all faceplate controls.");
    setComboTip(engineCombo, engTip);
    clearRangesButton.setTooltip("Clear All Parameter Ranges: Removes every active right-click randomization arc.");

    setComboTip(durationCombo,
                engine == SequencerEngineType::RicochetChamber
                    ? "Note Duration: Sets held rhythmic length for each wall-impact note (1/64 to 4 Bars)."
                    : "Note Duration: Musical step division from 1/64th plucks up to 4-bar drones.");
    setComboTip(rootCombo, showChordPanel
        ? "Root Note (Fallback): Used on empty bars while Chord Follow is active."
        : "Root Note: Transposes the tonal key center for quantized MIDI output.");
    setComboTip(scaleCombo, showChordPanel
        ? "Musical Scale (Fallback): Used on empty bars while Chord Follow is active."
        : "Musical Scale: Quantizes all physics pitches into the selected musical mode.");
    chordFollowButton.setTooltip(showChordPanel
        ? "Chord Follow (ACTIVE): Sequencer notes automatically follow the 8/16/32-bar chord grid above. Click to disable and collapse the grid."
        : "Follow Chords: Click to expand the 8/16/32-bar chord progression grid and dynamically shift the key to match each chord.");

    syncDawToggle.setTooltip(syncDaw
        ? "DAW Tempo Sync (SYNC): Clock is locked to host DAW BPM and transport. Turn off to use the Tempo dial."
        : "DAW Tempo Sync (FREE): Clock runs from the internal Tempo dial independently of DAW transport.");

    setKnobTip(bpmKnob, syncDaw
        ? "Tempo (Locked): Driven by host DAW BPM while DAW Sync is ON."
        : "Free Tempo (BPM): Internal clock speed in beats per minute. Right-drag to set random range.");
    setKnobTip(speedKnob, speedTip);
    setKnobTip(noteCountKnob, notesTip);
    setKnobTip(baseOctKnob, engine == SequencerEngineType::RicochetChamber
        ? "Base Octave: Reference octave floor; each of the 4 walls adds its own octave offset. Right-drag for random range."
        : "Base Octave: Lowest octave anchor for quantized MIDI notes. Right-drag for random range.");
    setKnobTip(octRangeKnob, "Octave Range: Number of octaves above Base Octave that notes can span. Right-drag for random range.");
    setKnobTip(gravityKnob, gravTip);
    setKnobTip(frictionKnob, fricTip);
    setKnobTip(chaosKnob, chaosTip);

    setKnobTip(gateKnob, monoMode
        ? "Gate Length (%): Hold duration before Note-Off (>100% legato; Monophonic voicing chokes overlaps unless Glide fires). Right-drag for random range."
        : "Gate Length (%): Hold duration before Note-Off; short gates yield plucks, >100% creates legato overlap. Right-drag for random range.");
    setKnobTip(velKnob, accentOn
        ? "Velocity: Base MIDI loudness (Binary Accent ON boosts accented hits and softens unaccented hits). Right-drag for random range."
        : "Velocity: Base MIDI note loudness (1-127) before physics dynamics and humanization. Right-drag for random range.");
    setKnobTip(velVarKnob, accentOn
        ? "Velocity Variety: Turn Accent Mode off for organic velocity humanization. Right-drag for random range."
        : "Velocity Variety: Randomizes loudness around Base Velocity for expressive dynamics. Right-drag for random range.");
    setKnobTip(ratchetProbKnob, ratchetIdx == 0
        ? "Ratchet Probability: Select 2x, 3x, or 4x in Ratchets to activate burst retriggers. Right-drag for random range."
        : "Ratchet Probability: Chance that a hit subdivides into a rapid-fire burst. Right-drag for random range.");
    setKnobTip(glideKnob, "Glide / Slide: Sends MIDI CC65/CC5 portamento and overlapping legato notes for smooth pitch bends. Right-drag for random range.");
    setComboTip(ratchetCombo, "Ratchets: Subdivides a single note event into 2x, 3x, or 4x rapid-fire retrigger bursts.");
    accentToggle.setTooltip(accentOn
        ? "Binary Accent Mode (ON): Switches hits sharply between accented and unaccented velocity levels."
        : "Binary Accent Mode (OFF / Humanize): Uses smooth velocity variety and physics impact loudness.");

    setKnobTip(mutationKnob, loopFrozen
        ? "Mutation Rate: Gradually mutates pitches inside the frozen loop on each pass (0% = exact replay)."
        : "Mutation Rate: Controls how aggressively stored sequence pitches evolve across cycles.");
    setComboTip(loopBarsCombo, "Looper Window: Sets how many bars of recent generative MIDI output are locked when Freeze Loop is engaged.");

    const char* logicTips[4] = {
        "Boolean Logic (OFF): Physics Bit A triggers notes directly.",
        "Boolean Logic (AND): Fires only when both Bit A and Bit B are active, thinning busy patterns.",
        "Boolean Logic (OR): Fires whenever either Bit A or Bit B is active for denser fills.",
        "Boolean Logic (XOR): Fires only when Bit A and Bit B differ for syncopated grooves."
    };
    setComboTip(logicModeCombo, logicTips[juce::jlimit(0, 3, logicIdx)]);

    const char* gateTips[3] = {
        "Gate Type (Single): Rising-edge only — ignores consecutive active steps until a rest.",
        "Gate Type (Multiple): Re-triggers a fresh MIDI note on every active step.",
        "Gate Type (Hold): Ties consecutive active steps together into sustained legato phrases."
    };
    setComboTip(gateTypeCombo, gateTips[juce::jlimit(0, 2, gateIdx)]);

    setComboTip(voicingCombo, monoMode
        ? "Voicing (Monophonic): Sends Note-Off to cut off the previous note before each new trigger."
        : "Voicing (Polyphonic): Overlapping notes and chords ring out freely together.");

    loopFreezeToggle.setTooltip(loopFrozen
        ? "Freeze Loop (LOCKED): Replaying the captured loop window. Click to resume live physics generation."
        : "Freeze Loop (LIVE): Click to freeze the last captured bars into a repeatable MIDI loop.");
    clearLoopButton.setTooltip("Clear Buffer: Erases the rolling loop capture memory and resumes live generation.");

    for (auto& wg : wallGroups)
    {
        wg.enableButton.setTooltip(wg.title + ": Mute or enable MIDI triggering when balls bounce off this wall.");
        wg.octaveBox.setTooltip(wg.title + " Octave: Transposes this wall's keyboard from -2 to +2 octaves relative to Base Octave.");
        wg.orderBox.setTooltip(wg.title + " Key Order: Choose ascending (Low->Hi), descending (Hi->Low), or symmetrical Center-Out pitch mapping.");
        wg.allKeysButton.setTooltip(wg.title + " All Keys: Enable every note key along this wall.");
        wg.triadKeysButton.setTooltip(wg.title + " Triad Mask: Enable alternating chordal scale degrees (1-3-5-7) along this wall.");
    }
}

/** Renders the static walnut cheeks, brushed steel faceplate, screws, and nameplate at Retina backing scale. */
void SEQLensAudioProcessorEditor::rebuildChassisBackground(float backingScale)
{
    const auto full = getLocalBounds();
    if (full.getWidth() <= 0 || full.getHeight() <= 0)
        return;

    const float scale = juce::jlimit(1.0f, 3.0f, backingScale);
    chassisBgScale = scale;
    const int pxW = juce::jmax(1, juce::roundToInt(static_cast<float>(full.getWidth()) * scale));
    const int pxH = juce::jmax(1, juce::roundToInt(static_cast<float>(full.getHeight()) * scale));

    chassisBgCache = juce::Image(juce::Image::RGB, pxW, pxH, false);
    juce::Graphics g(chassisBgCache);
    g.addTransform(juce::AffineTransform::scale(scale));

    const int cheekW = 24;
    AnalogLookAndFeel::drawWalnutSideCheek(g, full.withWidth(cheekW), true);
    AnalogLookAndFeel::drawWalnutSideCheek(g, full.withLeft(full.getRight() - cheekW), false);

    const auto plate = full.reduced(cheekW, 0);
    AnalogLookAndFeel::drawBrushedSteelFaceplate(g, plate);

    // Corner machined chassis screws
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getX() + 13), 15.0f, 5.2f);
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getRight() - 13), 15.0f, 5.2f);
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getX() + 13), static_cast<float>(plate.getBottom() - 15), 5.2f);
    AnalogLookAndFeel::drawChassisScrew(g, static_cast<float>(plate.getRight() - 13), static_cast<float>(plate.getBottom() - 15), 5.2f);

    // Top engraved SEQ LENS / DAZ CORP nameplate
    g.setColour(juce::Colour(0xff1b1d20));
    g.setFont(AnalogLookAndFeel::makeSansFont(24.0f, juce::Font::bold));
    g.drawText("SEQ LENS", plate.getX() + 28, 12, 150, 28, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff494e55));
    g.setFont(AnalogLookAndFeel::makeMonoFont(11.0f, juce::Font::bold));
    g.drawText("DAZ CORP", plate.getX() + 162, 19, 120, 18, juce::Justification::centredLeft);

    // Header bottom engraved divider
    g.setColour(juce::Colour(0xff8c929a));
    g.drawHorizontalLine(headerDividerY, static_cast<float>(plate.getX() + 18), static_cast<float>(plate.getRight() - 18));
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawHorizontalLine(headerDividerY + 1, static_cast<float>(plate.getX() + 18), static_cast<float>(plate.getRight() - 18));
}

void SEQLensAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float currentScale = juce::jlimit(1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int expectedW = juce::jmax(1, juce::roundToInt(static_cast<float>(getWidth()) * currentScale));
    const int expectedH = juce::jmax(1, juce::roundToInt(static_cast<float>(getHeight()) * currentScale));

    if (chassisBgCache.isNull()
        || chassisBgCache.getWidth() != expectedW
        || chassisBgCache.getHeight() != expectedH
        || std::abs(chassisBgScale - currentScale) > 0.05f)
    {
        rebuildChassisBackground(currentScale);
    }

    if (chassisBgCache.isValid())
        g.drawImage(chassisBgCache, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);

    // Recessed Ricochet 4-Wall Perimeter Keyboards panel
    if (showRicochetPanel && !ricochetPanelBounds.isEmpty())
    {
        AnalogLookAndFeel::drawRecessedSectionPanel(
            g, ricochetPanelBounds,
            "4-WALL PERIMETER KEYBOARDS",
            "Click keys on the chamber walls above to toggle individual notes",
            24.0f);

        for (size_t i = 0; i < wallGroups.size(); ++i)
        {
            AnalogLookAndFeel::drawWallSubCard(
                g, wallCardBounds[i],
                wallGroups[i].title,
                wallGroups[i].isAmberAccent,
                wallGroups[i].enableButton.getToggleState());
        }
    }

    // Section 1 Recessed Panel
    AnalogLookAndFeel::drawRecessedSectionPanel(
        g, sec1Bounds,
        "CLOCK, PITCH QUANTIZER & PHYSICS DYNAMICS",
        {},
        30.0f);

    // Section 2 Recessed Panel (Bottom-Left)
    AnalogLookAndFeel::drawRecessedSectionPanel(
        g, sec2Bounds,
        "ARTICULATION & EXPRESSION",
        {},
        26.0f);

    if (sec2InnerDividerY > 0.0f)
    {
        g.setColour(juce::Colour(0xff9da3ab));
        g.drawHorizontalLine(static_cast<int>(sec2InnerDividerY), sec2Bounds.getX() + 10.0f, sec2Bounds.getRight() - 10.0f);
    }

    // Section 3 Recessed Panel (Bottom-Right)
    AnalogLookAndFeel::drawRecessedSectionPanel(
        g, sec3Bounds,
        "EVOLUTION, LOOP CAPTURE & BOOLEAN LOGIC",
        {},
        26.0f);

    if (sec3InnerDividerY > 0.0f)
    {
        g.setColour(juce::Colour(0xff9da3ab));
        g.drawHorizontalLine(static_cast<int>(sec3InnerDividerY), sec3Bounds.getX() + 10.0f, sec3Bounds.getRight() - 10.0f);
    }
}

void SEQLensAudioProcessorEditor::resized()
{
    const auto plate = getLocalBounds().reduced(24, 0);
    auto area = plate.reduced(18, 10);

    // 1. Top Header Bar (42px)
    auto headerRow = area.removeFromTop(38);
    headerDividerY = headerRow.getBottom() + 4;
    area.removeFromTop(10);

    if (clearRangesButton.isVisible())
    {
        clearRangesButton.setBounds(headerRow.removeFromRight(114).reduced(0, 5));
        headerRow.removeFromRight(8);
    }
    engineCombo.box.setBounds(headerRow.removeFromRight(226).reduced(0, 4));
    headerRow.removeFromRight(6);
    engineCombo.label.setBounds(headerRow.removeFromRight(80).reduced(0, 6));
    headerRow.removeFromRight(12);
    tooltipsToggle.setBounds(headerRow.removeFromRight(80).reduced(0, 6));

    // Calculate vertical heights cleanly so everything fits harmoniously
    const int availH = area.getHeight();
    const int gap = 10;
    const int wallPanelH = showRicochetPanel ? 94 : 0;
    const int chordPanelH = showChordPanel ? 124 : 0;
    const int extraGaps = (showRicochetPanel ? 1 : 0) + (showChordPanel ? 1 : 0);
    const bool compact = showRicochetPanel || showChordPanel;
    const int sec1H = juce::jlimit(126, 154, static_cast<int>(availH * (compact ? 0.205f : 0.235f)));
    const int bottomH = juce::jlimit(148, 186, static_cast<int>(availH * (compact ? 0.235f : 0.275f)));
    const int lensH = juce::jmax(176, availH - sec1H - bottomH - wallPanelH - chordPanelH - gap * (2 + extraGaps));

    // 2. Centerpiece Recessed CRT Lens Window
    lensComponent.setBounds(area.removeFromTop(lensH));
    area.removeFromTop(gap);

    // 3. Optional Ricochet 4-Wall Customizer Panel
    if (showRicochetPanel)
    {
        auto wallRect = area.removeFromTop(wallPanelH);
        ricochetPanelBounds = wallRect.toFloat();
        area.removeFromTop(gap);

        auto cardsRow = wallRect.withTrimmedTop(27).reduced(8, 5);
        const int cardGap = 8;
        const int cardW = (cardsRow.getWidth() - cardGap * 3) / 4;
        for (size_t i = 0; i < wallGroups.size(); ++i)
        {
            auto card = cardsRow.removeFromLeft(i == 3 ? cardsRow.getWidth() : cardW);
            wallCardBounds[i] = card.toFloat();
            if (i < 3)
                cardsRow.removeFromLeft(cardGap);

            auto innerCard = card.reduced(6, 4);
            auto topRow = innerCard.removeFromTop(18);
            wallGroups[i].enableButton.setBounds(topRow.removeFromRight(46));

            innerCard.removeFromTop(4);
            auto midRow = innerCard.removeFromTop(20);
            const int halfW = (midRow.getWidth() - 5) / 2;
            wallGroups[i].octaveBox.setBounds(midRow.removeFromLeft(halfW));
            midRow.removeFromLeft(5);
            wallGroups[i].orderBox.setBounds(midRow);

            innerCard.removeFromTop(4);
            auto botRow = innerCard;
            const int btnW = (botRow.getWidth() - 5) / 2;
            wallGroups[i].allKeysButton.setBounds(botRow.removeFromLeft(btnW));
            botRow.removeFromLeft(5);
            wallGroups[i].triadKeysButton.setBounds(botRow);
        }
    }
    else
    {
        ricochetPanelBounds = {};
    }

    // 3b. Optional Expandable 8/16/32-Bar Chord Progression Grid
    if (showChordPanel)
    {
        auto chordRect = area.removeFromTop(chordPanelH);
        chordTrackComponent.setBounds(chordRect);
        area.removeFromTop(gap);
    }

    // 4. Section 1: Clock, Pitch Quantizer & Physics Dynamics
    auto sec1 = area.removeFromTop(sec1H);
    sec1Bounds = sec1.toFloat();
    area.removeFromTop(gap);

    // Inline Duration / Root / Scale / Follow Chords in Section 1 Header Bar
    auto sec1Header = sec1.withHeight(30).reduced(10, 3);
    chordFollowButton.setBounds(sec1Header.removeFromRight(112));
    sec1Header.removeFromRight(8);
    scaleCombo.box.setBounds(sec1Header.removeFromRight(136));
    scaleCombo.label.setBounds(sec1Header.removeFromRight(38));
    sec1Header.removeFromRight(6);
    rootCombo.box.setBounds(sec1Header.removeFromRight(58));
    rootCombo.label.setBounds(sec1Header.removeFromRight(34));
    sec1Header.removeFromRight(6);
    durationCombo.box.setBounds(sec1Header.removeFromRight(78));
    durationCombo.label.setBounds(sec1Header.removeFromRight(52));

    // 9-Column Control Row inside Section 1
    auto sec1Body = sec1.withTrimmedTop(34).reduced(8, 4);
    const int colW = sec1Body.getWidth() / 9;

    syncDawToggle.setBounds(sec1Body.removeFromLeft(colW).reduced(4, 10));

    LabeledKnob* r1Knobs[8] = {
        &bpmKnob, &speedKnob, &noteCountKnob, &baseOctKnob,
        &octRangeKnob, &gravityKnob, &frictionKnob, &chaosKnob
    };
    for (int i = 0; i < 8; ++i)
    {
        auto cell = sec1Body.removeFromLeft(i == 7 ? sec1Body.getWidth() : colW).reduced(3, 0);
        r1Knobs[i]->label.setBounds(cell.removeFromTop(14));
        r1Knobs[i]->slider.setBounds(cell);
    }

    // 5. Bottom 2-Column Split (Section 2 Left + Section 3 Right)
    auto bottomRow = area;
    const int colGap = 12;
    const int leftW = static_cast<int>((bottomRow.getWidth() - colGap) * 0.52f);
    auto sec2 = bottomRow.removeFromLeft(leftW);
    bottomRow.removeFromLeft(colGap);
    auto sec3 = bottomRow;

    sec2Bounds = sec2.toFloat();
    sec3Bounds = sec3.toFloat();

    // Section 2: Articulation & Expression
    auto sec2Body = sec2.withTrimmedTop(30).reduced(8, 5);
    auto sec2Bottom = sec2Body.removeFromBottom(36);
    sec2InnerDividerY = static_cast<float>(sec2Bottom.getY() - 4);
    sec2Body.removeFromBottom(6);

    LabeledKnob* r2Knobs[5] = { &gateKnob, &velKnob, &velVarKnob, &ratchetProbKnob, &glideKnob };
    const int k2W = sec2Body.getWidth() / 5;
    for (int i = 0; i < 5; ++i)
    {
        auto cell = sec2Body.removeFromLeft(i == 4 ? sec2Body.getWidth() : k2W).reduced(3, 0);
        r2Knobs[i]->label.setBounds(cell.removeFromTop(14));
        r2Knobs[i]->slider.setBounds(cell);
    }

    auto sec2Controls = sec2Bottom.reduced(4, 4);
    ratchetCombo.label.setBounds(sec2Controls.removeFromLeft(66));
    sec2Controls.removeFromLeft(4);
    ratchetCombo.box.setBounds(sec2Controls.removeFromLeft(116));
    sec2Controls.removeFromLeft(18);
    accentToggle.setBounds(sec2Controls.removeFromLeft(155));

    // Section 3: Evolution, Loop Capture & Boolean Logic
    auto sec3Body = sec3.withTrimmedTop(30).reduced(8, 5);
    auto sec3Bottom = sec3Body.removeFromBottom(42);
    sec3InnerDividerY = static_cast<float>(sec3Bottom.getY() - 4);
    sec3Body.removeFromBottom(6);

    // Top half of Section 3: Mutation Knob + Looper Window + Freeze Switch + Clear Button
    {
        auto mutCell = sec3Body.removeFromLeft(94).reduced(3, 0);
        mutationKnob.label.setBounds(mutCell.removeFromTop(14));
        mutationKnob.slider.setBounds(mutCell);
    }
    sec3Body.removeFromLeft(8);
    {
        auto capCell = sec3Body.removeFromLeft(112).withSizeKeepingCentre(112, 42);
        loopBarsCombo.label.setBounds(capCell.removeFromTop(15));
        loopBarsCombo.box.setBounds(capCell.reduced(0, 1));
    }
    sec3Body.removeFromLeft(10);
    loopFreezeToggle.setBounds(sec3Body.removeFromLeft(94).reduced(2, 6));
    sec3Body.removeFromLeft(8);
    clearLoopButton.setBounds(sec3Body.removeFromLeft(juce::jmin(84, sec3Body.getWidth())).withSizeKeepingCentre(juce::jmin(84, sec3Body.getWidth()), 28));

    // Bottom half of Section 3: Logic, Gate Type, Voicing in 3 clean columns
    auto placeBottomCombo = [](LabeledCombo& c, juce::Rectangle<int> r) {
        c.label.setBounds(r.removeFromTop(14));
        c.box.setBounds(r.reduced(0, 1));
    };
    const int c3Gap = 8;
    const int c3W = (sec3Bottom.getWidth() - c3Gap * 2) / 3;
    placeBottomCombo(logicModeCombo, sec3Bottom.removeFromLeft(c3W));
    sec3Bottom.removeFromLeft(c3Gap);
    placeBottomCombo(gateTypeCombo,  sec3Bottom.removeFromLeft(c3W));
    sec3Bottom.removeFromLeft(c3Gap);
    placeBottomCombo(voicingCombo,   sec3Bottom);

    // Invalidate cached chassis image so paint() re-renders at the exact display backing scale
    chassisBgCache = {};
}

} // namespace dazcorp
