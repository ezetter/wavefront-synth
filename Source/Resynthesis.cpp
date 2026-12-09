#include "Resynthesis.h"
#include "Replaying.h"

#include <juce_dsp/juce_dsp.h>

#include <complex>
#include <map>

namespace Resynthesis
{
namespace
{
    constexpr double pi = juce::MathConstants<double>::pi;
    constexpr double lowestPitch = 25.0, highestPitch = 2000.0;

    constexpr int numKnots = Wavetables::numFrames;             // the table's frames: the knots the fit joins up
    constexpr int cyclePoints = Wavetables::cycleSize;

    // With no more cycles than this, the table has three frames for every two of them, which holds every one of them
    // as it was, with room to spare. (At a frame a cycle there'd be just enough frames, but they'd have to swing
    // wildly either side of the sound to meet it at every point, and would be no use played any other way.)
    constexpr double cyclesKeptWhole = (numKnots - 1) / 1.5;

    constexpr double highestKept = 20000.0;                     // nothing above this goes in a frame

    // A pitched sound with too many cycles to keep each in a waveform of its own can still be kept whole, several
    // cycles to a waveform, though with so many that the waveforms can no longer hold its highest frequencies, those
    // go to the noise. Down to waveforms that hold up to leastHeld hertz, it's made that way as well as with each
    // waveform averaged over many cycles, and whichever comes out closer is kept. Where neither is closer by as
    // much as closerBy, there's nothing in it to the ear, so it's whichever has more of the sound in its waveforms
    // themselves: noise only ever stands in for what they leave out.
    constexpr double leastHeld = 7000.0, closerBy = 0.02;

    constexpr double shortestStretch = 0.005;

    using Complex = std::complex<float>;

    //==================================================================================================================
    /** A transform of one size, there and back: back divides by the size, so there and back again gives what went in. */
    struct Transform
    {
        explicit Transform (int order) : size (1 << order), fft (order), in ((size_t) size), out ((size_t) size)
        {
            // Whether the transform divides by the size on the way back itself, found by trying it.
            in[0] = { 1.0f, 0.0f };
            fft.perform (in.data(), out.data(), true);
            backGain = 1.0f / ((float) size * out[0].real());
            in[0] = {};
        }

        void forward()      { fft.perform (in.data(), out.data(), false); }

        void back()
        {
            fft.perform (in.data(), out.data(), true);
            for (auto& value : out)
                value *= backGain;
        }

        void clear()        { std::fill (in.begin(), in.end(), Complex()); }

        const int size;
        juce::dsp::FFT fft;
        std::vector<Complex> in, out;
        float backGain = 1.0f;
    };

    /** The transforms made so far, by order. */
    struct Transforms
    {
        Transform& get (int order)
        {
            auto& transform = made[order];
            if (transform == nullptr)
                transform = std::make_unique<Transform> (order);
            return *transform;
        }

        std::map<int, std::unique_ptr<Transform>> made;
    };

    int orderFor (int size)
    {
        auto order = 0;
        while ((1 << order) < size)
            ++order;
        return order;
    }

    //==================================================================================================================
    /** Reads a signal between its samples as it would have been there: each reading is the samples around it weighed
        by a sinc, faded out over a set number of its crossings either side. Reading at a lower rate than the signal's
        own, only what that rate can hold is kept. */
    class Sinc
    {
    public:
        explicit Sinc (int crossings) : reach (crossings)
        {
            const auto bessel = [] (double x)
            {
                auto sum = 1.0, term = 1.0;
                for (int k = 1; k < 40; ++k)
                {
                    term *= (x / (2.0 * k)) * (x / (2.0 * k));
                    sum += term;
                }
                return sum;
            };

            constexpr auto beta = 9.0;
            table.resize ((size_t) (reach * perUnit + 2), 0.0f);

            for (int i = 0; i <= reach * perUnit; ++i)
            {
                const auto d = (double) i / perUnit;
                const auto along = d / reach;
                const auto fade = bessel (beta * std::sqrt (juce::jmax (0.0, 1.0 - along * along))) / bessel (beta);
                table[(size_t) i] = (float) ((d < 1.0e-9 ? 1.0 : std::sin (pi * d) / (pi * d)) * fade);
            }
        }

        /** The signal at a place between its samples, keeping only what's below this share (at most 1) of half its
            rate. Past its ends it's silent. */
        double at (const float* x, int size, double place, double share = 1.0) const noexcept
        {
            share = juce::jlimit (0.01, 1.0, share);
            const auto span = reach / share;
            const auto first = juce::jmax (0, (int) std::ceil (place - span));
            const auto last = juce::jmin (size - 1, (int) std::floor (place + span));
            const auto scale = share * perUnit;
            auto sum = 0.0;

            for (int n = first; n <= last; ++n)
            {
                const auto d = std::abs (place - n) * scale;
                const auto i = (int) d;
                const auto between = (float) (d - i);
                sum += (double) x[n] * (double) (table[(size_t) i] + between * (table[(size_t) i + 1] - table[(size_t) i]));
            }

            return sum * share;
        }

        double at (const std::vector<float>& x, double place, double share = 1.0) const noexcept
        {
            return at (x.data(), (int) x.size(), place, share);
        }

    private:
        static constexpr int perUnit = 256;
        const int reach;
        std::vector<float> table;
    };

    //==================================================================================================================
    /** The stretch being resynthesised, with a little of the sample either side of it for the analysis to look at,
        at the rate the analysis works at: the sample's own, or a whole fraction of it for one above 50 kHz, as
        nothing that high can go in a table. Times are in seconds from the start of the stretch. */
    struct Source
    {
        std::vector<float> x;
        double rate = 44100.0;
        double first = 0.0;                     // where the stretch starts in x, in samples (it may fall between two)
        double length = 0.0;                    // the stretch, in seconds
        float peak = 0.0f;                      // its loudest point

        double placeOf (double seconds) const noexcept      { return first + seconds * rate; }
        int numSamples() const noexcept                     { return (int) std::floor (length * rate + 1.0e-9); }
    };

    Source sourceFrom (const SampleAnalysis::Audio& audio, double start, double end, const Sinc& sinc)
    {
        Source source;
        const auto& samples = audio.samples;

        if (samples.empty() || audio.sampleRate <= 0.0)
            return source;

        start = juce::jlimit (0.0, audio.getLength(), start);
        end = juce::jlimit (start, audio.getLength(), end);

        constexpr auto margin = 0.35;           // seconds either side
        const auto divide = juce::jmax (1, (int) std::ceil (audio.sampleRate / 50000.0 - 1.0e-9));
        source.rate = audio.sampleRate / divide;
        source.length = end - start;

        const auto firstKept = juce::jmax (0, (int) std::floor ((start - margin) * source.rate));
        const auto lastKept = juce::jmin ((int) (samples.size() / (size_t) divide), (int) std::ceil ((end + margin) * source.rate) + 1);
        source.first = start * source.rate - firstKept;
        source.x.resize ((size_t) juce::jmax (0, lastKept - firstKept));

        if (divide == 1)
        {
            std::copy (samples.begin() + firstKept, samples.begin() + lastKept, source.x.begin());
        }
        else
        {
            for (size_t m = 0; m < source.x.size(); ++m)
                source.x[m] = (float) sinc.at (samples, (double) ((firstKept + (int) m) * divide), 0.92 / divide);
        }

        const auto from = juce::jlimit (0, (int) source.x.size(), (int) std::ceil (source.first));
        const auto to = juce::jlimit (from, (int) source.x.size(), from + source.numSamples());
        for (int n = from; n < to; ++n)
            source.peak = juce::jmax (source.peak, std::abs (source.x[(size_t) n]));

        return source;
    }

    /** The running total of a signal's squares, for how much there is of it between any two places at once. */
    std::vector<double> squaresOf (const std::vector<float>& x)
    {
        std::vector<double> total (x.size() + 1, 0.0);
        for (size_t n = 0; n < x.size(); ++n)
            total[n + 1] = total[n] + (double) x[n] * x[n];
        return total;
    }

    /** A running total read between its points, and held at its ends. */
    double totalAt (const std::vector<double>& total, double place) noexcept
    {
        const auto last = (double) (total.size() - 1);
        place = juce::jlimit (0.0, last, place);
        const auto i = juce::jmin ((size_t) place, total.size() - 2);
        return total[i] + (place - (double) i) * (total[i + 1] - total[i]);
    }

    //==================================================================================================================
    /** Where a replay's frequency track has got to through its cycles at each moment, and back: the track's exact
        sum, as a note replaying it adds it up. Before the start and after the end it carries on at the frequency
        the track has there. */
    struct PhaseMap
    {
        explicit PhaseMap (const Replay& r) : replay (r), phase ((size_t) r.numPoints(), 0.0)
        {
            for (size_t k = 0; k + 1 < phase.size(); ++k)
                phase[k + 1] = phase[k] + 0.5 * ((double) r.frequency[k] + (double) r.frequency[k + 1]) * r.step;
        }

        double total() const noexcept       { return phase.back(); }

        double at (double seconds) const noexcept
        {
            const auto& f = replay.frequency;

            if (seconds <= 0.0)
                return seconds * (double) f.front();

            if (seconds >= replay.length)
                return total() + (seconds - replay.length) * (double) f.back();

            const auto k = juce::jmin ((size_t) (seconds / replay.step), phase.size() - 2);
            const auto into = seconds - (double) k * replay.step;
            return phase[k] + (double) f[k] * into + ((double) f[k + 1] - (double) f[k]) * into * into / (2.0 * replay.step);
        }

        /** When a number of cycles has gone by. The hint is where the last answer was found, to look from. */
        double timeOf (double cycles, size_t& hint) const noexcept
        {
            const auto& f = replay.frequency;

            if (cycles <= 0.0)
                return cycles / (double) f.front();

            if (cycles >= total())
                return replay.length + (cycles - total()) / (double) f.back();

            hint = juce::jmin (hint, phase.size() - 2);
            while (hint > 0 && phase[hint] > cycles)
                --hint;
            while (hint + 2 < phase.size() && phase[hint + 1] <= cycles)
                ++hint;

            const auto beyond = cycles - phase[hint];
            const auto b = (double) f[hint];
            const auto a = ((double) f[hint + 1] - b) / (2.0 * replay.step);
            const auto root = std::sqrt (juce::jmax (0.0, b * b + 4.0 * a * beyond));
            return (double) hint * replay.step + (b + root > 0.0 ? 2.0 * beyond / (b + root) : 0.0);
        }

        const Replay& replay;
        std::vector<double> phase;
    };

    //==================================================================================================================
    // Finding the pitch: every lag at which the sound repeats, around each moment, and then the likeliest path
    // through them.

    /** A period the sound might have at some moment: how long, in seconds, and how badly it repeats after it, from 0
        (exactly) to 1 (not at all). */
    struct Candidate
    {
        double period, doubt;
    };

    /** The lags at which a signal repeats around a place in it, among those from a quarter to a half of a window:
        long enough to hold two to four of each cycle looked for, and no more, so a pitch that's moving fast isn't
        smeared. How badly it repeats at each lag is the difference between a window of it and the window that lag
        later, against how loud the two are (as YIN and its descendants measure it); every dip is a candidate. */
    void findRepeats (const std::vector<float>& s, const std::vector<double>& squares, double centre, int window,
                      double secondsPerSample, double shortest, double longest, Transform& transform,
                      std::vector<Candidate>& found)
    {
        const auto low = window / 4, high = window / 2;
        const auto size = (int) s.size();
        const auto from = (int) std::lround (centre - 0.6875 * window);     // so the two windows straddle the place
        const auto at = [&] (int n) { return n >= 0 && n < size ? s[(size_t) n] : 0.0f; };
        jassert (transform.size >= 4 * window);

        // How alike the first window is to each later one, for every lag at once.
        transform.clear();
        for (int j = 0; j < window; ++j)
            transform.in[(size_t) j] = { at (from + j), 0.0f };
        transform.forward();
        const auto first = transform.out;

        transform.clear();
        for (int j = 0; j < window + high + 2; ++j)
            transform.in[(size_t) j] = { at (from + j), 0.0f };
        transform.forward();

        for (size_t k = 0; k < first.size(); ++k)
            transform.in[k] = std::conj (first[k]) * transform.out[k];
        transform.back();

        const auto energy = [&] (int a, int b)
        {
            return squares[(size_t) juce::jlimit (0, size, b)] - squares[(size_t) juce::jlimit (0, size, a)];
        };

        const auto own = energy (from, from + window);
        std::vector<double> doubt ((size_t) (high - low + 2), 1.0);

        for (int lag = low; lag <= high + 1; ++lag)
        {
            const auto later = energy (from + lag, from + lag + window);
            const auto both = own + later;
            const auto apart = both - 2.0 * (double) transform.out[(size_t) lag].real();
            doubt[(size_t) (lag - low)] = both > 1.0e-12 ? juce::jlimit (0.0, 2.0, apart / both) : 1.0;
        }

        for (int lag = low + 1; lag <= high; ++lag)
        {
            const auto before = doubt[(size_t) (lag - 1 - low)], here = doubt[(size_t) (lag - low)], after = doubt[(size_t) (lag + 1 - low)];

            if (! (here < before && here <= after && here < 0.6))
                continue;

            // Between samples: where a parabola through the dip and its neighbours bottoms out.
            const auto curve = before - 2.0 * here + after;
            const auto shift = curve > 0.0 ? juce::jlimit (-0.5, 0.5, 0.5 * (before - after) / curve) : 0.0;
            const auto period = (lag + shift) * secondsPerSample;

            if (period >= shortest && period <= longest)
                found.push_back ({ period, juce::jmax (0.0, here - 0.25 * (before - after) * shift) });
        }
    }

    /** A sound's pitch, followed through it. */
    struct Pitch
    {
        double hop = 0.004;                     // seconds between its points
        std::vector<double> frequency;          // at each point, how often its cycles come, with the gaps where it had none filled in
        std::vector<int> holds;                 // at each point, how many times it repeats within one of those cycles
        bool found = false;                     // whether enough of the sound has a pitch to go by

        double at (double seconds) const noexcept
        {
            const auto place = juce::jlimit (0.0, (double) (frequency.size() - 1), seconds / hop);
            const auto i = juce::jmin ((size_t) place, frequency.size() - 2);
            return frequency[i] + (place - (double) i) * (frequency[i + 1] - frequency[i]);
        }

        int holdsAt (double seconds) const noexcept
        {
            return holds[(size_t) juce::jlimit (0, (int) holds.size() - 1, juce::roundToInt (seconds / hop))];
        }
    };

    Pitch trackPitch (const Source& source, const Sinc& sinc, Transforms& transforms)
    {
        Pitch pitch;
        const auto& x = source.x;
        const auto rate = source.rate;
        const auto numFrames = (int) std::floor (source.length / pitch.hop) + 1;

        if (numFrames < 2 || x.empty())
            return pitch;

        // The long lags are looked for in a copy of it at a quarter of the rate, where they're short again.
        constexpr int slower = 4;
        std::vector<float> quarter (x.size() / slower);
        for (size_t m = 0; m < quarter.size(); ++m)
            quarter[m] = (float) sinc.at (x, (double) (m * slower), 0.9 / slower);

        const auto squares = squaresOf (x), quarterSquares = squaresOf (quarter);
        const auto shortest = 1.0 / highestPitch, longest = 1.0 / lowestPitch;

        struct Frame
        {
            std::vector<Candidate> candidates;
            double energy = 0.0;
        };

        std::vector<Frame> frames ((size_t) numFrames);
        auto loudest = 0.0;

        for (int i = 0; i < numFrames; ++i)
        {
            auto& frame = frames[(size_t) i];
            const auto centre = source.placeOf (i * pitch.hop);
            const auto around = 0.005 * rate;
            frame.energy = (totalAt (squares, centre + around) - totalAt (squares, centre - around)) / (2.0 * around);
            loudest = juce::jmax (loudest, frame.energy);

            for (const auto window : { 64, 128, 256, 512 })
                findRepeats (x, squares, centre, window, 1.0 / rate, shortest, longest, transforms.get (orderFor (4 * window)), frame.candidates);

            for (const auto window : { 256, 512, 1024 })
                findRepeats (quarter, quarterSquares, centre / slower, window, slower / rate, shortest, longest,
                             transforms.get (orderFor (4 * window)), frame.candidates);
        }

        // A period that's two or three or more of a shorter one that repeats about as well is that one counted
        // twice over, so it's marked down. Then only the best few at each moment are kept.
        for (auto& frame : frames)
        {
            auto& candidates = frame.candidates;

            if (frame.energy < loudest * 1.0e-7)
                candidates.clear();             // silence has no pitch

            std::vector<double> penalties (candidates.size(), 0.0);

            for (size_t a = 0; a < candidates.size(); ++a)
                for (size_t b = 0; b < candidates.size(); ++b)
                {
                    const auto times = candidates[a].period / candidates[b].period;
                    const auto whole = std::round (times);

                    if (whole >= 2.0 && std::abs (times - whole) < 0.04 * whole && candidates[b].doubt <= candidates[a].doubt + 0.06)
                        penalties[a] = 0.1;
                }

            for (size_t a = 0; a < candidates.size(); ++a)
                candidates[a].doubt += penalties[a];

            std::sort (candidates.begin(), candidates.end(), [] (const Candidate& a, const Candidate& b) { return a.doubt < b.doubt; });
            if (candidates.size() > 6)
                candidates.resize (6);
        }

        // The likeliest path: at each moment one of its candidates or none, where staying on a pitch that glides
        // costs nothing, leaping costs by how far, and starting or stopping costs a little.
        constexpr auto noPitch = 0.3, startOrStop = 0.15, leap = 1.5, glide = 0.03;
        std::vector<std::vector<double>> cost ((size_t) numFrames);
        std::vector<std::vector<int>> cameFrom ((size_t) numFrames);

        for (int i = 0; i < numFrames; ++i)
        {
            const auto& now = frames[(size_t) i].candidates;
            const auto states = now.size() + 1;             // the last is having no pitch
            cost[(size_t) i].assign (states, 0.0);
            cameFrom[(size_t) i].assign (states, 0);

            for (size_t s = 0; s < states; ++s)
            {
                const auto own = s < now.size() ? now[s].doubt : noPitch;

                if (i == 0)
                {
                    cost[0][s] = own;
                    continue;
                }

                const auto& before = frames[(size_t) i - 1].candidates;
                auto best = std::numeric_limits<double>::max();
                auto bestFrom = 0;

                for (size_t p = 0; p <= before.size(); ++p)
                {
                    auto step = 0.0;

                    if (s < now.size() && p < before.size())
                        step = leap * juce::jmax (0.0, std::abs (std::log2 (now[s].period / before[p].period)) - glide);
                    else if ((s < now.size()) != (p < before.size()))
                        step = startOrStop;

                    if (const auto total = cost[(size_t) i - 1][p] + step; total < best)
                    {
                        best = total;
                        bestFrom = (int) p;
                    }
                }

                cost[(size_t) i][s] = best + own;
                cameFrom[(size_t) i][s] = bestFrom;
            }
        }

        std::vector<double> period ((size_t) numFrames, 0.0);
        {
            const auto& last = cost.back();
            auto state = (int) (std::min_element (last.begin(), last.end()) - last.begin());

            for (int i = numFrames - 1; i >= 0; --i)
            {
                const auto& now = frames[(size_t) i].candidates;
                if ((size_t) state < now.size())
                    period[(size_t) i] = now[(size_t) state].period;
                state = cameFrom[(size_t) i][(size_t) state];
            }
        }

        // Whether it's a pitched sound: most of it, by loudness, has a pitch.
        auto all = 0.0, pitched = 0.0, cycles = 0.0;

        for (int i = 0; i < numFrames; ++i)
        {
            const auto energy = frames[(size_t) i].energy;
            all += energy;

            if (period[(size_t) i] > 0.0)
            {
                pitched += energy;
                cycles += pitch.hop / period[(size_t) i];
            }
        }

        if (all <= 0.0 || pitched < 0.6 * all || cycles < 3.0)
            return pitch;

        // A pitch that leaps to a whole number of times what it was, or to one part in a whole number, is as likely the
        // same cycles counted another way as a new note: a voice that breaks, a bell whose low partials outlast its
        // high ones. Counted the longer way all through, the cycles carry on unbroken either side of the leap, each
        // holding a whole number of the shorter ones, and nothing's lost by it.
        pitch.holds.assign ((size_t) numFrames, 1);
        {
            constexpr auto near = 0.045, far = 0.4;         // how near a whole number, and how many octaves make a leap
            constexpr auto most = 48;
            auto last = -1;

            for (int i = 0; i < numFrames; ++i)
            {
                if (period[(size_t) i] <= 0.0)
                    continue;

                auto count = 1;

                if (last >= 0)
                {
                    const auto before = pitch.holds[(size_t) last];
                    const auto times = period[(size_t) last] * before / period[(size_t) i];     // against the cycles as counted so far
                    const auto whole = std::round (times), part = std::round (1.0 / times);
                    count = before;

                    if (std::abs (std::log2 (times / before)) > far)
                    {
                        if (whole >= 1.0 && whole <= most && std::abs (times / whole - 1.0) < near)
                        {
                            count = (int) whole;
                        }
                        else if (part >= 2.0 && std::abs (times * part - 1.0) < near)
                        {
                            // Longer than any before: every one before held this many of what it was counted as.
                            auto fits = true;
                            for (int j = 0; j <= last; ++j)
                                fits = fits && pitch.holds[(size_t) j] * (int) part <= most;

                            if (fits)
                            {
                                for (int j = 0; j <= last; ++j)
                                    pitch.holds[(size_t) j] *= (int) part;

                                count = 1;
                            }
                        }
                    }
                }

                pitch.holds[(size_t) i] = count;
                last = i;
            }
        }

        // Where it has no pitch, it's taken to slide from the pitch before to the pitch after.
        std::vector<double> logs ((size_t) numFrames, 0.0);
        auto lastVoiced = -1;

        for (int i = 0; i < numFrames; ++i)
        {
            if (period[(size_t) i] <= 0.0)
                continue;

            logs[(size_t) i] = -std::log (period[(size_t) i] * pitch.holds[(size_t) i]);

            for (int gap = lastVoiced + 1; gap < i; ++gap)
            {
                logs[(size_t) gap] = lastVoiced < 0 ? logs[(size_t) i]
                                                    : logs[(size_t) lastVoiced] + (logs[(size_t) i] - logs[(size_t) lastVoiced])
                                                                                    * (gap - lastVoiced) / (double) (i - lastVoiced);
                pitch.holds[(size_t) gap] = pitch.holds[(size_t) (lastVoiced < 0 || 2 * gap > lastVoiced + i ? i : lastVoiced)];
            }

            lastVoiced = i;
        }

        for (int gap = lastVoiced + 1; gap < numFrames; ++gap)
        {
            logs[(size_t) gap] = logs[(size_t) lastVoiced];
            pitch.holds[(size_t) gap] = pitch.holds[(size_t) lastVoiced];
        }

        // Stray points are taken out (each becomes the middle one of the five around it), and it's smoothed a little.
        const auto atFrame = [&] (const std::vector<double>& values, int i) { return values[(size_t) juce::jlimit (0, numFrames - 1, i)]; };
        std::vector<double> steadied ((size_t) numFrames);

        for (int i = 0; i < numFrames; ++i)
        {
            std::array<double, 5> around { atFrame (logs, i - 2), atFrame (logs, i - 1), atFrame (logs, i), atFrame (logs, i + 1), atFrame (logs, i + 2) };
            std::sort (around.begin(), around.end());
            steadied[(size_t) i] = around[2];
        }

        pitch.frequency.resize ((size_t) numFrames);
        for (int i = 0; i < numFrames; ++i)
            pitch.frequency[(size_t) i] = std::exp (0.25 * atFrame (steadied, i - 1) + 0.5 * atFrame (steadied, i) + 0.25 * atFrame (steadied, i + 1));

        pitch.found = true;
        return pitch;
    }

    //==================================================================================================================
    /** Lines each cycle up with the one before. Following the frequency track, the sound's read a cycle at a time,
        and each cycle's compared with the next: if the next one's wave comes a little late or early, the track was
        a little off there, and is put right. A few passes bring every cycle into step, which matters more than
        anything else to how the table sounds, as cycles out of step blur when they're averaged into a frame. Where
        two cycles are nothing alike (in noise, or silence) the track's left as it was. */
    void lockCycles (const Source& source, Replay& tracks, const Sinc& quick, Transforms& transforms)
    {
        for (int pass = 0; pass < 4; ++pass)
        {
            const PhaseMap map (tracks);
            const auto cycles = (int) std::floor (map.total());

            if (cycles < 3)
                return;

            const auto lowest = (double) *std::min_element (tracks.frequency.begin(), tracks.frequency.end());
            const auto points = juce::jlimit (32, 256, 1 << orderFor ((int) std::ceil (source.rate / lowest)));
            const auto harmonics = points / 2 - 1;

            // Each cycle's harmonics.
            auto& cycleTransform = transforms.get (orderFor (points));
            std::vector<Complex> spectra ((size_t) cycles * (size_t) harmonics);
            std::vector<double> energies ((size_t) cycles, 0.0);
            size_t hint = 0;

            for (int c = 0; c < cycles; ++c)
            {
                for (int j = 0; j < points; ++j)
                {
                    const auto time = map.timeOf (c + (double) j / points, hint);
                    const auto share = juce::jmin (1.0, points * (double) tracks.frequencyAt (time) / source.rate);
                    cycleTransform.in[(size_t) j] = { (float) quick.at (source.x, source.placeOf (time), share), 0.0f };
                }

                cycleTransform.forward();

                for (int h = 1; h <= harmonics; ++h)
                {
                    const auto value = cycleTransform.out[(size_t) h];
                    spectra[(size_t) c * (size_t) harmonics + (size_t) h - 1] = value;
                    energies[(size_t) c] += std::norm (value);
                }
            }

            // How far the next cycle's wave is from where this one's was, as a part of a cycle, at each join.
            constexpr int finer = 4;
            auto& lagTransform = transforms.get (orderFor (points * finer));
            const auto lags = lagTransform.size;
            std::vector<double> late ((size_t) cycles - 1, 0.0);

            for (int c = 0; c + 1 < cycles; ++c)
            {
                const auto* a = spectra.data() + (size_t) c * (size_t) harmonics;
                const auto* b = a + harmonics;
                lagTransform.clear();

                for (int h = 1; h <= harmonics; ++h)
                {
                    const auto cross = b[h - 1] * std::conj (a[h - 1]);
                    lagTransform.in[(size_t) h] = cross;
                    lagTransform.in[(size_t) (lags - h)] = std::conj (cross);
                }

                lagTransform.back();

                // The lag they're most alike at, within a quarter of a cycle either way.
                auto best = 0;
                for (int m = -lags / 4; m <= lags / 4; ++m)
                    if (lagTransform.out[(size_t) ((m + lags) % lags)].real() > lagTransform.out[(size_t) ((best + lags) % lags)].real())
                        best = m;

                // Then exactly, from how far each harmonic has turned, the strong ones counting most.
                const auto rough = (double) best / lags;
                auto turned = 0.0, weights = 0.0;
                Complex together;

                for (int h = 1; h <= harmonics; ++h)
                {
                    const auto cross = lagTransform.in[(size_t) h] * std::polar (1.0f, (float) (2.0 * pi * h * rough));
                    const auto weight = (double) std::abs (cross);
                    turned += weight * h * (double) std::arg (cross);
                    weights += weight * h * h;
                    together += cross;
                }

                const auto shift = rough - (weights > 0.0 ? turned / (2.0 * pi * weights) : 0.0);
                const auto alike = (double) std::abs (together) / std::sqrt (juce::jmax (1.0e-30, energies[(size_t) c] * energies[(size_t) c + 1]));
                const auto trust = juce::jlimit (0.0, 1.0, (alike - 0.3) / 0.4);
                late[(size_t) c] = juce::jlimit (-0.2, 0.2, shift) * trust * trust * (3.0 - 2.0 * trust);
            }

            // A stray one's taken out, as each becomes the middle one of the three around it.
            auto steadied = late;
            for (size_t c = 1; c + 1 < late.size(); ++c)
                steadied[c] = juce::jmax (juce::jmin (late[c - 1], late[c]), juce::jmin (juce::jmax (late[c - 1], late[c]), late[c + 1]));

            // A wave that comes late means cycles longer than the track has them: its frequency comes down there.
            auto furthest = 0.0;

            for (size_t k = 0; k < tracks.frequency.size(); ++k)
            {
                const auto place = juce::jlimit (0.0, (double) (steadied.size() - 1), map.phase[k] - 1.0);
                const auto i = juce::jmin ((size_t) place, steadied.size() - 2);
                const auto shift = steadied.size() < 2 ? steadied[0] : steadied[i] + (place - (double) i) * (steadied[i + 1] - steadied[i]);
                tracks.frequency[k] = (float) ((double) tracks.frequency[k] * (1.0 - shift));
                furthest = juce::jmax (furthest, std::abs (shift));
            }

            if (furthest < 2.0e-5)
                return;
        }
    }

    //==================================================================================================================
    /** How loud the sound is at each of the tracks' points: its strength over two of its cycles, averaged twice over
        a cycle's length each time, which leaves no ripple at the cycle's own rate for the waveforms to have to undo.
        The cycles are those of its pitch, or the slices one with no pitch is cut into: how often they come is given
        at each of the tracks' points. Either way the level moves slowly, and it has to. The waveforms are of the
        sound divided by it, and a level that wavers as fast as the sound itself would put into them, all the way
        up, what the sound never had: more than they can hold. It never falls quite to nothing, so the sound can
        be divided by it. */
    std::vector<float> levelOf (const Source& source, const Replay& tracks, const std::vector<float>& cycleRate)
    {
        const auto squares = squaresOf (source.x);
        const auto numPoints = tracks.numPoints();
        const auto slowest = juce::jmax (1.0e-3, (double) *std::min_element (cycleRate.begin(), cycleRate.end()));
        const auto spanAt = [&] (double seconds)
        {
            const auto place = juce::jlimit (0.0, (double) (numPoints - 1), seconds / tracks.step);
            const auto i = juce::jmin ((size_t) place, cycleRate.size() - 2);
            const auto frequency = (double) cycleRate[i] + (place - (double) i) * ((double) cycleRate[i + 1] - (double) cycleRate[i]);
            return 1.0 / juce::jmax (slowest, frequency);
        };

        // First over one span, at points finer than the tracks' own, reaching a little past both ends.
        const auto fine = tracks.step * 0.5;
        const auto reach = 0.75 / slowest;
        const auto before = (int) std::ceil (reach / fine);
        const auto count = 2 * before + 2 * (numPoints - 1) + 1;
        std::vector<double> once ((size_t) count + 1, 0.0);         // as a running total, to average again

        for (int i = 0; i < count; ++i)
        {
            const auto seconds = (i - before) * fine;
            const auto span = spanAt (seconds);
            const auto strength = (totalAt (squares, source.placeOf (seconds + 0.5 * span)) - totalAt (squares, source.placeOf (seconds - 0.5 * span)))
                                / (span * source.rate);
            once[(size_t) i + 1] = once[(size_t) i] + strength;
        }

        std::vector<float> level ((size_t) numPoints);
        auto loudest = 0.0;

        for (int k = 0; k < numPoints; ++k)
        {
            const auto seconds = k * tracks.step;
            const auto half = 0.5 * spanAt (seconds) / fine;         // in fine points
            const auto centre = seconds / fine + before + 0.5;
            const auto width = juce::jmax (1.0, 2.0 * half);
            const auto strength = (totalAt (once, centre + 0.5 * width) - totalAt (once, centre - 0.5 * width)) / width;
            level[(size_t) k] = (float) std::sqrt (juce::jmax (0.0, strength));
            loudest = juce::jmax (loudest, (double) level[(size_t) k]);
        }

        const auto floor = (float) juce::jmax (1.0e-9, loudest * 1.0e-4);
        for (auto& value : level)
            value = juce::jmax (floor, value);

        return level;
    }

    //==================================================================================================================
    /** The sound read at the same points of every cycle, by the frequency track, with its level divided out: the
        cycles laid end to end, every one the same length, so each point's values down the cycles are what one
        point of the table's frames has to follow. It reaches a few cycles past each end of the stretch, for looking
        at the cycles there. */
    struct Flat
    {
        int points = 0;                 // in each cycle
        int before = 0;                 // values before the start of the stretch
        int count = 0;                  // values within the stretch
        std::vector<float> value;       // the sound over its level

        // The values the frames are fitted to, counted from the start of the stretch: all those within it, and maybe
        // some either side, which go with frames before the table's first and after its last.
        int first = 0, last = 0;
        int extra = 0;                  // how many frames there are either side
        std::vector<float> knot;        // where each of those values is in the table, in frames (0 to 127 within the stretch)

        float knotOf (int n) const noexcept     { return knot[(size_t) (n - first)]; }

        static constexpr int margin = 3;        // cycles either side
    };

    Flat flatten (const Source& source, const Replay& tracks, const PhaseMap& map, const Sinc& sinc, int points)
    {
        Flat flat;
        flat.points = points;
        flat.before = Flat::margin * points;
        flat.count = (int) std::floor (map.total() * points);
        flat.value.resize ((size_t) (flat.before + flat.count + (Flat::margin + 1) * points));
        size_t hint = 0;

        for (size_t n = 0; n < flat.value.size(); ++n)
        {
            const auto time = map.timeOf ((double) ((int) n - flat.before) / points, hint);
            const auto now = tracks.at (time);
            const auto share = juce::jmin (1.0, points * (double) now.frequency / source.rate);
            flat.value[n] = (float) (sinc.at (source.x, source.placeOf (time), share) / (double) now.level);
        }

        return flat;
    }

    /** Where each value is in the table, by the position track as a replay reads it.

        With every cycle kept, the values a cycle or so either side of the stretch are placed too, carrying on at the
        same rate before the table's first frame and after its last, for frames out there to be fitted to. Without
        them the table's end frames have nothing to go by for the part of their cycle that falls outside the
        stretch, and whatever's made up for it doesn't join on to the part that was measured: a step in the
        waveform, which takes every harmonic there is to make, more than the waveform has. */
    void placeInTable (Flat& flat, const Replay& tracks, const PhaseMap& map, bool beyond)
    {
        const auto each = (numKnots - 1) / (map.total() * flat.points);        // frames to a value
        flat.first = 0;
        flat.last = flat.count;
        flat.extra = 0;

        if (beyond)
        {
            flat.extra = (int) std::ceil ((numKnots - 1) / map.total()) + 2;
            const auto reach = (int) std::ceil (flat.extra / each);
            flat.first = -juce::jmin (flat.before, reach);
            flat.last = flat.count + juce::jmin ((int) flat.value.size() - flat.before - flat.count, reach);
        }

        flat.knot.resize ((size_t) (flat.last - flat.first));
        size_t hint = 0;

        for (int n = flat.first; n < flat.last; ++n)
            flat.knot[(size_t) (n - flat.first)] = n >= 0 && n < flat.count ? tracks.at (map.timeOf ((double) n / flat.points, hint)).position * (float) (numKnots - 1)
                                                                             : (float) (n * each);
    }

    //==================================================================================================================
    /** What each cycle of the flattened sound holds: each harmonic, how strong it is, and how much there is midway
        between each harmonic and the next, which is noise. Each is taken from four cycles around it, faded in and
        out, so that a steady harmonic shows at its own place and nowhere between (as Jackson and Shadle's
        pitch-scaled analysis has it). */
    struct CycleSpectra
    {
        int cycles = 0, harmonics = 0;
        std::vector<Complex> harmonic;          // [cycle][h - 1]: harmonic h, as the wave 2 Re (c e^(i h theta))
        std::vector<float> between;             // [cycle][h]: the power midway between harmonics h and h + 1, as transformed

        const Complex* of (int cycle) const noexcept        { return harmonic.data() + (size_t) cycle * (size_t) harmonics; }
        const float* betweenOf (int cycle) const noexcept   { return between.data() + (size_t) cycle * (size_t) harmonics; }

        /** The noise there'd be at a harmonic's own place, going by the noise either side of it, in the harmonics'
            own measure. */
        float noiseAt (int cycle, int h, int points) const noexcept
        {
            const auto* around = betweenOf (cycle);
            const auto mean = h < harmonics ? 0.5f * (around[h - 1] + around[h]) : around[h - 1];
            return mean / (4.0f * (float) points * (float) points);
        }
    };

    CycleSpectra spectraOf (const Flat& flat, Transforms& transforms)
    {
        CycleSpectra spectra;
        const auto points = flat.points;
        spectra.cycles = (flat.count + points - 1) / points;
        spectra.harmonics = points / 2 - 1;
        spectra.harmonic.resize ((size_t) spectra.cycles * (size_t) spectra.harmonics);
        spectra.between.resize ((size_t) spectra.cycles * (size_t) spectra.harmonics);

        const auto span = 4 * points;
        auto& transform = transforms.get (orderFor (span));
        std::vector<float> fade ((size_t) span);
        for (int i = 0; i < span; ++i)
            fade[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * i / span));

        for (int c = 0; c < spectra.cycles; ++c)
        {
            // Four cycles, centred on the middle of this one.
            const auto from = flat.before + c * points + points / 2 - span / 2;

            for (int i = 0; i < span; ++i)
            {
                const auto n = from + i;
                transform.in[(size_t) i] = { n >= 0 && n < (int) flat.value.size() ? flat.value[(size_t) n] * fade[(size_t) i] : 0.0f, 0.0f };
            }

            transform.forward();
            auto* harmonic = spectra.harmonic.data() + (size_t) c * (size_t) spectra.harmonics;
            auto* between = spectra.between.data() + (size_t) c * (size_t) spectra.harmonics;

            // Turned back to the phase it has at the start of its own cycle (the four cycles start a cycle and a half before it).
            for (int h = 1; h <= spectra.harmonics; ++h)
            {
                const auto turn = (h % 2 == 0) ? 1.0f : -1.0f;      // e^(i h 3 pi)
                harmonic[h - 1] = transform.out[(size_t) (4 * h)] * (turn / (2.0f * (float) points));
                between[h - 1] = std::norm (transform.out[(size_t) (4 * h - 2)]);
            }
        }

        return spectra;
    }

    //==================================================================================================================
    /** Places the table's frames through a sound with more cycles than frames: closer together where its tone is
        changing fastest and it's loud, further apart where it's steady or quiet, but never more than one to a
        cycle, nor too few anywhere. What's gone by is how badly a cycle is guessed from the cycles a frame's width
        either side of it. Fills in the position track. */
    void placeFrames (Replay& tracks, const PhaseMap& map, const CycleSpectra& spectra)
    {
        const auto total = map.total();
        const auto cycles = spectra.cycles;
        const auto usual = (numKnots - 1) / total;              // frames to a cycle, were they evenly spread
        constexpr auto closest = 1.5;                           // frames to a cycle where they're closest: enough to keep each whole
        const auto gap = juce::jmax (1, juce::roundToInt (0.5 / usual));
        std::vector<double> change ((size_t) cycles, 0.0);
        size_t hint = 0;
        auto most = 0.0;

        for (int c = 0; c < cycles; ++c)
        {
            const auto* here = spectra.of (c);
            const auto* before = spectra.of (juce::jmax (0, c - gap));
            const auto* after = spectra.of (juce::jmin (cycles - 1, c + gap));
            auto sum = 0.0;

            for (int h = 0; h < spectra.harmonics; ++h)
                sum += (double) std::norm (here[h] - 0.5f * (before[h] + after[h]));

            const auto level = (double) tracks.at (map.timeOf (c + 0.5, hint)).level;
            change[(size_t) c] = sum * level * level;
        }

        // Smoothed over a frame's width, so one odd cycle doesn't pull the frames to it.
        std::vector<double> running ((size_t) cycles + 1, 0.0);
        for (int c = 0; c < cycles; ++c)
            running[(size_t) c + 1] = running[(size_t) c] + change[(size_t) c];

        std::vector<double> weight ((size_t) cycles);
        for (int c = 0; c < cycles; ++c)
        {
            const auto from = juce::jmax (0, c - gap), to = juce::jmin (cycles, c + gap + 1);
            weight[(size_t) c] = (running[(size_t) to] - running[(size_t) from]) / (to - from);
            most = juce::jmax (most, weight[(size_t) c]);
        }

        // Frames spread to make the least error overall are as dense as the fifth root of the error they'd leave.
        for (auto& value : weight)
            value = std::pow (value + 1.0e-4 * most + 1.0e-30, 0.2);

        // How much of each cycle counts: the last may be part of one.
        const auto share = [&] (int c) { return juce::jlimit (0.0, 1.0, total - c); };
        const auto fewest = 0.35 * usual;
        const auto framesAt = [&] (double scale)
        {
            auto sum = 0.0;
            for (int c = 0; c < cycles; ++c)
                sum += share (c) * juce::jlimit (fewest, closest, scale * weight[(size_t) c]);
            return sum;
        };

        auto low = 0.0, high = 1.0;
        while (framesAt (high) < numKnots - 1 && high < 1.0e30)
            high *= 2.0;

        for (int i = 0; i < 80; ++i)
        {
            const auto middle = 0.5 * (low + high);
            (framesAt (middle) < numKnots - 1 ? low : high) = middle;
        }

        std::vector<double> through ((size_t) cycles + 1, 0.0);
        for (int c = 0; c < cycles; ++c)
            through[(size_t) c + 1] = through[(size_t) c] + juce::jlimit (fewest, closest, high * weight[(size_t) c]);

        const auto all = totalAt (through, total);

        for (size_t k = 0; k < tracks.position.size(); ++k)
            tracks.position[k] = (float) juce::jlimit (0.0, 1.0, totalAt (through, map.phase[k]) / all);

        tracks.position.front() = 0.0f;
        tracks.position.back() = 1.0f;
    }

    //==================================================================================================================
    /** The table's frames, in the flattened sound's own points: for each point of the cycle, the 128 values that,
        joined by straight lines and read wherever the position track is as each cycle goes by, come nearest to
        that point's values down all the cycles. With no more cycles than frames, they go through every value; with
        more, each frame is the best average of the cycles around it. A very little weight on neighbouring frames
        being alike decides the frames that fall between two cycles. (Any frames either side of the table's own are
        fitted along with them, and left out of what's given back.) */
    std::vector<float> fitFrames (const Flat& flat, double alike)
    {
        const auto points = flat.points;
        const auto knots = numKnots + 2 * flat.extra;
        const auto size = (size_t) points * (size_t) knots;
        constexpr auto least = 1.0e-12;
        std::vector<double> diagonal (size, least), beside (size, 0.0), right (size, 0.0);

        for (int n = flat.first; n < flat.last; ++n)
        {
            const auto place = juce::jlimit (0.0f, (float) (knots - 1), flat.knotOf (n) + (float) flat.extra);
            const auto k = juce::jmin ((int) place, knots - 2);
            const auto far = (double) (place - (float) k), near = 1.0 - far;
            const auto value = (double) flat.value[(size_t) (flat.before + n)];
            const auto at = (size_t) (((n % points) + points) % points) * (size_t) knots + (size_t) k;

            diagonal[at] += near * near;
            diagonal[at + 1] += far * far;
            beside[at] += near * far;
            right[at] += near * value;
            right[at + 1] += far * value;
        }

        std::vector<float> frames ((size_t) points * (size_t) numKnots);
        std::vector<double> upper ((size_t) knots), solved ((size_t) knots);

        for (int j = 0; j < points; ++j)
        {
            auto* d = diagonal.data() + (size_t) j * (size_t) knots;
            auto* b = beside.data() + (size_t) j * (size_t) knots;
            auto* r = right.data() + (size_t) j * (size_t) knots;

            for (int k = 0; k + 1 < knots; ++k)
            {
                d[k] += alike;
                d[k + 1] += alike;
                b[k] -= alike;
            }

            // Solved down the frames and back up.
            upper[0] = b[0] / d[0];
            solved[0] = r[0] / d[0];

            for (size_t k = 1; k < (size_t) knots; ++k)
            {
                const auto pivot = d[k] - b[k - 1] * upper[k - 1];
                upper[k] = b[k] / pivot;
                solved[k] = (r[k] - b[k - 1] * solved[k - 1]) / pivot;
            }

            for (int k = knots - 2; k >= 0; --k)
                solved[(size_t) k] -= upper[(size_t) k] * solved[(size_t) k + 1];

            for (int k = 0; k < numKnots; ++k)
                frames[(size_t) k * (size_t) points + (size_t) j] = (float) solved[(size_t) (k + flat.extra)];
        }

        return frames;
    }

    //==================================================================================================================
    /** A replay's noise, gathered as it's measured: how much there is in each hertz, at some frequency, at some
        moment. What lands in the same band at the same step is averaged. */
    struct NoiseGathered
    {
        NoiseGathered (double length, double stepToUse)
            : step (stepToUse), frames ((int) std::ceil (length / stepToUse) + 1),
              sum ((size_t) frames * Replay::numBands, 0.0), count ((size_t) frames * Replay::numBands, 0.0),
              looked ((size_t) frames, false)
        {
        }

        int frameAt (double seconds) const noexcept     { return juce::jlimit (0, frames - 1, juce::roundToInt (seconds / step)); }

        /** Says a moment's been looked at, whether or not any noise was found there: a step never looked at takes
            what its neighbours found. */
        void look (double seconds)                      { looked[(size_t) frameAt (seconds)] = true; }

        void add (double seconds, double hertz, double powerPerHertz)
        {
            const auto band = juce::roundToInt (Replay::bandOf (hertz));

            if (band >= Replay::numBands || band < -2)
                return;

            const auto at = (size_t) frameAt (seconds) * Replay::numBands + (size_t) juce::jmax (0, band);
            sum[at] += powerPerHertz;
            count[at] += 1.0;
            look (seconds);
        }

        /** As a replay keeps it, with every figure multiplied by scale, or nothing if there's none to speak of. A band
            nothing landed in, between two that something did, is given what lies between theirs; one below or above
            all of them has none. */
        std::vector<juce::uint8> finish (double scale) const
        {
            constexpr auto bands = (size_t) Replay::numBands;
            std::vector<double> power ((size_t) frames * bands, 0.0);

            for (int f = 0; f < frames; ++f)
            {
                auto* row = power.data() + (size_t) f * bands;
                const auto* sums = sum.data() + (size_t) f * bands;
                const auto* counts = count.data() + (size_t) f * bands;
                auto last = -1;

                for (int b = 0; b < Replay::numBands; ++b)
                {
                    if (counts[b] <= 0.0)
                        continue;

                    row[b] = sums[b] / counts[b];

                    for (int gap = last + 1; gap < b && last >= 0; ++gap)
                        row[gap] = row[last] * std::pow (row[b] / juce::jmax (1.0e-30, row[last]), (gap - last) / (double) (b - last));

                    last = b;
                }
            }

            // A step that was never looked at takes the nearest one's.
            auto seen = looked;

            for (int f = 1; f < frames; ++f)
                if (! seen[(size_t) f] && seen[(size_t) f - 1])
                {
                    std::copy_n (power.begin() + (std::ptrdiff_t) ((size_t) (f - 1) * bands), bands, power.begin() + (std::ptrdiff_t) ((size_t) f * bands));
                    seen[(size_t) f] = true;
                }

            for (int f = frames - 2; f >= 0; --f)
                if (! seen[(size_t) f] && seen[(size_t) f + 1])
                {
                    std::copy_n (power.begin() + (std::ptrdiff_t) ((size_t) (f + 1) * bands), bands, power.begin() + (std::ptrdiff_t) ((size_t) f * bands));
                    seen[(size_t) f] = true;
                }

            // Smoothed a little from step to step.
            std::vector<juce::uint8> kept ((size_t) frames * bands, 0);
            auto any = false;

            for (int f = 0; f < frames; ++f)
                for (size_t b = 0; b < bands; ++b)
                {
                    const auto before = power[(size_t) juce::jmax (0, f - 1) * bands + b], after = power[(size_t) juce::jmin (frames - 1, f + 1) * bands + b];
                    const auto smoothed = (0.25 * before + 0.5 * power[(size_t) f * bands + b] + 0.25 * after) * scale;
                    kept[(size_t) f * bands + b] = smoothed > 1.0e-13 ? Replay::toNoiseStep (smoothed) : (juce::uint8) 0;
                    any = any || kept[(size_t) f * bands + b] != 0;
                }

            return any ? kept : std::vector<juce::uint8>();
        }

        const double step;
        const int frames;
        std::vector<double> sum, count;
        std::vector<bool> looked;
    };

    /** How long a step of the noise is, for a stretch: about 5 milliseconds, longer for a long stretch. */
    double noiseStepFor (double length)     { return juce::jmax (0.005, length / 1500.0); }

    //==================================================================================================================
    /** The stretch itself, sample by sample at the analysis's rate, from its start. */
    std::vector<float> stretchFrom (const Source& source, const Sinc& sinc)
    {
        std::vector<float> stretch ((size_t) source.numSamples());
        const auto whole = std::abs (source.first - std::round (source.first)) < 1.0e-6;

        for (size_t n = 0; n < stretch.size(); ++n)
        {
            const auto place = source.first + (double) n;
            stretch[n] = whole ? source.x[(size_t) juce::jlimit (0, (int) source.x.size() - 1, (int) std::lround (place))]
                               : (float) sinc.at (source.x, place);
        }

        return stretch;
    }

    /** How far apart two sounds' loudness is in each band of frequency at each moment, against how loud the first
        is, over the whole of them: 0 for the same, about 1 for nothing alike. */
    double bandDistance (const std::vector<float>& a, const std::vector<float>& b, double rate, int order, double bandsToOctave, int together, Transforms& transforms)
    {
        auto& transform = transforms.get (order);
        const auto size = transform.size, hop = size / 4;
        const auto length = (int) juce::jmax (a.size(), b.size());
        const auto frames = length / hop + 1;

        // Which band each bin is in: from 40 Hz up, and everything below with the lowest. Nothing above what a
        // table keeps is counted.
        const auto top = juce::jmin (size / 2, (int) std::floor (highestKept * size / rate));
        std::vector<int> bandOf ((size_t) size / 2 + 1, 0);
        auto bands = 1;
        for (int k = 1; k <= top; ++k)
        {
            bandOf[(size_t) k] = juce::jmax (0, (int) std::floor (bandsToOctave * std::log2 (juce::jmax (1.0e-9, k * rate / size) / 40.0)));
            bands = juce::jmax (bands, bandOf[(size_t) k] + 1);
        }

        std::vector<float> fade ((size_t) size);
        for (int i = 0; i < size; ++i)
            fade[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * i / size));

        const auto energies = [&] (const std::vector<float>& x)
        {
            std::vector<double> energy ((size_t) frames * (size_t) bands, 0.0);

            for (int m = 0; m < frames; ++m)
            {
                const auto from = m * hop - size / 2;
                for (int i = 0; i < size; ++i)
                {
                    const auto n = from + i;
                    transform.in[(size_t) i] = { n >= 0 && n < (int) x.size() ? x[(size_t) n] * fade[(size_t) i] : 0.0f, 0.0f };
                }

                transform.forward();
                for (int k = 1; k <= top; ++k)
                    energy[(size_t) m * (size_t) bands + (size_t) bandOf[(size_t) k]] += (double) std::norm (transform.out[(size_t) k]);
            }

            return energy;
        };

        const auto first = energies (a), second = energies (b);
        auto apart = 0.0, all = 0.0;

        // A few moments at a time, so noise made afresh, which never matches bin for bin, evens out; and nothing's
        // counted of a difference under a tenth (not quite a decibel), which is about the least the ear can tell
        // and about what's left of that unevenness.
        constexpr auto unheard = 0.1;

        for (int m = 0; m < frames; ++m)
            for (int band = 0; band < bands; ++band)
            {
                auto energyA = 0.0, energyB = 0.0;

                for (int i = 0; i < together; ++i)
                {
                    const auto at = (size_t) juce::jmin (frames - 1, m + i) * (size_t) bands + (size_t) band;
                    energyA += first[at];
                    energyB += second[at];
                }

                const auto loudA = std::sqrt (energyA), loudB = std::sqrt (energyB);
                const auto counted = juce::jmax (0.0, std::abs (loudA - loudB) - unheard * juce::jmax (loudA, loudB));
                apart += counted * counted;
                all += loudA * loudA;
            }

        return all > 0.0 ? std::sqrt (apart / all) : (apart > 0.0 ? 1.0 : 0.0);
    }
}

//======================================================================================================================
double closeness (const std::vector<float>& original, const std::vector<float>& copy, double sampleRate)
{
    if (original.empty() || sampleRate <= 0.0)
        return 0.0;

    Transforms transforms;

    // Finely in pitch (windows of about 40 milliseconds, bands a third of an octave wide), and finely in time (about
    // 5 milliseconds, bands an octave wide).
    const auto longOrder = orderFor ((int) (sampleRate * 0.04)), shortOrder = orderFor ((int) (sampleRate * 0.005));
    const auto inPitch = bandDistance (original, copy, sampleRate, longOrder, 3.0, 2, transforms);
    const auto inTime = bandDistance (original, copy, sampleRate, shortOrder, 1.0, 4, transforms);
    return juce::jlimit (0.0, 1.0, 1.0 - std::sqrt (0.5 * (inPitch * inPitch + inTime * inTime)));
}

std::vector<float> stretchOf (const SampleAnalysis::Audio& audio, double start, double end, double& sampleRate)
{
    const Sinc sinc (24);
    const auto source = sourceFrom (audio, start, end, sinc);
    sampleRate = source.rate;
    auto stretch = stretchFrom (source, sinc);

    if (source.peak > 0.0f)
        for (auto& value : stretch)
            value /= source.peak;

    return stretch;
}

//======================================================================================================================
namespace
{
    /** What every way of cutting the sound into cycles goes by. */
    struct Ground
    {
        Source source;
        Replay tracks;                  // its length, step and level as measured: the table's own height isn't in it yet
        std::vector<float> pitch;       // its pitch at each of the tracks' points, or none if it has none to follow
        std::vector<int> holds;         // how many of its cycles are best counted as one, at each point
        double typical = 0.0;           // its typical pitch
        std::vector<float> stretch;     // the stretch itself, its loudest point at 1, to compare a replay with
    };

    /** The frequency with half the sound's loudness below it. */
    double typicalOf (const std::vector<float>& frequency, const std::vector<float>& level)
    {
        std::vector<std::pair<float, double>> heard (frequency.size());
        auto all = 0.0;

        for (size_t k = 0; k < frequency.size(); ++k)
        {
            heard[k] = { frequency[k], (double) level[k] * level[k] };
            all += heard[k].second;
        }

        std::sort (heard.begin(), heard.end());
        auto below = 0.0;

        for (const auto& [hertz, loudness] : heard)
        {
            below += loudness;
            if (below >= 0.5 * all)
                return (double) hertz;
        }

        return (double) heard.back().first;
    }

    /** Makes the table for one way of cutting the sound into cycles: how often they come, at each of the tracks'
        points, and whether they're cycles of its pitch or slices. */
    Result build (const Ground& ground, std::vector<float> frequency, bool pitched, const Options& options,
                  const Sinc& sinc, Transforms& transforms)
    {
        Result result;
        const auto& source = ground.source;
        auto replay = std::make_shared<Replay> (ground.tracks);
        auto& tracks = *replay;
        tracks.frequency = std::move (frequency);
        tracks.position.assign (tracks.frequency.size(), 0.0f);
        tracks.pitched = pitched;

        // Slices have a level of their own: there's no pitch for it to go by, so it goes by them.
        if (! pitched)
            tracks.level = levelOf (source, tracks, tracks.frequency);

        const auto measured = tracks.level;
        tracks.centre = typicalOf (tracks.frequency, measured);
        tracks.rootNote = 60;

        // Every cycle read at the same points: enough of them for everything the sample holds at its slowest.
        const PhaseMap map (tracks);
        const auto cycles = map.total();
        const auto lowest = (double) *std::min_element (tracks.frequency.begin(), tracks.frequency.end());
        const auto points = juce::jlimit (64, cyclePoints, 1 << orderFor ((int) std::ceil (2.0 * source.rate / lowest)));
        const auto harmonics = points / 2 - 1;
        const auto top = juce::jmin (source.rate * 0.5, highestKept);

        if (cycles < 1.0)
            return result;

        auto flat = flatten (source, tracks, map, sinc, points);
        const auto sparse = pitched && cycles > cyclesKeptWhole * 1.0001;
        result.cycles = cycles;
        result.whole = ! sparse;
        result.held = juce::jmin (top, harmonics * lowest);

        // Where the frames go: evenly through the cycles when they're all kept, and otherwise wherever the tone
        // changes most.
        CycleSpectra spectra;

        if (sparse)
        {
            spectra = spectraOf (flat, transforms);
            placeFrames (tracks, map, spectra);
        }
        else
        {
            for (size_t k = 0; k < tracks.position.size(); ++k)
                tracks.position[k] = (float) juce::jlimit (0.0, 1.0, map.phase[k] / cycles);

            tracks.position.back() = 1.0f;
        }

        placeInTable (flat, tracks, map, ! sparse);
        const auto frames = fitFrames (flat, sparse ? 1.0e-3 : 1.0e-8);

        // When each frame comes by, for what its cycle can hold then.
        std::array<double, numKnots> frameTime {};
        {
            size_t k = 0;
            for (int frame = 0; frame < numKnots; ++frame)
            {
                const auto target = (float) frame / (float) (numKnots - 1);
                while (k + 2 < tracks.position.size() && tracks.position[k + 1] < target)
                    ++k;

                const auto rise = tracks.position[k + 1] - tracks.position[k];
                const auto along = rise > 0.0f ? juce::jlimit (0.0f, 1.0f, (target - tracks.position[k]) / rise) : 0.0f;
                frameTime[(size_t) frame] = ((double) k + (double) along) * tracks.step;
            }
        }

        // With more cycles than frames: how strong each harmonic was around each frame, and how much noise lay under it.
        std::vector<double> strength, under, cyclesAt;
        size_t hint = 0;

        if (sparse)
        {
            strength.assign ((size_t) numKnots * (size_t) harmonics, 0.0);
            under.assign ((size_t) numKnots * (size_t) harmonics, 0.0);
            cyclesAt.assign ((size_t) numKnots, 0.0);

            for (int c = 0; c < spectra.cycles; ++c)
            {
                const auto time = map.timeOf (c + 0.5, hint);

                if (time > tracks.length)
                    break;

                const auto place = juce::jlimit (0.0f, (float) (numKnots - 1), tracks.at (time).position * (float) (numKnots - 1));
                const auto k = juce::jmin ((int) place, numKnots - 2);
                const auto far = (double) (place - (float) k);
                const auto* harmonic = spectra.of (c);

                for (const auto& [frame, weight] : { std::pair (k, 1.0 - far), std::pair (k + 1, far) })
                {
                    cyclesAt[(size_t) frame] += weight;
                    auto* s = strength.data() + (size_t) frame * (size_t) harmonics;
                    auto* u = under.data() + (size_t) frame * (size_t) harmonics;

                    for (int h = 1; h <= harmonics; ++h)
                    {
                        s[h - 1] += weight * (double) std::norm (harmonic[h - 1]);
                        u[h - 1] += weight * (double) spectra.noiseAt (c, h, points);
                    }
                }
            }
        }

        // Each frame as a cycle of the table: only the harmonics the sample could have had there, each brought back up
        // to the strength it had where averaging has worn it down (or down to nothing where it was only ever noise).
        Wavetables::Sampled& table = result.table;
        table.cycles.resize ((size_t) numKnots);
        table.gains.assign ((size_t) numKnots, 0.0f);
        auto& toHarmonics = transforms.get (orderFor (points));
        auto& toCycle = transforms.get (orderFor (cyclePoints));
        std::vector<double> loudnessOf ((size_t) harmonics + 1, 0.0);       // each harmonic's, over the whole sound
        auto tallest = 0.0f;

        for (int frame = 0; frame < numKnots; ++frame)
        {
            for (int j = 0; j < points; ++j)
                toHarmonics.in[(size_t) j] = { frames[(size_t) frame * (size_t) points + (size_t) j], 0.0f };

            toHarmonics.forward();
            toCycle.clear();

            // The middle the wave sits about: whatever of the sample is slower than its cycles.
            toCycle.in[0] = { toHarmonics.out[0].real() * (float) cyclePoints / (float) points, 0.0f };

            // No harmonic that would be above the top at any moment the frame's heard: its cycles may get quicker
            // between it and the frames either side.
            const auto now = tracks.at (frameTime[(size_t) frame]);
            auto quickest = (double) now.frequency;
            {
                const auto from = frameTime[(size_t) juce::jmax (0, frame - 1)], to = frameTime[(size_t) juce::jmin (numKnots - 1, frame + 1)];
                const auto last = (int) tracks.frequency.size() - 1;

                for (auto k = juce::jlimit (0, last, (int) std::floor (from / tracks.step)); k <= juce::jlimit (0, last, (int) std::ceil (to / tracks.step)); ++k)
                    quickest = juce::jmax (quickest, (double) tracks.frequency[(size_t) k]);
            }

            const auto kept = juce::jmin (harmonics, cyclePoints / 2 - 1, (int) std::floor (top / quickest));
            const auto spare = sparse && cyclesAt[(size_t) frame] > 1.0 ? 1.0 - 1.0 / cyclesAt[(size_t) frame] : 0.0;

            for (int h = 1; h <= kept; ++h)
            {
                auto value = toHarmonics.out[(size_t) h] / (float) points;

                if (spare > 0.0)
                {
                    const auto at = (size_t) frame * (size_t) harmonics + (size_t) h - 1;
                    const auto had = juce::jmax (0.0, strength[at] - under[at]) / cyclesAt[(size_t) frame];
                    const auto has = (double) std::norm (value);

                    if (has > 1.0e-24)
                        value *= (float) std::pow (juce::jlimit (0.01, 8.0, std::sqrt (had / has)), spare);
                }

                loudnessOf[(size_t) h] += (double) std::norm (value) * (double) now.level * (double) now.level;
                value *= (float) cyclePoints;
                toCycle.in[(size_t) h] = value;
                toCycle.in[(size_t) (cyclePoints - h)] = std::conj (value);
            }

            toCycle.back();
            auto& cycle = table.cycles[(size_t) frame];
            auto peak = 0.0f;

            for (int n = 0; n < cyclePoints; ++n)
            {
                cycle[(size_t) n] = toCycle.out[(size_t) n].real();
                peak = juce::jmax (peak, std::abs (cycle[(size_t) n]));
            }

            table.gains[(size_t) frame] = peak;
            tallest = juce::jmax (tallest, peak);

            if (peak > 1.0e-12f)
                for (auto& value : cycle)
                    value /= peak;
            else
                cycle.fill (0.0f);
        }

        if (! (tallest > 1.0e-9f))
        {
            result.table = {};
            return result;
        }

        // The tallest frame stands at 1, and the level track takes up the difference, so that the table at its level is
        // the sample with its loudest point at 1.
        for (auto& gain : table.gains)
            gain /= tallest;

        for (auto& level : tracks.level)
            level *= tallest / source.peak;

        // The key that plays it as it was: for a pitched sound, the note nearest its pitch. That's the rate its cycles
        // come at, all but always. But a bell's partials only come round together at a far lower rate than anyone
        // would hear as its pitch, with nothing sounding anywhere near that low: then it's the lowest harmonic of
        // that rate that there's much of. (A waveform that holds several cycles has the pitch as a harmonic too.)
        if (pitched)
        {
            auto all = 0.0;
            for (const auto loudness : loudnessOf)
                all += loudness;

            const auto each = juce::jlimit (1, harmonics, juce::roundToInt (ground.typical / tracks.centre));
            const auto strong = [&] (int h) { return loudnessOf[(size_t) h] >= 0.02 * all; };
            auto first = each;

            while (first + each <= harmonics && ! strong (first))
                first += each;

            if (strong (first))
            {
                // A weak first harmonic gives itself away by the strong ones being closer together than the
                // lowest of them is high.
                auto next = first + each;
                while (next + each <= harmonics && ! strong (next))
                    next += each;

                if (first > each && next <= harmonics && strong (next) && next - first < first)
                    first = each;
            }
            else
            {
                first = each;
            }

            result.pitch = first * tracks.centre;
            tracks.rootNote = juce::jlimit (0, 127, juce::roundToInt (69.0 + 12.0 * std::log2 (result.pitch / 440.0)));
            tracks.cycles = first;
        }

        if (juce::isPositiveAndBelow (options.rootNote, 128))
            tracks.rootNote = options.rootNote;

        // The noise: whatever of the sound the waveforms don't hold, measured against its level as they are.
        {
            NoiseGathered noise (tracks.length, noiseStepFor (tracks.length));

            // Averaged over many cycles, the waveforms hold what repeats: the rest lies midway between the harmonics.
            // Below the lowest harmonic there's no telling it apart, so it's taken to carry on down for an octave.
            if (sparse)
            {
                hint = 0;

                for (int c = 0; c < spectra.cycles; ++c)
                {
                    const auto time = map.timeOf (c + 0.5, hint);

                    if (time > tracks.length)
                        break;

                    size_t other = hint;
                    const auto here = tracks.at (map.timeOf ((double) c, other)).position, next = tracks.at (map.timeOf (c + 1.0, other)).position;
                    const auto spare = juce::jlimit (0.0, 1.0, 1.0 - (double) (next - here) * (numKnots - 1) / 1.5);
                    const auto hertz = (double) tracks.frequencyAt (time);
                    const auto* between = spectra.betweenOf (c);
                    const auto count = juce::jmin (spectra.harmonics, (int) std::floor (top / hertz));
                    const auto each = spare * 2.0 / (1.5 * (double) points * points * hertz);
                    noise.look (time);

                    for (int j = 0; j < count && spare > 0.0; ++j)
                        noise.add (time, (j + 0.5) * hertz, each * (double) between[j]);

                    if (count > 0 && spare > 0.0)
                        for (const auto lower : { 0.42, 0.35, 0.3, 0.25 })
                            noise.add (time, lower * hertz, each * (double) between[0]);
                }
            }

            // And whatever's too high for the waveforms to hold at all, where their cycles are long.
            if (harmonics * lowest < 0.999 * top)
            {
                const auto order = orderFor ((int) (source.rate * 0.008));
                auto& transform = transforms.get (order);
                const auto size = transform.size, hop = size / 4;
                const auto first = (int) std::floor (source.first), last = first + source.numSamples();
                const auto numPoints = tracks.numPoints();

                for (int from = first - size / 2; from + size / 2 < last; from += hop)
                {
                    const auto time = (from + size / 2 - source.first) / source.rate;
                    const auto held = harmonics * (double) tracks.frequencyAt (time);
                    noise.look (time);

                    if (held >= top)
                        continue;

                    for (int i = 0; i < size; ++i)
                    {
                        const auto n = from + i;
                        const auto fade = 0.5 - 0.5 * std::cos (2.0 * pi * i / size);
                        const auto place = juce::jlimit (0.0, (double) (numPoints - 1), (n - source.first) / source.rate / tracks.step);
                        const auto k = juce::jmin ((size_t) place, measured.size() - 2);
                        const auto level = (double) measured[k] + (place - (double) k) * ((double) measured[k + 1] - (double) measured[k]);
                        transform.in[(size_t) i] = { n >= 0 && n < (int) source.x.size() ? (float) (source.x[(size_t) n] * fade / level) : 0.0f, 0.0f };
                    }

                    transform.forward();

                    for (int k = 1; k < size / 2; ++k)
                        if (const auto hertz = k * source.rate / size; hertz > held && hertz <= top)
                            noise.add (time, hertz, 2.0 * (double) std::norm (transform.out[(size_t) k]) / (source.rate * 0.375 * size));
                }
            }

            // The waveforms were measured before the tallest was set to 1, as the noise among them was.
            tracks.noise = noise.finish (1.0 / ((double) tallest * tallest));
            tracks.noiseStep = tracks.noise.empty() ? 0.0 : noise.step;
        }

        table.replay = replay;

        // How close it comes: its own key, played through, against the stretch itself. And how much of the stretch
        // its waveforms hold: what's left of it once they're taken away, sample by sample, against all of it.
        if (const auto made = Wavetables::makeTable (table))
        {
            result.closeness = closeness (ground.stretch, Replaying::render (*made, source.rate), source.rate);

            Replaying::Settings bare;
            bare.noise = 0.0f;
            const auto waveforms = Replaying::render (*made, source.rate, bare);
            auto left = 0.0, all = 0.0;

            for (size_t n = 0; n < ground.stretch.size(); ++n)
            {
                const auto value = (double) ground.stretch[n], copy = n < waveforms.size() ? (double) waveforms[n] : 0.0;
                left += (value - copy) * (value - copy);
                all += value * value;
            }

            result.exact = all > 0.0 ? juce::jlimit (0.0, 1.0, 1.0 - left / all) : 0.0;
        }

        return result;
    }
}

//======================================================================================================================
std::vector<float> atRate (const std::vector<float>& sound, double from, double to)
{
    if (sound.empty() || ! (from > 0.0) || ! (to > 0.0) || std::abs (from - to) < 1.0e-6 * from)
        return sound;

    const Sinc sinc (32);
    const auto share = juce::jmin (1.0, 0.97 * to / from);
    std::vector<float> out ((size_t) std::floor ((double) sound.size() * to / from));

    for (size_t n = 0; n < out.size(); ++n)
        out[n] = (float) sinc.at (sound, (double) n * from / to, share);

    return out;
}

Result analyse (const SampleAnalysis::Audio& audio, double start, double end, const Options& options)
{
    const Sinc sinc (32), quick (8);
    Transforms transforms;
    Ground ground;
    ground.source = sourceFrom (audio, start, end, sinc);
    const auto& source = ground.source;

    if (source.length < shortestStretch || source.length > longestStretch || source.peak < 1.0e-6f)
        return {};

    // The tracks: a point every half a millisecond or so, fewer for a long stretch.
    auto& tracks = ground.tracks;
    const auto numPoints = juce::jlimit (65, 8193, (int) std::ceil (source.length * 2000.0) + 1);
    tracks.length = source.length;
    tracks.step = source.length / (numPoints - 1);
    tracks.position.assign ((size_t) numPoints, 0.0f);
    tracks.frequency.assign ((size_t) numPoints, 1.0f);
    tracks.level.assign ((size_t) numPoints, 1.0f);

    // Its pitch all the way through, each cycle then lined up with the one before.
    if (options.way != Way::slices)
    {
        if (const auto pitch = trackPitch (source, sinc, transforms); pitch.found)
        {
            auto timing = tracks;
            ground.holds.resize ((size_t) numPoints);

            for (int k = 0; k < numPoints; ++k)
            {
                ground.holds[(size_t) k] = pitch.holdsAt (k * tracks.step);
                timing.frequency[(size_t) k] = (float) (pitch.at (k * tracks.step) * ground.holds[(size_t) k]);
            }

            lockCycles (source, timing, quick, transforms);
            ground.pitch = timing.frequency;

            for (auto& frequency : ground.pitch)
                frequency = juce::jlimit ((float) lowestPitch * 0.5f, (float) highestPitch * 2.0f, frequency);
        }
    }

    if (! ground.pitch.empty())
        tracks.level = levelOf (source, tracks, ground.pitch);

    ground.typical = ground.pitch.empty() ? 0.0 : typicalOf (ground.pitch, tracks.level);
    ground.stretch = stretchFrom (source, sinc);

    for (auto& value : ground.stretch)
        value /= source.peak;

    const auto finish = [&] (Result result)
    {
        result.table.start = start;
        result.table.end = end;
        result.table.way = (int) options.way;
        result.table.rootNote = juce::isPositiveAndBelow (options.rootNote, 128) ? options.rootNote : -1;
        return result;
    };

    // Slices: each as long as a waveform has points, so that a waveform holds everything its slice does and a note of
    // its own key reads the points themselves, never between them. A longer sound has longer slices, so that they
    // still all fit in the table (and a stretch too short to make two has shorter ones). The float they're kept
    // as, so it's the same number wherever it's used.
    const auto slices = [&]
    {
        const auto each = (float) juce::jmax (2.0 / source.length, juce::jmin (source.rate / cyclePoints, cyclesKeptWhole / source.length));
        return std::vector<float> ((size_t) numPoints, each);
    };

    if (ground.pitch.empty())
        return finish (build (ground, slices(), false, options, sinc, transforms));

    // Its cycles, counted the long way through any leaps. Few enough, and they're all kept, each in a waveform to
    // itself. Otherwise they're kept several to a waveform, if the waveforms can then still hold all there is to
    // hear; and if not quite all, that's weighed against waveforms averaged over many cycles each.
    std::vector<float> counted ((size_t) numPoints);
    auto cycles = 0.0;

    for (size_t k = 0; k < counted.size(); ++k)
    {
        counted[k] = ground.pitch[k] / (float) ground.holds[k];

        if (k > 0)
            cycles += 0.5 * ((double) counted[k - 1] + (double) counted[k]) * tracks.step;
    }

    const auto lowest = (double) *std::min_element (counted.begin(), counted.end());
    const auto together = juce::jmax (1, (int) std::ceil (cycles / cyclesKeptWhole - 1.0e-9));
    const auto top = juce::jmin (source.rate * 0.5, highestKept);
    const auto held = (cyclePoints / 2 - 1) * lowest / together;
    const auto severalEach = [&]
    {
        auto divided = counted;
        for (auto& frequency : divided)
            frequency /= (float) together;
        return divided;
    };

    if (together == 1 || held >= top)
        return finish (build (ground, severalEach(), true, options, sinc, transforms));

    auto averaged = build (ground, counted, true, options, sinc, transforms);
    Result whole;

    if (held >= leastHeld)
        whole = build (ground, severalEach(), true, options, sinc, transforms);
    else if (options.way == Way::closest && (cyclePoints / 2 - 1) * cyclesKeptWhole / source.length >= leastHeld)
        whole = build (ground, slices(), false, options, sinc, transforms);

    if (whole.table.cycles.empty())
        return finish (std::move (averaged));

    const auto closer = whole.closeness - averaged.closeness;
    const auto keepWhole = std::abs (closer) >= closerBy ? closer > 0.0 : whole.exact >= averaged.exact;
    return finish (keepWhole ? std::move (whole) : std::move (averaged));
}
}
