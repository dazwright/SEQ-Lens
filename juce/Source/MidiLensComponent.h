#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SequencerEngines.h"
#include "ScaleQuantizer.h"
#include "ChordTrack.h"
#include "LoopCaptureBuffer.h"
#include <array>
#include <atomic>
#include <functional>

namespace dazcorp {

struct MidiLensEvent
{
    int midiNote = 60;
    int velocity = 100;
    float durationSeconds = 0.25f;
    float ageSeconds = 0.0f;
    int ratchets = 1;
    bool glide = false;
    bool accent = false;
    bool fromLoop = false;
    bool active = false;
};

struct UpcomingLensEvent
{
    int midiNote = 60;
    int velocity = 100;
    float offsetSeconds = 0.0f;
    float durationSeconds = 0.25f;
    int ratchets = 1;
    bool glide = false;
    bool accent = false;
    bool fromLoop = false;
};

struct LookaheadSnapshot
{
    static constexpr size_t kMaxFrozenPreview = 64;

    EngineSimState engineState {};
    PhysicsParameters phys {};
    double bpm = 118.0;
    double durationBeats = 0.25;
    double internalBeatPosition = 0.0;
    double chordBeatPosition = 0.0;
    double stepAccumulatorBeats = 0.0;
    double simTimeSec = 0.0;
    float speedMul = 1.0f;
    int noteCount = 8;
    int rootSemi = 0;
    ScaleType scaleType = ScaleType::Dorian;
    int baseOct = 3;
    int octSpan = 2;
    float gatePct = 75.0f;
    int baseVel = 96;
    float velVar = 0.28f;
    bool accentBinary = false;
    int ratchetMax = 1;
    float ratchetProb = 0.30f;
    float glideAmt = 0.20f;
    bool isMonophonic = false;
    bool isFrozen = false;
    bool isPlaying = false;
    double loopLengthBeats = 8.0;
    size_t frozenCount = 0;
    std::array<CapturedNoteEvent, kMaxFrozenPreview> frozenEvents {};
    ChordTrackSnapshot chordTrack {};
    uint64_t revision = 0;
};

/**
 * Lock-free double-buffered lookahead state snapshot passed from audio thread to GUI thread.
 */
class LookaheadStateBuffer
{
public:
    void publish(const LookaheadSnapshot& snap) noexcept
    {
        const int writeIdx = 1 - activeIndex.load(std::memory_order_relaxed);
        buffers[writeIdx] = snap;
        activeIndex.store(writeIdx, std::memory_order_release);
    }

    LookaheadSnapshot read() const noexcept
    {
        const int readIdx = activeIndex.load(std::memory_order_acquire);
        return buffers[readIdx];
    }

private:
    LookaheadSnapshot buffers[2];
    std::atomic<int> activeIndex { 0 };
};

/**
 * Lock-free ring queue passing generated MIDI events from AudioProcessor to MidiLensComponent.
 */
class MidiVisualFifo
{
public:
    static constexpr size_t kCapacity = 128;

    void push(int note, int velocity, float durSec, int ratchets, bool glide, bool accent, bool fromLoop = false) noexcept
    {
        const size_t w = writeIndex.load(std::memory_order_relaxed);
        auto& e = buffer[w % kCapacity];
        e.midiNote = note;
        e.velocity = velocity;
        e.durationSeconds = durSec;
        e.ageSeconds = 0.0f;
        e.ratchets = ratchets;
        e.glide = glide;
        e.accent = accent;
        e.fromLoop = fromLoop;
        e.active = true;
        writeIndex.store(w + 1, std::memory_order_release);
    }

    bool pop(MidiLensEvent& out) noexcept
    {
        const size_t r = readIndex.load(std::memory_order_relaxed);
        const size_t w = writeIndex.load(std::memory_order_acquire);
        if (r == w)
            return false;
        out = buffer[r % kCapacity];
        readIndex.store(r + 1, std::memory_order_release);
        return true;
    }

private:
    std::array<MidiLensEvent, kCapacity> buffer {};
    std::atomic<size_t> writeIndex { 0 };
    std::atomic<size_t> readIndex { 0 };
};

/**
 * Recessed 1970s dark-glass CRT Physics Stage, Centered Real-Time MIDI Piano-Roll Lens,
 * and Dual Calibrated Analog MIDI Panel Meters matching the SEQ Lens hardware preview.
 */
class MidiLensComponent : public juce::Component,
                          private juce::Timer
{
public:
    MidiLensComponent(SequencerEngineBank& engineBankRef,
                      MidiVisualFifo& midiFifoRef,
                      LookaheadStateBuffer& lookaheadRef,
                      std::atomic<float>& vuLevelAtomic,
                      std::atomic<bool>& loopFrozenAtomic,
                      std::function<void(float, float)> onImpulseClick);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;

private:
    struct TrailPoint
    {
        float x = 0.5f;
        float y = 0.5f;
        float alpha = 0.0f;
    };

    static constexpr size_t kTrailLen = 20;

    void timerCallback() override;
    void updatePhosphorTrails(const VisualSnapshot& snap);
    void recomputeUpcomingEvents(const LookaheadSnapshot& ctx);

    void paintPhysicsPanel(juce::Graphics& g, juce::Rectangle<float> panelBounds, const VisualSnapshot& snap);
    void paintPhysicsStage(juce::Graphics& g, juce::Rectangle<float> area, const VisualSnapshot& snap);
    void paintMidiRollPanel(juce::Graphics& g, juce::Rectangle<float> panelBounds);
    void paintMidiRoll(juce::Graphics& g, juce::Rectangle<float> area);
    void paintAnalogVu(juce::Graphics& g, juce::Rectangle<float> area, float level,
                       const juce::String& label, const juce::String& readout);

    static void drawGlowOrb(juce::Graphics& g, float x, float y, float radius, juce::Colour coreColour);
    static juce::String formatDurationLabel(double durationBeats);

    SequencerEngineBank& engineBank;
    MidiVisualFifo& midiFifo;
    LookaheadStateBuffer& lookaheadBuffer;
    std::atomic<float>& vuSource;
    std::atomic<bool>& loopFrozen;
    std::function<void(float, float)> impulseCallback;

    SequencerEngineBank lookaheadEngine;
    LookaheadSnapshot cachedCtx {};
    std::array<MidiLensEvent, 64> history {};
    size_t historyHead = 0;

    static constexpr size_t kMaxUpcoming = 48;
    std::array<UpcomingLensEvent, kMaxUpcoming> upcoming {};
    size_t upcomingCount = 0;
    float upcomingElapsedSec = 0.0f;
    int lookaheadRefreshCounter = 0;
    double cachedBpm = 118.0;
    double displaySimTimeSec = 0.0;
    bool cachedIsPlaying = false;

    // Smooth GUI-side phosphor motion trails for Vector Plane, Pendulum, Marbles, Flock & Ricochet
    int lastTrailEngine = -1;
    std::array<TrailPoint, kTrailLen> primaryTrail {};
    std::array<std::array<TrailPoint, 10>, 8> multiTrails {};

    float smoothedVu = 0.0f;
    float smoothedPitchNorm = 0.5f;
    bool hasReceivedMidi = false;
    int lastMidiNote = 60;
    int lastVelocity = 0;
    int lastRatchets = 1;
    bool lastGlide = false;
    juce::Rectangle<float> physicsStageBounds;
};

} // namespace dazcorp
