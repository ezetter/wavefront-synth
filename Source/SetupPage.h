#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** One oscillator's choice of table: a tab for each category, and a tile for every table in the category shown, each
    with a small picture of the table. */
class ShapeGrid final : public juce::Component
{
public:
    ShapeGrid (WavefrontsProcessor&, int osc);
    ~ShapeGrid() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Tile;
    class CategoryTab;

    void select (int index);
    void showCategory (int category);

    const int osc;
    const juce::String parameterID;
    juce::OwnedArray<Tile> tiles;               // one for every table, shown when its category is
    juce::OwnedArray<CategoryTab> tabs;
    juce::ParameterAttachment attachment;
    int selected = 0;
    int shownCategory = 0;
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
