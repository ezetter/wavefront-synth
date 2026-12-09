#pragma once

#include "Controls.h"
#include "PluginProcessor.h"
#include "SampleLoader.h"
#include "TableDrawer.h"
#include "Tuning.h"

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
    bool shownReplaying = false;                // whether it replays its table as the sample went through it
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

/** An oscillator's tune, as EZ Synth has it: a slider from two octaves below the note to two octaves above, with a
    tick at each semitone and the intervals from the 2nd to the 15th, two octaves, marked and numbered either way.
    Dragging it snaps to whole semitones (unless Option is held), and on one it names the interval, such as
    "+7 st · perfect 5th". Double-click it to put it back in tune.

    The Zoom slider beside its caption shows less of the scale, down to a semitone either side, so small tunings are
    easy to set: zoomed in, it shows the part around the whole semitone nearest the tune, which stays put while the
    tune's dragged, and follows the tune when it's set from elsewhere, such as by a preset. Each oscillator's zoom is
    its own, saved with the sound, and sets how far modulation moves the tune: at its full range, across as much of
    the scale as is shown.

    Right-clicking (or Control-clicking) the tune chooses an LFO, envelope, velocity or MIDI controller to move it, as
    for a dial. While one does, a line in its colour runs along the track from where the tune's set to where it's
    been moved to, the figure follows it, and what moves it is named beside the figure. */
class TuneControl final : public juce::Component, private juce::Timer
{
public:
    TuneControl (WavefrontsProcessor&, int osc);
    ~TuneControl() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int preferredHeight = 58;

private:
    class Look;
    class TuneSlider;

    void showTune (float semitones);
    void moveWindow();
    double getSnapDistance() const;
    float xOf (float semitones) const;
    void timerCallback() override;

    WavefrontsProcessor& processor;
    const int osc;
    const juce::Colour colour;
    std::unique_ptr<Look> look;
    std::unique_ptr<TuneSlider> slider;
    juce::Slider zoomSlider;
    juce::ParameterAttachment attachment;
    juce::AudioProcessorValueTreeState::SliderAttachment zoomAttachment;
    Tuning::Window window;
    float tune = 0.0f;
    bool dragging = false;

    Modulation::Movers shownMovers;
    float shownMoved = 0.0f;        // the tune, as it's been moved to, in semitones, as last drawn

    juce::Rectangle<int> captionArea, zoomCaptionArea, tickArea;
};

/** How an oscillator replays a table resynthesised from a sample, in a bubble opened from its Replay button: whether
    it replays it at all (off, the table plays like any other, from its position); what it does at the sample's end,
    Once, One shot, Loop or Back and forth; and dials for how fast it goes through the sample, how much of the sample's
    own movement in pitch the note follows, and how much of the sample's noise is mixed in. */
class ReplayPanel final : public juce::Component
{
public:
    ReplayPanel (WavefrontsProcessor&, int osc);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showMode (int mode);
    void showOn (bool on);

    const int osc;
    const juce::Colour colour;
    Switch on;
    juce::OwnedArray<juce::TextButton> modes;
    Dial speed, pitch, noise;
    int shownMode = 0;
    bool shownOn = true;
    juce::ParameterAttachment modeAttachment, onAttachment;
    juce::Rectangle<int> titleArea, modeArea, noteArea;
};

/** An oscillator's Replay button, which shows under its granularity while its table is one resynthesised from a
    sample: lit while the oscillator replays it, and saying what the replay does at the sample's end. Clicking it
    opens the ReplayPanel. */
class ReplayButton final : public juce::Button
{
public:
    ReplayButton (WavefrontsProcessor&, int osc);

    /** Looks at how the replay's set, and draws itself again if that's changed. */
    void refresh();

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    WavefrontsProcessor& processor;
    const int osc;
    bool shownOn = false;
    int shownMode = -1;
};

/** The Oscillators screen: the four oscillators in a grid, each with its table, its tune under the tables, whether
    it's on, its level and its granularity, the volume at the right, and Randomize at the bottom left, which gives every oscillator a table chosen at random. An oscillator that's off shows faintly. Drawing a new table opens the
    drawer over all of it, and making one from a sample the sample loader. An oscillator whose table was resynthesised
    from a sample has a Replay button under its granularity, for how it plays the sample back. */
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
    juce::OwnedArray<TuneControl> tunes;
    juce::OwnedArray<ReplayButton> replays;
    Dial volume;
    juce::TextButton randomizeButton { "Randomize" };
    TableDrawer drawer;
    SampleLoader loader;
    int dividerX = 0, dividerY = 0, gridBottom = 0;
};
