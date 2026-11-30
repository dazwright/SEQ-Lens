#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace dazcorp {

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

struct ScaleDefinition
{
    const char* name;
    int numNotes;
    std::array<int, 12> intervals;
};

class ScaleQuantizer
{
public:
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
            { "Pentatonic Min",    5, { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0 } },
            { "Harmonic Minor",    7, { 0, 2, 3, 5, 7, 8, 11, 0, 0, 0, 0, 0 } },
            { "Whole Tone",        6, { 0, 2, 4, 6, 8, 10, 0, 0, 0, 0, 0, 0 } },
            { "Hirajoshi",         5, { 0, 2, 3, 7, 8, 0, 0, 0, 0, 0, 0, 0 } }
        }};
        return kScales;
    }

    static juce::StringArray getScaleNames()
    {
        juce::StringArray names;
        for (const auto& s : getScales())
            names.add(s.name);
        return names;
    }

    static juce::StringArray getRootNames()
    {
        return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    }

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

    static int quantizeNormalized(float normalized01,
                                  int rootSemitone,
                                  ScaleType scale,
                                  int baseOctave,
                                  int octaveSpan,
                                  int notePoolLimit)
    {
        const auto& defs = getScales();
        const int scaleIdx = juce::jlimit(0, static_cast<int>(ScaleType::Count) - 1, static_cast<int>(scale));
        const auto& def = defs[static_cast<size_t>(scaleIdx)];
        return quantizeWithIntervals(normalized01, rootSemitone, def.intervals.data(), def.numNotes,
                                     baseOctave, octaveSpan, notePoolLimit);
    }

    static juce::String midiToNoteName(int midiNote)
    {
        static const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int clamped = juce::jlimit(0, 127, midiNote);
        const int octave = (clamped / 12) - 1;
        return juce::String(kNames[clamped % 12]) + juce::String(octave);
    }
};

} // namespace dazcorp
