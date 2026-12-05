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

        auto picture = bounds.reduced (10.0f, 8.0f);
        auto nameArea = picture.removeFromBottom (18.0f);
        picture.removeFromBottom (4.0f);

        const auto w = picture.getWidth(), h = picture.getHeight();
        const Look::Projection projection { { picture.getX(), picture.getY() + h * 0.72f }, { w * 0.70f, 0.0f },
                                            { 0.0f, -h * 0.20f }, { w * 0.30f, -h * 0.50f } };
        Look::drawTable (g, Wavetables::get (index), projection, grid.osc, 0.5f, 0.0f, 0.45f, 8);

        g.setColour (isSelected ? Look::text.brighter (0.3f) : Look::dimText);
        g.setFont (juce::FontOptions (12.5f, isSelected ? juce::Font::bold : juce::Font::plain));
        g.drawText (Wavetables::names()[index], nameArea, juce::Justification::centred);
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

ShapeGrid::ShapeGrid (WavefrontsProcessor& p, int oscIndex)
    : osc (oscIndex),
      parameterID (oscIndex == 0 ? ParamIDs::shape1 : ParamIDs::shape2),
      attachment (*p.parameters.getParameter (parameterID),
                  [this] (float value)
                  {
                      selected = (int) value;
                      repaint();
                      for (auto* tile : tiles)
                          tile->repaint();
                  })
{
    for (int i = 0; i < Wavetables::numTables(); ++i)
        addAndMakeVisible (tiles.add (new Tile (*this, i)));

    attachment.sendInitialUpdate();
}

ShapeGrid::~ShapeGrid() = default;

void ShapeGrid::select (int index)
{
    attachment.setValueAsCompleteGesture ((float) index);
}

void ShapeGrid::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (28);
    g.setColour (Look::oscColour (osc, 0.5f));
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText ("OSC " + juce::String (osc + 1), header.removeFromLeft (70), juce::Justification::centredLeft);
    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (osc == 0 ? "Wavetable  -  moved by up/down on the pad" : "Wavetable  -  moved by left/right on the pad",
                header, juce::Justification::centredLeft);
}

void ShapeGrid::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (34);

    constexpr int columns = 4;
    const auto rows = (tiles.size() + columns - 1) / columns;
    const auto tileWidth = area.getWidth() / columns;
    const auto tileHeight = area.getHeight() / rows;

    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->setBounds (area.getX() + (i % columns) * tileWidth, area.getY() + (i / columns) * tileHeight, tileWidth, tileHeight);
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
