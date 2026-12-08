#pragma once

#include "Controls.h"
#include "PluginProcessor.h"
#include "SampleLoader.h"
#include "TableDrawer.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** One oscillator's choice of table: a tab for each category, and a tile for every table in the category shown, each
    with a small picture of the table. Every tile shows Copy while the pointer's over it, and a drawn table's tile, or
    one made from a sample, Edit and Delete too. Right-clicking (or Control-clicking) a tile chooses an LFO or envelope to move
    the oscillator's position through its table, and the chosen tile then names it. */
class ShapeGrid final : public juce::Component, private juce::Timer
{
public:
    ShapeGrid (WavefrontsProcessor&, int osc);
    ~ShapeGrid() override;

    /** Called when the Custom category's Draw tile is clicked, to draw a new table for this oscillator. */
    std::function<void (int osc)> onDraw;

    /** Called when the Sample category's Load tile is clicked, to make a table from a sample for this oscillator. */
    std::function<void (int osc)> onLoadSample;

    /** Called when a drawn table's (or one made from a sample's) Edit is clicked. */
    std::function<void (int osc, int table)> onEdit;

    /** Called when a table's Copy button is clicked, to draw on a copy of it. */
    std::function<void (int osc, int table)> onCopy;

    /** Called when a drawn table's (or one made from a sample's) Delete is clicked. */
    std::function<void (int table)> onDelete;

    /** The table chosen. */
    int getSelected() const noexcept        { return selected; }

    /** Chooses a table, and shows its category. */
    void select (int index);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Tile;
    class CategoryTab;
    class DrawTile;
    void showCategory (int category);
    void timerCallback() override;
    int positionTarget() const noexcept     { return Modulation::positionTarget (osc); }

    WavefrontsProcessor& processor;
    const int osc;
    Modulation::Movers shownMovers;             // what moves the position, as last drawn
    Modulation::PointerAssignment shownPointer;
    const juce::String parameterID;
    juce::OwnedArray<Tile> tiles;               // one for every table, shown when its category is
    juce::OwnedArray<CategoryTab> tabs;
    std::unique_ptr<DrawTile> drawTile;         // last in the Custom category
    std::unique_ptr<DrawTile> sampleTile;       // last in the Sample category
    int shownCustomVersion = 0;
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

/** The Oscillators screen: the four oscillators in a grid, each with its table, whether it's on, its level and its
    granularity, the volume at the right, and Randomize at the bottom left, which gives every oscillator a table chosen at random. An oscillator that's off shows faintly. Drawing a new table opens the
    drawer over all of it, and making one from a sample the sample loader. */
class OscillatorsPage final : public juce::Component, private juce::Timer
{
public:
    explicit OscillatorsPage (WavefrontsProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void randomize();

    WavefrontsProcessor& processor;
    juce::OwnedArray<ShapeGrid> grids;
    juce::OwnedArray<Switch> ons;
    juce::OwnedArray<Dial> levels;
    juce::OwnedArray<GranularitySlider> granularities;
    Dial volume;
    juce::TextButton randomizeButton { "Randomize" };
    TableDrawer drawer;
    SampleLoader loader;
    int dividerX = 0, dividerY = 0, gridBottom = 0;
};
