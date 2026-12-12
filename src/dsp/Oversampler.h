#pragma once

#include "HalfBandFilters.h"

namespace apd
{

enum class OversamplingFilter
{
    linearPhaseFir = 0, // constant group delay, 84 / 86 samples of latency at 4x / 8x
    lowLatencyIir  = 1  // elliptic polyphase all-pass, 6 samples of latency, phase shift near Nyquist
};

struct OversamplingConfig
{
    int factor = 4; // 1, 4 or 8 (2 also works)
    OversamplingFilter filter = OversamplingFilter::linearPhaseFir;

    bool operator== (const OversamplingConfig& o) const noexcept { return factor == o.factor && filter == o.filter; }
    bool operator!= (const OversamplingConfig& o) const noexcept { return ! (*this == o); }
};

/** Single-channel cascade of up to three 2x half-band stages.

    The first stage does the hard work (transition 0.4535 ... 0.5465 fs); later stages only have to
    remove images far above the audio band and are much shorter. A few samples of extra delay at the
    high rate round the total latency up to a whole number of base-rate samples, so that the dry
    path and the host's delay compensation can align with the wet path exactly (FIR) or to within
    a fraction of a sample at low frequencies (IIR).

    All storage is static; configure() and reset() are safe on the audio thread.
*/
class Oversampler
{
public:
    static constexpr int kMaxBlock  = 64;
    static constexpr int kMaxStages = 3;
    static constexpr int kMaxFactor = 1 << kMaxStages;

    Oversampler() noexcept
    {
        firDesign[0].design (155, 110.0);
        firDesign[1].design (27, 110.0);
        firDesign[2].design (19, 110.0);
        iirDesign[0].design (10, 0.0465);
        iirDesign[1].design (4, 0.2733);
        iirDesign[2].design (3, 0.3866);
        configure ({});
    }

    void configure (OversamplingConfig newConfig) noexcept
    {
        numStages = newConfig.factor >= 8 ? 3 : newConfig.factor >= 4 ? 2 : newConfig.factor >= 2 ? 1 : 0;
        config.factor = 1 << numStages;
        config.filter = newConfig.filter;

        // Round-trip delay in samples at the highest rate
        double total = 0.0;

        for (int s = 0; s < numStages; ++s)
        {
            const auto i = static_cast<size_t> (s);
            const double stageDelay = config.filter == OversamplingFilter::linearPhaseFir
                                        ? 2.0 * firDesign[i].delay()
                                        : 2.0 * iirDesign[i].delay() - 1.0;
            total += stageDelay * static_cast<double> (1 << (numStages - 1 - s));
        }

        latency = static_cast<int> (std::ceil (total / config.factor - 1.0e-9));
        padding = static_cast<int> (std::lround (latency * config.factor - total));
        padding = std::min (std::max (padding, 0), kMaxFactor - 1);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : fir) s.reset();
        for (auto& s : iir) s.reset();
        paddingBuffer.fill (0.0);
        paddingPosition = 0;
    }

    int getFactor() const noexcept          { return config.factor; }
    int getLatencySamples() const noexcept  { return latency; }

    /** `in`: n <= kMaxBlock samples, `out`: n * factor samples. */
    void up (const double* in, int n, double* out) noexcept
    {
        if (numStages == 0)
        {
            std::copy (in, in + n, out);
            return;
        }

        const double* source = in;

        for (int s = 0; s < numStages; ++s)
        {
            const auto i = static_cast<size_t> (s);
            double* target = s == numStages - 1 ? out : scratch[i].data();

            if (config.filter == OversamplingFilter::linearPhaseFir)
                fir[i].up (firDesign[i], source, n << s, target);
            else
                iir[i].up (iirDesign[i], source, n << s, target);

            source = target;
        }
    }

    /** `data`: n * factor samples, overwritten; the first n samples hold the result. */
    void down (double* data, int n) noexcept
    {
        if (padding > 0)
        {
            for (int i = 0; i < n * config.factor; ++i)
            {
                std::swap (data[i], paddingBuffer[static_cast<size_t> (paddingPosition)]);
                paddingPosition = paddingPosition + 1 == padding ? 0 : paddingPosition + 1;
            }
        }

        for (int s = numStages - 1; s >= 0; --s)
        {
            const auto i = static_cast<size_t> (s);

            if (config.filter == OversamplingFilter::linearPhaseFir)
                fir[i].down (firDesign[i], data, n << s, data);
            else
                iir[i].down (iirDesign[i], data, n << s, data);
        }
    }

private:
    OversamplingConfig config;
    int numStages = 0, latency = 0, padding = 0, paddingPosition = 0;

    std::array<HalfBandFirDesign, kMaxStages> firDesign;
    std::array<HalfBandIirDesign, kMaxStages> iirDesign;
    std::array<HalfBandFir, kMaxStages> fir;
    std::array<HalfBandIir, kMaxStages> iir;
    std::array<double, kMaxFactor> paddingBuffer {};
    std::array<std::array<double, kMaxBlock * kMaxFactor / 2>, kMaxStages - 1> scratch {};
};

} // namespace apd
