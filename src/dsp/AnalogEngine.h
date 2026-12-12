#pragma once

#include <array>

#include "AutoGain.h"
#include "EmphasisFilter.h"
#include "JilesAthertonTape.h"
#include "Oversampler.h"
#include "TriodeStage.h"

namespace apd
{

/** Sample-accurate control signals for one chunk. The owner smooths them; the engine only reads. */
struct ControlBlock
{
    static constexpr int kSize = Oversampler::kMaxBlock;
    using Signal = std::array<double, kSize>;

    Signal driveGain {};    // linear, 1.0 full scale = 1 V at the grid
    Signal saturation {};   // 0 ... 1
    Signal bias {};         // -1 ... +1
    Signal emphasisDb {};   // 0 ... 12
    Signal autoGain {};     // 0 = off, 1 = on
    Signal mix {};          // 0 = dry, 1 = wet
    Signal outputGain {};   // linear

    void fill (double drive, double sat, double biasAmount, double emphasis, double agc, double wet, double output) noexcept
    {
        driveGain.fill (drive);
        saturation.fill (sat);
        bias.fill (biasAmount);
        emphasisDb.fill (emphasis);
        autoGain.fill (agc);
        mix.fill (wet);
        outputGain.fill (output);
    }
};

/** The complete signal path, independent of JUCE:

        in -> drive -> upsample -> triode -> pre-emphasis -> tape -> de-emphasis -> downsample
           -> DC block -> auto gain -> dry/wet mix (latency aligned) -> output gain -> out

    No function allocates, locks, throws or performs a system call. The object contains all of its
    buffers (several tens of kB), so create it on the heap or as a member of a heap object.
*/
class AnalogEngine
{
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kMaxChunk    = ControlBlock::kSize;
    static constexpr double kEmphasisCornerHz = 4000.0;

    void prepare (double newSampleRate, OversamplingConfig config) noexcept
    {
        sampleRate = newSampleRate;
        fadeStep   = 1.0 / (0.005 * sampleRate);
        dcCoefficient = std::tan (kPi * 5.0 / sampleRate);
        dcCoefficient /= 1.0 + dcCoefficient;
        requested = config;
        autoGain.prepare (sampleRate);
        applyConfig (config);

        for (auto& c : channels)
            c.dry.fill (0.0);

        writePosition = 0;
        fade = 1.0;
        holdSamples = 0;
    }

    /** Clears all signal memory; the circuit restarts at its operating point. */
    void reset() noexcept { prepare (sampleRate, requested); }

    /** May be called from the audio thread at any time. The change is carried out behind a 5 ms
        fade, because filter state cannot be carried over between two sample rates. */
    void requestOversampling (OversamplingConfig config) noexcept { requested = config; }

    /** Latency of the configuration that is currently running. */
    int getLatencySamples() const noexcept { return latency; }

    /** In-place processing of n <= kMaxChunk samples. */
    void process (float* const* audio, int numChannels, int n, const ControlBlock& controls) noexcept
    {
        numChannels = std::min (numChannels, kMaxChannels);
        n = std::min (n, kMaxChunk);

        if (numChannels <= 0 || n <= 0)
            return;

        if (requested != active && fade <= 0.0)
        {
            applyConfig (requested);
            holdSamples = latency;
        }

        if (needsSettling)
            settle (controls);

        const int factor = active.factor;

        for (int c = 0; c < numChannels; ++c)
            renderWet (channels[static_cast<size_t> (c)], audio[c], n, factor, controls);

        const double fadeTarget = requested != active ? 0.0 : 1.0;

        for (int i = 0; i < n; ++i)
        {
            const auto s = static_cast<size_t> (i);
            const int readPosition = (writePosition + i - latency) & kDelayMask;

            std::array<double, kMaxChannels> dry {}, wet {};
            double dryPower = 0.0, wetPower = 0.0;

            for (int c = 0; c < numChannels; ++c)
            {
                const auto ch = static_cast<size_t> (c);
                dry[ch] = channels[ch].dry[static_cast<size_t> (readPosition)];
                wet[ch] = channels[ch].wet[s];
                dryPower += dry[ch] * dry[ch];
                wetPower += wet[ch] * wet[ch];
            }

            const double makeUp = autoGain.processSample (dryPower / numChannels, wetPower / numChannels);
            const double wetGain = 1.0 + controls.autoGain[s] * (makeUp - 1.0);

            if (holdSamples > 0)
                --holdSamples;
            else if (fade < fadeTarget)
                fade = std::min (fade + fadeStep, 1.0);
            else if (fade > fadeTarget)
                fade = std::max (fade - fadeStep, 0.0);

            const double wetLevel = controls.mix[s] * wetGain;
            const double dryLevel = 1.0 - controls.mix[s];
            const double out = controls.outputGain[s] * fade;

            for (int c = 0; c < numChannels; ++c)
            {
                const auto ch = static_cast<size_t> (c);
                audio[c][i] = static_cast<float> (out * (dryLevel * dry[ch] + wetLevel * wet[ch]));
            }
        }

        writePosition = (writePosition + n) & kDelayMask;
    }

    // --- Diagnostics -------------------------------------------------------------------------------
    const TriodeStage& getTube (int channel) const noexcept { return channels[static_cast<size_t> (channel)].tube; }
    const TapeStage&   getTape (int channel) const noexcept { return channels[static_cast<size_t> (channel)].tape; }

private:
    static constexpr int kDelaySize = 256; // power of two, > max latency + max chunk
    static constexpr int kDelayMask = kDelaySize - 1;

    struct Channel
    {
        Oversampler   oversampler;
        TriodeStage   tube;
        EmphasisShelf preEmphasis, deEmphasis;
        TapeStage     tape;
        double        dcState = 0.0;

        std::array<double, kMaxChunk> wet {};
        std::array<double, kMaxChunk * Oversampler::kMaxFactor> high {};
        std::array<double, kDelaySize> dry {};
    };

    void renderWet (Channel& c, const float* in, int n, int factor, const ControlBlock& controls) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const auto s = static_cast<size_t> (i);
            const double x = sanitiseInput (static_cast<double> (in[i]));
            c.dry[static_cast<size_t> ((writePosition + i) & kDelayMask)] = x;
            c.wet[s] = x * controls.driveGain[s];
        }

        c.oversampler.up (c.wet.data(), n, c.high.data());
        double* sample = c.high.data();

        for (int i = 0; i < n; ++i)
        {
            setControls (c, controls, static_cast<size_t> (i));

            for (int k = 0; k < factor; ++k, ++sample)
            {
                const double tube = c.tube.processSample (*sample);
                const double tape = c.tape.processSample (c.preEmphasis.processSample (tube));
                *sample = c.deEmphasis.processSample (tape);
            }
        }

        c.oversampler.down (c.high.data(), n);

        for (int i = 0; i < n; ++i)
        {
            // 5 Hz high-pass: removes the offset left by remanence and by asymmetric clipping.
            const double x = c.high[static_cast<size_t> (i)];
            const double v = (x - c.dcState) * dcCoefficient;
            const double lp = v + c.dcState;
            c.dcState = lp + v;
            c.wet[static_cast<size_t> (i)] = x - lp;
        }
    }

    static void setControls (Channel& c, const ControlBlock& controls, size_t i) noexcept
    {
        c.tube.setBias (controls.bias[i]);
        c.tape.setSaturation (controls.saturation[i]);
        c.preEmphasis.setGainDb (controls.emphasisDb[i]);
        c.deEmphasis.setGainDb (controls.emphasisDb[i]);
    }

    /** Starts the circuit at the operating point of the actual bias instead of drifting there. */
    void settle (const ControlBlock& controls) noexcept
    {
        for (auto& c : channels)
        {
            setControls (c, controls, 0);
            c.tube.reset();
        }

        autoGain.reset (controls.driveGain[0]);
        needsSettling = false;
    }

    void applyConfig (OversamplingConfig config) noexcept
    {
        active = config;

        for (auto& c : channels)
        {
            c.oversampler.configure (config);
            const double rate = sampleRate * c.oversampler.getFactor();
            c.tube.prepare (rate);
            c.tape.prepare (rate);
            c.preEmphasis.prepare (rate, kEmphasisCornerHz, EmphasisShelf::Type::pre);
            c.deEmphasis.prepare (rate, kEmphasisCornerHz, EmphasisShelf::Type::de);
            c.dcState = 0.0;
        }

        latency = channels[0].oversampler.getLatencySamples();
        needsSettling = true;
    }

    std::array<Channel, kMaxChannels> channels;
    AutoGain autoGain;

    OversamplingConfig active, requested;
    double sampleRate = 48000.0;
    double dcCoefficient = 0.0;
    double fade = 1.0, fadeStep = 0.0;
    int    latency = 0, writePosition = 0, holdSamples = 0;
    bool   needsSettling = true;
};

} // namespace apd
