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

    /** Draws a whole table in perspective, with the frame at position picked out in a glow. */
    void drawTable (juce::Graphics& g, const Wavetables::Table& table, const Projection& projection,
                    int osc, float position, float glow, float lineScale = 1.0f, int stride = 1);
}

/** The play screen's display: both tables drawn across each other, one lying along the screen and one standing up.
    Moving across it (no click needed) sets the positions: up and down for oscillator 1, left and right for 2.
*/
class WaveViewport final : public juce::Component, private juce::Timer
{
public:
    explicit WaveViewport (CrosswaveProcessor&);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void moveTo (juce::Point<float>);
    void drawPositionGuides (juce::Graphics&, float position1, float position2);
    void drawLabels (juce::Graphics&, float position1, float position2);

    CrosswaveProcessor& processor;
    juce::RangedAudioParameter* shape1;
    juce::RangedAudioParameter* shape2;
    juce::RangedAudioParameter* position1;
    juce::RangedAudioParameter* position2;
    std::optional<juce::Point<float>> pointer;
    float glow = 0.0f;
};
