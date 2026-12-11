#pragma once

#include "WaveViewport.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace Look
{
    /** The LFOs' colour and the envelopes', for them and for what they move. */
    juce::Colour sourceColour (int source);

    /** Each filter's colour, numbered from 0. */
    juce::Colour filterColour (int filter);

    /** A colour from a range of hues around a dial's colour, as its arc and face are shaded: along goes from 0 (a
        little cooler) through 0.5 (the colour itself) to 1 (a little warmer and brighter). */
    juce::Colour shadeAround (juce::Colour, float along);
}

/** A parameter's dial, in the app's style: a metal disc with a dim track around it, the value lit along the track
    with a soft glow, the caption above and the value below. The lit arc sweeps through a range of hues around the
    dial's colour, and the disc's metal is shaded in that range too, its highlights and shadows tinted rather than
    white and black. Drag up and down (or round) to turn it,
    and double-click to put it back where it started.

    A dial whose control an LFO or envelope can move opens the modulation editor when it's right-clicked (or
    Control-clicked), to choose which. While one moves it, a ring outside its track, in the LFO's or envelope's
    colour, runs from where it's set to where it's been moved to, with the LFO's or envelope's name under it. */
class Dial final : public juce::Component, private juce::Timer
{
public:
    Dial (juce::AudioProcessorValueTreeState&, const juce::String& parameterID, const juce::String& caption, juce::Colour);
    ~Dial() override;

    void setColour (juce::Colour);

    /** Lights the track from its middle out to the value, for a control whose middle is where it does nothing, such
        as an envelope's curve (straight in the middle), rather than from its start. */
    void setLitFromMiddle (bool);

    /** Lets an LFO or envelope move the dial's control, which is one of Modulation's targets. */
    void setModulation (WavefrontsProcessor&, int target);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int preferredWidth = 84, preferredHeight = 104;

private:
    class Look;

    /** The knob, which leaves a right-click or Control-click to the dial rather than turning. */
    class Knob final : public juce::Slider
    {
    public:
        std::function<void()> onAlternateClick;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        bool alternateClick = false;
    };

    void timerCallback() override;
    void showModulationEditor();

    juce::SharedResourcePointer<Look> look;     // shared by every dial; declared first so it outlives the knob
    Knob knob;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    juce::String caption;
    juce::Colour colour;

    WavefrontsProcessor* processor = nullptr;
    int target = -1;
    Modulation::Movers shownMovers;
    float shownPosition = -1.0f;        // where it's been moved to, from 0 to 1, as last drawn
};

/** A parameter's on/off switch, in the app's style: a pill whose knob slides across and lights in the switch's colour
    when it's on, with an optional label beside it. */
class Switch final : public juce::Button
{
public:
    Switch (juce::AudioProcessorValueTreeState&, const juce::String& parameterID, const juce::String& label, juce::Colour);

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
    juce::Colour colour;
};
