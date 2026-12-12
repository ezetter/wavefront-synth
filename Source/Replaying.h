#pragma once

#include "Wavetables.h"

#include <juce_dsp/juce_dsp.h>

/** Playing a table resynthesised from a sample with what the sample had at each place in it (see Replay). The
    oscillator's position, wherever it's set and whatever moves it, is a place through the sample, from its start at
    0 to its end at 1: the table's read where the sample was in it then, as loud as the sample was then, bent by the
    sample's pitch then, with its noise as it was then mixed in. So nothing moves through the sample by itself: a
    position swept steadily from 0 to 1 in the sample's own time plays it as it was, swept back it plays backwards,
    and held still it holds that moment of the sample for as long as the key's held. The synth's voices play this
    way, and so does whatever renders a table's sample without them: the sample loader, to play one before it's
    kept and to measure how close it comes. */
namespace Replaying
{
    /** How an oscillator follows its table's sample. */
    struct Settings
    {
        float pitch = 1.0f;             // how much of the sample's own movement in pitch the note follows, 0 to 1
        float noise = 1.0f;             // how much of the sample's noise is mixed in: 1 is as it was
    };

    constexpr float mostNoise = 2.0f;

    //==================================================================================================================
    /** A replay's noise: random noise shaped to its bands, a short frame at a time, the frames overlapping so the
        shape changes smoothly. */
    class Noise
    {
    public:
        void prepare (double sampleRate);

        /** Starts afresh, with noise of its own. */
        void start (juce::uint32 seed) noexcept;

        /** The next sample, before the replay's level: the noise as it is around a moment of the replay, which moves
            on by timeStep seconds a sample, for a note playing keyRatio times the frequency of the replay's own key. */
        float next (const Replay&, double time, double timeStep, double keyRatio) noexcept;

    private:
        void makeFrame (const Replay&, double time, double keyRatio) noexcept;
        juce::uint32 random() noexcept;

        double sampleRate = 44100.0;
        int size = 0, hop = 0, at = 0;
        bool primed = false;
        juce::uint32 state = 1;
        float binScale = 1.0f;                      // from a band's figure, as an amplitude, to a bin's coefficient
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> window, bandOfBin, work, frame, ahead, overlap;
    };

    //==================================================================================================================
    /** One oscillator of one note, following its table's sample. */
    class Player
    {
    public:
        void prepare (double rate)
        {
            sampleRate = rate;
            noise.prepare (rate);
            fadeLength = juce::jmax (1, juce::roundToInt (jumpFadeSeconds * rate));
        }

        /** Starts a note, with noise of its own. */
        void start (juce::uint32 seed) noexcept
        {
            lastPlace = -1.0;
            backwards = false;
            noise.start (seed);
            lastPosition = -1.0f;
            fadeLeft = 0;
        }

        /** The next sample. place is how far through the sample the oscillator's position stands, from 0 to 1;
            keyFrequency is what the note plays at, in hertz (its key, tuned and bent); phase is where the oscillator
            is through its cycle, which this moves on; and snap is the oscillator's granularity, which steps the
            place in the table that's read.

            The table must be one with a replay. */
        template <typename Snap>
        float next (const Wavetables::Table& table, const Settings& settings, double keyFrequency, double& phase, double place, Snap&& snap) noexcept
        {
            const auto& replay = *table.replay;

            if (&replay != rootOf)
            {
                rootOf = &replay;
                root = replay.rootFrequency();
            }

            place = juce::jlimit (0.0, 1.0, place);
            const auto time = place * replay.length;
            const auto lastWas = lastPlace;
            const auto moved = lastWas < 0.0 ? 0.0 : place - lastWas;
            lastPlace = place;

            // Which way it's going through the sample: a leap (an LFO starting its sweep again) isn't a change of way.
            const auto leapt = lastWas < 0.0 || std::abs (moved) >= 0.25;
            const auto phaseBefore = phase;

            if (! leapt && ! juce::exactlyEqual (moved, 0.0))
                backwards = moved < 0.0;

            // Slices are stretches of the sound itself, so where a note starts in the sample, or leaps to, it starts
            // at that place in its slice too: a sweep at the sample's own pace then reads the sample's own points.
            if (leapt && ! replay.pitched)
                phase = replay.centre * time - std::floor (replay.centre * time);

            // How far through the sample it's moving each sample, for looking ahead: not across a leap.
            const auto step = std::abs (moved) < 0.25 ? moved * replay.length : 0.0;
            const auto keyRatio = keyFrequency / root;
            const auto now = replay.at (time);
            auto bend = 1.0;

            if (replay.pitched && settings.pitch > 0.0f)
            {
                // The sample's own pitch, halfway on to where a steady sweep would be next, so its cycles add up as
                // they were measured.
                bend = (double) replay.frequencyAt (time + 0.5 * step) / replay.centre;

                if (settings.pitch < 1.0f)
                    bend = std::pow (bend, (double) settings.pitch);
            }

            const auto increment = keyRatio * replay.centre * bend / sampleRate;
            const auto position = snap (now.position);
            auto value = Wavetables::readBest (table, position, phase, Wavetables::levelFor (table, position, increment));

            if (settings.noise > 0.0f && replay.hasNoise())
                value += settings.noise * noise.next (replay, time, step, keyRatio);

            value *= now.level;

            // A jump (through the sample, which may also start a slice afresh, or in the place read in the table)
            // crossfades from the sound as it was, carrying on as it was going, into the new one over a few
            // milliseconds, so it doesn't click. Jumping again in the middle of one, it fades from wherever it's
            // mostly come to.
            const auto signedIncrement = backwards && ! replay.pitched ? -increment : increment;

            if (lastPosition >= 0.0f && (std::abs (moved) > (double) jumpSize || std::abs (position - lastPosition) > jumpSize))
            {
                if (fadeLeft <= fadeLength / 2)
                {
                    fadePosition = lastPosition;
                    fadeLevel = lastLevel;
                    fadePhase = phaseBefore;
                    fadeIncrement = lastIncrement;
                }

                fadeLeft = fadeLength;
            }

            if (fadeLeft > 0)
            {
                const auto was = fadeLevel * Wavetables::readBest (table, fadePosition, fadePhase,
                                                                     Wavetables::levelFor (table, fadePosition, std::abs (fadeIncrement)));
                value += (float) fadeLeft / (float) fadeLength * (was - value);
                fadePhase += fadeIncrement;
                fadePhase -= std::floor (fadePhase);
                --fadeLeft;
            }

            lastPosition = position;
            lastLevel = now.level;
            lastIncrement = signedIncrement;

            // On through the cycle. Slices of a sound with no pitch are stretches of the sound itself, so going back
            // through the sample they're read backwards too, as the sample would be.
            phase += signedIncrement;
            phase -= std::floor (phase);
            return value;
        }

        /** Further than this through the sample, or in the table, from one sample to the next is a jump (any steady
            sweep, even an LFO's fastest, moves less); and how long the crossfade from where it was takes. */
        static constexpr float jumpSize = 0.02f;
        static constexpr double jumpFadeSeconds = 0.004;

    private:
        double sampleRate = 44100.0, root = 261.6255653005986;
        const Replay* rootOf = nullptr;
        double lastPlace = -1.0;
        bool backwards = false;
        Noise noise;

        // The place in the table, loudness and step through the cycle last played, and a crossfade from a jump: from
        // where, how loud, its own place through the cycle and step, and how many samples of it are left.
        float lastPosition = -1.0f, lastLevel = 0.0f, fadePosition = 0.0f, fadeLevel = 0.0f;
        double lastIncrement = 0.0, fadePhase = 0.0, fadeIncrement = 0.0;
        int fadeLength = 176, fadeLeft = 0;
    };

    //==================================================================================================================
    /** A table's sample as a note of its own key plays it with its position swept steadily from the sample's start to
        its end in the sample's own time: mono, at a sample rate, with the sample's loudest point at 1. For hearing a table before it's kept and for measuring how close it comes, so it's
        made the same way every time. A table with no replay gives nothing. */
    std::vector<float> render (const Wavetables::Table&, double sampleRate, const Settings& = {});
}
