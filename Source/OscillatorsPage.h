#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** One oscillator's choice of table: a tab for each category, and a tile for every table in the category shown, each
    with a small picture of the table. Right-clicking (or Control-clicking) a tile chooses an LFO or envelope to move
    the oscillator's position through its table, and the chosen tile then names it. */
class ShapeGrid final : public juce::Component, private juce::Timer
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
    void timerCallback() override;
    int positionTarget() const noexcept     { return osc == 0 ? Modulation::position1 : Modulation::position2; }

    WavefrontsProcessor& processor;
    const int osc;
    Modulation::Assignment shownAssignment;     // what moves the position, as last drawn
    const juce::String parameterID;
    juce::OwnedArray<Tile> tiles;               // one for every table, shown when its category is
    juce::OwnedArray<CategoryTab> tabs;
    juce::ParameterAttachment attachment;
    int selected = 0;
    int shownCategory = 0;
};

/** An oscillator's granularity: a slider from 8 steps through its table to 128, then Smooth at the far right, which
    crossfades between frames. Double-click it to put it back to Smooth. */
class GranularitySlider final : public juce::Component
{
public:
    GranularitySlider (WavefrontsProcessor&, int osc);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Slider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    const int osc;
};

/** The Oscillators screen: each oscillator's table, level and granularity, and the volume. */
class OscillatorsPage final : public juce::Component
{
public:
    explicit OscillatorsPage (WavefrontsProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ShapeGrid grid1, grid2;
    Dial level1, level2, volume;
    GranularitySlider granularity1, granularity2;
    int dividerY = 0;
};
