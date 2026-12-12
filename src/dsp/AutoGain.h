#pragma once

#include "MathUtils.h"

namespace apd
{

/** Slow loudness matching between the dry and the wet signal.

    Compares mean-square levels over ~300 ms and drives a smoothed make-up gain. Long time
    constants keep the gain modulation far below audibility; the gain is frozen during silence so
    that tails and pauses are not pumped up.
*/
class AutoGain
{
public:
    void prepare (double sampleRate) noexcept
    {
        energyCoefficient = 1.0 - std::exp (-1.0 / (0.300 * sampleRate));
        gainCoefficient   = 1.0 - std::exp (-1.0 / (0.050 * sampleRate));
        reset (1.0);
    }

    /** driveGain seeds the make-up gain, so that enabling a large drive does not start with a burst. */
    void reset (double driveGain) noexcept
    {
        dryEnergy = wetEnergy = 0.0;
        gain = clampTo (1.0 / std::max (driveGain, 1.0e-6), kMinGain, kMaxGain);
    }

    /** Instantaneous powers (averaged over the channels) in, make-up gain out. */
    double processSample (double dryPower, double wetPower) noexcept
    {
        dryEnergy += energyCoefficient * (dryPower - dryEnergy);
        wetEnergy += energyCoefficient * (wetPower - wetEnergy);

        if (dryEnergy > kGate && wetEnergy > kGate * 1.0e-3)
        {
            const double target = clampTo (std::sqrt (dryEnergy / wetEnergy), kMinGain, kMaxGain);
            gain += gainCoefficient * (target - gain);
        }

        return gain;
    }

    double getGain() const noexcept { return gain; }

private:
    static constexpr double kGate    = 1.0e-7;  // -70 dBFS mean square
    static constexpr double kMinGain = 0.0158;  // -36 dB
    static constexpr double kMaxGain = 4.0;     // +12 dB

    double energyCoefficient = 0.0, gainCoefficient = 0.0;
    double dryEnergy = 0.0, wetEnergy = 0.0, gain = 1.0;
};

} // namespace apd
