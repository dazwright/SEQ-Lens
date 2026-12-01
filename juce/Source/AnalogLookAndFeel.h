/**
 * @file AnalogLookAndFeel.h
 * @brief Custom 1970s brushed-steel & walnut hardware LookAndFeel and right-drag
 *        ranged rotary slider widget for SEQ Lens.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace dazcorp {

/**
 * Custom rotary slider supporting right-click drag range modulation:
 * - Left-drag sets the base parameter value.
 * - Right-drag sweeps a random range from base value to release position.
 * - Quick right-click (no drag) clears the range back to single value.
 * Visualized as a solid amber-copper arc bar around the brushed aluminum dial.
 */
class RangedRotarySlider : public juce::Slider
{
public:
    RangedRotarySlider() = default;

    void setRangeSupportEnabled(bool enabled) noexcept { rangeEnabled = enabled; }
    bool isRangeSupportEnabled() const noexcept { return rangeEnabled; }

    void setRangeEndNormalized(float normEnd, bool active) noexcept
    {
        rangeActive = active;
        rangeEndNorm = juce::jlimit(0.0f, 1.0f, normEnd);
        repaint();
    }

    bool hasActiveRange() const noexcept { return rangeEnabled && rangeActive; }
    float getRangeEndNormalized() const noexcept { return rangeEndNorm; }

    /** Formats the active right-drag random span as compact "min–max" text for the readout pill. */
    juce::String getFormattedRangeText()
    {
        const double baseNorm = valueToProportionOfLength(getValue());
        const double loNorm = juce::jmin(baseNorm, static_cast<double>(rangeEndNorm));
        const double hiNorm = juce::jmax(baseNorm, static_cast<double>(rangeEndNorm));
        const double loVal = proportionOfLengthToValue(loNorm);
        const double hiVal = proportionOfLengthToValue(hiNorm);

        auto compact = [](juce::String s) {
            return s.replace(" bpm", "").replace(" oct", "").trim();
        };
        return compact(getTextFromValue(loVal)) + juce::String::charToString(0x2013) + compact(getTextFromValue(hiVal));
    }

    std::function<void(bool active, float normEnd)> onRangeChanged;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!isEnabled())
            return;

        if (rangeEnabled && e.mods.isRightButtonDown())
        {
            rightDragging = true;
            rightDragMoved = false;
            rightDragStartY = e.y;
            rightDragStartNorm = static_cast<float>(valueToProportionOfLength(getValue()));
            return;
        }
        juce::Slider::mouseDown(e);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (rightDragging)
        {
            const int dy = rightDragStartY - e.y;
            if (std::abs(dy) > 3)
                rightDragMoved = true;

            const float sensitivity = e.mods.isShiftDown() ? 380.0f : 145.0f;
            const float nextNorm = juce::jlimit(0.0f, 1.0f, rightDragStartNorm + static_cast<float>(dy) / sensitivity);
            const float baseNorm = static_cast<float>(valueToProportionOfLength(getValue()));
            const bool active = std::abs(nextNorm - baseNorm) > 0.015f;

            rangeActive = active;
            rangeEndNorm = nextNorm;
            if (onRangeChanged)
                onRangeChanged(rangeActive, rangeEndNorm);
            repaint();
            return;
        }
        juce::Slider::mouseDrag(e);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (rightDragging)
        {
            if (!rightDragMoved)
            {
                rangeActive = false;
                rangeEndNorm = static_cast<float>(valueToProportionOfLength(getValue()));
                if (onRangeChanged)
                    onRangeChanged(false, rangeEndNorm);
                repaint();
            }
            rightDragging = false;
            return;
        }
        juce::Slider::mouseUp(e);
    }

private:
    bool rangeEnabled = false;
    bool rangeActive = false;
    float rangeEndNorm = 0.5f;
    bool rightDragging = false;
    bool rightDragMoved = false;
    int rightDragStartY = 0;
    float rightDragStartNorm = 0.5f;
};

/**
 * 1970s Vintage Hi-Fi Brushed-Steel & Walnut Stereo LookAndFeel for Daz Corp SEQ Lens.
 * Completely overrides all JUCE widgets (rotary dials, slider layout, value boxes, labels,
 * combo boxes, popup menus, hardware toggles, buttons, and tooltips) so hosts never fall back
 * to default JUCE LookAndFeel_V4 visuals.
 */
class AnalogLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AnalogLookAndFeel();
    ~AnalogLookAndFeel() override;

    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override;

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    juce::Label* createSliderTextBox(juce::Slider& slider) override;

    void drawLabel(juce::Graphics& g, juce::Label& label) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    juce::Font getComboBoxFont(juce::ComboBox& box) override;
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override;

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;
    void drawPopupMenuItem(juce::Graphics& g,
                           const juce::Rectangle<int>& area,
                           bool isSeparator,
                           bool isActive,
                           bool isHighlighted,
                           bool isTicked,
                           bool hasSubMenu,
                           const juce::String& text,
                           const juce::String& shortcutKeyText,
                           const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    juce::Rectangle<int> getTooltipBounds(const juce::String& tipText,
                                          juce::Point<int> screenPos,
                                          juce::Rectangle<int> parentArea) override;

    void drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) override;

    /** Renders the horizontal brushed-aluminum stereo faceplate with top/bottom bevels. */
    static void drawBrushedSteelFaceplate(juce::Graphics& g, juce::Rectangle<int> bounds);

    /** Renders a recessed brushed-steel hardware sub-panel with engraved title and divider. */
    static void drawRecessedSectionPanel(juce::Graphics& g,
                                         juce::Rectangle<float> bounds,
                                         const juce::String& title,
                                         const juce::String& subtitle = {},
                                         float headerHeight = 28.0f);

    /** Renders one of the 4 Ricochet Chamber perimeter wall sub-cards. */
    static void drawWallSubCard(juce::Graphics& g,
                                juce::Rectangle<float> bounds,
                                const juce::String& wallTitle,
                                bool isAmberAccent,
                                bool enabled);

    /** Renders a dark wood-grained walnut end-cheek along the left or right chassis edge. */
    static void drawWalnutSideCheek(juce::Graphics& g, juce::Rectangle<int> bounds, bool isLeft);

    /** Renders a machined slotted chassis mounting screw. */
    static void drawChassisScrew(juce::Graphics& g, float cx, float cy, float radius);

    /** Constructs a JUCE 8 monospaced font using explicit FontOptions. */
    static juce::Font makeMonoFont(float height, int styleFlags = juce::Font::plain)
    {
        return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), height, styleFlags));
    }

    /** Constructs a JUCE 8 sans-serif font using explicit FontOptions. */
    static juce::Font makeSansFont(float height, int styleFlags = juce::Font::plain)
    {
        return juce::Font(juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), height, styleFlags));
    }
};

} // namespace dazcorp
