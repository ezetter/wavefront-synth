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

    /** The frames a wavefront has passed through: how strongly each still shows (fading to 0 a quarter of the table
        behind the wavefront), and the colour the wavefront had as it passed. */
    struct Trail
    {
        std::array<float, Wavetables::numFrames> strength {};
        std::array<bool, Wavetables::numFrames> lit {};         // crossed, and not yet left too far behind
        std::array<float, Wavetables::numFrames> left {};       // turned away from: how strongly each still shows
        std::array<float, Wavetables::numFrames> level {};      // how loud the oscillator was as it crossed each frame
        std::array<juce::Colour, Wavetables::numFrames> colour {};
        float lastPosition = -1.0f;
        int shape = -1, lastJumps = 0;

        /** Lights every frame the wavefront crossed since last time, as bright as the oscillator's level, and fades
            each by how far behind the wavefront it is. Those it turns back from fade away over time instead. Jumps counts the times its position's been jumped rather than swept: one since last time leaves
            no ripples, since what it skipped is still to come. */
        void update (int osc, int newShape, float position, int jumps, float oscLevel, float secondsElapsed);
    };

    /** Draws a table in perspective, with the frame at position (the wavefront) picked out in a glow. With a trail,
        only the frames in the trail show behind it; without one, every frame does. Opacity fades all of it, from 0
        (unseen) to 1. */
    void drawTable (juce::Graphics& g, const Wavetables::Frames& frames, const Projection& projection,
                    int osc, float position, float glow, float lineScale = 1.0f, int stride = 1,
                    const Trail* trail = nullptr, float opacity = 1.0f);
}

/** The play screen's display: both tables drawn across each other, one lying along the screen and one standing up.
    Moving across it (no click needed) sets the positions: up and down for oscillator 1, left and right for 2.
    Moving with the mouse button held down leaves them where they are.
*/
class WaveViewport final : public juce::Component, private juce::Timer
{
public:
    explicit WaveViewport (WavefrontsProcessor&);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    /** Where both tables sit on the pad. Each wavefront runs right out to the pad's edges: oscillator 1's from the
        bottom to the top, oscillator 2's from the left to the right, each kept just far enough in that its wave
        stays on the pad. */
    struct Layout
    {
        Look::Projection lying, standing;
        float bottom, top;      // where oscillator 1's wavefront is at positions 0 and 1
        float left, right;      // where oscillator 2's wavefront is at positions 0 and 1
    };

    Layout layout() const;
    void moveTo (juce::Point<float>);
    void drawPositionGuides (juce::Graphics&, const Layout&, float position1, float position2, float level1, float level2);
    void drawLabels (juce::Graphics&, float position1, float position2);

    WavefrontsProcessor& processor;
    juce::RangedAudioParameter* shape1;
    juce::RangedAudioParameter* shape2;
    juce::RangedAudioParameter* position1;
    juce::RangedAudioParameter* position2;
    const Wavetables::Table* shown1;
    const Wavetables::Table* shown2;
    std::optional<juce::Point<float>> pointer;
    float glow = 0.0f;
    Look::Trail trail1, trail2;
    double lastTick = 0.0;
};
