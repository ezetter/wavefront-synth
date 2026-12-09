#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "Chorus.h"
#include "Delay.h"
#include "FilterStage.h"
#include "Modulation.h"
#include "Replaying.h"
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

    /** Each oscillator's (numbered from 0) table, position, level, granularity, and whether it's on. */
    inline juce::String shape (int osc)         { return "shape" + juce::String (osc + 1); }
    inline juce::String position (int osc)      { return "position" + juce::String (osc + 1); }
    inline juce::String level (int osc)         { return "level" + juce::String (osc + 1); }
    inline juce::String granularity (int osc)   { return "granularity" + juce::String (osc + 1); }
    inline juce::String oscOn (int osc)         { return "osc" + juce::String (osc + 1) + "On"; }
    inline juce::String tune (int osc)          { return "tune" + juce::String (osc + 1); }
    inline juce::String tuneZoom (int osc)      { return "tuneZoom" + juce::String (osc + 1); }

    /** How each oscillator (numbered from 0) plays a table resynthesised from a sample (see Replaying): whether it
        replays it as the sample went, what it does at the sample's end, how fast it goes through it, how much of the
        sample's own movement in pitch it follows, and how much of its noise is mixed in. */
    inline juce::String replay (int osc)        { return "replay" + juce::String (osc + 1); }
    inline juce::String replayMode (int osc)    { return "replayMode" + juce::String (osc + 1); }
    inline juce::String replaySpeed (int osc)   { return "replaySpeed" + juce::String (osc + 1); }
    inline juce::String replayPitch (int osc)   { return "replayPitch" + juce::String (osc + 1); }
    inline juce::String replayNoise (int osc)   { return "replayNoise" + juce::String (osc + 1); }

    /** A filter's parameters, numbered from 0: what's "On", "Type", "Cutoff", "Resonance", "Width", "Q", "Depth",
        and "Osc1" to "Osc4" (whether each oscillator goes through it; see filterSend()). */
    inline juce::String filter (int filter, const char* what)     { return "filter" + juce::String (filter + 1) + what; }
    inline juce::String filterSend (int f, int osc)               { return filter (f, ("Osc" + juce::String (osc + 1)).toRawUTF8()); }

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

    /** Each effect's master mix: each oscillator's own mix is a share of it, so at 50% master an oscillator at 50%
        gets 25%. */
    inline constexpr auto chorusMaster = "chorusMix";
    inline constexpr auto delayMaster = "delayMix";
    inline constexpr auto reverbMaster = "reverbMix";

    /** Each oscillator's (numbered from 0) mix of each effect, as a share of the effect's master mix. */
    inline juce::String chorusMix (int osc)     { return "chorusMix" + juce::String (osc + 1); }
    inline juce::String delayMix (int osc)      { return "delayMix" + juce::String (osc + 1); }
    inline juce::String reverbMix (int osc)     { return "reverbMix" + juce::String (osc + 1); }
}

using Modulation::numOscillators;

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
        how far what every note shares moves it (an LFO and a MIDI controller), and whether an envelope and
        velocity move it too, and by how much, which each note works out for itself. */
    struct VoiceTarget
    {
        std::vector<float> setTo, sharedOffset;
        int envelope = -1;
        bool byVelocity = false;
        float envelopeScale = 0.0f, velocityScale = 0.0f;
        float offsetScale = 1.0f;       // how much of what moves it counts: less for a tune zoomed in
    };

    std::array<VoiceTarget, Modulation::numVoiceTargets> targets;
    std::array<Modulation::EnvelopeSteps, Modulation::numEnvelopes> envelopes {};

    /** How fast each oscillator fades once its note's let go, each sample: over the release of the longest envelope
        on its level or the volume, or the usual release if none. */
    std::array<float, numOscillators> releaseFactor { 1.0f, 1.0f, 1.0f, 1.0f };

    /** Each oscillator's table, granularity, and whether it's on: one that's off is silent, and isn't played. */
    std::array<const Wavetables::Table*, numOscillators> tables {};
    std::array<int, numOscillators> granularity { Granularity::smooth, Granularity::smooth, Granularity::smooth, Granularity::smooth };
    std::array<bool, numOscillators> on { true, true, false, false };

    /** Whether each oscillator replays its table as the sample it was resynthesised from went, and how. Only a table
        with a replay is played that way: any other plays as ever, whatever this says. */
    std::array<bool, numOscillators> replayOn { true, true, true, true };
    std::array<Replaying::Settings, numOscillators> replays {};

    /** Each filter: whether it's on, its type, and whether each oscillator goes through it. Its cutoff and the rest
        are among the targets, which each note works out for itself. */
    struct Filter
    {
        bool on = false;
        FilterType type = FilterType::lowPass;
        std::array<bool, numOscillators> sends { true, true, true, true };
    };

    std::array<Filter, Modulation::numFilters> filters {};
};

class WavefrontsProcessor final : public juce::AudioProcessor,
                                  private juce::AudioProcessorValueTreeState::Listener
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

    /** Where an oscillator (numbered from 0) is playing in its table, from 0 to 1: its moved position, snapped to a
        frame when its granularity isn't smooth. While a note's replaying its table, it's where the newest such note
        has got to through it. */
    float getPlayedPosition (int osc) const;

    /** Plays a sound through the output as it is, over whatever else is playing and past the effects: mono, at its
        own sample rate, with a full-scale sound about as loud as a note. For hearing a sample, and the table made
        from it, side by side before it's kept. Playing another stops the one before. */
    void playPreview (std::shared_ptr<const std::vector<float>> sound, double sampleRate);
    void stopPreview();
    bool isPreviewPlaying() const noexcept                  { return previewPlaying.load (std::memory_order_relaxed); }

    /** Whether an oscillator (numbered from 0) is switched on. */
    bool isOscillatorOn (int osc) const     { return oscParams[(size_t) osc].on->load() >= 0.5f; }

    /** A filter's settings, numbered from 0, as the newest note has them at the end of the last block played: as
        they're set, moved by anything on them. And whether each oscillator goes through it. */
    FilterStage::Settings getShownFilter (int filter) const;
    std::array<bool, numOscillators> getFilterSends (int filter) const;

    double getPreparedSampleRate() const noexcept           { return preparedSampleRate; }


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

    //==================================================================================================================
    // Presets: the whole sound, saved in a file, as EZ Synth has them. These are for the message thread.

    static constexpr auto presetExtension = ".wavefronts";
    static constexpr auto initPresetName = "Init";

    /** Where presets are kept: ~/Documents/Wavefronts/Presets. */
    static juce::File getPresetFolder();

    /** The presets in a folder, in order of name, numbers counted as numbers. */
    static juce::Array<juce::File> findPresets (const juce::File& folder = getPresetFolder());

    /** Saves the whole sound as a preset named after the file, which is given the preset extension if it hasn't got
        it, in a category, one of getPresetCategories(), or the preset's own if none is given, and with a label the
        menu shows after its name, or Custom if none is given. Returns false if the file couldn't be written. */
    bool savePreset (const juce::File&, const juce::String& category = {}, const juce::String& label = {});

    /** Loads a preset. Returns false, and leaves the sound alone, if the file isn't one. */
    bool loadPreset (const juce::File&);

    /** Goes back to the sound the synth starts with. */
    void loadInitPreset();

    /** The presets that come with Wavefronts, which are built into it, in order of name. */
    static juce::StringArray getFactoryPresetNames();

    /** Loads one of the factory presets. Returns false, and leaves the sound alone, if there's none by that name. */
    bool loadFactoryPreset (const juce::String& name);

    /** Whether the preset last loaded is a factory preset. A factory preset has no file, so it can't be saved over. */
    bool isFactoryPreset() const noexcept               { return factoryPreset; }

    /** The name of the preset last loaded or saved, or Init. */
    juce::String getPresetName() const                  { return presetName; }

    /** The file of the preset last loaded or saved, or none for Init or a factory preset. */
    juce::File getPresetFile() const                    { return presetFile; }

    /** Whether the sound has been changed since its preset was loaded or saved: any control, or what moves one. */
    bool isPresetEdited();

    /** Goes up whenever a preset is loaded or saved. */
    int getPresetVersion() const noexcept               { return presetVersion; }

    /** The categories presets are put in, in the order they're listed, Other last. A preset with none, such as Init,
        is in Other. */
    static juce::StringArray getPresetCategories();
    static constexpr auto otherCategory = "Other";

    /** The category of the preset last loaded or saved, which is saved with it. */
    juce::String getPresetCategory() const              { return presetCategory; }

    /** The category a preset's file, or a factory preset, is in, read from its file without loading it. */
    static juce::String getPresetCategory (const juce::File&);
    static juce::String getFactoryPresetCategory (const juce::String& name);

    /** The labels the menu shows after a preset's name: Factory for a factory preset, and for one of the user's own,
        the label it was saved with, Custom if none. */
    static constexpr auto factoryLabel = "Factory";
    static constexpr auto customLabel = "Custom";

    /** The label a preset's file was saved with, read from its file without loading it, or Custom. */
    static juce::String getPresetLabel (const juce::File&);

private:
    /** The whole sound: the parameters, what moves them, and the curves of any drawn table it plays. */
    juce::ValueTree createSoundState();

    /** Sets the whole sound from one createSoundState() made, without counting it as editing the preset. */
    void loadSoundState (juce::ValueTree);

    /** Loads a preset's XML as a preset of that name. */
    bool loadPresetXml (const juce::XmlElement*, const juce::String& name);

    void parameterChanged (const juce::String& parameterID, float newValue) override;

    juce::ValueTree initState;
    juce::String presetName { initPresetName }, presetCategory { otherCategory };
    juce::File presetFile;
    bool factoryPreset = false, loadingSound = false;
    std::atomic<bool> presetEdited { false };
    int presetVersion = 0;

    // What moved the controls as the preset was loaded or saved, to tell when that's changed.
    juce::ValueTree modulationAsLoaded;
    int seenModulationVersion = -1;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::Synthesiser synth;
    BlockControls controls;
    std::array<juce::SmoothedValue<float>, numOscillators> positions, levels, tunes;     // tunes along their travel, 0 to 1
    juce::SmoothedValue<float> volume;

    // The effects, a chain for each oscillator, and the buffer the voices play into for them: each oscillator in
    // stereo (channels 0 and 1 for oscillator 1, 2 and 3 for oscillator 2, and so on), whatever the output's channels.
    std::array<Chorus, numOscillators> chorus;
    std::array<Delay, numOscillators> delay;
    std::array<Reverb, numOscillators> reverb;
    juce::AudioBuffer<float> effectsBuffer;
    double tempo = 120.0;
    double preparedSampleRate = 44100.0;     // as prepareToPlay was given it, which a host might not set as the processor's own

    /** How long the delay waits, in milliseconds: its time, or its note at the tempo if it's synced. */
    float getDelayTime() const;

    /** How much of an effect is mixed in for an oscillator: its own mix as a share of the effect's master mix, or
        none when the effect's switched off, so it plays dry and rests. */
    float mixOf (const std::atomic<float>* on, int masterTarget, int mixTarget) const;

    /** A target's value for the block just begun, in its own range: where it's set, moved by its LFO or envelope as
        it is at the end of the block. */
    float valueOf (int target) const;

    /** How much of what moves a target counts: all of it, but for a tune, less the further its slider's zoomed in. */
    float offsetScaleOf (int target) const;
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
    std::array<const Wavetables::Table*, numOscillators> playing {};

    // Where the newest note replaying each oscillator's table has got to in it, or -1 while none is.
    std::array<std::atomic<float>, numOscillators> replayedPositions { -1.0f, -1.0f, -1.0f, -1.0f };

    // The preview: its sound is only ever swapped or let go of on the message thread, under the lock, which the
    // audio thread only tries for, playing nothing that block if it can't have it.
    juce::SpinLock previewLock;
    std::shared_ptr<const std::vector<float>> previewSound;
    double previewRate = 44100.0, previewPlace = 0.0;
    std::atomic<bool> previewPlaying { false };

    struct OscillatorParams
    {
        std::atomic<float>* shape = nullptr, * position = nullptr, * level = nullptr, * granularity = nullptr, * on = nullptr;
        std::atomic<float>* tune = nullptr, * tuneZoom = nullptr;
        std::atomic<float>* replay = nullptr, * replayMode = nullptr, * replaySpeed = nullptr, * replayPitch = nullptr, * replayNoise = nullptr;
    };

    std::array<OscillatorParams, numOscillators> oscParams {};
    std::atomic<float>* volumeParam = nullptr;

    struct FilterParams
    {
        std::atomic<float>* on, * type;
        std::array<std::atomic<float>*, numOscillators> sends;
    };

    std::array<FilterParams, Modulation::numFilters> filterParams {};

    // In a saved sound, alongside the parameters: the curves of the drawn tables it plays.
    inline static const juce::Identifier drawnTablesType { "DrawnTables" };
    inline static const juce::Identifier sampledTablesType { "SampleTables" };

    struct EffectParams
    {
        std::atomic<float>* chorusOn, * chorusRate, * chorusDepth, * chorusDelay, * chorusFeedback;
        std::atomic<float>* delayOn, * delaySync, * delayTime, * delayDivision, * delayFeedback;
        std::atomic<float>* reverbOn, * reverbDelay, * reverbSize, * reverbDecay;
    } fx {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavefrontsProcessor)
};
