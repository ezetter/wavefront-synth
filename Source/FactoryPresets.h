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

        /** Sets an oscillator (0 or 1) to a built-in table by name (in UTF-8), at a position, a level and a granularity. */
        void oscillator (int osc, const char* table, float position, float level, int granularity = Granularity::smooth);

        /** Sets an LFO's wave (Modulation::getShapeNames()) and rate in hertz. */
        void lfo (int lfo, int shape, float rate, bool retrigger = false, bool unipolar = false);

        /** Sets an envelope's attack, decay and release in seconds, and its sustain from 0 to 1. */
        void envelope (int envelope, float attack, float decay, float sustain, float release);

        /** Has a source (an LFO, an envelope, velocity or MIDI) move a control (Modulation's target). */
        void move (int target, int source, float range, float phase = 0.0f, bool inverted = false);

        /** Shapes each note's loudness with an envelope on the volume, peaking at a level, and has velocity turn softer
            notes down. */
        void loudness (int envelope, float peak = 0.75f);

        /** Switches a filter on as a type (0 low pass, 1 mid pass, 2 high pass, 3 notch) at a cutoff. */
        void filter (int filter, int type, float cutoff, float resonance = 0.0f);

        void chorus (float rate, float depth, float mix);
        void delay (float milliseconds, float feedback, float mix);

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
