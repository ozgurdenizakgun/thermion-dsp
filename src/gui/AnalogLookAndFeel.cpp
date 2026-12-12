#include "AnalogLookAndFeel.h"

namespace apd
{

AnalogLookAndFeel::AnalogLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, colours::engraved);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, colours::engraved);
    setColour (juce::ComboBox::textColourId, colours::engraved);
    setColour (juce::ComboBox::backgroundColourId, colours::screen);
    setColour (juce::ComboBox::outlineColourId, colours::dim.withAlpha (0.5f));
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::textColourId, colours::engraved);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::amber);
    setColour (juce::PopupMenu::highlightedTextColourId, colours::screen);
    setColour (juce::ToggleButton::textColourId, colours::engraved);
}

juce::Font AnalogLookAndFeel::font (float height, bool bold)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

void AnalogLookAndFeel::drawPanel (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto area = bounds.toFloat();
    g.setGradientFill (juce::ColourGradient (colours::panelLight, 0.0f, area.getY(), colours::panel, 0.0f, area.getBottom(), false));
    g.fillRect (area);

    // Brushed-metal grain; a deterministic pattern so that repaints do not flicker.
    juce::Random random (1978);

    for (int y = bounds.getY(); y < bounds.getBottom(); y += 2)
    {
        g.setColour (juce::Colours::white.withAlpha (0.006f + 0.014f * random.nextFloat()));
        g.drawHorizontalLine (y, area.getX(), area.getRight());
    }

    const auto screw = [&g] (float cx, float cy, float angle)
    {
        constexpr float r = 5.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9b1a0), cx - r, cy - r, juce::Colour (0xff57514a), cx + r, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);
        g.setColour (colours::screen);
        const float dx = std::cos (angle) * (r - 1.0f), dy = std::sin (angle) * (r - 1.0f);
        g.drawLine (cx - dx, cy - dy, cx + dx, cy + dy, 1.4f);
    };

    constexpr float inset = 11.0f;
    screw (area.getX() + inset, area.getY() + inset, 0.4f);
    screw (area.getRight() - inset, area.getY() + inset, 1.2f);
    screw (area.getX() + inset, area.getBottom() - inset, 2.3f);
    screw (area.getRight() - inset, area.getBottom() - inset, 0.9f);
}

void AnalogLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                          float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = bounds.getCentre();
    const float radius = 0.5f * juce::jmin (bounds.getWidth(), bounds.getHeight()) - 2.0f;
    const float knobRadius = radius * 0.72f;
    const float angle = startAngle + position * (endAngle - startAngle);

    // Engraved scale; ticks light up from the reset position (centre for bipolar controls).
    const bool bipolar = slider.getMinimum() < 0.0;
    const float origin = bipolar ? 0.5f : 0.0f;
    constexpr int numTicks = 21;

    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = startAngle + t * (endAngle - startAngle);
        const bool major = i % 5 == 0;
        const bool lit = t >= juce::jmin (origin, position) - 0.001f && t <= juce::jmax (origin, position) + 0.001f;
        const auto inner = centre.getPointOnCircumference (radius * 0.82f, a);
        const auto outer = centre.getPointOnCircumference (radius * (major ? 1.0f : 0.92f), a);
        g.setColour (lit ? colours::amber : colours::dim.withAlpha (0.55f));
        g.drawLine ({ inner, outer }, major ? 1.8f : 1.1f);
    }

    // Shadow, bakelite skirt, machined cap
    const auto disc = [&centre] (float r) { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (centre); };

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (disc (knobRadius).translated (0.0f, 3.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4b443c), centre.x, centre.y - knobRadius,
                                             juce::Colour (0xff16130f), centre.x, centre.y + knobRadius, false));
    g.fillEllipse (disc (knobRadius));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (disc (knobRadius), 1.0f);

    const float capRadius = knobRadius * 0.66f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffcfc6b4), centre.x - capRadius, centre.y - capRadius,
                                             juce::Colour (0xff6d665a), centre.x + capRadius, centre.y + capRadius, false));
    g.fillEllipse (disc (capRadius));

    const auto pointerStart = centre.getPointOnCircumference (capRadius * 0.35f, angle);
    const auto pointerEnd   = centre.getPointOnCircumference (knobRadius * 0.94f, angle);
    g.setColour (slider.isMouseOverOrDragging() ? colours::amber : colours::engraved);
    g.drawLine ({ pointerStart, pointerEnd }, 2.6f);

    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (colours::amber.withAlpha (0.6f));
        g.drawEllipse (disc (knobRadius + 2.0f), 1.2f);
    }
}

void AnalogLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    auto area = button.getLocalBounds().toFloat();
    const auto lamp = area.removeFromLeft (area.getHeight()).withSizeKeepingCentre (12.0f, 12.0f);
    const bool on = button.getToggleState();

    if (on)
    {
        g.setColour (colours::amber.withAlpha (0.25f));
        g.fillEllipse (lamp.expanded (4.0f));
    }

    g.setColour (on ? colours::amber : juce::Colour (0xff4a3520));
    g.fillEllipse (lamp);
    g.setColour (highlighted || button.hasKeyboardFocus (false) ? colours::engraved : colours::dim);
    g.drawEllipse (lamp, 1.2f);

    g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.setFont (font (13.0f));
    g.drawFittedText (button.getButtonText(), area.toNearestInt(), juce::Justification::centredLeft, 1);
}

void AnalogLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                      int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int> (width, height).toFloat().reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (area, 3.0f);
    g.setColour (box.isMouseOver (true) || box.hasKeyboardFocus (true) ? colours::amber
                                                                       : box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (area, 3.0f, 1.0f);

    const float cx = area.getRight() - 12.0f, cy = area.getCentreY();
    juce::Path arrow;
    arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.5f);
    g.setColour (colours::amber);
    g.fillPath (arrow);
}

void AnalogLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font AnalogLookAndFeel::getComboBoxFont (juce::ComboBox&) { return font (13.0f); }
juce::Font AnalogLookAndFeel::getPopupMenuFont()                { return font (14.0f); }

} // namespace apd
