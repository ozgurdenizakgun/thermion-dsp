#pragma once

#include <array>

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/Oversampler.h"

namespace apd::params
{

inline constexpr const char* drive        = "drive";
inline constexpr const char* saturation   = "saturation";
inline constexpr const char* bias         = "bias";
inline constexpr const char* emphasis     = "emphasis";
inline constexpr const char* mix          = "mix";
inline constexpr const char* output       = "output";
inline constexpr const char* autoGain     = "autogain";
inline constexpr const char* oversampling = "oversampling";
inline constexpr const char* osFilter     = "osfilter";
inline constexpr const char* bypass       = "bypass";

inline constexpr std::array<int, 3> oversamplingFactors { 1, 4, 8 };

inline juce::StringArray oversamplingNames()  { return { "1x", "4x", "8x" }; }
inline juce::StringArray osFilterNames()      { return { "Linear phase FIR", "Low latency IIR" }; }

inline OversamplingConfig toOversamplingConfig (float factorIndex, float filterIndex) noexcept
{
    const int index = juce::jlimit (0, 2, juce::roundToInt (factorIndex));
    OversamplingConfig config;
    config.factor = oversamplingFactors[static_cast<size_t> (index)];
    config.filter = filterIndex >= 0.5f ? OversamplingFilter::lowLatencyIir : OversamplingFilter::linearPhaseFir;
    return config;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using Float  = juce::AudioParameterFloat;
    using Choice = juce::AudioParameterChoice;
    using Bool   = juce::AudioParameterBool;
    using Range  = juce::NormalisableRange<float>;

    const auto id = [] (const char* name) { return juce::ParameterID { name, 1 }; };

    const auto decibels = juce::AudioParameterFloatAttributes()
                              .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; });
    const auto percent  = juce::AudioParameterFloatAttributes()
                              .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<Float>  (id (drive),      "Tube Drive",      Range (0.0f, 30.0f, 0.01f),     6.0f,   decibels));
    layout.add (std::make_unique<Float>  (id (bias),       "Tube Bias",       Range (-100.0f, 100.0f, 0.1f),  0.0f,   percent));
    layout.add (std::make_unique<Float>  (id (saturation), "Tape Saturation", Range (0.0f, 100.0f, 0.1f),     35.0f,  percent));
    layout.add (std::make_unique<Float>  (id (emphasis),   "Tape Emphasis",   Range (0.0f, 12.0f, 0.01f),     6.0f,   decibels));
    layout.add (std::make_unique<Float>  (id (mix),        "Mix",             Range (0.0f, 100.0f, 0.1f),     100.0f, percent));
    layout.add (std::make_unique<Float>  (id (output),     "Output",          Range (-24.0f, 24.0f, 0.01f),   0.0f,   decibels));
    layout.add (std::make_unique<Bool>   (id (autoGain),   "Auto Gain",       true));
    layout.add (std::make_unique<Bool>   (id (bypass),     "Bypass",          false));

    // Switching these restarts the filters and changes the latency, so hosts should not automate them.
    const auto fixed = juce::AudioParameterChoiceAttributes().withAutomatable (false);
    layout.add (std::make_unique<Choice> (id (oversampling), "Oversampling",        oversamplingNames(), 1, fixed));
    layout.add (std::make_unique<Choice> (id (osFilter),     "Oversampling Filter", osFilterNames(),     0, fixed));

    return layout;
}

} // namespace apd::params
