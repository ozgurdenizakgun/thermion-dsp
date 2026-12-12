#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "Presets.h"

namespace
{
constexpr double kSmoothingSeconds = 0.030;
constexpr const char* kProgramProperty = "program";
}

ThermionProcessor::ThermionProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "Thermion", apd::params::createLayout())
{
    raw.drive        = state.getRawParameterValue (apd::params::drive);
    raw.bias         = state.getRawParameterValue (apd::params::bias);
    raw.saturation   = state.getRawParameterValue (apd::params::saturation);
    raw.emphasis     = state.getRawParameterValue (apd::params::emphasis);
    raw.mix          = state.getRawParameterValue (apd::params::mix);
    raw.output       = state.getRawParameterValue (apd::params::output);
    raw.autoGain     = state.getRawParameterValue (apd::params::autoGain);
    raw.oversampling = state.getRawParameterValue (apd::params::oversampling);
    raw.osFilter     = state.getRawParameterValue (apd::params::osFilter);
    raw.bypass       = state.getRawParameterValue (apd::params::bypass);
    bypassParameter  = state.getParameter (apd::params::bypass);

    startTimerHz (10);
}

ThermionProcessor::~ThermionProcessor()
{
    stopTimer();
}

//==================================================================================================
bool ThermionProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void ThermionProcessor::prepareToPlay (double sampleRate, int)
{
    driveSmoother.reset (sampleRate, kSmoothingSeconds);
    outputSmoother.reset (sampleRate, kSmoothingSeconds);
    saturationSmoother.reset (sampleRate, kSmoothingSeconds);
    biasSmoother.reset (sampleRate, kSmoothingSeconds);
    emphasisSmoother.reset (sampleRate, kSmoothingSeconds);
    mixSmoother.reset (sampleRate, kSmoothingSeconds);
    autoGainSmoother.reset (sampleRate, kSmoothingSeconds);
    updateTargets (false);
    snapSmoothers();

    engine.prepare (sampleRate, readOversamplingConfig());
    engineLatency.store (engine.getLatencySamples());
    setLatencySamples (engine.getLatencySamples());
}

void ThermionProcessor::reset()
{
    engine.reset();
}

apd::OversamplingConfig ThermionProcessor::readOversamplingConfig() const noexcept
{
    return apd::params::toOversamplingConfig (raw.oversampling->load (std::memory_order_relaxed),
                                              raw.osFilter->load (std::memory_order_relaxed));
}

//==================================================================================================
void ThermionProcessor::updateTargets (bool forceBypass) noexcept
{
    const auto load = [] (const std::atomic<float>* p) { return static_cast<double> (p->load (std::memory_order_relaxed)); };

    // Bypass is a click-free move to the latency-aligned dry signal at unity gain.
    const bool bypassed = forceBypass || load (raw.bypass) >= 0.5;

    driveSmoother.setTargetValue (apd::dbToGain (load (raw.drive)));
    biasSmoother.setTargetValue (load (raw.bias) * 0.01);
    saturationSmoother.setTargetValue (load (raw.saturation) * 0.01);
    emphasisSmoother.setTargetValue (load (raw.emphasis));
    autoGainSmoother.setTargetValue (load (raw.autoGain) >= 0.5 ? 1.0 : 0.0);
    mixSmoother.setTargetValue (bypassed ? 0.0 : load (raw.mix) * 0.01);
    outputSmoother.setTargetValue (bypassed ? 1.0 : apd::dbToGain (load (raw.output)));
}

void ThermionProcessor::snapSmoothers() noexcept
{
    const auto snap = [] (auto& s) { s.setCurrentAndTargetValue (s.getTargetValue()); };
    snap (driveSmoother);
    snap (outputSmoother);
    snap (saturationSmoother);
    snap (biasSmoother);
    snap (emphasisSmoother);
    snap (mixSmoother);
    snap (autoGainSmoother);
}

void ThermionProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) noexcept
{
    render (buffer, false);
}

void ThermionProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) noexcept
{
    render (buffer, true);
}

void ThermionProcessor::render (juce::AudioBuffer<float>& buffer, bool forceBypass) noexcept
{
    const juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels(), apd::AnalogEngine::kMaxChannels);

    for (int c = numChannels; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    if (numChannels == 0 || numSamples == 0)
        return;

    updateTargets (forceBypass);
    engine.requestOversampling (readOversamplingConfig());
    raisePeak (inputPeak, peakOf (buffer, numChannels));

    // Fixed-size chunks: the host may send any block size, including more than it announced.
    for (int offset = 0; offset < numSamples; offset += apd::AnalogEngine::kMaxChunk)
    {
        const int n = juce::jmin (apd::AnalogEngine::kMaxChunk, numSamples - offset);

        for (size_t i = 0; i < static_cast<size_t> (n); ++i)
        {
            controls.driveGain[i]  = driveSmoother.getNextValue();
            controls.bias[i]       = biasSmoother.getNextValue();
            controls.saturation[i] = saturationSmoother.getNextValue();
            controls.emphasisDb[i] = emphasisSmoother.getNextValue();
            controls.autoGain[i]   = autoGainSmoother.getNextValue();
            controls.mix[i]        = mixSmoother.getNextValue();
            controls.outputGain[i] = outputSmoother.getNextValue();
        }

        std::array<float*, apd::AnalogEngine::kMaxChannels> channels {};

        for (int c = 0; c < numChannels; ++c)
            channels[static_cast<size_t> (c)] = buffer.getWritePointer (c, offset);

        engine.process (channels.data(), numChannels, n, controls);
    }

    engineLatency.store (engine.getLatencySamples(), std::memory_order_relaxed);
    raisePeak (outputPeak, peakOf (buffer, numChannels));
}

/** setLatencySamples() notifies the host and may lock, so it must never run on the audio thread.
    The audio thread publishes the value and this message-thread timer forwards it. */
void ThermionProcessor::timerCallback()
{
    const int latency = engineLatency.load (std::memory_order_relaxed);

    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

float ThermionProcessor::peakOf (const juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    float peak = 0.0f;

    for (int c = 0; c < numChannels; ++c)
        peak = juce::jmax (peak, buffer.getMagnitude (c, 0, buffer.getNumSamples()));

    return peak;
}

void ThermionProcessor::raisePeak (std::atomic<float>& target, float value) noexcept
{
    // Losing a race against the GUI's exchange() only affects one meter frame.
    if (value > target.load (std::memory_order_relaxed))
        target.store (value, std::memory_order_relaxed);
}

//==================================================================================================
int ThermionProcessor::getNumPrograms()
{
    return static_cast<int> (apd::factoryPresets.size());
}

void ThermionProcessor::setCurrentProgram (int index)
{
    // Some hosts re-send the current program after restoring a session; that must not undo it.
    if (index == currentProgram.load() || ! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;

    currentProgram.store (index);
    const auto& preset = apd::factoryPresets[static_cast<size_t> (index)];

    const auto set = [this] (const char* id, float value)
    {
        if (auto* parameter = state.getParameter (id))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };

    set (apd::params::drive,      preset.drive);
    set (apd::params::bias,       preset.bias);
    set (apd::params::saturation, preset.saturation);
    set (apd::params::emphasis,   preset.emphasis);
    set (apd::params::mix,        preset.mix);
    set (apd::params::output,     preset.output);

    if (preset.oversampling != apd::keepOversampling)
        set (apd::params::oversampling, static_cast<float> (preset.oversampling));
}

const juce::String ThermionProcessor::getProgramName (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return {};

    return apd::factoryPresets[static_cast<size_t> (index)].name;
}

void ThermionProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty (kProgramProperty, currentProgram.load(), nullptr);

    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void ThermionProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;

    const auto tree = juce::ValueTree::fromXml (*xml);
    const int program = tree.getProperty (kProgramProperty, 0);
    currentProgram.store (juce::jlimit (0, getNumPrograms() - 1, program));
    state.replaceState (tree);
}

juce::AudioProcessorEditor* ThermionProcessor::createEditor()
{
    return new ThermionEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThermionProcessor();
}
