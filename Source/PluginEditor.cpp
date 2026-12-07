#include "PluginEditor.h"

namespace
{
    constexpr int headerHeight = 44;
    constexpr int tabWidth = 92;
    constexpr int keyboardHeight = 96;
    constexpr int lowestKey = 36, highestKey = 96;   // C2 to C7
}

ShimmerKeyboard::ShimmerKeyboard (juce::MidiKeyboardState& state, Orientation orientation)
    : MidiKeyboardComponent (state, orientation),
      keys (state),
      vblank (this, [this]
              {
                  // Redrawn every frame while a key's held, so it shimmers.
                  if (anyKeyDown())
                      repaint();
              })
{
    keys.addListener (&pressTimes);
}

ShimmerKeyboard::~ShimmerKeyboard()
{
    keys.removeListener (&pressTimes);
}

ShimmerKeyboard::PressTimes::PressTimes()
{
    for (auto& time : pressedAt)
        time = 0.0;
}

void ShimmerKeyboard::PressTimes::handleNoteOn (juce::MidiKeyboardState*, int, int midiNoteNumber, float)
{
    if (juce::isPositiveAndBelow (midiNoteNumber, (int) pressedAt.size()))
        pressedAt[(size_t) midiNoteNumber] = juce::Time::getMillisecondCounterHiRes();
}

bool ShimmerKeyboard::anyKeyDown() const
{
    for (int note = getRangeStart(); note <= getRangeEnd(); ++note)
        if (keys.isNoteOnForChannels (0xffff, note))
            return true;

    return false;
}

juce::Colour ShimmerKeyboard::shimmerOf (int midiNoteNumber) const
{
    // Each key starts round the colours 5 times a second as it's pressed, slowing steadily until, held for 4 seconds,
    // it goes round once every 2 seconds, and stays at that. Each key is a little further round than the one below.
    // Each colour gets the same share of the cycle, blending into the next. (Stepping evenly round the hue wheel would
    // spend most of the time in green and in blue to purple, and flash past yellow, cyan and red.)
    static const std::array<float, 8> hues { 0.0f,      // red
                                             0.07f,     // orange
                                             0.15f,     // yellow
                                             0.33f,     // green
                                             0.5f,      // cyan
                                             0.62f,     // blue
                                             0.75f,     // violet
                                             0.87f };   // magenta
    constexpr double startRate = 5.0, endRate = 0.5, slowingSeconds = 4.0;
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto held = juce::jmax (0.0, (now - pressTimes.pressedAt[(size_t) juce::jlimit (0, 127, midiNoteNumber)].load()) * 0.001);

    // How far round it's gone since it was pressed: the rate, falling linearly, added up over the time it's been held.
    const auto slowing = juce::jmin (held, slowingSeconds);
    const auto turns = startRate * slowing - (startRate - endRate) * slowing * slowing / (2.0 * slowingSeconds)
                     + endRate * (held - slowing);
    const auto along = std::fmod (turns + midiNoteNumber * 0.07, 1.0) * (double) hues.size();
    const auto index = (size_t) along;
    const auto colourOf = [] (float hue) { return juce::Colour::fromHSV (hue, 0.75f, 0.95f, 0.85f); };
    return colourOf (hues[index % hues.size()]).interpolatedWith (colourOf (hues[(index + 1) % hues.size()]),
                                                                (float) (along - (double) index));
}

void ShimmerKeyboard::drawWhiteNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                                     bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour)
{
    if (isDown)
    {
        g.setColour (shimmerOf (midiNoteNumber));
        g.fillRect (area);
    }

    // The key's label and the pointer's highlight drawn over it, as usual.
    MidiKeyboardComponent::drawWhiteNote (midiNoteNumber, g, area, false, isOver, lineColour, textColour);
}

void ShimmerKeyboard::drawBlackNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                                     bool isDown, bool isOver, juce::Colour noteFillColour)
{
    if (! isDown)
    {
        MidiKeyboardComponent::drawBlackNote (midiNoteNumber, g, area, false, isOver, noteFillColour);
        return;
    }

    auto c = noteFillColour.overlaidWith (shimmerOf (midiNoteNumber));
    if (isOver)
        c = c.overlaidWith (findColour (mouseOverKeyOverlayColourId));

    g.setColour (c);
    g.fillRect (area);
    g.setColour (noteFillColour);
    g.drawRect (area);
}

PlayPage::PlayPage (WavefrontsProcessor& p)
    : viewport (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    keyboard.setAvailableRange (lowestKey, highestKey);
    keyboard.setKeyPressBaseOctave (5);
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
      modulationPage (p),
      presetBar (p),
      presetSearch (p, presetBar)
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
    addAndMakeVisible (presetBar);
    presetBar.onSearch = [this] { showPresetSearch (! presetSearch.isVisible()); };
    presetSearch.onClose = [this] { presetBar.setSearchShown (false); };
    addChildComponent (presetSearch);

    showPage (play);
    startTimerHz (10);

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

void WavefrontsEditor::showPresetSearch (bool visible)
{
    if (visible)
        presetSearch.reload();

    presetSearch.setVisible (visible);
    presetBar.setSearchShown (visible);

    if (visible)
    {
        presetSearch.toFront (false);
        presetSearch.getSearchBox().grabKeyboardFocus();
    }
    else if (playPage.isVisible())
    {
        playPage.getKeyboard().grabKeyboardFocus();
    }
}

void WavefrontsEditor::timerCallback()
{
    // The preset's name, and whether it's been edited, as the sound changes from anywhere: a dial, the pad, a host.
    presetBar.refresh();

    if (presetSearch.isVisible())
        presetSearch.refresh();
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

    // The tabs just after the title, and the presets filling the rest of the header to its right.
    auto tabs = header.withTrimmedLeft (164).withWidth (5 * tabWidth).withSizeKeepingCentre (5 * tabWidth, 28);
    playTab.setBounds (tabs.removeFromLeft (tabWidth));
    oscillatorsTab.setBounds (tabs.removeFromLeft (tabWidth));
    filtersTab.setBounds (tabs.removeFromLeft (tabWidth));
    effectsTab.setBounds (tabs.removeFromLeft (tabWidth));
    modulationTab.setBounds (tabs);

    auto presets = header.withTrimmedLeft (modulationTab.getRight() + 18).withTrimmedRight (12).withSizeKeepingCentre (
        header.getWidth() - modulationTab.getRight() - 30, 30);
    presetBar.setBounds (presets.removeFromRight (juce::jmin (presets.getWidth(), 560)));

    const auto searchWidth = juce::jmin (720, getWidth() - 24);
    presetSearch.setBounds (getWidth() - 12 - searchWidth, headerHeight + 4, searchWidth, juce::jmin (560, getHeight() - headerHeight - 16));

    playPage.setBounds (area);
    oscillatorsPage.setBounds (area);
    filtersPage.setBounds (area);
    effectsPage.setBounds (area);
    modulationPage.setBounds (area);
}
