#pragma once

#include "MathUtils.h"

namespace apd
{

/** Matched first-order high-shelf pair around the tape stage.

        pre (s) = (K s + w) / (s + w)        de (s) = (s + w) / (K s + w)

    Both are trapezoidal (TPT) filters that share the same frequency warping, so at a constant
    setting the product pre * de is exactly 1 at every frequency.
*/
class EmphasisShelf
{
public:
    enum class Type { pre, de };

    void prepare (double newSampleRate, double cornerHz, Type newType) noexcept
    {
        warped = std::tan (kPi * std::min (cornerHz, 0.45 * newSampleRate) / newSampleRate);
        type = newType;
        updateCoefficients();
        reset();
    }

    void reset() noexcept { state = 0.0; }

    void setGainDb (double db) noexcept
    {
        if (db == currentDb)
            return;

        currentDb = db;
        updateCoefficients();
    }

    double processSample (double x) noexcept
    {
        const double v  = (x - state) * g;
        const double lp = v + state;
        state = lp + v;
        return lp + highGain * (x - lp);
    }

private:
    void updateCoefficients() noexcept
    {
        const double shelf = dbToGain (currentDb);
        const double w = type == Type::pre ? warped : warped / shelf;
        highGain = type == Type::pre ? shelf : 1.0 / shelf;
        g = w / (1.0 + w);
    }

    Type   type = Type::pre;
    double warped = 0.1, currentDb = 0.0;
    double g = 0.1, highGain = 1.0, state = 0.0;
};

} // namespace apd
