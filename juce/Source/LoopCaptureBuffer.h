/**
 * @file LoopCaptureBuffer.h
 * @brief Audio-thread-safe retrospective MIDI loop capture and mutation engine.
 *
 * Continuously records recent generated MIDI events into a fixed-capacity ring
 * buffer. When the user engages "Freeze Loop", the last N bars are copied into
 * a sorted replay buffer and looped with optional per-cycle pitch/velocity mutation.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <juce_core/juce_core.h>

namespace dazcorp {

/**
 * Single MIDI note event stored in either the rolling capture ring buffer
 * (where `beatOffset` is an absolute beat timestamp) or the frozen replay buffer
 * (where `beatOffset` is wrapped into `[0, loopLengthBeats)`).
 */
struct CapturedNoteEvent
{
    double beatOffset = 0.0;     ///< Absolute beat (history) or loop-relative beat (frozen)
    int midiNote = 60;           ///< Quantized MIDI note number (0..127)
    int velocity = 100;          ///< MIDI velocity (1..127)
    double durationBeats = 0.25; ///< Step duration in quarter-note beats
    float gatePercent = 80.0f;   ///< Effective gate length percentage
    int ratchets = 1;            ///< Number of rapid retrigger pulses
    bool glide = false;          ///< Whether portamento/legato was flagged
    bool accent = false;         ///< Whether the event was accented
    bool active = false;         ///< Slot occupancy flag
};

/**
 * Real-time audio-thread-safe MIDI Loop Capture Buffer.
 * Uses fixed-size `std::array` storage (zero dynamic allocations) so recording,
 * freezing, sorting, and replaying phrases are completely safe inside `processBlock`.
 */
class LoopCaptureBuffer
{
public:
    static constexpr size_t kMaxEvents = 256;

    /** Clears both the rolling capture history and any frozen loop phrase. */
    void reset() noexcept
    {
        for (auto& e : history)
            e.active = false;
        for (auto& e : frozen)
            e.active = false;
        writeHead = 0;
        frozenCount = 0;
        isFrozen = false;
        lastReplayPhase = -1.0;
    }

    /**
     * Appends a newly generated MIDI note into the rolling capture ring buffer.
     * Ignored while frozen so the captured phrase remains intact.
     */
    void recordEvent(double absoluteBeat,
                     int midiNote,
                     int velocity,
                     double durationBeats,
                     float gatePercent,
                     int ratchets,
                     bool glide,
                     bool accent) noexcept
    {
        if (isFrozen)
            return;

        auto& slot = history[writeHead % kMaxEvents];
        slot.beatOffset = absoluteBeat;
        slot.midiNote = midiNote;
        slot.velocity = velocity;
        slot.durationBeats = durationBeats;
        slot.gatePercent = gatePercent;
        slot.ratchets = ratchets;
        slot.glide = glide;
        slot.accent = accent;
        slot.active = true;
        writeHead = (writeHead + 1) % kMaxEvents;
    }

    /**
     * Captures all recorded events from the last `loopBars` bars relative to
     * `currentAbsoluteBeat`, normalizes their offsets into `[0, loopLengthBeats)`,
     * sorts them chronologically, and switches into frozen replay mode.
     */
    void freezeLastBars(double currentAbsoluteBeat, double loopBars) noexcept
    {
        loopLengthBeats = std::max(1.0, loopBars * 4.0);
        const double windowStart = currentAbsoluteBeat - loopLengthBeats;

        frozenCount = 0;
        for (const auto& ev : history)
        {
            if (!ev.active)
                continue;
            if (ev.beatOffset >= windowStart && ev.beatOffset <= currentAbsoluteBeat)
            {
                if (frozenCount < kMaxEvents)
                {
                    auto copy = ev;
                    copy.beatOffset = std::fmod(ev.beatOffset - windowStart, loopLengthBeats);
                    if (copy.beatOffset < 0.0)
                        copy.beatOffset += loopLengthBeats;
                    frozen[frozenCount++] = copy;
                }
            }
        }

        // Sort frozen events chronologically by beat offset for deterministic replay
        std::sort(frozen.begin(), frozen.begin() + static_cast<std::ptrdiff_t>(frozenCount),
                  [](const CapturedNoteEvent& a, const CapturedNoteEvent& b) {
                      return a.beatOffset < b.beatOffset;
                  });

        isFrozen = true;
        lastReplayPhase = -1.0;
    }

    /** Exits frozen replay mode and resumes live generative recording. */
    void unfreeze() noexcept
    {
        isFrozen = false;
        lastReplayPhase = -1.0;
    }

    /** Returns true while replaying a frozen loop phrase. */
    bool getIsFrozen() const noexcept { return isFrozen; }

    /** Returns the number of note events stored in the frozen phrase. */
    size_t getFrozenEventCount() const noexcept { return frozenCount; }

    /** Returns the number of active note events currently recorded in the rolling capture history. */
    size_t getRecordedHistoryCount() const noexcept
    {
        size_t count = 0;
        for (const auto& ev : history)
            if (ev.active)
                ++count;
        return count;
    }

    /** Returns the frozen loop length in quarter-note beats. */
    double getLoopLengthBeats() const noexcept { return loopLengthBeats; }

    /** Copies frozen loop events into a caller-supplied array (used by lookahead preview). */
    size_t copyFrozenEvents(CapturedNoteEvent* dst, size_t maxCount) const noexcept
    {
        const size_t n = std::min(frozenCount, maxCount);
        for (size_t i = 0; i < n; ++i)
            dst[i] = frozen[i];
        return n;
    }

    /**
     * Fires `onEvent` for every frozen note whose loop offset falls within the
     * interval `(prevBeat, currBeat]` (modulo `loopLengthBeats`). When the loop
     * wraps past the bar boundary and `mutationRate > 0`, gently mutates a
     * probabilistic subset of pitches and velocities via `mutatePitch`.
     */
    template <typename Callback, typename MutateFn>
    void collectReplayEvents(double prevBeat, double currBeat, float mutationRate,
                             juce::Random& rng, Callback&& onEvent, MutateFn&& mutatePitch) noexcept
    {
        if (!isFrozen || frozenCount == 0 || loopLengthBeats <= 0.0)
            return;

        double prevPhase = std::fmod(prevBeat, loopLengthBeats);
        if (prevPhase < 0.0) prevPhase += loopLengthBeats;
        double currPhase = std::fmod(currBeat, loopLengthBeats);
        if (currPhase < 0.0) currPhase += loopLengthBeats;

        const bool wrapped = currPhase < prevPhase;

        // Apply subtle evolutionary drift once per loop wrap when Mutation > 0
        if (wrapped && mutationRate > 0.001f)
        {
            for (size_t i = 0; i < frozenCount; ++i)
            {
                if (rng.nextFloat() < mutationRate * 0.45f)
                {
                    frozen[i].midiNote = mutatePitch(frozen[i].midiNote);
                    const int velDelta = rng.nextInt(juce::Range<int>(-18, 19));
                    frozen[i].velocity = juce::jlimit(24, 127, frozen[i].velocity + velDelta);
                }
            }
        }

        // Trigger all notes crossed during this transport slice
        for (size_t i = 0; i < frozenCount; ++i)
        {
            const auto& ev = frozen[i];
            if (!ev.active)
                continue;

            bool triggered = false;
            if (!wrapped)
                triggered = (ev.beatOffset > prevPhase && ev.beatOffset <= currPhase);
            else
                triggered = (ev.beatOffset > prevPhase || ev.beatOffset <= currPhase);

            if (triggered)
                onEvent(ev);
        }

        lastReplayPhase = currPhase;
    }

private:
    std::array<CapturedNoteEvent, kMaxEvents> history {};  ///< Rolling retrospective capture buffer
    std::array<CapturedNoteEvent, kMaxEvents> frozen {};   ///< Sorted frozen loop phrase
    size_t writeHead = 0;
    size_t frozenCount = 0;
    double loopLengthBeats = 8.0;
    double lastReplayPhase = -1.0;
    bool isFrozen = false;
};

} // namespace dazcorp
