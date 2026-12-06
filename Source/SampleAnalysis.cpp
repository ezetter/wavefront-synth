#include "SampleAnalysis.h"

#include <juce_dsp/juce_dsp.h>

namespace SampleAnalysis
{
    namespace
    {
        constexpr double lowestPitch = 25.0, highestPitch = 2000.0;

        // Where a sound counts as repeating: how far apart its repeats are, at their closest, against how loud it is
        // (YIN's threshold), and past which it's not taken to have a pitch there at all.
        constexpr double clearRepeat = 0.15, noRepeat = 0.4;

        /** A sample read between its samples, smoothly (a cubic through the four around it). */
        float readAt (const std::vector<float>& samples, double position)
        {
            const auto size = (int) samples.size();
            const auto i = (int) std::floor (position);
            const auto f = (float) (position - i);
            const auto at = [&] (int n) { return samples[(size_t) juce::jlimit (0, size - 1, n)]; };

            const auto y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
            const auto c1 = 0.5f * (y2 - y0);
            const auto c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const auto c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        }

        /** How well the sound repeats after each lag from shortest to longest, around a place: YIN's cumulative mean
            normalised difference, low where it repeats, about 1 where it doesn't. */
        std::vector<double> repeats (const std::vector<float>& samples, int from, int window, int longest)
        {
            std::vector<double> d ((size_t) longest + 1, 1.0);
            const auto size = (int) samples.size();
            double running = 0.0;

            for (int lag = 1; lag <= longest; ++lag)
            {
                double sum = 0.0;

                for (int i = 0; i < window; ++i)
                {
                    const auto a = from + i, b = from + i + lag;
                    const auto difference = (double) (a < size ? samples[(size_t) a] : 0.0f) - (b < size ? samples[(size_t) b] : 0.0f);
                    sum += difference * difference;
                }

                running += sum;
                d[(size_t) lag] = running > 0.0 ? sum * lag / running : 1.0;
            }

            return d;
        }

        /** The lag the sound repeats best at between shortest and longest, between samples, and how well (lower is
            better): the first dip under the clear-repeat threshold, or failing that the deepest. */
        std::pair<double, double> bestLag (const std::vector<double>& d, int shortest, int longest)
        {
            auto best = -1;

            for (int lag = juce::jmax (2, shortest); lag < longest; ++lag)
            {
                if (d[(size_t) lag] < clearRepeat)
                {
                    while (lag + 1 < longest && d[(size_t) lag + 1] < d[(size_t) lag])
                        ++lag;

                    best = lag;
                    break;
                }
            }

            if (best < 0)
            {
                best = juce::jmax (2, shortest);
                for (int lag = best; lag < longest; ++lag)
                    if (d[(size_t) lag] < d[(size_t) best])
                        best = lag;
            }

            // Between samples: where a parabola through the dip and its neighbours bottoms out.
            auto lag = (double) best;
            if (best > 1 && best + 1 < (int) d.size())
            {
                const auto a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
                const auto curve = a - 2.0 * b + c;
                if (curve > 0.0)
                    lag += juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / curve);
            }

            return { lag, d[(size_t) best] };
        }

        /** One cycle, period samples long, from a place in the sample, as Wavetables::cycleSize points with no
            harmonics past what they hold, looping without a click, turned so its fundamental starts at the same point
            as every other's, and peaking at 1 (unless it's silent). */
        Wavetables::Cycle takeCycle (const std::vector<float>& samples, double from, double period)
        {
            using namespace Wavetables;

            // Read finely first, so no harmonic the cycle holds is lost, then keep those that fit.
            constexpr int fineOrder = 13, fineSize = 1 << fineOrder;
            std::vector<juce::dsp::Complex<float>> fine ((size_t) fineSize), spectrum ((size_t) fineSize);

            // Bent so its end meets its start: whatever it's drifted by over the cycle is taken off evenly along it.
            const auto first = readAt (samples, from), last = readAt (samples, from + period);

            for (int n = 0; n < fineSize; ++n)
            {
                const auto along = (double) n / fineSize;
                fine[(size_t) n] = { readAt (samples, from + along * period) - (last - first) * (float) along, 0.0f };
            }

            juce::dsp::FFT (fineOrder).perform (fine.data(), spectrum.data(), false);

            // Turned so its fundamental starts at the same point of its wave every time: rising through the middle,
            // as a sine does. Where the fundamental's too faint to go by, the strongest harmonic is gone by instead.
            auto guide = 1;
            for (int k = 2; k < cycleSize / 2; ++k)
                if (std::abs (spectrum[(size_t) k]) > std::abs (spectrum[(size_t) guide]))
                    guide = k;

            if (std::abs (spectrum[1]) > 0.1f * std::abs (spectrum[(size_t) guide]))
                guide = 1;

            const auto turn = (std::arg (spectrum[(size_t) guide]) + juce::MathConstants<float>::halfPi) / (float) guide;

            std::vector<juce::dsp::Complex<float>> bins ((size_t) cycleSize), cycle ((size_t) cycleSize);
            for (int k = 1; k < cycleSize / 2; ++k)
            {
                const auto turned = spectrum[(size_t) k] * std::polar (1.0f, -turn * (float) k);
                bins[(size_t) k] = turned;
                bins[(size_t) (cycleSize - k)] = std::conj (turned);
            }

            juce::dsp::FFT (juce::roundToInt (std::log2 (cycleSize))).perform (bins.data(), cycle.data(), true);

            Cycle result {};
            auto peak = 0.0f;
            for (int n = 0; n < cycleSize; ++n)
            {
                result[(size_t) n] = cycle[(size_t) n].real();
                peak = juce::jmax (peak, std::abs (result[(size_t) n]));
            }

            if (peak > 1.0e-6f)
                for (auto& value : result)
                    value /= peak;
            else
                result.fill (0.0f);

            return result;
        }
    }

    juce::String getWildcard()
    {
        return "*.wav;*.wave;*.aif;*.aiff;*.aifc;*.flac;*.ogg;*.mp3;*.m4a;*.caf";
    }

    std::optional<Audio> load (const juce::File& file, juce::String& error)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
        {
            error = file.getFileName() + " isn't a sound file Wavefronts can read.";
            return std::nullopt;
        }

        const auto length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (longestSeconds * reader->sampleRate));
        const auto channels = (int) juce::jmax (1u, reader->numChannels);

        if (length < 64 || reader->sampleRate <= 0.0)
        {
            error = file.getFileName() + " is too short to take a wave from.";
            return std::nullopt;
        }

        juce::AudioBuffer<float> buffer (channels, length);
        reader->read (&buffer, 0, length, 0, true, true);

        Audio audio;
        audio.file = file;
        audio.sampleRate = reader->sampleRate;
        audio.samples.assign ((size_t) length, 0.0f);

        for (int channel = 0; channel < channels; ++channel)
            juce::FloatVectorOperations::addWithMultiply (audio.samples.data(), buffer.getReadPointer (channel), 1.0f / (float) channels, length);

        return audio;
    }

    Result analyse (const Audio& audio, double start, double end, int count)
    {
        Result result;
        const auto& samples = audio.samples;
        const auto rate = audio.sampleRate;
        count = juce::jlimit (1, Wavetables::mostCycles, count);

        if (samples.empty())
            return result;

        start = juce::jlimit (0.0, audio.getLength(), start);
        end = juce::jlimit (start, audio.getLength(), end);

        const auto shortest = juce::jmax (2, (int) std::floor (rate / highestPitch));
        const auto longest = (int) std::ceil (rate / lowestPitch);
        const auto window = longest;

        // First, the pitch over the whole stretch, from a few places spread through it, to settle its octave.
        std::vector<double> found;
        constexpr int probes = 12;

        for (int i = 0; i < probes; ++i)
        {
            const auto at = (int) ((start + (end - start) * (i + 0.5) / probes) * rate);
            const auto from = juce::jlimit (0, juce::jmax (0, (int) samples.size() - window - longest), at - window / 2);
            const auto [lag, quality] = bestLag (repeats (samples, from, window, longest), shortest, longest);

            if (quality < noRepeat)
                found.push_back (lag);
        }

        // With no steady pitch, it's cut into slices of a set length: about 23 milliseconds, as a 43 Hz cycle.
        auto typical = 0.0;
        if (found.size() * 3 >= (size_t) probes)
        {
            std::sort (found.begin(), found.end());
            typical = found[found.size() / 2];
            result.pitch = rate / typical;
        }

        const auto slice = typical > 0.0 ? typical : rate / 43.0;

        // Then each cycle, its period found close to the typical one so it follows the pitch without leaping an
        // octave. The first starts at the start and the last ends at the end.
        const auto lastStart = juce::jmax (start, end - slice / rate);

        for (int c = 0; c < count; ++c)
        {
            const auto at = count == 1 ? start : start + (lastStart - start) * c / (count - 1);
            auto period = slice;

            if (typical > 0.0)
            {
                const auto near = (int) std::ceil (typical * 1.35);
                const auto from = juce::jlimit (0, juce::jmax (0, (int) samples.size() - near * 2), (int) (at * rate));
                const auto [lag, quality] = bestLag (repeats (samples, from, juce::jmax (near, 256), near),
                                                     (int) std::floor (typical * 0.7), near);
                if (quality < noRepeat)
                    period = lag;
            }

            const auto from = juce::jlimit (0.0, juce::jmax (0.0, (double) samples.size() - period - 2.0), at * rate);
            result.cycles.push_back (takeCycle (samples, from, period));
            result.positions.push_back (from / rate);
        }

        return result;
    }

    juce::String describePitch (double hertz)
    {
        if (hertz <= 0.0)
            return {};

        const auto note = 69.0 + 12.0 * std::log2 (hertz / 440.0);
        const auto nearest = juce::roundToInt (note);
        const auto cents = juce::roundToInt ((note - nearest) * 100.0);
        auto name = juce::MidiMessage::getMidiNoteName (nearest, true, true, 3);

        if (std::abs (cents) > 5)
            name << (cents > 0 ? " +" : " ") << cents << " cents";

        return name;
    }
}
