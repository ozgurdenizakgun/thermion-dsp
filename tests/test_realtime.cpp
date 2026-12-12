// Stability under hostile input, absence of allocations, and speed against the real-time budget.

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <new>
#include <random>

#include "TestUtils.h"

// ---- Allocation counter: every C++ allocation in this program passes through here ----------------
static std::atomic<long> allocationCount { 0 };

void* operator new (std::size_t size)
{
    ++allocationCount;

    if (void* p = std::malloc (size > 0 ? size : 1))
        return p;

    throw std::bad_alloc();
}

void* operator new[] (std::size_t size)              { return operator new (size); }
void  operator delete (void* p) noexcept               { std::free (p); }
void  operator delete[] (void* p) noexcept             { std::free (p); }
void  operator delete (void* p, std::size_t) noexcept  { std::free (p); }
void  operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

using namespace apd;
using namespace test;

namespace
{

const OversamplingConfig allConfigs[] = {
    { 1, OversamplingFilter::linearPhaseFir },
    { 4, OversamplingFilter::linearPhaseFir },
    { 8, OversamplingFilter::linearPhaseFir },
    { 4, OversamplingFilter::lowLatencyIir },
    { 8, OversamplingFilter::lowLatencyIir },
};

const char* filterName (OversamplingConfig c)
{
    return c.factor == 1 ? "none" : c.filter == OversamplingFilter::linearPhaseFir ? "FIR" : "IIR";
}

/** Largest magnitude, or +Inf as soon as one sample is not finite. */
double worstOutput (const std::vector<float>& audio)
{
    double peak = 0.0;

    for (const float x : audio)
    {
        if (! std::isfinite (x))
            return std::numeric_limits<double>::infinity();

        peak = std::max (peak, std::abs (static_cast<double> (x)));
    }

    return peak;
}

std::vector<std::vector<float>> hostileSignals()
{
    constexpr size_t n = 12000;
    std::vector<std::vector<float>> signals (7, std::vector<float> (n, 0.0f));
    std::mt19937 random (1);
    std::uniform_real_distribution<float> uniform (-4.0f, 4.0f);

    for (size_t i = 0; i < n; ++i)
    {
        signals[0][i] = i >= 1000 ? 1.0f : 0.0f;                                  // step
        signals[1][i] = i % 2000 == 1000 ? (i % 4000 == 1000 ? 8.0f : -8.0f) : 0.0f; // impulses, +18 dBFS
        signals[2][i] = (i / 24) % 2 == 0 ? 4.0f : -4.0f;                         // 1 kHz square
        signals[3][i] = i % 2 == 0 ? 1.0f : -1.0f;                                // full scale at Nyquist
        signals[4][i] = uniform (random);                                         // clipped white noise
        signals[5][i] = 1.0e-40f;                                                 // denormals
        signals[6][i] = std::sin (0.1f * static_cast<float> (i));                 // corrupted sine
    }

    signals[6][3000] = std::numeric_limits<float>::quiet_NaN();
    signals[6][3001] = std::numeric_limits<float>::infinity();
    signals[6][3002] = -std::numeric_limits<float>::infinity();
    signals[6][3003] = std::numeric_limits<float>::max();
    return signals;
}

void testStability()
{
    section ("Stability: hostile signals x parameter corners x oversampling modes");
    const auto signals = hostileSignals();
    double worst = 0.0;
    long faults = 0;
    int cases = 0;
    EngineRunner runner;

    for (const auto config : allConfigs)
        for (const double rate : { 44100.0, 192000.0 })
            for (const double drive : { 1.0, 31.6 })
                for (const double saturation : { 0.0, 1.0 })
                    for (const double bias : { -1.0, 1.0 })
                        for (const auto& signal : signals)
                        {
                            auto audio = signal;
                            runner.engine->prepare (rate, config);
                            runner.controls.fill (drive, saturation, bias, 12.0, 0.0, 1.0, 1.0);
                            runner.process (audio);
                            worst = std::max (worst, worstOutput (audio));
                            faults += runner.engine->getTube (0).getFaultCount() + runner.engine->getTape (0).getTape().getFaultCount();
                            ++cases;
                        }

    std::printf ("  %d cases\n", cases);
    checkBelow ("largest output magnitude (Inf = NaN or Inf found)", worst, 100.0);
    checkBelow ("internal solver faults", static_cast<double> (faults), 1.0);

    section ("Stability: bare solvers driven far outside the normal range");
    TriodeStage tube;
    JilesAthertonTape tape;
    std::mt19937 random (2);
    std::uniform_real_distribution<double> uniform (-1000.0, 1000.0);
    bool finite = true;
    double largestM = 0.0;

    for (const double rate : { 44100.0, 384000.0 })
    {
        tube.prepare (rate);
        tape.prepare (rate);

        for (int i = 0; i < 200000; ++i)
        {
            const double x = (i / 500) % 2 == 0 ? uniform (random) : 0.0;
            finite = finite && std::isfinite (tube.processSample (x));
            const double m = tape.processSample (x);
            finite = finite && std::isfinite (m);
            largestM = std::max (largestM, std::abs (m));
        }
    }

    checkAbove ("all outputs finite (1 = yes)", finite ? 1.0 : 0.0, 0.5);
    checkBelow ("|M / Ms|", largestM, 1.0);
}

void testAutomationAndSwitching()
{
    section ("Parameter jumps and oversampling changes while running");
    EngineRunner runner;
    runner.engine->prepare (48000.0, allConfigs[1]);
    std::mt19937 random (3);
    std::uniform_real_distribution<double> unit (0.0, 1.0);
    std::vector<float> left (64), right (64);
    double worst = 0.0;
    long phase = 0;
    allocationCount = 0;

    for (int block = 0; block < 6000; ++block)
    {
        for (size_t i = 0; i < left.size(); ++i, ++phase)
        {
            left[i] = static_cast<float> (0.7 * std::sin (0.05 * static_cast<double> (phase)));
            right[i] = -left[i];
            runner.controls.driveGain[i]  = dbToGain (30.0 * unit (random));
            runner.controls.saturation[i] = unit (random);
            runner.controls.bias[i]       = 2.0 * unit (random) - 1.0;
            runner.controls.emphasisDb[i] = 12.0 * unit (random);
            runner.controls.autoGain[i]   = unit (random);
            runner.controls.mix[i]        = unit (random);
            runner.controls.outputGain[i] = unit (random);
        }

        if (block % 100 == 0)
            runner.engine->requestOversampling (allConfigs[(block / 100) % 5]);

        runner.process (left, &right);
        worst = std::max ({ worst, worstOutput (left), worstOutput (right) });
    }

    const long allocations = allocationCount;
    checkBelow ("largest output magnitude", worst, 100.0);
    checkBelow ("heap allocations while processing", static_cast<double> (allocations), 1.0);
}

void testDryPath()
{
    section ("Dry path: bit-exact and delayed by exactly the reported latency");

    for (const auto config : allConfigs)
    {
        EngineRunner runner;
        runner.engine->prepare (48000.0, config);
        runner.controls.fill (4.0, 0.5, 0.0, 6.0, 0.0, 0.0, 1.0);
        std::vector<float> in (4000);
        std::mt19937 random (4);
        std::uniform_real_distribution<float> uniform (-1.0f, 1.0f);

        for (auto& x : in)
            x = uniform (random);

        auto out = in;
        runner.process (out);
        const auto latency = static_cast<size_t> (runner.engine->getLatencySamples());
        double error = 0.0;

        for (size_t i = latency; i < in.size(); ++i)
            error = std::max (error, std::abs (static_cast<double> (out[i]) - static_cast<double> (in[i - latency])));

        std::printf ("  %dx %s, latency %d\n", config.factor, filterName (config), static_cast<int> (latency));
        checkBelow ("largest deviation", error, 1.0e-9);
    }
}

void benchmark()
{
    constexpr int blockSize = 512;
    constexpr double budgetMs = 1000.0 * blockSize / 48000.0;
    char title[96];
    std::snprintf (title, sizeof (title), "Benchmark: %d stereo samples at 48 kHz, budget %.2f ms", blockSize, budgetMs);
    section (title);

    for (const auto config : allConfigs)
    {
        EngineRunner runner;
        runner.engine->prepare (48000.0, config);
        runner.controls.fill (dbToGain (18.0), 0.6, 0.0, 6.0, 1.0, 1.0, 1.0);
        std::vector<float> left (blockSize), right (blockSize);
        std::vector<double> times;
        times.reserve (600);
        long phase = 0;

        for (int block = 0; block < 600; ++block)
        {
            for (size_t i = 0; i < left.size(); ++i, ++phase)
            {
                const double t = static_cast<double> (phase) / 48000.0;
                left[i]  = static_cast<float> (0.3 * std::sin (2.0 * kPi * 110.0 * t) + 0.2 * std::sin (2.0 * kPi * 3100.0 * t));
                right[i] = static_cast<float> (0.3 * std::sin (2.0 * kPi * 147.0 * t) + 0.2 * std::sin (2.0 * kPi * 7300.0 * t));
            }

            const auto start = std::chrono::steady_clock::now();
            runner.process (left, &right);
            const auto stop = std::chrono::steady_clock::now();

            if (block >= 100) // skip warm-up
                times.push_back (std::chrono::duration<double, std::milli> (stop - start).count());
        }

        std::sort (times.begin(), times.end());
        const double median = times[times.size() / 2];
        const double p99 = times[times.size() * 99 / 100];
        std::printf ("  %dx %-4s  median %.3f ms (%.1f %% of budget), 99th percentile %.3f ms\n",
                     config.factor, filterName (config), median, 100.0 * median / budgetMs, p99);

       #ifdef NDEBUG
        // The median is used because other programs may occupy the cores while the test runs.
        checkBelow ("median / budget", median / budgetMs, THERMION_BENCHMARK_LIMIT);
       #endif
    }

   #ifndef NDEBUG
    std::printf ("  (debug build: timing reported, not checked)\n");
   #endif
}

} // namespace

int main()
{
    testStability();
    testAutomationAndSwitching();
    testDryPath();
    benchmark();
    return finish();
}
