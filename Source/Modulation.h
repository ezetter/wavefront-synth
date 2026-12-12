#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <optional>

/** The LFOs and envelopes, and what each moves.

    Eight LFOs and eight envelopes, set as in EZ Wavetable, can each move any of the synth's controls (targets), as in
    EZ Synth: a control is moved by one of them at a time, by a range, either way (its polarity), and for an LFO, with
    its wave shifted by a phase for that control alone. Velocity and a MIDI controller can each move it as well, at
    the same time, each with its own range and polarity: what they all move it by adds up. And an oscillator's position
    is moved by the pointer on the Play screen's pad too (see PointerAssignment).

    An LFO runs once for the whole synth, all the time, and with Retrigger on, starts its wave again with each note
    played. Another LFO, an envelope, velocity or a MIDI controller can move its rate, though never round in a loop
    (see lfoRateTarget). With Sync on, as in EZ Synth, it runs a number of cycles a beat at the host's tempo (or 120 BPM with no
    host tempo, as in the standalone app) rather than its rate in hertz, carrying on from where it is as the tempo
    changes. With Start on Play, on to start with, it starts when the host starts playing: synced, lined up with the
    bar, and otherwise from the start of its cycle. An envelope runs separately for every note: it starts its attack as the note starts, and lets go into its
    release as the note's key is let go. What each note has of its own (the oscillators' positions through their
    tables, their levels and the volume) follows that note's envelope; what the notes share (the effects) follows the
    newest note's. An envelope on a level or the volume also sets how long a note lasts: the note fades out over that
    envelope's release, rather than the usual quarter second or so. */
namespace Modulation
{
    inline constexpr int numLfos = 8;
    inline constexpr int numEnvelopes = 8;

    /** What moves controls: the LFOs, then the envelopes, numbered in that order (the sources that run in time),
        then how hard each note's played, and a MIDI controller. */
    inline constexpr int numSources = numLfos + numEnvelopes;
    constexpr bool isEnvelope (int source) noexcept         { return source >= numLfos && source < numSources; }
    constexpr int envelopeSource (int envelope) noexcept    { return numLfos + envelope; }

    /** How hard each note's played, from 0 to 1. Each note's own controls follow its own velocity, and what the notes
        share follows the newest note's. The hardest notes leave a control where it's set, and softer ones move it
        down (or up, inverted), by the whole range for the softest, so the on-screen keys, which play as hard as they
        can, play the controls as they're set. */
    inline constexpr int velocitySource = numSources;

    /** A knob, slider or pedal on a MIDI controller, from 0 at the bottom to 1 at the top: each control it moves
        chooses which (its controller number, or CC), or learns it from the next one moved. It moves the control up
        from where it's set as it's turned up (or down, inverted). */
    inline constexpr int midiSource = numSources + 1;

    /** The sources that can move any control, each with a card on the Modulation screen. */
    inline constexpr int numAllSources = numSources + 2;

    /** The pointer on the Play screen's pad: up and down for oscillator 1's position, left and right for oscillator 2's.
        It moves only the positions, each set in its own editor (see PointerAssignment), and has the last card. */
    inline constexpr int pointerSource = numAllSources;
    inline constexpr int numCards = numAllSources + 1;

    /** What can move a control at once, each in its own slot: an LFO or an envelope (one of the sixteen), velocity, and a
        MIDI controller. */
    enum Slot { motionSlot, velocitySlot, midiSlot, numSlots };
    constexpr int slotOf (int source) noexcept
    {
        return source == velocitySource ? velocitySlot : source == midiSource ? midiSlot : motionSlot;
    }

    /** "LFO 1" to "LFO 8", "Env 1" to "Env 8", "Velocity", "MIDI" or "Pointer". */
    juce::String getSourceName (int source);

    /** A MIDI controller's number with its usual use, if it has one, such as "CC 1 (Mod wheel)". */
    juce::String getControllerName (int controller);

    /** How many oscillators there are. Oscillators 1 and 3 move up and down the Play screen's pad, 2 and 4 across it. */
    inline constexpr int numOscillators = 4;
    constexpr bool movesUpAndDown (int osc) noexcept        { return osc % 2 == 0; }

    /** The controls they can move. */
    enum Target
    {
        position1, position2, position3, position4, level1, level2, level3, level4, tune1, tune2, tune3, tune4, volume,
        filter1Cutoff, filter1Resonance, filter1Width, filter1Q, filter1Depth,
        filter2Cutoff, filter2Resonance, filter2Width, filter2Q, filter2Depth,
        filter3Cutoff, filter3Resonance, filter3Width, filter3Q, filter3Depth,
        filter4Cutoff, filter4Resonance, filter4Width, filter4Q, filter4Depth,
        filter5Cutoff, filter5Resonance, filter5Width, filter5Q, filter5Depth,
        chorusRate, chorusDepth, chorusDelay, chorusFeedback, chorusMaster, chorusMix1, chorusMix2, chorusMix3, chorusMix4,
        delayTime, delayDivision, delayFeedback, delayMaster, delayMix1, delayMix2, delayMix3, delayMix4,
        reverbDelay, reverbSize, reverbDecay, reverbMaster, reverbMix1, reverbMix2, reverbMix3, reverbMix4,
        lfo1Rate, lfo2Rate, lfo3Rate, lfo4Rate, lfo5Rate, lfo6Rate, lfo7Rate, lfo8Rate,
        lfo1Phase, lfo2Phase, lfo3Phase, lfo4Phase, lfo5Phase, lfo6Phase, lfo7Phase, lfo8Phase,
        numTargets
    };

    /** Each oscillator's (numbered from 0) position, level and mix of each effect, as targets. */
    constexpr int positionTarget (int osc) noexcept         { return position1 + osc; }
    constexpr int levelTarget (int osc) noexcept            { return level1 + osc; }
    constexpr int tuneTarget (int osc) noexcept             { return tune1 + osc; }
    constexpr bool isTune (int target) noexcept             { return target >= tune1 && target <= tune4; }
    constexpr int chorusMixTarget (int osc) noexcept        { return chorusMix1 + osc; }
    constexpr int delayMixTarget (int osc) noexcept         { return delayMix1 + osc; }
    constexpr int reverbMixTarget (int osc) noexcept        { return reverbMix1 + osc; }

    /** Each LFO's (numbered from 0) rate, as a target. Moving it speeds the LFO up or slows it down as its Rate dial
        does, evenly through the octaves: at 100% range, the whole way from 0.02 Hz to 200 Hz. Synced, it speeds up
        or slows down from its cycles a beat by the same amount. An LFO can't move its own rate, nor the rate of an
        LFO that moves its rate, however many LFOs round (see Engine::wouldLoop). */
    constexpr int lfoRateTarget (int lfo) noexcept          { return lfo1Rate + lfo; }
    constexpr bool isLfoRate (int target) noexcept          { return target >= lfo1Rate && target <= lfo8Rate; }
    constexpr int lfoOfRate (int rateTarget) noexcept       { return rateTarget - lfo1Rate; }

    /** Each LFO's (numbered from 0) phase, as a target. Moving it shifts the LFO's wave along, as its Phase dial does,
        but sample by sample, going round past either end: at 100% range, a whole cycle. A stepped LFO moving it makes
        the wave jump to another place in its cycle at each step; a smooth one moving it speeds the wave up and slows
        it down, or runs it backwards where it moves the phase back faster than the wave runs on. As with a rate, an
        LFO can't move its own phase, nor that of one moving it, however many LFOs round. */
    constexpr int lfoPhaseTarget (int lfo) noexcept         { return lfo1Phase + lfo; }
    constexpr bool isLfoPhase (int target) noexcept         { return target >= lfo1Phase && target <= lfo8Phase; }
    constexpr int lfoOfPhase (int phaseTarget) noexcept     { return phaseTarget - lfo1Phase; }

    /** An LFO's rate or phase, which the LFOs run through sample by sample, and the LFO it's of. */
    constexpr bool isLfoControl (int target) noexcept       { return isLfoRate (target) || isLfoPhase (target); }
    constexpr int lfoOfControl (int target) noexcept        { return isLfoRate (target) ? lfoOfRate (target) : lfoOfPhase (target); }

    /** The parameter a target sets. */
    const char* getParameterID (int target);

    /** The target that sets a parameter, if one does. */
    std::optional<int> findTarget (const juce::String& parameterID);

    /** What a target's called, such as "Osc 1 Position" or "Reverb Osc 2 Mix". */
    juce::String getTargetName (int target);

    /** Whether a target is an oscillator's position through its table. Moved past either end, a position comes back
        off it, as the wavefront bounces off the pad's edge, rather than stopping there. */
    constexpr bool isPosition (int target) noexcept         { return target >= position1 && target <= position4; }

    /** The oscillator whose position a position target is, numbered from 0. */
    constexpr int oscillatorOf (int positionTarget) noexcept   { return positionTarget - position1; }

    /** Where a target set at a position along its travel, from 0 to 1, is moved to by an offset along it. */
    inline float applyOffset (int target, float position, float offset) noexcept
    {
        const auto moved = position + offset;

        // A phase goes round.
        if (isLfoPhase (target))
            return moved - std::floor (moved);

        if (! isPosition (target))
            return juce::jlimit (0.0f, 1.0f, moved);

        // Folded back at either end, so it bounces off rather than sticking there.
        const auto folded = std::fmod (std::abs (moved), 2.0f);
        return folded > 1.0f ? 2.0f - folded : folded;
    }

    /** How the pointer moves an oscillator's position, alongside anything else that moves it. It sets where the
        position is set, as the position's own control does, and an LFO or envelope on it moves it from there. Across
        the pad, it sweeps the position through twice its range about the middle: at 50%, the whole table, bottom to
        top (or left to right); at 100%, twice as fast, bouncing off each end; at 0, it holds the position in the middle.
        Inverted, it runs the other way. Off, the pointer leaves the position alone. */
    struct PointerAssignment
    {
        bool on = false;
        float range = 0.5f;
        bool inverted = false;

        bool operator== (const PointerAssignment& other) const noexcept
        {
            return on == other.on && juce::exactlyEqual (range, other.range) && inverted == other.inverted;
        }
        bool operator!= (const PointerAssignment& other) const noexcept   { return ! (*this == other); }

        /** How it starts for an oscillator: off, so the pointer moves nothing until it's switched on in a position's
            editor; then at 50%, running the other way for oscillators 3 and 4, so each starts on the opposite side of
            its table from 1 or 2, and keeps opposite it as the pointer moves. */
        static PointerAssignment startingFor (int osc) noexcept     { return { false, 0.5f, osc >= 2 }; }

        /** How it started before it started off: on. A sound saved then, which only kept the pointer where it had
            been changed from this, reads back as it was saved. */
        static PointerAssignment startedOnFor (int osc) noexcept    { return { true, 0.5f, osc >= 2 }; }

        /** Where the pointer, along the pad from 0 to 1 (up for oscillators 1 and 3, across for 2 and 4), sets the
            position. */
        float positionAt (float along) const noexcept
        {
            return applyOffset (position1, 0.5f, shiftAt (along));
        }

        /** How far the pointer, along the pad from 0 to 1, shifts a position from the middle of its table, before
            it's folded back at either end. */
        float shiftAt (float along) const noexcept
        {
            const auto way = inverted ? 1.0f - along : along;
            return (way - 0.5f) * 2.0f * range;
        }
    };

    /** The filters' controls, as targets: each filter's five, in order. */
    inline constexpr int numFilters = 5;
    enum FilterControl { cutoffControl, resonanceControl, widthControl, qControl, depthControl, numFilterControls };
    constexpr int filterTarget (int filter, int control) noexcept   { return filter1Cutoff + filter * numFilterControls + control; }
    constexpr bool isFilterTarget (int target) noexcept             { return target >= filter1Cutoff && target <= filter5Depth; }

    /** The targets each note has its own of, which a note's own envelopes move: the positions, the levels, the
        tunes, the volume and the filters' controls, the first thirty-four targets. A tune's moved less as its slider's
        zoomed in (see Tuning::getModulationScale), so at their full range LFOs and the rest move it across the part
        of the scale shown. */
    inline constexpr int numVoiceTargets = filter5Depth + 1;
    constexpr bool isVoiceTarget (int target) noexcept      { return target >= 0 && target < numVoiceTargets; }

    /** Whether a target sets how loud a note is: an oscillator's level, or the volume. */
    constexpr bool isLoudness (int target) noexcept         { return (target >= level1 && target <= level4) || target == volume; }

    /** The curves an envelope's attack, decay and release take, each set by a Curve dial from -1 (convex: bowed out above the
        straight line from where it starts to where it ends) through 0 (the straight line) to 1 (concave: bowed in
        below it).

        Each is a share of the way through its stage, from 0 to 1, followed over the stage's time t (from 0 to 1) as
        (1 - e^(-bend * t)) / (1 - e^(-bend)): rising quickly then slowing for a bend above 0, slowly then quickly for
        one below, straight at 0. An exponential step from sample to sample follows it exactly, as the envelopes always
        have; at the dials' defaults, their attack and decay are as they always were. */
    namespace Curves
    {
        /** How bent a curve is at either end of its dial. */
        inline constexpr float steepest = 10.0f;

        /** A rise that's convex is quick to start, so its share of the way bends up; a fall that's convex is slow to
            start, so its share of the way fallen bends down. */
        inline float attackBendOf (float curve) noexcept    { return -curve * steepest; }
        inline float decayBendOf (float curve) noexcept     { return curve * steepest; }
        inline float releaseBendOf (float curve) noexcept   { return curve * steepest; }

        /** The dials' defaults: the attack as it always was, aiming past the top (at 1.3) so it rises nearly straight;
            the decay and release falling away quickly, then slowly. */
        inline constexpr float defaultAttack = -0.1466f, defaultDecay = 0.5f, defaultRelease = 0.5f;

        /** Too little bent to tell from straight. */
        inline bool isStraight (float bend) noexcept        { return std::abs (bend) < 0.001f; }

        /** The share of the way through a stage at a share of its time. */
        inline float at (float time, float bend) noexcept
        {
            return isStraight (bend) ? time : (1.0f - std::exp (-bend * time)) / (1.0f - std::exp (-bend));
        }

        /** The share of a stage's time it takes to get a share of the way through it. */
        inline float timeOf (float share, float bend) noexcept
        {
            if (isStraight (bend))
                return share;
            return -std::log (juce::jmax (1.0e-6f, 1.0f - share * (1.0f - std::exp (-bend)))) / bend;
        }

        /** How a stage moves each sample: towards a target by a share of the way there each sample, or, straight, by
            a step each sample (with no target). */
        struct Step
        {
            float step = 1.0f, target = 0.0f;

            static Step of (float bend, float samples) noexcept
            {
                samples = juce::jmax (1.0f, samples);
                if (isStraight (bend))
                    return { 1.0f / samples, 0.0f };
                return { 1.0f - std::exp (-bend / samples), 1.0f / (1.0f - std::exp (-bend)) };
            }

            float next (float share) const noexcept
            {
                return juce::exactlyEqual (target, 0.0f) ? share + step : share + (target - share) * step;
            }
        };
    }

    /** How far an envelope moves each sample, at its settings, as EZ Wavetable's envelopes do: the attack, decay and
        release each over the time it's set to, along its curve. */
    struct EnvelopeSteps
    {
        Curves::Step attack, decay, release;
        float sustain = 0.0f;
    };

    /** An envelope as it runs through one note (or the newest note, for what the notes share). */
    struct EnvelopeState
    {
        float level = 0.0f;
        float share = 0.0f;     // how far through the attack, decay or release it's got, from 0 to 1
        float from = 0.0f;      // the level the attack or release started from
        int stage = 0;          // 0 resting, 1 attack, 2 decay and sustain, 3 release

        void start (bool fromNothing) noexcept
        {
            if (fromNothing)
                level = 0.0f;
            from = level;
            share = 0.0f;
            stage = 1;
        }

        void release() noexcept
        {
            if (stage == 1 || stage == 2)
            {
                from = level;
                share = 0.0f;
                stage = 3;
            }
        }

        float tick (const EnvelopeSteps& steps) noexcept
        {
            switch (stage)
            {
                case 1:
                    share = steps.attack.next (share);
                    if (share >= 1.0f)
                    {
                        level = 1.0f;
                        share = 0.0f;
                        stage = 2;
                    }
                    else
                    {
                        level = from + (1.0f - from) * share;
                    }
                    break;

                // Falling from the top to the sustain, then holding there (following the sustain as it's turned).
                case 2:
                    if (share < 1.0f)
                        share = juce::jmin (1.0f, steps.decay.next (share));
                    level = steps.sustain + (1.0f - steps.sustain) * (1.0f - share);
                    break;

                // Falling from wherever it was let go to nothing.
                case 3:
                    share = steps.release.next (share);
                    level = from * (1.0f - juce::jmin (1.0f, share));
                    if (share >= 1.0f || level < 0.0003f)
                    {
                        level = 0.0f;
                        stage = 0;
                    }
                    break;

                default:
                    break;
            }

            return level;
        }
    };

    // An LFO's waves, as EZ Wavetable has them.
    enum Shape { sine, triangle, saw, ramp, square, sampleAndHold, random, numShapes };
    juce::StringArray getShapeNames();

    /** An LFO's wave at a phase through a cycle, from 0 to 1, from -1 to 1. The cycle counts the cycles run, so the
        sample and hold and the random waves can take a new value each cycle; the seed makes each LFO's values its own. */
    float shapeValue (int shape, float phase, juce::uint32 cycle, juce::uint32 seed) noexcept;

    /** The same, with the wave shifted along by a share of a cycle, either way: shifted on by a quarter, a cycle
        starts where the wave would have been a quarter of the way through it. Shifted past the end of the cycle, the
        random waves take the next cycle's values (or the last's, shifted back past its start). */
    float shiftedShapeValue (int shape, float phase, juce::uint32 cycle, juce::uint32 seed, float shift) noexcept;

    /** How an LFO's wave is scaled and placed, for every control it moves: its amplitude, from 0.01 to 1, shrinks
        the wave towards its middle (or towards 0, unipolar), and its centre (bipolar, -1 to 1) or base (unipolar,
        0 to 1) moves it through the room that leaves, never past either end. So at an amplitude of 0.9, a bipolar
        wave runs -0.9 to 0.9 with the centre at 0, and from -1 to 0.8 at a centre of -1; a unipolar one runs 0 to
        0.9 at a base of 0, and 0.1 to 1 at a base of 1. At an amplitude of 1, the centre and base do nothing. */
    struct LfoScale
    {
        float amplitude = 1.0f, centre = 0.0f, base = 0.0f;
        bool unipolar = false;

        /** A wave's value, from -1 to 1, scaled and placed, from -1 to 1 bipolar, or from 0 to 1 unipolar. */
        float apply (float value) const noexcept
        {
            const auto room = 1.0f - amplitude;

            if (unipolar)
                return amplitude * (0.5f + 0.5f * value) + base * room;

            return amplitude * value + centre * room;
        }

        /** The same, from -1 to 1 either way, as the pictures draw it: a unipolar wave from the bottom. */
        float applyDrawn (float value) const noexcept
        {
            const auto scaled = apply (value);
            return unipolar ? 2.0f * scaled - 1.0f : scaled;
        }
    };

    /** The rates an LFO synced to the tempo can run at, in cycles a beat, from one every 16 beats up to 8 a beat, as
        EZ Synth has them. At 1 a beat, a cycle lasts a quarter note in 4/4; at 1/4, a whole bar. */
    inline constexpr std::array<double, 12> beatRates { 0.0625, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0, 2.0, 3.0, 4.0, 6.0, 8.0 };
    inline constexpr int oneCycleABeat = 6;

    /** The beat rates' names, such as "1/2 per beat" and "3 per beat". */
    juce::StringArray getBeatRateNames();

    /** The tempo an LFO synced to it follows when there's no host to give one, as in the standalone app. */
    inline constexpr double defaultTempo = 120.0;

    /** How an LFO, envelope, velocity or a MIDI controller moves a control. */
    struct Assignment
    {
        int source = -1;            // what moves it, or -1 for nothing
        float range = 0.5f;         // how far it moves the control, as a share of its travel, from 0 to 1
        float phase = 0.0f;         // for an LFO, how far its wave's shifted to the right, as a share of a cycle
        bool inverted = false;      // whether the control falls as the source rises
        int controller = 1;         // for a MIDI controller, its number, from 0 to 127: 1 is the mod wheel

        bool isActive() const noexcept   { return source >= 0; }
        bool operator== (const Assignment& other) const noexcept
        {
            return source == other.source && juce::exactlyEqual (range, other.range)
                && juce::exactlyEqual (phase, other.phase) && inverted == other.inverted && controller == other.controller;
        }

        /** What moves it, briefly, such as "LFO 2", "Velocity" or "CC 74". */
        juce::String getShortName() const;
    };

    /** Everything moving a control, one assignment for each slot. */
    struct Movers
    {
        std::array<Assignment, numSlots> slots;

        bool any() const noexcept
        {
            return std::any_of (slots.begin(), slots.end(), [] (const Assignment& a) { return a.isActive(); });
        }

        bool operator== (const Movers& other) const noexcept    { return slots == other.slots; }
        bool operator!= (const Movers& other) const noexcept    { return ! (*this == other); }

        /** The one to show it in the colour of: the LFO or envelope, else the MIDI controller, else velocity; or -1. */
        int leadingSource() const noexcept
        {
            for (const auto slot : { motionSlot, midiSlot, velocitySlot })
                if (slots[(size_t) slot].isActive())
                    return slots[(size_t) slot].source;
            return -1;
        }

        /** What moves it, briefly, such as "LFO 2 + Vel + CC 1". */
        juce::String getShortName() const;
    };

    /** The LFOs and envelopes as they run. The audio thread runs them through each block, following the notes, and
        works out how far each control's moved, sample by sample. Assignments can be changed from any thread. */
    class Engine
    {
    public:
        explicit Engine (juce::AudioProcessorValueTreeState&);

        /** Adds the LFOs' and envelopes' parameters to a layout. */
        static void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);

        void prepare (double sampleRate, int maximumBlockSize);

        /** Sets the tempo synced LFOs follow for the block about to run, in beats a minute, and whether the host
            gave it (rather than it being the default, with no host tempo). */
        void setTempo (double beatsPerMinute, bool fromHost) noexcept;

        /** Tells it whether the host's playing for the block about to run, and if it says, the beat it's at (in
            quarter notes from the song's start). When the host starts playing, the LFOs with Start on Play start
            then: synced, lined up with the bar, as if they'd run from the song's start, and otherwise (or if the host
            doesn't say where it is) from the start of their cycle. Only starting counts: while the host plays on,
            looping back or jumping leaves them running smoothly. */
        void setPlaying (bool isPlaying, std::optional<double> beat) noexcept;

        /** How far an LFO's wave is shifted along for everything it moves, as a share of a cycle, from 0 to 1: where
            in its wave it starts each cycle, so when it's started again, it starts there. */
        float getLfoPhaseShift (int lfo) const noexcept;

        /** How an LFO's wave is scaled and placed (see LfoScale). */
        LfoScale getLfoScale (int lfo) const noexcept;

        /** Whether a looping LFO starts when the host starts playing. */
        bool isLfoStartedOnPlay (int lfo) const noexcept        { return lfos[(size_t) lfo].startOnPlay->load() >= 0.5f; }

        /** The tempo synced LFOs follow, as of the block last run, and whether the host gave it. */
        double getTempo() const noexcept                        { return tempoShown.load (std::memory_order_relaxed); }
        bool isTempoFromHost() const noexcept                   { return tempoFromHost.load (std::memory_order_relaxed); }

        /** Whether an LFO's rate is synced to the tempo, so it runs a number of cycles a beat rather than its rate
            in hertz. */
        bool isLfoSynced (int lfo) const noexcept               { return lfos[(size_t) lfo].sync->load() >= 0.5f; }

        /** How many cycles a second an LFO runs: its rate, or synced, its cycles a beat at the tempo. */
        double getLfoHertz (int lfo) const noexcept;

        /** Runs the LFOs and envelopes through a block, starting and letting go of the envelopes, and starting the
            retriggered LFOs again, as the block's notes start and end. */
        void process (const juce::MidiBuffer&, int numSamples);

        /** Whether anything moves a target in the block just run. */
        bool isMoved (int target) const noexcept               { return moved[(size_t) target]; }

        /** How far a target's moved along its travel at a sample of the block just run, from -1 to 1: 0 if nothing
            moves it. */
        float getOffset (int target, int sample) const noexcept
        {
            return moved[(size_t) target] ? offsets[(size_t) target][(size_t) sample] : 0.0f;
        }

        /** How far the LFO and MIDI controller moving a target move it at a sample of the block just run: what every
            note shares. getOffset() adds the newest note's envelope and velocity to it. */
        float getCommonOffset (int target, int sample) const noexcept
        {
            return moved[(size_t) target] ? commonOffsets[(size_t) target][(size_t) sample] : 0.0f;
        }

        /** The envelope moving a target in the block just run, numbered from 0, or -1 if none does (an LFO might),
            and how far it moves it at its peak, from -1 to 1. A note's own envelope moves a voice target; getOffset()
            gives the newest note's. */
        int getEnvelopeOf (int target) const noexcept           { return blockEnvelopes[(size_t) target]; }
        float getEnvelopeScale (int target) const noexcept      { return blockEnvelopeScales[(size_t) target]; }

        /** Whether velocity moves a target in the block just run (each note by its own, for a voice target), and how
            far the softest note moves it, from -1 to 1. */
        bool isMovedByVelocity (int target) const noexcept      { return blockByVelocity[(size_t) target]; }
        float getVelocityScale (int target) const noexcept      { return blockVelocityScales[(size_t) target]; }

        /** How each envelope moves each sample through the block just run, for the notes' own envelopes. */
        const EnvelopeSteps& getEnvelopeSteps (int envelope) const noexcept   { return envelopeSteps[(size_t) envelope]; }

        /** How long an envelope's release is set to, in seconds. */
        float getReleaseSeconds (int envelope) const noexcept   { return envelopes[(size_t) envelope].release->load(); }

        /** How far a target's moved at the end of the block just run (by the newest note's envelope, for one an
            envelope moves). */
        float getOffsetAtEnd (int target) const noexcept       { return endOffsets[(size_t) target].load (std::memory_order_relaxed); }

        /** Counts the times a target's been jumped rather than swept: moved more than 1% of its travel from one
            sample to the next, as when a note starts an LFO or envelope over, a saw wraps round, a square or S&H
            steps, or a fast attack leaps. Even a 200 Hz LFO over the whole travel moves under three quarters of that. */
        int getJumps (int target) const noexcept                { return jumps[(size_t) target].load (std::memory_order_relaxed); }

        /** What moves a target in one slot (inactive if nothing does), and everything moving it. */
        Assignment getAssignment (int target, int slot) const noexcept;
        Movers getMovers (int target) const noexcept;
        bool isModulated (int target) const noexcept            { return getMovers (target).any(); }

        /** Has a source move a target, in the source's slot: an LFO or envelope takes the place of any other. Refused,
            returning false, if it would make a loop (see wouldLoop). */
        bool setAssignment (int target, const Assignment&);

        /** Whether a source moving a target would make a loop: an LFO moving its own rate, or the rate of an LFO
            that moves its rate, directly or through others (LFO 1 moving LFO 2's rate, which moves LFO 3's, which
            would move LFO 1's). */
        bool wouldLoop (int target, int source) const noexcept;
        void clearAssignment (int target, int slot);

        /** How the pointer moves an oscillator's position (0 or 1). */
        PointerAssignment getPointerAssignment (int osc) const noexcept;
        void setPointerAssignment (int osc, const PointerAssignment&);

        /** Where the pointer was last on the pad, from 0 to 1, up it and across it, or -1 if it's never been on it. */
        void setPointer (float up, float across) noexcept
        {
            pointerUp.store (up, std::memory_order_relaxed);
            pointerAcross.store (across, std::memory_order_relaxed);
        }
        float getPointerUp() const noexcept                     { return pointerUp.load (std::memory_order_relaxed); }
        float getPointerAcross() const noexcept                 { return pointerAcross.load (std::memory_order_relaxed); }

        /** Counts changes to the assignments, so a screen showing them can tell when to look again. */
        int getVersion() const noexcept                         { return version.load(); }

        /** The targets a source moves: for the pointer, the positions it's on for. */
        juce::Array<int> getTargetsOf (int source) const;

        /** Links the next MIDI controller moved to a target, keeping its controller's range and polarity, and
            anything else moving it; or with -1, stops waiting for one. */
        void learn (int target) noexcept                        { learning.store (target); ++version; }
        int getLearningTarget() const noexcept                  { return learning.load(); }

        /** Where a MIDI controller was last moved to, from 0 to 1, and the newest note's velocity, from 0 to 1. */
        float getControllerValue (int controller) const noexcept    { return controllerValues[(size_t) controller].load (std::memory_order_relaxed); }
        float getNewestVelocity() const noexcept                { return newestVelocity.load (std::memory_order_relaxed); }

        /** Where an LFO's got to in its cycle, from 0 to 1, and its wave's value there, from -1 to 1, or for an
            envelope, its level, from 0 to 1, as of the end of the block just run. */
        float getLfoPhase (int lfo) const noexcept              { return lfoPhaseShown[(size_t) lfo].load (std::memory_order_relaxed); }
        float getSourceValue (int source) const noexcept        { return sourceShown[(size_t) source].load (std::memory_order_relaxed); }

        /** Which stage an envelope's in: 0 resting, 1 attack, 2 decay and sustain, 3 release. */
        int getEnvelopeStage (int envelope) const noexcept      { return envelopeStageShown[(size_t) envelope].load (std::memory_order_relaxed); }

        /** Every assignment, for saving, and setting them all back from one. */
        juce::ValueTree toValueTree() const;
        void fromValueTree (const juce::ValueTree&);
        static inline const juce::Identifier treeType { "Modulation" };

        // The LFOs' and envelopes' parameter IDs, numbered from 0.
        static juce::String lfoShapeID (int lfo)                { return "lfo" + juce::String (lfo + 1) + "Shape"; }
        static juce::String lfoRateID (int lfo)                 { return "lfo" + juce::String (lfo + 1) + "Rate"; }
        static juce::String lfoRetriggerID (int lfo)            { return "lfo" + juce::String (lfo + 1) + "Retrigger"; }
        static juce::String lfoUnipolarID (int lfo)             { return "lfo" + juce::String (lfo + 1) + "Unipolar"; }
        static juce::String lfoSyncID (int lfo)                 { return "lfo" + juce::String (lfo + 1) + "Sync"; }
        static juce::String lfoBeatRateID (int lfo)             { return "lfo" + juce::String (lfo + 1) + "BeatRate"; }
        static juce::String lfoStartOnPlayID (int lfo)          { return "lfo" + juce::String (lfo + 1) + "StartOnPlay"; }
        static juce::String lfoPhaseID (int lfo)                { return "lfo" + juce::String (lfo + 1) + "Phase"; }
        static juce::String lfoAmplitudeID (int lfo)            { return "lfo" + juce::String (lfo + 1) + "Amplitude"; }
        static juce::String lfoCentreID (int lfo)               { return "lfo" + juce::String (lfo + 1) + "Centre"; }
        static juce::String lfoBaseID (int lfo)                 { return "lfo" + juce::String (lfo + 1) + "Base"; }
        static juce::String envelopeAttackID (int envelope)     { return "env" + juce::String (envelope + 1) + "Attack"; }
        static juce::String envelopeDecayID (int envelope)      { return "env" + juce::String (envelope + 1) + "Decay"; }
        static juce::String envelopeSustainID (int envelope)    { return "env" + juce::String (envelope + 1) + "Sustain"; }
        static juce::String envelopeReleaseID (int envelope)    { return "env" + juce::String (envelope + 1) + "Release"; }
        static juce::String envelopeAttackCurveID (int envelope)    { return "env" + juce::String (envelope + 1) + "AttackCurve"; }
        static juce::String envelopeDecayCurveID (int envelope)     { return "env" + juce::String (envelope + 1) + "DecayCurve"; }
        static juce::String envelopeReleaseCurveID (int envelope)   { return "env" + juce::String (envelope + 1) + "ReleaseCurve"; }

    private:
        struct Lfo
        {
            float phase = 0.0f;
            juce::uint32 cycle = 0;
            std::atomic<float>* shape = nullptr, * rate = nullptr, * retrigger = nullptr, * unipolar = nullptr;
            std::atomic<float>* sync = nullptr, * beatRate = nullptr, * startOnPlay = nullptr;
            std::atomic<float>* amplitude = nullptr, * centre = nullptr, * base = nullptr, * phaseShift = nullptr;
        };

        /** An envelope's settings, and how it runs for the newest note, for what the notes share. */
        struct Envelope
        {
            EnvelopeState newest;
            std::atomic<float>* attack = nullptr, * decay = nullptr, * sustain = nullptr, * release = nullptr;
            std::atomic<float>* attackCurve = nullptr, * decayCurve = nullptr, * releaseCurve = nullptr;
        };

        struct SharedAssignment
        {
            std::atomic<int> source { -1 };
            std::atomic<float> range { 0.5f }, phase { 0.0f };
            std::atomic<bool> inverted { false };
            std::atomic<int> controller { 1 };
        };

        void noteStarted();
        void newestNoteEnded();
        void runSources (int start, int end);

        /** The LFOs moving an LFO's rate and phase, each -1 if none does. */
        std::array<int, 2> lfosMoving (int lfo) const noexcept;

        /** Whether an LFO is moved, through its rate or phase, by another, however many LFOs round. */
        bool isMovedBy (int lfo, int by) const noexcept;

        /** How far an LFO's rate or phase is moved at a sample of the block, from what's moving it this block, which
            has run through that sample already. */
        float lfoControlOffsetAt (int target, const Movers&, float& smoothedController, int sample) noexcept;

        /** Where an LFO's wave is for a control: its wave shifted by a phase, at a sample of the block. As a share of
            the control's travel, before the range: -0.5 to 0.5, or 0 to 1 if it's unipolar. */
        float lfoOutput (int lfo, int sample, float phaseShift) const noexcept;

        double sampleRate = 44100.0;
        double tempo = defaultTempo;
        std::atomic<double> tempoShown { defaultTempo };
        std::atomic<bool> tempoFromHost { false };
        bool hostWasPlaying = false;
        std::array<Lfo, numLfos> lfos;
        std::array<Envelope, numEnvelopes> envelopes;
        std::array<std::array<SharedAssignment, numSlots>, numTargets> assignments;

        struct SharedPointerAssignment
        {
            std::atomic<bool> on { true }, inverted { false };
            std::atomic<float> range { 0.5f };
        };
        std::array<SharedPointerAssignment, numOscillators> pointerAssignments;
        std::atomic<float> pointerUp { -1.0f }, pointerAcross { -1.0f };
        std::atomic<int> version { 0 };

        int newestKey = -1;     // the newest note still held, as channel * 128 + note, or -1
        std::atomic<float> newestVelocity { 1.0f };
        std::array<std::atomic<float>, 128> controllerValues {};
        std::atomic<int> learning { -1 };
        std::array<bool, numTargets> blockByVelocity {};
        std::array<float, numTargets> smoothedControllers {};  // each target's controller, smoothed so it never steps
        std::array<EnvelopeSteps, numEnvelopes> envelopeSteps {};
        std::array<int, numTargets> blockEnvelopes {};
        std::array<float, numTargets> blockEnvelopeScales {}, blockVelocityScales {};

        // What moves each LFO's rate and phase through the block, the order the LFOs run in, those moving others'
        // first, and each one's MIDI controllers, smoothed.
        std::array<Movers, numLfos> rateMovers, phaseMovers;
        std::array<int, numLfos> lfoOrder { 0, 1, 2, 3, 4, 5, 6, 7 };
        std::array<float, numLfos> smoothedRateControllers {}, smoothedPhaseControllers {};
        float controllerGlide = 0.0f;

        // The block just run: each LFO's phase and cycle, and each source's value, at every sample.
        std::array<std::vector<float>, numLfos> lfoPhases;
        std::array<std::vector<juce::uint32>, numLfos> lfoCycles;
        std::array<std::vector<float>, numLfos> lfoShifts;     // how far each LFO's wave is shifted along, its phase moved
        std::array<std::vector<float>, numSources> sourceValues;

        std::array<std::vector<float>, numTargets> offsets, commonOffsets;
        std::array<bool, numTargets> moved {};
        std::array<std::atomic<float>, numTargets> endOffsets {};
        std::array<std::atomic<int>, numTargets> jumps {};
        std::array<float, numTargets> lastOffsets {};       // each target's offset at the end of the block before

        std::array<std::atomic<float>, numLfos> lfoPhaseShown {};
        std::array<std::atomic<float>, numSources> sourceShown {};
        std::array<std::atomic<int>, numEnvelopes> envelopeStageShown {};
    };
}
