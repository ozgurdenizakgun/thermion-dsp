#include "ResponseDisplay.h"

#include "../PluginProcessor.h"
#include "AnalogLookAndFeel.h"

namespace apd
{

ResponseDisplay::ResponseDisplay (ThermionProcessor& p) : processor (p)
{
    setOpaque (true);
    setTitle ("Transfer curve and harmonic response");
    measuredSettings = currentSettings();
    probe.measure (measuredSettings, result);
    startTimerHz (24);
}

ResponseDisplay::~ResponseDisplay()
{
    stopTimer();
}

TransferProbe::Settings ResponseDisplay::currentSettings() const
{
    TransferProbe::Settings s;
    s.amplitude  = dbToGain (static_cast<double> (probeDb));
    s.driveGain  = dbToGain (static_cast<double> (processor.getParameterValue (params::drive)));
    s.saturation = static_cast<double> (processor.getParameterValue (params::saturation)) * 0.01;
    s.bias       = static_cast<double> (processor.getParameterValue (params::bias)) * 0.01;
    s.emphasisDb = static_cast<double> (processor.getParameterValue (params::emphasis));
    return s;
}

void ResponseDisplay::timerCallback()
{
    constexpr float release = 0.88f;
    const float previousInput = inputLevel, previousOutput = outputLevel;

    inputLevel  = juce::jmax (processor.consumeInputPeak(), inputLevel * release);
    outputLevel = juce::jmax (processor.consumeOutputPeak(), outputLevel * release);

    // Quantised to 1 dB: avoids re-measuring for inaudible level changes.
    const float inputDb = juce::Decibels::gainToDecibels (inputLevel, -100.0f);
    probeDb = inputDb < -60.0f ? kIdleProbeDb : juce::jlimit (-40.0f, 6.0f, std::round (inputDb));

    const auto settings = currentSettings();
    const bool changed = ! (settings == measuredSettings);

    if (changed)
    {
        measuredSettings = settings;
        probe.measure (settings, result);
    }

    if (changed || std::abs (inputLevel - previousInput) > 1.0e-4f || std::abs (outputLevel - previousOutput) > 1.0e-4f)
        repaint();
}

void ResponseDisplay::paint (juce::Graphics& g)
{
    g.fillAll (colours::screen);

    auto area = getLocalBounds().toFloat().reduced (12.0f, 10.0f);
    auto meters = area.removeFromRight (64.0f);
    area.removeFromRight (14.0f);
    auto transfer = area.removeFromLeft (area.getWidth() * 0.46f);
    area.removeFromLeft (18.0f);

    drawTransfer (g, transfer);
    drawHarmonics (g, area);
    drawMeter (g, meters.removeFromLeft (28.0f), inputLevel, "IN");
    drawMeter (g, meters.removeFromRight (28.0f), outputLevel, "OUT");

    g.setColour (juce::Colours::black);
    g.drawRect (getLocalBounds(), 2);
}

void ResponseDisplay::drawTransfer (juce::Graphics& g, juce::Rectangle<float> area) const
{
    auto header = area.removeFromTop (18.0f);
    g.setFont (AnalogLookAndFeel::font (12.0f));
    g.setColour (colours::dim);
    g.drawText ("TRANSFER LOOP", header, juce::Justification::centredLeft);
    g.drawText ("1 kHz @ " + juce::String (juce::roundToInt (probeDb)) + " dBFS", header, juce::Justification::centredRight);

    g.setColour (colours::dim.withAlpha (0.18f));

    for (int i = 0; i <= 8; ++i)
    {
        const float t = static_cast<float> (i) / 8.0f;
        g.drawVerticalLine (juce::roundToInt (area.getX() + t * area.getWidth()), area.getY(), area.getBottom());
        g.drawHorizontalLine (juce::roundToInt (area.getY() + t * area.getHeight()), area.getX(), area.getRight());
    }

    // Both axes are normalised to the peak, so the shape stays readable at any level.
    const double xScale = 1.0 / juce::jmax (measuredSettings.amplitude, 1.0e-9);
    const double yScale = 1.0 / juce::jmax (result.peak, 1.0e-9);

    juce::Path loop;

    for (int i = 0; i < TransferProbe::kPointsPerCycle; ++i)
    {
        const auto s = static_cast<size_t> (i);
        const auto x = area.getCentreX() + static_cast<float> (result.input[s] * xScale) * 0.47f * area.getWidth();
        const auto y = area.getCentreY() - static_cast<float> (result.output[s] * yScale) * 0.45f * area.getHeight();

        if (i == 0)
            loop.startNewSubPath (x, y);
        else
            loop.lineTo (x, y);
    }

    loop.closeSubPath();
    g.setColour (colours::amber.withAlpha (0.18f));
    g.strokePath (loop, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved));
    g.setColour (colours::amber);
    g.strokePath (loop, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

void ResponseDisplay::drawHarmonics (juce::Graphics& g, juce::Rectangle<float> area) const
{
    constexpr float floorDb = -100.0f;

    auto header = area.removeFromTop (18.0f);
    g.setFont (AnalogLookAndFeel::font (12.0f));
    g.setColour (colours::dim);
    g.drawText ("HARMONICS", header, juce::Justification::centredLeft);
    g.drawText ("THD " + juce::String (100.0 * result.thd, 2) + " %", header, juce::Justification::centredRight);

    auto labels = area.removeFromBottom (16.0f);
    auto scale  = area.removeFromLeft (30.0f);
    labels.removeFromLeft (30.0f);

    for (int db = 0; db >= static_cast<int> (floorDb); db -= 20)
    {
        const float y = area.getY() + area.getHeight() * static_cast<float> (db) / floorDb;
        g.setColour (colours::dim.withAlpha (0.18f));
        g.drawHorizontalLine (juce::roundToInt (y), area.getX(), area.getRight());
        g.setColour (colours::dim);
        g.setFont (AnalogLookAndFeel::font (10.0f));
        g.drawText (juce::String (db), juce::Rectangle<float> (scale.getX(), y - 6.0f, 25.0f, 12.0f), juce::Justification::centredRight);
    }

    const float slot = area.getWidth() / static_cast<float> (TransferProbe::kNumHarmonics);

    for (int h = 1; h <= TransferProbe::kNumHarmonics; ++h)
    {
        const auto level = static_cast<float> (result.harmonicDb[static_cast<size_t> (h - 1)]);
        const float height = area.getHeight() * juce::jlimit (0.0f, 1.0f, 1.0f - level / floorDb);
        const float x = area.getX() + slot * static_cast<float> (h - 1);
        const auto bar = juce::Rectangle<float> (x + slot * 0.2f, area.getBottom() - height, slot * 0.6f, height);

        // Even orders come from the tube's asymmetry, odd orders mostly from the tape.
        g.setColour (h == 1 ? colours::engraved : h % 2 == 0 ? colours::amber : colours::tape);
        g.fillRect (bar);

        g.setColour (colours::dim);
        g.setFont (AnalogLookAndFeel::font (10.0f));
        g.drawText ("H" + juce::String (h), juce::Rectangle<float> (x, labels.getY(), slot, labels.getHeight()), juce::Justification::centred);
    }
}

void ResponseDisplay::drawMeter (juce::Graphics& g, juce::Rectangle<float> area, float level, const char* name) const
{
    const auto label = area.removeFromBottom (16.0f);
    g.setColour (colours::dim);
    g.setFont (AnalogLookAndFeel::font (10.0f));
    g.drawText (name, label, juce::Justification::centred);

    const auto track = area.withSizeKeepingCentre (12.0f, area.getHeight());
    g.setColour (colours::panelLight);
    g.fillRect (track);

    const float db = juce::Decibels::gainToDecibels (level, -100.0f);
    const float proportion = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); // -60 ... +6 dBFS
    g.setColour (db > 0.0f ? juce::Colour (0xffe5533d) : colours::amber);
    g.fillRect (track.withTop (track.getBottom() - proportion * track.getHeight()));

    const float zero = track.getBottom() - track.getHeight() * 60.0f / 66.0f;
    g.setColour (colours::engraved);
    g.drawLine (track.getX() - 3.0f, zero, track.getRight() + 3.0f, zero, 1.0f);
}

} // namespace apd
