/** Resynthesises a stretch of a sound and says how close the table's replay comes to it, for working on Resynthesis:
    its closeness (see Resynthesis::closeness), how far the replay's waveform is from the sample's, and, to compare,
    how close the same number of single cycles taken the older way (SampleAnalysis) come when they're played through
    evenly. It can write the stretch and both versions out as sound files to listen to.

        build/WavefrontsResynth <file> [start end] [options]
        build/WavefrontsResynth --made <name> [options]                one made-up sound: see madeSounds below
        build/WavefrontsResynth --made all [options]                   every made-up sound, a line each

    --slices or --pitched   cut it that way, rather than whichever comes closer
    --root <note>           the key that plays it as it was
    --speed <x>             replay it this many times as fast
    --brief                 a line for the sound, as --made all gives
    --where                 where the replay's waveform is off: by frequency, and by time
    --top <hertz>           compare nothing above this (20000 unless it's given, which is all a table keeps)
    --out <folder>          write the stretch and both versions there as sound files
*/

#include "../Source/Replaying.h"
#include "../Source/Resynthesis.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_events/juce_events.h>

#include <iostream>
#include <random>

namespace
{
constexpr double pi = juce::MathConstants<double>::pi;

//======================================================================================================================
// Sounds made up to try it on, each with something a sample might have that's hard to follow.

struct Made
{
    const char* name;
    const char* what;
    double seconds;
    std::function<void (std::vector<float>&, double rate)> fill;
};

/** A sum of harmonics of a frequency that moves, each with its own strength that moves. */
template <typename Frequency, typename Strength>
void addHarmonics (std::vector<float>& out, double rate, int count, Frequency&& frequencyAt, Strength&& strengthOf)
{
    auto phase = 0.0;

    for (size_t n = 0; n < out.size(); ++n)
    {
        const auto t = (double) n / rate;
        const auto f = frequencyAt (t);
        auto sum = 0.0;

        for (int h = 1; h <= count && h * f < 0.45 * rate; ++h)
            sum += strengthOf (h, t) * std::sin (2.0 * pi * h * phase);

        out[n] += (float) sum;
        phase += f / rate;
    }
}

void addNoise (std::vector<float>& out, double rate, unsigned seed, double amount, double lowPass, const std::function<double (double)>& envelope)
{
    std::mt19937 random (seed);
    std::normal_distribution<double> normal;
    auto smoothed = 0.0;
    const auto coefficient = lowPass > 0.0 ? 1.0 - std::exp (-2.0 * pi * lowPass / rate) : 1.0;

    for (size_t n = 0; n < out.size(); ++n)
    {
        smoothed += coefficient * (normal (random) - smoothed);
        out[n] += (float) (amount * envelope ((double) n / rate) * smoothed);
    }
}

const std::vector<Made>& madeSounds()
{
    static const std::vector<Made> sounds
    {
        { "saw", "a steady saw at 220 Hz, short enough to fit whole", 0.5, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 200, [] (double) { return 220.0; }, [] (int h, double) { return 0.5 / h; });
            } },

        { "swell", "a low note at 82.4 Hz whose tone opens up and closes, short enough to fit whole", 1.4, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 200, [] (double) { return 82.4; },
                              [] (int h, double t) { return 0.5 * std::sin (pi * t / 1.4) * std::exp (-0.08 * h * (1.2 - std::sin (pi * t / 1.4))) / std::sqrt ((double) h); });
            } },

        { "vibrato", "a note at 330 Hz with vibrato and a tone that changes, many more cycles than frames", 2.5, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 60, [] (double t) { return 330.0 * std::pow (2.0, 0.35 / 12.0 * std::sin (2.0 * pi * 5.5 * t) * juce::jmin (1.0, t / 0.6)); },
                              [] (int h, double t)
                              {
                                  const auto attack = 1.0 - std::exp (-t / 0.03), release = juce::jmin (1.0, (2.5 - t) / 0.3);
                                  return 0.4 * attack * release * std::pow ((double) h, -1.0 - 0.6 * std::cos (2.0 * pi * 0.7 * t)) * (1.0 + 0.3 * std::sin (2.0 * pi * 5.5 * t + h));
                              });
            } },

        { "glide", "a note that slides up two octaves from 110 Hz", 1.5, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 40, [] (double t) { return 110.0 * std::pow (4.0, t / 1.5); }, [] (int h, double) { return 0.5 / h; });
            } },

        { "pluck", "a plucked string at 196 Hz, its high harmonics dying away first, and a little out of tune with themselves", 2.0, [] (std::vector<float>& out, double rate)
            {
                // Each partial a little sharp of its harmonic, as a stiff string's are.
                for (int h = 1; h <= 40; ++h)
                {
                    const auto f = 196.0 * h * std::sqrt (1.0 + 0.00012 * h * h);
                    for (size_t n = 0; n < out.size(); ++n)
                    {
                        const auto t = (double) n / rate;
                        out[n] += (float) (0.5 / h * std::exp (-t * (1.2 + 0.35 * h)) * std::sin (2.0 * pi * f * t + h));
                    }
                }
            } },

        { "breathy", "a flute-like note at 440 Hz with breath noise all through it", 1.6, [] (std::vector<float>& out, double rate)
            {
                const auto envelope = [] (double t) { return (1.0 - std::exp (-t / 0.05)) * juce::jmin (1.0, (1.6 - t) / 0.25); };
                addHarmonics (out, rate, 12, [] (double t) { return 440.0 * (1.0 + 0.004 * std::sin (2.0 * pi * 5.0 * t)); },
                              [&] (int h, double t) { return 0.4 * envelope (t) * std::pow ((double) h, -2.0); });
                addNoise (out, rate, 7, 0.12, 6000.0, envelope);
            } },

        { "voice", "a voice-like note falling from 180 Hz, with a formant that moves and a noisy start", 1.2, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 80, [] (double t) { return 180.0 * std::pow (0.7, t / 1.2) * (1.0 + 0.01 * std::sin (2.0 * pi * 4.5 * t)); },
                              [] (int h, double t)
                              {
                                  const auto f = h * 180.0 * std::pow (0.7, t / 1.2);
                                  const auto formant = [f] (double centre, double width) { return std::exp (-(f - centre) * (f - centre) / (2.0 * width * width)); };
                                  const auto shape = formant (500.0 + 900.0 * t, 150.0) + 0.6 * formant (2200.0 - 600.0 * t, 250.0) + 0.05;
                                  return 0.5 * shape * juce::jmin (1.0, t / 0.04) * juce::jmin (1.0, (1.2 - t) / 0.15);
                              });
                addNoise (out, rate, 11, 0.2, 0.0, [] (double t) { return std::exp (-t / 0.04); });
            } },

        { "hiss", "a burst of noise dying away, with no pitch", 0.6, [] (std::vector<float>& out, double rate)
            {
                addNoise (out, rate, 3, 0.4, 0.0, [] (double t) { return std::exp (-t / 0.12); });
            } },

        { "kick", "a drum: a thump falling from 220 Hz to 45 Hz under a click of noise", 0.35, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 1, [] (double t) { return 45.0 + 175.0 * std::exp (-t / 0.03); }, [] (int, double t) { return 0.9 * std::exp (-t / 0.12); });
                addNoise (out, rate, 5, 0.5, 0.0, [] (double t) { return std::exp (-t / 0.004); });
            } },

        { "bell", "a bell: partials that aren't harmonics of anything, dying away", 2.0, [] (std::vector<float>& out, double rate)
            {
                constexpr double partials[] = { 1.0, 2.0, 2.4, 3.0, 4.5, 5.33, 6.0, 8.1 };
                auto index = 0;
                for (const auto ratio : partials)
                {
                    ++index;
                    for (size_t n = 0; n < out.size(); ++n)
                    {
                        const auto t = (double) n / rate;
                        out[n] += (float) (0.25 / std::sqrt ((double) index) * std::exp (-t * (0.8 + 0.5 * index)) * std::sin (2.0 * pi * 261.6 * ratio * t));
                    }
                }
            } },

        { "wash", "six seconds of noise that swells and fades: too long for its waveforms to hold the top of it", 6.0, [] (std::vector<float>& out, double rate)
            {
                addNoise (out, rate, 13, 0.3, 0.0, [] (double t) { return 0.3 + 0.7 * std::sin (pi * t / 6.0) * std::sin (pi * t / 6.0); });
            } },

        { "tones", "six seconds of three steady tones that aren't harmonics of anything: nothing above 1.3 kHz", 6.0, [] (std::vector<float>& out, double rate)
            {
                for (size_t n = 0; n < out.size(); ++n)
                {
                    const auto t = (double) n / rate;
                    out[n] = (float) (0.4 * std::sin (2.0 * pi * 211.3 * t) + 0.3 * std::sin (2.0 * pi * 300.7 * t + 1.0) + 0.05 * std::sin (2.0 * pi * 1234.5 * t + 2.0));
                }
            } },

        { "long", "a slow pad at 131 Hz, a hundred times more cycles than frames", 12.0, [] (std::vector<float>& out, double rate)
            {
                addHarmonics (out, rate, 50, [] (double t) { return 130.8 * (1.0 + 0.003 * std::sin (2.0 * pi * 0.4 * t)); },
                              [] (int h, double t)
                              {
                                  return 0.4 * juce::jmin (1.0, t / 1.5) * juce::jmin (1.0, (12.0 - t) / 2.0)
                                       * std::pow ((double) h, -1.3) * (1.0 + 0.8 * std::sin (2.0 * pi * (0.11 * h + 0.07) * t + h * h));
                              });
            } },
    };

    return sounds;
}

//======================================================================================================================
double rmsOf (const std::vector<float>& x)
{
    auto sum = 0.0;
    for (const auto value : x)
        sum += (double) value * value;
    return x.empty() ? 0.0 : std::sqrt (sum / (double) x.size());
}

// Nothing above this is compared (--top): a table keeps nothing above 20 kHz.
double highestCompared = 20000.0;

/** How far a copy's waveform is from the original's, in decibels below it: sample by sample, so only a copy that
    keeps the original's own wave scores well, and noise made afresh never can. Only what's below 20 kHz is compared,
    as nothing above that is kept. */
double waveformDecibels (const std::vector<float>& original, const std::vector<float>& copy, double rate)
{
    auto order = 1;
    while ((size_t) 1 << order < original.size())
        ++order;

    const auto size = (size_t) 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<juce::dsp::Complex<float>> in (size), a (size), b (size);

    for (size_t n = 0; n < original.size(); ++n)
        in[n] = { original[n], 0.0f };
    fft.perform (in.data(), a.data(), false);

    std::fill (in.begin(), in.end(), juce::dsp::Complex<float>());
    for (size_t n = 0; n < original.size() && n < copy.size(); ++n)
        in[n] = { copy[n], 0.0f };
    fft.perform (in.data(), b.data(), false);

    auto apart = 0.0, all = 0.0;
    const auto top = juce::jmin (size / 2, (size_t) (highestCompared * (double) size / rate));

    for (size_t k = 0; k <= top; ++k)
    {
        apart += (double) std::norm (a[k] - b[k]);
        all += (double) std::norm (a[k]);
    }

    return 10.0 * std::log10 (juce::jmax (1.0e-20, all) / juce::jmax (1.0e-20, apart));
}

/** A sound with everything above what's compared taken out, as long as another. */
std::vector<float> withoutTheTop (const std::vector<float>& x, size_t length, double rate)
{
    auto order = 1;
    while ((size_t) 1 << order < length)
        ++order;

    const auto size = (size_t) 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<juce::dsp::Complex<float>> in (size), out (size);

    for (size_t n = 0; n < length && n < x.size(); ++n)
        in[n] = { x[n], 0.0f };
    fft.perform (in.data(), out.data(), false);

    // Back again by the same transform, of its mirror image.
    const auto top = juce::jmin (size / 2, (size_t) (highestCompared * (double) size / rate));
    for (size_t k = 0; k < size; ++k)
        in[k] = juce::jmin (k, size - k) <= top ? std::conj (out[k]) : juce::dsp::Complex<float>();
    fft.perform (in.data(), out.data(), false);

    std::vector<float> result (length);
    for (size_t n = 0; n < length; ++n)
        result[n] = out[n].real() / (float) size;
    return result;
}

/** Cycles taken the older way, played through evenly from the first to the last over the length of the stretch, at
    the pitch found (or as slices), as loud overall as the stretch. */
std::vector<float> playEvenly (const SampleAnalysis::Result& taken, double seconds, double rate, double loudness)
{
    Wavetables::Sampled sampled;
    sampled.cycles = taken.cycles;
    const auto table = Wavetables::makeTable (sampled);
    const auto frequency = taken.pitch > 0.0 ? taken.pitch : 43.0;
    const auto count = (size_t) std::floor (seconds * rate);
    std::vector<float> out (count);
    auto phase = 0.0;

    for (size_t n = 0; n < count; ++n)
    {
        out[n] = Wavetables::read (*table, (float) ((double) n / (double) count), phase, Wavetables::levelFor (frequency, rate));
        phase += frequency / rate;
        phase -= std::floor (phase);
    }

    const auto now = rmsOf (out);
    for (auto& value : out)
        value *= (float) (now > 0.0 ? loudness / now : 0.0);

    return out;
}

void write (const juce::File& file, const std::vector<float>& samples, double rate)
{
    file.deleteFile();
    juce::WavAudioFormat format;
    auto stream = std::unique_ptr<juce::OutputStream> (file.createOutputStream());

    if (stream == nullptr)
        return;

    const auto options = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24);

    if (auto writer = format.createWriterFor (stream, options))
    {
        auto peak = 1.0f;
        for (const auto value : samples)
            peak = juce::jmax (peak, std::abs (value));

        std::vector<float> safe (samples);
        for (auto& value : safe)
            value /= peak;

        const float* channel = safe.data();
        writer->writeFromFloatArrays (&channel, 1, (int) safe.size());
    }
}

struct Wanted
{
    Resynthesis::Way way = Resynthesis::Way::closest;
    bool brief = false, where = false;
    int root = -1;
    float speed = 1.0f;
    juce::File out;
};

int run (const SampleAnalysis::Audio& audio, double start, double end, const juce::String& name, const Wanted& wanted)
{
    Resynthesis::Options options;
    options.way = wanted.way;
    options.rootNote = wanted.root;

    const auto began = juce::Time::getMillisecondCounterHiRes();
    const auto result = Resynthesis::analyse (audio, start, end, options);
    const auto took = juce::Time::getMillisecondCounterHiRes() - began;

    if (result.table.cycles.empty())
    {
        std::cout << name << ": nothing to go by" << std::endl;
        return 1;
    }

    auto rate = 0.0;
    const auto original = Resynthesis::stretchOf (audio, start, end, rate);

    // The table as it's kept, which is the one a note plays: packed and unpacked, which rounds its waveforms a little.
    const auto table = Wavetables::makeTable (Wavetables::sampledFromXml (*Wavetables::sampledToXml (result.table, "Table")));
    Replaying::Settings settings;
    settings.speed = wanted.speed;
    const auto replayed = Replaying::render (*table, rate, settings);

    auto silent = settings;
    silent.noise = 0.0f;
    const auto withoutNoise = Replaying::render (*table, rate, silent);

    // The older way, with as many cycles as it takes.
    const auto older = SampleAnalysis::analyse (audio, start, end, Wavetables::mostCycles);
    const auto evenly = playEvenly (older, end - start, rate, rmsOf (original));
    const auto& replay = *result.table.replay;

    const auto closeness = Resynthesis::closeness (original, replayed, rate);
    const auto olderCloseness = Resynthesis::closeness (original, evenly, rate);

    if (wanted.brief)
    {
        std::cout << juce::String (name).substring (0, 16).paddedRight (' ', 17)
                  << (replay.pitched ? juce::String (result.pitch, 1).paddedLeft (' ', 7) + " Hz" : juce::String ("    slices"))
                  << juce::String (result.cycles, 1).paddedLeft (' ', 8) << " cycles"
                  << (result.whole ? "  whole " : "        ")
                  << juce::String (result.held / 1000.0, 1).paddedLeft (' ', 5) << " kHz"
                  << "  closeness " << juce::String (100.0 * closeness, 1).paddedLeft (' ', 5) << "%"
                  << "  (older way " << juce::String (100.0 * olderCloseness, 1).paddedLeft (' ', 5) << "%)"
                  << "  waveform " << juce::String (waveformDecibels (original, withoutNoise, rate), 1).paddedLeft (' ', 5) << " dB"
                  << "  noise " << (replay.hasNoise() ? "yes" : "no ")
                  << "  " << juce::roundToInt (took) << " ms" << std::endl;
    }
    else
    {
        std::cout << name << "\n"
                  << "  stretch            " << juce::String (end - start, 3) << " s at " << juce::String (rate, 0) << " Hz\n"
                  << "  read as            " << (replay.pitched ? "a pitch of " + juce::String (result.pitch, 2) + " Hz (" + SampleAnalysis::describePitch (result.pitch) + ")"
                                                                 : "slices, " + juce::String (replay.centre, 2) + " a second") << "\n"
                  << "  root key           " << replay.rootNote << "\n"
                  << "  cycles             " << juce::String (result.cycles, 1) << (result.whole ? " (every one kept)" : " (averaged into the table's frames)")
                                               << ", waveforms up to " << juce::String (result.held / 1000.0, 1) << " kHz\n"
                  << "  tracks             " << replay.numPoints() << " points, " << juce::String (replay.step * 1000.0, 3) << " ms apart\n"
                  << "  noise              " << (replay.hasNoise() ? juce::String (replay.numNoiseFrames()) + " frames" : juce::String ("none")) << "\n"
                  << "  closeness          " << juce::String (100.0 * closeness, 2) << "%  (as analyse gave it: " << juce::String (100.0 * result.closeness, 2) << "%)\n"
                  << "  in its waveforms   " << juce::String (100.0 * result.exact, 3) << "% of the sample\n"
                  << "  without its noise  " << juce::String (100.0 * Resynthesis::closeness (original, withoutNoise, rate), 2) << "%\n"
                  << "  waveform           " << juce::String (waveformDecibels (original, withoutNoise, rate), 2) << " dB below the sample (without noise), "
                                               << juce::String (waveformDecibels (original, replayed, rate), 2) << " dB with\n"
                  << "  loudness           " << juce::String (20.0 * std::log10 (juce::jmax (1.0e-9, rmsOf (replayed)) / juce::jmax (1.0e-9, rmsOf (original))), 2) << " dB against the sample\n"
                  << "  the older way      " << juce::String (100.0 * olderCloseness, 2) << "% close, with " << (int) older.cycles.size() << " cycles played through evenly"
                                               << (older.pitch > 0.0 ? " at " + juce::String (older.pitch, 2) + " Hz" : juce::String (" as slices")) << "\n"
                  << "  took               " << juce::roundToInt (took) << " ms" << std::endl;
    }

    // Where the replay's waveform is furthest from the sample's: by time, and by frequency.
    if (wanted.where)
    {
        std::cout << "  by time:";
        const auto parts = 12;
        const auto sample = withoutTheTop (original, original.size(), rate), copy = withoutTheTop (withoutNoise, original.size(), rate);
        for (int part = 0; part < parts; ++part)
        {
            auto apart = 0.0, all = 0.0;
            for (auto n = original.size() * (size_t) part / parts; n < original.size() * (size_t) (part + 1) / parts; ++n)
            {
                apart += ((double) sample[n] - copy[n]) * ((double) sample[n] - copy[n]);
                all += (double) sample[n] * sample[n];
            }
            std::cout << " " << juce::roundToInt (10.0 * std::log10 (juce::jmax (1.0e-20, all) / juce::jmax (1.0e-20, apart)));
        }
        std::cout << " dB\n  by frequency:";

        auto order = 1;
        while ((size_t) 1 << order < original.size())
            ++order;
        const auto size = (size_t) 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<juce::dsp::Complex<float>> in (size), a (size), b (size);
        for (size_t n = 0; n < original.size(); ++n)
            in[n] = { original[n], 0.0f };
        fft.perform (in.data(), a.data(), false);
        std::fill (in.begin(), in.end(), juce::dsp::Complex<float>());
        for (size_t n = 0; n < original.size() && n < withoutNoise.size(); ++n)
            in[n] = { withoutNoise[n], 0.0f };
        fft.perform (in.data(), b.data(), false);

        for (auto low = 0.0, high = 50.0; low < rate / 2; low = high, high *= 2.0)
        {
            auto apart = 0.0, all = 0.0;
            for (auto k = (size_t) (low * (double) size / rate); k < juce::jmin (size / 2, (size_t) (high * (double) size / rate)); ++k)
            {
                apart += (double) std::norm (a[k] - b[k]);
                all += (double) std::norm (a[k]);
            }
            std::cout << "  <" << (high < 1000 ? juce::String (high, 0) : juce::String (high / 1000.0, 1) + "k") << ": "
                      << juce::roundToInt (10.0 * std::log10 (juce::jmax (1.0e-20, all) / juce::jmax (1.0e-20, apart)))
                      << " (" << juce::roundToInt (10.0 * std::log10 (juce::jmax (1.0e-20, all) / (double) size)) << ")";
        }
        std::cout << std::endl;
    }

    if (wanted.out != juce::File())
    {
        wanted.out.createDirectory();
        const auto base = juce::File::createLegalFileName (name);
        write (wanted.out.getChildFile (base + " 1 original.wav"), original, rate);
        write (wanted.out.getChildFile (base + " 2 resynthesised.wav"), replayed, rate);
        write (wanted.out.getChildFile (base + " 3 older way.wav"), evenly, rate);
    }

    return 0;
}
}

//======================================================================================================================
int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::StringArray arguments (argv + 1, argc - 1);
    Wanted wanted;
    juce::String made;

    const auto take = [&] (const char* flag, bool hasValue) -> juce::String
    {
        const auto at = arguments.indexOf (flag);
        if (at < 0)
            return {};

        const auto value = hasValue && at + 1 < arguments.size() ? arguments[at + 1] : juce::String ("yes");
        arguments.removeRange (at, hasValue ? 2 : 1);
        return value;
    };

    if (take ("--slices", false).isNotEmpty())   wanted.way = Resynthesis::Way::slices;
    if (take ("--pitched", false).isNotEmpty())  wanted.way = Resynthesis::Way::pitched;
    wanted.brief = take ("--brief", false).isNotEmpty();
    wanted.where = take ("--where", false).isNotEmpty();
    if (const auto root = take ("--root", true); root.isNotEmpty())    wanted.root = root.getIntValue();
    if (const auto speed = take ("--speed", true); speed.isNotEmpty()) wanted.speed = speed.getFloatValue();
    if (const auto top = take ("--top", true); top.isNotEmpty())       highestCompared = top.getDoubleValue();
    if (const auto out = take ("--out", true); out.isNotEmpty())       wanted.out = juce::File::getCurrentWorkingDirectory().getChildFile (out);
    made = take ("--made", true);

    if (made.isNotEmpty())
    {
        auto failed = 0;

        for (const auto& sound : madeSounds())
        {
            if (made != "all" && made != sound.name)
                continue;

            SampleAnalysis::Audio audio;
            audio.sampleRate = 44100.0;

            // A little silence either side, as a sample has.
            const auto lead = 0.05;
            std::vector<float> body ((size_t) (sound.seconds * audio.sampleRate), 0.0f);
            sound.fill (body, audio.sampleRate);
            audio.samples.assign ((size_t) (lead * audio.sampleRate), 0.0f);
            audio.samples.insert (audio.samples.end(), body.begin(), body.end());
            audio.samples.insert (audio.samples.end(), (size_t) (lead * audio.sampleRate), 0.0f);

            auto each = wanted;
            each.brief = wanted.brief || made == "all";
            failed += run (audio, lead, lead + sound.seconds, sound.name, each);
        }

        return failed;
    }

    if (arguments.isEmpty())
    {
        std::cout << "WavefrontsResynth <file> [start end] [--slices | --pitched] [--root <note>] [--speed <x>] [--brief] [--where]"
                     " [--top <hertz>] [--out <folder>]\n"
                     "WavefrontsResynth --made <name or all> [the same options]\n\nMade-up sounds:\n";

        for (const auto& sound : madeSounds())
            std::cout << "  " << juce::String (sound.name).paddedRight (' ', 10) << sound.what << "\n";

        return 0;
    }

    juce::String error;
    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (arguments[0]);
    const auto audio = SampleAnalysis::load (file, error);

    if (! audio)
    {
        std::cout << error << std::endl;
        return 1;
    }

    const auto start = arguments.size() > 2 ? arguments[1].getDoubleValue() : 0.0;
    const auto end = arguments.size() > 2 ? arguments[2].getDoubleValue() : audio->getLength();
    return run (*audio, start, end, file.getFileNameWithoutExtension(), wanted);
}
