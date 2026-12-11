#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Sets what moves a control, as EZ Synth's does, opened in a bubble pointing at the control when it's right-clicked.
    A section for each kind of source, all of which can move it at once, their moves adding up:

    - an LFO or envelope, one of the sixteen chosen from a menu, with its range, polarity and, for an LFO, how far its
      wave's shifted for this control (its phase), or for an envelope, where its attack starts (its base: the control's
      own setting, such as an oscillator's Position dial, which moves with it);
    - velocity, on or off, with its range and polarity;
    - a MIDI controller, on or off, which one (chosen from a menu, or learned by pressing Learn and moving it), with its
      range and polarity;
    - and for an oscillator's position, the pointer on the Play screen's pad, on or off, with its range and polarity.

    Changes take effect as they're made. */
class ModulationEditor final : public juce::Component, private juce::Timer
{
public:
    ModulationEditor (WavefrontsProcessor&, int target);
    ~ModulationEditor() override;

    /** Opens the editor for a target, pointing at a component, or at an area of it. */
    static void show (WavefrontsProcessor&, int target, juce::Component& pointAt,
                      std::optional<juce::Rectangle<int>> areaOfIt = std::nullopt);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Kind { motionKind, velocityKind, midiKind, pointerKind, numKinds };

    /** One kind of source's controls: whether (or which) moves it, its range and its polarity. */
    struct Section
    {
        bool shown = false;
        juce::ToggleButton on;
        juce::Slider range;
        juce::TextButton normal { "Normal" }, inverted { "Inverted" };
        juce::Rectangle<int> captionArea, rangeCaption, separator;
    };

    void showAssignments();
    void showBase();
    bool isEnvelopeChosen() const;
    void apply (int kind);
    void timerCallback() override;
    juce::String captionOf (int kind) const;
    juce::Colour colourOf (int kind) const;
    bool isOn (int kind) const;
    int osc() const noexcept    { return Modulation::oscillatorOf (target); }

    WavefrontsProcessor& processor;
    const int target;
    std::array<Section, numKinds> sections;

    juce::ComboBox source, controller;
    juce::TextButton learn { "Learn" };
    juce::Slider phase, base;
    int shownVersion = -1;
    juce::Rectangle<int> titleArea, phaseCaption, noteArea;
};
