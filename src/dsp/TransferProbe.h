#pragma once

#include <array>

#include "EmphasisFilter.h"
#include "JilesAthertonTape.h"
#include "TriodeStage.h"

namespace apd
{

/** Off-line measurement of the non-linear path for the GUI: feeds a 1 kHz sine through a private
    copy of the models and returns one steady-state cycle (transfer loop) plus its harmonics.
    Runs on the message thread and never touches the state of the audio engine. */
class TransferProbe
{
public:
    static constexpr int kPointsPerCycle = 192;
    static constexpr int kNumHarmonics   = 8;

    struct Settings
    {
        double amplitude = 0.5, driveGain = 1.0, saturation = 0.5, bias = 0.0, emphasisDb = 6.0;

        bool operator== (const Settings& o) const noexcept
        {
            return amplitude == o.amplitude && driveGain == o.driveGain && saturation == o.saturation
                && bias == o.bias && emphasisDb == o.emphasisDb;
        }
    };

    struct Result
    {
        std::array<double, kPointsPerCycle> input {}, output {}; // input and output of one cycle
        std::array<double, kNumHarmonics>   harmonicDb {};       // relative to the fundamental
        double peak = 0.0, thd = 0.0;
    };

    void measure (const Settings& settings, Result& result) noexcept
    {
        constexpr double frequency  = 1000.0;
        constexpr double rate       = frequency * kPointsPerCycle;
        constexpr int    warmCycles = 40; // ~4 time constants of the cathode bypass

        tube.prepare (rate);
        tube.setBias (settings.bias);
        tube.reset();
        tape.prepare (rate);
        tape.setSaturation (settings.saturation);
        pre.prepare (rate, 4000.0, EmphasisShelf::Type::pre);
        de.prepare (rate, 4000.0, EmphasisShelf::Type::de);
        pre.setGainDb (settings.emphasisDb);
        de.setGainDb (settings.emphasisDb);

        double mean = 0.0;

        for (int cycle = 0; cycle <= warmCycles; ++cycle)
        {
            for (int i = 0; i < kPointsPerCycle; ++i)
            {
                const double x = settings.amplitude * std::sin (2.0 * kPi * i / kPointsPerCycle);
                const double y = de.processSample (tape.processSample (pre.processSample (tube.processSample (x * settings.driveGain))));

                if (cycle == warmCycles)
                {
                    result.input[static_cast<size_t> (i)]  = x;
                    result.output[static_cast<size_t> (i)] = y;
                    mean += y / kPointsPerCycle;
                }
            }
        }

        result.peak = 0.0;

        for (auto& y : result.output)
        {
            y -= mean;
            result.peak = std::max (result.peak, std::abs (y));
        }

        double fundamental = 1.0e-12, distortion = 0.0;

        for (int h = 1; h <= kNumHarmonics; ++h)
        {
            double re = 0.0, im = 0.0;

            for (int i = 0; i < kPointsPerCycle; ++i)
            {
                const double angle = 2.0 * kPi * ((h * i) % kPointsPerCycle) / kPointsPerCycle;
                re += result.output[static_cast<size_t> (i)] * std::cos (angle);
                im += result.output[static_cast<size_t> (i)] * std::sin (angle);
            }

            const double magnitude = std::sqrt (re * re + im * im);

            if (h == 1)
                fundamental = std::max (magnitude, 1.0e-12);
            else
                distortion += magnitude * magnitude;

            result.harmonicDb[static_cast<size_t> (h - 1)] = 20.0 * std::log10 (std::max (magnitude / fundamental, 1.0e-9));
        }

        result.thd = std::sqrt (distortion) / fundamental;
    }

private:
    TriodeStage   tube;
    TapeStage     tape;
    EmphasisShelf pre, de;
};

} // namespace apd
