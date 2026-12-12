#pragma once

#include "KorenTriode.h"

namespace apd
{

/** Component values of the common-cathode stage. */
struct TriodeCircuit
{
    double supply         = 250.0;    // B+                                     [V]
    double plateLoad      = 100.0e3;  // Rp                                     [Ohm]
    double cathodeNominal = 1.5e3;    // Rk at bias = 0                         [Ohm]
    double cathodeBypass  = 22.0e-6;  // Ck                                     [F]
    double sourceR        = 33.0e3;   // Rs, grid stopper + source impedance    [Ohm]
    double gridLeak       = 1.0e6;    // Rg                                     [Ohm]
    double cGridCathode   = 2.3e-12;  // Cgk: 1.6 pF tube + 0.7 pF stray        [F]
    double cGridPlate     = 2.4e-12;  // Cgp: 1.7 pF tube + 0.7 pF stray        [F]
    double couplingHz     = 7.0;      // output coupling capacitor corner       [Hz]
};

/** 12AX7 common-cathode gain stage solved in the time domain.

    Unknowns: x = [Vg, Vk, Vp]. With q(x) = Cgk (Vg - Vk) + Cgp (Vg - Vp):

        dq/dt      = (Vin - Vg) / Rs - Vg / Rg - Ig (Vgk)           grid node
        Ck dVk/dt  = Ip (Vgk, Vpk) + Ig (Vgk) - Vk / Rk             cathode node
        0          = (Vp - Vb) / Rp + Ip (Vgk, Vpk)                 plate node

    Because the Cgp charge is expressed through the *solved* plate voltage, the Miller
    capacitance Cgk + Cgp (1 + |A|) is not a fixed number: it collapses when the stage clips,
    exactly as it does in the circuit.

    The two ODEs are discretised with the trapezoidal rule (bilinear transform) and the resulting
    implicit 3x3 system is solved per sample by a damped Newton-Raphson iteration with an analytic
    Jacobian. The plate row is eliminated first (its pivot 1/Rp + dIp/dVpk is strictly positive),
    which leaves a 2x2 system.
*/
class TriodeStage
{
public:
    static constexpr int    kMaxIterations = 8;
    static constexpr double kMaxInputVolts = 200.0;

    void prepare (double newSampleRate) noexcept
    {
        a = 2.0 * newSampleRate; // 2 / T

        const double w = std::tan (kPi * circuit.couplingHz / newSampleRate);
        hpG = w / (1.0 + w);

        // The normalisation always refers to the nominal operating point, so moving the bias
        // changes the gain just as swapping the cathode resistor would.
        setBias (0.0);
        const OperatingPoint nominal = solveOperatingPoint();
        const auto ip = tube.plate (-nominal.vk, nominal.vp - nominal.vk);
        const double stageGain = ip.dVgk * circuit.plateLoad / (1.0 + ip.dVpk * circuit.plateLoad)
                               * circuit.gridLeak / (circuit.gridLeak + circuit.sourceR);
        outputScale = 1.0 / stageGain;

        reset();
    }

    /** Puts the circuit at the DC operating point of the current bias setting. */
    void reset() noexcept
    {
        quiescent = solveOperatingPoint();
        restoreQuiescent();
        hpState = 0.0;
    }

    /** -1 = cold (large Rk, towards cutoff), 0 = nominal, +1 = hot (small Rk, towards grid current). */
    void setBias (double bias) noexcept
    {
        if (bias == currentBias)
            return;

        currentBias = bias;
        gK = std::exp (1.1 * clampTo (bias, -1.0, 1.0)) / circuit.cathodeNominal;
    }

    /** Input in grid volts; output in volts referred to the input (small-signal gain = +1). */
    double processSample (double vin) noexcept
    {
        vin = clampTo (vin, -kMaxInputVolts, kMaxInputVolts);

        const double aCk = a * circuit.cathodeBypass;
        const double histGrid    = a * q + fGrid;
        const double histCathode = aCk * vk + fCathode;

        double g = vg, k = vk, p = vp;       // Newton iterate, warm-started from the last sample
        double ip = 0.0, ig = 0.0;
        bool converged = false;
        int iteration = 0;

        while (iteration < kMaxIterations && ! converged)
        {
            ++iteration;

            const auto plate = tube.plate (g - k, p - k);
            const auto grid  = tube.grid (g - k);
            const double gm = plate.dVgk, gp = plate.dVpk, gg = grid.dVgk;

            // Residuals [A]
            const double r1 = a * charge (g, k, p) - histGrid - gridFlow (vin, g, grid.i);
            const double r2 = aCk * k - histCathode - cathodeFlow (k, plate.i, grid.i);
            const double r3 = (p - circuit.supply) * gPlate + plate.i;

            // Analytic Jacobian
            const double j11 = a * (circuit.cGridCathode + circuit.cGridPlate) + gSource + gLeak + gg;
            const double j12 = -a * circuit.cGridCathode - gg;
            const double j13 = -a * circuit.cGridPlate;
            const double j21 = -gm - gg;
            const double j22 = aCk + gK + gm + gp + gg;
            const double j23 = -gp;
            const double j31 = gm;
            const double j32 = -gm - gp;
            const double inv33 = 1.0 / (gPlate + gp);

            // Schur complement of the plate row
            const double m11 = j11 - j13 * j31 * inv33;
            const double m12 = j12 - j13 * j32 * inv33;
            const double m21 = j21 - j23 * j31 * inv33;
            const double m22 = j22 - j23 * j32 * inv33;
            const double b1  = -r1 + j13 * r3 * inv33;
            const double b2  = -r2 + j23 * r3 * inv33;
            const double det = m11 * m22 - m12 * m21;

            double dg = (b1 * m22 - m12 * b2) / det;
            double dk = (m11 * b2 - m21 * b1) / det;
            double dp = (-r3 - j31 * dg - j32 * dk) * inv33;

            // Step damping: scale the whole vector so that its direction is preserved.
            const double excess = std::max ({ std::abs (dg) / 200.0, std::abs (dk) / 5.0, std::abs (dp) / 300.0 });

            if (excess > 1.0)
            {
                const double scale = 1.0 / excess;
                dg *= scale;
                dk *= scale;
                dp *= scale;
            }

            const double previousVpk = p - k;
            g += dg;
            k = clampTo (k + dk, -5.0, circuit.supply);
            p += dp;

            // Ip has a kink at Vpk = 0. Never let one step remove more than 75 % of Vpk, otherwise
            // the iterate can jump over the knee and bounce between cutoff and saturation.
            p = std::max (p, k + 0.25 * previousVpk);
            p = clampTo (p, 0.0, circuit.supply + 1.0);

            converged = excess <= 1.0
                     && std::abs (dg) < 1.0e-5 && std::abs (dk) < 1.0e-6 && std::abs (dp) < 1.0e-3;

            // First-order update of the currents. Once converged the remaining error is quadratic
            // in a step that is already below tolerance, so no extra model evaluation is needed.
            ip = plate.i + gm * (dg - dk) + gp * (dp - dk);
            ig = grid.i + gg * (dg - dk);
        }

        lastIterations = iteration;

        if (! converged)
        {
            ++nonConvergedCount;
            ip = tube.plate (g - k, p - k).i;
            ig = tube.grid (g - k).i;
        }

        if (! std::isfinite (g + k + p + ip + ig))
        {
            // Unreachable for bounded inputs; kept so that a fault can never become persistent.
            ++faultCount;
            restoreQuiescent();
            return 0.0;
        }

        vg = g;
        vk = k;
        vp = p;
        q  = charge (g, k, p);
        fGrid    = gridFlow (vin, g, ig);
        fCathode = cathodeFlow (k, ip, ig);

        // Output coupling capacitor (trapezoidal one-pole high-pass). The sign flip undoes the
        // phase inversion of the stage so that dry and wet stay coherent.
        const double x  = quiescent.vp - p;
        const double v  = (x - hpState) * hpG;
        const double lp = v + hpState;
        hpState = lp + v;
        return (x - lp) * outputScale;
    }

    // --- Diagnostics (used by the offline tests) -------------------------------------------------
    int    getLastIterations() const noexcept     { return lastIterations; }
    long   getNonConvergedCount() const noexcept  { return nonConvergedCount; }
    long   getFaultCount() const noexcept         { return faultCount; }
    double getPlateVoltage() const noexcept       { return vp; }
    double getCathodeVoltage() const noexcept     { return vk; }
    double getGridVoltage() const noexcept        { return vg; }

private:
    struct OperatingPoint
    {
        double vk = 0.0, vp = 0.0;
    };

    double charge (double g, double k, double p) const noexcept
    {
        return circuit.cGridCathode * (g - k) + circuit.cGridPlate * (g - p);
    }

    double gridFlow (double vin, double g, double ig) const noexcept
    {
        return (vin - g) * gSource - g * gLeak - ig;
    }

    double cathodeFlow (double k, double ip, double ig) const noexcept
    {
        return ip + ig - k * gK;
    }

    /** Bisection on the load line: I - Ip (-I Rk, Vb - I (Rp + Rk)) is monotonic in I.
        Fixed iteration count, no allocation, so it may run on the audio thread. */
    OperatingPoint solveOperatingPoint() const noexcept
    {
        const double rk = 1.0 / gK;
        double lo = 0.0, hi = circuit.supply / circuit.plateLoad;

        for (int i = 0; i < 60; ++i)
        {
            const double mid = 0.5 * (lo + hi);
            const double k = mid * rk;
            const double p = circuit.supply - mid * circuit.plateLoad;

            if (mid < tube.plate (-k, p - k).i)
                lo = mid;
            else
                hi = mid;
        }

        OperatingPoint op;
        op.vk = 0.5 * (lo + hi) * rk;
        op.vp = circuit.supply - 0.5 * (lo + hi) * circuit.plateLoad;
        return op;
    }

    void restoreQuiescent() noexcept
    {
        vg = 0.0;
        vk = quiescent.vk;
        vp = quiescent.vp;
        q  = charge (vg, vk, vp);
        fGrid = 0.0;
        fCathode = 0.0;
    }

    KorenTriode   tube;
    TriodeCircuit circuit;

    const double gSource = 1.0 / circuit.sourceR;
    const double gLeak   = 1.0 / circuit.gridLeak;
    const double gPlate  = 1.0 / circuit.plateLoad;

    double a  = 2.0 * 48000.0;
    double gK = 1.0 / circuit.cathodeNominal;
    double currentBias = 0.0;
    double outputScale = 1.0;
    OperatingPoint quiescent;

    // State: solution of the previous sample, stored charge and the node flows f_n
    double vg = 0.0, vk = 0.0, vp = 0.0;
    double q = 0.0, fGrid = 0.0, fCathode = 0.0;

    double hpG = 0.0, hpState = 0.0;

    int  lastIterations = 0;
    long nonConvergedCount = 0;
    long faultCount = 0;
};

} // namespace apd
