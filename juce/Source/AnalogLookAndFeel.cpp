/**
 * @file AnalogLookAndFeel.cpp
 * @brief Implementation of the SEQ Lens 1970s brushed-aluminum and walnut stereo
 *        LookAndFeel overrides for knobs, toggles, combos, buttons, tooltips, and panels.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#include "AnalogLookAndFeel.h"
#include <cmath>

namespace dazcorp {

/** Registers default hardware colour IDs across all JUCE widget classes. */
AnalogLookAndFeel::AnalogLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xff141210));
    setColour(juce::Label::textColourId, juce::Colour(0xff23262a));
    setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);

    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xff1e2124));
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xffb8bdc3));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff8c929a));
    setColour(juce::Slider::textBoxHighlightColourId, juce::Colour(0xffd9821e));

    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff17191c));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xfff3be59));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff565c64));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xfff3be59));

    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff191b1e));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xffeceff3));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xffd97706));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xff111214));

    setColour(juce::TextButton::buttonColourId, juce::Colour(0xffc0c4ca));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffd97706));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xff212428));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xff12100d));

    setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xff121619));
    setColour(juce::TooltipWindow::textColourId, juce::Colour(0xffe6ebf2));
    setColour(juce::TooltipWindow::outlineColourId, juce::Colour(0xff565f6a));
}

void AnalogLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                         int x, int y, int width, int height,
                                         float sliderPos,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(3.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const bool enabled = slider.isEnabled();
    juce::Graphics::ScopedSaveState saved(g);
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

    // Engraved faceplate calibration ticks (11 major/minor marks)
    const int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(numTicks - 1);
        const float tickAngle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle)
                              - juce::MathConstants<float>::halfPi;
        const bool isMajor = (i == 0 || i == numTicks - 1 || i == 5);
        const float innerR = radius * 0.84f;
        const float outerR = isMajor ? radius * 1.00f : radius * 0.94f;
        const bool isActive = enabled && (hasRange ? (t >= loNorm - 0.015f && t <= hiNorm + 0.015f)
                                                   : (t <= sliderPos + 0.02f));

        g.setColour(isActive ? juce::Colour(0xffb85d12) : juce::Colour(0xff42464c));
        g.drawLine(cx + std::cos(tickAngle) * innerR,
                   cy + std::sin(tickAngle) * innerR,
                   cx + std::cos(tickAngle) * outerR,
                   cy + std::sin(tickAngle) * outerR,
                   isMajor ? 1.8f : 1.15f);
    }

    // Solid range bar arc covering the active right-drag randomized span
    if (hasRange && (hiNorm - loNorm) > 0.01f)
    {
        const float loAngle = rotaryStartAngle + loNorm * (rotaryEndAngle - rotaryStartAngle);
        const float hiAngle = rotaryStartAngle + hiNorm * (rotaryEndAngle - rotaryStartAngle);
        const float arcR = radius * 0.89f;

        juce::Path backing;
        backing.addCentredArc(cx, cy, arcR, arcR, 0.0f, loAngle, hiAngle, true);
        g.setColour(juce::Colour(0xff2b1808).withAlpha(0.55f));
        g.strokePath(backing, juce::PathStrokeType(6.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        juce::Path bar;
        bar.addCentredArc(cx, cy, arcR, arcR, 0.0f, loAngle, hiAngle, true);
        g.setColour(juce::Colour(0xffdf6d10));
        g.strokePath(bar, juce::PathStrokeType(3.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // Crisp end caps on the range bar
        auto drawEndCap = [&](float radAngle) {
            const float a = radAngle - juce::MathConstants<float>::halfPi;
            g.setColour(juce::Colour(0xffffcf78));
            g.drawLine(cx + std::cos(a) * (arcR - 2.6f), cy + std::sin(a) * (arcR - 2.6f),
                       cx + std::cos(a) * (arcR + 2.6f), cy + std::sin(a) * (arcR + 2.6f), 1.6f);
        };
        drawEndCap(loAngle);
        drawEndCap(hiAngle);
    }

    const float knobR = radius * 0.74f;

    // Cast drop shadow beneath aluminum skirt
    g.setColour(juce::Colours::black.withAlpha(0.42f));
    g.fillEllipse(cx - knobR + 2.0f, cy - knobR + 4.2f, knobR * 2.0f, knobR * 2.0f);

    // Outer dark fluted skirt ring
    juce::ColourGradient skirtGrad(juce::Colour(0xff52575e), cx - knobR * 0.5f, cy - knobR * 0.7f,
                                   juce::Colour(0xff26292d), cx + knobR * 0.6f, cy + knobR * 0.8f, false);
    g.setGradientFill(skirtGrad);
    g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

    // Subtle radial knurl grooves around the skirt edge
    const float capR = knobR * 0.85f;
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    for (int k = 0; k < 20; ++k)
    {
        const float ka = angle + static_cast<float>(k) * (juce::MathConstants<float>::twoPi / 20.0f);
        g.drawLine(cx + std::cos(ka) * (capR + 0.5f), cy + std::sin(ka) * (capR + 0.5f),
                   cx + std::cos(ka) * (knobR - 0.5f), cy + std::sin(ka) * (knobR - 0.5f), 0.9f);
    }

    // Machined brushed aluminum cap with top-left specular sweep
    juce::ColourGradient metalGrad(juce::Colour(0xfff4f6f9), cx - capR * 0.65f, cy - capR * 0.65f,
                                   juce::Colour(0xff8c929b), cx + capR * 0.75f, cy + capR * 0.75f, false);
    metalGrad.addColour(0.42, juce::Colour(0xffd4d8de));
    metalGrad.addColour(0.74, juce::Colour(0xffaeb4bc));
    g.setGradientFill(metalGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

    // Concentric lathe-turned specular rings
    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.drawEllipse(cx - capR + 0.8f, cy - capR + 0.8f, (capR - 0.8f) * 2.0f, (capR - 0.8f) * 2.0f, 0.9f);
    g.setColour(juce::Colours::white.withAlpha(0.24f));
    g.drawEllipse(cx - capR * 0.68f, cy - capR * 0.68f, capR * 1.36f, capR * 1.36f, 0.75f);
    g.setColour(juce::Colours::black.withAlpha(0.24f));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    // Engraved dark pointer notch
    juce::Path pointer;
    const float pLen = capR * 0.64f;
    const float pW = 2.6f;
    pointer.addRoundedRectangle(-pW * 0.5f, -capR + 2.0f, pW, pLen, 1.0f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour(juce::Colour(0xff191b1e));
    g.fillPath(pointer);
}

juce::Label* AnalogLookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* l = juce::LookAndFeel_V4::createSliderTextBox(slider);
    l->setFont(makeMonoFont(10.5f, juce::Font::bold));
    l->setJustificationType(juce::Justification::centred);
    l->setColour(juce::Label::textColourId, juce::Colour(0xff1e2124));
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->getProperties().set("isSliderValuePill", true);
    return l;
}

void AnalogLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    const auto bounds = label.getLocalBounds().toFloat();

    const bool isSliderPill = static_cast<bool>(label.getProperties().getWithDefault("isSliderValuePill", false))
                           || (dynamic_cast<const juce::Slider*>(label.getParentComponent()) != nullptr);

    if (isSliderPill)
    {
        bool rangeActive = false;
        bool parentEnabled = true;
        if (const auto* parentSlider = dynamic_cast<const RangedRotarySlider*>(label.getParentComponent()))
        {
            rangeActive = parentSlider->hasActiveRange();
            parentEnabled = parentSlider->isEnabled();
        }
        else if (const auto* s = dynamic_cast<const juce::Slider*>(label.getParentComponent()))
        {
            parentEnabled = s->isEnabled();
        }

        juce::Graphics::ScopedSaveState saved(g);
        if (!parentEnabled)
            g.setOpacity(0.36f);

        const auto pill = bounds.reduced(3.0f, 1.0f);
        g.setColour(rangeActive ? juce::Colour(0xffe6cfa8) : juce::Colour(0xffb8bdc4));
        g.fillRoundedRectangle(pill, 2.5f);

        g.setColour(rangeActive ? juce::Colour(0xffc96d14) : juce::Colour(0xff8a9098));
        g.drawRoundedRectangle(pill, 2.5f, 1.0f);

        if (!label.isBeingEdited())
        {
            g.setColour(rangeActive ? juce::Colour(0xff783206) : juce::Colour(0xff1d2024));
            g.setFont(makeMonoFont(10.0f, juce::Font::bold));
            g.drawFittedText(label.getText(), pill.reduced(2.0f, 0.0f).toNearestInt(),
                             juce::Justification::centred, 1, 0.85f);
        }
        return;
    }

    if (!label.isBeingEdited())
    {
        const float alpha = label.isEnabled() ? 1.0f : 0.45f;
        g.setColour(label.findColour(juce::Label::textColourId).withMultipliedAlpha(alpha));
        g.setFont(label.getFont());
        g.drawFittedText(label.getText(),
                         label.getBorderSize().subtractedFrom(label.getLocalBounds()),
                         label.getJustificationType(),
                         1, 0.9f);
    }
}

void AnalogLookAndFeel::drawToggleButton(juce::Graphics& g,
                                         juce::ToggleButton& button,
                                         bool isHighlighted,
                                         bool)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState();

    // Compact vintage hardware checkbox style (used for header preferences such as Tooltips)
    if (static_cast<bool>(button.getProperties().getWithDefault("checkboxStyle", false)))
    {
        const float boxSize = 14.0f;
        const auto box = juce::Rectangle<float>(2.0f, bounds.getCentreY() - boxSize * 0.5f, boxSize, boxSize);

        g.setColour(juce::Colour(0xff17191c));
        g.fillRoundedRectangle(box, 2.5f);
        g.setColour(isHighlighted ? juce::Colour(0xffa0a6ae)
                                  : (on ? juce::Colour(0xff8c5e18) : juce::Colour(0xff565c64)));
        g.drawRoundedRectangle(box, 2.5f, 1.1f);

        if (on)
        {
            juce::Path tick;
            tick.startNewSubPath(box.getX() + 3.0f, box.getCentreY() + 0.5f);
            tick.lineTo(box.getX() + 6.0f, box.getBottom() - 3.2f);
            tick.lineTo(box.getRight() - 2.6f, box.getY() + 3.2f);
            g.setColour(juce::Colour(0xfff3be59));
            g.strokePath(tick, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour(juce::Colour(0xff2b2e32));
        g.setFont(makeSansFont(11.0f, juce::Font::bold));
        g.drawText(button.getButtonText(),
                   bounds.withLeft(box.getRight() + 6.0f),
                   juce::Justification::centredLeft, true);
        return;
    }

    // Check if this toggle uses the vertical stacked hardware layout (DAW SYNC / ACCENT / FREEZE LOOP)
    const bool stacked = static_cast<bool>(button.getProperties().getWithDefault("stackedSwitch", false));
    const juce::String onLabel  = button.getProperties().getWithDefault("onText", "ON").toString();
    const juce::String offLabel = button.getProperties().getWithDefault("offText", "OFF").toString();

    if (stacked)
    {
        // Top engraved title
        g.setColour(juce::Colour(0xff282b30));
        g.setFont(makeSansFont(10.5f, juce::Font::bold));
        g.drawText(button.getButtonText(),
                   bounds.withHeight(14.0f),
                   juce::Justification::centred, true);

        // Recessed machined aluminum toggle track
        const auto well = juce::Rectangle<float>(0.0f, 0.0f, 44.0f, 22.0f)
                              .withCentre({ bounds.getCentreX(), bounds.getCentreY() + 1.0f });
        g.setColour(juce::Colour(0xff1f2226));
        g.fillRoundedRectangle(well, 3.0f);
        g.setColour(isHighlighted ? juce::Colour(0xffa0a6ae) : juce::Colour(0xff6b7179));
        g.drawRoundedRectangle(well, 3.0f, 1.1f);

        // Inner recessed shadow
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.drawHorizontalLine(static_cast<int>(well.getY() + 1.5f), well.getX() + 2.0f, well.getRight() - 2.0f);

        // Chrome bat slider handle
        const float handleW = 18.0f;
        const float handleX = on ? (well.getRight() - handleW - 2.5f) : (well.getX() + 2.5f);
        const auto handleRect = juce::Rectangle<float>(handleX, well.getY() + 2.5f, handleW, well.getHeight() - 5.0f);

        juce::ColourGradient chrome(juce::Colour(0xfff6f8fb), handleRect.getTopLeft(),
                                    juce::Colour(0xff7d838d), handleRect.getBottomLeft(), false);
        chrome.addColour(0.5, juce::Colour(0xffcfd4db));
        g.setGradientFill(chrome);
        g.fillRoundedRectangle(handleRect, 2.0f);

        // Grip ribs on chrome handle
        g.setColour(juce::Colour(0xff4a4f56).withAlpha(0.55f));
        const float midX = handleRect.getCentreX();
        g.drawVerticalLine(static_cast<int>(midX - 2.5f), handleRect.getY() + 3.0f, handleRect.getBottom() - 3.0f);
        g.drawVerticalLine(static_cast<int>(midX),        handleRect.getY() + 3.0f, handleRect.getBottom() - 3.0f);
        g.drawVerticalLine(static_cast<int>(midX + 2.5f), handleRect.getY() + 3.0f, handleRect.getBottom() - 3.0f);

        // Bottom status readout pill with warm amber LED dot
        const auto stateY = well.getBottom() + 5.0f;
        const juce::String stateText = on ? onLabel : offLabel;
        const float dotX = bounds.getCentreX() - 24.0f;
        if (on)
        {
            g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.32f));
            g.fillEllipse(dotX - 2.0f, stateY + 0.5f, 10.0f, 10.0f);
        }
        g.setColour(on ? juce::Colour(0xffe88a18) : juce::Colour(0xff52575e));
        g.fillEllipse(dotX, stateY + 2.5f, 6.0f, 6.0f);

        g.setColour(on ? juce::Colour(0xff7c3407) : juce::Colour(0xff3b3f45));
        g.setFont(makeMonoFont(9.5f, juce::Font::bold));
        g.drawText(stateText,
                   juce::Rectangle<float>(dotX + 9.0f, stateY, 48.0f, 12.0f),
                   juce::Justification::centredLeft, true);
        return;
    }

    // Inline horizontal vintage toggle
    const auto well = bounds.withWidth(32.0f).withHeight(18.0f).withCentre({ 18.0f, bounds.getCentreY() });
    g.setColour(juce::Colour(0xff23262b));
    g.fillRoundedRectangle(well, 3.0f);
    g.setColour(juce::Colour(0xff6f757e));
    g.drawRoundedRectangle(well, 3.0f, 1.0f);

    const float leverX = on ? well.getRight() - 9.0f : well.getX() + 9.0f;
    juce::ColourGradient chrome(juce::Colour(0xfff5f7fa), leverX - 5.0f, well.getY(),
                                juce::Colour(0xff7d838c), leverX + 5.0f, well.getBottom(), false);
    g.setGradientFill(chrome);
    g.fillRoundedRectangle(leverX - 6.0f, well.getY() + 2.0f, 12.0f, well.getHeight() - 4.0f, 2.0f);

    g.setColour(on ? juce::Colour(0xffe08a1e) : juce::Colour(0xff4a4d52));
    g.fillEllipse(well.getRight() + 6.0f, bounds.getCentreY() - 3.5f, 7.0f, 7.0f);

    g.setColour(juce::Colour(0xff1e2022));
    g.setFont(makeSansFont(11.0f, juce::Font::bold));
    g.drawText(button.getButtonText(),
               bounds.withLeft(well.getRight() + 17.0f),
               juce::Justification::centredLeft, true);
}

void AnalogLookAndFeel::drawComboBox(juce::Graphics& g,
                                     int width, int height,
                                     bool,
                                     int, int, int, int,
                                     juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    juce::Graphics::ScopedSaveState saved(g);
    if (!box.isEnabled())
        g.setOpacity(0.45f);

    // Smoked dark readout selector well with subtle inset shadow
    g.setColour(juce::Colour(0xff17191c));
    g.fillRoundedRectangle(r, 3.0f);

    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawHorizontalLine(1, 2.0f, static_cast<float>(width) - 2.0f);

    g.setColour(box.isMouseOver() ? juce::Colour(0xff7d848e) : juce::Colour(0xff565c64));
    g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.1f);

    // Machined amber down-chevron
    juce::Path arrow;
    const float ax = static_cast<float>(width) - 11.0f;
    const float ay = static_cast<float>(height) * 0.5f;
    arrow.addTriangle(ax - 3.6f, ay - 2.0f, ax + 3.6f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour(juce::Colour(0xfff3be59));
    g.fillPath(arrow);
}

juce::Font AnalogLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    const float sz = juce::jlimit(10.0f, 12.5f, static_cast<float>(box.getHeight()) * 0.46f);
    return makeMonoFont(sz, juce::Font::bold);
}

void AnalogLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(7, 1, box.getWidth() - 22, box.getHeight() - 2);
    label.setFont(getComboBoxFont(box));
    label.setJustificationType(juce::Justification::centredLeft);
}

void AnalogLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    g.setColour(juce::Colour(0xff181a1d));
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(juce::Colour(0xff58606a));
    g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.1f);
}

void AnalogLookAndFeel::drawPopupMenuItem(juce::Graphics& g,
                                          const juce::Rectangle<int>& area,
                                          bool isSeparator,
                                          bool isActive,
                                          bool isHighlighted,
                                          bool isTicked,
                                          bool,
                                          const juce::String& text,
                                          const juce::String&,
                                          const juce::Drawable*,
                                          const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour(juce::Colour(0xff383e46));
        g.drawHorizontalLine(area.getCentreY(), static_cast<float>(area.getX() + 6), static_cast<float>(area.getRight() - 6));
        return;
    }

    auto r = area.reduced(3, 1);
    if (isHighlighted && isActive)
    {
        g.setColour(juce::Colour(0xffd97706));
        g.fillRoundedRectangle(r.toFloat(), 2.5f);
        g.setColour(juce::Colour(0xff111214));
    }
    else
    {
        g.setColour(isTicked ? juce::Colour(0xfff3be59)
                             : (isActive ? juce::Colour(0xffe6ebf0) : juce::Colour(0xff6b7280)));
    }

    g.setFont(makeMonoFont(11.5f, isTicked ? juce::Font::bold : juce::Font::plain));
    if (isTicked)
    {
        g.fillEllipse(static_cast<float>(r.getX() + 5), static_cast<float>(r.getCentreY() - 2.5f), 5.0f, 5.0f);
    }
    g.drawText(text, r.withTrimmedLeft(15).withTrimmedRight(6), juce::Justification::centredLeft, true);
}

juce::Font AnalogLookAndFeel::getPopupMenuFont()
{
    return makeMonoFont(11.5f, juce::Font::plain);
}

void AnalogLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour&,
                                             bool isHover,
                                             bool isDown)
{
    const auto r = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool toggled = button.getToggleState();
    const bool darkOnStyle = static_cast<bool>(button.getProperties().getWithDefault("darkActiveStyle", false));
    const bool amberAccent = static_cast<bool>(button.getProperties().getWithDefault("amberButton", false));

    juce::Graphics::ScopedSaveState saved(g);
    if (!button.isEnabled())
        g.setOpacity(0.40f);

    if (darkOnStyle)
    {
        if (toggled)
        {
            g.setColour(isHover ? juce::Colour(0xff25282d) : juce::Colour(0xff1a1c1f));
            g.fillRoundedRectangle(r, 2.5f);
            g.setColour(juce::Colour(0xff424852));
            g.drawRoundedRectangle(r, 2.5f, 1.0f);
        }
        else
        {
            g.setColour(isHover ? juce::Colour(0xffb4bac2) : juce::Colour(0xffa6acb4));
            g.fillRoundedRectangle(r, 2.5f);
            g.setColour(juce::Colour(0xff7c828a));
            g.drawRoundedRectangle(r, 2.5f, 1.0f);
        }
        return;
    }

    if (toggled || amberAccent)
    {
        juce::Colour top = isDown ? juce::Colour(0xffb35f0d) : (isHover ? juce::Colour(0xffe89226) : juce::Colour(0xffd97e1c));
        juce::Colour bot = juce::Colour(0xffa3560b);
        g.setGradientFill(juce::ColourGradient(top, r.getTopLeft(), bot, r.getBottomLeft(), false));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(juce::Colour(0xff6b3806));
        g.drawRoundedRectangle(r, 3.0f, 1.1f);
        return;
    }

    juce::Colour top = isHover ? juce::Colour(0xffd8dce2) : juce::Colour(0xffc9cdd4);
    juce::Colour bot = isDown  ? juce::Colour(0xff9aa0a8) : juce::Colour(0xffb0b6be);
    g.setGradientFill(juce::ColourGradient(top, r.getTopLeft(), bot, r.getBottomLeft(), false));
    g.fillRoundedRectangle(r, 3.0f);

    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.drawHorizontalLine(static_cast<int>(r.getY() + 1.0f), r.getX() + 2.0f, r.getRight() - 2.0f);

    g.setColour(juce::Colour(0xff6c727a));
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
}

void AnalogLookAndFeel::drawButtonText(juce::Graphics& g,
                                       juce::TextButton& button,
                                       bool,
                                       bool)
{
    const bool toggled = button.getToggleState();
    const bool darkOnStyle = static_cast<bool>(button.getProperties().getWithDefault("darkActiveStyle", false));
    const bool amberAccent = static_cast<bool>(button.getProperties().getWithDefault("amberButton", false));

    juce::Graphics::ScopedSaveState saved(g);
    if (!button.isEnabled())
        g.setOpacity(0.45f);

    if (darkOnStyle)
        g.setColour(toggled ? juce::Colour(0xfff3b64c) : juce::Colour(0xff30343a));
    else if (toggled || amberAccent)
        g.setColour(juce::Colour(0xff14110e));
    else
        g.setColour(juce::Colour(0xff202328));

    const float fontH = juce::jlimit(9.5f, 11.5f, static_cast<float>(button.getHeight()) * 0.45f);
    g.setFont(makeMonoFont(fontH, juce::Font::bold));
    g.drawFittedText(button.getButtonText(),
                     button.getLocalBounds().reduced(4, 1),
                     juce::Justification::centred, 1, 0.85f);
}

juce::Rectangle<int> AnalogLookAndFeel::getTooltipBounds(const juce::String& tipText,
                                                         juce::Point<int> screenPos,
                                                         juce::Rectangle<int> parentArea)
{
    const juce::AttributedString s(tipText);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, 290.0f);
    const int w = juce::jlimit(120, 310, static_cast<int>(std::ceil(tl.getWidth())) + 20);
    const int h = juce::jlimit(28, 120, static_cast<int>(std::ceil(tl.getHeight())) + 16);

    return juce::Rectangle<int>(screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 14,
                                screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 12) : screenPos.y + 18,
                                w, h).constrainedWithin(parentArea.reduced(6));
}

void AnalogLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    g.setColour(juce::Colour(0xff121619).withAlpha(0.97f));
    g.fillRoundedRectangle(bounds, 4.0f);

    g.setColour(juce::Colour(0xff6b7480));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.1f);

    // Subtle amber accent bar on left edge
    g.setColour(juce::Colour(0xfff3b64c));
    g.fillRoundedRectangle(1.5f, 4.0f, 2.5f, static_cast<float>(height) - 8.0f, 1.0f);

    juce::AttributedString attr;
    attr.setJustification(juce::Justification::centredLeft);
    attr.append(text, makeSansFont(11.5f, juce::Font::plain), juce::Colour(0xffe8edf4));

    juce::TextLayout tl;
    tl.createLayout(attr, static_cast<float>(width - 18));
    tl.draw(g, juce::Rectangle<float>(10.0f, 5.0f, static_cast<float>(width - 16), static_cast<float>(height - 10)));
}

void AnalogLookAndFeel::drawBrushedSteelFaceplate(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    juce::ColourGradient base(juce::Colour(0xffe1e4e8), 0.0f, static_cast<float>(bounds.getY()),
                              juce::Colour(0xffbcc1c8), 0.0f, static_cast<float>(bounds.getBottom()), false);
    base.addColour(0.22, juce::Colour(0xffced2d7));
    base.addColour(0.58, juce::Colour(0xffc3c7cd));
    base.addColour(0.84, juce::Colour(0xffd2d6db));
    g.setGradientFill(base);
    g.fillRect(bounds);

    // Subtle horizontal brushed-aluminum grain
    for (int y = bounds.getY(); y < bounds.getBottom(); y += 2)
    {
        g.setColour((y % 4 == 0) ? juce::Colours::white.withAlpha(0.085f)
                                 : juce::Colours::black.withAlpha(0.032f));
        g.drawHorizontalLine(y, static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
    }

    // Top specular highlight and bottom bevel shadow
    g.setColour(juce::Colours::white.withAlpha(0.75f));
    g.drawHorizontalLine(bounds.getY(), static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.drawHorizontalLine(bounds.getBottom() - 1, static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
}

void AnalogLookAndFeel::drawRecessedSectionPanel(juce::Graphics& g,
                                                 juce::Rectangle<float> bounds,
                                                 const juce::String& title,
                                                 const juce::String& subtitle,
                                                 float headerHeight)
{
    // Recessed brushed-steel hardware sub-panel matching brushed-steel-recessed in web preview
    juce::ColourGradient fill(juce::Colour(0xffc6cbd1), bounds.getTopLeft(),
                              juce::Colour(0xffbcc2c9), bounds.getBottomLeft(), false);
    g.setGradientFill(fill);
    g.fillRoundedRectangle(bounds, 4.0f);

    // Subtle inset top shadow + outer hairline border
    g.setColour(juce::Colours::black.withAlpha(0.11f));
    g.drawHorizontalLine(static_cast<int>(bounds.getY() + 1.0f), bounds.getX() + 3.0f, bounds.getRight() - 3.0f);
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawHorizontalLine(static_cast<int>(bounds.getBottom() + 0.5f), bounds.getX() + 3.0f, bounds.getRight() - 3.0f);

    g.setColour(juce::Colour(0xff8c929a));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

    // Header divider line
    const float divY = bounds.getY() + headerHeight;
    g.setColour(juce::Colour(0xff9da3ab));
    g.drawHorizontalLine(static_cast<int>(divY), bounds.getX() + 10.0f, bounds.getRight() - 10.0f);
    g.setColour(juce::Colours::white.withAlpha(0.28f));
    g.drawHorizontalLine(static_cast<int>(divY + 1.0f), bounds.getX() + 10.0f, bounds.getRight() - 10.0f);

    // Engraved uppercase section title
    g.setColour(juce::Colour(0xff25282c));
    g.setFont(makeSansFont(11.5f, juce::Font::bold));
    g.drawText(title,
               juce::Rectangle<float>(bounds.getX() + 11.0f, bounds.getY() + 2.0f, bounds.getWidth() - 22.0f, headerHeight - 3.0f),
               juce::Justification::centredLeft, true);

    if (subtitle.isNotEmpty())
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText(makeSansFont(11.5f, juce::Font::bold), title, 0.0f, 0.0f);
        const float titleW = ga.getBoundingBox(0, -1, true).getWidth();
        g.setColour(juce::Colour(0xff4c525a));
        g.setFont(makeMonoFont(9.5f, juce::Font::plain));
        g.drawText(subtitle,
                   juce::Rectangle<float>(bounds.getX() + 22.0f + titleW, bounds.getY() + 2.0f,
                                          juce::jmax(10.0f, bounds.getWidth() - titleW - 34.0f), headerHeight - 3.0f),
                   juce::Justification::centredLeft, true);
    }
}

void AnalogLookAndFeel::drawWallSubCard(juce::Graphics& g,
                                        juce::Rectangle<float> bounds,
                                        const juce::String& wallTitle,
                                        bool isAmberAccent,
                                        bool enabled)
{
    juce::Graphics::ScopedSaveState saved(g);
    if (!enabled)
        g.setOpacity(0.65f);

    g.setColour(enabled ? juce::Colour(0xffc9cdd3) : juce::Colour(0xffb8bdc4));
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(juce::Colour(0xff8c929a));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 3.0f, 1.0f);

    g.setColour(isAmberAccent ? juce::Colour(0xff9c4c07) : juce::Colour(0xff115e59));
    g.setFont(makeSansFont(10.5f, juce::Font::bold));
    g.drawText(wallTitle,
               juce::Rectangle<float>(bounds.getX() + 8.0f, bounds.getY() + 4.0f, bounds.getWidth() - 56.0f, 16.0f),
               juce::Justification::centredLeft, true);
}

void AnalogLookAndFeel::drawWalnutSideCheek(juce::Graphics& g, juce::Rectangle<int> bounds, bool isLeft)
{
    juce::ColourGradient wood(juce::Colour(0xff5e371e), static_cast<float>(bounds.getX()), 0.0f,
                              juce::Colour(0xff381e0f), static_cast<float>(bounds.getRight()), 0.0f, false);
    wood.addColour(0.35, juce::Colour(0xff4d2a16));
    g.setGradientFill(wood);
    g.fillRect(bounds);

    for (int x = bounds.getX(); x < bounds.getRight(); x += 3)
    {
        g.setColour((x % 6 == 0) ? juce::Colour(0xff231006).withAlpha(0.36f)
                                 : juce::Colour(0xff8c5530).withAlpha(0.14f));
        g.drawVerticalLine(x, static_cast<float>(bounds.getY()), static_cast<float>(bounds.getBottom()));
    }

    g.setColour(juce::Colours::black.withAlpha(0.50f));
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
