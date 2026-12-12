#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <vector>

#include "dsp/AnalogEngine.h"

namespace test
{

inline int failures = 0;

inline void check (bool ok, const char* what, double value, const char* relation, double limit)
{
    std::printf ("  [%s] %-58s %12.5g  (%s %g)\n", ok ? " ok " : "FAIL", what, value, relation, limit);

    if (! ok)
        ++failures;
}

// Written so that NaN always fails.
inline void checkBelow (const char* what, double value, double limit) { check (value < limit, what, value, "<", limit); }
inline void checkAbove (const char* what, double value, double limit) { check (value > limit, what, value, ">", limit); }

inline void checkNear (const char* what, double value, double expected, double tolerance)
{
    check (std::abs (value - expected) <= tolerance, what, value, "~", expected);
}

inline void section (const char* name) { std::printf ("\n%s\n", name); }

inline int finish()
{
    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}

inline double toDb (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1.0e-15)); }

/** Amplitude spectrum of a real signal whose length is a power of two. */
inline std::vector<double> spectrum (const std::vector<double>& signal)
{
    const size_t n = signal.size();
    std::vector<std::complex<double>> x (signal.begin(), signal.end());

    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;

        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;

        j ^= bit;

        if (i < j)
            std::swap (x[i], x[j]);
    }

    for (size_t length = 2; length <= n; length <<= 1)
    {
        for (size_t k = 0; k < length / 2; ++k)
        {
            // Evaluated directly instead of by recurrence to keep the noise floor near -300 dB.
            const auto w = std::polar (1.0, -2.0 * apd::kPi * static_cast<double> (k) / static_cast<double> (length));

            for (size_t i = k; i < n; i += length)
            {
                const auto odd = x[i + length / 2] * w;
                x[i + length / 2] = x[i] - odd;
                x[i] += odd;
            }
        }
    }

    std::vector<double> magnitude (n / 2);

    for (size_t i = 0; i < n / 2; ++i)
        magnitude[i] = std::abs (x[i]) * (i == 0 ? 1.0 : 2.0) / static_cast<double> (n);

    return magnitude;
}

/** Harmonics and everything that is not a harmonic, relative to the fundamental. */
struct ToneAnalysis
{
    double fundamental = 0.0;
    double h2 = 0.0, h3 = 0.0, thd = 0.0; // dB, dB, ratio
    double aliasAudible = 0.0;            // inharmonic power in 20 Hz ... 20 kHz [dB]
    double aliasFull = 0.0;               // inharmonic power in 20 Hz ... Nyquist [dB]
};

/** Coherent measurement: the tone sits exactly on an odd bin k of a power-of-two FFT, so no window
    is needed. Harmonics below Nyquist land on multiples of k; folded ones cannot, because k and the
    FFT length have no common factor. Every other bin is therefore aliasing. */
inline ToneAnalysis analyseTone (const std::vector<double>& signal, size_t k, double sampleRate)
{
    const auto bins = spectrum (signal);
    const double binHz = sampleRate / static_cast<double> (signal.size());
    ToneAnalysis r;
    r.fundamental = bins[k];
    r.h2 = toDb (bins[2 * k] / bins[k]);
    r.h3 = toDb (bins[3 * k] / bins[k]);

    double harmonic = 0.0, audible = 0.0, full = 0.0;

    for (size_t i = 1; i < bins.size(); ++i)
    {
        const double power = bins[i] * bins[i];
        const double hz = static_cast<double> (i) * binHz;

        if (i % k == 0)
        {
            if (i > k)
                harmonic += power;
        }
        else if (hz >= 20.0)
        {
            full += power;

            if (hz <= 20000.0)
                audible += power;
        }
    }

    r.thd = std::sqrt (harmonic) / bins[k];
    r.aliasAudible = toDb (std::sqrt (audible) / bins[k]);
    r.aliasFull = toDb (std::sqrt (full) / bins[k]);
    return r;
}

/** Odd FFT bin closest to the requested frequency. */
inline size_t oddBin (double hz, size_t fftSize, double sampleRate)
{
    return static_cast<size_t> (hz * static_cast<double> (fftSize) / sampleRate) | 1u;
}

/** Engine plus constant controls; runs a whole mono or stereo signal through it. */
struct EngineRunner
{
    std::unique_ptr<apd::AnalogEngine> engine = std::make_unique<apd::AnalogEngine>();
    apd::ControlBlock controls;

    void process (std::vector<float>& left, std::vector<float>* right = nullptr)
    {
        const int total = static_cast<int> (left.size());

        for (int offset = 0; offset < total; offset += apd::AnalogEngine::kMaxChunk)
        {
            float* channels[2] = { left.data() + offset, right != nullptr ? right->data() + offset : nullptr };
            engine->process (channels, right != nullptr ? 2 : 1, std::min (apd::AnalogEngine::kMaxChunk, total - offset), controls);
        }
    }
};

} // namespace test
