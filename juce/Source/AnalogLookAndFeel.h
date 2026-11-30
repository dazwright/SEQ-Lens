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
 * Renders machined fluted aluminum rotary knobs, engraved dial tick scales,
 * solid right-click range arc bars, chrome toggle switches, and recessed selectors.
 */
class AnalogLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AnalogLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    static void drawBrushedSteelFaceplate(juce::Graphics& g, juce::Rectangle<int> bounds);
    static void drawWalnutSideCheek(juce::Graphics& g, juce::Rectangle<int> bounds, bool isLeft);
    static void drawChassisScrew(juce::Graphics& g, float cx, float cy, float radius);
};

} // namespace dazcorp
