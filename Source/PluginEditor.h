#pragma once

#include "PluginProcessor.h"
#include "EffectsPage.h"
#include "ModulationPage.h"
#include "OscillatorsPage.h"
#include "WaveViewport.h"

#include <juce_audio_utils/juce_audio_utils.h>

/** The play screen: the wavetable pad filling the window, over a keyboard, with a Reset button at its top right that
    puts both wavefronts back where they start and starts the LFOs on them over. */
class PlayPage final : public juce::Component
{
public:
    explicit PlayPage (WavefrontsProcessor&);

    void resized() override;
    juce::MidiKeyboardComponent& getKeyboard() noexcept   { return keyboard; }

private:
    WaveViewport viewport;
    juce::MidiKeyboardComponent keyboard;
    juce::TextButton reset { "Reset" };
};

class WavefrontsEditor final : public juce::AudioProcessorEditor
{
public:
    explicit WavefrontsEditor (WavefrontsProcessor&);
    ~WavefrontsEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Page { play, oscillators, effects, modulation };
    void showPage (Page);

    juce::LookAndFeel_V4 lookAndFeel;
    PlayPage playPage;
    OscillatorsPage oscillatorsPage;
    EffectsPage effectsPage;
    ModulationPage modulationPage;
    juce::TextButton playTab { "Play" }, oscillatorsTab { "Oscillators" }, effectsTab { "Effects" }, modulationTab { "Modulation" };
};
