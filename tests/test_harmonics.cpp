// THD, harmonic structure and aliasing with a 1 kHz sine.

#include "TestUtils.h"

using namespace apd;
using namespace test;

namespace
{

constexpr double kSampleRate = 48000.0;
constexpr size_t kFftSize = 16384;

struct Setting
{
    const char* name;
    double amplitude, driveDb, saturation;
};

ToneAnalysis runEngine (const Setting& setting, OversamplingConfig config, double hz)
{
    EngineRunner runner;
    runner.engine->prepare (kSampleRate, config);
    runner.controls.fill (dbToGain (setting.driveDb), setting.saturation, 0.0, 6.0, 0.0, 1.0, 1.0);

    const size_t bin = oddBin (hz, kFftSize, kSampleRate);
    const size_t warm = 6 * kFftSize; // 2 s: all time constants have settled
    std::vector<float> audio (warm + kFftSize);

    for (size_t i = 0; i < audio.size(); ++i)
        audio[i] = static_cast<float> (setting.amplitude * std::sin (2.0 * kPi * static_cast<double> ((bin * i) % kFftSize) / static_cast<double> (kFftSize)));

    runner.process (audio);
    return analyseTone (std::vector<double> (audio.begin() + static_cast<std::ptrdiff_t> (warm), audio.end()), bin, kSampleRate);
}

/** Runs one bare model at 384 kHz. */
template <typename Processor>
ToneAnalysis runModel (Processor&& process, double amplitude)
{
    constexpr double rate = 8.0 * kSampleRate;
    constexpr size_t size = 65536;
    const size_t bin = oddBin (1000.0, size, rate);
    std::vector<double> y (size);

    for (size_t i = 0; i < 5 * size; ++i)
    {
        const double out = process (amplitude * std::sin (2.0 * kPi * static_cast<double> ((bin * i) % size) / static_cast<double> (size)));

        if (i >= 4 * size)
            y[i - 4 * size] = out;
    }

    return analyseTone (y, bin, rate);
}

void testModels()
{
    section ("Triode alone, 0.3 V: asymmetric, second harmonic dominates");
    TriodeStage tube;
    tube.prepare (8.0 * kSampleRate);
    const auto t = runModel ([&tube] (double x) { return tube.processSample (x); }, 0.3);
    checkAbove ("H2 [dBc]", t.h2, -50.0);
    checkBelow ("H2 [dBc]", t.h2, -25.0);
    checkAbove ("H2 above H3 [dB]", t.h2 - t.h3, 10.0);

    section ("Tape alone: symmetric hysteresis, third harmonic only");
    TapeStage tape;
    tape.prepare (8.0 * kSampleRate);
    tape.setSaturation (0.5);
    const auto m = runModel ([&tape] (double x) { return tape.processSample (x); }, 0.5);
    checkAbove ("H3 [dBc]", m.h3, -50.0);
    checkBelow ("H2 [dBc]", m.h2, -90.0);
}

void testFullChain()
{
    const Setting settings[] = {
        { "moderate: -6 dBFS, drive 12 dB, saturation 50 %", 0.5, 12.0, 0.5 },
        { "hard:     -6 dBFS, drive 24 dB, saturation 70 %", 0.5, 24.0, 0.7 },
    };

    for (const auto& setting : settings)
    {
        section (setting.name);
        const OversamplingConfig none { 1, OversamplingFilter::linearPhaseFir };
        const OversamplingConfig fir4 { 4, OversamplingFilter::linearPhaseFir };
        const OversamplingConfig fir8 { 8, OversamplingFilter::linearPhaseFir };
        const OversamplingConfig iir8 { 8, OversamplingFilter::lowLatencyIir };

        const auto r1 = runEngine (setting, none, 1000.0);
        const auto r4 = runEngine (setting, fir4, 1000.0);
        const auto r8 = runEngine (setting, fir8, 1000.0);
        const auto i8 = runEngine (setting, iir8, 1000.0);

        std::printf ("  THD %.2f %%, H2 %.1f dBc, H3 %.1f dBc\n", 100.0 * r8.thd, r8.h2, r8.h3);
        std::printf ("  aliasing 20 Hz - 20 kHz:   1x %7.1f   4x %7.1f   8x FIR %7.1f   8x IIR %7.1f dBc\n",
                     r1.aliasAudible, r4.aliasAudible, r8.aliasAudible, i8.aliasAudible);
        std::printf ("  aliasing 20 Hz - Nyquist:  1x %7.1f   4x %7.1f   8x FIR %7.1f   8x IIR %7.1f dBc\n",
                     r1.aliasFull, r4.aliasFull, r8.aliasFull, i8.aliasFull);

        checkAbove ("H2 present (tube) [dBc]", r8.h2, -60.0);
        checkAbove ("H3 present (tape + clipping) [dBc]", r8.h3, -40.0);
        checkBelow ("aliasing at 8x FIR, audible band [dBc]", r8.aliasAudible, -80.0);
        checkBelow ("aliasing at 8x IIR, audible band [dBc]", i8.aliasAudible, -80.0);
        checkAbove ("improvement 1x -> 8x [dB]", r1.aliasAudible - r8.aliasAudible, 20.0);
    }

    // The half-band transition region folds onto 21.8 ... 24 kHz and is included here.
    const auto full = runEngine (settings[0], { 8, OversamplingFilter::linearPhaseFir }, 1000.0);
    section ("moderate setting, whole band up to Nyquist");
    checkBelow ("aliasing at 8x FIR, 20 Hz - 24 kHz [dBc]", full.aliasFull, -80.0);
}

void testAutoGain()
{
    section ("Auto gain: output level follows the input level");

    for (const double driveDb : { 0.0, 12.0, 30.0 })
    {
        EngineRunner runner;
        runner.engine->prepare (kSampleRate, {});
        runner.controls.fill (dbToGain (driveDb), 0.5, 0.0, 6.0, 1.0, 1.0, 1.0);
        std::vector<float> audio (4 * 48000);
        double in = 0.0, out = 0.0;

        for (size_t i = 0; i < audio.size(); ++i)
            audio[i] = static_cast<float> (0.25 * std::sin (2.0 * kPi * 0.01 * static_cast<double> (i)));

        for (size_t i = 3 * 48000; i < audio.size(); ++i)
            in += static_cast<double> (audio[i]) * static_cast<double> (audio[i]);

        runner.process (audio);

        for (size_t i = 3 * 48000; i < audio.size(); ++i)
            out += static_cast<double> (audio[i]) * static_cast<double> (audio[i]);

        std::printf ("  drive %.0f dB\n", driveDb);
        checkNear ("RMS output / input [dB]", 0.5 * toDb (out / in), 0.0, 0.2);
    }
}

} // namespace

int main()
{
    testModels();
    testFullChain();
    testAutoGain();
    return finish();
}
