/**
 * @file PluginProcessor.h
 * @brief Main JUCE AudioProcessor declaration for the SEQ Lens MIDI FX plugin.
 *
 * Manages the APVTS parameter tree, real-time physics stepping, DAW transport
 * synchronization, sample-accurate MIDI Note-Off/ratchet scheduling, loop capture,
 * chord progression quantization, and lock-free UI telemetry publishing.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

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

/** Queued sample-accurate MIDI Note-Off event stored in a fixed-size pool. */
struct ScheduledMidiNoteOff
{
    bool active = false;
    int midiNote = 60;
    int channel = 1;
    int64_t offSamplePosition = 0;
};

/** Queued sample-accurate ratchet retrigger hit (2x..4x bursts). */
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

/** Indices into `paramRanges` for all dials supporting right-drag random range arcs. */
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

/** Lock-free range modulation state shared between UI rotary sliders and audio thread. */
struct AtomicRangeState
{
    std::atomic<bool> active { false };
    std::atomic<float> endNormalized { 0.5f };
};

/**
 * Primary JUCE AudioProcessor implementing SEQ Lens as an AU/VST3/Standalone
 * MIDI FX generator. All real-time audio-thread paths are allocation-free.
 */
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

    /** Builds the complete APVTS parameter schema exposed to host automation. */
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;
    SequencerEngineBank& getEngineBank() noexcept { return engineBank; }
    MidiVisualFifo& getMidiVisualFifo() noexcept { return visualFifo; }
    LookaheadStateBuffer& getLookaheadStateBuffer() noexcept { return lookaheadBuffer; }
    ChordTrackBuffer& getChordTrackBuffer() noexcept { return chordTrackBuffer; }
    std::atomic<float>& getVuLevelAtomic() noexcept { return vuLevel; }
    std::atomic<bool>& getLoopFrozenAtomic() noexcept { return loopFrozenState; }
    std::atomic<double>& getBeatPositionAtomic() noexcept { return beatPositionAtomic; }
    std::atomic<int>& getCapturedNoteCountAtomic() noexcept { return capturedNoteCount; }
    std::atomic<float>& getLoopProgressAtomic() noexcept { return loopProgressAtomic; }
    uint64_t getHostStateRevision() const noexcept { return hostStateRevision.load(std::memory_order_acquire); }

    /** Updates or queries a dial's right-drag random range state (UI <-> Audio lock-free). */
    void setParamRange(RangeParamSlot slot, bool active, float endNormalized) noexcept;
    bool isParamRangeActive(RangeParamSlot slot) const noexcept;
    float getParamRangeEndNormalized(RangeParamSlot slot) const noexcept;

    /** Notifies the processor whether an editor window is open to skip lookahead copies when closed. */
    void setEditorOpen(bool open) noexcept
    {
        editorOpen.store(open, std::memory_order_relaxed);
        if (open)
            forceLookaheadPublish.store(true, std::memory_order_relaxed);
    }

    /** Signals the audio thread to clear the retrospective loop capture buffer on the next block. */
    void triggerClearLoopCapture() noexcept { clearLoopRequested.store(true, std::memory_order_relaxed); }

private:
    /** Direct raw parameter pointers cached once in the constructor to avoid string lookups on the audio thread. */
    struct CachedParams
    {
        std::atomic<float>* sequencerEngine = nullptr;
        std::atomic<float>* syncToDaw       = nullptr;
        std::atomic<float>* durationDiv     = nullptr;
        std::atomic<float>* rootNote        = nullptr;
        std::atomic<float>* scaleType       = nullptr;
        std::atomic<float>* accentMode      = nullptr;
        std::atomic<float>* ratchetCount    = nullptr;
        std::atomic<float>* mutationRate    = nullptr;
        std::atomic<float>* loopFreeze      = nullptr;
        std::atomic<float>* loopBars        = nullptr;
        std::atomic<float>* logicMode       = nullptr;
        std::atomic<float>* gateType        = nullptr;
        std::atomic<float>* voicingMode     = nullptr;

        std::array<std::atomic<float>*, 4> wallOn    {};
        std::array<std::atomic<float>*, 4> wallOct   {};
        std::array<std::atomic<float>*, 4> wallOrder {};

        std::atomic<float>* chordFollowOn   = nullptr;
        std::atomic<float>* chordGridBars   = nullptr;
        std::atomic<float>* chordMatchMode  = nullptr;

        std::array<juce::RangedAudioParameter*, static_cast<size_t>(RangeParamSlot::Count)> rangedParams {};
        std::array<std::atomic<float>*, static_cast<size_t>(RangeParamSlot::Count)> rangedRawValues {};
    };

    float sampleRangedParam(RangeParamSlot slot) noexcept;

    void emitNoteEvent(juce::MidiBuffer& midiOut,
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
                       bool fromLoop = false);

    void scheduleNoteOff(int midiNote, int channel, int64_t offSample) noexcept;
    void flushScheduledEvents(juce::MidiBuffer& midiOut, int numSamples);

    CachedParams params {};
    SequencerEngineBank engineBank;
    LoopCaptureBuffer loopBuffer;
    MidiVisualFifo visualFifo;
    LookaheadStateBuffer lookaheadBuffer;
    ChordTrackBuffer chordTrackBuffer;
    ChordTrackSnapshot audioChordCache {};
    uint64_t lookaheadRevision = 0;
    double lookaheadPublishAccumSec = 0.0;

    juce::Random rng { 0xDA2C029 };

    double currentSampleRate = 44100.0;
    int64_t totalSamplesElapsed = 0;
    double internalBeatPosition = 0.0;
    double stepAccumulatorBeats = 0.0;
    bool prevLoopToggle = false;
    bool wasHostPlaying = false;
    double lastHostPpqBeat = -1.0;
    int lastSustainedNote = -1;

    std::array<ScheduledMidiNoteOff, 64> pendingNoteOffs {};
    std::array<ScheduledRatchetHit, 64> pendingRatchets {};
    std::array<AtomicRangeState, static_cast<size_t>(RangeParamSlot::Count)> paramRanges {};

    std::atomic<float> vuLevel { 0.0f };
    std::atomic<bool> loopFrozenState { false };
    std::atomic<bool> clearLoopRequested { false };
    std::atomic<double> beatPositionAtomic { 0.0 };
    std::atomic<int> capturedNoteCount { 0 };
    std::atomic<float> loopProgressAtomic { 0.0f };
    std::atomic<uint64_t> hostStateRevision { 0 };
    std::atomic<bool> editorOpen { false };
    std::atomic<bool> forceLookaheadPublish { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SEQLensAudioProcessor)
};

} // namespace dazcorp
