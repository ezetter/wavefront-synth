#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** One oscillator's choice of table: a tile for every table, each showing a small picture of it. */
class ShapeGrid final : public juce::Component
{
public:
    ShapeGrid (WavefrontsProcessor&, int osc);
    ~ShapeGrid() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Tile;

    void select (int index);

    const int osc;
    const juce::String parameterID;
    juce::OwnedArray<Tile> tiles;
    juce::ParameterAttachment attachment;
    int selected = 0;
};

/** The setup screen: each oscillator's table, and the mix between them. */
class SetupPage final : public juce::Component
{
public:
    explicit SetupPage (WavefrontsProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ShapeGrid grid1, grid2;
    juce::Slider mix, volume;
    juce::Label mixLabel, volumeLabel;
    juce::AudioProcessorValueTreeState::SliderAttachment mixAttachment, volumeAttachment;
    juce::Rectangle<int> mixArea;
};
