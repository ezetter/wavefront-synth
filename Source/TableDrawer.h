#pragma once

#include "Wavetables.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Drawing a line of points onto a curve. Points are (x, value): x from 0 to curvePoints along the cycle (the far end
    being point 0 again), value from -1 to 1. */
namespace PointLines
{
    /** Puts a curve back to how it was before the line was begun, then draws the line through the points: straight
        from each to the next, or curved, as a smooth curve passing through each in turn. A curved line begun on the
        curve leaves it heading the way the curve was. valueScale says how tall a value step is against a step
        along, on screen, so the curve bends evenly as it's seen. */
    void draw (Wavetables::Curve& curve, const Wavetables::Curve& before, const std::vector<juce::Point<float>>& points,
               bool curved, bool begunOnCurve, float valueScale = 1.0f);

    /** The curve's value at a point along it (0 to curvePoints, wrapping round), read between its points. */
    float valueAt (const Wavetables::Curve& curve, float x);
}

/** Draws a new wavetable by hand, over the Oscillators screen. It has a few curves (2 to 32), each one cycle of a wave,
    spread evenly through the table from its first frame to its last. Each starts as a flat line across the middle of
    the frame; drag across the frame to draw it. The two ends of a curve are one point, so the wave joins up as it
    cycles: drawing at either end moves the other with it. Cmd-Z undoes, a step at a time, and Shift-Cmd-Z redoes.

    Points mode draws lines of points instead: each click carries the line on from the last point to it, straight or
    curved smoothly through the points. A line begun on the curve starts there, leaving the curve before it as it was;
    begun anywhere else, it starts from the curve's left end. Double-click, Return or Escape finishes it. The arrows (or the strip of curves at the bottom) switch
    between the curves, and the neighbouring curves show faintly behind the one being drawn.

    Done makes the table from the curves, crossfading from one to the next through it, and keeps it in the Custom
    category (or, when a drawn table's being drawn again, in its place); Cancel throws the drawing away. */
class TableDrawer final : public juce::Component
{
public:
    TableDrawer();
    ~TableDrawer() override;

    /** Starts a fresh drawing for an oscillator (0 or 1), with every curve flat. */
    void start (int osc);

    /** Opens a drawn table's curves to draw them again, for an oscillator (0 or 1). */
    void edit (int osc, int table);

    /** Starts a new drawing from a copy of any table, built-in or drawn (Wavetables::curvesFrom), for an oscillator
        (0 or 1). Done keeps it as a new table in Custom, leaving the table copied as it was. Until something's drawn
        on it, changing how many curves there are takes that many afresh from the table copied. */
    void copy (int osc, int table);

    int getOscillator() const noexcept      { return osc; }

    /** The drawn table being drawn again, or -1 for a new one. */
    int getEditing() const noexcept         { return editing; }

    /** Called with the curves when Done's pressed, and with none when Cancel is. */
    std::function<void (const std::vector<Wavetables::Curve>&)> onFinish;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class Canvas;

    void show (int curve);
    void setCount (int count);
    void setPointsMode (bool);

    /** Undo and redo (Cmd-Z and Shift-Cmd-Z): each stroke, point placed, flattening and change in how many curves
        there are is a step. */
    struct LineState
    {
        std::vector<juce::Point<float>> placed;
        Wavetables::Curve before {};
        bool begunOnCurve = false;
    };

    struct Snapshot
    {
        std::array<Wavetables::Curve, Wavetables::mostCurves> curves {};
        int count = 0, shown = 0;
        LineState line;
    };

    /** Keeps the drawing as it is now, to come back to, before it's changed. */
    void remember();
    void undo();
    void redo();
    Snapshot snapshot() const;
    void restore (const Snapshot&);

    std::vector<Snapshot> undoSteps, redoSteps;
    juce::Rectangle<float> thumbnailArea (int curve) const;
    juce::Colour colourOf (int curve) const;

    int osc = 0, editing = -1, copiedFrom = -1;
    bool untouchedCopy = false;
    int count = 4, shown = 0;
    bool pointsMode = false, curvedLines = false, lineCaptionShown = false;
    std::array<Wavetables::Curve, Wavetables::mostCurves> curves {};

    std::unique_ptr<Canvas> canvas;
    juce::TextButton previous { juce::CharPointer_UTF8 ("\xe2\x97\x80") }, next { juce::CharPointer_UTF8 ("\xe2\x96\xb6") };
    juce::TextButton clear { "Flatten curve" }, cancel { "Cancel" }, done { "Done" };
    juce::TextButton freeform { "Freeform" }, pointsButton { "Points" }, straight { "Straight" }, curvedButton { "Curved" };
    juce::Slider countSlider;
    juce::Rectangle<int> titleArea, curveLabelArea, countCaption, modeCaption, lineCaption, stripArea;
};
