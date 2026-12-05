#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** The Effects screen: a panel for each effect, in the order the sound goes through them (chorus, delay, reverb),
    each with its switch and its dials. An effect that's switched off shows faintly, its settings kept for when it's
    switched on. The delay can be set in milliseconds or synced to the tempo, and the reverb can be set to a room at
    once from a menu. */
class EffectsPage final : public juce::Component, private juce::Timer
{
public:
    explicit EffectsPage (WavefrontsProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Section
    {
        juce::String name, description;
        juce::Colour colour;
        std::unique_ptr<Switch> onSwitch;
        std::vector<std::unique_ptr<Dial>> dials;
        std::unique_ptr<juce::ParameterAttachment> onWatch;
        bool on = false;
        juce::Rectangle<int> area;
    };

    /** A box showing the reverb's room, which opens a menu of them. */
    class RoomButton final : public juce::Button
    {
    public:
        RoomButton();
        void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;
    };

    Section& addSection (const juce::String& name, const juce::String& description, juce::Colour, const char* onID);
    Dial& addDial (Section&, const char* parameterID, const juce::String& caption);
    void showOnOff (Section&);
    void showDelaySync (bool synced);
    void showRoomMenu();
    void timerCallback() override;

    WavefrontsProcessor& processor;
    std::array<Section, 3> sections;
    int numSections = 0;

    Dial* delayTime = nullptr;
    Dial* delayNote = nullptr;
    std::unique_ptr<Switch> delaySync;
    std::unique_ptr<juce::ParameterAttachment> delaySyncWatch;
    RoomButton roomButton;
};
