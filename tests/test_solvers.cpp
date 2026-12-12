// Unit tests for the two physical models and their numerical solvers.

#include "TestUtils.h"

using namespace apd;
using namespace test;

namespace
{

void testKorenDerivatives()
{
    section ("Koren triode: analytic derivatives against central differences");
    const KorenTriode tube;
    double worstGm = 0.0, worstGp = 0.0, worstGrid = 0.0;
    constexpr double step = 1.0e-4;

    for (double vgk = -4.0; vgk <= 2.0; vgk += 0.13)
    {
        for (double vpk = 5.0; vpk <= 300.0; vpk += 11.0)
        {
            const auto p = tube.plate (vgk, vpk);
            const double gm = (tube.plate (vgk + step, vpk).i - tube.plate (vgk - step, vpk).i) / (2.0 * step);
            const double gp = (tube.plate (vgk, vpk + step).i - tube.plate (vgk, vpk - step).i) / (2.0 * step);
            worstGm = std::max (worstGm, std::abs (gm - p.dVgk));
            worstGp = std::max (worstGp, std::abs (gp - p.dVpk));
        }

        const double gg = (tube.grid (vgk + step).i - tube.grid (vgk - step).i) / (2.0 * step);
        worstGrid = std::max (worstGrid, std::abs (gg - tube.grid (vgk).dVgk));
    }

    checkBelow ("max |dIp/dVgk error| [S]", worstGm, 1.0e-8);
    checkBelow ("max |dIp/dVpk error| [S]", worstGp, 1.0e-8);
    checkBelow ("max |dIg/dVgk error| [S]", worstGrid, 1.0e-8);
}

/** Amplitude of the fundamental for a sine fed into any sample processor. */
template <typename Processor>
double toneGain (Processor&& process, double rate, double hz, double amplitude)
{
    const int period = static_cast<int> (std::lround (rate / hz));
    const int warm = static_cast<int> (0.5 * rate) / period * period;
    double re = 0.0, im = 0.0;

    for (int i = 0; i < warm + 20 * period; ++i)
    {
        const double phase = 2.0 * kPi * (i % period) / period;
        const double y = process (amplitude * std::sin (phase));

        if (i >= warm)
        {
            re += y * std::sin (phase);
            im += y * std::cos (phase);
        }
    }

    return std::sqrt (re * re + im * im) / (10.0 * period) / amplitude;
}

void testTriode()
{
    section ("Triode stage: operating point and small-signal behaviour");
    constexpr double rate = 384000.0;
    TriodeStage tube;
    tube.prepare (rate);
    checkNear ("cathode voltage [V]", tube.getCathodeVoltage(), 1.2, 0.2);
    checkNear ("plate voltage [V]", tube.getPlateVoltage(), 170.0, 15.0);

    double drift = 0.0;

    for (int i = 0; i < 100000; ++i)
        drift = std::max (drift, std::abs (tube.processSample (0.0)));

    checkBelow ("output for silent input (DC drift)", drift, 1.0e-5);

    const auto run = [&tube] (double x) { return tube.processSample (x); };
    const double at1k = toneGain (run, rate, 1000.0, 0.01);
    const double at20k = toneGain (run, rate, 20000.0, 0.01);
    checkNear ("gain at 1 kHz", at1k, 1.0, 0.02);

    // Theory: Cin = Cgk + Cgp (1 + 60) = 150 pF against Rs || Rg = 32 kOhm gives a 33 kHz corner.
    checkNear ("Miller roll-off at 20 kHz [dB]", toDb (at20k / at1k), -1.4, 0.3);

    section ("Triode stage: Newton-Raphson convergence (limit: 8 iterations)");

    for (const double amplitude : { 0.1, 1.0, 5.0, 31.6 })
    {
        tube.prepare (rate);
        int worst = 0;
        double sum = 0.0;
        constexpr int n = 100000;

        for (int i = 0; i < n; ++i)
        {
            tube.processSample (amplitude * std::sin (2.0 * kPi * 5000.0 * i / rate));
            worst = std::max (worst, tube.getLastIterations());
            sum += tube.getLastIterations();
        }

        std::printf ("  5 kHz sine, %5.1f V at the grid: %.2f iterations on average, %d at most\n", amplitude, sum / n, worst);
        checkBelow ("samples that did not converge", static_cast<double> (tube.getNonConvergedCount()), 1.0);
    }
}

void testTape()
{
    section ("Jiles-Atherton tape");
    double valueBelow = 0.0, valueAbove = 0.0, slopeBelow = 0.0, slopeAbove = 0.0;
    JilesAthertonTape::langevin (0.05 - 1.0e-12, valueBelow, slopeBelow);
    JilesAthertonTape::langevin (0.05 + 1.0e-12, valueAbove, slopeAbove);
    checkBelow ("Langevin: jump at the series switch-over", std::abs (valueAbove - valueBelow), 1.0e-11);
    checkBelow ("Langevin: slope jump at the switch-over", std::abs (slopeAbove - slopeBelow), 1.0e-9);

    constexpr double rate = 384000.0;
    JilesAthertonTape tape;
    tape.prepare (rate);

    // Major loop at 100 Hz: enclosed area (loss per cycle), remanence and symmetry
    const int period = static_cast<int> (rate / 100.0);
    double area = 0.0, previousH = 0.0, previousM = 0.0, highest = -1.0, lowest = 1.0, remanence = 0.0;

    for (int i = 0; i < 6 * period; ++i)
    {
        const double m = tape.processSample (5.0 * std::sin (2.0 * kPi * (i % period) / period));
        const double h = tape.getField();

        if (i >= 5 * period)
        {
            area += 0.5 * (m + previousM) * (h - previousH);
            highest = std::max (highest, m);
            lowest = std::min (lowest, m);

            if (previousH > 0.0 && h <= 0.0)
                remanence = m;
        }

        previousH = h;
        previousM = m;
    }

    checkAbove ("hysteresis loss per cycle (|loop area|)", std::abs (area), 0.1);
    checkAbove ("remanence M(H = 0) on the falling branch", remanence, 0.02);
    checkAbove ("saturation magnetisation", highest, 0.7);
    checkBelow ("stays below Ms", highest, 1.0);
    checkBelow ("loop asymmetry", std::abs (highest + lowest), 1.0e-3);

    const auto run = [&tape] (double x) { return tape.processSample (x); };
    tape.reset();
    const double low = toneGain (run, rate, 1000.0, 0.3);
    tape.reset();
    const double high = toneGain (run, rate, 12000.0, 0.3);
    checkBelow ("self-demagnetisation, 12 kHz vs 1 kHz [dB]", toDb (high / low), -1.5);
    checkAbove ("self-demagnetisation, 12 kHz vs 1 kHz [dB]", toDb (high / low), -6.0);
}

void testEmphasis()
{
    section ("Emphasis");
    EmphasisShelf pre, de;
    pre.prepare (192000.0, 4000.0, EmphasisShelf::Type::pre);
    de.prepare (192000.0, 4000.0, EmphasisShelf::Type::de);
    pre.setGainDb (12.0);
    de.setGainDb (12.0);
    double error = 0.0, boost = 0.0;

    for (int i = 0; i < 5000; ++i)
    {
        const double x = std::sin (0.37 * i) + (i % 100 == 0 ? 1.0 : 0.0);
        const double y = pre.processSample (x);
        boost = std::max (boost, std::abs (y));
        error = std::max (error, std::abs (de.processSample (y) - x));
    }

    checkAbove ("pre-emphasis boosts highs", boost, 2.0);
    checkBelow ("pre * de = 1", error, 1.0e-12);
}

} // namespace

int main()
{
    testKorenDerivatives();
    testTriode();
    testTape();
    testEmphasis();
    return finish();
}
