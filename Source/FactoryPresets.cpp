#include "FactoryPresets.h"

namespace FactoryPresets
{
    namespace
    {
        // The LFOs' waves, as Modulation::getShapeNames() has them.
        enum { sine, triangle, saw, ramp, square, sampleAndHold, random };

        // The reverb's rooms, as WavefrontsProcessor::getReverbRooms() has them.
        enum { metalTank, smallRoom, studio, lounge, concertHall, cathedral };

        // The filters' types.
        enum { lowPass, midPass, highPass, notch };

        using namespace Modulation;
        constexpr int env2 = envelopeSource (1);
        constexpr int lfo1 = 0, lfo2 = 1, lfo3 = 2;

        int cutoffOf (int filter)       { return filterTarget (filter, cutoffControl); }
    }

    void Sound::set (const juce::String& id, float value)
    {
        processor.setParameterValue (id, value);
    }

    void Sound::oscillator (int osc, const char* table, float position, float level, int granularity)
    {
        const auto name = juce::String (juce::CharPointer_UTF8 (table));
        jassert (Wavetables::names().contains (name));
        set (ParamIDs::oscOn (osc), 1.0f);
        set (ParamIDs::shape (osc), (float) Wavetables::indexOf (name));
        set (ParamIDs::position (osc), position);
        set (ParamIDs::level (osc), level);
        set (ParamIDs::granularity (osc), (float) granularity);
    }

    void Sound::lfo (int index, int shape, float rate, bool retrigger, bool unipolar)
    {
        set (Engine::lfoShapeID (index), (float) shape);
        set (Engine::lfoRateID (index), rate);
        set (Engine::lfoRetriggerID (index), retrigger ? 1.0f : 0.0f);
        set (Engine::lfoUnipolarID (index), unipolar ? 1.0f : 0.0f);
    }

    void Sound::envelope (int index, float attack, float decay, float sustain, float release)
    {
        set (Engine::envelopeAttackID (index), attack);
        set (Engine::envelopeDecayID (index), decay);
        set (Engine::envelopeSustainID (index), sustain);
        set (Engine::envelopeReleaseID (index), release);
    }

    void Sound::move (int target, int source, float range, float phase, bool inverted)
    {
        Assignment assignment;
        assignment.source = source;
        assignment.range = range;
        assignment.phase = phase;
        assignment.inverted = inverted;
        processor.modulation.setAssignment (target, assignment);
    }

    void Sound::loudness (int index, float peak)
    {
        set (ParamIDs::volume, 0.0f);
        move (Modulation::volume, envelopeSource (index), peak);

        // Softer notes play more quietly: half a range takes a quarter off the peak for a note at half velocity, so
        // it's about half as loud, as hard and soft notes were before velocity only moved what it was given.
        move (Modulation::volume, velocitySource, 0.5f);
    }

    void Sound::filter (int index, int type, float cutoff, float resonance)
    {
        set (ParamIDs::filter (index, "On"), 1.0f);
        set (ParamIDs::filter (index, "Type"), (float) type);
        set (ParamIDs::filter (index, "Cutoff"), cutoff);
        set (ParamIDs::filter (index, "Resonance"), resonance);
    }

    void Sound::chorus (float rate, float depth, float mix)
    {
        set (ParamIDs::chorusOn, 1.0f);
        set (ParamIDs::chorusRate, rate);
        set (ParamIDs::chorusDepth, depth);
        set (ParamIDs::chorusMaster, mix);
    }

    void Sound::delay (float milliseconds, float feedback, float mix)
    {
        set (ParamIDs::delayOn, 1.0f);
        set (ParamIDs::delaySync, 0.0f);
        set (ParamIDs::delayTime, milliseconds);
        set (ParamIDs::delayFeedback, feedback);
        set (ParamIDs::delayMaster, mix);
    }

    void Sound::reverb (int room, float mix)
    {
        set (ParamIDs::reverbOn, 1.0f);
        processor.setReverbRoom (room);
        set (ParamIDs::reverbMaster, mix);
    }

    const std::vector<Recipe>& all()
    {
        static const std::vector<Recipe> recipes {
            //==========================================================================================================
            // Bass: short, low and punchy, a filter or the table opening with each note.
            { "Acid Wave", "Bass", [] (Sound& s)
            {
                s.oscillator (0, "Acid Saw", 0.15f, 0.85f);
                s.oscillator (1, "Basic Shapes", 0.0f, 0.0f);
                s.envelope (0, 0.002f, 0.3f, 0.6f, 0.12f);
                s.loudness (0, 0.8f);
                s.filter (0, lowPass, 280.0f, 0.7f);
                s.envelope (1, 0.001f, 0.25f, 0.1f, 0.1f);
                s.move (cutoffOf (0), env2, 0.45f);
                s.move (position1, env2, 0.4f);
            } },
            { "Sub Drive", "Bass", [] (Sound& s)
            {
                s.oscillator (0, "Drive", 0.3f, 0.6f);
                s.oscillator (1, "Basic Shapes", 0.0f, 0.75f);
                s.envelope (0, 0.003f, 0.5f, 0.8f, 0.15f);
                s.loudness (0, 0.8f);
                s.filter (0, lowPass, 900.0f, 0.15f);
                s.set (ParamIDs::filter (0, "Osc2"), 0.0f);
            } },
            { "FM Growl", "Bass", [] (Sound& s)
            {
                s.oscillator (0, "FM 2:1", 0.3f, 0.75f);
                s.oscillator (1, "Sine \xe2\x86\x92 Saw", 0.2f, 0.4f);
                s.lfo (0, sine, 3.0f, true);
                s.move (position1, lfo1, 0.5f);
                s.filter (0, lowPass, 1200.0f, 0.4f);
                s.move (cutoffOf (0), lfo1, 0.3f);
                s.envelope (0, 0.005f, 0.4f, 0.7f, 0.2f);
                s.loudness (0, 0.75f);
            } },

            //==========================================================================================================
            // Keys: struck, bright at first and mellowing, with a room around them.
            { "Glass Keys", "Keys", [] (Sound& s)
            {
                s.oscillator (0, "Glass", 0.2f, 0.7f);
                s.oscillator (1, "FM 1:3", 0.1f, 0.3f);
                s.envelope (1, 0.001f, 1.2f, 0.0f, 0.5f);
                s.move (position1, env2, 0.5f);
                s.envelope (0, 0.002f, 2.5f, 0.2f, 0.8f);
                s.loudness (0, 0.75f);
                s.chorus (0.6f, 0.4f, 0.4f);
                s.reverb (lounge, 0.3f);
            } },
            { "Drawbar Organ", "Keys", [] (Sound& s)
            {
                s.oscillator (0, "Organ Drawbars", 0.5f, 0.7f);
                s.oscillator (1, "Organ Build", 0.7f, 0.4f);
                s.envelope (0, 0.005f, 0.1f, 1.0f, 0.08f);
                s.loudness (0, 0.65f);
                s.chorus (6.0f, 0.3f, 0.5f);
                s.reverb (studio, 0.2f);
            } },
            { "Bell Tines", "Keys", [] (Sound& s)
            {
                s.oscillator (0, "Bell Tones", 0.4f, 0.7f);
                s.oscillator (1, "FM 1:4", 0.3f, 0.35f);
                s.envelope (1, 0.001f, 2.0f, 0.0f, 1.0f);
                s.move (position1, env2, 0.4f, 0.0f, true);
                s.envelope (0, 0.001f, 3.0f, 0.0f, 1.5f);
                s.loudness (0, 0.75f);
                s.reverb (concertHall, 0.35f);
            } },

            //==========================================================================================================
            // Leads: held notes that keep moving.
            { "Sync Scream", "Leads", [] (Sound& s)
            {
                s.oscillator (0, "Saw Sync", 0.2f, 0.7f);
                s.oscillator (1, "Square Sync", 0.5f, 0.4f);
                s.envelope (1, 0.01f, 0.6f, 0.4f, 0.3f);
                s.move (position1, env2, 0.6f);
                s.filter (0, lowPass, 4000.0f, 0.3f);
                s.envelope (0, 0.005f, 0.2f, 0.9f, 0.2f);
                s.loudness (0, 0.7f);
                s.delay (350.0f, 0.35f, 0.25f);
            } },
            { "Vowel Lead", "Leads", [] (Sound& s)
            {
                s.oscillator (0, "Vowels A-E-I-O-U", 0.5f, 0.75f);
                s.oscillator (1, "Sine \xe2\x86\x92 Saw", 0.6f, 0.3f);
                s.lfo (0, triangle, 0.8f);
                s.move (position1, lfo1, 0.9f);
                s.envelope (0, 0.02f, 0.2f, 1.0f, 0.25f);
                s.loudness (0, 0.75f);
                s.reverb (studio, 0.2f);
            } },
            { "Square Pulse", "Leads", [] (Sound& s)
            {
                s.oscillator (0, "PWM", 0.5f, 0.7f);
                s.oscillator (1, "Square Octaves", 0.3f, 0.35f);
                s.lfo (0, sine, 0.5f);
                s.move (position1, lfo1, 0.7f);
                s.envelope (0, 0.003f, 0.3f, 0.85f, 0.15f);
                s.loudness (0, 0.7f);
                s.delay (250.0f, 0.3f, 0.2f);
            } },

            //==========================================================================================================
            // Pads: slow to rise and fall, drifting through their tables.
            { "Spectral Drift Pad", "Pads", [] (Sound& s)
            {
                s.oscillator (0, "Spectral Drift", 0.5f, 0.6f);
                s.oscillator (1, "Spectral Clouds", 0.5f, 0.5f);
                s.lfo (0, random, 0.15f);
                s.lfo (1, sine, 0.07f);
                s.move (position1, lfo1, 0.8f);
                s.move (position2, lfo2, 0.8f);
                s.envelope (0, 1.5f, 1.0f, 0.8f, 3.0f);
                s.loudness (0, 0.75f);
                s.chorus (0.4f, 0.5f, 0.5f);
                s.reverb (cathedral, 0.45f);
            } },
            { "Choir Pad", "Pads", [] (Sound& s)
            {
                s.oscillator (0, "Choir U-O-A-E-I", 0.4f, 0.6f);
                s.oscillator (1, "Vowels A-E-I-O-U", 0.6f, 0.45f);
                s.envelope (1, 3.0f, 2.0f, 0.6f, 3.0f);
                s.move (position1, env2, 0.5f);
                s.lfo (0, sine, 0.1f);
                s.move (position2, lfo1, 0.6f);
                s.envelope (0, 1.2f, 0.5f, 0.9f, 2.5f);
                s.loudness (0, 0.75f);
                s.chorus (0.5f, 0.5f, 0.4f);
                s.reverb (cathedral, 0.45f);
            } },
            { "Warm Strings", "Pads", [] (Sound& s)
            {
                s.oscillator (0, "Hollow \xe2\x86\x92 Full", 0.7f, 0.6f);
                s.oscillator (1, "Saw Phase", 0.5f, 0.5f);
                s.lfo (0, triangle, 0.25f);
                s.move (position2, lfo1, 0.5f);
                s.filter (0, lowPass, 2500.0f, 0.1f);
                s.envelope (0, 0.6f, 0.5f, 0.85f, 1.5f);
                s.loudness (0, 0.75f);
                s.chorus (0.8f, 0.6f, 0.6f);
                s.reverb (lounge, 0.35f);
            } },

            //==========================================================================================================
            // Plucks: struck and gone, the table or a filter closing as they fade.
            { "Plucked Harp", "Plucks", [] (Sound& s)
            {
                s.oscillator (0, "Plucked String", 0.0f, 0.75f);
                s.oscillator (1, "Additive Build", 0.2f, 0.25f);
                s.envelope (1, 0.001f, 0.8f, 0.0f, 0.4f);
                s.move (position1, env2, 1.0f);
                s.envelope (0, 0.001f, 1.5f, 0.0f, 0.6f);
                s.loudness (0, 0.8f);
                s.reverb (lounge, 0.3f);
            } },
            { "Resonant Pluck", "Plucks", [] (Sound& s)
            {
                s.oscillator (0, "Resonant Saw", 0.6f, 0.75f);
                s.oscillator (1, "Basic Shapes", 0.0f, 0.0f);
                s.filter (0, lowPass, 400.0f, 0.6f);
                s.envelope (1, 0.001f, 0.25f, 0.0f, 0.2f);
                s.move (cutoffOf (0), env2, 0.5f);
                s.envelope (0, 0.001f, 0.6f, 0.0f, 0.3f);
                s.loudness (0, 0.8f);
                s.delay (375.0f, 0.4f, 0.3f);
            } },
            { "Digital Pluck", "Plucks", [] (Sound& s)
            {
                s.oscillator (0, "Digital Steps", 0.2f, 0.7f, 16);
                s.oscillator (1, "Bitcrush", 0.3f, 0.3f);
                s.envelope (1, 0.001f, 0.5f, 0.0f, 0.3f);
                s.move (position1, env2, 0.7f);
                s.envelope (0, 0.001f, 0.7f, 0.0f, 0.3f);
                s.loudness (0, 0.75f);
                s.delay (250.0f, 0.35f, 0.25f);
            } },

            //==========================================================================================================
            // Sweeps: the wavefronts travelling right through their tables.
            { "Formant Sweep", "Sweeps", [] (Sound& s)
            {
                s.oscillator (0, "Formant Sweep", 0.5f, 0.7f);
                s.oscillator (1, "Throat", 0.5f, 0.3f);
                s.lfo (0, triangle, 0.12f);
                s.lfo (1, sine, 0.05f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo2, 0.6f);
                s.envelope (0, 0.3f, 0.5f, 1.0f, 1.5f);
                s.loudness (0, 0.75f);
                s.reverb (concertHall, 0.3f);
            } },
            { "Harmonic Rise", "Sweeps", [] (Sound& s)
            {
                s.oscillator (0, "Harmonic Sweep", 0.0f, 0.6f);
                s.oscillator (1, "Additive Build", 0.0f, 0.45f);
                s.envelope (1, 4.0f, 0.1f, 1.0f, 2.0f);
                s.move (position1, env2, 1.0f);
                s.move (position2, env2, 1.0f);
                s.envelope (0, 0.5f, 0.5f, 1.0f, 2.0f);
                s.loudness (0, 0.75f);
                s.chorus (0.5f, 0.4f, 0.4f);
                s.reverb (concertHall, 0.35f);
            } },
            { "Phaser Wash", "Sweeps", [] (Sound& s)
            {
                s.oscillator (0, "Phaser", 0.5f, 0.65f);
                s.oscillator (1, "Comb Sweep", 0.5f, 0.5f);
                s.lfo (0, sine, 0.2f);
                s.lfo (1, sine, 0.13f);
                s.lfo (2, triangle, 0.08f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo2, 0.8f);
                s.filter (3, notch, 1500.0f);
                s.move (cutoffOf (3), lfo3, 0.6f);
                s.envelope (0, 0.4f, 0.5f, 1.0f, 1.5f);
                s.loudness (0, 0.75f);
                s.reverb (lounge, 0.3f);
            } },

            //==========================================================================================================
            // Textures: noisy, stepped and restless.
            { "Metal Rain", "Textures", [] (Sound& s)
            {
                s.oscillator (0, "FM Metal", 0.5f, 0.6f);
                s.oscillator (1, "Noise Cycles", 0.3f, 0.25f);
                s.lfo (0, sampleAndHold, 6.0f);
                s.move (position1, lfo1, 0.7f);
                s.filter (1, highPass, 600.0f);
                s.envelope (0, 0.001f, 0.35f, 0.3f, 0.8f);
                s.loudness (0, 0.75f);
                s.delay (300.0f, 0.5f, 0.35f);
                s.reverb (metalTank, 0.4f);
            } },
            { "Granular Steps", "Textures", [] (Sound& s)
            {
                s.oscillator (0, "Spectral Clouds", 0.5f, 0.6f, 8);
                s.oscillator (1, "Pixel", 0.5f, 0.4f, 16);
                s.lfo (0, random, 1.5f);
                s.lfo (1, sampleAndHold, 3.0f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo2, 0.8f);
                s.envelope (0, 0.1f, 0.5f, 1.0f, 1.0f);
                s.loudness (0, 0.7f);
                s.delay (420.0f, 0.45f, 0.3f);
                s.reverb (concertHall, 0.4f);
            } },
            { "Dark Drone", "Textures", [] (Sound& s)
            {
                s.oscillator (0, "Throat", 0.3f, 0.6f);
                s.oscillator (1, "Sine Fold", 0.4f, 0.6f);
                s.lfo (0, sine, 0.05f);
                s.lfo (1, triangle, 0.03f);
                s.lfo (2, sine, 0.08f);
                s.move (position1, lfo1, 0.5f);
                s.move (position2, lfo2, 0.6f);
                s.filter (0, lowPass, 700.0f, 0.35f);
                s.move (cutoffOf (0), lfo3, 0.3f);
                s.envelope (0, 2.0f, 1.0f, 1.0f, 4.0f);
                s.loudness (0, 0.8f);
                s.reverb (cathedral, 0.5f);
            } },
        };

        return recipes;
    }
}
