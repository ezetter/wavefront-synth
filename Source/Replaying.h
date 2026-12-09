#pragma once

#include "Wavetables.h"

#include <juce_dsp/juce_dsp.h>

/** Playing a table resynthesised from a sample as the sample sounded (see Replay): a note goes through the table by
    the sample's own motion, at its loudness and following its pitch, with its noise mixed in. The synth's voices play
    this way, and so does whatever renders a replay without them: the sample loader, to play one before it's kept and
    to measure how close it comes. */
namespace Replaying
{
    /** What a replay does when it reaches the end of the sample, and when its key's let go.
        Once: it plays through and stops, fading out sooner if the key's let go.
        One shot: it plays right through, whether or not the key's held.
        Loop: at the end it starts again from the beginning, for as long as the key's held.
        Back and forth: at the end it turns and plays backwards, and at the start forwards again. */
    enum Mode { once, oneShot, loop, backAndForth, numModes };

    inline juce::StringArray modeNames()    { return { "Once", "One shot", "Loop", "Back and forth" }; }

    /** How an oscillator replays its table. */
    struct Settings
    {
        int mode = once;
        float speed = 1.0f;             // how fast it goes through the sample: 1 is as it was
        float pitch = 1.0f;             // how much of the sample's own movement in pitch the note follows, 0 to 1
        float noise = 1.0f;             // how much of the sample's noise is mixed in: 1 is as it was
    };

    constexpr float slowest = 0.25f, fastest = 4.0f, mostNoise = 2.0f;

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
    /** One oscillator of one note, replaying its table. */
    class Player
    {
    public:
        void prepare (double rate)
        {
            sampleRate = rate;
            noise.prepare (rate);
        }

        /** Starts at the beginning of the sample. */
        void start (juce::uint32 seed) noexcept
        {
            time = 0.0;
            backwards = finished = false;
            shownPosition = 0.0f;
            noise.start (seed);
        }

        /** Whether it's played through to the end of the sample, and stopped. */
        bool isFinished() const noexcept        { return finished; }

        /** Where in the table it last played, from 0 to 1. */
        float getPosition() const noexcept      { return shownPosition; }

        /** How far through the sample it is, in seconds. */
        double getTime() const noexcept         { return time; }

        /** The next sample: the table read where the replay's got to, with its noise, at its level. keyFrequency is
            what the note plays at, in hertz (its key, tuned and bent); phase is where the oscillator is through its
            cycle, which this moves on; and place turns the replay's position in the table into the one to play (the
            oscillator's own position is added to it, and its granularity snaps it).

            The table must be one with a replay. */
        template <typename Place>
        float next (const Wavetables::Table& table, const Settings& settings, double keyFrequency, double& phase, Place&& place) noexcept
        {
            if (finished)
                return 0.0f;

            const auto& replay = *table.replay;

            if (&replay != rootOf)
            {
                rootOf = &replay;
                root = replay.rootFrequency();
            }

            // A pitched table takes the same time whatever the key, as any table does: only its pitch changes. One
            // cut into slices only holds together played as it was sampled, so, like a sampler's, a higher key
            // plays it faster too.
            const auto keyRatio = keyFrequency / root;
            const auto timeStep = (backwards ? -1.0 : 1.0) * (double) settings.speed * (replay.pitched ? 1.0 : keyRatio) / sampleRate;
            const auto now = replay.at (time);

            // The sample's own pitch, halfway through this sample's step, so its cycles add up as they were measured.
            auto bend = 1.0;

            if (replay.pitched && settings.pitch > 0.0f)
            {
                bend = (double) replay.frequencyAt (time + 0.5 * timeStep) / replay.centre;

                if (settings.pitch < 1.0f)
                    bend = std::pow (bend, (double) settings.pitch);
            }

            const auto increment = keyRatio * replay.centre * bend / sampleRate;
            const auto position = place (now.position);
            shownPosition = position;

            auto value = Wavetables::readBest (table, position, phase, Wavetables::levelFor (table, position, increment));

            if (settings.noise > 0.0f && replay.hasNoise())
                value += settings.noise * noise.next (replay, time, timeStep, keyRatio);

            value *= now.level;

            // On through the cycle (backwards, for slices played backwards, as the sample would be) and the sample.
            phase += backwards && ! replay.pitched ? -increment : increment;
            phase -= std::floor (phase);
            time += timeStep;

            if (! backwards && time >= replay.length)
            {
                if (settings.mode == loop)
                {
                    time = std::fmod (time, replay.length);

                    // Slices start again where they started, as the sample does.
                    if (! replay.pitched)
                        phase = replay.centre * time - std::floor (replay.centre * time);
                }
                else if (settings.mode == backAndForth)
                {
                    time = juce::jmax (0.0, 2.0 * replay.length - time);
                    backwards = true;
                }
                else
                {
                    finished = true;
                }
            }
            else if (backwards && time <= 0.0)
            {
                time = juce::jmin (replay.length, -time);
                backwards = false;
            }

            return value;
        }

    private:
        double sampleRate = 44100.0, time = 0.0, root = 261.6255653005986;
        const Replay* rootOf = nullptr;
        bool backwards = false, finished = false;
        float shownPosition = 0.0f;
        Noise noise;
    };

    //==================================================================================================================
    /** A table's replay as a note of its own key plays it, from start to end: mono, at a sample rate, with the
        sample's loudest point at 1. For hearing a table before it's kept and for measuring how close it comes, so it's
        made the same way every time. A table with no replay gives nothing. */
    std::vector<float> render (const Wavetables::Table&, double sampleRate, const Settings& = {});
}
