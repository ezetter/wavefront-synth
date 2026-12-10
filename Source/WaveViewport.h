#pragma once

#include "PluginProcessor.h"
#include "Wavetables.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace Look
{
    const juce::Colour background { 0xff0d1117 };
    const juce::Colour panel { 0xff161b22 };
    const juce::Colour outline { 0xff30363d };
    const juce::Colour text { 0xffc9d1d9 };
    const juce::Colour dimText { 0xff8b949e };
    const juce::Colour accent { 0xff58a6ff };

    /** How much larger every font in the app is than the size it's asked for: one place to make them all larger or
        smaller. */
    inline constexpr float fontScale = 1.12f;

    /** A font of a height, at the app's scale. */
    inline juce::FontOptions font (float height, int style = juce::Font::plain)
    {
        return juce::FontOptions (height * fontScale, style);
    }

    /** JUCE's own look, with the text of its buttons, boxes, menus, labels and message windows at the app's scale too.
        The app's own looks are made from it. */
    class Feel : public juce::LookAndFeel_V4
    {
    public:
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getAlertWindowTitleFont() override;
        juce::Font getAlertWindowMessageFont() override;
        juce::Font getAlertWindowFont() override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    };

    /** Each oscillator's colour, which drifts smoothly as its position moves through its table. */
    juce::Colour oscColour (int osc, float position, float brightness = 1.0f);

    /** Where a table's frames sit on screen: a frame's point at (along 0..1, value -1..1) is
        origin + along * alongAxis + value * valueAxis + frameFraction * depthAxis. */
    struct Projection
    {
        juce::Point<float> origin, alongAxis, valueAxis, depthAxis;

        juce::Point<float> at (float along, float value, float depth) const noexcept
        {
            return origin + alongAxis * along + valueAxis * value + depthAxis * depth;
        }
    };

    /** The frames a wavefront has passed through: how strongly each still shows (fading to 0), and the colour the
        wavefront had as it passed. */
    struct Trail
    {
        std::array<float, Wavetables::numFrames> strength {};
        std::array<float, Wavetables::numFrames> level {};      // how loud the oscillator was as it crossed each frame
        std::array<juce::Colour, Wavetables::numFrames> colour {};
        float lastPosition = -1.0f;
        int shape = -1, lastJumps = 0;

        /** Lights every frame the wavefront crossed since last time, as bright as the oscillator's level, and fades
            the rest. Jumps counts the times its position's been jumped rather than swept: one since last time leaves
            the wake of a half-second sweep from where it was to where it is. */
        void update (int osc, int newShape, float position, int jumps, float oscLevel, float secondsElapsed);
    };

    /** Draws a table in perspective, with the frame at position (the wavefront) picked out in a glow. With a trail,
        only the frames in the trail show behind it; without one, every frame does. Opacity fades all of it, from 0
        (unseen) to 1. */
    void drawTable (juce::Graphics& g, const Wavetables::Frames& frames, const Projection& projection,
                    int osc, float position, float glow, float lineScale = 1.0f, int stride = 1,
                    const Trail* trail = nullptr, float opacity = 1.0f);
}

/** The play screen's display: the tables of the oscillators that are on, drawn across each other, 1 and 3 lying along
    the screen and 2 and 4 standing up. Moving across it (no click needed) sets the positions: up and down for
    oscillators 1 and 3, left and right for 2 and 4, as the
    Pointer section of each position's editor has it (each can be turned off, or given another range or polarity). Moving with
    the mouse button held down leaves them where they are.
*/
class WaveViewport final : public juce::Component, private juce::Timer
{
public:
    explicit WaveViewport (WavefrontsProcessor&);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** Paints the app's icon picture into a square: the pad with all four oscillators' wavefronts sweeping through
        their starting tables, each with the ripples it leaves, and no labels. */
    static void paintIcon (juce::Graphics&, juce::Rectangle<float> area);

private:
    void timerCallback() override;
    /** Where the tables sit on the pad. Each wavefront runs right out to the pad's edges: oscillators 1 and 3 from the
        bottom to the top, 2 and 4 from the left to the right, each kept just far enough in that its wave stays on the
        pad. */
    struct Layout
    {
        std::array<Look::Projection, numOscillators> projections;
        float bottom, top;      // where an up-and-down wavefront is at positions 0 and 1
        float left, right;      // where a left-and-right one is at positions 0 and 1
    };

    Layout layout() const;
    static Layout layoutFor (juce::Rectangle<float> bounds);
    void moveTo (juce::Point<float>);
    int shapeOf (int osc) const;
    float opacityOf (int osc) const;
    void drawPositionGuides (juce::Graphics&, const Layout&, const std::array<float, numOscillators>& positions,
                             const std::array<float, numOscillators>& opacities);
    void drawLabels (juce::Graphics&, const std::array<float, numOscillators>& positions);

    WavefrontsProcessor& processor;
    std::array<juce::RangedAudioParameter*, numOscillators> shapes {};
    std::array<std::atomic<float>*, numOscillators> ons {};
    std::array<const Wavetables::Table*, numOscillators> shown {};
    std::optional<juce::Point<float>> pointer;
    float glow = 0.0f;
    std::array<Look::Trail, numOscillators> trails;
    double lastTick = 0.0;
};
