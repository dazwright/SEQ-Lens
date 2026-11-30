#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <juce_core/juce_core.h>

namespace dazcorp {

struct CapturedNoteEvent
{
    double beatOffset = 0.0;     // Offset within loop [0, loopLengthBeats)
    int midiNote = 60;
    int velocity = 100;
    double durationBeats = 0.25;
    float gatePercent = 80.0f;
    int ratchets = 1;
    bool glide = false;
    bool accent = false;
    bool active = false;
};

/**
 * Real-time audio-thread-safe MIDI Loop Capture Buffer (inspired by Cem Olcay's MuseBud).
 * Continuously records generative events in a fixed-capacity ring buffer over the last X bars.
 * When frozen (looper engaged), replays the captured phrase with optional controlled mutation.
 */
class LoopCaptureBuffer
{
public:
    static constexpr size_t kMaxEvents = 256;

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

        // Sort frozen events chronologically by beat offset
        std::sort(frozen.begin(), frozen.begin() + static_cast<std::ptrdiff_t>(frozenCount),
                  [](const CapturedNoteEvent& a, const CapturedNoteEvent& b) {
                      return a.beatOffset < b.beatOffset;
                  });

        isFrozen = true;
        lastReplayPhase = -1.0;
    }

    void unfreeze() noexcept
    {
        isFrozen = false;
        lastReplayPhase = -1.0;
    }

    bool getIsFrozen() const noexcept { return isFrozen; }
    size_t getFrozenEventCount() const noexcept { return frozenCount; }
    double getLoopLengthBeats() const noexcept { return loopLengthBeats; }

    size_t copyFrozenEvents(CapturedNoteEvent* dst, size_t maxCount) const noexcept
    {
        const size_t n = std::min(frozenCount, maxCount);
        for (size_t i = 0; i < n; ++i)
            dst[i] = frozen[i];
        return n;
    }

    /**
     * Collects all frozen events whose beatOffset lies in (prevPhase, currPhase] with wrap-around.
     * Applies per-cycle mutation probability when wrapping across bar boundary.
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
    std::array<CapturedNoteEvent, kMaxEvents> history {};
    std::array<CapturedNoteEvent, kMaxEvents> frozen {};
    size_t writeHead = 0;
    size_t frozenCount = 0;
    double loopLengthBeats = 8.0;
    double lastReplayPhase = -1.0;
    bool isFrozen = false;
};

} // namespace dazcorp
