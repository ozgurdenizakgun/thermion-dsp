#pragma once

#include <array>

namespace apd
{

/** Values for FactoryPreset::oversampling: an index into params::oversamplingFactors, or "leave the
    user's current setting alone". */
inline constexpr int keepOversampling = -1;
inline constexpr int oversampling8x   = 2;

/** Factory presets, exposed to hosts as programs. Values are in parameter units. The order is part
    of saved sessions (stored as program index), so new presets go at the end.

    Levels assume Auto Gain is on (the default). */
struct FactoryPreset
{
    const char* name;
    float drive, bias, saturation, emphasis, mix, output;
    int oversampling;
};

inline constexpr std::array<FactoryPreset, 12> factoryPresets {{
    //  name                 drive    bias    sat    emph   mix     out   oversampling
    { "Default",              6.0f,   0.0f,  35.0f,  6.0f, 100.0f, 0.0f, keepOversampling },
    { "Clean Tube Warmth",    3.0f,  10.0f,   5.0f,  3.0f, 100.0f, 0.0f, keepOversampling },
    { "Bus Glue",             4.0f,   0.0f,  45.0f,  6.0f,  60.0f, 0.0f, keepOversampling },
    { "Hot Tape",             2.0f,   0.0f,  75.0f,  9.0f, 100.0f, 0.0f, keepOversampling },
    { "Cold Bias Crunch",    16.0f, -70.0f,  30.0f,  4.0f, 100.0f, 0.0f, keepOversampling },
    { "Parallel Drum Smash", 22.0f,  20.0f,  80.0f,  8.0f,  35.0f, 0.0f, keepOversampling },
    { "Overloaded Deck",     26.0f,  40.0f, 100.0f, 10.0f, 100.0f, 0.0f, keepOversampling },

    // Calibrated with sine tones between -18 and -2 dBFS: output RMS within 0.15 dB of the input.
    { "Vocal Warmth",         8.0f,   0.0f,  12.0f,  4.0f,  75.0f, 0.0f, oversampling8x },
    { "808 Harmonics",       14.0f,  15.0f,  60.0f,  3.0f,  80.0f, 0.0f, oversampling8x },
    { "Drum Bus Punch",       4.0f,   0.0f,  65.0f,  6.0f,  42.0f, 0.0f, oversampling8x },
    { "Guitar Grit",         20.0f, -60.0f,  45.0f,  5.0f, 100.0f, 0.0f, oversampling8x },
    { "Master Tape Glue",     2.0f,   0.0f,  25.0f,  5.0f,  25.0f, 0.0f, oversampling8x },
}};

} // namespace apd
