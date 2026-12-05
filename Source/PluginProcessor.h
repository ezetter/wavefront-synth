#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "Wavetables.h"

#include <atomic>

namespace ParamIDs
{
    inline constexpr auto shape1 = "shape1";
    inline constexpr auto shape2 = "shape2";
    inline constexpr auto position1 = "position1";
    inline constexpr auto position2 = "position2";
    inline constexpr auto mix = "mix";
    inline constexpr auto volume = "volume";
}

/** Per-sample control values for one block, shared by every voice. */
struct BlockControls
{
    std::vector<float> position1, position2, gain1, gain2;
    const Wavetables::Table* table1 = nullptr;
    const Wavetables::Table* table2 = nullptr;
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
    double getTailLengthSeconds() const override            { return 0.5; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;
    juce::MidiKeyboardState keyboardState;

    /** How loud the output is, smoothed, for the visuals: 0 is silent. */
    float getOutputLevel() const noexcept                   { return outputLevel.load (std::memory_order_relaxed); }

    /** Sets a parameter from the editor, as if a host had, with the value in its own range. */
    void setParameterValue (const juce::String& id, float value);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::Synthesiser synth;
    BlockControls controls;
    juce::SmoothedValue<float> position1, position2, mix, volume;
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
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* volumeParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavefrontsProcessor)
};
