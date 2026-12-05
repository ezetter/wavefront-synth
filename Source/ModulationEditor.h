#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Sets what moves a control, as EZ Synth's does: an LFO, envelope, velocity or a MIDI controller chosen from a
    menu, how far it moves it (its range), which way (its polarity), for an LFO, how far its wave's shifted for this
    control (its phase), and for a MIDI controller, which one: chosen from a menu, or learned by pressing Learn and
    moving it. It opens in a bubble pointing at the control, when the control's right-clicked, and changes take effect
    as they're made. */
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
    void showAssignment();
    void apply();
    void timerCallback() override;
    juce::String describe() const;

    WavefrontsProcessor& processor;
    const int target;

    juce::ComboBox source, controller;
    juce::TextButton learn { "Learn" };
    int shownVersion = -1;
    juce::Slider range, phase;
    juce::TextButton normal { "Normal" }, inverted { "Inverted" };
    juce::Rectangle<int> titleArea, sourceCaption, controllerCaption, rangeCaption, phaseCaption, polarityCaption, descriptionArea;
};
