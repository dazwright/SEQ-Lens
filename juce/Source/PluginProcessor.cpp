#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace dazcorp {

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
}

SEQLensAudioProcessor::SEQLensAudioProcessor()
    : AudioProcessor(BusesProperties()
#if ! JucePlugin_IsMidiEffect
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
      ),
      apvts(*this, nullptr, "SEQLensState", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout SEQLensAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::sequencerEngine, "Sequencer Engine", SequencerEngineBank::getEngineNames(), 0));
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::syncToDaw, "DAW Tempo Sync", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::tempoBpm, "Free Tempo (BPM)", juce::NormalisableRange<float>(40.0f, 240.0f, 0.1f), 118.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::speedMult, "Physics Speed", juce::NormalisableRange<float>(0.25f, 4.0f, 0.01f, 0.6f), 1.0f));

    // Duration from 1/64th notes up to 4-bar drones (MuseBud style)
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::durationDiv, "Note Duration",
        juce::StringArray{ "1/64", "1/32", "1/16", "1/16T", "1/8", "1/8T", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" }, 2));

    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::noteCount, "Number of Notes", 1, 16, 8));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::rootNote, "Root Note", ScaleQuantizer::getRootNames(), 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::scaleType, "Musical Scale", ScaleQuantizer::getScaleNames(), 2));
    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::baseOctave, "Base Octave", 1, 6, 3));
    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::octaveRange, "Octave Range", 1, 5, 2));

    // Physics Engine Modifiers
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::physicsGravity, "Gravity / Drive", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.55f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::physicsFriction, "Damping / Friction", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.22f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::physicsChaos, "Chaos / Jitter", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f));

    // Articulation & Expression
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::gateLengthPct, "Gate Length (%)", juce::NormalisableRange<float>(5.0f, 150.0f, 1.0f), 75.0f));
    p.push_back(std::make_unique<juce::AudioParameterInt>(
        ParamIDs::velocityBase, "Velocity", 1, 127, 96));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::velocityVariety, "Velocity Variety", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.28f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        ParamIDs::accentMode, "Binary Accent Mode", false));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        ParamIDs::ratchetCount, "Ratchets", juce::StringArray{ "1x (Off)", "2x", "3x", "4x" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::ratchetProb, "Ratchet Probability", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.30f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::glideAmount, "Glide / Slide", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.20f));

    // Evolution & Loop Capture
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::mutationRate, "Mutation / Evolution", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.18f));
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

    return { p.begin(), p.end() };
}

double SEQLensAudioProcessor::durationIndexToBeats(int idx) noexcept
{
    static constexpr double kTable[11] = {
        0.0625,          // 1/64
        0.125,           // 1/32
        0.25,            // 1/16
        1.0 / 6.0,       // 1/16T
        0.5,             // 1/8
        1.0 / 3.0,       // 1/8T
        1.0,             // 1/4
        2.0,             // 1/2
        4.0,             // 1 Bar
        8.0,             // 2 Bars
        16.0             // 4 Bars
    };
    return kTable[juce::jlimit(0, 10, idx)];
}

void SEQLensAudioProcessor::prepareToPlay(double sampleRate, int)
{
    currentSampleRate = std::max(8000.0, sampleRate);
    totalSamplesElapsed = 0;
    internalBeatPosition = 0.0;
    stepAccumulatorBeats = 0.0;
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

float SEQLensAudioProcessor::sampleRangedParam(RangeParamSlot slot, const char* paramId) noexcept
{
    auto* param = apvts.getParameter(paramId);
    const float base = apvts.getRawParameterValue(paramId)->load();
    const auto idx = static_cast<size_t>(slot);

    if (param == nullptr || idx >= paramRanges.size() || !paramRanges[idx].active.load(std::memory_order_relaxed))
        return base;

    const float endVal = param->convertFrom0to1(paramRanges[idx].endNormalized.load(std::memory_order_relaxed));
    const float lo = juce::jmin(base, endVal);
    const float hi = juce::jmax(base, endVal);
    if (hi - lo <= 1e-4f)
        return base;

    return lo + rng.nextFloat() * (hi - lo);
}

void SEQLensAudioProcessor::emitNoteEvent(juce::MidiBuffer& midiOut,
                                          int sampleOffset,
                                          int midiNote,
                                          int velocity,
                                          double durationBeats,
                                          float gatePercent,
                                          int ratchets,
                                          bool glide,
                                          float glideAmt,
                                          bool accent,
                                          double samplesPerBeat,
                                          bool fromLoop)
{
    const int channel = 1;
    const int clampedNote = juce::jlimit(0, 127, midiNote);
    const int clampedVel = juce::jlimit(1, 127, velocity);
    const int clampedRatchets = juce::jlimit(1, 4, ratchets);
    const bool isMonophonic = static_cast<int>(apvts.getRawParameterValue(ParamIDs::voicingMode)->load()) == 1;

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
    const bool enableGlide = glide || (glideAmt > 0.05f && rng.nextFloat() < glideAmt);
    midiOut.addEvent(juce::MidiMessage::controllerEvent(channel, 65, enableGlide ? 127 : 0), sampleOffset);
    if (enableGlide)
    {
        const int portaTime = juce::jlimit(10, 120, static_cast<int>(glideAmt * 110.0f) + 12);
        midiOut.addEvent(juce::MidiMessage::controllerEvent(channel, 5, portaTime), sampleOffset);
    }

    const double totalDurationSamples = std::max(256.0, durationBeats * samplesPerBeat);
    const float rawGate = enableGlide ? std::max(108.0f, gatePercent) : gatePercent;
    const float effectiveGate = (isMonophonic && !enableGlide) ? std::min(96.0f, rawGate) : rawGate;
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

void SEQLensAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    if (clearLoopRequested.exchange(false, std::memory_order_relaxed))
        loopBuffer.reset();

    const int engineIdx = static_cast<int>(apvts.getRawParameterValue(ParamIDs::sequencerEngine)->load());
    engineBank.setEngine(static_cast<SequencerEngineType>(engineIdx));

    engineBank.setWallConfig(0,
        apvts.getRawParameterValue(ParamIDs::wallTopOn)->load() > 0.5f,
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallTopOct)->load()),
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallTopOrder)->load()));
    engineBank.setWallConfig(1,
        apvts.getRawParameterValue(ParamIDs::wallRightOn)->load() > 0.5f,
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallRightOct)->load()),
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallRightOrder)->load()));
    engineBank.setWallConfig(2,
        apvts.getRawParameterValue(ParamIDs::wallBottomOn)->load() > 0.5f,
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallBottomOct)->load()),
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallBottomOrder)->load()));
    engineBank.setWallConfig(3,
        apvts.getRawParameterValue(ParamIDs::wallLeftOn)->load() > 0.5f,
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallLeftOct)->load()),
        static_cast<int>(apvts.getRawParameterValue(ParamIDs::wallLeftOrder)->load()));

    const bool syncDaw = apvts.getRawParameterValue(ParamIDs::syncToDaw)->load() > 0.5f;
    double bpm = static_cast<double>(sampleRangedParam(RangeParamSlot::TempoBpm, ParamIDs::tempoBpm));
    bool isTransportPlaying = true;
    bool hasHostPpq = false;
    double hostPpqBeat = 0.0;

    if (syncDaw)
    {
        if (auto* ph = getPlayHead())
        {
            if (auto pos = ph->getPosition())
            {
                if (pos->getBpm().hasValue() && *pos->getBpm() > 10.0)
                    bpm = *pos->getBpm();
                if (pos->getPpqPosition().hasValue())
                {
                    hasHostPpq = true;
                    hostPpqBeat = *pos->getPpqPosition();
                }
                isTransportPlaying = pos->getIsPlaying();
            }
        }
    }

    const float speedMul = sampleRangedParam(RangeParamSlot::SpeedMult, ParamIDs::speedMult);
    const int durIdx = static_cast<int>(apvts.getRawParameterValue(ParamIDs::durationDiv)->load());
    const double durationBeats = durationIndexToBeats(durIdx);
    const int noteCount = juce::jlimit(1, 16, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::NoteCount, ParamIDs::noteCount))));
    const int rootSemi = static_cast<int>(apvts.getRawParameterValue(ParamIDs::rootNote)->load());
    const auto scaleType = static_cast<ScaleType>(static_cast<int>(apvts.getRawParameterValue(ParamIDs::scaleType)->load()));
    const int baseOct = juce::jlimit(1, 6, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::BaseOctave, ParamIDs::baseOctave))));
    const int octSpan = juce::jlimit(1, 5, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::OctaveRange, ParamIDs::octaveRange))));

    PhysicsParameters phys {};
    phys.gravity = sampleRangedParam(RangeParamSlot::Gravity, ParamIDs::physicsGravity);
    phys.friction = sampleRangedParam(RangeParamSlot::Friction, ParamIDs::physicsFriction);
    phys.chaos = sampleRangedParam(RangeParamSlot::Chaos, ParamIDs::physicsChaos);
    phys.mutationRate = apvts.getRawParameterValue(ParamIDs::mutationRate)->load();
    phys.noteCount = noteCount;
    phys.logicMode = static_cast<LogicGateMode>(static_cast<int>(apvts.getRawParameterValue(ParamIDs::logicMode)->load()));
    phys.gateType = static_cast<GateTriggerType>(static_cast<int>(apvts.getRawParameterValue(ParamIDs::gateType)->load()));

    const float gatePct = sampleRangedParam(RangeParamSlot::GateLengthPct, ParamIDs::gateLengthPct);
    const int baseVel = juce::jlimit(1, 127, static_cast<int>(std::round(sampleRangedParam(RangeParamSlot::VelocityBase, ParamIDs::velocityBase))));
    const float velVar = sampleRangedParam(RangeParamSlot::VelocityVariety, ParamIDs::velocityVariety);
    const bool accentBinary = apvts.getRawParameterValue(ParamIDs::accentMode)->load() > 0.5f;
    const int ratchetMax = static_cast<int>(apvts.getRawParameterValue(ParamIDs::ratchetCount)->load()) + 1;
    const float ratchetProb = sampleRangedParam(RangeParamSlot::RatchetProb, ParamIDs::ratchetProb);
    const float glideAmt = sampleRangedParam(RangeParamSlot::GlideAmount, ParamIDs::glideAmount);

    const bool loopFreezeNow = apvts.getRawParameterValue(ParamIDs::loopFreeze)->load() > 0.5f;
    const int loopBarsIdx = static_cast<int>(apvts.getRawParameterValue(ParamIDs::loopBars)->load());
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
    const bool isMonophonic = static_cast<int>(apvts.getRawParameterValue(ParamIDs::voicingMode)->load()) == 1;

    ChordTrackSnapshot chordSnap = chordTrackBuffer.read();
    chordSnap.enabled = apvts.getRawParameterValue(ParamIDs::chordFollowOn)->load() > 0.5f;
    const int chordBarsIdx = static_cast<int>(apvts.getRawParameterValue(ParamIDs::chordGridBars)->load());
    chordSnap.totalBars = (chordBarsIdx == 1) ? 16 : (chordBarsIdx == 2 ? 32 : 8);
    chordSnap.chordTonesOnly = static_cast<int>(apvts.getRawParameterValue(ParamIDs::chordMatchMode)->load()) == 1;

    const double chordBeatNow = hasHostPpq ? hostPpqBeat : internalBeatPosition;

    auto publishLookahead = [&](bool running) noexcept
    {
        LookaheadSnapshot snap {};
        snap.engineState = engineBank.captureSimState();
        snap.phys = phys;
        snap.bpm = bpm;
        snap.durationBeats = durationBeats;
        snap.internalBeatPosition = internalBeatPosition;
        snap.chordBeatPosition = chordBeatNow;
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
        if (snap.isFrozen)
            snap.frozenCount = loopBuffer.copyFrozenEvents(snap.frozenEvents.data(), LookaheadSnapshot::kMaxFrozenPreview);
        snap.chordTrack = chordSnap;
        snap.revision = ++lookaheadRevision;
        lookaheadBuffer.publish(snap);
        beatPositionAtomic.store(hasHostPpq ? hostPpqBeat : internalBeatPosition, std::memory_order_relaxed);
    };

    if (!isTransportPlaying && syncDaw)
    {
        vuLevel.store(vuLevel.load(std::memory_order_relaxed) * 0.92f, std::memory_order_relaxed);
        publishLookahead(false);
        totalSamplesElapsed += static_cast<int64_t>(numSamples);
        return;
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
                const float replayGate = sampleRangedParam(RangeParamSlot::GateLengthPct, ParamIDs::gateLengthPct);
                emitNoteEvent(midiMessages, 0, ev.midiNote, ev.velocity,
                              ev.durationBeats, replayGate, ev.ratchets, ev.glide, glideAmt, ev.accent, samplesPerBeat, true);
            },
            [&](int oldNote)
            {
                const float norm = juce::jlimit(0.0f, 1.0f, static_cast<float>(oldNote - baseOct * 12) / static_cast<float>(octSpan * 12)
                                                + (rng.nextFloat() - 0.5f) * 0.25f);
                return chordSnap.quantizeForBeat(norm, chordBeatNow, rootSemi, scaleType, baseOct, octSpan, noteCount);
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
            const int midiNote = chordSnap.quantizeForBeat(
                trig.pitchNormalized, chordBeatNow, rootSemi, scaleType, effectiveBaseOct, octSpan, noteCount);

            int velocity = baseVel;
            if (accentBinary)
            {
                velocity = trig.accentHint ? juce::jlimit(1, 127, baseVel + 28)
                                           : juce::jlimit(1, 127, static_cast<int>(baseVel * 0.68f));
            }
            else
            {
                const float randSpread = (rng.nextFloat() * 2.0f - 1.0f) * velVar * 48.0f;
                const float physBoost = trig.velocityMod * 36.0f;
                velocity = juce::jlimit(14, 127, static_cast<int>(std::round(static_cast<float>(baseVel) + randSpread + physBoost)));
            }

            int activeRatchets = 1;
            if (ratchetMax > 1 && rng.nextFloat() < ratchetProb)
                activeRatchets = ratchetMax;
            else if (trig.ratchetHint > 1 && ratchetMax > 1)
                activeRatchets = std::min(ratchetMax, trig.ratchetHint);

            emitNoteEvent(midiMessages, 0, midiNote, velocity,
                          durationBeats, gatePct, activeRatchets, trig.glideHint, glideAmt, trig.accentHint, samplesPerBeat, false);

            loopBuffer.recordEvent(internalBeatPosition, midiNote, velocity,
                                   durationBeats, gatePct, activeRatchets, trig.glideHint, trig.accentHint);
        }
    }

    publishLookahead(true);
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
