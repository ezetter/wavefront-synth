#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** The Filters screen: five filters along the bottom, each with its switch, its type (low pass, mid pass, high pass
    or notch, as EZ Synth has them), its dials and which oscillators go through it, and above them a graph of what they
    do together: how loud each frequency comes through, low frequencies at the left, once it's been through every
    filter that's on.

    The graph shows the filters as the newest note has them, so as an LFO, envelope or anything else moves a filter's
    controls, the curve moves with them. Each filter's own response shows faintly in its colour, with its number at
    its cutoff, and the points where the sound has fallen 3 dB (the cutoffs of all the filters together) are marked.
    Where the two oscillators go through different filters, each has its own curve, in its colour. */
class FiltersPage final : public juce::Component
{
public:
    explicit FiltersPage (WavefrontsProcessor&);
    ~FiltersPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** How loud each frequency comes through a set of filters, as a gain: each filter that's on and that the sound
        goes through, one after another. */
    static float responseAt (const std::vector<FilterStage::Settings>&, float frequency, double sampleRate);

private:
    class Graph;
    class Panel;
    class TypePicker;

    WavefrontsProcessor& processor;
    std::unique_ptr<Graph> graph;
    std::vector<std::unique_ptr<Panel>> panels;
};
