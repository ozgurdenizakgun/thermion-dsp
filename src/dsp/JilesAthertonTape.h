#pragma once

#include "MathUtils.h"

namespace apd
{

/** Jiles-Atherton coefficients in dimensionless form.

    With h = H / a and m = M / Ms the physical parameters (Ms, a, alpha, k, c) reduce to:
        alphaN = alpha Ms / a,   kN = k / a,   c

    AC bias is not simulated as a carrier (that would need > 400 kHz of bandwidth at every
    oversampling setting). Its linearising effect is represented by a high reversibility c and a
    reduced normalised pinning kN compared with unbiased ferric oxide.
*/
struct TapeMaterial
{
    double alphaN = 0.02545; // 1.6e-3 * 350 kA/m / 22 kA/m
    double kN     = 0.5;
    double c      = 0.7;
    double demag  = 2.5;     // strength of the wavelength-dependent demagnetising field
    double demagCornerHz = 12000.0; // v / (2 pi d): 15 ips (0.381 m/s), coating depth d = 5 um
};

/** Magnetic tape hysteresis: Jiles-Atherton dM/dH integrated with classical RK4.

        q      = h + alphaN m,     Man = L (q) = coth q - 1 / q
        dm/dh  = [ (1 - c) dM (Man - m) / ((1 - c) d kN - alphaN (Man - m)) + c L'(q) ]
                 / (1 - alphaN c L'(q))

    where d = sign (dh) and dM = 1 only while the irreversible magnetisation moves towards Man
    (prevents the unphysical negative susceptibility after field reversals).

    Between two samples the field is taken as a straight line, so that the integration variable is
    h itself and no numerical time derivative of the input is needed.

    Self-demagnetisation: short recorded wavelengths produce an opposing field
        h_eff = h - N * HP (m)
    with HP a first-order high-pass at the coating-depth corner. This is an implicit feedback loop
    around the hysteresis, closed here without a unit delay by a linearly implicit step that uses
    the local susceptibility dm/dh.
*/
class JilesAthertonTape
{
public:
    static constexpr double kMaxField    = 12.0; // in units of a; L (12) = 0.917
    static constexpr int    kMaxSubSteps = 24;

    void prepare (double newSampleRate) noexcept
    {
        const double corner = std::min (material.demagCornerHz, 0.45 * newSampleRate);
        const double w = std::tan (kPi * corner / newSampleRate);
        lpG = w / (1.0 + w);
        hpB = 1.0 / (1.0 + w);
        reset();
    }

    void reset() noexcept
    {
        h = 0.0;
        m = 0.0;
        lpState = 0.0;
    }

    /** Takes the normalised head field H / a, returns the normalised magnetisation M / Ms. */
    double processSample (double field) noexcept
    {
        field = clampTo (field, -kMaxField, kMaxField);

        // HP output after the step is hpB * (m_new - lpState), and m_new = m + slope * dh.
        const double loop      = material.demag * hpB;
        const double numerator = field - loop * (m - lpState) - h;

        // The denominator below is always > 0, so the direction is known before the slope is.
        const double direction = numerator >= 0.0 ? 1.0 : -1.0;
        const double slope0    = susceptibility (h, m, direction);
        const double dh        = numerator / (1.0 + loop * slope0);

        // dm/dh has a decay constant of about 1 / kN, so unit field steps are far inside the
        // stability region of RK4. Audio-rate signals need exactly one step.
        const int    steps = static_cast<int> (clampTo (std::ceil (std::abs (dh)), 1.0, static_cast<double> (kMaxSubSteps)));
        const double s     = dh / static_cast<double> (steps);

        for (int i = 0; i < steps; ++i)
        {
            const double k1 = i == 0 ? slope0 : susceptibility (h, m, direction);
            const double k2 = susceptibility (h + 0.5 * s, m + 0.5 * s * k1, direction);
            const double k3 = susceptibility (h + 0.5 * s, m + 0.5 * s * k2, direction);
            const double k4 = susceptibility (h + s, m + s * k3, direction);
            m += s / 6.0 * (k1 + 2.0 * k2 + 2.0 * k3 + k4);
            h += s;
        }

        m = clampTo (m, -1.0, 1.0); // |M| can never exceed Ms

        if (! std::isfinite (m + h))
        {
            ++faultCount;
            reset();
            return 0.0;
        }

        const double v = (m - lpState) * lpG;
        lpState += 2.0 * v;
        return m;
    }

    /** Normalised differential susceptibility dm/dh. */
    double susceptibility (double field, double mag, double direction) const noexcept
    {
        double man = 0.0, dMan = 0.0;
        langevin (field + material.alphaN * mag, man, dMan);

        const double diff = man - mag;
        const double cRev = material.c * dMan;
        double irreversible = 0.0;

        if (direction * diff > 0.0)
        {
            // |diff| <= 2 and alphaN is small, hence (1 - c) kN dominates and this cannot vanish.
            const double oneMinusC = 1.0 - material.c;
            irreversible = oneMinusC * diff / (oneMinusC * direction * material.kN - material.alphaN * diff);
        }

        return (irreversible + cRev) / (1.0 - material.alphaN * cRev);
    }

    /** Langevin function and derivative; Taylor series near 0 where coth x - 1/x cancels. */
    static void langevin (double x, double& value, double& derivative) noexcept
    {
        if (std::abs (x) < 0.05)
        {
            const double x2 = x * x;
            value      = x / 3.0 * (1.0 - x2 / 15.0 + 2.0 * x2 * x2 / 315.0);
            derivative = 1.0 / 3.0 - x2 / 15.0 + 2.0 * x2 * x2 / 189.0;
            return;
        }

        const double coth = 1.0 / std::tanh (x);
        const double inv  = 1.0 / x;
        value      = coth - inv;
        derivative = inv * inv + 1.0 - coth * coth;
    }

    double getField() const noexcept          { return h; }
    double getMagnetisation() const noexcept  { return m; }
    long   getFaultCount() const noexcept     { return faultCount; }

private:
    TapeMaterial material;

    double h = 0.0, m = 0.0;                   // effective field and magnetisation
    double lpState = 0.0, lpG = 0.0, hpB = 0.0; // demagnetisation filter
    long   faultCount = 0;
};

/** Record / playback amplifiers around the tape: maps the Saturation control to head field and
    normalises the playback level so that small signals pass at roughly unity gain. */
class TapeStage
{
public:
    void prepare (double newSampleRate) noexcept  { tape.prepare (newSampleRate); }
    void reset() noexcept                         { tape.reset(); }

    /** 0 = barely magnetised (almost linear), 1 = deep saturation. */
    void setSaturation (double amount) noexcept
    {
        if (amount == currentAmount)
            return;

        currentAmount = amount;
        recordGain   = fieldPerVolt (amount);
        playbackGain = 1.0 / (kMeanSusceptibility * recordGain);
    }

    double processSample (double x) noexcept
    {
        return playbackGain * tape.processSample (recordGain * x);
    }

    const JilesAthertonTape& getTape() const noexcept { return tape; }

private:
    static constexpr double kMeanSusceptibility = 0.25; // between initial and peak susceptibility

    static double fieldPerVolt (double amount) noexcept
    {
        return 0.1 * std::exp (4.382026634673881 * clampTo (amount, 0.0, 1.0)); // 0.1 ... 8 (ln 80)
    }

    JilesAthertonTape tape;
    double currentAmount = 0.0;
    double recordGain    = 0.1;
    double playbackGain  = 1.0 / (kMeanSusceptibility * 0.1);
};

} // namespace apd
