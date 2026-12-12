#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace apd
{

namespace colours
{
inline const juce::Colour panel      { 0xff2b2722 };
inline const juce::Colour panelLight { 0xff3a352e };
inline const juce::Colour engraved   { 0xffe6dcc4 };
inline const juce::Colour dim        { 0xff9a8f7a };
inline const juce::Colour amber      { 0xffffa63d };
inline const juce::Colour tape       { 0xff7fc8b2 };
inline const juce::Colour screen     { 0xff12100d };
}

/** Vintage rack hardware: bakelite knobs with a machined cap, engraved scales, amber lamps. */
class AnalogLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    AnalogLookAndFeel();

    static juce::Font font (float height, bool bold = false);
    static void drawPanel (juce::Graphics&, juce::Rectangle<int> bounds);

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalogLookAndFeel)
};

} // namespace apd
