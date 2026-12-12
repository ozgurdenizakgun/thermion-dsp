#pragma once

#include "MathUtils.h"

namespace apd
{

/** Norman Koren's phenomenological triode model with typical 12AX7 coefficients.

        E1 = Vpk / Kp * ln (1 + exp (Kp * (1 / mu + Vgk / sqrt (Kvb + Vpk^2))))
        Ip = 2 * E1^Ex / Kg1          (E1 > 0, otherwise 0)

    Grid conduction (Vgk near or above 0 V) uses a smooth softplus / power law of the form
    proposed by Dempwolf & Zoelzer. Unlike an exponential diode it grows slowly enough for
    Newton's method to cope with large overdrive without any exponent limiting.

    All partial derivatives are analytic.
*/
struct KorenTriode
{
    double mu  = 100.0;
    double ex  = 1.4;
    double kg1 = 1060.0;
    double kp  = 600.0;
    double kvb = 300.0;

    double gridPerveance = 6.177e-4;
    double gridExponent  = 1.314;
    double gridSharpness = 9.901;

    struct PlateCurrent
    {
        double i     = 0.0; // Ip            [A]
        double dVgk  = 0.0; // dIp / dVgk    [S]  (transconductance)
        double dVpk  = 0.0; // dIp / dVpk    [S]  (plate conductance)
    };

    struct GridCurrent
    {
        double i    = 0.0;  // Ig            [A]
        double dVgk = 0.0;  // dIg / dVgk    [S]
    };

    PlateCurrent plate (double vgk, double vpk) const noexcept
    {
        if (! (vpk > 0.0))
            return {};

        const double s   = std::sqrt (kvb + vpk * vpk);
        const double u   = kp * (1.0 / mu + vgk / s);
        const double l   = softplus (u);
        const double sig = sigmoid (u);
        const double e1  = vpk / kp * l;

        if (e1 < 1.0e-12)
            return {};

        const double p = std::exp ((ex - 1.0) * std::log (e1)); // E1^(Ex - 1)
        const double c = 2.0 / kg1;
        const double d = c * ex * p;                            // dIp / dE1

        PlateCurrent r;
        r.i    = c * e1 * p;
        r.dVgk = d * vpk * sig / s;
        r.dVpk = d * (l / kp - sig * vgk * vpk * vpk / (s * s * s));
        return r;
    }

    GridCurrent grid (double vgk) const noexcept
    {
        const double u = gridSharpness * vgk;

        if (u < -30.0)
            return {};

        const double l = softplus (u) / gridSharpness;
        const double p = std::exp ((gridExponent - 1.0) * std::log (l));

        GridCurrent r;
        r.i    = gridPerveance * l * p;
        r.dVgk = gridPerveance * gridExponent * p * sigmoid (u);
        return r;
    }
};

} // namespace apd
