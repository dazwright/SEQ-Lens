#include "AnalogLookAndFeel.h"
#include <cmath>

namespace dazcorp {

AnalogLookAndFeel::AnalogLookAndFeel()
{
    setColour(juce::Label::textColourId, juce::Colour(0xff202224));
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1b1d1f));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xfff4be5c));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff525860));
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1e2023));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xffe7e9ec));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xffc97a20));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xff111214));
}

void AnalogLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPos,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(4.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const bool enabled = slider.isEnabled();
    if (!enabled)
        g.setOpacity(0.36f);

    bool hasRange = false;
    float loNorm = sliderPos;
    float hiNorm = sliderPos;
    if (enabled)
    {
        if (const auto* ranged = dynamic_cast<const RangedRotarySlider*>(&slider))
        {
            if (ranged->hasActiveRange())
            {
                hasRange = true;
                loNorm = juce::jmin(sliderPos, ranged->getRangeEndNormalized());
                hiNorm = juce::jmax(sliderPos, ranged->getRangeEndNormalized());
            }
        }
    }

    // Engraved faceplate calibration ticks
    const int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(numTicks - 1);
        const float tickAngle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
        const float innerR = radius * 0.86f;
        const float outerR = (i == 0 || i == numTicks - 1 || i == 5) ? radius * 1.01f : radius * 0.96f;
        const bool isActive = enabled && (hasRange ? (t >= loNorm - 0.01f && t <= hiNorm + 0.01f) : (t <= sliderPos + 0.02f));

        g.setColour(isActive ? juce::Colour(0xffb55d12) : juce::Colour(0xff42464c));
        g.drawLine(cx + std::cos(tickAngle) * innerR,
                   cy + std::sin(tickAngle) * innerR,
                   cx + std::cos(tickAngle) * outerR,
                   cy + std::sin(tickAngle) * outerR,
                   (i == 0 || i == numTicks - 1 || i == 5) ? 1.8f : 1.1f);
    }

    // Solid range bar arc covering the active randomized span
    if (hasRange && (hiNorm - loNorm) > 0.01f)
    {
        const float loAngle = rotaryStartAngle + loNorm * (rotaryEndAngle - rotaryStartAngle);
        const float hiAngle = rotaryStartAngle + hiNorm * (rotaryEndAngle - rotaryStartAngle);
        const float arcR = radius * 0.90f;

        juce::Path backing;
        backing.addCentredArc(cx, cy, arcR, arcR, 0.0f, loAngle, hiAngle, true);
        g.setColour(juce::Colour(0xff2b1808).withAlpha(0.45f));
        g.strokePath(backing, juce::PathStrokeType(6.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        juce::Path bar;
        bar.addCentredArc(cx, cy, arcR, arcR, 0.0f, loAngle, hiAngle, true);
        g.setColour(juce::Colour(0xffd96b12));
        g.strokePath(bar, juce::PathStrokeType(4.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }

    const float knobR = radius * 0.76f;

    // Cast shadow beneath aluminum skirt
    g.setColour(juce::Colours::black.withAlpha(0.38f));
    g.fillEllipse(cx - knobR + 2.0f, cy - knobR + 4.0f, knobR * 2.0f, knobR * 2.0f);

    // Outer dark knurled skirt ring
    g.setColour(juce::Colour(0xff3d4147));
    g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

    // Machined brushed aluminum cap with top-left specular sweep
    const float capR = knobR * 0.87f;
    juce::ColourGradient metalGrad(juce::Colour(0xfff1f3f6), cx - capR * 0.6f, cy - capR * 0.6f,
                                   juce::Colour(0xff8e949c), cx + capR * 0.7f, cy + capR * 0.7f, false);
    metalGrad.addColour(0.45, juce::Colour(0xffd0d4da));
    metalGrad.addColour(0.75, juce::Colour(0xffaeb4bc));
    g.setGradientFill(metalGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

    // Concentric lathe-turned micro-rings
    g.setColour(juce::Colours::white.withAlpha(0.28f));
    g.drawEllipse(cx - capR * 0.72f, cy - capR * 0.72f, capR * 1.44f, capR * 1.44f, 0.8f);
    g.setColour(juce::Colours::black.withAlpha(0.18f));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    // Engraved dark pointer notch
    juce::Path pointer;
    const float pLen = capR * 0.66f;
    const float pW = 2.6f;
    pointer.addRoundedRectangle(-pW * 0.5f, -capR + 2.0f, pW, pLen, 1.0f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour(juce::Colour(0xff1a1b1d));
    g.fillPath(pointer);
}

void AnalogLookAndFeel::drawToggleButton(juce::Graphics& g,
                                         juce::ToggleButton& button,
                                         bool,
                                         bool)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState();

    // Recessed vintage aluminum toggle well
    const auto well = bounds.withWidth(28.0f).withHeight(18.0f).withCentre({ 18.0f, bounds.getCentreY() });
    g.setColour(juce::Colour(0xff2c2f34));
    g.fillRoundedRectangle(well, 3.0f);
    g.setColour(juce::Colour(0xff777d85));
    g.drawRoundedRectangle(well, 3.0f, 1.0f);

    // Chrome bat lever
    const float leverX = on ? well.getRight() - 9.0f : well.getX() + 9.0f;
    juce::ColourGradient chrome(juce::Colour(0xfff5f7fa), leverX - 5.0f, well.getY(),
                                juce::Colour(0xff7d838c), leverX + 5.0f, well.getBottom(), false);
    g.setGradientFill(chrome);
    g.fillRoundedRectangle(leverX - 6.0f, well.getY() + 2.0f, 12.0f, well.getHeight() - 4.0f, 2.0f);

    // Warm amber pilot indicator directly tied to hardware toggle state
    g.setColour(on ? juce::Colour(0xffe08a1e) : juce::Colour(0xff4a4d52));
    g.fillEllipse(well.getRight() + 6.0f, bounds.getCentreY() - 3.5f, 7.0f, 7.0f);

    g.setColour(juce::Colour(0xff1e2022));
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(button.getButtonText(),
               bounds.withLeft(well.getRight() + 18.0f),
               juce::Justification::centredLeft, true);
}

void AnalogLookAndFeel::drawComboBox(juce::Graphics& g,
                                     int width, int height,
                                     bool,
                                     int, int, int, int,
                                     juce::ComboBox&)
{
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    g.setColour(juce::Colour(0xff181a1c));
    g.fillRoundedRectangle(r, 3.0f);

    g.setColour(juce::Colour(0xff5b616a));
    g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.2f);

    // Machined aluminum down-arrow
    juce::Path arrow;
    const float ax = static_cast<float>(width) - 14.0f;
    const float ay = static_cast<float>(height) * 0.5f;
    arrow.addTriangle(ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.5f);
    g.setColour(juce::Colour(0xfff0b854));
    g.fillPath(arrow);
}

void AnalogLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour&,
                                             bool isHover,
                                             bool isDown)
{
    const auto r = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool toggled = button.getToggleState();

    juce::Colour top = toggled ? juce::Colour(0xffd9821e) : (isHover ? juce::Colour(0xffe4e7eb) : juce::Colour(0xffd4d8dd));
    juce::Colour bot = toggled ? juce::Colour(0xffa65a0c) : (isDown ? juce::Colour(0xff9ea4ac) : juce::Colour(0xffb4b9c0));

    g.setGradientFill(juce::ColourGradient(top, r.getTopLeft(), bot, r.getBottomLeft(), false));
    g.fillRoundedRectangle(r, 3.0f);

    g.setColour(toggled ? juce::Colour(0xff6b3806) : juce::Colour(0xff5c626a));
    g.drawRoundedRectangle(r, 3.0f, 1.1f);
}

void AnalogLookAndFeel::drawBrushedSteelFaceplate(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    juce::ColourGradient base(juce::Colour(0xffe3e6ea), 0.0f, static_cast<float>(bounds.getY()),
                              juce::Colour(0xffbcc1c8), 0.0f, static_cast<float>(bounds.getBottom()), false);
    base.addColour(0.22, juce::Colour(0xffced2d7));
    base.addColour(0.58, juce::Colour(0xffc3c7cd));
    base.addColour(0.84, juce::Colour(0xffd3d7dc));
    g.setGradientFill(base);
    g.fillRect(bounds);

    // Subtle horizontal brushed-aluminum grain
    for (int y = bounds.getY(); y < bounds.getBottom(); y += 2)
    {
        g.setColour((y % 4 == 0) ? juce::Colours::white.withAlpha(0.08f)
                                 : juce::Colours::black.withAlpha(0.035f));
        g.drawHorizontalLine(y, static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
    }

    // Bevel highlight and bottom shadow
    g.setColour(juce::Colours::white.withAlpha(0.75f));
    g.drawHorizontalLine(bounds.getY(), static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.drawHorizontalLine(bounds.getBottom() - 1, static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
}

void AnalogLookAndFeel::drawWalnutSideCheek(juce::Graphics& g, juce::Rectangle<int> bounds, bool isLeft)
{
    juce::ColourGradient wood(juce::Colour(0xff5e371e), static_cast<float>(bounds.getX()), 0.0f,
                              juce::Colour(0xff381e0f), static_cast<float>(bounds.getRight()), 0.0f, false);
    g.setGradientFill(wood);
    g.fillRect(bounds);

    for (int x = bounds.getX(); x < bounds.getRight(); x += 3)
    {
        g.setColour((x % 6 == 0) ? juce::Colour(0xff231006).withAlpha(0.35f)
                                 : juce::Colour(0xff8c5530).withAlpha(0.14f));
        g.drawVerticalLine(x, static_cast<float>(bounds.getY()), static_cast<float>(bounds.getBottom()));
    }

    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.drawVerticalLine(isLeft ? bounds.getRight() - 1 : bounds.getX(),
                       static_cast<float>(bounds.getY()), static_cast<float>(bounds.getBottom()));
}

void AnalogLookAndFeel::drawChassisScrew(juce::Graphics& g, float cx, float cy, float r)
{
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(cx - r + 0.7f, cy - r + 1.0f, r * 2.0f, r * 2.0f);

    juce::ColourGradient head(juce::Colour(0xffeaecef), cx - r * 0.5f, cy - r * 0.5f,
                              juce::Colour(0xff6b7078), cx + r * 0.6f, cy + r * 0.6f, false);
    g.setGradientFill(head);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    g.setColour(juce::Colour(0xff2b2e32));
    g.drawLine(cx - r * 0.65f, cy - r * 0.35f, cx + r * 0.65f, cy + r * 0.35f, 1.4f);
}

} // namespace dazcorp
