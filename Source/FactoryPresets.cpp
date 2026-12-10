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

        // Some of the cycles a beat a synced LFO runs at, as Modulation::beatRates has them.
        enum { onceABar = 3, everyOtherBeat = 5, onceABeat = 6, twiceABeat = 7, fourTimesABeat = 9 };

        // Some of the delay's note lengths, as Delay::getDivisionNames() has them.
        enum { sixteenth = 2, eighth = 5, dottedEighth = 6, quarter = 8, dottedQuarter = 9 };

        using namespace Modulation;
        constexpr int env2 = envelopeSource (1), env3 = envelopeSource (2), env4 = envelopeSource (3);
        constexpr int lfo1 = 0, lfo2 = 1, lfo3 = 2, lfo4 = 3;
        constexpr int velocity = velocitySource, modWheel = midiSource;     // a controller moves by CC 1 to start with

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

    void Sound::tune (int osc, float semitones, float zoom)
    {
        set (ParamIDs::tune (osc), semitones);
        set (ParamIDs::tuneZoom (osc), zoom);
    }

    void Sound::lfoSync (int index, int beatRate, bool startOnPlay)
    {
        set (Engine::lfoSyncID (index), 1.0f);
        set (Engine::lfoBeatRateID (index), (float) beatRate);
        set (Engine::lfoStartOnPlayID (index), startOnPlay ? 1.0f : 0.0f);
    }

    void Sound::lfoPhase (int index, float degrees)
    {
        set (Engine::lfoPhaseID (index), degrees);
    }

    void Sound::lfoAmplitude (int index, float amplitude, float centreOrBase)
    {
        set (Engine::lfoAmplitudeID (index), amplitude);
        set (Engine::lfoCentreID (index), centreOrBase);
        set (Engine::lfoBaseID (index), juce::jmax (0.0f, centreOrBase));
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

    void Sound::bypass (int index, int osc)
    {
        set (ParamIDs::filterSend (index, osc), 0.0f);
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

    void Sound::syncedDelay (int division, float feedback, float mix)
    {
        set (ParamIDs::delayOn, 1.0f);
        set (ParamIDs::delaySync, 1.0f);
        set (ParamIDs::delayDivision, (float) division);
        set (ParamIDs::delayFeedback, feedback);
        set (ParamIDs::delayMaster, mix);
    }

    void Sound::effectMixes (int osc, float chorus, float delay, float reverb)
    {
        set (ParamIDs::chorusMix (osc), chorus);
        set (ParamIDs::delayMix (osc), delay);
        set (ParamIDs::reverbMix (osc), reverb);
    }

    void Sound::reverb (int room, float mix)
    {
        set (ParamIDs::reverbOn, 1.0f);
        processor.setReverbRoom (room);
        set (ParamIDs::reverbMaster, mix);
    }

    const std::vector<Recipe>& all()
    {
        // An LFO on an oscillator's position swings it about where the position's set (or, unipolar, up from there),
        // so those it sweeps are set in the middle of their tables (or at the bottom); an envelope moves it up from
        // where it's set.
        static const std::vector<Recipe> recipes {
            //==========================================================================================================
            // Bass: short, low and punchy, a filter or the table opening with each note, a sub kept out of it.
            { "Acid Wave", "Bass", [] (Sound& s)
            {
                // Harder notes open the filter further; the sub stays out of the filter and the delay.
                s.oscillator (0, "Acid Saw", 0.15f, 0.8f);
                s.oscillator (1, "Basic Shapes", 0.0f, 0.45f);
                s.tune (1, -12.0f);
                s.envelope (0, 0.002f, 0.3f, 0.6f, 0.12f);
                s.loudness (0, 0.8f);
                s.filter (0, lowPass, 260.0f, 0.7f);
                s.bypass (0, 1);
                s.envelope (1, 0.001f, 0.25f, 0.1f, 0.1f);
                s.move (cutoffOf (0), env2, 0.45f);
                s.move (cutoffOf (0), velocity, 0.3f);
                s.move (position1, env2, 0.4f);
                s.syncedDelay (dottedEighth, 0.3f, 0.2f);
                s.effectMixes (1, 0.0f, 0.0f, 0.0f);
            } },
            { "Sub Drive", "Bass", [] (Sound& s)
            {
                // The mod wheel drives it harder and opens the filter.
                s.oscillator (0, "Drive", 0.2f, 0.6f);
                s.oscillator (1, "Basic Shapes", 0.0f, 0.7f);
                s.tune (1, -12.0f);
                s.envelope (0, 0.003f, 0.5f, 0.8f, 0.15f);
                s.loudness (0, 0.7f);
                s.filter (0, lowPass, 700.0f, 0.2f);
                s.bypass (0, 1);
                s.move (position1, modWheel, 0.7f);
                s.move (cutoffOf (0), modWheel, 0.4f);
            } },
            { "FM Growl", "Bass", [] (Sound& s)
            {
                // A growl in time: an LFO synced at two cycles a beat, started again with each note.
                s.oscillator (0, "FM 2:1", 0.5f, 0.75f);
                s.oscillator (1, "Sine \xe2\x86\x92 Saw", 0.2f, 0.4f);
                s.tune (1, -12.0f);
                s.lfo (0, sine, 3.0f, true);
                s.lfoSync (0, twiceABeat, false);
                s.move (position1, lfo1, 0.6f);
                s.filter (0, lowPass, 1200.0f, 0.4f);
                s.move (cutoffOf (0), lfo1, 0.3f);
                s.envelope (0, 0.005f, 0.4f, 0.7f, 0.2f);
                s.loudness (0, 0.75f);
            } },
            { "Wobble Down", "Bass", [] (Sound& s)
            {
                // A wobble that starts fast and settles to once a beat: an envelope moves the LFO's rate. The LFO
                // opens the filter up from where it's set, never closing it further.
                s.oscillator (0, "Resonant Saw", 0.5f, 0.7f);
                s.oscillator (1, "Basic Shapes", 0.0f, 0.55f);
                s.tune (1, -12.0f);
                s.lfo (0, sine, 2.0f, true, true);
                s.lfoSync (0, onceABeat, false);
                s.lfoPhase (0, 270.0f);
                s.envelope (2, 0.001f, 1.5f, 0.0f, 0.3f);
                s.move (lfoRateTarget (0), env3, 0.2f);
                s.filter (0, lowPass, 200.0f, 0.55f);
                s.bypass (0, 1);
                s.move (cutoffOf (0), lfo1, 0.55f);
                s.envelope (0, 0.003f, 0.3f, 0.9f, 0.15f);
                s.loudness (0, 0.8f);
            } },
            { "Zap Bass", "Bass", [] (Sound& s)
            {
                // Each note drops an octave into place in a tenth of a second: an envelope on the tune.
                s.oscillator (0, "Sine \xe2\x86\x92 Saw", 0.35f, 0.8f);
                s.oscillator (1, "Sine \xe2\x86\x92 Square", 0.1f, 0.4f);
                s.envelope (1, 0.001f, 0.1f, 0.0f, 0.05f);
                s.move (tune1, env2, 0.25f);
                s.move (tune2, env2, 0.25f);
                s.move (position1, env2, 0.4f);
                s.envelope (0, 0.001f, 0.6f, 0.5f, 0.15f);
                s.loudness (0, 0.8f);
                s.filter (0, lowPass, 1500.0f, 0.3f);
            } },

            //==========================================================================================================
            // Keys: struck, bright at first and mellowing, with a room around them; harder notes brighter.
            { "Glass Keys", "Keys", [] (Sound& s)
            {
                s.oscillator (0, "Glass", 0.2f, 0.7f);
                s.oscillator (1, "FM 1:3", 0.1f, 0.3f);
                s.envelope (1, 0.001f, 1.2f, 0.0f, 0.5f);
                s.move (position1, env2, 0.5f);
                s.move (position1, velocity, 0.3f);
                s.move (level2, velocity, 0.3f);
                s.envelope (0, 0.002f, 2.5f, 0.2f, 0.8f);
                s.loudness (0, 0.85f);
                s.chorus (0.6f, 0.4f, 0.4f);
                s.reverb (lounge, 0.3f);
            } },
            { "Drawbar Organ", "Keys", [] (Sound& s)
            {
                // The mod wheel speeds the chorus up, from a slow swirl to a fast one, as a rotating speaker does.
                s.oscillator (0, "Organ Drawbars", 0.5f, 0.7f);
                s.oscillator (1, "Organ Build", 0.7f, 0.45f);
                s.oscillator (2, "Organ Drawbars", 0.8f, 0.25f);
                s.tune (2, 12.0f);
                s.envelope (0, 0.005f, 0.1f, 1.0f, 0.08f);
                s.loudness (0, 0.8f);
                s.chorus (0.8f, 0.35f, 0.5f);
                s.move (chorusRate, modWheel, 0.5f);
                s.reverb (studio, 0.2f);
            } },
            { "Bell Tines", "Keys", [] (Sound& s)
            {
                // A third oscillator an octave and a fifth up rings out only on harder notes.
                s.oscillator (0, "Bell Tones", 0.4f, 0.65f);
                s.oscillator (1, "FM 1:4", 0.3f, 0.3f);
                s.oscillator (2, "FM 1:7", 0.4f, 0.25f);
                s.tune (2, 19.0f);
                s.move (level3, velocity, 0.5f);
                s.envelope (1, 0.001f, 2.0f, 0.0f, 1.0f);
                s.move (position1, env2, 0.4f, 0.0f, true);
                s.envelope (0, 0.001f, 3.0f, 0.0f, 1.5f);
                s.loudness (0, 0.75f);
                s.reverb (concertHall, 0.35f);
            } },
            { "Tremolo Tines", "Keys", [] (Sound& s)
            {
                // An electric piano: brighter the harder it's played, with a tremolo in time with the tempo.
                s.oscillator (0, "FM 1:1", 0.15f, 0.8f);
                s.oscillator (1, "Sine \xe2\x86\x92 Saw", 0.0f, 0.4f);
                s.move (position1, velocity, 0.4f);
                s.envelope (1, 0.001f, 1.0f, 0.1f, 0.4f);
                s.move (position1, env2, 0.3f);
                s.lfo (0, sine, 4.0f, false, true);
                s.lfoSync (0, twiceABeat);
                s.move (level1, lfo1, 0.35f, 0.0f, true);
                s.move (level2, lfo1, 0.35f, 0.0f, true);
                s.envelope (0, 0.001f, 2.5f, 0.3f, 0.5f);
                s.loudness (0, 0.85f);
                s.chorus (0.5f, 0.3f, 0.3f);
                s.reverb (lounge, 0.25f);
            } },

            //==========================================================================================================
            // Leads: held notes that keep moving.
            { "Sync Scream", "Leads", [] (Sound& s)
            {
                // A gentle vibrato on both oscillators, a tenth of a semitone either side, and a dotted-eighth delay.
                s.oscillator (0, "Saw Sync", 0.2f, 0.7f);
                s.oscillator (1, "Square Sync", 0.5f, 0.4f);
                s.tune (1, -12.0f, 1.0f);
                s.tune (0, 0.0f, 1.0f);
                s.envelope (1, 0.01f, 0.6f, 0.4f, 0.3f);
                s.move (position1, env2, 0.6f);
                s.lfo (1, sine, 5.5f);
                s.move (tune1, lfo2, 0.2f);
                s.move (tune2, lfo2, 0.2f);
                s.filter (0, lowPass, 4000.0f, 0.3f);
                s.envelope (0, 0.005f, 0.2f, 0.9f, 0.2f);
                s.loudness (0, 0.7f);
                s.syncedDelay (dottedEighth, 0.35f, 0.25f);
            } },
            { "Vowel Lead", "Leads", [] (Sound& s)
            {
                // Each note starts on the table's first vowel: the LFO's started again with each note, shifted so it
                // starts at the bottom of its swing.
                s.oscillator (0, "Vowels A-E-I-O-U", 0.5f, 0.75f);
                s.oscillator (1, "Sine \xe2\x86\x92 Saw", 0.6f, 0.3f);
                s.lfo (0, triangle, 0.8f, true);
                s.lfoPhase (0, 270.0f);
                s.move (position1, lfo1, 0.95f);
                s.envelope (0, 0.02f, 0.2f, 1.0f, 0.25f);
                s.loudness (0, 0.75f);
                s.reverb (studio, 0.2f);
            } },
            { "Square Pulse", "Leads", [] (Sound& s)
            {
                // The pulse width swings in the table's lower part only, never getting too thin: the LFO's amplitude
                // at 60%, centred all the way down.
                s.oscillator (0, "PWM", 0.5f, 0.7f);
                s.oscillator (1, "Square Octaves", 0.3f, 0.35f);
                s.lfo (0, sine, 0.5f);
                s.lfoAmplitude (0, 0.6f, -1.0f);
                s.move (position1, lfo1, 1.0f);
                s.envelope (0, 0.003f, 0.3f, 0.85f, 0.15f);
                s.loudness (0, 0.7f);
                s.syncedDelay (eighth, 0.3f, 0.2f);
            } },
            { "Hyper Stack", "Leads", [] (Sound& s)
            {
                // All four oscillators: three saws detuned a little either side, and one an octave down, each in its
                // own share of the chorus.
                s.oscillator (0, "Saw Phase", 0.3f, 0.55f);
                s.oscillator (1, "Saw Phase", 0.6f, 0.55f);
                s.oscillator (2, "Saw Phase", 0.45f, 0.55f);
                s.oscillator (3, "Saw Octaves", 0.2f, 0.45f);
                s.tune (0, 0.0f, 1.0f);
                s.tune (1, 0.12f, 1.0f);
                s.tune (2, -0.12f, 1.0f);
                s.tune (3, -12.0f);
                s.filter (0, lowPass, 5000.0f, 0.2f);
                s.envelope (1, 0.01f, 0.8f, 0.3f, 0.3f);
                s.move (cutoffOf (0), env2, 0.25f);
                s.envelope (0, 0.005f, 0.3f, 0.85f, 0.25f);
                s.loudness (0, 0.9f);
                s.chorus (0.7f, 0.45f, 0.5f);
                s.effectMixes (3, 0.0f, 1.0f, 1.0f);
                s.syncedDelay (dottedEighth, 0.3f, 0.2f);
                s.reverb (studio, 0.2f);
            } },
            { "Wheel Vibrato", "Leads", [] (Sound& s)
            {
                // The mod wheel speeds up a vibrato from a slow drift to a fast shake, and the vibrato itself
                // wanders: a slow LFO moves its rate too.
                s.oscillator (0, "Formant Sync", 0.4f, 0.7f);
                s.oscillator (1, "Tri Sync", 0.3f, 0.35f);
                s.tune (0, 0.0f, 1.0f);
                s.tune (1, 7.0f, 1.0f);
                s.lfo (1, sine, 2.5f);
                s.move (tune1, lfo2, 0.25f);
                s.move (tune2, lfo2, 0.25f);
                s.move (lfoRateTarget (1), modWheel, 0.12f);
                s.lfo (2, sine, 0.2f);
                s.move (lfoRateTarget (1), lfo3, 0.08f);
                s.envelope (1, 0.05f, 1.0f, 0.5f, 0.4f);
                s.move (position1, env2, 0.4f);
                s.envelope (0, 0.01f, 0.2f, 0.9f, 0.3f);
                s.loudness (0, 0.7f);
                s.reverb (studio, 0.25f);
            } },

            //==========================================================================================================
            // Pads: slow to rise and fall, drifting through their tables.
            { "Spectral Drift Pad", "Pads", [] (Sound& s)
            {
                // The first LFO's random drift speeds up and slows down with a slower LFO moving its rate.
                s.oscillator (0, "Spectral Drift", 0.5f, 0.65f);
                s.oscillator (1, "Spectral Clouds", 0.5f, 0.6f);
                s.oscillator (2, "Spectral Clouds", 0.5f, 0.3f);
                s.tune (2, 12.0f);
                s.lfo (0, random, 0.15f);
                s.lfo (1, sine, 0.07f);
                s.lfo (3, sine, 0.03f);
                s.move (lfoRateTarget (0), lfo4, 0.2f);
                s.move (position1, lfo1, 0.8f);
                s.move (position2, lfo2, 0.8f);
                s.move (position3, lfo2, 0.6f, 0.5f);
                s.envelope (0, 1.5f, 1.0f, 0.8f, 3.0f);
                s.loudness (0, 0.9f);
                s.chorus (0.4f, 0.5f, 0.5f);
                s.reverb (cathedral, 0.45f);
            } },
            { "Choir Pad", "Pads", [] (Sound& s)
            {
                s.oscillator (0, "Choir U-O-A-E-I", 0.4f, 0.7f);
                s.oscillator (1, "Vowels A-E-I-O-U", 0.5f, 0.5f);
                s.oscillator (2, "Throat", 0.3f, 0.4f);
                s.tune (2, -12.0f);
                s.envelope (1, 3.0f, 2.0f, 0.6f, 3.0f);
                s.move (position1, env2, 0.5f);
                s.lfo (0, sine, 0.1f);
                s.move (position2, lfo1, 0.6f);
                s.envelope (0, 1.2f, 0.5f, 0.9f, 2.5f);
                s.loudness (0, 0.9f);
                s.chorus (0.5f, 0.5f, 0.4f);
                s.reverb (cathedral, 0.45f);
            } },
            { "Warm Strings", "Pads", [] (Sound& s)
            {
                // Three saws detuned for an ensemble, the filter opening as the mod wheel comes up.
                s.oscillator (0, "Hollow \xe2\x86\x92 Full", 0.7f, 0.65f);
                s.oscillator (1, "Saw Phase", 0.5f, 0.55f);
                s.oscillator (2, "Saw Phase", 0.5f, 0.55f);
                s.tune (1, 0.08f, 1.0f);
                s.tune (2, -0.08f, 1.0f);
                s.lfo (0, triangle, 0.25f);
                s.move (position2, lfo1, 0.5f);
                s.move (position3, lfo1, 0.5f, 0.5f);
                s.filter (0, lowPass, 2000.0f, 0.1f);
                s.move (cutoffOf (0), modWheel, 0.35f);
                s.envelope (0, 0.6f, 0.5f, 0.85f, 1.5f);
                s.loudness (0, 0.9f);
                s.chorus (0.8f, 0.6f, 0.6f);
                s.reverb (lounge, 0.35f);
            } },
            { "Tidal Pad", "Pads", [] (Sound& s)
            {
                // Two oscillators sweeping their tables in opposite directions, a bar each way, lined up with the bar
                // when the host plays: one LFO, shifted half a cycle for the second oscillator.
                s.oscillator (0, "Harmonic Sweep", 0.5f, 0.75f);
                s.oscillator (1, "Comb Sweep", 0.5f, 0.65f);
                s.tune (1, 7.0f);
                s.lfo (0, triangle, 0.25f);
                s.lfoSync (0, onceABar);
                s.lfoPhase (0, 270.0f);
                s.move (position1, lfo1, 0.9f);
                s.move (position2, lfo1, 0.9f, 0.5f);
                s.envelope (0, 1.0f, 1.0f, 0.9f, 2.5f);
                s.loudness (0, 0.95f);
                s.chorus (0.3f, 0.5f, 0.4f);
                s.reverb (cathedral, 0.4f);
            } },

            //==========================================================================================================
            // Plucks: struck and gone, the table or a filter closing as they fade.
            { "Plucked Harp", "Plucks", [] (Sound& s)
            {
                s.oscillator (0, "Plucked String", 0.0f, 0.75f);
                s.oscillator (1, "Additive Build", 0.2f, 0.25f);
                s.tune (1, 12.0f);
                s.envelope (1, 0.001f, 0.8f, 0.0f, 0.4f);
                s.move (position1, env2, 1.0f);
                s.move (level2, velocity, 0.6f);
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
                s.move (cutoffOf (0), velocity, 0.25f);
                s.envelope (0, 0.001f, 0.6f, 0.0f, 0.3f);
                s.loudness (0, 0.8f);
                s.syncedDelay (dottedEighth, 0.4f, 0.3f);
            } },
            { "Digital Pluck", "Plucks", [] (Sound& s)
            {
                s.oscillator (0, "Digital Steps", 0.2f, 0.7f, 16);
                s.oscillator (1, "Bitcrush", 0.3f, 0.3f, 8);
                s.envelope (1, 0.001f, 0.5f, 0.0f, 0.3f);
                s.move (position1, env2, 0.7f);
                s.move (position2, env2, 0.5f);
                s.envelope (0, 0.001f, 0.7f, 0.0f, 0.3f);
                s.loudness (0, 0.75f);
                s.syncedDelay (sixteenth, 0.35f, 0.25f);
            } },
            { "Rising Pluck", "Plucks", [] (Sound& s)
            {
                // Each note sweeps up through the table from its bottom and back down, a beat long: a triangle started
                // again with each note, shifted to start at its bottom.
                s.oscillator (0, "Spectral Tilt", 0.0f, 0.7f);
                s.oscillator (1, "Sine \xe2\x86\x92 Saw", 0.0f, 0.3f);
                s.tune (1, -12.0f);
                s.lfo (0, triangle, 2.0f, true, true);
                s.lfoSync (0, onceABeat, false);
                s.lfoPhase (0, 270.0f);
                s.move (position1, lfo1, 1.0f);
                s.envelope (0, 0.001f, 0.9f, 0.0f, 0.4f);
                s.loudness (0, 0.8f);
                s.syncedDelay (eighth, 0.35f, 0.25f);
                s.reverb (studio, 0.25f);
            } },

            //==========================================================================================================
            // Sweeps: the wavefronts travelling right through their tables.
            { "Formant Sweep", "Sweeps", [] (Sound& s)
            {
                s.oscillator (0, "Formant Sweep", 0.5f, 0.9f);
                s.oscillator (1, "Throat", 0.5f, 0.4f);
                s.lfo (0, triangle, 0.12f);
                s.lfo (1, sine, 0.05f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo2, 0.6f);
                s.envelope (0, 0.3f, 0.5f, 1.0f, 1.5f);
                s.loudness (0, 0.9f);
                s.reverb (concertHall, 0.3f);
            } },
            { "Harmonic Rise", "Sweeps", [] (Sound& s)
            {
                s.oscillator (0, "Harmonic Sweep", 0.0f, 0.7f);
                s.oscillator (1, "Additive Build", 0.0f, 0.5f);
                s.oscillator (2, "Octave Partials", 0.0f, 0.3f);
                s.tune (2, 12.0f);
                s.envelope (1, 4.0f, 0.1f, 1.0f, 2.0f);
                s.move (position1, env2, 1.0f);
                s.move (position2, env2, 1.0f);
                s.move (position3, env2, 1.0f);
                s.envelope (0, 0.5f, 0.5f, 1.0f, 2.0f);
                s.loudness (0, 0.9f);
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
            { "Accelerando", "Sweeps", [] (Sound& s)
            {
                // The sweep speeds up the longer the note's held, an envelope rising slowly on its LFO's rate, while
                // a mid-pass band wanders on an LFO of its own.
                s.oscillator (0, "Wah", 0.5f, 0.9f);
                s.oscillator (1, "Resonant Square", 0.5f, 0.6f);
                s.lfo (0, sine, 0.3f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo1, 0.8f, 0.25f);
                s.envelope (3, 6.0f, 0.1f, 1.0f, 1.0f);
                s.move (lfoRateTarget (0), env4, 0.3f);
                s.lfo (1, triangle, 0.1f);
                s.filter (1, midPass, 1200.0f);
                s.set (ParamIDs::filter (1, "Width"), 3.0f);
                s.move (cutoffOf (1), lfo2, 0.4f);
                s.envelope (0, 0.3f, 0.5f, 1.0f, 1.5f);
                s.loudness (0, 0.95f);
                s.reverb (concertHall, 0.3f);
            } },
            { "Bar Sweep", "Sweeps", [] (Sound& s)
            {
                // A sweep up through the table each bar, starting at its bottom on the bar as the host plays, with
                // the filter pulsing in time on top, held to its upper reaches by the LFO's centre.
                s.oscillator (0, "Odd \xe2\x86\x92 Even", 0.0f, 0.6f);
                s.oscillator (1, "Saw Octaves", 0.4f, 0.4f);
                s.tune (1, -12.0f);
                s.lfo (0, saw, 0.25f, false, true);
                s.lfoSync (0, onceABar);
                s.move (position1, lfo1, 1.0f);
                s.lfo (1, square, 2.0f);
                s.lfoSync (1, fourTimesABeat);
                s.lfoAmplitude (1, 0.5f, 1.0f);
                s.filter (0, lowPass, 1500.0f, 0.4f);
                s.move (cutoffOf (0), lfo2, 0.5f);
                s.envelope (0, 0.05f, 0.5f, 1.0f, 0.8f);
                s.loudness (0, 0.75f);
                s.syncedDelay (quarter, 0.3f, 0.2f);
            } },

            //==========================================================================================================
            // Textures: noisy, stepped and restless.
            { "Metal Rain", "Textures", [] (Sound& s)
            {
                // Steps through the table four times a beat, in time with the host.
                s.oscillator (0, "FM Metal", 0.5f, 1.0f);
                s.oscillator (1, "Noise Cycles", 0.3f, 0.35f);
                s.lfo (0, sampleAndHold, 6.0f);
                s.lfoSync (0, fourTimesABeat);
                s.move (position1, lfo1, 0.7f);
                s.filter (1, highPass, 250.0f);
                s.envelope (0, 0.001f, 0.35f, 0.65f, 0.8f);
                s.loudness (0, 1.0f);
                s.syncedDelay (dottedEighth, 0.5f, 0.35f);
                s.reverb (metalTank, 0.4f);
            } },
            { "Granular Steps", "Textures", [] (Sound& s)
            {
                s.oscillator (0, "Spectral Clouds", 0.5f, 0.7f, 8);
                s.oscillator (1, "Pixel", 0.5f, 0.45f, 16);
                s.lfo (0, random, 1.5f);
                s.lfo (1, sampleAndHold, 3.0f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo2, 0.8f);
                s.envelope (0, 0.1f, 0.5f, 1.0f, 1.0f);
                s.loudness (0, 0.85f);
                s.delay (420.0f, 0.45f, 0.3f);
                s.reverb (concertHall, 0.4f);
            } },
            { "Dark Drone", "Textures", [] (Sound& s)
            {
                // Four oscillators, a fifth and an octave apart, drifting slowly.
                s.oscillator (0, "Throat", 0.5f, 0.5f);
                s.oscillator (1, "Sine Fold", 0.5f, 0.5f);
                s.oscillator (2, "Throat", 0.5f, 0.3f);
                s.oscillator (3, "Sine Fold", 0.5f, 0.25f);
                s.tune (2, -12.0f);
                s.tune (3, 7.0f);
                s.lfo (0, sine, 0.05f);
                s.lfo (1, triangle, 0.03f);
                s.lfo (2, sine, 0.08f);
                s.move (position1, lfo1, 0.5f);
                s.move (position2, lfo2, 0.6f);
                s.move (position3, lfo1, 0.5f, 0.5f);
                s.move (position4, lfo2, 0.6f, 0.5f);
                s.filter (0, lowPass, 700.0f, 0.35f);
                s.move (cutoffOf (0), lfo3, 0.3f);
                s.envelope (0, 2.0f, 1.0f, 1.0f, 4.0f);
                s.loudness (0, 0.8f);
                s.reverb (cathedral, 0.5f);
            } },
            { "Glitch Chatter", "Textures", [] (Sound& s)
            {
                // Stepped tables jumping about at a rate that itself jumps: one sample-and-hold LFO sets the other's
                // speed. A notch wanders through the middle.
                s.oscillator (0, "XOR", 0.5f, 0.65f, 8);
                s.oscillator (1, "Downsample", 0.5f, 0.45f, 16);
                s.tune (1, 12.0f);
                s.lfo (0, sampleAndHold, 8.0f);
                s.lfo (1, sampleAndHold, 1.0f);
                s.lfoSync (1, everyOtherBeat);
                s.move (lfoRateTarget (0), lfo2, 0.3f);
                s.move (position1, lfo1, 1.0f);
                s.move (position2, lfo1, 0.8f, 0.5f);
                s.lfo (2, triangle, 0.15f);
                s.filter (3, notch, 1200.0f);
                s.move (cutoffOf (3), lfo3, 0.5f);
                s.envelope (0, 0.005f, 0.3f, 0.8f, 0.4f);
                s.loudness (0, 0.8f);
                s.syncedDelay (sixteenth, 0.4f, 0.25f);
            } },
        };

        return recipes;
    }
}
