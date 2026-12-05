#pragma once

#include "PluginProcessor.h"
#include "SetupPage.h"
#include "WaveViewport.h"

#include <juce_audio_utils/juce_audio_utils.h>

/** The play screen: the wavetable pad filling the window, over a keyboard. */
class PlayPage final : public juce::Component
{
public:
    explicit PlayPage (WavefrontsProcessor&);

    void resized() override;
    juce::MidiKeyboardComponent& getKeyboard() noexcept   { return keyboard; }

private:
    WaveViewport viewport;
    juce::MidiKeyboardComponent keyboard;
};

class WavefrontsEditor final : public juce::AudioProcessorEditor
{
public:
    explicit WavefrontsEditor (WavefrontsProcessor&);
    ~WavefrontsEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showPage (bool play);

    juce::LookAndFeel_V4 lookAndFeel;
    PlayPage playPage;
    SetupPage setupPage;
    juce::TextButton playTab { "Play" }, setupTab { "Setup" };
};
