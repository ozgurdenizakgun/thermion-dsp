#pragma once

#include <array>
#include <utility>

#include "MathUtils.h"

namespace apd
{

//==================================================================================================
/** Linear-phase half-band FIR, Kaiser window, N = 4k + 3 taps.

    Every second tap is zero except the centre one (0.5), so only the (N + 1) / 2 non-trivial taps
    are stored. They are symmetric, which makes the convolution direction irrelevant.
*/
struct HalfBandFirDesign
{
    static constexpr int kMaxHalfLength = 78; // N = 155

    std::array<double, kMaxHalfLength> taps {};
    int halfLength = 0;                       // (N + 1) / 2, always even

    void design (int numTaps, double attenuationDb) noexcept
    {
        halfLength = (numTaps + 1) / 2;
        const double beta   = 0.1102 * (attenuationDb - 8.7);
        const double centre = 0.5 * (numTaps - 1);
        double sum = 0.0;

        for (int i = 0; i < halfLength; ++i)
        {
            const double t = 2.0 * i - centre;
            const double r = t / (centre + 1.0);
            const double window = besselI0 (beta * std::sqrt (1.0 - r * r));
            const double value  = std::sin (0.5 * kPi * t) / (kPi * t) * window; // t is odd, never 0
            taps[static_cast<size_t> (i)] = value;
            sum += value;
        }

        for (int i = 0; i < halfLength; ++i)
            taps[static_cast<size_t> (i)] *= 0.5 / sum; // unity gain at DC, exact null at Nyquist
    }

    /** Group delay of one pass, in samples at the higher of the two rates. */
    double delay() const noexcept { return static_cast<double> (halfLength - 1); }

private:
    static double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;

        for (int k = 1; k < 60; ++k)
        {
            const double f = x / (2.0 * k);
            term *= f * f;
            sum += term;
        }

        return sum;
    }
};

/** Contiguous history: each sample is written twice so that a full window is always linear. */
class FirHistory
{
public:
    void reset() noexcept
    {
        data.fill (0.0);
        position = 0;
    }

    /** Pushes a sample and returns a window of `length` samples, oldest first. */
    const double* push (double x, int length) noexcept
    {
        data[static_cast<size_t> (position)] = x;
        data[static_cast<size_t> (position + length)] = x;
        position = position + 1 == length ? 0 : position + 1;
        return data.data() + position;
    }

private:
    std::array<double, 2 * HalfBandFirDesign::kMaxHalfLength> data {};
    int position = 0;
};

inline double dotProduct (const double* x, const double* y, int n) noexcept
{
    double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
    int i = 0;

    for (; i + 4 <= n; i += 4)
    {
        s0 += x[i]     * y[i];
        s1 += x[i + 1] * y[i + 1];
        s2 += x[i + 2] * y[i + 2];
        s3 += x[i + 3] * y[i + 3];
    }

    for (; i < n; ++i)
        s0 += x[i] * y[i];

    return (s0 + s1) + (s2 + s3);
}

/** Polyphase FIR 2x up- and down-sampler. */
class HalfBandFir
{
public:
    void reset() noexcept
    {
        upHistory.reset();
        downEven.reset();
        downOdd.reset();
    }

    /** n input samples -> 2 n output samples; `out` must not alias `in`. */
    void up (const HalfBandFirDesign& d, const double* in, int n, double* out) noexcept
    {
        const int length = d.halfLength;
        const int centre = length / 2; // x[n - (length / 2 - 1)] counted from the oldest sample

        for (int i = 0; i < n; ++i)
        {
            const double* w = upHistory.push (in[i], length);
            out[2 * i]     = 2.0 * dotProduct (d.taps.data(), w, length);
            out[2 * i + 1] = w[centre];
        }
    }

    /** 2 n input samples -> n output samples; may run in place. */
    void down (const HalfBandFirDesign& d, const double* in, int n, double* out) noexcept
    {
        const int length = d.halfLength;
        const int centre = length / 2 - 1; // odd[n - length / 2] counted from the oldest sample

        for (int i = 0; i < n; ++i)
        {
            const double* even = downEven.push (in[2 * i], length);
            const double* odd  = downOdd.push (in[2 * i + 1], length);
            out[i] = dotProduct (d.taps.data(), even, length) + 0.5 * odd[centre];
        }
    }

private:
    FirHistory upHistory, downEven, downOdd;
};

//==================================================================================================
/** Elliptic half-band filter as two parallel chains of first-order all-pass sections in z^-2:

        H (z) = 1/2 [ A0 (z^2) + z^-1 A1 (z^2) ]

    Coefficients follow the closed-form theta-function design of Valenzuela & Constantinides (1983).
*/
struct HalfBandIirDesign
{
    static constexpr int kMaxSections = 10;

    std::array<double, kMaxSections> coefficients {};
    int numSections = 0;

    /** transition: width of the transition band relative to the higher of the two rates. */
    void design (int sections, double transition) noexcept
    {
        numSections = sections;

        double k = std::tan ((1.0 - 2.0 * transition) * kPi / 4.0);
        k *= k;
        const double root = std::pow (1.0 - k * k, 0.25);
        const double e    = 0.5 * (1.0 - root) / (1.0 + root);
        const double e4   = e * e * e * e;
        const double q    = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const double order = 2.0 * sections + 1.0;

        for (int index = 0; index < sections; ++index)
        {
            const double angle = (index + 1) * kPi / order;
            double numerator = 0.0, denominator = 0.5, sign = 1.0;

            for (int i = 0; i < 12; ++i)
            {
                numerator += sign * std::pow (q, static_cast<double> (i * (i + 1))) * std::sin ((2 * i + 1) * angle);
                sign = -sign;
                denominator += sign * std::pow (q, static_cast<double> ((i + 1) * (i + 1))) * std::cos (2 * (i + 1) * angle);
            }

            const double w  = numerator * std::pow (q, 0.25) / denominator;
            const double w2 = w * w;
            const double x  = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            coefficients[static_cast<size_t> (index)] = (1.0 - x) / (1.0 + x);
        }
    }

    /** Group delay at DC of H (z), in samples at the higher of the two rates. */
    double delay() const noexcept
    {
        double branch[2] = { 0.0, 1.0 };

        for (int i = 0; i < numSections; ++i)
        {
            const double c = coefficients[static_cast<size_t> (i)];
            branch[i & 1] += 2.0 * (1.0 - c) / (1.0 + c);
        }

        return 0.5 * (branch[0] + branch[1]);
    }
};

/** Polyphase IIR 2x up- and down-sampler. */
class HalfBandIir
{
public:
    void reset() noexcept
    {
        upState = {};
        downState = {};
    }

    void up (const HalfBandIirDesign& d, const double* in, int n, double* out) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            double branch[2] = { in[i], in[i] };
            upState.process (d, branch);
            out[2 * i]     = branch[0];
            out[2 * i + 1] = branch[1];
        }
    }

    void down (const HalfBandIirDesign& d, const double* in, int n, double* out) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            // Evaluated at the odd sample, hence one high-rate sample less delay than H (z).
            double branch[2] = { in[2 * i + 1], in[2 * i] };
            downState.process (d, branch);
            out[i] = 0.5 * (branch[0] + branch[1]);
        }
    }

private:
    struct State
    {
        std::array<double, HalfBandIirDesign::kMaxSections> x1 {}, y1 {};

        void process (const HalfBandIirDesign& d, double (&branch)[2]) noexcept
        {
            for (int i = 0; i < d.numSections; ++i)
            {
                const auto s = static_cast<size_t> (i);
                double& value = branch[i & 1];
                const double y = d.coefficients[s] * (value - y1[s]) + x1[s];
                x1[s] = value;
                y1[s] = y;
                value = y;
            }
        }
    };

    State upState, downState;
};

} // namespace apd
