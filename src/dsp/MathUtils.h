#pragma once

#include <algorithm>
#include <cmath>

namespace apd
{

inline constexpr double kPi = 3.14159265358979323846;

/** Numerically safe ln(1 + e^x): never overflows, keeps full relative precision for x << 0. */
inline double softplus (double x) noexcept
{
    if (x > 40.0)
        return x;

    if (x < -40.0)
        return std::exp (std::max (x, -700.0));

    return std::log1p (std::exp (x));
}

/** Logistic function, the exact derivative of softplus(). */
inline double sigmoid (double x) noexcept
{
    if (x > 40.0)
        return 1.0;

    if (x < -40.0)
        return std::exp (std::max (x, -700.0));

    return 1.0 / (1.0 + std::exp (-x));
}

inline double clampTo (double x, double lo, double hi) noexcept
{
    return std::min (std::max (x, lo), hi);
}

inline double dbToGain (double db) noexcept
{
    return std::exp (db * 0.11512925464970228420); // ln(10) / 20
}

/** Replaces NaN / Inf coming from a misbehaving host with silence and bounds everything else. */
inline double sanitiseInput (double x) noexcept
{
    return std::isfinite (x) ? clampTo (x, -16.0, 16.0) : 0.0;
}

} // namespace apd
