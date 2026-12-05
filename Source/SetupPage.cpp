#include "SetupPage.h"
#include "WaveViewport.h"
#include "Wavetables.h"

class ShapeGrid::Tile final : public juce::Component
{
public:
    Tile (ShapeGrid& g, int i) : grid (g), index (i)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (Wavetables::names()[i]);
    }

    void paint (juce::Graphics& g) override
    {
        const auto isSelected = grid.selected == index;
        const auto bounds = getLocalBounds().toFloat().reduced (3.0f);
        const auto colour = Look::oscColour (grid.osc, 0.5f);

        g.setColour (isSelected ? colour.withAlpha (0.14f) : Look::panel.brighter (isMouseOver() ? 0.08f : 0.0f));
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (isSelected ? colour : Look::outline);
        g.drawRoundedRectangle (bounds, 8.0f, isSelected ? 2.0f : 1.0f);

        auto picture = bounds.reduced (8.0f, 7.0f);
        auto nameArea = picture.removeFromBottom (16.0f);
        picture.removeFromBottom (3.0f);

        const auto w = picture.getWidth(), h = picture.getHeight();
        const Look::Projection projection { { picture.getX(), picture.getY() + h * 0.72f }, { w * 0.70f, 0.0f },
                                            { 0.0f, -h * 0.20f }, { w * 0.30f, -h * 0.50f } };
        Look::drawTable (g, Wavetables::preview (index), projection, grid.osc, 0.5f, 0.0f, 0.45f, 8);

        g.setColour (isSelected ? Look::text.brighter (0.3f) : Look::dimText);
        g.setFont (juce::FontOptions (12.0f, isSelected ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (Wavetables::names()[index], nameArea.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }

    void mouseEnter (const juce::MouseEvent&) override    { repaint(); }
    void mouseExit (const juce::MouseEvent&) override     { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked())
            grid.select (index);
    }

private:
    ShapeGrid& grid;
    const int index;
};

/** A category's tab. The one shown is lit, and the one holding the chosen table has a dot in the oscillator's colour. */
class ShapeGrid::CategoryTab final : public juce::Button
{
public:
    CategoryTab (ShapeGrid& g, int c) : Button (Wavetables::categories()[c]), grid (g), category (c)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        onClick = [this] { grid.showCategory (category); };
    }

    void paintButton (juce::Graphics& g, bool isOver, bool) override
    {
        const auto isShown = grid.shownCategory == category;
        const auto holdsSelected = Wavetables::categoryOf (grid.selected) == category;
        const auto bounds = getLocalBounds().toFloat().reduced (1.5f, 2.0f);
        const auto colour = Look::oscColour (grid.osc, 0.5f);

        g.setColour (isShown ? Look::outline.brighter (0.15f) : Look::panel.brighter (isOver ? 0.08f : 0.0f));
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (isShown ? colour.withAlpha (0.8f) : Look::outline);
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

        auto textArea = bounds.toNearestInt().reduced (4, 0);

        if (holdsSelected)
        {
            g.setColour (colour);
            g.fillEllipse (textArea.removeFromLeft (6).withSizeKeepingCentre (5, 5).toFloat());
        }

        g.setColour (isShown ? Look::text.brighter (0.4f) : Look::dimText);
        g.setFont (juce::FontOptions (12.0f, isShown ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (getButtonText(), textArea, juce::Justification::centred, 1, 0.75f);
    }

private:
    ShapeGrid& grid;
    const int category;
};

ShapeGrid::ShapeGrid (WavefrontsProcessor& p, int oscIndex)
    : osc (oscIndex),
      parameterID (oscIndex == 0 ? ParamIDs::shape1 : ParamIDs::shape2),
      attachment (*p.parameters.getParameter (parameterID),
                  [this] (float value)
                  {
                      // The category holding the chosen table comes into view.
                      selected = (int) value;
                      showCategory (Wavetables::categoryOf (selected));
                  })
{
    for (int c = 0; c < Wavetables::categories().size(); ++c)
        addAndMakeVisible (tabs.add (new CategoryTab (*this, c)));

    for (int i = 0; i < Wavetables::numTables(); ++i)
        addChildComponent (tiles.add (new Tile (*this, i)));

    attachment.sendInitialUpdate();
}

ShapeGrid::~ShapeGrid() = default;

void ShapeGrid::select (int index)
{
    attachment.setValueAsCompleteGesture ((float) index);
}

void ShapeGrid::showCategory (int category)
{
    shownCategory = category;

    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->setVisible (Wavetables::categoryOf (i) == category);

    resized();
    repaint();

    for (auto* tab : tabs)
        tab->repaint();
    for (auto* tile : tiles)
        if (tile->isVisible())
            tile->repaint();
}

void ShapeGrid::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (28);
    g.setColour (Look::oscColour (osc, 0.5f));
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText ("OSC " + juce::String (osc + 1), header.removeFromLeft (70), juce::Justification::centredLeft);
    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (Wavetables::names()[selected] + juce::String ("  -  moved by ") + (osc == 0 ? "up/down" : "left/right") + " on the pad",
                header, juce::Justification::centredLeft);
}

void ShapeGrid::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (32);

    // The category tabs, in one row.
    auto tabRow = area.removeFromTop (28);
    area.removeFromTop (8);

    for (int i = 0; i < tabs.size(); ++i)
    {
        const auto left = tabRow.getX() + tabRow.getWidth() * i / tabs.size();
        const auto right = tabRow.getX() + tabRow.getWidth() * (i + 1) / tabs.size();
        tabs[i]->setBounds (left, tabRow.getY(), right - left, tabRow.getHeight());
    }

    // The tiles keep one size whatever the category, sized for the biggest one.
    constexpr int columns = 5;
    int mostTables = 1;
    for (int c = 0; c < tabs.size(); ++c)
        mostTables = juce::jmax (mostTables, Wavetables::tablesIn (c).size());

    const auto rows = (mostTables + columns - 1) / columns;
    const auto tileWidth = area.getWidth() / columns;
    const auto tileHeight = area.getHeight() / rows;
    int place = 0;

    for (auto* tile : tiles)
    {
        if (! tile->isVisible())
            continue;

        tile->setBounds (area.getX() + (place % columns) * tileWidth, area.getY() + (place / columns) * tileHeight, tileWidth, tileHeight);
        ++place;
    }
}

SetupPage::SetupPage (WavefrontsProcessor& p)
    : grid1 (p, 0),
      grid2 (p, 1),
      mixAttachment (p.parameters, ParamIDs::mix, mix),
      volumeAttachment (p.parameters, ParamIDs::volume, volume)
{
    addAndMakeVisible (grid1);
    addAndMakeVisible (grid2);

    for (auto* slider : { &mix, &volume })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider->setColour (juce::Slider::backgroundColourId, Look::outline);
        slider->setColour (juce::Slider::trackColourId, Look::outline);
        slider->setColour (juce::Slider::thumbColourId, Look::text);
        addAndMakeVisible (slider);
    }

    mix.setDoubleClickReturnValue (true, 0.5);
    volume.setDoubleClickReturnValue (true, 0.7);

    mixLabel.setText ("Mix", juce::dontSendNotification);
    volumeLabel.setText ("Volume", juce::dontSendNotification);

    for (auto* label : { &mixLabel, &volumeLabel })
    {
        label->setColour (juce::Label::textColourId, Look::text);
        label->setFont (juce::FontOptions (14.0f, juce::Font::bold));
        addAndMakeVisible (label);
    }
}

void SetupPage::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    // Ends of the mix slider, each in its oscillator's colour.
    if (! mixArea.isEmpty())
    {
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.setColour (Look::oscColour (0, 0.5f));
        g.drawText ("OSC 1", mixArea.withWidth (60), juce::Justification::centredLeft);
        g.setColour (Look::oscColour (1, 0.5f));
        g.drawText ("OSC 2", mixArea.withTrimmedLeft (mixArea.getWidth() - 60), juce::Justification::centredRight);
    }

    g.setColour (Look::outline);
    g.drawHorizontalLine (getHeight() - 76, 20.0f, (float) getWidth() - 20.0f);
}

void SetupPage::resized()
{
    auto area = getLocalBounds().reduced (20, 16);

    auto bottom = area.removeFromBottom (48);
    area.removeFromBottom (24);

    auto left = area.removeFromLeft ((area.getWidth() - 30) / 2);
    area.removeFromLeft (30);
    grid1.setBounds (left);
    grid2.setBounds (area);

    auto volumeArea = bottom.removeFromRight (juce::jmin (320, bottom.getWidth() / 3));
    bottom.removeFromRight (40);

    mixLabel.setBounds (bottom.removeFromLeft (56));
    mixArea = bottom;
    mix.setBounds (bottom.reduced (64, 0));

    volumeLabel.setBounds (volumeArea.removeFromLeft (70));
    volume.setBounds (volumeArea);
}
