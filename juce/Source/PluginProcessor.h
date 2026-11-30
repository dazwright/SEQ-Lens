#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ScaleQuantizer.h"
#include "ChordTrack.h"
#include "LoopCaptureBuffer.h"
#include "SequencerEngines.h"
#include "MidiLensComponent.h"
#include <array>
#include <atomic>

namespace dazcorp {

struct ScheduledMidiNoteOff
{
    bool active = false;
    int midiNote = 60;
    int channel = 1;
    int64_t offSamplePosition = 0;
};

struct ScheduledRatchetHit
{
    bool active = false;
    int midiNote = 60;
    int velocity = 100;
    int channel = 1;
    int64_t onSamplePosition = 0;
    int64_t durationSamples = 2000;
    bool glide = false;
    bool accent = false;
};

enum class RangeParamSlot : int
{
    TempoBpm = 0,
    SpeedMult,
    NoteCount,
    BaseOctave,
    OctaveRange,
    Gravity,
    Friction,
    Chaos,
    GateLengthPct,
    VelocityBase,
    VelocityVariety,
    RatchetProb,
    GlideAmount,
    Count
};

struct AtomicRangeState
{
    std::atomic<bool> active { false };
    std::atomic<float> endNormalized { 0.5f };
};

class SEQLensAudioProcessor : public juce::AudioProcessor
{
public:
    SEQLensAudioProcessor();
    ~SEQLensAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SEQ Lens"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;
    SequencerEngineBank& getEngineBank() noexcept { return engineBank; }
    MidiVisualFifo& getMidiVisualFifo() noexcept { return visualFifo; }
    LookaheadStateBuffer& getLookaheadStateBuffer() noexcept { return lookaheadBuffer; }
    ChordTrackBuffer& getChordTrackBuffer() noexcept { return chordTrackBuffer; }
    std::atomic<float>& getVuLevelAtomic() noexcept { return vuLevel; }
    std::atomic<bool>& getLoopFrozenAtomic() noexcept { return loopFrozenState; }
    std::atomic<double>& getBeatPositionAtomic() noexcept { return beatPositionAtomic; }

    void setParamRange(RangeParamSlot slot, bool active, float endNormalized) noexcept;
    bool isParamRangeActive(RangeParamSlot slot) const noexcept;
    float getParamRangeEndNormalized(RangeParamSlot slot) const noexcept;

    void triggerClearLoopCapture() noexcept { clearLoopRequested.store(true, std::memory_order_relaxed); }

private:
    static double durationIndexToBeats(int idx) noexcept;
    float sampleRangedParam(RangeParamSlot slot, const char* paramId) noexcept;

    void emitNoteEvent(juce::MidiBuffer& midiOut,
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
                       bool fromLoop = false);

    void scheduleNoteOff(int midiNote, int channel, int64_t offSample) noexcept;
    void flushScheduledEvents(juce::MidiBuffer& midiOut, int numSamples);

    SequencerEngineBank engineBank;
    LoopCaptureBuffer loopBuffer;
    MidiVisualFifo visualFifo;
    LookaheadStateBuffer lookaheadBuffer;
    ChordTrackBuffer chordTrackBuffer;
    uint64_t lookaheadRevision = 0;

    juce::Random rng { 0xDA2C029 };

    double currentSampleRate = 44100.0;
    int64_t totalSamplesElapsed = 0;
    double internalBeatPosition = 0.0;
    double stepAccumulatorBeats = 0.0;
    bool prevLoopToggle = false;
    int lastSustainedNote = -1;

    std::array<ScheduledMidiNoteOff, 64> pendingNoteOffs {};
    std::array<ScheduledRatchetHit, 64> pendingRatchets {};
    std::array<AtomicRangeState, static_cast<size_t>(RangeParamSlot::Count)> paramRanges {};

    std::atomic<float> vuLevel { 0.0f };
    std::atomic<bool> loopFrozenState { false };
    std::atomic<bool> clearLoopRequested { false };
    std::atomic<double> beatPositionAtomic { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SEQLensAudioProcessor)
};

} // namespace dazcorp
