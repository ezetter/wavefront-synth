#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "Chorus.h"
#include "Delay.h"
#include "FilterStage.h"
#include "Modulation.h"
#include "Reverb.h"
#include "Wavetables.h"

#include <atomic>

namespace ParamIDs
{
    inline constexpr auto shape1 = "shape1";
    inline constexpr auto shape2 = "shape2";
    inline constexpr auto position1 = "position1";
    inline constexpr auto position2 = "position2";
    inline constexpr auto level1 = "level1";
    inline constexpr auto level2 = "level2";
    inline constexpr auto volume = "volume";
    inline constexpr auto granularity1 = "granularity1";
    inline constexpr auto granularity2 = "granularity2";

    /** A filter's parameters, numbered from 0: what's "On", "Type", "Cutoff", "Resonance", "Width", "Q", "Depth",
        "Osc1" and "Osc2" (whether each oscillator goes through it). */
    inline juce::String filter (int filter, const char* what)     { return "filter" + juce::String (filter + 1) + what; }

    // The effects, which run in a chain, chorus, then delay, then reverb, each switched off to begin with. Each
    // oscillator goes through its own chain, so each effect has a mix for each oscillator.
    inline constexpr auto chorusOn = "chorusOn";
    inline constexpr auto chorusRate = "chorusRate";
    inline constexpr auto chorusDepth = "chorusDepth";
    inline constexpr auto chorusDelay = "chorusDelay";
    inline constexpr auto chorusFeedback = "chorusFeedback";
    inline constexpr auto chorusMix1 = "chorusMix1";
    inline constexpr auto chorusMix2 = "chorusMix2";

    inline constexpr auto delayOn = "delayOn";
    inline constexpr auto delaySync = "delaySync";
    inline constexpr auto delayTime = "delayTime";
    inline constexpr auto delayDivision = "delayDivision";
    inline constexpr auto delayFeedback = "delayFeedback";
    inline constexpr auto delayMix1 = "delayMix1";
    inline constexpr auto delayMix2 = "delayMix2";

    inline constexpr auto reverbOn = "reverbOn";
    inline constexpr auto reverbDelay = "reverbDelay";
    inline constexpr auto reverbSize = "reverbSize";
    inline constexpr auto reverbDecay = "reverbDecay";
    inline constexpr auto reverbMix1 = "reverbMix1";
    inline constexpr auto reverbMix2 = "reverbMix2";
}

/** How an oscillator moves through its table. Smooth (the most) crossfades between neighbouring frames, so a sweep
    morphs. Any other setting, from 8 to 128, splits the table into that many steps, each playing one frame alone with
    no crossfade, so a sweep jumps from frame to frame as it reaches each step. */
namespace Granularity
{
    inline constexpr int fewest = 8, most = 128, smooth = most + 1;

    /** Where in a table to play for a position (0 to 1): the position itself when smooth, otherwise exactly on the
        frame of the step the position falls in, the steps evenly spread from the first frame to the last. */
    inline float snap (float position, int steps) noexcept
    {
        if (steps >= smooth || steps < 2)
            return position;

        const auto step = juce::jlimit (0, steps - 1, (int) (juce::jlimit (0.0f, 1.0f, position) * (float) steps));
        const auto frame = juce::roundToInt ((float) step * (float) (Wavetables::numFrames - 1) / (float) (steps - 1));
        return (float) frame / (float) (Wavetables::numFrames - 1);
    }
}

/** The controls for one block, shared by every voice, from which each voice works out its own positions and levels. */
struct BlockControls
{
    /** One of the controls each note has its own of (Modulation's voice targets): where it's set, sample by sample,
        how far something every note shares moves it (an LFO or a MIDI controller), and whether an envelope or
        velocity moves it instead, which each note works out for itself. */
    struct VoiceTarget
    {
        std::vector<float> setTo, sharedOffset;
        int envelope = -1;
        bool byVelocity = false;
        float scale = 0.0f;
    };

    std::array<VoiceTarget, Modulation::numVoiceTargets> targets;
    std::array<Modulation::EnvelopeSteps, Modulation::numEnvelopes> envelopes {};

    /** How fast each oscillator fades once its note's let go, each sample: over the release of the longest envelope
        on its level or the volume, or the usual release if none. */
    std::array<float, 2> releaseFactor { 1.0f, 1.0f };

    const Wavetables::Table* table1 = nullptr;
    const Wavetables::Table* table2 = nullptr;
    std::array<int, 2> granularity { Granularity::smooth, Granularity::smooth };

    /** Each filter: whether it's on, its type, and whether each oscillator goes through it. Its cutoff and the rest
        are among the targets, which each note works out for itself. */
    struct Filter
    {
        bool on = false;
        FilterType type = FilterType::lowPass;
        std::array<bool, 2> sends { true, true };
    };

    std::array<Filter, Modulation::numFilters> filters {};
};

class WavefrontsProcessor final : public juce::AudioProcessor
{
public:
    WavefrontsProcessor();
    ~WavefrontsProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return true; }

    const juce::String getName() const override             { return JucePlugin_Name; }
    bool acceptsMidi() const override                       { return true; }
    bool producesMidi() const override                      { return false; }
    bool isMidiEffect() const override                      { return false; }
    double getTailLengthSeconds() const override            { return ::Reverb::longestDecay; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;
    juce::MidiKeyboardState keyboardState;

    /** The LFOs and envelopes, and what each moves. */
    Modulation::Engine modulation;

    /** Where a target's been moved to along its travel, from 0 to 1, as of the last block played: where it's set,
        plus how far an LFO or envelope has moved it. */
    float getMovedPosition (int target) const;

    /** Where an oscillator (0 or 1) is playing in its table, from 0 to 1: its moved position, snapped to a frame when
        its granularity isn't smooth. */
    float getPlayedPosition (int osc) const;

    /** A filter's settings, numbered from 0, as the newest note has them at the end of the last block played: as
        they're set, moved by anything on them. And whether each oscillator goes through it. */
    FilterStage::Settings getShownFilter (int filter) const;
    std::array<bool, 2> getFilterSends (int filter) const;

    double getPreparedSampleRate() const noexcept           { return preparedSampleRate; }

    /** Puts both positions back where they start, as if nothing had moved them, and starts every LFO over from the
        beginning of its wave. */
    void resetPositions();

    /** How loud the output is, smoothed, for the visuals: 0 is silent. */
    float getOutputLevel() const noexcept                   { return outputLevel.load (std::memory_order_relaxed); }

    /** Sets a parameter from the editor, as if a host had, with the value in its own range. */
    void setParameterValue (const juce::String& id, float value);

    /** A room the reverb can be set to at once: its pre-delay in milliseconds, its size, and its decay in seconds. */
    struct ReverbRoom
    {
        juce::String name;
        float preDelay, size, decay;
    };

    /** The reverb's rooms, smallest to largest. */
    static const std::vector<ReverbRoom>& getReverbRooms();

    /** Sets the reverb's pre-delay, size and decay to one of getReverbRooms(). */
    void setReverbRoom (int room);

    /** Which of getReverbRooms() the reverb is set to, or -1 if none of them. */
    int getReverbRoom() const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::Synthesiser synth;
    BlockControls controls;
    juce::SmoothedValue<float> position1, position2, level1, level2, volume;

    // The effects, a chain for each oscillator, and the buffer the voices play into for them: each oscillator in
    // stereo (channels 0 and 1 for oscillator 1, 2 and 3 for oscillator 2), whatever the output's channels.
    std::array<Chorus, 2> chorus;
    std::array<Delay, 2> delay;
    std::array<Reverb, 2> reverb;
    juce::AudioBuffer<float> effectsBuffer;
    double tempo = 120.0;
    double preparedSampleRate = 44100.0;     // as prepareToPlay was given it, which a host might not set as the processor's own

    /** How long the delay waits, in milliseconds: its time, or its note at the tempo if it's synced. */
    float getDelayTime() const;

    /** How much of an effect is mixed in for an oscillator: none when it's switched off, so it plays dry and rests. */
    float mixOf (const std::atomic<float>* on, int mixTarget) const;

    /** A target's value for the block just begun, in its own range: where it's set, moved by its LFO or envelope as
        it is at the end of the block. */
    float valueOf (int target) const;
    std::array<juce::RangedAudioParameter*, Modulation::numTargets> targetParameters {};
    std::array<std::atomic<float>*, Modulation::numTargets> targetValues {};
    std::atomic<float> outputLevel { 0.0f };

    /** Makes each oscillator's table in the background when a new one is chosen, so the audio never waits for it. */
    class TableMaker final : public juce::Thread
    {
    public:
        explicit TableMaker (WavefrontsProcessor& p) : Thread ("Wavefronts tables"), processor (p) {}
        void run() override;

    private:
        WavefrontsProcessor& processor;
    };

    TableMaker tableMaker { *this };

    // The tables playing now. A newly chosen table takes over once it has been made.
    const Wavetables::Table* playing1 = nullptr;
    const Wavetables::Table* playing2 = nullptr;

    std::atomic<float>* shape1Param = nullptr;
    std::atomic<float>* shape2Param = nullptr;
    std::atomic<float>* position1Param = nullptr;
    std::atomic<float>* position2Param = nullptr;
    std::atomic<float>* level1Param = nullptr;
    std::atomic<float>* level2Param = nullptr;
    std::atomic<float>* volumeParam = nullptr;
    std::atomic<float>* granularityParam[2] {};

    struct FilterParams
    {
        std::atomic<float>* on, * type, * sends[2];
    };

    std::array<FilterParams, Modulation::numFilters> filterParams {};

    // In a saved sound, alongside the parameters: the curves of the drawn tables it plays.
    inline static const juce::Identifier drawnTablesType { "DrawnTables" };

    struct EffectParams
    {
        std::atomic<float>* chorusOn, * chorusRate, * chorusDepth, * chorusDelay, * chorusFeedback, * chorusMix[2];
        std::atomic<float>* delayOn, * delaySync, * delayTime, * delayDivision, * delayFeedback, * delayMix[2];
        std::atomic<float>* reverbOn, * reverbDelay, * reverbSize, * reverbDecay, * reverbMix[2];
    } fx {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavefrontsProcessor)
};
