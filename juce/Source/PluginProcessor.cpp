/**
 * @file PluginProcessor.cpp
 * @brief Real-time MIDI processing, DAW playhead sync, APVTS parameter layout,
 *        note articulation/ratchet scheduling, and preset serialization for SEQ Lens.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace dazcorp {

/** Canonical APVTS string identifiers shared between Processor, Editor, and preset XML. */
namespace ParamIDs {
    static constexpr const char* sequencerEngine = "sequencerEngine";
    static constexpr const char* syncToDaw       = "syncToDaw";
    static constexpr const char* tempoBpm        = "tempoBpm";
    static constexpr const char* speedMult       = "speedMult";
    static constexpr const char* durationDiv     = "durationDiv";
    static constexpr const char* noteCount       = "noteCount";
    static constexpr const char* rootNote        = "rootNote";
    static constexpr const char* scaleType       = "scaleType";
    static constexpr const char* baseOctave      = "baseOctave";
    static constexpr const char* octaveRange     = "octaveRange";

    // Physics
    static constexpr const char* physicsGravity  = "physicsGravity";
    static constexpr const char* physicsFriction = "physicsFriction";
    static constexpr const char* physicsChaos    = "physicsChaos";

    // Articulation & Expression
    static constexpr const char* gateLengthPct   = "gateLengthPct";
    static constexpr const char* velocityBase    = "velocityBase";
    static constexpr const char* velocityVariety = "velocityVariety";
    static constexpr const char* accentMode      = "accentMode";
    static constexpr const char* ratchetCount    = "ratchetCount";
    static constexpr const char* ratchetProb     = "ratchetProb";
    static constexpr const char* glideAmount     = "glideAmount";

    // Evolution & Loop Capture
    static constexpr const char* mutationRate    = "mutationRate";
    static constexpr const char* loopFreeze      = "loopFreeze";
    static constexpr const char* loopBars        = "loopBars";
    static constexpr const char* logicMode       = "logicMode";
    static constexpr const char* gateType        = "gateType";
    static constexpr const char* voicingMode     = "voicingMode";

    // Ricochet Chamber 4-Wall Keyboards
    static constexpr const char* wallTopOn       = "wallTopOn";
    static constexpr const char* wallTopOct      = "wallTopOct";
    static constexpr const char* wallTopOrder    = "wallTopOrder";
    static constexpr const char* wallRightOn     = "wallRightOn";
    static constexpr const char* wallRightOct    = "wallRightOct";
    static constexpr const char* wallRightOrder  = "wallRightOrder";
    static constexpr const char* wallBottomOn    = "wallBottomOn";
    static constexpr const char* wallBottomOct   = "wallBottomOct";
    static constexpr const char* wallBottomOrder = "wallBottomOrder";
    static constexpr const char* wallLeftOn      = "wallLeftOn";
    static constexpr const char* wallLeftOct     = "wallLeftOct";
    static constexpr const char* wallLeftOrder   = "wallLeftOrder";

    // Chord Progression Follow
    static constexpr const char* chordFollowOn   = "chordFollowOn";
    static constexpr const char* chordGridBars   = "chordGridBars";
    static constexpr const char* chordMatchMode  = "chordMatchMode";

    // UI Preferences
    static constexpr const char* showTooltips    = "showTooltips";
}

SEQLensAudioProcessor::SEQLensAudioProcessor()
    : AudioProcessor(BusesProperties()
#if ! JucePlugin_IsMidiEffect
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
      ),
      apvts(*this, nullptr, "SEQLensState", createParameterLayout())
{
    params.sequencerEngine = apvts.getRawParameterValue(ParamIDs::sequencerEngine);
    params.syncToDaw       = apvts.getRawParameterValue(ParamIDs::syncToDaw);
    params.durationDiv     = apvts.getRawParameterValue(ParamIDs::durationDiv);
    params.rootNote        = apvts.getRawParameterValue(ParamIDs::rootNote);
    params.scaleType       = apvts.getRawParameterValue(ParamIDs::scaleType);
    params.accentMode      = apvts.getRawParameterValue(ParamIDs::accentMode);
    params.ratchetCount    = apvts.getRawParameterValue(ParamIDs::ratchetCount);
    params.mutationRate    = apvts.getRawParameterValue(ParamIDs::mutationRate);
    params.loopFreeze      = apvts.getRawParameterValue(ParamIDs::loopFreeze);
    params.loopBars        = apvts.getRawParameterValue(ParamIDs::loopBars);
    params.logicMode       = apvts.getRawParameterValue(ParamIDs::logicMode);
    params.gateType        = apvts.getRawParameterValue(ParamIDs::gateType);
    params.voicingMode     = apvts.getRawParameterValue(ParamIDs::voicingMode);

    params.wallOn    = { apvts.getRawParameterValue(ParamIDs::wallTopOn),
                         apvts.getRawParameterValue(ParamIDs::wallRightOn),
                         apvts.getRawParameterValue(ParamIDs::wallBottomOn),
                         apvts.getRawParameterValue(ParamIDs::wallLeftOn) };
    params.wallOct   = { apvts.getRawParameterValue(ParamIDs::wallTopOct),
                         apvts.getRawParameterValue(ParamIDs::wallRightOct),
                         apvts.getRawParameterValue(ParamIDs::wallBottomOct),
                         apvts.getRawParameterValue(ParamIDs::wallLeftOct) };
    params.wallOrder = { apvts.getRawParameterValue(ParamIDs::wallTopOrder),
                         apvts.getRawParameterValue(ParamIDs::wallRightOrder),
                         apvts.getRawParameterValue(ParamIDs::wallBottomOrder),
                         apvts.getRawParameterValue(ParamIDs::wallLeftOrder) };

    params.chordFollowOn   = apvts.getRawParameterValue(ParamIDs::chordFollowOn);
    params.chordGridBars   = apvts.getRawParameterValue(ParamIDs::chordGridBars);
    params.chordMatchMode  = apvts.getRawParameterValue(ParamIDs::chordMatchMode);

    static constexpr const char* kRangeParamIds[static_cast<size_t>(RangeParamSlot::Count)] = {
        ParamIDs::tempoBpm,
        ParamIDs::speedMult,
        ParamIDs::noteCount,
        ParamIDs::baseOctave,
        ParamIDs::octaveRange,
        ParamIDs::physicsGravity,
        ParamIDs::physicsFriction,
        ParamIDs::physicsChaos,
        ParamIDs::gateLengthPct,
        ParamIDs::velocityBase,
        ParamIDs::velocityVariety,
        ParamIDs::ratchetProb,
        ParamIDs::glideAmount
    };

    for (size_t i = 0; i < static_cast<size_t>(RangeParamSlot::Count); ++i)
    {
        params.rangedParams[i]    = apvts.getParameter(kRangeParamIds[i]);
        params.rangedRawValues[i] = apvts.getRawParameterValue(kRangeParamIds[i]);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout SEQLensAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    // Shared human-readable formatters used by both DAW host automation and faceplate dial value pills
    const auto pct01Attrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; })
        .withValueFromStringFunction([](const juce::String& s) {
            const float parsed = s.trim().trimCharactersAtEnd("%").getFloatValue();
            return parsed > 1.0f ? juce::jlimit(0.0f, 1.0f, parsed * 0.01f) : juce::jlimit(0.0f, 1.0f, parsed);
        });
    const auto bpmAttrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + " bpm"; });
    const auto speedAttrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) { return juce::String(v, 2) + "x"; });
    const auto gatePctAttrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + "%"; });
    const auto baseOctAttrs = juce::AudioParameterIntAttributes()
        .withStringFromValueFunction([](int v, int) { return "C" + juce::String(v); })
        .withValueFromStringFunction([](const juce::String& s) {
            return s.trim().trimCharactersAtStart("Cc").getIntValue();
        });
    const auto octRangeAttrs = juce::AudioParameterIntAttributes()
        .withStringFromValueFunction([](int v, int) { return juce::String(v) + " oct"; });

    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::sequencerEngine, "Sequencer Engine", SequencerEngineBank::getEngineNames(), 0));
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::syncToDaw, "DAW Tempo Sync", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::tempoBpm, "Free Tempo (BPM)", juce::NormalisableRange<float>(40.0f, 240.0f, 1.0f), 118.0f, bpmAttrs));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::speedMult, "Physics Speed", juce::NormalisableRange<float>(0.25f, 4.0f, 0.05f, 0.6f), 1.0f, speedAttrs));

    // Note duration from rapid 1/64th plucks up to 4-bar sustained drones
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::durationDiv, "Note Duration", ScaleQuantizer::getDurationLabels(), 2));

    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::noteCount, "Number of Notes", 1, 16, 8));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::rootNote, "Root Note", ScaleQuantizer::getRootNames(), 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::scaleType, "Musical Scale", ScaleQuantizer::getScaleNames(), 2));
    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::baseOctave, "Base Octave", 1, 6, 3, baseOctAttrs));
    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::octaveRange, "Octave Range", 1, 5, 2, octRangeAttrs));

    // Physics Engine Modifiers
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::physicsGravity, "Gravity / Drive", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.58f, pct01Attrs));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::physicsFriction, "Damping / Friction", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.20f, pct01Attrs));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::physicsChaos, "Chaos / Jitter", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.34f, pct01Attrs));

    // Articulation & Expression
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::gateLengthPct, "Gate Length (%)", juce::NormalisableRange<float>(5.0f, 150.0f, 1.0f), 78.0f, gatePctAttrs));
    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::velocityBase, "Velocity", 1, 127, 98));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::velocityVariety, "Velocity Variety", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.28f, pct01Attrs));
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::accentMode, "Binary Accent Mode", false));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::ratchetCount, "Ratchets", juce::StringArray{ "1x (Off)", "2x", "3x", "4x" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::ratchetProb, "Ratchet Probability", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.22f, pct01Attrs));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::glideAmount, "Glide / Slide", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.18f, pct01Attrs));

    // Evolution & Loop Capture
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::mutationRate, "Mutation / Evolution", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.18f, pct01Attrs));
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::loopFreeze, "Loop Capture Freeze", false));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::loopBars, "Loop Capture Bars", juce::StringArray{ "1 Bar", "2 Bars", "4 Bars", "8 Bars" }, 1));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::logicMode, "Boolean Logic Gate", juce::StringArray{ "Off", "AND", "OR", "XOR" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::gateType, "Gate Type", juce::StringArray{ "Single", "Multiple", "Hold" }, 1));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::voicingMode, "Voicing Mode", juce::StringArray{ "Polyphonic", "Monophonic" }, 0));

    // Ricochet Chamber 4-Wall Independent Keyboards
    const juce::StringArray wallOrderChoices { "Low -> High", "High -> Low", "Center-Out" };
    p.push_back(std::make_unique<juce::AudioParameterBool>(ParamIDs::wallTopOn,       "Top Wall On",        true));
    p.push_back(std::make_unique<juce::AudioParameterInt> (ParamIDs::wallTopOct,      "Top Wall Octave",    -2, 2, 1));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(ParamIDs::wallTopOrder,  "Top Wall Order",     wallOrderChoices, 0));
    p.push_back(std::make_unique<juce::AudioParameterBool>(ParamIDs::wallRightOn,     "Right Wall On",      true));
    p.push_back(std::make_unique<juce::AudioParameterInt> (ParamIDs::wallRightOct,    "Right Wall Octave",  -2, 2, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(ParamIDs::wallRightOrder,"Right Wall Order",   wallOrderChoices, 1));
    p.push_back(std::make_unique<juce::AudioParameterBool>(ParamIDs::wallBottomOn,    "Bottom Wall On",     true));
    p.push_back(std::make_unique<juce::AudioParameterInt> (ParamIDs::wallBottomOct,   "Bottom Wall Octave", -2, 2, -1));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(ParamIDs::wallBottomOrder,"Bottom Wall Order", wallOrderChoices, 0));
    p.push_back(std::make_unique<juce::AudioParameterBool>(ParamIDs::wallLeftOn,      "Left Wall On",       true));
    p.push_back(std::make_unique<juce::AudioParameterInt> (ParamIDs::wallLeftOct,     "Left Wall Octave",   -2, 2, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(ParamIDs::wallLeftOrder, "Left Wall Order",    wallOrderChoices, 0));

    // Chord Progression Follow (disabled & hidden by default)
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::chordFollowOn, "Follow Chords", false));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::chordGridBars, "Chord Grid Bars", juce::StringArray{ "8 Bars", "16 Bars", "32 Bars" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::chordMatchMode, "Chord Alignment", juce::StringArray{ "Follow Key", "Chord Tones" }, 0));

    // UI Preferences (saved with session state)
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::showTooltips, "Show Tooltips", true));

    return { p.begin(), p.end() };
}

void SEQLensAudioProcessor::prepareToPlay(double sampleRate, int)
{
    currentSampleRate = std::max(8000.0, sampleRate);
    totalSamplesElapsed = 0;
    internalBeatPosition = 0.0;
    stepAccumulatorBeats = 0.0;
    lookaheadPublishAccumSec = 0.0;
    wasHostPlaying = false;
    lastHostPpqBeat = -1.0;
    lastSustainedNote = -1;

    for (auto& o : pendingNoteOffs) o.active = false;
    for (auto& r : pendingRatchets) r.active = false;

    loopBuffer.reset();
    engineBank.resetAll();
}

void SEQLensAudioProcessor::releaseResources()
{
    for (auto& o : pendingNoteOffs) o.active = false;
    for (auto& r : pendingRatchets) r.active = false;
}

bool SEQLensAudioProcessor::isBusesLayoutSupported(const BusesLayout&) const
{
    return true;
}

void SEQLensAudioProcessor::scheduleNoteOff(int midiNote, int channel, int64_t offSample) noexcept
{
    for (auto& slot : pendingNoteOffs)
    {
        if (!slot.active)
        {
            slot.active = true;
            slot.midiNote = midiNote;
            slot.channel = channel;
            slot.offSamplePosition = offSample;
            return;
        }
    }
    // Overwrite oldest if saturated
    pendingNoteOffs[0] = { true, midiNote, channel, offSample };
}

void SEQLensAudioProcessor::setParamRange(RangeParamSlot slot, bool active, float endNormalized) noexcept
{
    const auto idx = static_cast<size_t>(slot);
    if (idx < paramRanges.size())
    {
        paramRanges[idx].endNormalized.store(juce::jlimit(0.0f, 1.0f, endNormalized), std::memory_order_relaxed);
        paramRanges[idx].active.store(active, std::memory_order_relaxed);
    }
}

bool SEQLensAudioProcessor::isParamRangeActive(RangeParamSlot slot) const noexcept
{
    const auto idx = static_cast<size_t>(slot);
    return idx < paramRanges.size() ? paramRanges[idx].active.load(std::memory_order_relaxed) : false;
}

float SEQLensAudioProcessor::getParamRangeEndNormalized(RangeParamSlot slot) const noexcept
{
    const auto idx = static_cast<size_t>(slot);
    return idx < paramRanges.size() ? paramRanges[idx].endNormalized.load(std::memory_order_relaxed) : 0.5f;
}

/**
 * Samples a ranged parameter on the audio thread: returns the exact base value
 * when no right-drag range is active, or a uniform random draw within [base, end].
 */
float SEQLensAudioProcessor::sampleRangedParam(RangeParamSlot slot) noexcept
{
    const auto idx = static_cast<size_t>(slot);
    if (idx >= paramRanges.size())
        return 0.0f;

    auto* rawVal = params.rangedRawValues[idx];
    const float base = rawVal != nullptr ? rawVal->load(std::memory_order_relaxed) : 0.0f;
    auto* param = params.rangedParams[idx];

    if (param == nullptr || !paramRanges[idx].active.load(std::memory_order_relaxed))
        return base;

    const float endVal = param->convertFrom0to1(paramRanges[idx].endNormalized.load(std::memory_order_relaxed));
    const float lo = juce::jmin(base, endVal);
    const float hi = juce::jmax(base, endVal);
    if (hi - lo <= 1e-4f)
        return base;

    return lo + rng.nextFloat() * (hi - lo);
}

/**
 * Emits a quantized MIDI Note-On, optional CC65/CC5 portamento messages,
 * monophonic voice choke Note-Offs, future ratchet retriggers, and pushes the
 * event to the lock-free visual FIFO for the Real-Time MIDI Lens.
 */
void SEQLensAudioProcessor::emitNoteEvent(juce::MidiBuffer& midiOut,
                                          int sampleOffset,
                                          int midiNote,
                                          int velocity,
                                          double durationBeats,
                                          float gatePercent,
                                          int ratchets,
                                          bool enableGlide,
                                          float glideAmt,
                                          bool accent,
                                          bool isMonophonic,
                                          double samplesPerBeat,
                                          bool fromLoop)
{
    const int channel = 1;
    const int clampedNote = juce::jlimit(0, 127, midiNote);
    const int clampedVel = juce::jlimit(1, 127, velocity);
    const int clampedRatchets = juce::jlimit(1, 4, ratchets);

    // In Monophonic mode, immediately send Note-Off for any active notes & cancel queued prior ratchets
    if (isMonophonic)
    {
        for (auto& o : pendingNoteOffs)
        {
            if (o.active)
            {
                midiOut.addEvent(juce::MidiMessage::noteOff(o.channel, o.midiNote), sampleOffset);
                o.active = false;
            }
        }
        for (auto& r : pendingRatchets)
            r.active = false;
    }

    // Send CC65 Portamento On/Off and CC5 Portamento Time for Glide / Slide
    midiOut.addEvent(juce::MidiMessage::controllerEvent(channel, 65, enableGlide ? 127 : 0), sampleOffset);
    if (enableGlide)
    {
        const int portaTime = juce::jlimit(10, 120, static_cast<int>(glideAmt * 110.0f) + 12);
        midiOut.addEvent(juce::MidiMessage::controllerEvent(channel, 5, portaTime), sampleOffset);
    }

    const double totalDurationSamples = std::max(256.0, durationBeats * samplesPerBeat);
    const float effectiveGate = computeEffectiveGatePct(gatePercent, enableGlide, isMonophonic);
    const double subStepSamples = totalDurationSamples / static_cast<double>(clampedRatchets);
    const int64_t holdSamples = static_cast<int64_t>(std::max(128.0, subStepSamples * (static_cast<double>(effectiveGate) / 100.0)));
    const int64_t absNow = totalSamplesElapsed + static_cast<int64_t>(sampleOffset);

    // Emit initial hit immediately
    midiOut.addEvent(juce::MidiMessage::noteOn(channel, clampedNote, static_cast<juce::uint8>(clampedVel)), sampleOffset);
    scheduleNoteOff(clampedNote, channel, absNow + holdSamples);

    // Queue ratchet retriggers (2x, 3x, 4x)
    for (int r = 1; r < clampedRatchets; ++r)
    {
        for (auto& slot : pendingRatchets)
        {
            if (!slot.active)
            {
                slot.active = true;
                slot.midiNote = clampedNote;
                slot.velocity = juce::jlimit(18, 127, clampedVel - r * 7);
                slot.channel = channel;
                slot.onSamplePosition = absNow + static_cast<int64_t>(std::round(subStepSamples * static_cast<double>(r)));
                slot.durationSamples = std::max<int64_t>(128, static_cast<int64_t>(subStepSamples * 0.72));
                slot.glide = enableGlide;
                slot.accent = accent;
                break;
            }
        }
    }

    lastSustainedNote = clampedNote;
    vuLevel.store(static_cast<float>(clampedVel) / 127.0f, std::memory_order_relaxed);
    visualFifo.push(clampedNote, clampedVel,
                    static_cast<float>((totalDurationSamples * (effectiveGate / 100.0)) / currentSampleRate),
                    clampedRatchets, enableGlide, accent, fromLoop);
}

/** Emits any scheduled ratchet Note-Ons and Note-Offs falling within the current audio block. */
void SEQLensAudioProcessor::flushScheduledEvents(juce::MidiBuffer& midiOut, int numSamples)
{
    const int64_t blockStart = totalSamplesElapsed;
    const int64_t blockEnd = totalSamplesElapsed + static_cast<int64_t>(numSamples);

    for (auto& r : pendingRatchets)
    {
        if (r.active && r.onSamplePosition >= blockStart && r.onSamplePosition < blockEnd)
        {
            const int offset = static_cast<int>(r.onSamplePosition - blockStart);
            midiOut.addEvent(juce::MidiMessage::noteOn(r.channel, r.midiNote, static_cast<juce::uint8>(r.velocity)), offset);
            scheduleNoteOff(r.midiNote, r.channel, r.onSamplePosition + r.durationSamples);
            vuLevel.store(static_cast<float>(r.velocity) / 127.0f, std::memory_order_relaxed);
            r.active = false;
        }
    }

    for (auto& o : pendingNoteOffs)
    {
        if (o.active && o.offSamplePosition >= blockStart && o.offSamplePosition < blockEnd)
        {
            const int offset = static_cast<int>(o.offSamplePosition - blockStart);
            midiOut.addEvent(juce::MidiMessage::noteOff(o.channel, o.midiNote), offset);
            o.active = false;
        }
    }
}

/**
 * Real-time audio/MIDI block callback:
 * 1. Syncs BPM, time signature, and bar position from the host DAW playhead.
 * 2. Steps the active physics engine or replays the frozen loop buffer.
 * 3. Quantizes pitches through the active Chord Track (or global Key Lock).
 * 4. Publishes 60fps lookahead state snapshots while an editor window is open.
 */
void SEQLensAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    if (clearLoopRequested.exchange(false, std::memory_order_relaxed))
        loopBuffer.reset();

    const int engineIdx = static_cast<int>(params.sequencerEngine->load(std::memory_order_relaxed));
    engineBank.setEngine(static_cast<SequencerEngineType>(engineIdx));

    for (size_t w = 0; w < 4; ++w)
    {
        engineBank.setWallConfig(static_cast<int>(w),
            params.wallOn[w]->load(std::memory_order_relaxed) > 0.5f,
            static_cast<int>(params.wallOct[w]->load(std::memory_order_relaxed)),
            static_cast<int>(params.wallOrder[w]->load(std::memory_order_relaxed)));
    }

    const bool syncDaw = params.syncToDaw->load(std::memory_order_relaxed) > 0.5f;
    double bpm = static_cast<double>(sampleRangedParam(RangeParamSlot::TempoBpm));
    bool isTransportPlaying = true;
    double beatsPerBar = 4.0;
    bool hasHostPpq = false;
    double hostPpqBeat = 0.0;
    bool hasHostBarPosition = false;
    double hostBarPosition = 0.0;

    // Always read DAW playhead bar/beat position when hosted so the chord grid follows the DAW timeline
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (pos->getTimeSignature().hasValue())
            {
                const auto ts = *pos->getTimeSignature();
                if (ts.numerator > 0 && ts.denominator > 0)
                    beatsPerBar = static_cast<double>(ts.numerator) * (4.0 / static_cast<double>(ts.denominator));
            }

            if (pos->getPpqPosition().hasValue())
            {
                hasHostPpq = true;
                hostPpqBeat = *pos->getPpqPosition();
            }

            // Use exact DAW barCount + bar offset when available so 4/4, 3/4, 6/8, and meter changes stay exact
            if (pos->getBarCount().hasValue() && hasHostPpq && pos->getPpqPositionOfLastBarStart().hasValue())
            {
                const double barNum = static_cast<double>(*pos->getBarCount());
                const double barFrac = juce::jlimit(
                    0.0, 0.999999,
                    (hostPpqBeat - *pos->getPpqPositionOfLastBarStart()) / std::max(0.25, beatsPerBar));
                hostBarPosition = barNum + barFrac;
                hasHostBarPosition = true;
            }
            else if (hasHostPpq)
            {
                hostBarPosition = hostPpqBeat / std::max(0.25, beatsPerBar);
                hasHostBarPosition = true;
            }

            if (hasHostBarPosition && hostBarPosition > -1e-4 && hostBarPosition < 0.0)
                hostBarPosition = 0.0;

            if (syncDaw)
            {
                if (pos->getBpm().hasValue() && *pos->getBpm() > 10.0)
                    bpm = *pos->getBpm();
                isTransportPlaying = pos->getIsPlaying();
            }
        }
    }

    const float speedMul = sampleRangedParam(RangeParamSlot::SpeedMult);
    const int durIdx = static_cast<int>(params.durationDiv->load(std::memory_order_relaxed));
    const double durationBeats = ScaleQuantizer::durationIndexToBeats(durIdx);
    const int noteCount = juce::jlimit(1, 16, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::NoteCount))));
    const int rootSemi = static_cast<int>(params.rootNote->load(std::memory_order_relaxed));
    const auto scaleType = static_cast<ScaleType>(static_cast<int>(params.scaleType->load(std::memory_order_relaxed)));
    const int baseOct = juce::jlimit(1, 6, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::BaseOctave))));
    const int octSpan = juce::jlimit(1, 5, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::OctaveRange))));

    PhysicsParameters phys {};
    phys.gravity = sampleRangedParam(RangeParamSlot::Gravity);
    phys.friction = sampleRangedParam(RangeParamSlot::Friction);
    phys.chaos = sampleRangedParam(RangeParamSlot::Chaos);
    phys.mutationRate = params.mutationRate->load(std::memory_order_relaxed);
    phys.noteCount = noteCount;
    phys.logicMode = static_cast<LogicGateMode>(static_cast<int>(params.logicMode->load(std::memory_order_relaxed)));
    phys.gateType = static_cast<GateTriggerType>(static_cast<int>(params.gateType->load(std::memory_order_relaxed)));

    const float gatePct = sampleRangedParam(RangeParamSlot::GateLengthPct);
    const int baseVel = juce::jlimit(1, 127, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::VelocityBase))));
    const float velVar = sampleRangedParam(RangeParamSlot::VelocityVariety);
    const bool accentBinary = params.accentMode->load(std::memory_order_relaxed) > 0.5f;
    const int ratchetMax = static_cast<int>(params.ratchetCount->load(std::memory_order_relaxed)) + 1;
    const float ratchetProb = sampleRangedParam(RangeParamSlot::RatchetProb);
    const float glideAmt = sampleRangedParam(RangeParamSlot::GlideAmount);

    const bool loopFreezeNow = params.loopFreeze->load(std::memory_order_relaxed) > 0.5f;
    const int loopBarsIdx = static_cast<int>(params.loopBars->load(std::memory_order_relaxed));
    static constexpr double kBarsTable[4] = { 1.0, 2.0, 4.0, 8.0 };
    const double loopBarsVal = kBarsTable[juce::jlimit(0, 3, loopBarsIdx)];

    if (loopFreezeNow != prevLoopToggle)
    {
        if (loopFreezeNow)
            loopBuffer.freezeLastBars(internalBeatPosition, loopBarsVal);
        else
            loopBuffer.unfreeze();
        prevLoopToggle = loopFreezeNow;
    }
    loopFrozenState.store(loopBuffer.getIsFrozen(), std::memory_order_relaxed);

    flushScheduledEvents(midiMessages, numSamples);

    const double samplesPerBeat = (60.0 / std::max(20.0, bpm)) * currentSampleRate;
    const double blockSeconds = static_cast<double>(numSamples) / currentSampleRate;
    const double blockBeats = static_cast<double>(numSamples) / samplesPerBeat;
    const bool isMonophonic = static_cast<int>(params.voicingMode->load(std::memory_order_relaxed)) == 1;

    const bool chordFollowOn = params.chordFollowOn->load(std::memory_order_relaxed) > 0.5f;
    const int chordBarsIdx = static_cast<int>(params.chordGridBars->load(std::memory_order_relaxed));
    const int chordGridBars = (chordBarsIdx == 1) ? 16 : (chordBarsIdx == 2 ? 32 : 8);
    const bool chordTonesOnly = static_cast<int>(params.chordMatchMode->load(std::memory_order_relaxed)) == 1;

    if (chordFollowOn)
    {
        audioChordCache = chordTrackBuffer.read();
        audioChordCache.enabled = true;
        audioChordCache.totalBars = chordGridBars;
        audioChordCache.chordTonesOnly = chordTonesOnly;
    }

    auto quantizeNote = [&](float pitchNorm, double beatPos, int effectiveBaseOct) noexcept -> int
    {
        if (chordFollowOn)
            return audioChordCache.quantizeForBeat(pitchNorm, beatPos, rootSemi, scaleType, effectiveBaseOct, octSpan, noteCount);
        return ScaleQuantizer::quantizeNormalized(pitchNorm, rootSemi, scaleType, effectiveBaseOct, octSpan, noteCount);
    };

    const double chordBeatNow = (hasHostBarPosition ? hostBarPosition : (internalBeatPosition / std::max(0.25, beatsPerBar))) * 4.0;

    auto publishLookahead = [&](bool running, double publishedChordBeat) noexcept
    {
        beatPositionAtomic.store(publishedChordBeat, std::memory_order_relaxed);
        const double loopWindowBeats = std::max(1.0, loopBarsVal * 4.0);
        double phaseBeats = std::fmod(internalBeatPosition, loopWindowBeats);
        if (phaseBeats < 0.0)
            phaseBeats += loopWindowBeats;
        loopProgressAtomic.store(static_cast<float>(phaseBeats / loopWindowBeats), std::memory_order_relaxed);
        capturedNoteCount.store(static_cast<int>(
            loopBuffer.getIsFrozen() ? loopBuffer.getFrozenEventCount() : loopBuffer.getRecordedHistoryCount()),
            std::memory_order_relaxed);
        lookaheadPublishAccumSec += blockSeconds;

        if (!editorOpen.load(std::memory_order_relaxed))
            return;

        const bool force = forceLookaheadPublish.exchange(false, std::memory_order_relaxed);
        if (!force && lookaheadPublishAccumSec < (1.0 / 60.0))
            return;

        lookaheadPublishAccumSec = 0.0;
        auto& snap = lookaheadBuffer.beginWrite();
        snap.engineState = engineBank.captureSimState();
        snap.phys = phys;
        snap.bpm = bpm;
        snap.durationBeats = durationBeats;
        snap.internalBeatPosition = internalBeatPosition;
        snap.chordBeatPosition = publishedChordBeat;
        snap.beatsPerBar = beatsPerBar;
        snap.stepAccumulatorBeats = stepAccumulatorBeats;
        snap.simTimeSec = static_cast<double>(totalSamplesElapsed) / currentSampleRate;
        snap.speedMul = speedMul;
        snap.noteCount = noteCount;
        snap.rootSemi = rootSemi;
        snap.scaleType = scaleType;
        snap.baseOct = baseOct;
        snap.octSpan = octSpan;
        snap.gatePct = gatePct;
        snap.baseVel = baseVel;
        snap.velVar = velVar;
        snap.accentBinary = accentBinary;
        snap.ratchetMax = ratchetMax;
        snap.ratchetProb = ratchetProb;
        snap.glideAmt = glideAmt;
        snap.isMonophonic = isMonophonic;
        snap.isFrozen = loopBuffer.getIsFrozen();
        snap.isPlaying = running;
        snap.loopLengthBeats = loopBuffer.getLoopLengthBeats();
        snap.frozenCount = snap.isFrozen
            ? loopBuffer.copyFrozenEvents(snap.frozenEvents.data(), LookaheadSnapshot::kMaxFrozenPreview)
            : 0;
        snap.chordFollowEnabled = chordFollowOn;
        snap.chordGridBars = chordGridBars;
        snap.chordTonesOnly = chordTonesOnly;
        snap.revision = ++lookaheadRevision;
        lookaheadBuffer.commitWrite();
    };

    if (!isTransportPlaying && syncDaw)
    {
        wasHostPlaying = false;
        if (hasHostPpq)
            lastHostPpqBeat = hostPpqBeat;
        vuLevel.store(vuLevel.load(std::memory_order_relaxed) * 0.92f, std::memory_order_relaxed);
        publishLookahead(false, chordBeatNow);
        totalSamplesElapsed += static_cast<int64_t>(numSamples);
        return;
    }

    // Align step clock cleanly when DAW starts playback or seeks/loops to a new bar (e.g. Bar 2)
    if (syncDaw && hasHostPpq)
    {
        const bool transportRestarted = !wasHostPlaying;
        const bool transportJumped = (lastHostPpqBeat >= 0.0) &&
            (std::abs(hostPpqBeat - lastHostPpqBeat) > blockBeats * 2.5 + 0.25);
        if (transportRestarted || transportJumped)
        {
            const double scaledPpq = std::max(0.0, hostPpqBeat) * static_cast<double>(speedMul);
            stepAccumulatorBeats = std::fmod(scaledPpq, durationBeats);
            if (stepAccumulatorBeats < 1e-4)
                stepAccumulatorBeats = durationBeats; // fire cleanly right on the downbeat of the start bar
        }
        lastHostPpqBeat = hostPpqBeat + blockBeats;
        wasHostPlaying = true;
    }

    engineBank.stepPhysics(static_cast<float>(blockSeconds), speedMul, phys);

    const double prevBeat = internalBeatPosition;
    internalBeatPosition += blockBeats;

    if (loopBuffer.getIsFrozen())
    {
        loopBuffer.collectReplayEvents(
            prevBeat, internalBeatPosition, phys.mutationRate, rng,
            [&](const CapturedNoteEvent& ev)
            {
                const float replayGate = sampleRangedParam(RangeParamSlot::GateLengthPct);
                const bool replayGlide = ev.glide || (glideAmt > 0.05f && rng.nextFloat() < glideAmt);
                emitNoteEvent(midiMessages, 0, ev.midiNote, ev.velocity,
                              ev.durationBeats, replayGate, ev.ratchets, replayGlide, glideAmt, ev.accent, isMonophonic, samplesPerBeat, true);
            },
            [&](int oldNote)
            {
                const float norm = juce::jlimit(0.0f, 1.0f, static_cast<float>(oldNote - baseOct * 12) / static_cast<float>(octSpan * 12)
                                                + (rng.nextFloat() - 0.5f) * 0.25f);
                return quantizeNote(norm, chordBeatNow, baseOct);
            });
    }
    else
    {
        stepAccumulatorBeats += blockBeats * static_cast<double>(speedMul);
        const bool clockTick = (stepAccumulatorBeats >= durationBeats);
        if (clockTick)
            stepAccumulatorBeats = std::fmod(stepAccumulatorBeats, durationBeats);

        const auto trig = engineBank.evaluateStep(phys, clockTick);
        if (trig.fired)
        {
            const int effectiveBaseOct = juce::jlimit(1, 6, baseOct + trig.octaveOffset);
            const int midiNote = quantizeNote(trig.pitchNormalized, chordBeatNow, effectiveBaseOct);

            const auto art = computeNoteArticulation(
                baseVel, velVar, accentBinary, trig.accentHint, trig.velocityMod,
                ratchetMax, ratchetProb, trig.ratchetHint, trig.glideHint, glideAmt,
                gatePct, isMonophonic, [this]() noexcept { return rng.nextFloat(); });

            emitNoteEvent(midiMessages, 0, midiNote, art.velocity,
                          durationBeats, gatePct, art.ratchets, art.glide, glideAmt, trig.accentHint, isMonophonic, samplesPerBeat, false);

            loopBuffer.recordEvent(internalBeatPosition, midiNote, art.velocity,
                                   durationBeats, gatePct, art.ratchets, art.glide, trig.accentHint);
        }
    }

    const double chordBeatAfterBlock = hasHostBarPosition
        ? (hostBarPosition + (blockBeats / std::max(0.25, beatsPerBar))) * 4.0
        : (internalBeatPosition / std::max(0.25, beatsPerBar)) * 4.0;
    publishLookahead(true, chordBeatAfterBlock);
    totalSamplesElapsed += static_cast<int64_t>(numSamples);
}

void SEQLensAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
    {
        auto* rangesXml = xml->createNewChildElement("ParamRanges");
        for (size_t i = 0; i < paramRanges.size(); ++i)
        {
            auto* item = rangesXml->createNewChildElement("Range");
            item->setAttribute("idx", static_cast<int>(i));
            item->setAttribute("active", paramRanges[i].active.load(std::memory_order_relaxed) ? 1 : 0);
            item->setAttribute("endNorm", static_cast<double>(paramRanges[i].endNormalized.load(std::memory_order_relaxed)));
        }
        chordTrackBuffer.writeToXml(*xml);
        copyXmlToBinary(*xml, destData);
    }
}

void SEQLensAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        if (xml->hasTagName(apvts.state.getType()))
        {
            if (auto* rangesXml = xml->getChildByName("ParamRanges"))
            {
                for (auto* item : rangesXml->getChildWithTagNameIterator("Range"))
                {
                    const int idx = item->getIntAttribute("idx", -1);
                    if (idx >= 0 && idx < static_cast<int>(paramRanges.size()))
                    {
                        paramRanges[static_cast<size_t>(idx)].active.store(item->getIntAttribute("active", 0) != 0, std::memory_order_relaxed);
                        paramRanges[static_cast<size_t>(idx)].endNormalized.store(
                            static_cast<float>(item->getDoubleAttribute("endNorm", 0.5)), std::memory_order_relaxed);
                    }
                }
            }
            chordTrackBuffer.readFromXml(*xml);
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            hostStateRevision.fetch_add(1, std::memory_order_release);
        }
    }
}

juce::AudioProcessorEditor* SEQLensAudioProcessor::createEditor()
{
    return new SEQLensAudioProcessorEditor(*this);
}

} // namespace dazcorp

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new dazcorp::SEQLensAudioProcessor();
}
