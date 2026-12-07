#pragma once

#include "PluginProcessor.h"
#include "EffectsPage.h"
#include "FiltersPage.h"
#include "ModulationPage.h"
#include "OscillatorsPage.h"
#include "PresetSearch.h"
#include "WaveViewport.h"

#include <juce_audio_utils/juce_audio_utils.h>

/** The on-screen keyboard. A key that's held down, whether played here or over MIDI, shimmers, cycling rapidly through
    the colours, each key a little ahead of the one below it. */
class ShimmerKeyboard final : public juce::MidiKeyboardComponent
{
public:
    ShimmerKeyboard (juce::MidiKeyboardState&, Orientation);

    void drawWhiteNote (int midiNoteNumber, juce::Graphics&, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int midiNoteNumber, juce::Graphics&, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour noteFillColour) override;

private:
    juce::Colour shimmerOf (int midiNoteNumber) const;
    bool anyKeyDown() const;

    juce::MidiKeyboardState& keys;
    juce::VBlankAttachment vblank;
};

/** The play screen: the wavetable pad filling the window, over a keyboard, with a Reset button at its top right that
    puts both wavefronts back where they start and starts every LFO over. */
class PlayPage final : public juce::Component
{
public:
    explicit PlayPage (WavefrontsProcessor&);

    void resized() override;
    juce::MidiKeyboardComponent& getKeyboard() noexcept   { return keyboard; }

private:
    WaveViewport viewport;
    ShimmerKeyboard keyboard;
    juce::TextButton reset { "Reset" };
};

class WavefrontsEditor final : public juce::AudioProcessorEditor,
                               private juce::Timer
{
public:
    explicit WavefrontsEditor (WavefrontsProcessor&);
    ~WavefrontsEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Page { play, oscillators, filters, effects, modulation };
    void showPage (Page);
    void showPresetSearch (bool);
    void timerCallback() override;

    juce::LookAndFeel_V4 lookAndFeel;
    PlayPage playPage;
    OscillatorsPage oscillatorsPage;
    FiltersPage filtersPage;
    EffectsPage effectsPage;
    ModulationPage modulationPage;
    juce::TextButton playTab { "Play" }, oscillatorsTab { "Oscillators" }, filtersTab { "Filters" }, effectsTab { "Effects" }, modulationTab { "Modulation" };

    // The presets, at the header's right, and the panel for finding one, which drops down over the screens.
    PresetBar presetBar;
    PresetSearch presetSearch;
};
