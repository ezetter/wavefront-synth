#include "Wavetables.h"

#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <cmath>
#include <complex>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace Wavetables
{
namespace
{
    constexpr double tau = juce::MathConstants<double>::twoPi;
    constexpr double pi = juce::MathConstants<double>::pi;

    //==================================================================================================================
    // One frame's spectrum: a complex coefficient for each harmonic, where the frame is 2 Re sum c[h] e^(i h theta).

    struct Harmonics
    {
        std::vector<std::complex<double>> c = std::vector<std::complex<double>> ((size_t) maxHarmonics);

        /** Adds the partial amplitude * sin (h theta + phase). */
        void add (int h, double amplitude, double phase = 0.0)
        {
            if (h >= 1 && h < maxHarmonics)
                c[(size_t) h] += std::complex<double> (0.5 * amplitude * std::sin (phase), -0.5 * amplitude * std::cos (phase));
        }

        /** Multiplies harmonic h by a complex gain. */
        void scale (int h, double gr, double gi)
        {
            c[(size_t) h] *= std::complex<double> (gr, gi);
        }
    };

    // A table is made either from its waveform, wave (morph 0..1, phase 0..1) -> about -1..1, or by filling in its
    // harmonics, spectrum (morph 0..1, harmonics).
    using WaveFunction = std::function<double (double t, double p)>;
    using SpectrumFunction = std::function<void (double t, Harmonics&)>;

    struct Recipe
    {
        juce::String name, category;
        WaveFunction wave;
        SpectrumFunction spectrum;
        bool keepsLevels = false;                   // its frames keep the heights its spectrum gives, rather than all peaking at 1
        std::shared_ptr<const Replay> replay;       // how the sample it was resynthesised from played
    };

    //==================================================================================================================
    // Helpers for the recipes.

    double fract (double x)                         { return x - std::floor (x); }
    double clamp01 (double x)                       { return juce::jlimit (0.0, 1.0, x); }
    double mixd (double a, double b, double t)      { return a + (b - a) * t; }
    double smooth (double x)                        { const auto c = clamp01 (x); return c * c * (3.0 - 2.0 * c); }

    double sine (double p)                          { return std::sin (tau * p); }
    double ramp (double p)                          { return 2.0 * fract (p) - 1.0; }
    double saw (double p)                           { return 2.0 * fract (p + 0.5) - 1.0; }
    double tri (double p)                           { return 1.0 - 4.0 * std::abs (fract (p + 0.25) - 0.5); }
    double square (double p)                        { return fract (p) < 0.5 ? 1.0 : -1.0; }

    /** Reflects any value back into -1..1, like a triangle wavefolder. */
    double fold (double x)
    {
        const auto y = fract ((x + 1.0) * 0.25) * 4.0;
        return y < 2.0 ? y - 1.0 : 3.0 - y;
    }

    /** Splits a morph position across n keyframes: the keyframe to its left, and how far towards the next. */
    std::pair<int, double> seg (double t, int n)
    {
        const auto x = clamp01 (t) * (n - 1);
        const auto i = juce::jmin ((int) x, n - 2);
        return { i, x - i };
    }

    /** A repeatable pseudo-random value in 0..1. */
    double hash01 (int a, int b = 0)
    {
        auto x = (uint32_t) a * 0x9E3779B1u;
        x = x + (uint32_t) b * 0x85EBCA6Bu + 0x01234567u;
        x ^= x >> 15; x *= 0x2C1B3C6Du;
        x ^= x >> 12; x *= 0x297A2D39u;
        x ^= x >> 15;
        return (double) (x >> 8) / 16777216.0;
    }

    /** A 2-pole filter applied to the spectrum. fc is the cutoff as a harmonic number. */
    enum class Filter { lowPass, highPass, bandPass };

    void applyFilter (Harmonics& h, int maxH, double fc, double q, Filter kind, double dry = 0.0)
    {
        for (int n = 1; n <= maxH; ++n)
        {
            const auto x = n / fc;
            const auto dr = 1.0 - x * x;
            const auto di = x / q;
            const auto den = dr * dr + di * di;
            auto nr = 1.0, ni = 0.0;

            if (kind == Filter::highPass) nr = -x * x;
            if (kind == Filter::bandPass) { nr = 0.0; ni = x / q; }

            const auto gr = (nr * dr + ni * di) / den;
            const auto gi = (ni * dr - nr * di) / den;
            h.scale (n, gr + dry, gi);
        }
    }

    using Formants = std::array<double, 3>;

    constexpr Formants vowelFormants[] { { 800, 1150, 2900 },   // a
                                         { 350, 2000, 2800 },   // e
                                         { 270, 2140, 2950 },   // i
                                         { 450,  800, 2830 },   // o
                                         { 325,  700, 2700 } }; // u

    Formants mixFormants (const Formants& a, const Formants& b, double f)
    {
        return { mixd (a[0], b[0], f), mixd (a[1], b[1], f), mixd (a[2], b[2], f) };
    }

    void addFormants (Harmonics& h, double f0, const Formants& formants, double tilt)
    {
        constexpr double gains[] { 1.0, 0.6, 0.35 };
        const auto maxH = juce::jmin (maxHarmonics - 1, (int) (5000.0 / f0));

        for (int n = 1; n <= maxH; ++n)
        {
            const auto f = n * f0;
            auto a = 0.02;

            for (int k = 0; k < 3; ++k)
            {
                const auto bandwidth = 60.0 + 0.04 * formants[(size_t) k];
                const auto d = (f - formants[(size_t) k]) / bandwidth;
                a += gains[k] / (1.0 + d * d);
            }

            h.add (n, a * std::pow ((double) n, -tilt));
        }
    }

    void sawSpectrum (Harmonics& h, int maxH, bool oddOnly = false)
    {
        for (int n = 1; n <= maxH; ++n)
            if (! oddOnly || n % 2 == 1)
                h.add (n, 1.0 / n);
    }

    double basicShape (int i, double p)
    {
        switch (i)
        {
            case 0:  return sine (p);
            case 1:  return tri (p);
            case 2:  return saw (p);
            case 3:  return square (p);
            default: return fract (p) < 0.2 ? 1.0 : -1.0;
        }
    }

    Recipe T (const char* name, const char* category, WaveFunction f)
    {
        return { juce::String (juce::CharPointer_UTF8 (name)), category, std::move (f), {}, false, {} };
    }

    Recipe S (const char* name, const char* category, SpectrumFunction f)
    {
        return { juce::String (juce::CharPointer_UTF8 (name)), category, {}, std::move (f), false, {} };
    }

    Recipe fmPair (const char* name, double carrier, double modulator, double index)
    {
        return T (name, "FM", [=] (double t, double p) { return std::sin (tau * carrier * p + index * t * std::sin (tau * modulator * p)); });
    }

    //==================================================================================================================
    // The tables. Most are the ones EZ Wavetable has; those marked "Wavefronts' own" are the ones Wavefronts had
    // that EZ Wavetable has nothing like.

    std::vector<Recipe> classic()
    {
        const auto c = "Classic";
        return {
            T ("Basic Shapes", c, [] (double t, double p)
            {
                const auto [i, f] = seg (t, 5);
                return mixd (basicShape (i, p), basicShape (i + 1, p), f);
            }),
            // Wavefronts' own: the four classic shapes, without Basic Shapes' final pulse.
            T ("Shape Morph", c, [] (double t, double p)
            {
                const auto [i, f] = seg (t, 4);
                return mixd (basicShape (i, p), basicShape (i + 1, p), f);
            }),
            S ("Sine → Saw", c, [] (double t, Harmonics& h)
            {
                const auto cut = 1.0 + t * t * 255.0;
                for (int k = 1; k <= 256; ++k)
                    if (const auto a = clamp01 (cut - k + 1.0); a > 0.0)
                        h.add (k, a / k);
            }),
            S ("Sine → Square", c, [] (double t, Harmonics& h)
            {
                const auto cut = 1.0 + t * t * 255.0;
                for (int k = 1; k <= 511; k += 2)
                    if (const auto a = clamp01 (cut - k + 1.0); a > 0.0)
                        h.add (k, a / k);
            }),
            T ("Ramp Slope", c, [] (double t, double p)
            {
                const auto w = 0.5 + 0.49 * t;
                const auto x = fract (p);
                return x < w ? 2.0 * x / w - 1.0 : 1.0 - 2.0 * (x - w) / (1.0 - w);
            }),
            T ("PWM", c, [] (double t, double p) { return fract (p) < 0.5 - 0.47 * t ? 1.0 : -1.0; }),
            T ("Saw Phase", c, [] (double t, double p) { return 0.5 * (saw (p) + saw (p + 0.5 * t)); }),
            T ("Saw Octaves", c, [] (double t, double p)
            {
                return saw (p) + smooth (t * 2.0) * 0.8 * saw (2.0 * p) + smooth (t * 2.0 - 1.0) * 0.6 * saw (4.0 * p);
            }),
            T ("Square Octaves", c, [] (double t, double p)
            {
                return square (p) + smooth (t * 2.0) * 0.8 * square (2.0 * p) + smooth (t * 2.0 - 1.0) * 0.6 * square (4.0 * p);
            }),
            T ("Trapezoid", c, [] (double t, double p) { return juce::jlimit (-1.0, 1.0, tri (p) * (1.0 + t * t * 30.0)); }),
            T ("Sharkfin", c, [] (double t, double p)
            {
                const auto k = 0.5 + 12.0 * t;
                const auto x = fract (p);
                const auto d = 1.0 - std::exp (-k);
                const auto y = x < 0.5 ? (1.0 - std::exp (-k * 2.0 * x)) / d
                                       : 1.0 - (1.0 - std::exp (-k * (2.0 * x - 1.0))) / d;
                return 2.0 * y - 1.0;
            }),
            T ("Sine Squeeze", c, [] (double t, double p)
            {
                const auto w = 1.0 - 0.9 * t;
                const auto x = fract (p);
                return x < w ? std::sin (tau * x / w) : 0.0;
            }),
            T ("Triangle Pulse", c, [] (double t, double p)
            {
                const auto w = 1.0 - 0.92 * t;
                const auto x = fract (p);
                return x < w ? 1.0 - std::abs (2.0 * x / w - 1.0) : 0.0;
            }),
            T ("Gauss Pulse", c, [] (double t, double p)
            {
                const auto w = 0.25 * std::pow (0.04, t);
                const auto d = (fract (p) - 0.5) / w;
                return std::exp (-d * d);
            }),
            T ("Rectifier", c, [] (double t, double p)
            {
                const auto s = sine (p);
                const auto [i, f] = seg (t, 3);
                const auto a = i == 0 ? s : juce::jmax (s, 0.0);
                const auto b = i == 0 ? juce::jmax (s, 0.0) : std::abs (s);
                return mixd (a, b, f);
            }),
        };
    }

    std::vector<Recipe> sync()
    {
        const auto c = "Sync";
        return {
            T ("Saw Sync", c, [] (double t, double p) { return ramp (fract (p) * (1.0 + 7.0 * t)); }),
            T ("Square Sync", c, [] (double t, double p) { return square (fract (p) * (1.0 + 7.0 * t)); }),
            T ("Sine Sync", c, [] (double t, double p) { return std::sin (tau * fract (p) * (1.0 + 7.0 * t)); }),
            T ("Tri Sync", c, [] (double t, double p) { return tri (fract (p) * (1.0 + 7.0 * t)); }),
            T ("Formant Sync", c, [] (double t, double p)
            {
                const auto x = fract (p);
                return std::sin (tau * x * (1.0 + 15.0 * t)) * (0.5 - 0.5 * std::cos (tau * x));
            }),
            T ("Reso Sync", c, [] (double t, double p)
            {
                const auto x = fract (p);
                const auto w = 1.0 - x;
                return std::sin (tau * x * (1.0 + 15.0 * t)) * w * w;
            }),
        };
    }

    std::vector<Recipe> shaper()
    {
        const auto c = "Shaper";
        return {
            T ("Sine Fold", c, [] (double t, double p) { return fold (sine (p) * (1.0 + 7.0 * t)); }),
            T ("Tri Fold", c, [] (double t, double p) { return fold (tri (p) * (1.0 + 7.0 * t)); }),
            T ("Sine Shaper", c, [] (double t, double p) { return std::sin (sine (p) * pi * (0.5 + 4.5 * t)); }),
            T ("Tanh Drive", c, [] (double t, double p) { return std::tanh (sine (p) * (1.0 + 40.0 * t * t)); }),
            T ("Asym Drive", c, [] (double t, double p) { return std::tanh ((sine (p) + 0.7 * t) * (1.0 + 12.0 * t)); }),
            // Wavefronts' own: a gentler, slightly lopsided drive into a tanh clipper.
            T ("Drive", c, [] (double t, double p)
            {
                const auto gain = 1.0 + 24.0 * t * t;
                return std::tanh (gain * (sine (p) + 0.25 * t)) / std::tanh (gain);
            }),
            T ("Chebyshev", c, [] (double t, double p)
            {
                const auto ac = std::acos (juce::jlimit (-1.0, 1.0, sine (p)));
                const auto [i, f] = seg (t, 12);
                return mixd (std::cos ((i + 1) * ac), std::cos ((i + 2) * ac), f);
            }),
            T ("Phase Dist Saw", c, [] (double t, double p)
            {
                const auto d = 0.5 - 0.48 * t;
                const auto x = fract (p);
                const auto ph = x < d ? 0.5 * x / d : 0.5 + 0.5 * (x - d) / (1.0 - d);
                return -std::cos (tau * ph);
            }),
            T ("Phase Dist Pulse", c, [] (double t, double p)
            {
                const auto d = 0.5 - 0.47 * t;
                const auto x = fract (p);
                const auto half = std::floor (x * 2.0);
                const auto x2 = fract (2.0 * x);
                const auto ph = x2 < d ? 0.5 * x2 / d : 0.5 + 0.5 * (x2 - d) / (1.0 - d);
                return -std::cos (pi * (half + ph));
            }),
            // Wavefronts' own: a decaying cosine whose resonance rises, like a phase-distortion synth's resonance.
            T ("Resonance", c, [] (double t, double p) { return (1.0 - p) * std::cos (tau * p * (1.0 + 11.0 * t)); }),
        };
    }

    std::vector<Recipe> fm()
    {
        const auto c = "FM";
        return {
            fmPair ("FM 1:1", 1, 1, 8),
            fmPair ("FM 1:2", 1, 2, 8),
            fmPair ("FM 1:3", 1, 3, 7),
            fmPair ("FM 1:4", 1, 4, 6),
            fmPair ("FM 1:5", 1, 5, 6),
            fmPair ("FM 1:7", 1, 7, 5),
            fmPair ("FM 2:1", 2, 1, 8),
            fmPair ("FM 3:1", 3, 1, 8),
            fmPair ("FM 3:2", 3, 2, 7),
            T ("FM Feedback", c, [] (double t, double p)
            {
                // Solves y = sin (theta + b y) with Newton's method.
                const auto theta = tau * p;
                const auto b = 0.97 * t;
                auto y = std::sin (theta);

                for (int i = 0; i < 8; ++i)
                {
                    const auto a = theta + b * y;
                    y -= (y - std::sin (a)) / (1.0 - b * std::cos (a));
                    y = juce::jlimit (-1.0, 1.0, y);
                }

                return y;
            }),
            T ("FM Stack", c, [] (double t, double p)
            {
                const auto theta = tau * p;
                const auto i = 3.0 * t;
                return std::sin (theta + i * std::sin (2.0 * theta + i * std::sin (3.0 * theta)));
            }),
            T ("FM Metal", c, [] (double t, double p)
            {
                const auto theta = tau * p;
                return 0.6 * std::sin (theta + 4.0 * t * std::sin (7.0 * theta)) + 0.4 * std::sin (3.0 * theta + 3.0 * t * std::sin (11.0 * theta));
            }),
            T ("Self PM", c, [] (double t, double p)
            {
                const auto theta = tau * p;
                const auto i = 2.5 * t;
                return std::sin (theta + i * std::sin (theta + i * std::sin (theta)));
            }),
            T ("Ring Mod", c, [] (double t, double p)
            {
                const auto theta = tau * p;
                const auto [i, f] = seg (t, 9);
                const auto a = i == 0 ? 1.0 : std::sin ((i + 1) * theta);
                const auto b = std::sin ((i + 2) * theta);
                return std::sin (theta) * mixd (a, b, f);
            }),
        };
    }

    std::vector<Recipe> additive()
    {
        const auto c = "Additive";
        return {
            S ("Harmonic Sweep", c, [] (double t, Harmonics& h)
            {
                h.add (1, 0.5);
                const auto centre = 1.0 + 31.0 * t;
                for (int k = 1; k <= 48; ++k)
                {
                    const auto d = (k - centre) / 1.2;
                    h.add (k, std::exp (-d * d));
                }
            }),
            S ("Additive Build", c, [] (double t, Harmonics& h)
            {
                const auto n = 1.0 + 63.0 * t;
                for (int k = 1; k <= 64; ++k)
                    if (const auto a = clamp01 (n - k + 1.0); a > 0.0)
                        h.add (k, a / std::sqrt ((double) k));
            }),
            S ("Buzz", c, [] (double t, Harmonics& h)
            {
                const auto n = 1.0 + 127.0 * t * t;
                for (int k = 1; k <= 128; ++k)
                    if (const auto a = clamp01 (n - k + 1.0); a > 0.0)
                        h.add (k, a, pi / 2.0);
            }),
            S ("Hollow → Full", c, [] (double t, Harmonics& h)
            {
                for (int k = 1; k <= 256; ++k)
                    h.add (k, (k % 2 == 1 ? 1.0 : t) / k);
            }),
            S ("Odd → Even", c, [] (double t, Harmonics& h)
            {
                for (int k = 1; k <= 256; ++k)
                    h.add (k, (k == 1 ? 1.0 : (k % 2 == 1 ? 1.0 - t : t)) / k);
            }),
            S ("Octave Partials", c, [] (double t, Harmonics& h)
            {
                for (int j = 0; j < 8; ++j)
                    h.add (1 << j, clamp01 (t * 7.0 - j + 1.0) * std::pow (0.8, (double) j));
            }),
            S ("Fifth Partials", c, [] (double t, Harmonics& h)
            {
                constexpr int partials[] { 1, 3, 2, 9, 6, 4, 27, 18, 12, 81 };
                for (int j = 0; j < 10; ++j)
                    h.add (partials[j], clamp01 (t * 9.0 - j + 1.0) * std::pow (0.85, (double) j));
            }),
            S ("Organ Drawbars", c, [] (double t, Harmonics& h)
            {
                constexpr int bars[] { 1, 3, 2, 4, 6, 8, 10, 12, 16 };
                constexpr double registrations[5][9] { { 8, 8, 8, 0, 0, 0, 0, 0, 0 },
                                                       { 8, 6, 8, 8, 0, 0, 0, 0, 4 },
                                                       { 0, 0, 8, 8, 8, 8, 0, 0, 0 },
                                                       { 8, 8, 8, 8, 8, 8, 8, 8, 8 },
                                                       { 0, 0, 8, 0, 0, 0, 8, 8, 8 } };
                const auto [i, f] = seg (t, 5);
                for (int b = 0; b < 9; ++b)
                    h.add (bars[b], mixd (registrations[i][b], registrations[i + 1][b], f) / 8.0);
                h.add (1, 0.05);
            }),
            // Wavefronts' own: drawbars pulled out one at a time.
            S ("Organ Build", c, [] (double t, Harmonics& h)
            {
                constexpr int bars[] { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                for (int i = 0; i < 9; ++i)
                    h.add (bars[i], i == 0 ? 1.0 : clamp01 (t * 8.0 - (i - 1)) * (1.0 - 0.05 * i));
            }),
            S ("Primes", c, [] (double t, Harmonics& h)
            {
                constexpr int primes[] { 2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61 };
                h.add (1, 1.0);
                const auto cut = 2.0 + 60.0 * t;
                for (auto p : primes)
                    if (const auto a = clamp01 ((cut - p) / 4.0 + 1.0); a > 0.0)
                        h.add (p, a / std::sqrt ((double) p));
            }),
            S ("Spectral Tilt", c, [] (double t, Harmonics& h)
            {
                const auto k = 3.0 - 2.7 * t;
                for (int n = 1; n <= 200; ++n)
                    h.add (n, std::pow ((double) n, -k));
            }),
            S ("Comb Sweep", c, [] (double t, Harmonics& h)
            {
                const auto period = 2.0 + 22.0 * t;
                for (int n = 1; n <= 256; ++n)
                    h.add (n, (0.5 + 0.5 * std::cos (tau * (n - 1) / period)) / n);
            }),
            S ("Spectral Clouds", c, [] (double t, Harmonics& h)
            {
                const auto [i, f] = seg (t, 8);
                h.add (1, 0.5);
                for (int n = 1; n <= 48; ++n)
                {
                    const auto a = hash01 (n, i + 100), b = hash01 (n, i + 101);
                    h.add (n, mixd (a * a * a, b * b * b, f) / std::sqrt ((double) n), tau * hash01 (n, 7));
                }
            }),
            // Wavefronts' own: a slow drift between five random spectra.
            S ("Spectral Drift", c, [] (double t, Harmonics& h)
            {
                const auto [i, f] = seg (t, 5);
                const auto mix = smooth (f);
                h.add (1, 1.0);
                for (int n = 2; n <= 64; ++n)
                {
                    const auto a = hash01 (n, i + 800), b = hash01 (n, i + 801);
                    h.add (n, mixd (a * a * a, b * b * b, mix) / std::sqrt ((double) n));
                }
            }),
            S ("Glass", c, [] (double t, Harmonics& h)
            {
                const auto [i, f] = seg (t, 6);
                h.add (1, 1.0);
                for (int n = 2; n <= 96; ++n)
                {
                    const auto a = hash01 (n, i + 200) > 0.85 ? 1.0 : 0.0;
                    const auto b = hash01 (n, i + 201) > 0.85 ? 1.0 : 0.0;
                    if (const auto x = mixd (a, b, f); x > 0.0)
                        h.add (n, x * std::pow ((double) n, -0.4));
                }
            }),
            S ("Phase Scramble", c, [] (double t, Harmonics& h)
            {
                for (int n = 1; n <= 256; ++n)
                    h.add (n, 1.0 / n, t * tau * hash01 (n, 300));
            }),
            S ("Bell Tones", c, [] (double t, Harmonics& h)
            {
                constexpr int partials[] { 1, 4, 7, 10, 13, 18, 23, 29 };
                constexpr double amplitudes[] { 1, 0.6, 0.5, 0.45, 0.3, 0.25, 0.2, 0.15 };
                for (int j = 0; j < 8; ++j)
                    h.add (partials[j], amplitudes[j] * (j == 0 ? 1.0 : std::pow (t, j * 0.5)));
            }),
            S ("Plucked String", c, [] (double t, Harmonics& h)
            {
                const auto dull = (1.0 - t) * (1.0 - t);
                for (int n = 1; n <= 128; ++n)
                    h.add (n, std::sin (pi * n * 0.18) / n * std::exp (-0.5 * n * dull));
            }),
        };
    }

    std::vector<Recipe> filtered()
    {
        const auto c = "Filtered";
        return {
            S ("Resonant Saw", c, [] (double t, Harmonics& h)
            {
                sawSpectrum (h, 512);
                applyFilter (h, 512, 1.5 + 70.0 * t * t, 8.0, Filter::lowPass);
            }),
            S ("Resonant Square", c, [] (double t, Harmonics& h)
            {
                sawSpectrum (h, 511, true);
                applyFilter (h, 511, 1.5 + 70.0 * t * t, 8.0, Filter::lowPass);
            }),
            S ("Acid Saw", c, [] (double t, Harmonics& h)
            {
                sawSpectrum (h, 512);
                applyFilter (h, 512, 1.2 + 40.0 * t * t, 18.0, Filter::lowPass);
            }),
            S ("Thin Saw", c, [] (double t, Harmonics& h)
            {
                sawSpectrum (h, 512);
                applyFilter (h, 512, 1.0 + 47.0 * t, 1.5, Filter::highPass);
            }),
            S ("Wah", c, [] (double t, Harmonics& h)
            {
                sawSpectrum (h, 256);
                applyFilter (h, 256, 1.5 + 40.0 * t * t, 4.0, Filter::bandPass, 0.12);
            }),
            S ("Phaser", c, [] (double t, Harmonics& h)
            {
                for (int n = 1; n <= 256; ++n)
                {
                    const auto cs = std::cos (pi * (std::log2 ((double) n) * 1.3 + t));
                    h.add (n, (0.12 + 0.88 * cs * cs) / n);
                }
            }),
            S ("Dual Peak", c, [] (double t, Harmonics& h)
            {
                const auto c1 = 1.0 + 4.0 * t, c2 = 5.0 - 4.0 * t;
                h.add (1, 0.3);
                for (int n = 1; n <= 128; ++n)
                {
                    const auto l = std::log2 ((double) n);
                    const auto d1 = (l - c1) / 0.35, d2 = (l - c2) / 0.35;
                    h.add (n, (0.08 + std::exp (-d1 * d1) + std::exp (-d2 * d2)) / std::sqrt ((double) n));
                }
            }),
        };
    }

    std::vector<Recipe> vocal()
    {
        const auto c = "Vocal";
        return {
            S ("Vowels A-E-I-O-U", c, [] (double t, Harmonics& h)
            {
                const auto [i, f] = seg (t, 5);
                addFormants (h, 110.0, mixFormants (vowelFormants[i], vowelFormants[i + 1], f), 0.5);
            }),
            S ("Choir U-O-A-E-I", c, [] (double t, Harmonics& h)
            {
                constexpr int order[] { 4, 3, 0, 1, 2 };
                const auto [i, f] = seg (t, 5);
                addFormants (h, 220.0, mixFormants (vowelFormants[order[i]], vowelFormants[order[i + 1]], f), 0.8);
            }),
            S ("Formant Sweep", c, [] (double t, Harmonics& h)
            {
                const auto centre = 250.0 * std::pow (14.0, t);
                const auto bandwidth = 80.0 + 0.05 * centre;
                for (int n = 1; n <= 45; ++n)
                {
                    const auto d = (n * 110.0 - centre) / bandwidth;
                    h.add (n, (0.03 + 1.0 / (1.0 + d * d)) / std::sqrt ((double) n));
                }
            }),
            S ("Throat", c, [] (double t, Harmonics& h)
            {
                const auto [i, f] = seg (t, 7);
                const auto key = [] (int k) -> Formants
                {
                    return { 300.0 + 550.0 * hash01 (k, 500), 900.0 + 1500.0 * hash01 (k, 501), 2600.0 + 500.0 * hash01 (k, 502) };
                };
                addFormants (h, 82.0, mixFormants (key (i), key (i + 1), f), 0.6);
            }),
        };
    }

    std::vector<Recipe> digital()
    {
        const auto c = "Digital";
        return {
            T ("Bitcrush", c, [] (double t, double p)
            {
                const auto levels = 1.5 + std::pow (1.0 - t, 3.0) * 62.0;
                return std::round (sine (p) * levels) / levels;
            }),
            T ("Downsample", c, [] (double t, double p)
            {
                const auto steps = std::floor (3.0 + (1.0 - t) * (1.0 - t) * 61.0);
                return sine (std::floor (fract (p) * steps) / steps);
            }),
            // Wavefronts' own: fewer samples and fewer levels together.
            T ("Digital Steps", c, [] (double t, double p)
            {
                const auto samples = mixd (64.0, 4.0, t);
                const auto levels = mixd (16.0, 1.0, t);
                return std::round (sine (std::floor (p * samples) / samples) * levels) / levels;
            }),
            T ("Stepped Saw", c, [] (double t, double p)
            {
                const auto n = std::floor (2.0 + (1.0 - t) * 14.0);
                return std::floor (fract (p) * n) / (n - 1.0) * 2.0 - 1.0;
            }),
            T ("Chirp", c, [] (double t, double p)
            {
                const auto x = fract (p);
                return std::sin (tau * (x + 6.0 * t * x * x));
            }),
            T ("Fractal", c, [] (double t, double p)
            {
                const auto a = 0.2 + 0.7 * t;
                auto sum = 0.0, gain = 1.0, frequency = 1.0;
                for (int i = 0; i < 6; ++i)
                {
                    sum += gain * std::sin (tau * frequency * p);
                    gain *= a;
                    frequency *= 3.0;
                }
                return sum;
            }),
            S ("Noise Cycles", c, [] (double t, Harmonics& h)
            {
                const auto [i, f] = seg (t, 6);
                for (int n = 1; n <= 24; ++n)
                {
                    const auto w = std::pow ((double) n, -0.7);
                    h.add (n, (1.0 - f) * hash01 (n, i + 600) * w, tau * hash01 (n, i + 700));
                    h.add (n, f * hash01 (n, i + 601) * w, tau * hash01 (n, i + 701));
                }
            }),
            T ("Pixel", c, [] (double t, double p)
            {
                const auto [i, f] = seg (t, 8);
                const auto s = (int) (fract (p) * 16.0);
                return mixd (hash01 (s, i + 400), hash01 (s, i + 401), f) * 2.0 - 1.0;
            }),
            T ("XOR", c, [] (double t, double p)
            {
                const auto n = (int) (fract (p) * 256.0) & 255;
                const auto m = (int) (t * 255.0) & 255;
                return (n ^ m) / 127.5 - 1.0;
            }),
        };
    }

    // The custom slots' recipes stand in for them in the list; each is made from its curves instead.
    std::vector<Recipe> custom()
    {
        std::vector<Recipe> list;
        for (int i = 0; i < numCustom; ++i)
            list.push_back ({ "Custom " + juce::String (i + 1), "Custom", {}, {}, false, {} });
        return list;
    }

    // The sample slots' recipes stand in for them too; each is made from its cycles.
    std::vector<Recipe> sampledSlots()
    {
        std::vector<Recipe> list;
        for (int i = 0; i < numSampled; ++i)
            list.push_back ({ "Sample " + juce::String (i + 1), "Sample", {}, {}, false, {} });
        return list;
    }

    std::vector<Recipe> builtIn()
    {
        std::vector<Recipe> all;
        for (auto&& group : { classic(), sync(), shaper(), fm(), additive(), filtered(), vocal(), digital() })
            all.insert (all.end(), group.begin(), group.end());
        return all;
    }

    const std::vector<Recipe>& recipes()
    {
        static const auto list = []
        {
            auto all = builtIn();
            for (auto&& recipe : custom())
                all.push_back (recipe);
            for (auto&& recipe : sampledSlots())
                all.push_back (recipe);
            return all;
        }();

        return list;
    }

    int numBuiltIn()
    {
        static const auto count = (int) builtIn().size();
        return count;
    }

    //==================================================================================================================
    // The custom tables' curves, and the file they're kept in.

    struct CustomStore
    {
        std::mutex lock;
        juce::File file = defaultFile();

        static juce::File defaultFile()
        {
            // On a Mac, in Application Support, alongside the standalone app's settings.
            auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
           #if JUCE_MAC
            folder = folder.getChildFile ("Application Support");
           #endif
            return folder.getChildFile ("Wavefronts").getChildFile ("CustomTables.xml");
        }
        bool loaded = false;
        std::array<std::vector<Curve>, numCustom> curves;
        std::atomic<int> version { 0 };

        void loadIfNeeded()
        {
            if (std::exchange (loaded, true))
                return;

            if (const auto xml = juce::parseXML (file))
            {
                for (const auto* table : xml->getChildWithTagNameIterator ("Table"))
                {
                    const auto slot = table->getIntAttribute ("slot", -1);
                    juce::MemoryBlock data;

                    if (! juce::isPositiveAndBelow (slot, numCustom) || ! data.fromBase64Encoding (table->getAllSubText().trim()))
                        continue;

                    const auto count = (int) (data.getSize() / sizeof (Curve));
                    if (count < fewestCurves || count > mostCurves)
                        continue;

                    auto& list = curves[(size_t) slot];
                    list.resize ((size_t) count);
                    std::memcpy (list.data(), data.getData(), (size_t) count * sizeof (Curve));

                    for (auto& curve : list)
                        for (auto& value : curve)
                            value = std::isfinite (value) ? juce::jlimit (-1.0f, 1.0f, value) : 0.0f;
                }
            }
        }

        void save() const
        {
            juce::XmlElement xml ("CustomTables");

            for (int slot = 0; slot < numCustom; ++slot)
            {
                const auto& list = curves[(size_t) slot];
                if (list.empty())
                    continue;

                auto* table = xml.createNewChildElement ("Table");
                table->setAttribute ("slot", slot);
                table->setAttribute ("curves", (int) list.size());
                table->addTextElement (juce::MemoryBlock (list.data(), list.size() * sizeof (Curve)).toBase64Encoding());
            }

            file.getParentDirectory().createDirectory();
            xml.writeTo (file);
        }
    };

    CustomStore& customStore()
    {
        static CustomStore store;
        return store;
    }

    std::vector<Curve> storedCurves (int slot)
    {
        auto& store = customStore();
        const std::lock_guard guard (store.lock);
        store.loadIfNeeded();
        return store.curves[(size_t) slot];
    }

    //==================================================================================================================
    // The tables made from samples, and the file they're kept in. Each cycle is kept as 16-bit numbers, which is
    // plenty for a cycle peaking at 1, and keeps a table of 128 cycles to a quarter of a megabyte.

    juce::String cyclesToText (const std::vector<Cycle>& cycles)
    {
        std::vector<juce::int16> packed (cycles.size() * (size_t) cycleSize);

        for (size_t c = 0; c < cycles.size(); ++c)
            for (int i = 0; i < cycleSize; ++i)
                packed[c * (size_t) cycleSize + (size_t) i] = (juce::int16) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, cycles[c][(size_t) i]) * 32767.0f);

        return juce::MemoryBlock (packed.data(), packed.size() * sizeof (juce::int16)).toBase64Encoding();
    }

    std::vector<Cycle> cyclesFromText (const juce::String& text)
    {
        juce::MemoryBlock data;
        constexpr auto cycleBytes = (size_t) cycleSize * sizeof (juce::int16);

        if (! data.fromBase64Encoding (text) || data.getSize() % cycleBytes != 0)
            return {};

        const auto count = data.getSize() / cycleBytes;
        if (count < 1 || count > (size_t) mostCycles)
            return {};

        std::vector<Cycle> cycles (count);
        const auto* packed = static_cast<const juce::int16*> (data.getData());

        for (size_t c = 0; c < count; ++c)
            for (int i = 0; i < cycleSize; ++i)
                cycles[c][(size_t) i] = (float) packed[c * (size_t) cycleSize + (size_t) i] / 32767.0f;

        return cycles;
    }

    struct SampledStore
    {
        std::mutex lock;
        juce::File file = CustomStore::defaultFile().getSiblingFile ("SampleTables.xml");
        bool loaded = false;
        std::array<Sampled, numSampled> tables;

        void loadIfNeeded()
        {
            if (std::exchange (loaded, true))
                return;

            if (const auto xml = juce::parseXML (file))
            {
                for (const auto* table : xml->getChildWithTagNameIterator ("Table"))
                {
                    const auto slot = table->getIntAttribute ("slot", -1);
                    if (juce::isPositiveAndBelow (slot, numSampled))
                        tables[(size_t) slot] = sampledFromXml (*table);
                }
            }
        }

        void save() const
        {
            juce::XmlElement xml ("SampleTables");

            for (int slot = 0; slot < numSampled; ++slot)
            {
                if (tables[(size_t) slot].cycles.empty())
                    continue;

                auto table = sampledToXml (tables[(size_t) slot], "Table");
                table->setAttribute ("slot", slot);
                xml.addChildElement (table.release());
            }

            file.getParentDirectory().createDirectory();
            xml.writeTo (file);
        }
    };

    SampledStore& sampledStore()
    {
        static SampledStore store;
        return store;
    }

    Sampled storedSampled (int slot)
    {
        auto& store = sampledStore();
        const std::lock_guard guard (store.lock);
        store.loadIfNeeded();
        return store.tables[(size_t) slot];
    }

    /** The recipe for a table made from a sample: its cycles' harmonics, crossfading from one cycle to the next
        through the table. One resynthesised keeps each cycle's own height, and how the sample played. With no cycles,
        it's silent. */
    Recipe recipeFor (const Sampled& sampled, Recipe recipe)
    {
        const auto resynthesised = sampled.isResynthesised();
        recipe.keepsLevels = resynthesised;
        recipe.replay = resynthesised ? sampled.replay : nullptr;

        // Each cycle's harmonics, found once: as tall as the cycle, where heights are kept.
        auto spectra = std::make_shared<std::vector<std::vector<std::complex<double>>>>();
        {
            juce::dsp::FFT fft (juce::roundToInt (std::log2 (cycleSize)));
            std::vector<juce::dsp::Complex<float>> in ((size_t) cycleSize), out ((size_t) cycleSize);

            for (size_t c = 0; c < sampled.cycles.size(); ++c)
            {
                const auto& cycle = sampled.cycles[c];
                const auto height = resynthesised ? (double) juce::jlimit (0.0f, 1.0f, sampled.gains[c]) / cycleSize : 1.0;

                for (int n = 0; n < cycleSize; ++n)
                    in[(size_t) n] = { cycle[(size_t) n], 0.0f };

                fft.perform (in.data(), out.data(), false);
                auto& spectrum = spectra->emplace_back ((size_t) (cycleSize / 2));

                for (int k = 1; k < cycleSize / 2; ++k)
                    spectrum[(size_t) k] = std::complex<double> (out[(size_t) k].real(), out[(size_t) k].imag()) * height;

                // One resynthesised keeps the middle its wave sits about, too.
                if (resynthesised)
                    spectrum[0] = (double) out[0].real() * height;
            }
        }

        recipe.spectrum = [spectra] (double t, Harmonics& h)
        {
            if (spectra->empty())
                return;

            if (spectra->size() == 1)
            {
                std::copy (spectra->front().begin(), spectra->front().end(), h.c.begin());
                return;
            }

            const auto place = clamp01 (t) * (double) (spectra->size() - 1);
            const auto k = juce::jmin ((int) place, (int) spectra->size() - 2);
            const auto between = place - k;
            const auto& a = (*spectra)[(size_t) k];
            const auto& b = (*spectra)[(size_t) k + 1];

            for (size_t i = 0; i < a.size(); ++i)
                h.c[i] = a[i] * (1.0 - between) + b[i] * between;
        };

        return recipe;
    }

    Recipe sampledRecipe (int index)
    {
        return recipeFor (storedSampled (index - numBuiltIn() - numCustom), recipes()[(size_t) index]);
    }

    /** The recipe for a custom table: its curves, each read smoothly between its points, crossfading from one to
        the next through the table. Undrawn, it's silent. */
    Recipe customRecipe (int index)
    {
        auto drawn = storedCurves (index - numBuiltIn());
        auto recipe = recipes()[(size_t) index];

        recipe.wave = [curves = std::move (drawn)] (double t, double p)
        {
            if (curves.empty())
                return 0.0;

            const auto read = [p] (const Curve& curve)
            {
                const auto place = fract (p) * curvePoints;
                const auto i = juce::jmin ((int) place, curvePoints - 1);
                const auto between = place - i;
                return mixd (curve[(size_t) i], curve[(size_t) ((i + 1) % curvePoints)], between);
            };

            const auto place = clamp01 (t) * (double) (curves.size() - 1);
            const auto k = juce::jmin ((int) place, (int) curves.size() - 2);
            return mixd (read (curves[(size_t) k]), read (curves[(size_t) k + 1]), place - k);
        };

        return recipe;
    }

    const Recipe& recipeAt (int index, Recipe& customHolder)
    {
        if (index >= numBuiltIn() + numCustom)
            return customHolder = sampledRecipe (index);

        if (index >= numBuiltIn())
            return customHolder = customRecipe (index);

        return recipes()[(size_t) index];
    }

    //==================================================================================================================
    // Making frames.

    /** An inverse transform for one cycle length, scaled so that a coefficient of 1 at a harmonic and its mirror makes
        a sine of height 2, whatever the length, so every band limit comes out at the same level. */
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

    /** One worker's transforms, made as it needs them. */
    struct Scratch
    {
        juce::dsp::FFT& forward (int order)
        {
            auto& fft = forwards[order];
            if (fft == nullptr)
                fft = std::make_unique<juce::dsp::FFT> (order);
            return *fft;
        }

        Inverse& inverse (int size)
        {
            auto& transform = inverses[size];
            if (transform == nullptr)
                transform = std::make_unique<Inverse> (size);
            return *transform;
        }

        std::map<int, std::unique_ptr<juce::dsp::FFT>> forwards;
        std::map<int, std::unique_ptr<Inverse>> inverses;
    };

    /** Runs work (index, scratch) for every index from 0 to count - 1, spread across the processor's cores. */
    void parallelFor (int count, const std::function<void (int, Scratch&)>& work)
    {
        std::atomic<int> next { 0 };
        const auto numThreads = (int) juce::jlimit (1u, 16u, std::thread::hardware_concurrency());
        std::vector<std::thread> threads;

        for (int i = 0; i < numThreads; ++i)
            threads.emplace_back ([&]
            {
                Scratch scratch;
                for (int index = next++; index < count; index = next++)
                    work (index, scratch);
            });

        for (auto& thread : threads)
            thread.join();
    }

    /** A frame's harmonics at morph position t. A waveform is sampled at 2^order points a cycle to find them. */
    Harmonics harmonicsOf (const Recipe& recipe, double t, int order, Scratch& scratch)
    {
        Harmonics h;

        if (recipe.spectrum)
        {
            recipe.spectrum (t, h);
        }
        else
        {
            const auto size = 1 << order;
            std::vector<juce::dsp::Complex<float>> in ((size_t) size), out ((size_t) size);

            for (int n = 0; n < size; ++n)
            {
                const auto value = recipe.wave (t, (double) n / size);
                in[(size_t) n] = { std::isfinite (value) ? (float) value : 0.0f, 0.0f };
            }

            scratch.forward (order).perform (in.data(), out.data(), false);

            for (int k = 1; k < juce::jmin (maxHarmonics, size / 2); ++k)
                h.c[(size_t) k] = { out[(size_t) k].real(), out[(size_t) k].imag() };
        }

        for (auto& value : h.c)
            if (! std::isfinite (value.real()) || ! std::isfinite (value.imag()))
                value = {};

        return h;
    }

    /** Makes one cycle of size samples from the harmonics up to limit. Only a table resynthesised from a sample has a
        middle its wave sits about that isn't zero (harmonic 0): whatever of the sample is slower than its cycles. */
    void synthesise (const Harmonics& h, int size, int limit, Scratch& scratch, float* out, bool offCentre = false)
    {
        auto& inverse = scratch.inverse (size);
        limit = juce::jmin (limit, size / 2 - 1, maxHarmonics - 1);
        std::fill (inverse.bins.begin(), inverse.bins.end(), juce::dsp::Complex<float>());

        if (offCentre)
            inverse.bins[0] = { (float) h.c[0].real(), 0.0f };

        for (int k = 1; k <= limit; ++k)
        {
            const auto value = h.c[(size_t) k];
            inverse.bins[(size_t) k] = { (float) value.real(), (float) value.imag() };
            inverse.bins[(size_t) (size - k)] = { (float) value.real(), (float) -value.imag() };
        }

        inverse.fft.perform (inverse.bins.data(), inverse.cycle.data(), true);

        for (int n = 0; n < size; ++n)
            out[n] = inverse.cycle[(size_t) n].real() * inverse.scale;
    }

    float peakOf (const float* samples, int size)
    {
        const auto range = juce::FloatVectorOperations::findMinAndMax (samples, size);
        return juce::jmax (range.getEnd(), -range.getStart());
    }

    std::unique_ptr<Table> make (const Recipe& recipe)
    {
        auto table = std::make_unique<Table>();
        table->samples.resize ((size_t) numFrames * frameStride);
        table->display.resize ((size_t) numFrames * displayPoints);
        table->replay = recipe.replay;

        if (recipe.keepsLevels)
            table->highest.assign ((size_t) numFrames, 0);

        parallelFor (numFrames, [&] (int f, Scratch& scratch)
        {
            const auto h = harmonicsOf (recipe, (double) f / (numFrames - 1), 13, scratch);
            float gain = 1.0f;

            // The highest harmonic that counts for anything, for a table that's read by what its frames hold.
            if (recipe.keepsLevels)
            {
                auto highest = 0;
                for (int k = 1; k < maxHarmonics; ++k)
                    if (std::norm (h.c[(size_t) k]) > 1.0e-11)
                        highest = k;

                table->highest[(size_t) f] = (juce::uint16) highest;
            }

            for (int level = 0; level < numLevels; ++level)
            {
                const auto size = levelSize (level);
                auto* samples = const_cast<float*> (table->frame (level, f));

                // A resynthesised table is read along a curve (see readFine), which doesn't pass through the
                // points it's drawn from: at each, it gives a sixth of the one before, two thirds of that one and
                // a sixth of the next. So each harmonic's raised by what that takes from it, and the curve then
                // passes through the waveform at every point. Its band limits hold fewer harmonics for their size
                // (see heldAt), so the curve has enough samples to go by between the points too.
                if (recipe.keepsLevels)
                {
                    const auto limit = level == 0 ? (int) table->highest[(size_t) f] : juce::jmin ((int) table->highest[(size_t) f], heldAt (level));
                    auto fine = Harmonics();
                    fine.c[0] = h.c[0];

                    for (int k = 1; k <= limit; ++k)
                        fine.c[(size_t) k] = h.c[(size_t) k] * 3.0 / (2.0 + std::cos (juce::MathConstants<double>::twoPi * k / size));

                    synthesise (fine, size, limit, scratch, samples, true);
                    samples[size] = samples[0];
                    continue;
                }

                synthesise (h, size, maxHarmonics >> level, scratch, samples);

                // Every frame peaks at 1 in its brightest version, so the table keeps a steady level as it morphs.
                // (A table resynthesised from a sample keeps each frame's own height: its sound depends on them.)
                if (level == 0 && ! recipe.keepsLevels)
                {
                    const auto peak = peakOf (samples, size);
                    gain = peak > 1.0e-9f ? 1.0f / peak : 0.0f;
                }

                juce::FloatVectorOperations::multiply (samples, gain, size);
                samples[size] = samples[0];

                if (level == 2)
                    for (int i = 0; i < displayPoints; ++i)
                        table->display[(size_t) (f * displayPoints + i)] = samples[i * size / displayPoints];
            }

            // A resynthesised table's picture is of its waveform as it sounds, not as it's kept for reading.
            if (recipe.keepsLevels)
            {
                constexpr int size = 512;
                std::array<float, size> shown;
                synthesise (h, size, 128, scratch, shown.data(), true);

                for (int i = 0; i < displayPoints; ++i)
                    table->display[(size_t) (f * displayPoints + i)] = shown[(size_t) (i * size / displayPoints)];
            }
        });

        return table;
    }

    //==================================================================================================================
    // The tables made so far, and the previews.

    struct Slot
    {
        std::mutex lock;
        std::vector<std::unique_ptr<Table>> owned;      // a custom table drawn again keeps its old one, as a note may be playing it
        std::atomic<const Table*> table { nullptr };
    };

    std::vector<std::unique_ptr<Slot>>& slots()
    {
        static auto list = []
        {
            std::vector<std::unique_ptr<Slot>> result;
            for (size_t i = 0; i < recipes().size(); ++i)
                result.push_back (std::make_unique<Slot>());
            return result;
        }();

        return list;
    }

    void makePreviewFrame (const Recipe& recipe, int f, Scratch& scratch, float* out)
    {
        // Rough and quick: sampled coarsely, and kept to the first 127 harmonics.
        const auto h = harmonicsOf (recipe, (double) f / (previewFrames - 1), 10, scratch);
        synthesise (h, displayPoints, 127, scratch, out);

        if (const auto peak = peakOf (out, displayPoints); peak > 1.0e-9f)
            juce::FloatVectorOperations::multiply (out, 1.0f / peak, displayPoints);
    }

    const std::vector<float>& previews()
    {
        static std::vector<float> data;
        static std::once_flag once;

        std::call_once (once, []
        {
            const auto& list = recipes();
            data.resize (list.size() * previewFrames * displayPoints);

            std::vector<Recipe> custom;
            for (int i = numBuiltIn(); i < (int) list.size(); ++i)
                custom.push_back (i < numBuiltIn() + numCustom ? customRecipe (i) : sampledRecipe (i));

            // Rough and quick: sampled coarsely, and kept to the first 127 harmonics.
            parallelFor ((int) list.size() * previewFrames, [&] (int job, Scratch& scratch)
            {
                const auto table = job / previewFrames;
                const auto& recipe = table < numBuiltIn() ? list[(size_t) table] : custom[(size_t) (table - numBuiltIn())];
                makePreviewFrame (recipe, job % previewFrames, scratch, data.data() + (size_t) job * displayPoints);
            });
        });

        return data;
    }

    int clampIndex (int index)    { return juce::jlimit (0, (int) recipes().size() - 1, index); }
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

int numTables()                                 { return (int) recipes().size(); }
int indexOf (const juce::String& name)          { return juce::jmax (0, names().indexOf (name)); }

const juce::StringArray& categories()
{
    static const auto list = []
    {
        juce::StringArray result;
        for (const auto& recipe : recipes())
            result.addIfNotAlreadyThere (recipe.category);
        return result;
    }();

    return list;
}

int categoryOf (int table)                      { return categories().indexOf (recipes()[(size_t) clampIndex (table)].category); }

juce::Array<int> tablesIn (int category)
{
    juce::Array<int> result;
    for (int i = 0; i < numTables(); ++i)
        if (categoryOf (i) == category && (! isCustom (i) || isDrawn (i)) && (! isSampled (i) || isLoaded (i)))
            result.add (i);
    return result;
}

const Table& get (int index)
{
    index = clampIndex (index);
    auto& slot = *slots()[(size_t) index];

    if (const auto* table = slot.table.load (std::memory_order_acquire))
        return *table;

    const std::lock_guard guard (slot.lock);

    if (slot.owned.empty())
    {
        Recipe holder;
        slot.owned.push_back (make (recipeAt (index, holder)));
        slot.table.store (slot.owned.back().get(), std::memory_order_release);
    }

    return *slot.table.load (std::memory_order_acquire);
}

const Table* tryGet (int index) noexcept
{
    return slots()[(size_t) clampIndex (index)]->table.load (std::memory_order_acquire);
}

Frames preview (int index)
{
    return { previews().data() + (size_t) clampIndex (index) * previewFrames * displayPoints, previewFrames };
}

int firstCustom()                               { return numBuiltIn(); }
bool isCustom (int index)                       { return index >= numBuiltIn() && index < numBuiltIn() + numCustom; }
bool isDrawn (int index)                        { return isCustom (index) && ! storedCurves (index - numBuiltIn()).empty(); }
std::vector<Curve> curvesOf (int index)         { return isCustom (index) ? storedCurves (index - numBuiltIn()) : std::vector<Curve>(); }
int customVersion()                             { return customStore().version.load(); }

void useCustomFile (const juce::File& file)
{
    auto& store = customStore();
    const std::lock_guard guard (store.lock);
    store.file = file;
    store.loaded = false;
    for (auto& list : store.curves)
        list.clear();
}

namespace
{
    /** Makes a drawn or sampled slot's table and preview again, after it's changed. The table it had stays alive, as
        a note may still be playing it. */
    void remake (const Recipe& recipe, int index)
    {
        // Its table, made now, takes the place of the one it had.
        auto table = make (recipe);
        auto& slot = *slots()[(size_t) index];
        {
            const std::lock_guard guard (slot.lock);
            slot.owned.push_back (std::move (table));
            slot.table.store (slot.owned.back().get(), std::memory_order_release);
        }

        // And its preview.
        auto& data = const_cast<std::vector<float>&> (previews());
        parallelFor (previewFrames, [&] (int f, Scratch& scratch)
        {
            makePreviewFrame (recipe, f, scratch, data.data() + ((size_t) index * previewFrames + (size_t) f) * displayPoints);
        });

        ++customStore().version;
    }

    /** Keeps a custom slot's curves (none to delete it), saves them, and makes its table and preview again. The
        table it had stays alive, as a note may still be playing it. */
    void storeCustom (int index, const std::vector<Curve>& curves)
    {
        {
            auto& store = customStore();
            const std::lock_guard guard (store.lock);
            store.loadIfNeeded();
            store.curves[(size_t) (index - numBuiltIn())] = curves;
            store.save();
        }

        remake (customRecipe (index), index);
    }

    bool isValid (const std::vector<Curve>& curves)
    {
        return curves.size() >= (size_t) fewestCurves && curves.size() <= (size_t) mostCurves;
    }
}

int addCustom (const std::vector<Curve>& curves)
{
    if (! isValid (curves))
        return -1;

    for (int index = firstCustom(); index < firstCustom() + numCustom; ++index)
    {
        if (! isDrawn (index))
        {
            storeCustom (index, curves);
            return index;
        }
    }

    return -1;
}

bool replaceCustom (int index, const std::vector<Curve>& curves)
{
    if (! isDrawn (index) || ! isValid (curves))
        return false;

    storeCustom (index, curves);
    return true;
}

void deleteCustom (int index)
{
    if (isDrawn (index))
        storeCustom (index, {});
}

int restoreCustom (int savedIndex, const std::vector<Curve>& curves)
{
    if (! isValid (curves))
        return -1;

    if (isCustom (savedIndex) && curvesOf (savedIndex) == curves)
        return savedIndex;

    for (int index = firstCustom(); index < firstCustom() + numCustom; ++index)
        if (curvesOf (index) == curves)
            return index;

    if (isCustom (savedIndex) && ! isDrawn (savedIndex))
    {
        storeCustom (savedIndex, curves);
        return savedIndex;
    }

    return addCustom (curves);
}

juce::String curvesToText (const std::vector<Curve>& curves)
{
    return juce::MemoryBlock (curves.data(), curves.size() * sizeof (Curve)).toBase64Encoding();
}

std::vector<Curve> curvesFromText (const juce::String& text)
{
    juce::MemoryBlock data;
    if (! data.fromBase64Encoding (text) || data.getSize() % sizeof (Curve) != 0)
        return {};

    std::vector<Curve> curves (data.getSize() / sizeof (Curve));
    std::memcpy (curves.data(), data.getData(), data.getSize());

    for (auto& curve : curves)
        for (auto& value : curve)
            value = std::isfinite (value) ? juce::jlimit (-1.0f, 1.0f, value) : 0.0f;

    return isValid (curves) ? curves : std::vector<Curve>();
}

//======================================================================================================================
int firstSampled()                              { return numBuiltIn() + numCustom; }
bool isSampled (int index)                      { return index >= firstSampled() && index < firstSampled() + numSampled; }
bool isLoaded (int index)                       { return isSampled (index) && ! storedSampled (index - firstSampled()).cycles.empty(); }
Sampled sampledOf (int index)                   { return isSampled (index) ? storedSampled (index - firstSampled()) : Sampled(); }

std::shared_ptr<const Replay> replayOf (int index)
{
    if (! isSampled (index))
        return nullptr;

    auto& store = sampledStore();
    const std::lock_guard guard (store.lock);
    store.loadIfNeeded();
    const auto& table = store.tables[(size_t) (index - firstSampled())];
    return ! table.cycles.empty() && table.isResynthesised() ? table.replay : nullptr;
}

bool isImported (int index)
{
    if (! isSampled (index))
        return false;

    auto& store = sampledStore();
    const std::lock_guard guard (store.lock);
    store.loadIfNeeded();
    const auto& table = store.tables[(size_t) (index - firstSampled())];
    return ! table.cycles.empty() && table.isImported();
}

juce::String nameOf (int index)
{
    if (isSampled (index))
    {
        auto& store = sampledStore();
        const std::lock_guard guard (store.lock);
        store.loadIfNeeded();
        const auto& table = store.tables[(size_t) (index - firstSampled())];

        if (! table.cycles.empty() && table.name.trim().isNotEmpty())
            return table.name.trim();
    }

    return names()[index];
}

namespace
{
    void storeSampled (int index, const Sampled& sampled)
    {
        // Kept as it comes back from being packed, which rounds its cycles a little: so the table played now is the
        // one that'll be played once it's been read back from its file, and a sound saved with it finds it's the
        // same table when it's loaded, rather than taking it for another and keeping it twice.
        const auto kept = sampledFromXml (*sampledToXml (sampled, "Table"));

        {
            auto& store = sampledStore();
            const std::lock_guard guard (store.lock);
            store.loadIfNeeded();
            store.tables[(size_t) (index - firstSampled())] = kept;
            store.save();
        }

        remake (sampledRecipe (index), index);
    }

    bool isValid (const Sampled& sampled)
    {
        return ! sampled.cycles.empty() && sampled.cycles.size() <= (size_t) mostCycles;
    }
}

std::unique_ptr<Table> makeTable (const Sampled& sampled)
{
    return make (recipeFor (sampled, {}));
}

int addSampled (const Sampled& sampled)
{
    if (! isValid (sampled))
        return -1;

    for (int index = firstSampled(); index < firstSampled() + numSampled; ++index)
    {
        if (! isLoaded (index))
        {
            storeSampled (index, sampled);
            return index;
        }
    }

    return -1;
}

bool replaceSampled (int index, const Sampled& sampled)
{
    if (! isLoaded (index) || ! isValid (sampled))
        return false;

    storeSampled (index, sampled);
    return true;
}

void deleteSampled (int index)
{
    if (isLoaded (index))
        storeSampled (index, {});
}

int restoreSampled (int savedIndex, const Sampled& sampled)
{
    if (! isValid (sampled))
        return -1;

    if (isSampled (savedIndex) && sampledOf (savedIndex) == sampled)
        return savedIndex;

    for (int index = firstSampled(); index < firstSampled() + numSampled; ++index)
        if (sampledOf (index) == sampled)
            return index;

    if (isSampled (savedIndex) && ! isLoaded (savedIndex))
    {
        storeSampled (savedIndex, sampled);
        return savedIndex;
    }

    return addSampled (sampled);
}

std::unique_ptr<juce::XmlElement> sampledToXml (const Sampled& sampled, const juce::String& tagName)
{
    auto xml = std::make_unique<juce::XmlElement> (tagName);
    xml->setAttribute ("source", sampled.source);
    xml->setAttribute ("start", sampled.start);
    xml->setAttribute ("end", sampled.end);
    xml->setAttribute ("cycles", (int) sampled.cycles.size());
    if (sampled.name.isNotEmpty())
        xml->setAttribute ("name", sampled.name);
    xml->setAttribute ("data", cyclesToText (sampled.cycles));
    if (sampled.isImported())
        xml->setAttribute ("frameSize", sampled.frameSize);

    if (sampled.isResynthesised())
    {
        xml->setAttribute ("gains", juce::MemoryBlock (sampled.gains.data(), sampled.gains.size() * sizeof (float)).toBase64Encoding());
        xml->setAttribute ("way", sampled.way);
        xml->setAttribute ("rootNote", sampled.rootNote);
        xml->addChildElement (sampled.replay->toXml ("Replay").release());
    }
    return xml;
}

Sampled sampledFromXml (const juce::XmlElement& xml)
{
    Sampled sampled;
    sampled.cycles = cyclesFromText (xml.hasAttribute ("data") ? xml.getStringAttribute ("data") : xml.getAllSubText().trim());
    sampled.source = xml.getStringAttribute ("source");
    sampled.start = xml.getDoubleAttribute ("start");
    sampled.end = xml.getDoubleAttribute ("end");
    sampled.name = xml.getStringAttribute ("name").trim().substring (0, longestName);
    sampled.frameSize = juce::jmax (0, xml.getIntAttribute ("frameSize", 0));

    // One resynthesised: its cycles' heights and how the sample played, or neither if either's missing or damaged.
    if (const auto* replay = xml.getChildByName ("Replay"))
    {
        juce::MemoryBlock gains;

        if (gains.fromBase64Encoding (xml.getStringAttribute ("gains")) && gains.getSize() == sampled.cycles.size() * sizeof (float))
        {
            sampled.gains.resize (sampled.cycles.size());
            std::memcpy (sampled.gains.data(), gains.getData(), gains.getSize());

            for (auto& gain : sampled.gains)
                gain = std::isfinite (gain) ? juce::jlimit (0.0f, 1.0f, gain) : 0.0f;

            sampled.replay = Replay::fromXml (*replay);
            sampled.way = juce::jlimit (0, 2, xml.getIntAttribute ("way", 0));
            sampled.rootNote = juce::jlimit (-1, 127, xml.getIntAttribute ("rootNote", -1));
        }

        if (sampled.replay == nullptr)
            sampled.gains.clear();
    }

    return sampled;
}

void useSampledFile (const juce::File& file)
{
    auto& store = sampledStore();
    const std::lock_guard guard (store.lock);
    store.file = file;
    store.loaded = false;
    for (auto& table : store.tables)
        table = {};
}

int levelFor (double frequency, double sampleRate) noexcept
{
    const auto allowed = sampleRate * 0.5 / juce::jmax (1.0, frequency);

    for (int level = 0; level < numLevels; ++level)
        if ((double) (maxHarmonics >> level) <= allowed)
            return level;

    return numLevels - 1;
}

namespace
{
    /** A table's frame as a curve would hold it: the band limit with 128 harmonics, whose cycle is curvePoints long. */
    constexpr int curveLevel = 3;
    static_assert (levelSize (curveLevel) == curvePoints);

    Curve frameAsCurve (const Table& table, int frame)
    {
        Curve curve {};
        std::copy (table.frame (curveLevel, frame), table.frame (curveLevel, frame) + curvePoints, curve.begin());
        return curve;
    }

    /** A frame as curves crossfaded through the table make it, as a drawn table plays them. */
    float curvesAt (const std::vector<Curve>& curves, int frame, int point)
    {
        const auto place = (double) frame / (double) (numFrames - 1) * (double) (curves.size() - 1);
        const auto k = juce::jmin ((int) place, (int) curves.size() - 2);
        const auto between = (float) (place - k);
        return curves[(size_t) k][(size_t) point] * (1.0f - between) + curves[(size_t) k + 1][(size_t) point] * between;
    }

    std::vector<Curve> sampledCurves (const Table& table, int count)
    {
        std::vector<Curve> curves;

        for (int k = 0; k < count; ++k)
            curves.push_back (frameAsCurve (table, juce::roundToInt ((float) k * (float) (numFrames - 1) / (float) (count - 1))));

        // Curves only reach -1 to 1, so a table that goes further is scaled down to fit, all of it alike.
        auto peak = 0.0f;
        for (const auto& curve : curves)
            for (const auto value : curve)
                peak = juce::jmax (peak, std::abs (value));

        if (peak > 1.0f)
            for (auto& curve : curves)
                for (auto& value : curve)
                    value /= peak;

        return curves;
    }
}

float curveError (int index, const std::vector<Curve>& curves)
{
    if (curves.size() < (size_t) fewestCurves)
        return 1.0f;

    const auto& table = get (index);
    double difference = 0.0, loudness = 0.0, scale = 1.0;

    // Compared at the same scale the curves were taken at.
    auto peak = 0.0f;
    for (int f = 0; f < numFrames; ++f)
        for (int i = 0; i < curvePoints; ++i)
            peak = juce::jmax (peak, std::abs (table.frame (curveLevel, f)[i]));

    if (peak > 1.0f)
        scale = 1.0 / peak;

    for (int f = 0; f < numFrames; ++f)
    {
        const auto* frame = table.frame (curveLevel, f);

        for (int i = 0; i < curvePoints; ++i)
        {
            const auto wanted = frame[i] * scale;
            const auto made = (double) curvesAt (curves, f, i);
            difference += (wanted - made) * (wanted - made);
            loudness += wanted * wanted;
        }
    }

    return loudness > 0.0 ? (float) std::sqrt (difference / loudness) : 0.0f;
}

std::vector<Curve> curvesFrom (int index, int count)
{
    if (count == 0 && isDrawn (index))
        return curvesOf (index);

    const auto& table = get (index);

    if (count >= fewestCurves)
        return sampledCurves (table, juce::jmin (count, (int) mostCurves));

    // The fewest curves that come within 10% of every frame, or as close as the most can.
    constexpr auto closeEnough = 0.1f;

    for (int tried = fewestCurves; tried < mostCurves; ++tried)
    {
        auto curves = sampledCurves (table, tried);

        if (curveError (index, curves) <= closeEnough)
            return curves;
    }

    return sampledCurves (table, mostCurves);
}
}
