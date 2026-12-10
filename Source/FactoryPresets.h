#pragma once

#include "PluginProcessor.h"

/** The presets that come with Wavefronts, each a recipe of changes made to Init, so they're built into the app and
    the plugins and need no files. */
namespace FactoryPresets
{
    /** What a recipe changes the sound with. */
    struct Sound
    {
        WavefrontsProcessor& processor;

        /** Sets a parameter, in its own range. */
        void set (const juce::String& id, float value);

        /** Switches an oscillator (0 to 3) on, playing a built-in table by name (in UTF-8), at a position, a level and
            a granularity. */
        void oscillator (int osc, const char* table, float position, float level, int granularity = Granularity::smooth);

        /** Tunes an oscillator, in semitones, with its slider zoomed in from 0 (two octaves either side) to 1 (a
            semitone either side), which also sets how far what moves its tune moves it. */
        void tune (int osc, float semitones, float zoom = 0.0f);

        /** Sets an LFO's wave (Modulation::getShapeNames()) and rate in hertz. */
        void lfo (int lfo, int shape, float rate, bool retrigger = false, bool unipolar = false);

        /** Syncs an LFO to the tempo, at one of Modulation::beatRates, starting with the host or not. */
        void lfoSync (int lfo, int beatRate, bool startOnPlay = true);

        /** Shifts an LFO's wave along, in degrees. */
        void lfoPhase (int lfo, float degrees);

        /** Shrinks an LFO's wave to an amplitude, placed by its centre (bipolar) or its base (unipolar). */
        void lfoAmplitude (int lfo, float amplitude, float centreOrBase = 0.0f);

        /** Sets an envelope's attack, decay and release in seconds, and its sustain from 0 to 1. */
        void envelope (int envelope, float attack, float decay, float sustain, float release);

        /** Has a source (an LFO, an envelope, velocity or MIDI) move a control (Modulation's target). */
        void move (int target, int source, float range, float phase = 0.0f, bool inverted = false);

        /** Shapes each note's loudness with an envelope on the volume, peaking at a level, and has velocity turn softer
            notes down. */
        void loudness (int envelope, float peak = 0.75f);

        /** Switches a filter on as a type (0 low pass, 1 mid pass, 2 high pass, 3 notch) at a cutoff. */
        void filter (int filter, int type, float cutoff, float resonance = 0.0f);

        /** Keeps an oscillator out of a filter. */
        void bypass (int filter, int osc);

        void chorus (float rate, float depth, float mix);
        void delay (float milliseconds, float feedback, float mix);

        /** The delay synced to the tempo, at one of Delay::getDivisionNames(). */
        void syncedDelay (int division, float feedback, float mix);

        /** How much of each effect an oscillator has, as a share of the effect's master mix. */
        void effectMixes (int osc, float chorus, float delay, float reverb);

        /** The reverb, in one of WavefrontsProcessor::getReverbRooms(). */
        void reverb (int room, float mix);
    };

    struct Recipe
    {
        const char* name;
        const char* category;
        void (*make) (Sound&);
    };

    const std::vector<Recipe>& all();
}
