#pragma once

#include "WaveViewport.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

/** A parameter's dial, in the app's style: a dark disc with a dim track around it, the value lit along the track in
    the dial's colour with a soft glow, the caption above and the value below. Drag up and down (or round) to turn it,
    and double-click to put it back where it started. */
class Dial final : public juce::Component
{
public:
    Dial (juce::AudioProcessorValueTreeState&, const juce::String& parameterID, const juce::String& caption, juce::Colour);
    ~Dial() override;

    void setColour (juce::Colour);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int preferredWidth = 84, preferredHeight = 104;

private:
    class Look;

    juce::SharedResourcePointer<Look> look;     // shared by every dial; declared first so it outlives the knob
    juce::Slider knob;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    juce::String caption;
    juce::Colour colour;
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
