#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Sets what moves a control, as EZ Synth's does: an LFO or envelope chosen from a menu, how far it moves it (its
    range), which way (its polarity), and for an LFO, how far its wave's shifted for this control (its phase). It opens
    in a bubble pointing at the control, when the control's right-clicked, and changes take effect as they're made. */
class ModulationEditor final : public juce::Component
{
public:
    ModulationEditor (WavefrontsProcessor&, int target);

    /** Opens the editor for a target, pointing at a component, or at an area of it. */
    static void show (WavefrontsProcessor&, int target, juce::Component& pointAt,
                      std::optional<juce::Rectangle<int>> areaOfIt = std::nullopt);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showAssignment();
    void apply();
    juce::String describe() const;

    WavefrontsProcessor& processor;
    const int target;

    juce::ComboBox source;
    juce::Slider range, phase;
    juce::TextButton normal { "Normal" }, inverted { "Inverted" };
    juce::Rectangle<int> titleArea, sourceCaption, rangeCaption, phaseCaption, polarityCaption, descriptionArea;
};
