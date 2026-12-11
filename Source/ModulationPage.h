#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** The Modulation screen: a card for each of the eight LFOs and eight envelopes in two rows across the top, the
    envelopes under the LFOs, with velocity and MIDI after the LFOs and the pointer after the envelopes, each with a small
    picture of its wave or shape and how many controls it moves, and under them, the chosen one's panel: a large picture
    of it with a dot showing where it's got to, its settings, and the list of what it moves.

    The settings are EZ Wavetable's: an LFO's wave (sine, triangle, saw, ramp, square, sample and hold, or a smooth
    random wave), its rate, whether it starts again with each note (Retrigger), and whether it swings one way from
    where a control's set rather than either side (Unipolar). As in EZ Synth, Sync runs it at the host's tempo: its
    Rate dial then sets how many cycles it runs a beat, from 1/16 to 8, and the tempo it follows is shown beside it, and Start on Play starts it when the host starts playing (synced, lined
    up with the bar); an envelope's attack, decay, sustain and release.

    What an LFO or envelope moves is set as in EZ Synth, by right-clicking a control: here, it can be given more from
    the list's "Add a modulation" menu, and each one in the list opens its editor when clicked, or stops being moved with
    its cross. A control is moved by one LFO or envelope at a time, but velocity and a MIDI controller can move it as
    well. The pointer's card is for the pointer on the Play screen's pad, which moves only the oscillators' positions. */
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
        std::unique_ptr<Dial> rate, beatRate;           // beatRate in rate's place while it's synced
        std::unique_ptr<Dial> phase, amplitude, centre, base;   // base in centre's place while it's unipolar
        std::unique_ptr<Switch> retrigger, unipolar, sync, startOnPlay;

        std::array<juce::Component*, 11> all() const;
    };

    struct EnvelopeControls
    {
        std::array<std::unique_ptr<Dial>, 7> dials;     // attack, decay, sustain, release, and the attack, decay and release curves
    };

    void select (int source);

    /** Shows the chosen LFO's Rate dial in hertz, or synced to the tempo, in cycles a beat; and its Centre dial,
        or unipolar, its Base. */
    void showLfoDials();
    void timerCallback() override;

    WavefrontsProcessor& processor;
    juce::OwnedArray<SourceCard> cards;
    std::unique_ptr<Picture> picture;
    std::unique_ptr<MovesList> moves;
    std::array<LfoControls, Modulation::numLfos> lfoControls;
    std::array<EnvelopeControls, Modulation::numEnvelopes> envelopeControls;

    int selected = 0;
    int shownVersion = -1;
    juce::String shownTempo;
    juce::Rectangle<int> panelArea, titleArea, descriptionArea, movesPanelArea, tempoArea;
};
