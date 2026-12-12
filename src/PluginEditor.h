#pragma once

#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "gui/AnalogLookAndFeel.h"
#include "gui/ResponseDisplay.h"

class ThermionEditor final : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit ThermionEditor (ThermionProcessor&);
    ~ThermionEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using Apvts = juce::AudioProcessorValueTreeState;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label  label;
        std::unique_ptr<Apvts::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void addKnob (Knob&, const char* parameterId, const juce::String& title);
    void addToggle (juce::ToggleButton&, std::unique_ptr<Apvts::ButtonAttachment>&, const char* parameterId, const juce::String& title);
    void addSelector (juce::ComboBox&, std::unique_ptr<Apvts::ComboBoxAttachment>&, const char* parameterId,
                      const juce::StringArray& items, const juce::String& title);

    ThermionProcessor& thermionProcessor;

    // Declared before every component that uses it, hence destroyed after them.
    apd::AnalogLookAndFeel lookAndFeel;
    juce::TooltipWindow    tooltips { this };
    apd::ResponseDisplay   display;

    Knob drive, bias, saturation, emphasis, mix, output;

    juce::ComboBox     presets, oversampling, osFilter;
    juce::ToggleButton autoGain, bypass;

    std::unique_ptr<Apvts::ComboBoxAttachment> oversamplingAttachment, osFilterAttachment;
    std::unique_ptr<Apvts::ButtonAttachment>   autoGainAttachment, bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThermionEditor)
};
