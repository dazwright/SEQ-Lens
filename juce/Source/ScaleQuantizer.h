/**
 * @file ScaleQuantizer.h
 * @brief Musical scale tables, note duration mappings, pitch quantization, and
 *        shared deterministic articulation helpers for SEQ Lens.
 *
 * All audio-thread functions in this header are allocation-free and `noexcept`
 * so both the real-time MIDI processor and the lookahead piano-roll preview
 * produce identical musical pitches, velocities, ratchets, and gate lengths.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace dazcorp {

/**
 * Enumerates all musical scales supported by the SEQ Lens Key Lock and
 * Chord Track fallback quantizer. Values match the APVTS "scaleType" choice index.
 */
enum class ScaleType : int
{
    Chromatic = 0,
    Major,
    NaturalMinor,
    Dorian,
    Phrygian,
    Lydian,
    Mixolydian,
    MajorPentatonic,
    MinorPentatonic,
    HarmonicMinor,
    WholeTone,
    Hirajoshi,
    Count
};

/** Fixed-capacity scale table entry (semitone offsets from tonic 0..11). */
struct ScaleDefinition
{
    const char* name;               ///< Display label shown in the Scale ComboBox
    int numNotes;                   ///< Active number of entries in `intervals`
    std::array<int, 12> intervals;  ///< Ascending semitone offsets within one octave
};

/**
 * Stateless utility class providing musical scale definitions, beat duration
 * lookups, and zero-allocation pitch quantization from normalized [0, 1] values.
 */
class ScaleQuantizer
{
public:
    /** Returns the static table of all 12 built-in musical scale definitions. */
    static const std::array<ScaleDefinition, static_cast<size_t>(ScaleType::Count)>& getScales()
    {
        static const std::array<ScaleDefinition, static_cast<size_t>(ScaleType::Count)> kScales = {{
            { "Chromatic",        12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
            { "Major (Ionian)",    7, { 0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0 } },
            { "Natural Minor",     7, { 0, 2, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0 } },
            { "Dorian",            7, { 0, 2, 3, 5, 7, 9, 10, 0, 0, 0, 0, 0 } },
            { "Phrygian",          7, { 0, 1, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0 } },
            { "Lydian",            7, { 0, 2, 4, 6, 7, 9, 11, 0, 0, 0, 0, 0 } },
            { "Mixolydian",        7, { 0, 2, 4, 5, 7, 9, 10, 0, 0, 0, 0, 0 } },
            { "Pentatonic Maj",    5, { 0, 2, 4, 7, 9, 0, 0, 0, 0, 0, 0, 0 } },
            { "Pentatonic Min",    5, { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0 } },
            { "Harmonic Minor",    7, { 0, 2, 3, 5, 7, 8, 11, 0, 0, 0, 0, 0 } },
            { "Whole Tone",        6, { 0, 2, 4, 6, 8, 10, 0, 0, 0, 0, 0, 0 } },
            { "Hirajoshi",         5, { 0, 2, 3, 7, 8, 0, 0, 0, 0, 0, 0, 0 } }
        }};
        return kScales;
    }

    /** Pitch class spellings using sharps (indexed by semitone 0 = C .. 11 = B). */
    static constexpr const char* kSharpNoteNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };

    /** Pitch class spellings using flats (used when formatting flat-side chords). */
    static constexpr const char* kFlatNoteNames[12] = {
        "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"
    };

    /** UI labels for the 11 clock-synced step/note duration divisions. */
    static constexpr const char* kDurationLabels[11] = {
        "1/64", "1/32", "1/16", "1/16T", "1/8", "1/8T", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars"
    };

    /** Beat lengths (quarter note = 1.0) corresponding to `kDurationLabels`. */
    static constexpr double kDurationBeats[11] = {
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

    /** Returns all scale display names for populating JUCE ComboBoxes / APVTS choices. */
    static juce::StringArray getScaleNames()
    {
        juce::StringArray names;
        for (const auto& s : getScales())
            names.add(s.name);
        return names;
    }

    /** Returns the 12 chromatic root note names ("C" through "B"). */
    static juce::StringArray getRootNames()
    {
        juce::StringArray names;
        for (const char* n : kSharpNoteNames)
            names.add(n);
        return names;
    }

    /** Returns all 11 note duration choice labels for APVTS parameters. */
    static juce::StringArray getDurationLabels()
    {
        juce::StringArray names;
        for (const char* d : kDurationLabels)
            names.add(d);
        return names;
    }

    /** Converts a duration APVTS choice index (0..10) into quarter-note beats. */
    static double durationIndexToBeats(int idx) noexcept
    {
        return kDurationBeats[juce::jlimit(0, 10, idx)];
    }

    /** Returns the nearest human-readable division label for an arbitrary beat length. */
    static const char* formatDurationLabel(double beats) noexcept
    {
        if (beats <= 0.08)  return kDurationLabels[0];
        if (beats <= 0.14)  return kDurationLabels[1];
        if (beats <= 0.20)  return kDurationLabels[3];
        if (beats <= 0.30)  return kDurationLabels[2];
        if (beats <= 0.40)  return kDurationLabels[5];
        if (beats <= 0.65)  return kDurationLabels[4];
        if (beats <= 1.25)  return kDurationLabels[6];
        if (beats <= 2.50)  return kDurationLabels[7];
        if (beats <= 5.00)  return kDurationLabels[8];
        if (beats <= 10.0)  return kDurationLabels[9];
        return kDurationLabels[10];
    }

    /**
     * Maps a normalized physics value [0, 1] onto an explicit array of pitch intervals.
     *
     * Builds a stack-allocated candidate list spanning `octaveSpan` octaves above
     * `baseOctave`, then subsamples evenly when `notePoolLimit` restricts the total
     * number of distinct pitches available to the sequencer.
     */
    static int quantizeWithIntervals(float normalized01,
                                     int rootSemitone,
                                     const int* intervals,
                                     int numIntervals,
                                     int baseOctave,
                                     int octaveSpan,
                                     int notePoolLimit) noexcept
    {
        if (intervals == nullptr || numIntervals <= 0)
            return 60;

        const int safeRoot = ((rootSemitone % 12) + 12) % 12;
        const int clampedSpan = juce::jlimit(1, 5, octaveSpan);
        const int clampedBase = juce::jlimit(1, 6, baseOctave);
        const int clampedPool = juce::jlimit(1, 16, notePoolLimit);

        // Build all valid MIDI notes within the requested octave window on the stack
        std::array<int, 64> candidates {};
        int count = 0;

        for (int oct = 0; oct < clampedSpan && count < 64; ++oct)
        {
            for (int i = 0; i < numIntervals && count < 64; ++i)
            {
                const int midi = (clampedBase + oct) * 12 + safeRoot + intervals[i];
                if (midi >= 0 && midi <= 127)
                    candidates[static_cast<size_t>(count++)] = midi;
            }
        }

        if (count == 0)
            return 60;

        // Pick from the active note pool, striding across the full octave span if restricted
        const int effectiveCount = std::min(count, clampedPool);
        const float clampedNorm = juce::jlimit(0.0f, 0.9999f, normalized01);
        const int poolIndex = static_cast<int>(std::floor(clampedNorm * static_cast<float>(effectiveCount)));

        int mappedIndex = poolIndex;
        if (effectiveCount < count && effectiveCount > 1)
        {
            const float stride = static_cast<float>(count - 1) / static_cast<float>(effectiveCount - 1);
            mappedIndex = juce::jlimit(0, count - 1, static_cast<int>(std::round(static_cast<float>(poolIndex) * stride)));
        }

        return candidates[static_cast<size_t>(mappedIndex)];
    }

    /** Convenience overload that looks up a built-in ScaleType before quantizing. */
    static int quantizeNormalized(float normalized01,
                                  int rootSemitone,
                                  ScaleType scale,
                                  int baseOctave,
                                  int octaveSpan,
                                  int notePoolLimit) noexcept
    {
        const auto& defs = getScales();
        const int scaleIdx = juce::jlimit(0, static_cast<int>(ScaleType::Count) - 1, static_cast<int>(scale));
        const auto& def = defs[static_cast<size_t>(scaleIdx)];
        return quantizeWithIntervals(normalized01, rootSemitone, def.intervals.data(), def.numNotes,
                                     baseOctave, octaveSpan, notePoolLimit);
    }

    /** Formats a MIDI note number (0..127) into scientific pitch notation (e.g. 60 -> "C4"). */
    static juce::String midiToNoteName(int midiNote)
    {
        const int clamped = juce::jlimit(0, 127, midiNote);
        const int octave = (clamped / 12) - 1;
        return juce::String(kSharpNoteNames[clamped % 12]) + juce::String(octave);
    }
};

/**
 * Deterministic 32-bit xorshift PRNG returning a uniform float in [0, 1).
 * Shared between physics engines and note-articulation lookahead so cloning
 * PRNG state reproduces future steps deterministically without heap allocation.
 */
inline float xorshift32NextFloat(uint32_t& state) noexcept
{
    uint32_t x = state;
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    state = (x == 0u) ? 0x5E01E45u : x;
    return static_cast<float>(state & 0x00FFFFFFu) / 16777216.0f;
}

/**
 * Computes effective gate percentage after accounting for monophonic non-overlap
 * and glide legato extension (>100% forces portamento overlap on receiving synths).
 */
inline float computeEffectiveGatePct(float gatePercent, bool enableGlide, bool isMonophonic) noexcept
{
    const float rawGate = enableGlide ? std::max(108.0f, gatePercent) : gatePercent;
    return (isMonophonic && !enableGlide) ? std::min(96.0f, rawGate) : rawGate;
}

/** Bundled per-note expression output returned by `computeNoteArticulation`. */
struct NoteArticulationResult
{
    int velocity = 96;             ///< Final MIDI velocity (1..127)
    int ratchets = 1;              ///< Number of rapid retrigger subdivisions (1..4)
    bool glide = false;            ///< True when legato overlap / CC65 portamento triggers
    float effectiveGatePct = 75.0f;///< Final gate percentage after glide & mono clamping
};

/**
 * Single source of truth for per-note velocity, ratchet count, glide flag, and
 * gate calculation. Invoked by both the real-time MIDI processor and the
 * lookahead piano-roll preview so what you see matches what plays.
 */
template <typename RandFloatFn>
inline NoteArticulationResult computeNoteArticulation(int baseVel,
                                                      float velVar,
                                                      bool accentBinary,
                                                      bool accentHint,
                                                      float velocityMod,
                                                      int ratchetMax,
                                                      float ratchetProb,
                                                      int ratchetHint,
                                                      bool glideHint,
                                                      float glideAmt,
                                                      float gatePct,
                                                      bool isMonophonic,
                                                      RandFloatFn&& nextRand01) noexcept
{
    NoteArticulationResult res {};
    if (accentBinary)
    {
        // Classic 2-level accent mode (loud accented hits vs. softer ghost notes)
        res.velocity = accentHint ? juce::jlimit(1, 127, baseVel + 28)
                                  : juce::jlimit(1, 127, static_cast<int>(baseVel * 0.68f));
    }
    else
    {
        // Continuous velocity driven by base level, random humanization, and physics energy
        const float randSpread = (nextRand01() * 2.0f - 1.0f) * velVar * 48.0f;
        const float physBoost = velocityMod * 36.0f;
        res.velocity = juce::jlimit(14, 127, static_cast<int>(std::round(static_cast<float>(baseVel) + randSpread + physBoost)));
    }

    // Apply ratchets via probability roll or engine-supplied collision hint
    res.ratchets = 1;
    if (ratchetMax > 1 && nextRand01() < ratchetProb)
        res.ratchets = ratchetMax;
    else if (ratchetHint > 1 && ratchetMax > 1)
        res.ratchets = std::min(ratchetMax, ratchetHint);

    // Apply legato/portamento glide from engine hint or probability knob
    res.glide = glideHint || (glideAmt > 0.05f && nextRand01() < glideAmt);
    res.effectiveGatePct = computeEffectiveGatePct(gatePct, res.glide, isMonophonic);
    return res;
}

} // namespace dazcorp
