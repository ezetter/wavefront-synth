#include "EffectsPage.h"

namespace
{
    // Each effect's colour, from the same glowing palette as the oscillators.
    juce::Colour effectColour (float hue)    { return juce::Colour::fromHSV (hue, 0.62f, 0.95f, 1.0f); }

    constexpr int leftColumnWidth = 200;
    constexpr int dialGap = 14;
    constexpr int mixGap = 40;      // at least this between the settings and the mixes

    enum { chorusSection, delaySection, reverbSection };
}

EffectsPage::RoomButton::RoomButton() : Button ("Room")
{
    setWantsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void EffectsPage::RoomButton::paintButton (juce::Graphics& g, bool isMouseOver, bool)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Look::panel.brighter (isMouseOver ? 0.14f : 0.06f));
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (Look::outline.brighter (0.2f));
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

    auto area = getLocalBounds().reduced (10, 0);

    // A small arrow, for the menu.
    const auto arrowArea = area.removeFromRight (10).toFloat().withSizeKeepingCentre (9.0f, 5.0f);
    juce::Path arrow;
    arrow.addTriangle (arrowArea.getTopLeft(), arrowArea.getTopRight(), { arrowArea.getCentreX(), arrowArea.getBottom() });
    g.setColour (Look::dimText);
    g.fillPath (arrow);

    g.setColour (Look::text);
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText (getButtonText(), area, juce::Justification::centredLeft, 1, 0.8f);
}

EffectsPage::EffectsPage (WavefrontsProcessor& p) : processor (p)
{
    auto& chorus = addSection ("Chorus", "Thickens the sound with slowly swept copies", effectColour (0.50f), ParamIDs::chorusOn);
    addDial (chorus, ParamIDs::chorusRate, "Rate");
    addDial (chorus, ParamIDs::chorusDepth, "Depth");
    addDial (chorus, ParamIDs::chorusDelay, "Delay");
    addDial (chorus, ParamIDs::chorusFeedback, "Feedback");
    addMixes (chorus, ParamIDs::chorusMaster, ParamIDs::chorusMix);

    auto& delay = addSection ("Delay", "Repeats, each quieter than the last", effectColour (0.76f), ParamIDs::delayOn);
    delayTime = &addDial (delay, ParamIDs::delayTime, "Time");
    delayNote = &addDial (delay, ParamIDs::delayDivision, "Note");
    addDial (delay, ParamIDs::delayFeedback, "Feedback");
    addMixes (delay, ParamIDs::delayMaster, ParamIDs::delayMix);

    delaySync = std::make_unique<Switch> (processor.parameters, ParamIDs::delaySync, "Sync to tempo", delay.colour);
    addAndMakeVisible (*delaySync);
    delaySyncWatch = std::make_unique<juce::ParameterAttachment> (*processor.parameters.getParameter (ParamIDs::delaySync),
                                                                  [this] (float value) { showDelaySync (value >= 0.5f); });
    delaySyncWatch->sendInitialUpdate();

    auto& reverb = addSection ("Reverb", "A room around the sound", effectColour (0.11f), ParamIDs::reverbOn);
    addDial (reverb, ParamIDs::reverbDelay, "Pre-delay");
    addDial (reverb, ParamIDs::reverbSize, "Size");
    addDial (reverb, ParamIDs::reverbDecay, "Decay");
    addMixes (reverb, ParamIDs::reverbMaster, ParamIDs::reverbMix);

    roomButton.onClick = [this] { showRoomMenu(); };
    addAndMakeVisible (roomButton);

    for (auto& section : sections)
        showOnOff (section);

    timerCallback();
    startTimerHz (8);
}

EffectsPage::Section& EffectsPage::addSection (const juce::String& name, const juce::String& description, juce::Colour colour, const char* onID)
{
    auto& section = sections[(size_t) numSections++];
    section.name = name;
    section.description = description;
    section.colour = colour;
    section.onSwitch = std::make_unique<Switch> (processor.parameters, onID, "On", colour);
    addAndMakeVisible (*section.onSwitch);

    section.onWatch = std::make_unique<juce::ParameterAttachment> (*processor.parameters.getParameter (onID),
                                                                   [this, &section] (float value)
                                                                   {
                                                                       section.on = value >= 0.5f;
                                                                       showOnOff (section);
                                                                   });
    section.onWatch->sendInitialUpdate();
    return section;
}

Dial& EffectsPage::addDial (Section& section, const char* parameterID, const juce::String& caption)
{
    section.dials.push_back (std::make_unique<Dial> (processor.parameters, parameterID, caption, section.colour));

    if (const auto target = Modulation::findTarget (parameterID))
        section.dials.back()->setModulation (processor, *target);
    addAndMakeVisible (*section.dials.back());
    return *section.dials.back();
}

void EffectsPage::addMixes (Section& section, const char* masterID, std::function<juce::String (int osc)> mixID)
{
    // The master mix, in the effect's colour.
    auto& master = section.mixes[0];
    master = std::make_unique<Dial> (processor.parameters, masterID, "Mix", section.colour);
    master->setModulation (processor, *Modulation::findTarget (masterID));
    addAndMakeVisible (*master);

    // Each oscillator's share of it, in the oscillator's own colour, as it is on the pad and the Oscillators screen.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto id = mixID (osc);
        auto& mix = section.mixes[(size_t) osc + 1];
        mix = std::make_unique<Dial> (processor.parameters, id, "Osc " + juce::String (osc + 1) + " Mix", Look::oscColour (osc, 0.5f));
        mix->setModulation (processor, *Modulation::findTarget (id));
        addAndMakeVisible (*mix);
    }
}

void EffectsPage::showOnOff (Section& section)
{
    // Switched off, an effect's settings show faintly, still there to change, ready for when it's switched on.
    const auto alpha = section.on ? 1.0f : 0.4f;

    for (auto& dial : section.dials)
        dial->setAlpha (alpha);

    for (auto& mix : section.mixes)
        if (mix != nullptr)
            mix->setAlpha (alpha);

    if (&section == &sections[delaySection] && delaySync != nullptr)
        delaySync->setAlpha (alpha);

    if (&section == &sections[reverbSection])
        roomButton.setAlpha (alpha);

    repaint();
}

void EffectsPage::showDelaySync (bool synced)
{
    // The delay's time in milliseconds, or as a note at the tempo when it's synced.
    delayTime->setVisible (! synced);
    delayNote->setVisible (synced);
    resized();
}

void EffectsPage::showRoomMenu()
{
    juce::PopupMenu menu;
    const auto current = processor.getReverbRoom();
    const auto& rooms = WavefrontsProcessor::getReverbRooms();

    for (int i = 0; i < (int) rooms.size(); ++i)
        menu.addItem (i + 1, rooms[(size_t) i].name, true, i == current);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&roomButton),
                        [safeThis = juce::Component::SafePointer<EffectsPage> (this)] (int result)
                        {
                            if (safeThis != nullptr && result > 0)
                            {
                                safeThis->processor.setReverbRoom (result - 1);
                                safeThis->timerCallback();
                            }
                        });
}

void EffectsPage::timerCallback()
{
    // The room the reverb's dials are set to, or Custom once they're turned away from every room.
    const auto room = processor.getReverbRoom();
    const auto text = "Room: " + (room >= 0 ? WavefrontsProcessor::getReverbRooms()[(size_t) room].name : juce::String ("Custom"));

    if (roomButton.getButtonText() != text)
        roomButton.setButtonText (text);
}

void EffectsPage::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    for (int i = 0; i < numSections; ++i)
    {
        const auto& section = sections[(size_t) i];
        const auto area = section.area.toFloat();

        // The panel, its edge lit in the effect's colour when it's on.
        g.setColour (Look::panel);
        g.fillRoundedRectangle (area, 10.0f);

        if (section.on)
        {
            g.setColour (section.colour.withAlpha (0.10f));
            g.drawRoundedRectangle (area.expanded (1.5f), 11.5f, 3.0f);
        }

        g.setColour (section.on ? section.colour.withAlpha (0.75f) : Look::outline);
        g.drawRoundedRectangle (area, 10.0f, 1.2f);

        // Its name and what it does.
        auto text = section.area.reduced (20, 16).removeFromLeft (leftColumnWidth - 20);
        g.setColour (section.on ? section.colour : section.colour.withMultipliedSaturation (0.4f).withAlpha (0.7f));
        g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        g.drawText (section.name.toUpperCase(), text.removeFromTop (26), juce::Justification::centredLeft);

        g.setColour (Look::dimText);
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (section.description, text.removeFromTop (34), juce::Justification::topLeft, 2, 0.9f);

        // A faint line setting the mixes apart from the settings.
        if (section.mixDividerX >= 0)
        {
            const auto& mix = *section.mixes[0];
            g.setColour (Look::outline.withAlpha (0.8f));
            g.drawVerticalLine (section.mixDividerX, (float) mix.getY() + 6.0f, (float) mix.getBottom() - 6.0f);
        }
    }

    // The order the sound goes through them.
    if (numSections > 1)
    {
        g.setColour (Look::dimText.withAlpha (0.6f));
        g.setFont (juce::FontOptions (12.0f));

        for (int i = 0; i + 1 < numSections; ++i)
        {
            const auto gapTop = sections[(size_t) i].area.getBottom();
            const auto gapBottom = sections[(size_t) i + 1].area.getY();
            const auto x = (float) sections[(size_t) i].area.getX() + 40.0f;
            g.drawArrow ({ x, (float) gapTop + 1.0f, x, (float) gapBottom - 1.0f }, 1.2f, 6.0f, 5.0f);
        }
    }
}

void EffectsPage::resized()
{
    auto area = getLocalBounds().reduced (20, 14);
    constexpr int gap = 14;
    const auto rowHeight = (area.getHeight() - gap * (numSections - 1)) / numSections;

    for (int i = 0; i < numSections; ++i)
    {
        auto& section = sections[(size_t) i];
        section.area = area.removeFromTop (rowHeight);
        area.removeFromTop (gap);

        auto inside = section.area.reduced (20, 16);
        auto left = inside.removeFromLeft (leftColumnWidth);
        left.removeFromTop (26 + 34 + 4);

        section.onSwitch->setBounds (left.removeFromTop (26).withWidth (80));
        left.removeFromTop (8);

        if (i == delaySection)
            delaySync->setBounds (left.removeFromTop (26).withWidth (150));
        else if (i == reverbSection)
            roomButton.setBounds (left.removeFromTop (28).withWidth (170));

        // The settings' dials in a row from the left, and the mix dials together at the right, all centred on
        // the panel's height. When the window is too narrow to keep them apart, they close up into one row.
        std::vector<Dial*> settings;
        for (auto& dial : section.dials)
            if (dial->isVisible())
                settings.push_back (dial.get());

        const auto y = section.area.getCentreY() - Dial::preferredHeight / 2;
        const auto rowWidth = [] (size_t count, int gapBetween) { return (int) count * Dial::preferredWidth + ((int) count - 1) * gapBetween; };
        inside.removeFromLeft (10);

        const auto mixesWidth = rowWidth (section.mixes.size(), dialGap);
        const auto mixesX = inside.getRight() - mixesWidth;
        const auto apart = inside.getX() + rowWidth (settings.size(), dialGap) + mixGap <= mixesX;

        // Closed up: the gaps shrink to fit everything in, but never below nothing.
        const auto count = settings.size() + section.mixes.size();
        const auto squeezedGap = juce::jlimit (0, dialGap, (inside.getWidth() - (int) count * Dial::preferredWidth) / ((int) count - 1));
        const auto gapBetween = apart ? dialGap : squeezedGap;

        auto x = inside.getX();
        for (auto* dial : settings)
        {
            dial->setBounds (x, y, Dial::preferredWidth, Dial::preferredHeight);
            x += Dial::preferredWidth + gapBetween;
        }

        if (apart)
            x = mixesX;

        section.mixDividerX = apart ? mixesX - mixGap / 2 : -1;

        for (auto& mix : section.mixes)
        {
            mix->setBounds (x, y, Dial::preferredWidth, Dial::preferredHeight);
            x += Dial::preferredWidth + gapBetween;
        }
    }
}
