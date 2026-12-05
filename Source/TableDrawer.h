#pragma once

#include "Wavetables.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Draws a new wavetable by hand, over the Oscillators screen. It has a few curves (2 to 10), each one cycle of a wave,
    spread evenly through the table from its first frame to its last. Each starts as a flat line across the middle of
    the frame; drag across the frame to draw it. The two ends of a curve are one point, so the wave joins up as it
    cycles: drawing at either end moves the other with it. The arrows (or the strip of curves at the bottom) switch
    between the curves, and the neighbouring curves show faintly behind the one being drawn.

    Done makes the table from the curves, crossfading from one to the next through it, and keeps it in the Custom
    category; Cancel throws the drawing away. */
class TableDrawer final : public juce::Component
{
public:
    TableDrawer();
    ~TableDrawer() override;

    /** Starts a fresh drawing for an oscillator (0 or 1), with every curve flat. */
    void start (int osc);
    int getOscillator() const noexcept      { return osc; }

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
    juce::Rectangle<float> thumbnailArea (int curve) const;
    juce::Colour colourOf (int curve) const;

    int osc = 0;
    int count = 4, shown = 0;
    std::array<Wavetables::Curve, Wavetables::mostCurves> curves {};

    std::unique_ptr<Canvas> canvas;
    juce::TextButton previous { juce::CharPointer_UTF8 ("\xe2\x97\x80") }, next { juce::CharPointer_UTF8 ("\xe2\x96\xb6") };
    juce::TextButton clear { "Flatten curve" }, cancel { "Cancel" }, done { "Done" };
    juce::Slider countSlider;
    juce::Rectangle<int> titleArea, curveLabelArea, countCaption, stripArea;
};
