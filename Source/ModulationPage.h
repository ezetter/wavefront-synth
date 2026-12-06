#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** The Modulation screen: a card for each of the five LFOs and five envelopes across the top, each with a small
    picture of its wave or shape and how many controls it moves, and under them, the chosen one's panel: a large picture
    of it with a dot showing where it's got to, its settings, and the list of what it moves.

    The settings are EZ Wavetable's: an LFO's wave (sine, triangle, saw, ramp, square, sample and hold, or a smooth
    random wave), its rate, whether it starts again with each note (Retrigger), and whether it swings one way from
    where a control's set rather than either side (Unipolar); an envelope's attack, decay, sustain and release.

    What an LFO or envelope moves is set as in EZ Synth, by right-clicking a control: here, it can be given more from
    the list's "Add a modulation" menu, and each one in the list opens its editor when clicked, or stops being moved with
    its cross. A control is moved by one LFO or envelope at a time, but velocity and a MIDI controller can move it as
    well. The last card is the pointer on the Play screen's pad, which moves only the oscillators' positions. */
class ModulationPage final : public juce::Component, private juce::Timer
{
public:
    explicit ModulationPage (WavefrontsProcessor&);
    ~ModulationPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class SourceCard;
    class Picture;
    class ShapePicker;
    class MovesList;

    struct LfoControls
    {
        std::unique_ptr<ShapePicker> shape;
        std::unique_ptr<Dial> rate;
        std::unique_ptr<Switch> retrigger, unipolar;
    };

    struct EnvelopeControls
    {
        std::array<std::unique_ptr<Dial>, 4> dials;     // attack, decay, sustain, release
    };

    void select (int source);
    void timerCallback() override;

    WavefrontsProcessor& processor;
    juce::OwnedArray<SourceCard> cards;
    std::unique_ptr<Picture> picture;
    std::unique_ptr<MovesList> moves;
    std::array<LfoControls, Modulation::numLfos> lfoControls;
    std::array<EnvelopeControls, Modulation::numEnvelopes> envelopeControls;

    int selected = 0;
    int shownVersion = -1;
    juce::Rectangle<int> panelArea, titleArea, descriptionArea, movesPanelArea;
};
