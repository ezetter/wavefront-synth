#include "Replaying.h"

namespace Replaying
{
    namespace
    {
        constexpr int turns = 1024;         // the directions a bin's phase is picked from

        /** A unit turn's cosines and sines, to give each bin a random phase without working one out. */
        const std::array<std::pair<float, float>, turns>& unitTurns()
        {
            static const auto table = []
            {
                std::array<std::pair<float, float>, turns> result;
                for (int i = 0; i < turns; ++i)
                {
                    const auto angle = juce::MathConstants<double>::twoPi * i / turns;
                    result[(size_t) i] = { (float) std::cos (angle), (float) std::sin (angle) };
                }
                return result;
            }();

            return table;
        }

        /** Each of a band's figures (see Replay) as an amplitude: the square root of its power in each hertz. */
        const std::array<float, 257>& amplitudes()
        {
            static const auto table = []
            {
                std::array<float, 257> result {};
                for (int i = 1; i < 257; ++i)
                    result[(size_t) i] = (float) std::sqrt (Replay::fromNoiseStep ((double) i));
                return result;
            }();

            return table;
        }
    }

    void Noise::prepare (double rate)
    {
        sampleRate = rate;

        // A frame of about 11 milliseconds, whatever the sample rate.
        const auto order = rate < 64000.0 ? 9 : (rate < 128000.0 ? 10 : 11);
        size = 1 << order;
        hop = size / 2;
        fft = std::make_unique<juce::dsp::FFT> (order);
        work.assign ((size_t) size * 2, 0.0f);
        frame.assign ((size_t) size, 0.0f);
        ahead.assign ((size_t) hop, 0.0f);
        overlap.assign ((size_t) hop, 0.0f);

        // Frames overlap by half, each shaped so that two always add up to a steady loudness.
        window.resize ((size_t) size);
        for (int n = 0; n < size; ++n)
            window[(size_t) n] = (float) std::sin (juce::MathConstants<double>::pi * (n + 0.5) / size);

        bandOfBin.resize ((size_t) hop);
        for (int k = 0; k < hop; ++k)
            bandOfBin[(size_t) k] = (float) Replay::bandOf (juce::jmax (1.0, k * rate / size));

        // How tall a wave one bin's coefficient makes, found by making one.
        work[16] = 1.0f;
        fft->performRealOnlyInverseTransform (work.data());
        auto peak = 0.0f;
        for (int n = 0; n < size; ++n)
            peak = juce::jmax (peak, std::abs (work[(size_t) n]));
        std::fill (work.begin(), work.end(), 0.0f);

        // A bin stands for the noise across rate / size hertz: a wave with that much power is this tall.
        binScale = (float) (std::sqrt (2.0 * rate / size) / juce::jmax (1.0e-12f, peak));

        unitTurns();
        amplitudes();
        at = hop;
        primed = false;
    }

    void Noise::start (juce::uint32 seed) noexcept
    {
        state = seed != 0 ? seed : 0x9e3779b9u;
        at = hop;
        primed = false;
    }

    juce::uint32 Noise::random() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    void Noise::makeFrame (const Replay& replay, double time, double keyRatio) noexcept
    {
        // The bands as they are at this moment, between the two frames of them either side of it.
        const auto frames = replay.numNoiseFrames();
        const auto place = juce::jlimit (0.0, (double) (frames - 1), time / replay.noiseStep);
        const auto first = juce::jmin ((int) place, juce::jmax (0, frames - 2));
        const auto second = juce::jmin (first + 1, frames - 1);
        const auto between = (float) (place - first);
        const auto* a = replay.noise.data() + (size_t) first * Replay::numBands;
        const auto* b = replay.noise.data() + (size_t) second * Replay::numBands;

        std::array<float, Replay::numBands> bands;
        for (size_t band = 0; band < bands.size(); ++band)
            bands[band] = (float) a[band] + between * ((float) b[band] - (float) a[band]);

        // A higher key moves the noise up with the note, spread over more hertz, so thinner in each.
        constexpr auto top = (float) (Replay::numBands - 1);
        const auto shift = (float) (std::log (juce::jmax (1.0e-6, keyRatio)) / std::log (Replay::highestBand / Replay::lowestBand)) * top;
        const auto scale = binScale / (float) std::sqrt (juce::jmax (1.0e-6, keyRatio));
        const auto& turn = unitTurns();
        const auto& amplitude = amplitudes();

        work[0] = work[1] = 0.0f;

        for (int k = 1; k < hop; ++k)
        {
            const auto band = bandOfBin[(size_t) k] - shift;
            auto height = 0.0f;

            // Nothing above the top band, and what's in the lowest band below it.
            if (band < top + 1.0f)
            {
                const auto within = juce::jlimit (0.0f, top, band);
                const auto low = juce::jmin ((int) within, Replay::numBands - 2);
                const auto steps = bands[(size_t) low] + (within - (float) low) * (bands[(size_t) low + 1] - bands[(size_t) low]);
                const auto whole = juce::jlimit (0, 255, (int) steps);
                height = amplitude[(size_t) whole] + (steps - (float) whole) * (amplitude[(size_t) whole + 1] - amplitude[(size_t) whole]);

                if (band > top)
                    height *= top + 1.0f - band;
            }

            const auto& [c, s] = turn[(size_t) (random() >> 22)];
            work[(size_t) k * 2] = height * scale * c;
            work[(size_t) k * 2 + 1] = height * scale * s;
        }

        work[(size_t) size] = work[(size_t) size + 1] = 0.0f;
        fft->performRealOnlyInverseTransform (work.data());

        for (int n = 0; n < size; ++n)
            frame[(size_t) n] = work[(size_t) n] * window[(size_t) n];
    }

    float Noise::next (const Replay& replay, double time, double timeStep, double keyRatio) noexcept
    {
        if (size == 0)
            return 0.0f;

        if (! primed)
        {
            // As if a frame had already begun half a frame ago, so the noise is all there from the first sample.
            makeFrame (replay, time, keyRatio);
            std::copy (frame.begin() + hop, frame.end(), overlap.begin());
            primed = true;
            at = hop;
        }

        if (at >= hop)
        {
            makeFrame (replay, time + timeStep * hop, keyRatio);

            for (int n = 0; n < hop; ++n)
            {
                ahead[(size_t) n] = overlap[(size_t) n] + frame[(size_t) n];
                overlap[(size_t) n] = frame[(size_t) (hop + n)];
            }

            at = 0;
        }

        return ahead[(size_t) at++];
    }

    std::vector<float> render (const Wavetables::Table& table, double sampleRate, const Settings& settings)
    {
        std::vector<float> out;

        if (table.replay == nullptr || ! table.replay->isValid() || sampleRate <= 0.0)
            return out;

        const auto& replay = *table.replay;
        auto playing = settings;
        playing.mode = once;

        Player player;
        player.prepare (sampleRate);
        player.start (0x2545f491u);
        auto phase = 0.0;
        const auto key = replay.rootFrequency();
        out.reserve ((size_t) (replay.length / juce::jmax (0.01f, playing.speed) * sampleRate) + 16);

        // No further than the sample goes at this speed, whatever happens.
        const auto most = (size_t) (replay.length / juce::jmax (0.01f, playing.speed) * sampleRate * 1.01) + 64;

        while (! player.isFinished() && out.size() < most)
            out.push_back (player.next (table, playing, key, phase, [] (float position) { return position; }));

        return out;
    }
}
