#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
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

struct ParsedChordInfo
{
    bool valid = false;
    int rootSemitone = 0;
    int chordCount = 3;
    std::array<int, 8> chordIntervals { 0, 4, 7, 0, 0, 0, 0, 0 };
    int scaleCount = 7;
    std::array<int, 12> scaleIntervals { 0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0 };
    ScaleType suggestedScale = ScaleType::Major;
};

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

struct ChordTrackSnapshot
{
    static constexpr int kMaxChords = 32;

    bool enabled = false;
    int totalBars = 8; // 8, 16, or 32
    bool chordTonesOnly = false;
    int count = 0;
    std::array<ChordSlot, kMaxChords> slots {};
    uint32_t revision = 0;

    int getBarIndexForBeat(double beatPosition) const noexcept
    {
        const int safeBars = juce::jmax(1, totalBars);
        const double totalBeats = static_cast<double>(safeBars) * 4.0;
        double wrapped = std::fmod(beatPosition, totalBeats);
        if (wrapped < 0.0)
            wrapped += totalBeats;
        return juce::jlimit(0, safeBars - 1, static_cast<int>(std::floor(wrapped * 0.25)));
    }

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
        const double totalBeats = static_cast<double>(totalBars) * 4.0;
        double wrapped = std::fmod(beat, totalBeats);
        if (wrapped < 0.0)
            wrapped += totalBeats;
        const float playheadNorm = static_cast<float>(wrapped / totalBeats);

        // Brushed-steel recessed container
        g.setColour(juce::Colour(0xffbcc1c8));
        g.fillRoundedRectangle(bounds, 4.0f);
        g.setColour(juce::Colour(0xff8c929a));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

        // Header divider
        g.setColour(juce::Colour(0xff9da3ab));
        g.drawHorizontalLine(29, bounds.getX() + 10.0f, bounds.getRight() - 10.0f);

        // Section title & live active chord readout
        g.setColour(juce::Colour(0xff282b2f));
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), 12.0f, juce::Font::bold)));
        g.drawText("CHORD PROGRESSION GRID", static_cast<int>(bounds.getX()) + 12, 6, 195, 18, juce::Justification::centredLeft);

        juce::String status = "Bar " + juce::String(activeBar + 1) + "/" + juce::String(totalBars);
        if (const auto* activeSlot = snap.findActiveSlot(beat))
            status += "  |  Following: " + juce::String(activeSlot->name);
        else
            status += "  |  Fallback Key";
        g.setColour(juce::Colour(0xff42474f));
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain)));
        g.drawText(status, static_cast<int>(bounds.getX()) + 206, 7, 240, 17, juce::Justification::centredLeft);

        // Timeline bounds
        const auto ruler = rulerBounds.toFloat();
        const auto lane = laneBounds.toFloat();
        if (lane.isEmpty())
            return;

        // Bar ruler background
        g.setColour(juce::Colour(0xff14171a));
        g.fillRect(ruler);

        const float barW = lane.getWidth() / static_cast<float>(totalBars);
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), totalBars == 32 ? 8.0f : 9.5f, juce::Font::bold)));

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
                g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(),
                                                       rect.getWidth() < 40.0f ? 10.0f : 12.0f, juce::Font::bold)));
                g.drawText(juce::String(slot.name),
                           rect.withTrimmedBottom(rect.getHeight() * 0.36f).reduced(5.0f, 0.0f),
                           juce::Justification::centred, true);

                g.setColour(juce::Colour(0xff94a3b8));
                g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 8.5f, juce::Font::plain)));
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
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 9.0f, juce::Font::plain)));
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

        clearChordsButton.setBounds(header.removeFromRight(54));
        header.removeFromRight(5);
        deleteChordButton.setBounds(header.removeFromRight(62));
        header.removeFromRight(5);
        addChordButton.setBounds(header.removeFromRight(84));
        header.removeFromRight(8);
        matchModeCombo.setBounds(header.removeFromRight(108));
        header.removeFromRight(6);
        barsCombo.setBounds(header.removeFromRight(82));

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
        if (isVisible())
            repaint();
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

    juce::ComboBox barsCombo;
    juce::ComboBox matchModeCombo;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> barsAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> matchModeAtt;

    juce::TextButton addChordButton { "+ Add Chord" };
    juce::TextButton deleteChordButton { "Delete" };
    juce::TextButton clearChordsButton { "Clear" };
    juce::TextEditor inlineEditor;

    juce::Rectangle<int> rulerBounds;
    juce::Rectangle<int> laneBounds;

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
