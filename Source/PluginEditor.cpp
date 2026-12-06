#include "PluginEditor.h"

namespace
{
    constexpr int headerHeight = 44;
    constexpr int keyboardHeight = 96;
    constexpr int lowestKey = 36, highestKey = 96;   // C2 to C7
}

PlayPage::PlayPage (WavefrontsProcessor& p)
    : viewport (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    keyboard.setAvailableRange (lowestKey, highestKey);
    keyboard.setKeyPressBaseOctave (5);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Look::oscColour (0, 0.3f).withAlpha (0.8f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Look::oscColour (1, 0.4f).withAlpha (0.35f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);

    reset.setWantsKeyboardFocus (false);
    reset.setTooltip ("Put both wavefronts back where they start, and start every LFO over");
    reset.setColour (juce::TextButton::buttonColourId, Look::panel);
    reset.setColour (juce::TextButton::textColourOffId, Look::text);
    reset.onClick = [&p] { p.resetPositions(); };

    addAndMakeVisible (viewport);
    addAndMakeVisible (keyboard);
    addAndMakeVisible (reset);
}

void PlayPage::resized()
{
    auto area = getLocalBounds();
    keyboard.setBounds (area.removeFromBottom (keyboardHeight));
    viewport.setBounds (area);

    // Under the pad's hint, at its top right.
    reset.setBounds (area.getRight() - 18 - 76, area.getY() + 36, 76, 26);

    // The keys stretch to fill the width.
    int whiteKeys = 0;
    for (int note = lowestKey; note <= highestKey; ++note)
        if (! juce::MidiMessage::isMidiNoteBlack (note))
            ++whiteKeys;

    keyboard.setKeyWidth ((float) getWidth() / (float) whiteKeys);
}

WavefrontsEditor::WavefrontsEditor (WavefrontsProcessor& p)
    : AudioProcessorEditor (p),
      playPage (p),
      oscillatorsPage (p),
      filtersPage (p),
      effectsPage (p),
      modulationPage (p)
{
    lookAndFeel.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    setLookAndFeel (&lookAndFeel);

    for (auto* tab : { &playTab, &oscillatorsTab, &filtersTab, &effectsTab, &modulationTab })
    {
        tab->setClickingTogglesState (false);
        tab->setColour (juce::TextButton::buttonColourId, Look::panel);
        tab->setColour (juce::TextButton::buttonOnColourId, Look::outline.brighter (0.15f));
        tab->setColour (juce::TextButton::textColourOffId, Look::dimText);
        tab->setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.4f));
        tab->setWantsKeyboardFocus (false);
        tab->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (tab);
    }

    playTab.setConnectedEdges (juce::Button::ConnectedOnRight);
    oscillatorsTab.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    filtersTab.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    effectsTab.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    modulationTab.setConnectedEdges (juce::Button::ConnectedOnLeft);
    playTab.onClick = [this] { showPage (play); };
    oscillatorsTab.onClick = [this] { showPage (oscillators); };
    filtersTab.onClick = [this] { showPage (filters); };
    effectsTab.onClick = [this] { showPage (effects); };
    modulationTab.onClick = [this] { showPage (modulation); };

    addChildComponent (playPage);
    addChildComponent (oscillatorsPage);
    addChildComponent (filtersPage);
    addChildComponent (effectsPage);
    addChildComponent (modulationPage);
    showPage (play);

    setResizable (true, true);
    setResizeLimits (1060, 600, 2600, 1600);
    setSize (1100, 720);
}

WavefrontsEditor::~WavefrontsEditor()
{
    setLookAndFeel (nullptr);
}

void WavefrontsEditor::showPage (Page page)
{
    playPage.setVisible (page == play);
    oscillatorsPage.setVisible (page == oscillators);
    filtersPage.setVisible (page == filters);
    effectsPage.setVisible (page == effects);
    modulationPage.setVisible (page == modulation);
    playTab.setToggleState (page == play, juce::dontSendNotification);
    oscillatorsTab.setToggleState (page == oscillators, juce::dontSendNotification);
    filtersTab.setToggleState (page == filters, juce::dontSendNotification);
    effectsTab.setToggleState (page == effects, juce::dontSendNotification);
    modulationTab.setToggleState (page == modulation, juce::dontSendNotification);

    // The computer keyboard plays notes too (A, W, S, E, D ...) while the keyboard has focus.
    if (page == play && isShowing())
        playPage.getKeyboard().grabKeyboardFocus();
}

void WavefrontsEditor::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (Look::panel);
    g.fillRect (header);
    g.setColour (Look::outline);
    g.drawHorizontalLine (headerHeight - 1, 0.0f, (float) getWidth());

    auto title = header.reduced (18, 0);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.setGradientFill (juce::ColourGradient (Look::oscColour (0, 0.2f), (float) title.getX(), 0.0f,
                                             Look::oscColour (1, 0.6f), (float) title.getX() + 150.0f, 0.0f, false));
    g.drawText ("WAVEFRONTS", title, juce::Justification::centredLeft);
}

void WavefrontsEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (headerHeight);

    auto tabs = header.withSizeKeepingCentre (550, 28);
    playTab.setBounds (tabs.removeFromLeft (110));
    oscillatorsTab.setBounds (tabs.removeFromLeft (110));
    filtersTab.setBounds (tabs.removeFromLeft (110));
    effectsTab.setBounds (tabs.removeFromLeft (110));
    modulationTab.setBounds (tabs);

    playPage.setBounds (area);
    oscillatorsPage.setBounds (area);
    filtersPage.setBounds (area);
    effectsPage.setBounds (area);
    modulationPage.setBounds (area);
}
