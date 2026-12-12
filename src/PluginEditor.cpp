#include "PluginEditor.h"

#include "Presets.h"

using namespace apd;

ThermionEditor::ThermionEditor (ThermionProcessor& p)
    : AudioProcessorEditor (p), thermionProcessor (p), display (p)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (display);

    addKnob (drive,      params::drive,      "DRIVE");
    addKnob (bias,       params::bias,       "BIAS");
    addKnob (saturation, params::saturation, "SATURATION");
    addKnob (emphasis,   params::emphasis,   "EMPHASIS");
    addKnob (mix,        params::mix,        "MIX");
    addKnob (output,     params::output,     "OUTPUT");

    drive.slider.setTooltip ("Level into the 12AX7 grid: 0 dBFS = 1 V at 0 dB");
    bias.slider.setTooltip ("Cathode resistor: negative = cold (cutoff), positive = hot (grid current)");
    saturation.slider.setTooltip ("Record head field in the Jiles-Atherton tape model");
    emphasis.slider.setTooltip ("Treble boost before the tape, matching cut after it");
    mix.slider.setTooltip ("Latency-aligned dry / wet balance");
    output.slider.setTooltip ("Final level");

    addSelector (oversampling, oversamplingAttachment, params::oversampling, params::oversamplingNames(), "Oversampling");
    addSelector (osFilter, osFilterAttachment, params::osFilter, params::osFilterNames(), "Oversampling filter");
    addToggle (autoGain, autoGainAttachment, params::autoGain, "Auto gain");
    addToggle (bypass, bypassAttachment, params::bypass, "Bypass");

    for (int i = 0; i < static_cast<int> (factoryPresets.size()); ++i)
        presets.addItem (factoryPresets[static_cast<size_t> (i)].name, i + 1);

    presets.setTitle ("Factory preset");
    presets.setSelectedId (thermionProcessor.getCurrentProgram() + 1, juce::dontSendNotification);
    presets.onChange = [this] { thermionProcessor.setCurrentProgram (presets.getSelectedId() - 1); };
    addAndMakeVisible (presets);

    setSize (780, 480);
    startTimerHz (5);
}

ThermionEditor::~ThermionEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ThermionEditor::addKnob (Knob& knob, const char* parameterId, const juce::String& title)
{
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    knob.slider.setTitle (title);
    addAndMakeVisible (knob.slider);

    knob.label.setText (title, juce::dontSendNotification);
    knob.label.setFont (AnalogLookAndFeel::font (12.5f, true));
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (knob.label);

    // The attachment also takes over range, text conversion and the double-click default.
    knob.attachment = std::make_unique<Apvts::SliderAttachment> (thermionProcessor.state, parameterId, knob.slider);
}

void ThermionEditor::addToggle (juce::ToggleButton& button, std::unique_ptr<Apvts::ButtonAttachment>& attachment,
                                     const char* parameterId, const juce::String& title)
{
    button.setButtonText (title);
    addAndMakeVisible (button);
    attachment = std::make_unique<Apvts::ButtonAttachment> (thermionProcessor.state, parameterId, button);
}

void ThermionEditor::addSelector (juce::ComboBox& box, std::unique_ptr<Apvts::ComboBoxAttachment>& attachment,
                                       const char* parameterId, const juce::StringArray& items, const juce::String& title)
{
    box.addItemList (items, 1);
    box.setTitle (title);
    box.setTooltip (title);
    addAndMakeVisible (box);
    attachment = std::make_unique<Apvts::ComboBoxAttachment> (thermionProcessor.state, parameterId, box);
}

/** Follows program changes made by the host. */
void ThermionEditor::timerCallback()
{
    const int id = thermionProcessor.getCurrentProgram() + 1;

    if (presets.getSelectedId() != id && ! presets.isPopupActive())
        presets.setSelectedId (id, juce::dontSendNotification);
}

void ThermionEditor::paint (juce::Graphics& g)
{
    AnalogLookAndFeel::drawPanel (g, getLocalBounds());

    g.setColour (colours::engraved);
    g.setFont (AnalogLookAndFeel::font (20.0f, true));
    g.drawText ("THERMION", juce::Rectangle<int> (30, 12, 116, 28), juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (AnalogLookAndFeel::font (12.0f));
    g.drawText ("12AX7 TRIODE + MAGNETIC TAPE", juce::Rectangle<int> (150, 14, 230, 28), juce::Justification::centredLeft);
}

void ThermionEditor::resized()
{
    auto area = getLocalBounds().reduced (28, 12);

    auto header = area.removeFromTop (28);
    bypass.setBounds (header.removeFromRight (86));
    header.removeFromRight (10);
    presets.setBounds (header.removeFromRight (190).reduced (0, 1));

    area.removeFromTop (10);
    display.setBounds (area.removeFromTop (210));
    area.removeFromTop (12);

    auto footer = area.removeFromBottom (26);
    oversampling.setBounds (footer.removeFromLeft (76));
    footer.removeFromLeft (10);
    osFilter.setBounds (footer.removeFromLeft (160));
    footer.removeFromLeft (18);
    autoGain.setBounds (footer.removeFromLeft (110));
    area.removeFromBottom (8);

    Knob* const knobs[] = { &drive, &bias, &saturation, &emphasis, &mix, &output };
    const int slot = area.getWidth() / 6;

    for (auto* knob : knobs)
    {
        auto cell = area.removeFromLeft (slot);
        knob->label.setBounds (cell.removeFromTop (18));
        knob->slider.setBounds (cell.reduced (6, 0));
    }
}
