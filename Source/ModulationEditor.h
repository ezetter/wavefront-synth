#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Sets what moves a control, as EZ Synth's does: an LFO, envelope, velocity or a MIDI controller chosen from a
    menu, how far it moves it (its range), which way (its polarity), for an LFO, how far its wave's shifted for this
    control (its phase), and for a MIDI controller, which one: chosen from a menu, or learned by pressing Learn and
    moving it. It opens in a bubble pointing at the control, when the control's right-clicked, and changes take effect
    as they're made.

    For an oscillator's position, it can instead set how the pointer on the Play screen's pad moves it, which it does
    alongside whatever else moves it: on or off, its range and its polarity. */
class ModulationEditor final : public juce::Component, private juce::Timer
{
public:
    ModulationEditor (WavefrontsProcessor&, int target, bool forPointer = false);
    ~ModulationEditor() override;

    /** Opens the editor for a target, pointing at a component, or at an area of it. */
    static void show (WavefrontsProcessor&, int target, juce::Component& pointAt,
                      std::optional<juce::Rectangle<int>> areaOfIt = std::nullopt);

    /** Opens it for how the pointer moves an oscillator's position (0 or 1). */
    static void showPointer (WavefrontsProcessor&, int osc, juce::Component& pointAt,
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
    const bool forPointer;
    int osc() const noexcept    { return target == Modulation::position1 ? 0 : 1; }

    juce::ComboBox source, controller;
    juce::TextButton learn { "Learn" };
    int shownVersion = -1;
    juce::Slider range, phase;
    juce::TextButton normal { "Normal" }, inverted { "Inverted" };
    juce::Rectangle<int> titleArea, sourceCaption, controllerCaption, rangeCaption, phaseCaption, polarityCaption, descriptionArea;
};
