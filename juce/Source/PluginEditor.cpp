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

    tooltipWindow.setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xff121619));
    tooltipWindow.setColour(juce::TooltipWindow::textColourId, juce::Colour(0xffe6ebf2));
    tooltipWindow.setColour(juce::TooltipWindow::outlineColourId, juce::Colour(0xff565f6a));

    engineCombo.box.onChange    = [this] { updateControlAvailability(); updateContextTooltips(); };
    syncDawToggle.onClick       = [this] { updateControlAvailability(); updateContextTooltips(); };
    accentToggle.onClick        = [this] { updateContextTooltips(); };
    loopFreezeToggle.onClick    = [this] { updateContextTooltips(); };
    ratchetCombo.box.onChange   = [this] { updateContextTooltips(); };
    logicModeCombo.box.onChange = [this] { updateContextTooltips(); };
    gateTypeCombo.box.onChange  = [this] { updateContextTooltips(); };
    voicingCombo.box.onChange   = [this] { updateContextTooltips(); };

    updateControlAvailability();
    updateContextTooltips();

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
        case SequencerEngineType::ReneCartesian:
            engTip   = "Vector Plane: Magnetic cursor orbits a 4x4 Cartesian pitch matrix.";
            gravTip  = "Gravity: Magnetic spring attraction pulling the cursor toward center. Right-drag for random range.";
            fricTip  = "Damping: Viscous drag calming orbital cursor velocity. Right-drag for random range.";
            chaosTip = "Chaos: Rotational curl force carving wider paths across the grid. Right-drag for random range.";
            notesTip = "Notes: Quantized scale degrees mapped across the 16 matrix cells. Right-drag for random range.";
            speedTip = "Speed: Scales cursor velocity and clock step rate. Right-drag for random range.";
            break;
        case SequencerEngineType::MarblesGravity:
            engTip   = "Galton Drop: Weighted balls fall through a pinboard into 16 pitch-memory bins.";
            gravTip  = "Gravity: Downward acceleration on falling marbles. Right-drag for random range.";
            fricTip  = "Damping: Absorbs bounce energy on peg and wall collisions. Right-drag for random range.";
            chaosTip = "Chaos: Lateral peg scatter and memory-bin overwrite probability. Right-drag for random range.";
            notesTip = "Notes: Active memory loop length and scale degree pool. Right-drag for random range.";
            speedTip = "Speed: Accelerates marble drop physics and clock playback. Right-drag for random range.";
            break;
        case SequencerEngineType::TuringOrbit:
            engTip   = "Flywheel Register: Rotating 16-bit magnetic shift register under a read head.";
            gravTip  = "Gravity (Inactive): Not used by Flywheel Register.";
            fricTip  = "Damping: Rotational stabilization pulling the flywheel toward target speed. Right-drag for random range.";
            chaosTip = "Chaos: Bit-flip mutation chance per step to evolve the locked register loop. Right-drag for random range.";
            notesTip = "Notes: Quantized scale note pool decoded from the register byte. Right-drag for random range.";
            speedTip = "Speed: Rotor angular velocity and shift-register clock speed. Right-drag for random range.";
            break;
        case SequencerEngineType::RozetaPendulum:
            engTip   = "Double Pendulum: Coupled Lagrangian two-arm pendulum triggering on center-axis crossings.";
            gravTip  = "Gravity: Gravitational pull driving faster, punchier pendulum swings. Right-drag for random range.";
            fricTip  = "Damping: Pivot friction to calm chaotic high-energy flips. Right-drag for random range.";
            chaosTip = "Chaos (Inactive): Not used by Double Pendulum — chaos emerges naturally from arm physics.";
            notesTip = "Notes: Quantized scale degrees spanned by lower bob height. Right-drag for random range.";
            speedTip = "Speed: Scales pendulum simulation speed and clock stepping. Right-drag for random range.";
            break;
        case SequencerEngineType::WotjaDrift:
            engTip   = "Gravity Flock: Eight harmonic particles drifting around six attractor wells.";
            gravTip  = "Gravity: Pull drawing particles closer to their harmonic wells. Right-drag for random range.";
            fricTip  = "Damping: Orbital drag smoothing drift velocity. Right-drag for random range.";
            chaosTip = "Chaos: Tangential swirl slingshotting particles into wider orbits. Right-drag for random range.";
            notesTip = "Notes: Scale degrees mapped vertically across the drift field. Right-drag for random range.";
            speedTip = "Speed: Multiplies particle orbital velocity and step cadence. Right-drag for random range.";
            break;
        case SequencerEngineType::SQ64Kinetic:
            engTip   = "Ballistic Rails: Four kinetic runners ricocheting between elastic bumpers.";
            gravTip  = "Gravity: Drives runner travel velocity along all four lanes. Right-drag for random range.";
            fricTip  = "Damping (Inactive): Not used by Ballistic Rails — rebounds stay elastic.";
            chaosTip = "Chaos (Inactive): Not used by Ballistic Rails — rail motion stays deterministic.";
            notesTip = "Notes: Quantized note pool distributed along the four rails. Right-drag for random range.";
            speedTip = "Speed: Scales runner speed and step rate. Right-drag for random range.";
            break;
        case SequencerEngineType::PlayChanceGrid:
            engTip   = "Ripple Tank: 4x4 elastic membrane propagating ripples across neighboring cells.";
            gravTip  = "Gravity: Membrane spring tension for faster wave propagation. Right-drag for random range.";
            fricTip  = "Damping: Wave decay rate controlling how long ripples resonate. Right-drag for random range.";
            chaosTip = "Chaos: Random cell trigger chance and wave excitation. Right-drag for random range.";
            notesTip = "Notes: Quantized scale degrees mapped to wave peak elevation. Right-drag for random range.";
            speedTip = "Speed: Scales wave propagation and step clock speed. Right-drag for random range.";
            break;
        case SequencerEngineType::HapaxVector:
            engTip   = "Lissajous Loom: Dual harmonic phase oscillators tracing continuous vector ribbons.";
            gravTip  = "Gravity: Horizontal harmonic frequency shaping pitch contour sweeps. Right-drag for random range.";
            fricTip  = "Damping (Inactive): Not used by Lissajous Loom — ribbons remain lossless.";
            chaosTip = "Chaos: Vertical harmonic tension for polyrhythmic Lissajous figures. Right-drag for random range.";
            notesTip = "Notes: Quantized note range spanned by the vector ribbon. Right-drag for random range.";
            speedTip = "Speed: Multiplies Lissajous sweep speed and step rate. Right-drag for random range.";
            break;
        case SequencerEngineType::T1Euclidean:
            engTip   = "Planetary Gears: Concentric Euclidean striker rings distributing even rhythmic pulses.";
            gravTip  = "Gravity (Inactive): Not used by Planetary Gears — Euclidean pulses are geometric.";
            fricTip  = "Damping (Inactive): Not used by Planetary Gears — gear speed stays clock-locked.";
            chaosTip = "Chaos (Inactive): Not used by Planetary Gears — pulse spacing stays exact.";
            notesTip = "Notes: Sets Euclidean cycle step count and scale degree pool. Right-drag for random range.";
            speedTip = "Speed: Multiplies gear rotation and rhythmic pulse rate. Right-drag for random range.";
            break;
        case SequencerEngineType::StochasMarkov:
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
            notesTip = "Wall Keys (Notes): Number of keys arranged along each of the 4 perimeter walls (1-16). Right-drag for random range.";
            speedTip = "Speed: Controls bouncing ball travel speed across the chamber. Right-drag for random range.";
            break;
    }

    setComboTip(engineCombo, engTip);
    setComboTip(durationCombo,
                engine == SequencerEngineType::RicochetChamber
                    ? "Note Duration: Sets held rhythmic length for each wall-impact note (1/64 to 4 Bars)."
                    : "Note Duration: Musical step division from 1/64th plucks up to 4-bar drones.");
    setComboTip(rootCombo, "Root Note: Transposes the tonal key center for quantized MIDI output.");
    setComboTip(scaleCombo, "Musical Scale: Quantizes all physics pitches into the selected musical mode.");

    syncDawToggle.setTooltip(syncDaw
        ? "DAW Tempo Sync (ON): Clock is locked to host DAW BPM and transport. Turn off to use the Tempo dial."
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
        ? "Humanize (Velocity Variety): Turn Accent Mode off for organic velocity humanization. Right-drag for random range."
        : "Humanize (Velocity Variety): Randomizes loudness around Base Velocity for expressive dynamics. Right-drag for random range.");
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
    setComboTip(loopBarsCombo, "Capture Window: Sets how many bars of recent generative MIDI output are locked when Freeze Loop is engaged.");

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
