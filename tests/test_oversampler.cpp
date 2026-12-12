// Latency, transparency and image rejection of the oversampling filters.

#include "TestUtils.h"

using namespace apd;
using namespace test;

namespace
{

std::vector<double> upsample (Oversampler& os, const std::vector<double>& in)
{
    std::vector<double> out (in.size() * static_cast<size_t> (os.getFactor()));

    for (size_t i = 0; i < in.size(); i += Oversampler::kMaxBlock)
        os.up (in.data() + i, static_cast<int> (std::min<size_t> (Oversampler::kMaxBlock, in.size() - i)),
               out.data() + i * static_cast<size_t> (os.getFactor()));

    return out;
}

std::vector<double> roundTrip (Oversampler& os, const std::vector<double>& in)
{
    std::vector<double> out (in.size()), high (Oversampler::kMaxBlock * Oversampler::kMaxFactor);

    for (size_t i = 0; i < in.size(); i += Oversampler::kMaxBlock)
    {
        const int n = static_cast<int> (std::min<size_t> (Oversampler::kMaxBlock, in.size() - i));
        os.up (in.data() + i, n, high.data());
        os.down (high.data(), n);
        std::copy (high.begin(), high.begin() + n, out.begin() + static_cast<std::ptrdiff_t> (i));
    }

    return out;
}

void testConfig (int factor, OversamplingFilter filter, double delayTolerance)
{
    const bool fir = filter == OversamplingFilter::linearPhaseFir;
    char title[64];
    std::snprintf (title, sizeof (title), "%dx %s", factor, fir ? "linear-phase FIR" : "polyphase IIR");
    section (title);

    auto os = std::make_unique<Oversampler>();
    OversamplingConfig config;
    config.factor = factor;
    config.filter = filter;
    os->configure (config);
    const int latency = os->getLatencySamples();
    std::printf ("  reported latency: %d samples\n", latency);

    // Actual delay = centre of gravity of the impulse response = group delay at DC
    std::vector<double> impulse (2048, 0.0);
    impulse[0] = 1.0;
    const auto response = roundTrip (*os, impulse);
    double sum = 0.0, moment = 0.0;

    for (size_t i = 0; i < response.size(); ++i)
    {
        sum += response[i];
        moment += response[i] * static_cast<double> (i);
    }

    checkNear ("DC gain", sum, 1.0, 1.0e-6);
    checkNear ("measured delay matches reported latency", moment / sum, latency, delayTolerance);

    const auto bins = [&response]
    {
        auto s = spectrum (response);

        for (auto& v : s)
            v *= 1024.0; // impulse response -> transfer function

        return s;
    }();

    double ripple = 0.0;

    for (size_t i = 1; i <= static_cast<size_t> (0.4535 * 2048.0); ++i)
        ripple = std::max (ripple, std::abs (toDb (bins[i])));

    checkBelow ("pass-band ripple up to 0.4535 fs [dB]", ripple, 0.001);

    // Images: upsample a tone and look for anything that is not the tone.
    if (factor > 1)
    {
        os->reset();
        constexpr size_t n = 2048, k = 601; // 0.293 fs
        std::vector<double> tone (2 * n);

        for (size_t i = 0; i < tone.size(); ++i)
            tone[i] = std::sin (2.0 * kPi * static_cast<double> ((k * i) % n) / static_cast<double> (n));

        const auto high = upsample (*os, tone);
        const size_t size = n * static_cast<size_t> (factor);
        const auto s = spectrum (std::vector<double> (high.end() - static_cast<std::ptrdiff_t> (size), high.end()));
        double image = 0.0;

        for (size_t i = 0; i < s.size(); ++i)
            if (i != k)
                image = std::max (image, s[i]);

        checkNear ("tone level after upsampling", s[k], 1.0, 1.0e-4);
        checkBelow ("largest image [dB]", toDb (image / s[k]), -100.0);
    }
}

} // namespace

int main()
{
    for (const int factor : { 1, 4, 8 })
    {
        testConfig (factor, OversamplingFilter::linearPhaseFir, 1.0e-6);
        testConfig (factor, OversamplingFilter::lowLatencyIir, 0.1);
    }

    return finish();
}
