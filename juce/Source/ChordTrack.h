/**
 * @file ChordTrack.h
 * @brief Chord symbol parser, 17 transposable popular chord progression presets,
 *        lock-free audio-thread chord track buffer, and interactive 8/16/32-bar
 *        Chord Progression Grid JUCE UI component.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "AnalogLookAndFeel.h"
#include "ScaleQuantizer.h"
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <vector>

namespace dazcorp {

/**
 * Harmonic breakdown produced by `parseChordSymbol`.
 * Supplies both the exact chord-tone intervals (for "Chord Tones" mode) and the
 * best-fitting modal scale intervals (for "Follow Key" mode).
 */
struct ParsedChordInfo
{
    bool valid = false;                                                  ///< False when the input string could not be parsed
    int rootSemitone = 0;                                                ///< Root pitch class (0 = C .. 11 = B)
    int chordCount = 3;                                                  ///< Number of active entries in `chordIntervals`
    std::array<int, 8> chordIntervals { 0, 4, 7, 0, 0, 0, 0, 0 };        ///< Semitone offsets of chord tones
    int scaleCount = 7;                                                  ///< Number of active entries in `scaleIntervals`
    std::array<int, 12> scaleIntervals { 0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0 }; ///< Compatible modal scale intervals
    ScaleType suggestedScale = ScaleType::Major;                         ///< Closest built-in scale enum
};

/**
 * Parses common chord symbols (e.g., "C", "Am", "F#m7", "Bb7", "Cmaj9", "Gsus4",
 * "Dm7b5", "C/G") into root pitch class, chord tones, and matching scale intervals.
 */
inline ParsedChordInfo parseChordSymbol(const juce::String& rawName)
{
    ParsedChordInfo info {};
    const juce::String trimmed = rawName.trim();
    if (trimmed.isEmpty())
        return info;

    // Strip optional slash bass note (e.g., "C/G" -> "C")
    const int slashPos = trimmed.indexOfChar('/');
    const juce::String mainPart = (slashPos >= 0 ? trimmed.substring(0, slashPos) : trimmed).trim();
    if (mainPart.isEmpty())
        return info;

    const juce::juce_wchar c0 = juce::CharacterFunctions::toUpperCase(mainPart[0]);
    int semi = -1;
    switch (c0)
    {
        case 'C': semi = 0; break;
        case 'D': semi = 2; break;
        case 'E': semi = 4; break;
        case 'F': semi = 5; break;
        case 'G': semi = 7; break;
        case 'A': semi = 9; break;
        case 'B': semi = 11; break;
        default:  return info;
    }

    int qStart = 1;
    if (mainPart.length() > 1)
    {
        const juce::juce_wchar acc = mainPart[1];
        if (acc == '#')
        {
            semi = (semi + 1) % 12;
            qStart = 2;
        }
        else if (acc == 'b')
        {
            semi = (semi + 11) % 12;
            qStart = 2;
        }
    }

    const juce::String rawQ = mainPart.substring(qStart).removeCharacters(" \t");
    juce::String q = rawQ;
    if (rawQ == "M")
        q = "maj";
    else if (rawQ == "M7")
        q = "maj7";
    else if (rawQ == "M9")
        q = "maj9";
    else
        q = rawQ.toLowerCase();

    auto setIntervals = [&](std::initializer_list<int> cList,
                            std::initializer_list<int> sList,
                            ScaleType st,
                            bool isValid) {
        info.valid = isValid;
        info.rootSemitone = semi;
        info.chordCount = 0;
        for (int v : cList)
            if (info.chordCount < 8)
                info.chordIntervals[static_cast<size_t>(info.chordCount++)] = v;
        info.scaleCount = 0;
        for (int v : sList)
            if (info.scaleCount < 12)
                info.scaleIntervals[static_cast<size_t>(info.scaleCount++)] = v;
        info.suggestedScale = st;
    };

    if (q.isEmpty() || q == "maj")
        setIntervals({ 0, 4, 7 }, { 0, 2, 4, 5, 7, 9, 11 }, ScaleType::Major, true);
    else if (q == "m" || q == "min" || q == "-")
        setIntervals({ 0, 3, 7 }, { 0, 2, 3, 5, 7, 8, 10 }, ScaleType::NaturalMinor, true);
    else if (q == "7" || q == "dom7")
        setIntervals({ 0, 4, 7, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, ScaleType::Mixolydian, true);
    else if (q == "maj7")
        setIntervals({ 0, 4, 7, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, ScaleType::Major, true);
    else if (q == "m7" || q == "min7" || q == "-7")
        setIntervals({ 0, 3, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, ScaleType::Dorian, true);
    else if (q == "9")
        setIntervals({ 0, 2, 4, 7, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, ScaleType::Mixolydian, true);
    else if (q == "maj9")
        setIntervals({ 0, 2, 4, 7, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, ScaleType::Major, true);
    else if (q == "m9" || q == "min9")
        setIntervals({ 0, 2, 3, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, ScaleType::Dorian, true);
    else if (q == "add9")
        setIntervals({ 0, 2, 4, 7 }, { 0, 2, 4, 5, 7, 9, 11 }, ScaleType::Major, true);
    else if (q == "madd9")
        setIntervals({ 0, 2, 3, 7 }, { 0, 2, 3, 5, 7, 8, 10 }, ScaleType::NaturalMinor, true);
    else if (q == "6")
        setIntervals({ 0, 4, 7, 9 }, { 0, 2, 4, 7, 9 }, ScaleType::MajorPentatonic, true);
    else if (q == "m6")
        setIntervals({ 0, 3, 7, 9 }, { 0, 2, 3, 5, 7, 9, 10 }, ScaleType::Dorian, true);
    else if (q == "sus2")
        setIntervals({ 0, 2, 7 }, { 0, 2, 4, 7, 9 }, ScaleType::MajorPentatonic, true);
    else if (q == "sus4" || q == "sus")
        setIntervals({ 0, 5, 7 }, { 0, 2, 5, 7, 9, 10 }, ScaleType::Mixolydian, true);
    else if (q == "dim")
        setIntervals({ 0, 3, 6 }, { 0, 2, 3, 5, 6, 8, 9, 11 }, ScaleType::HarmonicMinor, true);
    else if (q == "dim7")
        setIntervals({ 0, 3, 6, 9 }, { 0, 2, 3, 5, 6, 8, 9, 11 }, ScaleType::HarmonicMinor, true);
    else if (q == "m7b5")
        setIntervals({ 0, 3, 6, 10 }, { 0, 1, 3, 5, 6, 8, 10 }, ScaleType::Phrygian, true);
    else if (q == "aug" || q == "+")
        setIntervals({ 0, 4, 8 }, { 0, 2, 4, 6, 8, 10 }, ScaleType::WholeTone, true);
    else if (q == "5")
        setIntervals({ 0, 7 }, { 0, 3, 5, 7, 10 }, ScaleType::MinorPentatonic, true);
    else if (q.startsWith("maj"))
        setIntervals({ 0, 4, 7, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, ScaleType::Major, true);
    else if (q.startsWith("min") || q.startsWith("m") || q.startsWith("-"))
        setIntervals({ 0, 3, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, ScaleType::Dorian, true);
    else if (q.contains("dim"))
        setIntervals({ 0, 3, 6 }, { 0, 2, 3, 5, 6, 8, 9, 11 }, ScaleType::HarmonicMinor, true);
    else if (q.contains("aug") || q.contains("+"))
        setIntervals({ 0, 4, 8 }, { 0, 2, 4, 6, 8, 10 }, ScaleType::WholeTone, true);
    else if (q.contains("sus2"))
        setIntervals({ 0, 2, 7 }, { 0, 2, 4, 7, 9 }, ScaleType::MajorPentatonic, true);
    else if (q.contains("sus"))
        setIntervals({ 0, 5, 7 }, { 0, 2, 5, 7, 9, 10 }, ScaleType::Mixolydian, true);
    else if (q.contains("7") || q.contains("9") || q.contains("11") || q.contains("13"))
        setIntervals({ 0, 4, 7, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, ScaleType::Mixolydian, true);
    else
        setIntervals({ 0, 4, 7 }, { 0, 2, 4, 5, 7, 9, 11 }, ScaleType::Major, false);

    return info;
}

/** Single Roman-numeral chord degree within a transposable progression preset. */
struct ProgressionStep
{
    int semitoneOffset = 0;   ///< Offset in semitones above the selected tonic
    const char* suffix = "";  ///< Chord quality suffix (e.g. "", "m", "m7", "maj7")
    int bars = 2;             ///< Default bar duration for this chord step
    bool preferFlat = false;  ///< Forces flat enharmonic spelling (e.g., Bb for bVII)
};

/** Named chord progression template grouped by musical style. */
struct ProgressionPreset
{
    const char* category = "";
    const char* roman = "";
    const char* name = "";
    bool isMinorTonic = false;
    int stepCount = 4;
    std::array<ProgressionStep, 4> steps {};
};

/** Returns the 5 category headings displayed in the Popular Progressions menu. */
inline const std::array<const char*, 5>& getChordProgressionCategories() noexcept
{
    static const std::array<const char*, 5> kCategories = {
        "Pop & Anthem",
        "Minor, Dark & Electronic",
        "Modal, Rock & Indie",
        "Jazz, Lo-Fi & Neo-Soul",
        "Andalusian Cadence"
    };
    return kCategories;
}

/** Returns all 17 built-in chord progressions, transposable to any root key. */
inline const std::array<ProgressionPreset, 17>& getChordProgressionPresets() noexcept
{
    static const std::array<ProgressionPreset, 17> kPresets = {{
        // 1. Pop & Anthem
        { "Pop & Anthem", "I - V - vi - IV", "Pop Anthem (Axis)", false, 4, {{
            { 0, "", 2, false }, { 7, "", 2, false }, { 9, "m", 2, false }, { 5, "", 2, false }
        }} },
        { "Pop & Anthem", "vi - IV - I - V", "Minor-Start Pop Loop", false, 4, {{
            { 9, "m", 2, false }, { 5, "", 2, false }, { 0, "", 2, false }, { 7, "", 2, false }
        }} },
        { "Pop & Anthem", "I - vi - IV - V", "1950s Doo-Wop", false, 4, {{
            { 0, "", 2, false }, { 9, "m", 2, false }, { 5, "", 2, false }, { 7, "", 2, false }
        }} },
        { "Pop & Anthem", "I - IV - vi - V", "Upbeat Rock / Pop", false, 4, {{
            { 0, "", 2, false }, { 5, "", 2, false }, { 9, "m", 2, false }, { 7, "", 2, false }
        }} },

        // 2. Minor, Dark & Electronic
        { "Minor, Dark & Electronic", "i - VI - III - VII", "Synthwave / Trance Epic", true, 4, {{
            { 0, "m", 2, false }, { 8, "", 2, true }, { 3, "", 2, true }, { 10, "", 2, true }
        }} },
        { "Minor, Dark & Electronic", "i - VII - VI - VII", "Driving Watchtower", true, 4, {{
            { 0, "m", 2, false }, { 10, "", 2, true }, { 8, "", 2, true }, { 10, "", 2, true }
        }} },
        { "Minor, Dark & Electronic", "i - iv - v", "Minor Blues (Natural)", true, 3, {{
            { 0, "m", 4, false }, { 5, "m", 2, false }, { 7, "m", 2, false }, { 0, "", 0, false }
        }} },
        { "Minor, Dark & Electronic", "i - iv - V", "Minor Blues (Harmonic V)", true, 3, {{
            { 0, "m", 4, false }, { 5, "m", 2, false }, { 7, "", 2, false }, { 0, "", 0, false }
        }} },
        { "Minor, Dark & Electronic", "i - VI - iv - V", "Dramatic Cinematic Minor", true, 4, {{
            { 0, "m", 2, false }, { 8, "", 2, true }, { 5, "m", 2, false }, { 7, "", 2, false }
        }} },

        // 3. Modal, Rock & Indie
        { "Modal, Rock & Indie", "I - bVII - IV - I", "Mixolydian Rock", false, 4, {{
            { 0, "", 2, false }, { 10, "", 2, true }, { 5, "", 2, false }, { 0, "", 2, false }
        }} },
        { "Modal, Rock & Indie", "I - III - IV - iv", "Bittersweet Indie (Creep)", false, 4, {{
            { 0, "", 2, false }, { 4, "", 2, false }, { 5, "", 2, false }, { 5, "m", 2, false }
        }} },
        { "Modal, Rock & Indie", "i - IV", "Dorian Groove Vamp", true, 2, {{
            { 0, "m", 2, false }, { 5, "", 2, false }, { 0, "", 0, false }, { 0, "", 0, false }
        }} },

        // 4. Jazz, Lo-Fi & Neo-Soul
        { "Jazz, Lo-Fi & Neo-Soul", "ii7 - V7 - Imaj7", "Jazz ii-V-I Cadence", false, 3, {{
            { 2, "m7", 2, false }, { 7, "7", 2, false }, { 0, "maj7", 4, false }, { 0, "", 0, false }
        }} },
        { "Jazz, Lo-Fi & Neo-Soul", "Imaj7 - vi7 - ii7 - V7", "Rhythm Changes Turnaround", false, 4, {{
            { 0, "maj7", 2, false }, { 9, "m7", 2, false }, { 2, "m7", 2, false }, { 7, "7", 2, false }
        }} },
        { "Jazz, Lo-Fi & Neo-Soul", "iv7 - bVII7 - Imaj7", "Neo-Soul Backdoor", false, 3, {{
            { 5, "m7", 2, false }, { 10, "7", 2, true }, { 0, "maj7", 4, false }, { 0, "", 0, false }
        }} },
        { "Jazz, Lo-Fi & Neo-Soul", "ii7 - V7 - iii7 - VI7", "Lo-Fi Circular Turnaround", false, 4, {{
            { 2, "m7", 2, false }, { 7, "7", 2, false }, { 4, "m7", 2, false }, { 9, "7", 2, false }
        }} },

        // 5. Andalusian Cadence
        { "Andalusian Cadence", "i - bVII - bVI - V", "Andalusian Descent", true, 4, {{
            { 0, "m", 2, false }, { 10, "", 2, true }, { 8, "", 2, true }, { 7, "", 2, false }
        }} }
    }};
    return kPresets;
}

/** Formats a chord root note using key-aware sharp/flat enharmonic spelling. */
inline juce::String formatChordNoteForKey(int tonicSemitone,
                                          int semitoneOffset,
                                          bool isMinorTonic,
                                          bool preferFlat)
{
    const int tonic = ((tonicSemitone % 12) + 12) % 12;
    const int note = (tonic + ((semitoneOffset % 12) + 12)) % 12;

    bool useSharps = false;
    if (!preferFlat)
    {
        if (isMinorTonic)
            useSharps = (tonic == 1 || tonic == 4 || tonic == 6 || tonic == 8 || tonic == 11);
        else
            useSharps = (tonic == 2 || tonic == 4 || tonic == 6 || tonic == 7 || tonic == 9 || tonic == 11);
    }

    return juce::String(useSharps ? ScaleQuantizer::kSharpNoteNames[note]
                                  : ScaleQuantizer::kFlatNoteNames[note]);
}

/** Builds a compact chord summary string (e.g. "C - G - Am - F") transposed to `rootSemitone`. */
inline juce::String buildProgressionChordSummary(const ProgressionPreset& preset, int rootSemitone)
{
    juce::String out;
    for (int i = 0; i < preset.stepCount; ++i)
    {
        if (i > 0)
            out += " - ";
        const auto& step = preset.steps[static_cast<size_t>(i)];
        out += formatChordNoteForKey(rootSemitone, step.semitoneOffset, preset.isMinorTonic, step.preferFlat);
        out += step.suffix;
    }
    return out;
}

/**
 * Fixed-size POD chord block safe for lock-free audio thread transfer.
 */
struct ChordSlot
{
    char name[16] = { 0 };
    int startBar = 0;
    int lengthBars = 2;
    bool valid = true;
    int rootSemitone = 0;
    int chordCount = 3;
    std::array<int, 8> chordIntervals { 0, 4, 7, 0, 0, 0, 0, 0 };
    int scaleCount = 7;
    std::array<int, 12> scaleIntervals { 0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0 };

    void setFromName(const juce::String& n, int sBar, int lenBars)
    {
        std::memset(name, 0, sizeof(name));
        n.trim().copyToUTF8(name, sizeof(name));
        startBar = juce::jlimit(0, 31, sBar);
        lengthBars = juce::jlimit(1, 32 - startBar, lenBars);
        const auto parsed = parseChordSymbol(juce::String(name));
        valid = parsed.valid;
        rootSemitone = parsed.rootSemitone;
        chordCount = parsed.chordCount;
        chordIntervals = parsed.chordIntervals;
        scaleCount = parsed.scaleCount;
        scaleIntervals = parsed.scaleIntervals;
    }
};

/**
 * Immutable snapshot of the complete chord progression grid for lock-free
 * audio-thread quantization and DAW-synced playhead lookup.
 */
struct ChordTrackSnapshot
{
    static constexpr int kMaxChords = 32;

    bool enabled = false;
    int totalBars = 8; // 8, 16, or 32
    bool chordTonesOnly = false;
    int count = 0;
    std::array<ChordSlot, kMaxChords> slots {};
    uint32_t revision = 0;

    /** Wraps an arbitrary DAW beat position into `[0, totalBars * 4)`. */
    double getWrappedBeat(double beatPosition) const noexcept
    {
        if (beatPosition > -1e-4 && beatPosition < 0.0)
            beatPosition = 0.0;
        const int safeBars = juce::jmax(1, totalBars);
        const double totalBeats = static_cast<double>(safeBars) * 4.0;
        double wrapped = std::fmod(beatPosition + 1e-6, totalBeats);
        if (wrapped < 0.0)
            wrapped += totalBeats;
        return wrapped;
    }

    /** Returns the 0-based active bar index `[0, totalBars - 1]` for a DAW beat position. */
    int getBarIndexForBeat(double beatPosition) const noexcept
    {
        const int safeBars = juce::jmax(1, totalBars);
        return juce::jlimit(0, safeBars - 1, static_cast<int>(std::floor(getWrappedBeat(beatPosition) * 0.25)));
    }

    /** Returns normalized [0, 1] horizontal playhead progress across the chord grid. */
    float getNormalizedPlayhead(double beatPosition) const noexcept
    {
        const double totalBeats = static_cast<double>(juce::jmax(1, totalBars)) * 4.0;
        return juce::jlimit(0.0f, 1.0f, static_cast<float>(getWrappedBeat(beatPosition) / totalBeats));
    }

    /** Returns a pointer to the chord slot covering `beatPosition`, or nullptr if empty/disabled. */
    const ChordSlot* findActiveSlot(double beatPosition) const noexcept
    {
        if (!enabled || count <= 0)
            return nullptr;
        const int barIdx = getBarIndexForBeat(beatPosition);
        for (int i = 0; i < count; ++i)
        {
            const auto& s = slots[static_cast<size_t>(i)];
            if (barIdx >= s.startBar && barIdx < s.startBar + s.lengthBars)
                return &s;
        }
        return nullptr;
    }

    /**
     * Quantizes a normalized [0, 1] physics pitch to the chord active at `beatPosition`
     * (either Chord Tones or matching modal scale), falling back to the global Key Lock
     * root/scale whenever the current bar has no chord assigned or Follow Chords is off.
     */
    int quantizeForBeat(float normalized01,
                        double beatPosition,
                        int fallbackRoot,
                        ScaleType fallbackScale,
                        int baseOctave,
                        int octaveSpan,
                        int notePoolLimit) const noexcept
    {
        if (const auto* active = findActiveSlot(beatPosition))
        {
            if (active->valid)
            {
                if (chordTonesOnly && active->chordCount > 0)
                {
                    return ScaleQuantizer::quantizeWithIntervals(
                        normalized01, active->rootSemitone,
                        active->chordIntervals.data(), active->chordCount,
                        baseOctave, octaveSpan, notePoolLimit);
                }
                if (active->scaleCount > 0)
                {
                    return ScaleQuantizer::quantizeWithIntervals(
                        normalized01, active->rootSemitone,
                        active->scaleIntervals.data(), active->scaleCount,
                        baseOctave, octaveSpan, notePoolLimit);
                }
            }
        }
        return ScaleQuantizer::quantizeNormalized(
            normalized01, fallbackRoot, fallbackScale, baseOctave, octaveSpan, notePoolLimit);
    }
};

/** Populates a ChordTrackSnapshot by tiling `preset` transposed to `rootSemitone` across `totalBars`. */
inline void populateSnapshotFromPreset(ChordTrackSnapshot& snap,
                                       const ProgressionPreset& preset,
                                       int rootSemitone,
                                       int totalBars)
{
    snap.totalBars = (totalBars == 16 || totalBars == 32) ? totalBars : 8;
    snap.count = 0;
    if (preset.stepCount <= 0)
        return;

    int cursor = 0;
    int safety = 0;
    while (cursor < snap.totalBars && snap.count < ChordTrackSnapshot::kMaxChords && safety < 64)
    {
        for (int i = 0; i < preset.stepCount; ++i)
        {
            if (cursor >= snap.totalBars || snap.count >= ChordTrackSnapshot::kMaxChords)
                break;
            const auto& step = preset.steps[static_cast<size_t>(i)];
            const int len = juce::jlimit(1, snap.totalBars - cursor, juce::jmax(1, step.bars));
            const juce::String chordName = formatChordNoteForKey(
                rootSemitone, step.semitoneOffset, preset.isMinorTonic, step.preferFlat) + step.suffix;
            snap.slots[static_cast<size_t>(snap.count++)].setFromName(chordName, cursor, len);
            cursor += len;
        }
        ++safety;
    }
}

/**
 * Lock-free double-buffered Chord Progression store shared between UI/Preset thread and Audio thread.
 */
class ChordTrackBuffer
{
public:
    ChordTrackBuffer()
    {
        ChordTrackSnapshot initial {};
        initial.enabled = false;
        initial.totalBars = 8;
        initial.chordTonesOnly = false;
        initial.count = 4;
        initial.slots[0].setFromName("Dm", 0, 2);
        initial.slots[1].setFromName("Bb", 2, 2);
        initial.slots[2].setFromName("F",  4, 2);
        initial.slots[3].setFromName("C",  6, 2);
        initial.revision = 1;
        buffers[0] = initial;
        buffers[1] = initial;
        activeIndex.store(0, std::memory_order_release);
    }

    ChordTrackSnapshot read() const noexcept
    {
        const int idx = activeIndex.load(std::memory_order_acquire);
        return buffers[idx];
    }

    void publish(ChordTrackSnapshot next) noexcept
    {
        // Keep chords sorted by startBar and clamped inside totalBars
        next.totalBars = (next.totalBars == 16 || next.totalBars == 32) ? next.totalBars : 8;
        int validCount = 0;
        for (int i = 0; i < juce::jlimit(0, ChordTrackSnapshot::kMaxChords, next.count); ++i)
        {
            auto slot = next.slots[static_cast<size_t>(i)];
            if (slot.startBar >= next.totalBars)
                continue;
            slot.lengthBars = juce::jlimit(1, next.totalBars - slot.startBar, slot.lengthBars);
            next.slots[static_cast<size_t>(validCount++)] = slot;
        }
        next.count = validCount;
        std::sort(next.slots.begin(), next.slots.begin() + next.count,
                  [](const ChordSlot& a, const ChordSlot& b) { return a.startBar < b.startBar; });

        const int curIdx = activeIndex.load(std::memory_order_acquire);
        next.revision = buffers[curIdx].revision + 1u;
        const int writeIdx = 1 - curIdx;
        buffers[writeIdx] = next;
        activeIndex.store(writeIdx, std::memory_order_release);
    }

    void writeToXml(juce::XmlElement& parentXml) const
    {
        const auto snap = read();
        auto* trackXml = parentXml.createNewChildElement("ChordTrack");
        trackXml->setAttribute("totalBars", snap.totalBars);
        for (int i = 0; i < snap.count; ++i)
        {
            const auto& s = snap.slots[static_cast<size_t>(i)];
            auto* cXml = trackXml->createNewChildElement("Chord");
            cXml->setAttribute("name", juce::String(s.name));
            cXml->setAttribute("startBar", s.startBar);
            cXml->setAttribute("lengthBars", s.lengthBars);
        }
    }

    void readFromXml(const juce::XmlElement& parentXml)
    {
        if (auto* trackXml = parentXml.getChildByName("ChordTrack"))
        {
            auto next = read();
            next.totalBars = trackXml->getIntAttribute("totalBars", 8);
            next.count = 0;
            for (auto* cXml : trackXml->getChildWithTagNameIterator("Chord"))
            {
                if (next.count >= ChordTrackSnapshot::kMaxChords)
                    break;
                const juce::String name = cXml->getStringAttribute("name", "C");
                const int startBar = cXml->getIntAttribute("startBar", 0);
                const int lenBars = cXml->getIntAttribute("lengthBars", 2);
                next.slots[static_cast<size_t>(next.count++)].setFromName(name, startBar, lenBars);
            }
            publish(next);
        }
    }

private:
    ChordTrackSnapshot buffers[2];
    std::atomic<int> activeIndex { 0 };
};

/**
 * Interactive 8 / 16 / 32-bar Chord Progression Grid component rendered in SEQ Lens hardware style.
 * Supports clicking empty bars to add chords, dragging edges to resize bar span, dragging blocks
 * to move, double-clicking to rename (A, Am, Bm, F#m7, Cmaj7, G7, etc.), and deleting chords.
 */
class ChordTrackComponent : public juce::Component,
                            private juce::Timer
{
public:
    ChordTrackComponent(ChordTrackBuffer& bufferRef,
                        juce::AudioProcessorValueTreeState& apvtsRef,
                        std::atomic<double>& beatPosRef)
        : chordBuffer(bufferRef),
          apvts(apvtsRef),
          beatPositionAtomic(beatPosRef)
    {
        setWantsKeyboardFocus(true);

        lastObservedRoot = getCurrentRootNote();
        rebuildProgressionCombo(lastObservedRoot);
        progressionCombo.onChange = [this] { onProgressionComboChanged(); };
        progressionCombo.setTooltip("Popular Progressions: Select a classic chord progression transposed to the current Root key to populate the grid.");
        addAndMakeVisible(progressionCombo);

        barsCombo.addItemList({ "8 Bars", "16 Bars", "32 Bars" }, 1);
        addAndMakeVisible(barsCombo);
        barsAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, "chordGridBars", barsCombo);
        barsCombo.onChange = [this] { syncGridLengthFromParam(); };
        barsCombo.setTooltip("Chord Grid Length: Switch between 8, 16, or 32 looping bars.");

        matchModeCombo.addItemList({ "Follow Key", "Chord Tones" }, 1);
        addAndMakeVisible(matchModeCombo);
        matchModeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, "chordMatchMode", matchModeCombo);
        matchModeCombo.setTooltip("Chord Alignment: Follow Key shifts the full scale to match each chord; Chord Tones restricts output to notes inside the chord.");

        addChordButton.getProperties().set("amberButton", true);
        addChordButton.onClick = [this] { addChordAuto(); };
        addChordButton.setTooltip("Add Chord: Inserts a chord into the next open bar (or splits the longest block).");
        addAndMakeVisible(addChordButton);

        deleteChordButton.onClick = [this] { deleteSelectedChord(); };
        deleteChordButton.setTooltip("Delete Selected Chord (or click the x icon on any chord block).");
        addAndMakeVisible(deleteChordButton);

        clearChordsButton.onClick = [this] { clearAllChords(); };
        clearChordsButton.setTooltip("Clear All Chords from the grid.");
        addAndMakeVisible(clearChordsButton);

        inlineEditor.setJustification(juce::Justification::centred);
        inlineEditor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff090c0f));
        inlineEditor.setColour(juce::TextEditor::textColourId, juce::Colour(0xfffde047));
        inlineEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xfff59e0b));
        inlineEditor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xfffbbf24));
        inlineEditor.onReturnKey = [this] { commitInlineEdit(); };
        inlineEditor.onFocusLost = [this] { commitInlineEdit(); };
        inlineEditor.onEscapeKey = [this] { cancelInlineEdit(); };
        addChildComponent(inlineEditor);

        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto snap = getDisplaySnapshot();
        const double beat = beatPositionAtomic.load(std::memory_order_relaxed);
        const int totalBars = snap.totalBars;
        const int activeBar = snap.getBarIndexForBeat(beat);
        const float playheadNorm = snap.getNormalizedPlayhead(beat);

        // Brushed-steel recessed container
        g.setColour(juce::Colour(0xffbcc1c8));
        g.fillRoundedRectangle(bounds, 4.0f);
        g.setColour(juce::Colour(0xff8c929a));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

        // Header divider
        g.setColour(juce::Colour(0xff9da3ab));
        g.drawHorizontalLine(29, bounds.getX() + 10.0f, bounds.getRight() - 10.0f);

        // Section title & live active chord readout
        const int titleX = static_cast<int>(bounds.getX()) + 12;
        const int titleW = 178;
        g.setColour(juce::Colour(0xff282b2f));
        g.setFont(AnalogLookAndFeel::makeSansFont(11.5f, juce::Font::bold));
        g.drawText("CHORD PROGRESSION GRID", titleX, 6, titleW, 18, juce::Justification::centredLeft, true);

        const int statusX = titleX + titleW + 6;
        const int rightEdge = progressionCombo.getX() > statusX ? progressionCombo.getX() - 8 : statusX + 160;
        const int statusW = juce::jmax(0, rightEdge - statusX);
        if (statusW >= 64)
        {
            juce::String status = "Bar " + juce::String(activeBar + 1) + "/" + juce::String(totalBars);
            if (const auto* activeSlot = snap.findActiveSlot(beat))
                status += " | " + juce::String(activeSlot->name);
            else
                status += " | Key";
            g.setColour(juce::Colour(0xff42474f));
            g.setFont(AnalogLookAndFeel::makeMonoFont(10.0f, juce::Font::plain));
            g.drawText(status, statusX, 7, statusW, 17, juce::Justification::centredLeft, true);
        }

        // Timeline bounds
        const auto ruler = rulerBounds.toFloat();
        const auto lane = laneBounds.toFloat();
        if (lane.isEmpty())
            return;

        // Bar ruler background
        g.setColour(juce::Colour(0xff14171a));
        g.fillRect(ruler);

        const float barW = lane.getWidth() / static_cast<float>(totalBars);
        g.setFont(AnalogLookAndFeel::makeMonoFont(totalBars == 32 ? 8.0f : 9.5f, juce::Font::bold));

        for (int b = 0; b < totalBars; ++b)
        {
            const float bx = ruler.getX() + static_cast<float>(b) * barW;
            const bool isCurrent = (b == activeBar);
            if (isCurrent)
            {
                g.setColour(juce::Colour(0xff2b2213));
                g.fillRect(bx, ruler.getY(), barW, ruler.getHeight());
            }

            g.setColour(isCurrent ? juce::Colour(0xfffbbf24) : juce::Colour(0xff87929e));
            g.drawText(juce::String(b + 1),
                       juce::Rectangle<float>(bx, ruler.getY(), barW, ruler.getHeight()),
                       juce::Justification::centred, false);

            if (b > 0)
            {
                g.setColour((b % 4 == 0) ? juce::Colour(0xff525c6a) : juce::Colour(0xff262c35));
                g.drawVerticalLine(static_cast<int>(bx), ruler.getY(), ruler.getBottom());
            }
        }

        // Lane dark background & vertical bar separators
        g.setColour(juce::Colour(0xff0b0e11));
        g.fillRect(lane);

        for (int b = 0; b < totalBars; ++b)
        {
            const float bx = lane.getX() + static_cast<float>(b) * barW;
            if (b == activeBar)
            {
                g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.08f));
                g.fillRect(bx, lane.getY(), barW, lane.getHeight());
            }
            if (b > 0)
            {
                g.setColour((b % 4 == 0) ? juce::Colour(0xff3c4552) : juce::Colour(0xff1d2229));
                g.drawVerticalLine(static_cast<int>(bx), lane.getY(), lane.getBottom());
            }
        }

        // Draw chord blocks
        for (int i = 0; i < snap.count; ++i)
        {
            const auto& slot = snap.slots[static_cast<size_t>(i)];
            const auto rect = getSlotRect(slot, totalBars).reduced(2.0f, 3.0f);
            const bool isSel = (i == selectedSlotIndex);
            const bool isActiveNow = (activeBar >= slot.startBar && activeBar < slot.startBar + slot.lengthBars);

            juce::Colour fillCol = !slot.valid ? juce::Colour(0xff361717)
                                 : isActiveNow ? juce::Colour(0xff2c2110)
                                 : isSel       ? juce::Colour(0xff1a252d)
                                               : juce::Colour(0xff161c22);
            juce::Colour borderCol = !slot.valid ? juce::Colour(0xffb91c1c)
                                   : isActiveNow ? juce::Colour(0xfff59e0b)
                                   : isSel       ? juce::Colour(0xff5eead4)
                                                 : juce::Colour(0xff4b5663);

            g.setColour(fillCol);
            g.fillRoundedRectangle(rect, 3.0f);
            g.setColour(borderCol);
            g.drawRoundedRectangle(rect, 3.0f, isActiveNow || isSel ? 1.5f : 1.0f);

            // Resize edge grip marks
            g.setColour(juce::Colour(0xff94a3b8).withAlpha(0.45f));
            const float gripH = juce::jmin(16.0f, rect.getHeight() * 0.45f);
            const float gripY = rect.getCentreY() - gripH * 0.5f;
            g.fillRect(rect.getX() + 2.5f, gripY, 1.5f, gripH);
            g.fillRect(rect.getRight() - 4.0f, gripY, 1.5f, gripH);

            // Delete 'x' button in top-right corner when wide enough
            if (rect.getWidth() >= 34.0f)
            {
                const auto delR = getDeleteRect(rect);
                g.setColour(juce::Colour(0xff94a3b8).withAlpha(0.75f));
                g.drawLine(delR.getX() + 2.5f, delR.getY() + 2.5f, delR.getRight() - 2.5f, delR.getBottom() - 2.5f, 1.2f);
                g.drawLine(delR.getRight() - 2.5f, delR.getY() + 2.5f, delR.getX() + 2.5f, delR.getBottom() - 2.5f, 1.2f);
            }

            // Chord name + bar length label
            if (editingSlotIndex != i)
            {
                g.setColour(!slot.valid ? juce::Colour(0xfffca5a5)
                            : isActiveNow ? juce::Colour(0xfffffbeb)
                                          : juce::Colour(0xffe5e9ef));
                g.setFont(AnalogLookAndFeel::makeMonoFont(rect.getWidth() < 40.0f ? 10.0f : 12.0f, juce::Font::bold));
                g.drawText(juce::String(slot.name),
                           rect.withTrimmedBottom(rect.getHeight() * 0.36f).reduced(5.0f, 0.0f),
                           juce::Justification::centred, true);

                g.setColour(juce::Colour(0xff94a3b8));
                g.setFont(AnalogLookAndFeel::makeMonoFont(8.5f, juce::Font::plain));
                g.drawText(juce::String(slot.lengthBars) + "B",
                           rect.withTrimmedTop(rect.getHeight() * 0.56f),
                           juce::Justification::centred, false);
            }
        }

        // Live amber playhead line
        const float px = lane.getX() + playheadNorm * lane.getWidth();
        g.setColour(juce::Colour(0xfffbbf24));
        g.drawLine(px, ruler.getY(), px, lane.getBottom(), 1.8f);

        // Outer border around timeline
        g.setColour(juce::Colour(0xff3b414a));
        g.drawRect(ruler.getUnion(lane), 1.0f);

        // Bottom hint strip
        g.setColour(juce::Colour(0xff4c5158));
        g.setFont(AnalogLookAndFeel::makeMonoFont(9.0f, juce::Font::plain));
        g.drawText("Click empty bar to add  |  Drag edges to resize bars  |  Double-click chord to rename (A, Am, Bm, G7, Cmaj7)  |  Click x or Del to remove",
                   static_cast<int>(bounds.getX()) + 12,
                   static_cast<int>(bounds.getBottom()) - 16,
                   static_cast<int>(bounds.getWidth()) - 24,
                   14,
                   juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto header = area.removeFromTop(29).reduced(10, 4);

        clearChordsButton.setBounds(header.removeFromRight(48));
        header.removeFromRight(4);
        deleteChordButton.setBounds(header.removeFromRight(54));
        header.removeFromRight(4);
        addChordButton.setBounds(header.removeFromRight(76));
        header.removeFromRight(6);
        matchModeCombo.setBounds(header.removeFromRight(98));
        header.removeFromRight(5);
        barsCombo.setBounds(header.removeFromRight(74));
        header.removeFromRight(5);
        const int progW = juce::jlimit(160, 250, header.getWidth() - 320);
        progressionCombo.setBounds(header.removeFromRight(progW));

        area.removeFromBottom(16); // hint strip
        auto timeline = area.reduced(10, 4);
        rulerBounds = timeline.removeFromTop(16);
        laneBounds = timeline;

        if (editingSlotIndex >= 0 && inlineEditor.isVisible())
        {
            const auto snap = getDisplaySnapshot();
            if (editingSlotIndex < snap.count)
                inlineEditor.setBounds(getSlotRect(snap.slots[static_cast<size_t>(editingSlotIndex)], snap.totalBars).reduced(5.0f, 7.0f).toNearestInt());
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        if (!laneBounds.contains(e.getPosition()))
        {
            setMouseCursor(juce::MouseCursor::NormalCursor);
            return;
        }
        const auto snap = getDisplaySnapshot();
        for (int i = 0; i < snap.count; ++i)
        {
            const auto r = getSlotRect(snap.slots[static_cast<size_t>(i)], snap.totalBars).reduced(2.0f, 3.0f);
            if (r.contains(e.position))
            {
                if (r.getWidth() >= 34.0f && getDeleteRect(r).contains(e.position))
                    setMouseCursor(juce::MouseCursor::PointingHandCursor);
                else if (e.position.x - r.getX() <= 8.0f || r.getRight() - e.position.x <= 8.0f)
                    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
                else
                    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
                return;
            }
        }
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (inlineEditor.isVisible())
            commitInlineEdit();

        if (!laneBounds.contains(e.getPosition()))
            return;

        grabKeyboardFocus();
        const auto snap = getDisplaySnapshot();
        const int totalBars = snap.totalBars;

        for (int i = 0; i < snap.count; ++i)
        {
            const auto& slot = snap.slots[static_cast<size_t>(i)];
            const auto r = getSlotRect(slot, totalBars).reduced(2.0f, 3.0f);
            if (r.contains(e.position))
            {
                if (r.getWidth() >= 34.0f && getDeleteRect(r).contains(e.position))
                {
                    deleteChordAtIndex(i);
                    return;
                }

                selectedSlotIndex = i;
                dragSlotIndex = i;
                dragStartX = e.position.x;
                dragOrigStartBar = slot.startBar;
                dragOrigLenBars = slot.lengthBars;
                dragMinStart = (i > 0) ? (snap.slots[static_cast<size_t>(i - 1)].startBar + snap.slots[static_cast<size_t>(i - 1)].lengthBars) : 0;
                dragMaxEnd = (i + 1 < snap.count) ? snap.slots[static_cast<size_t>(i + 1)].startBar : totalBars;

                if (e.position.x - r.getX() <= 8.0f)
                    dragMode = DragMode::ResizeLeft;
                else if (r.getRight() - e.position.x <= 8.0f)
                    dragMode = DragMode::ResizeRight;
                else
                    dragMode = DragMode::Move;

                repaint();
                return;
            }
        }

        // Clicked an empty bar -> add new chord & open inline editor
        const float barW = static_cast<float>(laneBounds.getWidth()) / static_cast<float>(totalBars);
        const int clickedBar = juce::jlimit(0, totalBars - 1,
            static_cast<int>(std::floor((e.position.x - static_cast<float>(laneBounds.getX())) / std::max(1.0f, barW))));
        addChordAtBar(clickedBar);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragMode == DragMode::None || dragSlotIndex < 0 || laneBounds.getWidth() <= 0)
            return;

        auto snap = getDisplaySnapshot();
        if (dragSlotIndex >= snap.count)
            return;

        const float barW = static_cast<float>(laneBounds.getWidth()) / static_cast<float>(snap.totalBars);
        const int deltaBars = static_cast<int>(std::round((e.position.x - dragStartX) / std::max(1.0f, barW)));

        auto& slot = snap.slots[static_cast<size_t>(dragSlotIndex)];
        if (dragMode == DragMode::ResizeRight)
        {
            const int maxLen = dragMaxEnd - dragOrigStartBar;
            slot.lengthBars = juce::jlimit(1, maxLen, dragOrigLenBars + deltaBars);
        }
        else if (dragMode == DragMode::ResizeLeft)
        {
            const int origEnd = dragOrigStartBar + dragOrigLenBars;
            const int nextStart = juce::jlimit(dragMinStart, origEnd - 1, dragOrigStartBar + deltaBars);
            slot.startBar = nextStart;
            slot.lengthBars = origEnd - nextStart;
        }
        else if (dragMode == DragMode::Move)
        {
            const int maxStart = dragMaxEnd - dragOrigLenBars;
            slot.startBar = juce::jlimit(dragMinStart, maxStart, dragOrigStartBar + deltaBars);
        }

        if (deltaBars != 0)
            clearActivePresetSelection();
        chordBuffer.publish(snap);
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        dragMode = DragMode::None;
        dragSlotIndex = -1;
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (!laneBounds.contains(e.getPosition()))
            return;

        const auto snap = getDisplaySnapshot();
        for (int i = 0; i < snap.count; ++i)
        {
            const auto r = getSlotRect(snap.slots[static_cast<size_t>(i)], snap.totalBars).reduced(2.0f, 3.0f);
            if (r.contains(e.position))
            {
                beginInlineEdit(i);
                return;
            }
        }
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (!inlineEditor.isVisible() && selectedSlotIndex >= 0 &&
            (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey))
        {
            deleteSelectedChord();
            return true;
        }
        return false;
    }

private:
    enum class DragMode { None, Move, ResizeLeft, ResizeRight };

    void timerCallback() override
    {
        const int curRoot = getCurrentRootNote();
        if (curRoot != lastObservedRoot)
        {
            lastObservedRoot = curRoot;
            rebuildProgressionCombo(curRoot);
            if (activePresetIndex >= 0)
                applyActivePreset(curRoot);
        }
        if (isVisible())
            repaint();
    }

    int getCurrentRootNote() const
    {
        if (auto* param = apvts.getRawParameterValue("rootNote"))
            return juce::jlimit(0, 11, static_cast<int>(param->load()));
        return 0;
    }

    void rebuildProgressionCombo(int rootSemitone)
    {
        static const char* kKeyLabels[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        const int safeRoot = juce::jlimit(0, 11, rootSemitone);

        progressionCombo.clear(juce::dontSendNotification);
        progressionCombo.addItem("Progressions (" + juce::String(kKeyLabels[safeRoot]) + ")...", 1);

        const auto& categories = getChordProgressionCategories();
        const auto& presets = getChordProgressionPresets();

        for (const char* cat : categories)
        {
            progressionCombo.addSectionHeading(juce::String(cat));
            for (int i = 0; i < static_cast<int>(presets.size()); ++i)
            {
                const auto& p = presets[static_cast<size_t>(i)];
                if (std::strcmp(p.category, cat) == 0)
                {
                    const juce::String chords = buildProgressionChordSummary(p, safeRoot);
                    const juce::String label = juce::String(p.roman) + " (" + chords + ") - " + juce::String(p.name);
                    progressionCombo.addItem(label, i + 2);
                }
            }
        }

        const int targetId = (activePresetIndex >= 0 && activePresetIndex < static_cast<int>(presets.size()))
            ? (activePresetIndex + 2)
            : 1;
        progressionCombo.setSelectedId(targetId, juce::dontSendNotification);
    }

    void onProgressionComboChanged()
    {
        const int selectedId = progressionCombo.getSelectedId();
        if (selectedId >= 2)
        {
            const int presetIdx = selectedId - 2;
            if (presetIdx >= 0 && presetIdx < static_cast<int>(getChordProgressionPresets().size()))
            {
                activePresetIndex = presetIdx;
                applyActivePreset(getCurrentRootNote());
            }
        }
        else
        {
            activePresetIndex = -1;
        }
    }

    void applyActivePreset(int rootSemitone)
    {
        const auto& presets = getChordProgressionPresets();
        if (activePresetIndex < 0 || activePresetIndex >= static_cast<int>(presets.size()))
            return;

        cancelInlineEdit();
        auto snap = getDisplaySnapshot();
        populateSnapshotFromPreset(snap, presets[static_cast<size_t>(activePresetIndex)], rootSemitone, snap.totalBars);
        chordBuffer.publish(snap);
        selectedSlotIndex = snap.count > 0 ? 0 : -1;
        repaint();
    }

    void clearActivePresetSelection()
    {
        if (activePresetIndex >= 0)
        {
            activePresetIndex = -1;
            progressionCombo.setSelectedId(1, juce::dontSendNotification);
        }
    }

    ChordTrackSnapshot getDisplaySnapshot() const
    {
        auto snap = chordBuffer.read();
        const int barsIdx = static_cast<int>(apvts.getRawParameterValue("chordGridBars")->load());
        snap.totalBars = (barsIdx == 1) ? 16 : (barsIdx == 2 ? 32 : 8);
        snap.enabled = apvts.getRawParameterValue("chordFollowOn")->load() > 0.5f;
        snap.chordTonesOnly = static_cast<int>(apvts.getRawParameterValue("chordMatchMode")->load()) == 1;
        return snap;
    }

    void syncGridLengthFromParam()
    {
        if (activePresetIndex >= 0)
        {
            applyActivePreset(getCurrentRootNote());
            return;
        }
        auto snap = getDisplaySnapshot();
        chordBuffer.publish(snap);
        if (selectedSlotIndex >= snap.count)
            selectedSlotIndex = snap.count - 1;
        repaint();
    }

    juce::Rectangle<float> getSlotRect(const ChordSlot& slot, int totalBars) const
    {
        const float barW = static_cast<float>(laneBounds.getWidth()) / static_cast<float>(juce::jmax(1, totalBars));
        return {
            static_cast<float>(laneBounds.getX()) + static_cast<float>(slot.startBar) * barW,
            static_cast<float>(laneBounds.getY()),
            static_cast<float>(slot.lengthBars) * barW,
            static_cast<float>(laneBounds.getHeight())
        };
    }

    static juce::Rectangle<float> getDeleteRect(juce::Rectangle<float> blockRect)
    {
        return { blockRect.getRight() - 15.0f, blockRect.getY() + 2.0f, 12.0f, 12.0f };
    }

    void addChordAtBar(int barIdx)
    {
        auto snap = getDisplaySnapshot();
        if (snap.count >= ChordTrackSnapshot::kMaxChords)
            return;

        for (int i = 0; i < snap.count; ++i)
        {
            const auto& s = snap.slots[static_cast<size_t>(i)];
            if (barIdx >= s.startBar && barIdx < s.startBar + s.lengthBars)
                return;
        }

        int maxEnd = snap.totalBars;
        for (int i = 0; i < snap.count; ++i)
        {
            const int sStart = snap.slots[static_cast<size_t>(i)].startBar;
            if (sStart > barIdx && sStart < maxEnd)
                maxEnd = sStart;
        }
        const int span = juce::jlimit(1, maxEnd - barIdx, 2);

        static const char* kSuggested[8] = { "Am", "F", "C", "G", "Dm", "Em", "Bm", "D" };
        const char* defaultName = kSuggested[snap.count % 8];

        clearActivePresetSelection();
        snap.slots[static_cast<size_t>(snap.count++)].setFromName(defaultName, barIdx, span);
        chordBuffer.publish(snap);

        const auto sorted = chordBuffer.read();
        for (int i = 0; i < sorted.count; ++i)
        {
            if (sorted.slots[static_cast<size_t>(i)].startBar == barIdx)
            {
                selectedSlotIndex = i;
                beginInlineEdit(i);
                break;
            }
        }
        repaint();
    }

    void addChordAuto()
    {
        const auto snap = getDisplaySnapshot();
        std::array<bool, 32> occupied {};
        for (int i = 0; i < snap.count; ++i)
        {
            const auto& s = snap.slots[static_cast<size_t>(i)];
            for (int b = s.startBar; b < juce::jmin(snap.totalBars, s.startBar + s.lengthBars); ++b)
                occupied[static_cast<size_t>(b)] = true;
        }
        for (int b = 0; b < snap.totalBars; ++b)
        {
            if (!occupied[static_cast<size_t>(b)])
            {
                addChordAtBar(b);
                return;
            }
        }
        // Grid full: split the longest chord block in half
        int bestIdx = -1;
        int bestLen = 1;
        for (int i = 0; i < snap.count; ++i)
        {
            if (snap.slots[static_cast<size_t>(i)].lengthBars > bestLen)
            {
                bestLen = snap.slots[static_cast<size_t>(i)].lengthBars;
                bestIdx = i;
            }
        }
        if (bestIdx >= 0 && snap.count < ChordTrackSnapshot::kMaxChords)
        {
            auto next = snap;
            auto& target = next.slots[static_cast<size_t>(bestIdx)];
            const int firstHalf = (target.lengthBars + 1) / 2;
            const int secondHalf = target.lengthBars - firstHalf;
            const int newStart = target.startBar + firstHalf;
            clearActivePresetSelection();
            target.lengthBars = firstHalf;
            next.slots[static_cast<size_t>(next.count++)].setFromName("Am", newStart, secondHalf);
            chordBuffer.publish(next);

            const auto sorted = chordBuffer.read();
            for (int i = 0; i < sorted.count; ++i)
            {
                if (sorted.slots[static_cast<size_t>(i)].startBar == newStart)
                {
                    selectedSlotIndex = i;
                    beginInlineEdit(i);
                    break;
                }
            }
            repaint();
        }
    }

    void deleteChordAtIndex(int idx)
    {
        auto snap = getDisplaySnapshot();
        if (idx < 0 || idx >= snap.count)
            return;
        cancelInlineEdit();
        clearActivePresetSelection();
        for (int i = idx; i + 1 < snap.count; ++i)
            snap.slots[static_cast<size_t>(i)] = snap.slots[static_cast<size_t>(i + 1)];
        --snap.count;
        chordBuffer.publish(snap);
        selectedSlotIndex = juce::jmin(selectedSlotIndex, snap.count - 1);
        repaint();
    }

    void deleteSelectedChord()
    {
        if (selectedSlotIndex >= 0)
            deleteChordAtIndex(selectedSlotIndex);
    }

    void clearAllChords()
    {
        cancelInlineEdit();
        clearActivePresetSelection();
        auto snap = getDisplaySnapshot();
        snap.count = 0;
        chordBuffer.publish(snap);
        selectedSlotIndex = -1;
        repaint();
    }

    void beginInlineEdit(int slotIdx)
    {
        const auto snap = getDisplaySnapshot();
        if (slotIdx < 0 || slotIdx >= snap.count)
            return;
        editingSlotIndex = slotIdx;
        const auto& slot = snap.slots[static_cast<size_t>(slotIdx)];
        inlineEditor.setText(juce::String(slot.name), false);
        inlineEditor.setBounds(getSlotRect(slot, snap.totalBars).reduced(5.0f, 7.0f).toNearestInt());
        inlineEditor.setVisible(true);
        inlineEditor.grabKeyboardFocus();
        inlineEditor.selectAll();
    }

    void commitInlineEdit()
    {
        if (editingSlotIndex < 0)
            return;
        const int idx = editingSlotIndex;
        editingSlotIndex = -1;
        inlineEditor.setVisible(false);

        const juce::String text = inlineEditor.getText().trim();
        if (text.isNotEmpty())
        {
            auto snap = getDisplaySnapshot();
            if (idx < snap.count)
            {
                auto& s = snap.slots[static_cast<size_t>(idx)];
                if (juce::String(s.name) != text)
                    clearActivePresetSelection();
                s.setFromName(text, s.startBar, s.lengthBars);
                chordBuffer.publish(snap);
            }
        }
        repaint();
    }

    void cancelInlineEdit()
    {
        editingSlotIndex = -1;
        inlineEditor.setVisible(false);
        repaint();
    }

    ChordTrackBuffer& chordBuffer;
    juce::AudioProcessorValueTreeState& apvts;
    std::atomic<double>& beatPositionAtomic;

    juce::ComboBox progressionCombo;
    juce::ComboBox barsCombo;
    juce::ComboBox matchModeCombo;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> barsAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> matchModeAtt;

    juce::TextButton addChordButton { "+ Add" };
    juce::TextButton deleteChordButton { "Delete" };
    juce::TextButton clearChordsButton { "Clear" };
    juce::TextEditor inlineEditor;

    juce::Rectangle<int> rulerBounds;
    juce::Rectangle<int> laneBounds;

    int activePresetIndex = -1;
    int lastObservedRoot = -1;
    int selectedSlotIndex = 0;
    int editingSlotIndex = -1;
    DragMode dragMode = DragMode::None;
    int dragSlotIndex = -1;
    float dragStartX = 0.0f;
    int dragOrigStartBar = 0;
    int dragOrigLenBars = 1;
    int dragMinStart = 0;
    int dragMaxEnd = 8;
};

} // namespace dazcorp
