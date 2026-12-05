#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <bitset>

/** The LFOs and envelopes, and what each moves.

    Five LFOs and five envelopes, set as in EZ Wavetable, can each move any of the synth's controls (targets), as in
    EZ Synth: a control is moved by one of them at a time, by a range, either way (its polarity), and for an LFO, with
    its wave shifted by a phase for that control alone.

    They run once for the whole synth, not separately for each note, so they can move what every note shares: the
    oscillators' positions through their tables, their levels, the volume and the effects. An LFO runs all the time,
    and with Retrigger on, starts its wave again with each note played. An envelope starts its attack with each note
    played, from wherever it was, and lets go into its release once every key's been let go. */
namespace Modulation
{
    inline constexpr int numLfos = 5;
    inline constexpr int numEnvelopes = 5;

    /** What moves controls: the LFOs, then the envelopes, numbered in that order. */
    inline constexpr int numSources = numLfos + numEnvelopes;
    constexpr bool isEnvelope (int source) noexcept         { return source >= numLfos && source < numSources; }
    constexpr int envelopeSource (int envelope) noexcept    { return numLfos + envelope; }

    /** "LFO 1" to "LFO 5", or "Env 1" to "Env 5". */
    juce::String getSourceName (int source);

    /** The controls they can move. */
    enum Target
    {
        position1, position2, level1, level2, volume,
        chorusRate, chorusDepth, chorusDelay, chorusFeedback, chorusMix1, chorusMix2,
        delayTime, delayDivision, delayFeedback, delayMix1, delayMix2,
        reverbDelay, reverbSize, reverbDecay, reverbMix1, reverbMix2,
        numTargets
    };

    /** The parameter a target sets. */
    const char* getParameterID (int target);

    /** The target that sets a parameter, if one does. */
    std::optional<int> findTarget (const juce::String& parameterID);

    /** What a target's called, such as "Osc 1 Position" or "Reverb Osc 2 Mix". */
    juce::String getTargetName (int target);

    /** Whether a target is an oscillator's position through its table. Moved past either end, a position comes back
        off it, as the wavefront bounces off the pad's edge, rather than stopping there. */
    constexpr bool isPosition (int target) noexcept         { return target == position1 || target == position2; }

    /** Where a target set at a position along its travel, from 0 to 1, is moved to by an offset along it. */
    float applyOffset (int target, float position, float offset) noexcept;

    // An LFO's waves, as EZ Wavetable has them.
    enum Shape { sine, triangle, saw, ramp, square, sampleAndHold, random, numShapes };
    juce::StringArray getShapeNames();

    /** An LFO's wave at a phase through a cycle, from 0 to 1, from -1 to 1. The cycle counts the cycles run, so the
        sample and hold and the random waves can take a new value each cycle; the seed makes each LFO's values its own. */
    float shapeValue (int shape, float phase, juce::uint32 cycle, juce::uint32 seed) noexcept;

    /** How an LFO or envelope moves a control. */
    struct Assignment
    {
        int source = -1;            // the LFO or envelope moving it, or -1 for none
        float range = 0.5f;         // how far it moves the control, as a share of its travel, from 0 to 1
        float phase = 0.0f;         // for an LFO, how far its wave's shifted to the right, as a share of a cycle
        bool inverted = false;      // whether the control falls as the LFO or envelope rises

        bool isActive() const noexcept   { return source >= 0; }
        bool operator== (const Assignment& other) const noexcept
        {
            return source == other.source && juce::exactlyEqual (range, other.range)
                && juce::exactlyEqual (phase, other.phase) && inverted == other.inverted;
        }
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

        /** How far a target's moved at the end of the block just run. */
        float getOffsetAtEnd (int target) const noexcept       { return endOffsets[(size_t) target].load (std::memory_order_relaxed); }

        Assignment getAssignment (int target) const noexcept;
        void setAssignment (int target, const Assignment&);

        /** Counts changes to the assignments, so a screen showing them can tell when to look again. */
        int getVersion() const noexcept                         { return version.load(); }

        /** The targets a source moves. */
        juce::Array<int> getTargetsOf (int source) const;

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
        static juce::String envelopeAttackID (int envelope)     { return "env" + juce::String (envelope + 1) + "Attack"; }
        static juce::String envelopeDecayID (int envelope)      { return "env" + juce::String (envelope + 1) + "Decay"; }
        static juce::String envelopeSustainID (int envelope)    { return "env" + juce::String (envelope + 1) + "Sustain"; }
        static juce::String envelopeReleaseID (int envelope)    { return "env" + juce::String (envelope + 1) + "Release"; }

    private:
        struct Lfo
        {
            float phase = 0.0f;
            juce::uint32 cycle = 0;
            std::atomic<float>* shape = nullptr, * rate = nullptr, * retrigger = nullptr, * unipolar = nullptr;
        };

        struct Envelope
        {
            float level = 0.0f;
            int stage = 0;          // 0 resting, 1 attack, 2 decay and sustain, 3 release
            std::atomic<float>* attack = nullptr, * decay = nullptr, * sustain = nullptr, * release = nullptr;
        };

        struct SharedAssignment
        {
            std::atomic<int> source { -1 };
            std::atomic<float> range { 0.5f }, phase { 0.0f };
            std::atomic<bool> inverted { false };
        };

        void noteStarted();
        void allNotesEnded();
        void runSources (int start, int end);

        /** Where an LFO's wave is for a control: its wave shifted by a phase, at a sample of the block. As a share of
            the control's travel, before the range: -0.5 to 0.5, or 0 to 1 if it's unipolar. */
        float lfoOutput (int lfo, int sample, float phaseShift) const noexcept;

        double sampleRate = 44100.0;
        std::array<Lfo, numLfos> lfos;
        std::array<Envelope, numEnvelopes> envelopes;
        std::array<SharedAssignment, numTargets> assignments;
        std::atomic<int> version { 0 };

        std::bitset<16 * 128> heldKeys;

        // The block just run: each LFO's phase and cycle, and each source's value, at every sample.
        std::array<std::vector<float>, numLfos> lfoPhases;
        std::array<std::vector<juce::uint32>, numLfos> lfoCycles;
        std::array<std::vector<float>, numSources> sourceValues;

        std::array<std::vector<float>, numTargets> offsets;
        std::array<bool, numTargets> moved {};
        std::array<std::atomic<float>, numTargets> endOffsets {};

        std::array<std::atomic<float>, numLfos> lfoPhaseShown {};
        std::array<std::atomic<float>, numSources> sourceShown {};
        std::array<std::atomic<int>, numEnvelopes> envelopeStageShown {};
    };
}
