#include "PluginEditor.h"

namespace
{
    constexpr int headerHeight = 44;
    constexpr int keyboardHeight = 96;
    constexpr int lowestKey = 36, highestKey = 96;   // C2 to C7
}

PlayPage::PlayPage (CrosswaveProcessor& p)
    : viewport (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    keyboard.setAvailableRange (lowestKey, highestKey);
    keyboard.setKeyPressBaseOctave (5);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Look::oscColour (0, 0.3f).withAlpha (0.8f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Look::oscColour (1, 0.4f).withAlpha (0.35f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);

    addAndMakeVisible (viewport);
    addAndMakeVisible (keyboard);
}

void PlayPage::resized()
{
    auto area = getLocalBounds();
    keyboard.setBounds (area.removeFromBottom (keyboardHeight));
    viewport.setBounds (area);

    // The keys stretch to fill the width.
    int whiteKeys = 0;
    for (int note = lowestKey; note <= highestKey; ++note)
        if (! juce::MidiMessage::isMidiNoteBlack (note))
            ++whiteKeys;

    keyboard.setKeyWidth ((float) getWidth() / (float) whiteKeys);
}

CrosswaveEditor::CrosswaveEditor (CrosswaveProcessor& p)
    : AudioProcessorEditor (p),
      playPage (p),
      setupPage (p)
{
    lookAndFeel.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    setLookAndFeel (&lookAndFeel);

    for (auto* tab : { &playTab, &setupTab })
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
    setupTab.setConnectedEdges (juce::Button::ConnectedOnLeft);
    playTab.onClick = [this] { showPage (true); };
    setupTab.onClick = [this] { showPage (false); };

    addChildComponent (playPage);
    addChildComponent (setupPage);
    showPage (true);

    setResizable (true, true);
    setResizeLimits (820, 560, 2600, 1600);
    setSize (1100, 720);
}

CrosswaveEditor::~CrosswaveEditor()
{
    setLookAndFeel (nullptr);
}

void CrosswaveEditor::showPage (bool play)
{
    playPage.setVisible (play);
    setupPage.setVisible (! play);
    playTab.setToggleState (play, juce::dontSendNotification);
    setupTab.setToggleState (! play, juce::dontSendNotification);

    // The computer keyboard plays notes too (A, W, S, E, D ...) while the keyboard has focus.
    if (play && isShowing())
        playPage.getKeyboard().grabKeyboardFocus();
}

void CrosswaveEditor::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (Look::panel);
    g.fillRect (header);
    g.setColour (Look::outline);
    g.drawHorizontalLine (headerHeight - 1, 0.0f, (float) getWidth());

    auto title = header.reduced (18, 0);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.setGradientFill (juce::ColourGradient (Look::oscColour (0, 0.2f), (float) title.getX(), 0.0f,
                                             Look::oscColour (1, 0.6f), (float) title.getX() + 130.0f, 0.0f, false));
    g.drawText ("CROSSWAVE", title, juce::Justification::centredLeft);
}

void CrosswaveEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (headerHeight);

    auto tabs = header.withSizeKeepingCentre (200, 28);
    playTab.setBounds (tabs.removeFromLeft (100));
    setupTab.setBounds (tabs);

    playPage.setBounds (area);
    setupPage.setBounds (area);
}
