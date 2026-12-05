#include "Wavetables.h"

#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <complex>
#include <functional>
#include <mutex>
#include <thread>

namespace Wavetables
{
namespace
{
    using Spectrum = std::vector<std::complex<double>>;    // [harmonic], 0..maxHarmonics; index 0 is unused (no DC)

    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    constexpr double pi = juce::MathConstants<double>::pi;
    constexpr int oversampledOrder = 13;                     // made at 8192 samples a cycle, then band limited
    constexpr int oversampledSize = 1 << oversampledOrder;

    // A table is described either by its waveform, wave (morph 0..1, phase 0..1) -> -1..1, or by its harmonics,
    // harmonic (morph 0..1, harmonic number) -> amplitude of a sine at that harmonic.
    struct Recipe
    {
        juce::String name;
        std::function<double (double t, double p)> wave;
        std::function<double (double t, int k)> harmonic;
    };

    double frac (double x)            { return x - std::floor (x); }
    double sine (double p)            { return std::sin (twoPi * p); }
    double saw (double p)             { return p < 0.5 ? 2.0 * p : 2.0 * p - 2.0; }
    double square (double p)          { return p < 0.5 ? 1.0 : -1.0; }
    double triangle (double p)        { return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); }
    double smooth (double x)          { return x * x * (3.0 - 2.0 * x); }

    double gauss (double x, double centre, double width)
    {
        const auto d = (x - centre) / width;
        return std::exp (-0.5 * d * d);
    }

    // Steps through a list of shapes as t goes from 0 to 1, crossfading between neighbours.
    double through (std::initializer_list<double (*)(double)> shapes, double t, double p)
    {
        const auto count = (int) shapes.size();
        const auto position = juce::jlimit (0.0, 1.0, t) * (count - 1);
        const auto index = juce::jmin ((int) position, count - 2);
        const auto mix = position - index;
        auto* list = shapes.begin();
        return list[index] (p) * (1.0 - mix) + list[index + 1] (p) * mix;
    }

    struct Vowel { double f1, f2, f3; };
    constexpr Vowel vowels[] { { 730, 1090, 2440 },   // a
                               { 530, 1840, 2480 },   // e
                               { 270, 2290, 3010 },   // i
                               { 570,  840, 2410 },   // o
                               { 300,  870, 2240 } }; // u

    double formants (double t, int k)
    {
        const auto position = t * 4.0;
        const auto index = juce::jmin ((int) position, 3);
        const auto mix = smooth (position - index);
        const auto& a = vowels[index];
        const auto& b = vowels[index + 1];
        const auto f1 = juce::jmap (mix, a.f1, b.f1), f2 = juce::jmap (mix, a.f2, b.f2), f3 = juce::jmap (mix, a.f3, b.f3);

        const auto frequency = k * 110.0;   // the vowels are shaped for a note around A2
        const auto envelope = gauss (frequency, f1, 90.0) + 0.6 * gauss (frequency, f2, 120.0) + 0.3 * gauss (frequency, f3, 160.0);
        return (0.04 + envelope) / std::pow ((double) k, 0.6);
    }

    double randomSpectrum (double t, int k)
    {
        constexpr int keyframes = 5;
        constexpr int partials = 64;

        static const auto amplitudes = []
        {
            juce::Random random (20261205);
            std::vector<std::array<double, partials + 1>> list (keyframes);

            for (auto& frame : list)
            {
                frame[0] = 0.0;
                frame[1] = 1.0;

                for (int h = 2; h <= partials; ++h)
                {
                    const auto r = random.nextDouble();
                    frame[(size_t) h] = r * r * r / std::sqrt ((double) h);
                }
            }

            return list;
        }();

        if (k > partials)
            return 0.0;

        const auto position = t * (keyframes - 1);
        const auto index = juce::jmin ((int) position, keyframes - 2);
        const auto mix = smooth (position - index);
        return amplitudes[(size_t) index][(size_t) k] * (1.0 - mix) + amplitudes[(size_t) index + 1][(size_t) k] * mix;
    }

    const std::vector<Recipe>& recipes()
    {
        static const std::vector<Recipe> list
        {
            { "Classic", [] (double t, double p) { return through ({ sine, triangle, saw, square }, t, p); }, {} },

            { "Sine to Saw", {}, [] (double t, int k)
                { return (k % 2 == 0 ? -1.0 : 1.0) / k * std::pow ((double) k, -6.0 * (1.0 - t)); } },

            { "Pulse Width", [] (double t, double p) { return p < 0.5 - 0.47 * t ? 1.0 : -1.0; }, {} },

            { "Hard Sync", [] (double t, double p) { return 2.0 * frac (p * (1.0 + 7.0 * t)) - 1.0; }, {} },

            { "Harmonic Sweep", {}, [] (double t, int k)
                { return gauss (k, 1.0 + 30.0 * t, 1.6) + (k == 1 ? 0.5 : 0.0); } },

            { "Vowels", {}, formants },

            { "FM Growl", [] (double t, double p) { return std::sin (twoPi * p + 8.0 * t * sine (p)); }, {} },

            { "FM Metal", [] (double t, double p) { return std::sin (twoPi * p + 6.0 * t * sine (3.0 * p)); }, {} },

            { "Wavefold", [] (double t, double p)
                { return std::asin (std::sin ((1.0 + 7.0 * t) * sine (p) * pi / 2.0)) * 2.0 / pi; }, {} },

            { "Resonance", [] (double t, double p) { return (1.0 - p) * std::cos (twoPi * p * (1.0 + 11.0 * t)); }, {} },

            { "Digital Steps", [] (double t, double p)
                {
                    const auto samples = juce::jmap (t, 64.0, 4.0);
                    const auto levels = juce::jmap (t, 16.0, 1.0);
                    return std::round (sine (std::floor (p * samples) / samples) * levels) / levels;
                }, {} },

            { "Organ", {}, [] (double t, int k)
                {
                    static constexpr int bars[] { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                    for (int i = 0; i < 9; ++i)
                        if (bars[i] == k)
                            return i == 0 ? 1.0 : juce::jlimit (0.0, 1.0, t * 8.0 - (i - 1)) * (1.0 - 0.05 * i);
                    return 0.0;
                } },

            { "Comb Sweep", {}, [] (double t, int k)
                { return (0.5 + 0.5 * std::cos (twoPi * k * (0.04 + 0.46 * t))) / k; } },

            { "Odd to Even", {}, [] (double t, int k)
                {
                    if (k == 1)
                        return 1.0;
                    return (k % 2 == 1 ? 1.0 - t : t) / k;
                } },

            { "Drive", [] (double t, double p)
                {
                    const auto gain = 1.0 + 24.0 * t * t;
                    return std::tanh (gain * (sine (p) + 0.25 * t)) / std::tanh (gain);
                }, {} },

            { "Spectral Drift", {}, randomSpectrum },
        };

        return list;
    }

    Spectrum spectrumOf (const Recipe& recipe, double t, juce::dsp::FFT& forward)
    {
        Spectrum spectrum ((size_t) maxHarmonics + 1);

        if (recipe.harmonic)
        {
            // A sine at harmonic k is -i in the spectrum.
            for (int k = 1; k < maxHarmonics; ++k)
                spectrum[(size_t) k] = { 0.0, -recipe.harmonic (t, k) };

            return spectrum;
        }

        std::vector<juce::dsp::Complex<float>> in ((size_t) oversampledSize), out ((size_t) oversampledSize);

        for (int n = 0; n < oversampledSize; ++n)
            in[(size_t) n] = { (float) recipe.wave (t, (double) n / oversampledSize), 0.0f };

        forward.perform (in.data(), out.data(), false);

        for (int k = 1; k < maxHarmonics; ++k)
            spectrum[(size_t) k] = { out[(size_t) k].real(), out[(size_t) k].imag() };

        return spectrum;
    }

    /** An inverse transform for one band limit's cycle length, scaled so that a coefficient of 1 at a harmonic and
        its mirror makes a sine of height 2, whatever the length, so every band limit comes out at the same level. */
    struct Inverse
    {
        explicit Inverse (int size)
            : fft (juce::roundToInt (std::log2 (size))), bins ((size_t) size), cycle ((size_t) size)
        {
            bins[1] = bins[(size_t) size - 1] = { 1.0f, 0.0f };
            fft.perform (bins.data(), cycle.data(), true);

            float peak = 0.0f;
            for (auto& c : cycle)
                peak = juce::jmax (peak, std::abs (c.real()));

            scale = 2.0f / peak;
        }

        juce::dsp::FFT fft;
        std::vector<juce::dsp::Complex<float>> bins, cycle;
        float scale = 1.0f;
    };

    Table make (const Recipe& recipe)
    {
        Table table;
        table.samples.resize ((size_t) numFrames * frameStride);
        table.display.resize ((size_t) numFrames * displayPoints);

        juce::dsp::FFT forward (oversampledOrder);
        std::vector<std::unique_ptr<Inverse>> inverses;

        for (int level = 0; level < numLevels; ++level)
            inverses.push_back (std::make_unique<Inverse> (levelSize (level)));

        for (int f = 0; f < numFrames; ++f)
        {
            const auto spectrum = spectrumOf (recipe, (double) f / (numFrames - 1), forward);
            float gain = 1.0f;

            for (int level = 0; level < numLevels; ++level)
            {
                auto& inverse = *inverses[(size_t) level];
                const auto size = levelSize (level);
                const auto limit = juce::jmin (maxHarmonics >> level, size / 2 - 1);
                std::fill (inverse.bins.begin(), inverse.bins.end(), juce::dsp::Complex<float>());

                for (int k = 1; k <= limit; ++k)
                {
                    const auto value = spectrum[(size_t) k];
                    inverse.bins[(size_t) k] = { (float) value.real(), (float) value.imag() };
                    inverse.bins[(size_t) (size - k)] = { (float) value.real(), (float) -value.imag() };
                }

                inverse.fft.perform (inverse.bins.data(), inverse.cycle.data(), true);

                auto* samples = const_cast<float*> (table.frame (level, f));

                for (int n = 0; n < size; ++n)
                    samples[n] = inverse.cycle[(size_t) n].real() * inverse.scale;

                // Every frame peaks at 1 in its brightest version, so the table keeps a steady level as it morphs.
                if (level == 0)
                {
                    const auto peak = juce::FloatVectorOperations::findMaximum (samples, size);
                    const auto trough = juce::FloatVectorOperations::findMinimum (samples, size);
                    const auto biggest = juce::jmax (peak, -trough);
                    gain = biggest > 1.0e-9f ? 1.0f / biggest : 0.0f;
                }

                juce::FloatVectorOperations::multiply (samples, gain, size);
                samples[size] = samples[0];

                if (level == 2)
                    for (int i = 0; i < displayPoints; ++i)
                        table.display[(size_t) (f * displayPoints + i)] = samples[i * size / displayPoints];
            }
        }

        return table;
    }

    std::vector<Table>& allTables()
    {
        static std::vector<Table> tables;
        static std::once_flag once;

        // The tables are made side by side, one thread each, so the synth starts quickly.
        std::call_once (once, []
        {
            const auto& list = recipes();
            tables.resize (list.size());
            std::vector<std::thread> threads;

            for (size_t i = 0; i < list.size(); ++i)
                threads.emplace_back ([i, &list] { tables[i] = make (list[i]); });

            for (auto& thread : threads)
                thread.join();
        });

        return tables;
    }
}

const juce::StringArray& names()
{
    static const auto list = []
    {
        juce::StringArray result;
        for (const auto& recipe : recipes())
            result.add (recipe.name);
        return result;
    }();

    return list;
}

int numTables()                    { return (int) recipes().size(); }
void prepareAll()                  { allTables(); }

const Table& get (int index)
{
    auto& tables = allTables();
    return tables[(size_t) juce::jlimit (0, (int) tables.size() - 1, index)];
}

int levelFor (double frequency, double sampleRate) noexcept
{
    const auto allowed = sampleRate * 0.5 / juce::jmax (1.0, frequency);

    for (int level = 0; level < numLevels; ++level)
        if ((double) (maxHarmonics >> level) <= allowed)
            return level;

    return numLevels - 1;
}
}
