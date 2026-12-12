#pragma once

#include <array>
#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Parameters.h"
#include "dsp/AnalogEngine.h"

class ThermionProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    ThermionProcessor();
    ~ThermionProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) noexcept override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) noexcept override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                                { return true; }

    const juce::String getName() const override                    { return JucePlugin_Name; }
    bool acceptsMidi() const override                              { return false; }
    bool producesMidi() const override                             { return false; }
    double getTailLengthSeconds() const override                   { return 0.1; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter; }

    int getNumPrograms() override;
    int getCurrentProgram() override                               { return currentProgram.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override     {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Peak level since the previous call; audio thread -> GUI without locks. */
    float consumeInputPeak() noexcept   { return inputPeak.exchange (0.0f, std::memory_order_relaxed); }
    float consumeOutputPeak() noexcept  { return outputPeak.exchange (0.0f, std::memory_order_relaxed); }

    /** Current value in parameter units. Lock-free; `id` must be one of apd::params. */
    float getParameterValue (const char* id) const noexcept { return state.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState state;

private:
    using LinearSmoother = juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear>;
    using GainSmoother   = juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative>;

    void timerCallback() override;
    void render (juce::AudioBuffer<float>&, bool forceBypass) noexcept;
    void updateTargets (bool forceBypass) noexcept;
    void snapSmoothers() noexcept;
    apd::OversamplingConfig readOversamplingConfig() const noexcept;

    static float peakOf (const juce::AudioBuffer<float>&, int numChannels) noexcept;
    static void  raisePeak (std::atomic<float>& target, float value) noexcept;

    // Cached once in the constructor; reading them on the audio thread is a plain atomic load.
    struct RawParameters
    {
        std::atomic<float>* drive        = nullptr;
        std::atomic<float>* bias         = nullptr;
        std::atomic<float>* saturation   = nullptr;
        std::atomic<float>* emphasis     = nullptr;
        std::atomic<float>* mix          = nullptr;
        std::atomic<float>* output       = nullptr;
        std::atomic<float>* autoGain     = nullptr;
        std::atomic<float>* oversampling = nullptr;
        std::atomic<float>* osFilter     = nullptr;
        std::atomic<float>* bypass       = nullptr;
    } raw;

    juce::AudioProcessorParameter* bypassParameter = nullptr;

    apd::AnalogEngine engine;
    apd::ControlBlock controls;

    GainSmoother   driveSmoother { 1.0 }, outputSmoother { 1.0 };
    LinearSmoother saturationSmoother, biasSmoother, emphasisSmoother, mixSmoother, autoGainSmoother;

    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    std::atomic<int>   engineLatency { 0 };
    std::atomic<int>   currentProgram { 0 };

    static_assert (std::atomic<float>::is_always_lock_free && std::atomic<int>::is_always_lock_free,
                   "GUI <-> audio communication must be lock-free");

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThermionProcessor)
};
