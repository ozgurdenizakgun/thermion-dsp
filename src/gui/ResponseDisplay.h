#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/TransferProbe.h"

class ThermionProcessor;

namespace apd
{

/** Transfer loop, harmonic spectrum and level meters.

    The curves come from a private copy of the physical models driven by a 1 kHz sine whose level
    follows the incoming audio, so they show what the circuit does at the level being played.
    Measuring is skipped whenever neither the controls nor the level changed. */
class ResponseDisplay final : public juce::Component,
                              private juce::Timer
{
public:
    explicit ResponseDisplay (ThermionProcessor&);
    ~ResponseDisplay() override;

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    TransferProbe::Settings currentSettings() const;

    void drawTransfer (juce::Graphics&, juce::Rectangle<float>) const;
    void drawHarmonics (juce::Graphics&, juce::Rectangle<float>) const;
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float level, const char* name) const;

    static constexpr float kIdleProbeDb = -6.0f; // probe level while no audio is running

    ThermionProcessor& processor;
    TransferProbe probe;
    TransferProbe::Settings measuredSettings;
    TransferProbe::Result result;

    float inputLevel = 0.0f, outputLevel = 0.0f;
    float probeDb = kIdleProbeDb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResponseDisplay)
};

} // namespace apd
