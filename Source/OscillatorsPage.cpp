#include "OscillatorsPage.h"
#include "Controls.h"
#include "ModulationEditor.h"
#include "WaveViewport.h"
#include "Wavetables.h"

class ShapeGrid::Tile final : public juce::Component
{
public:
    Tile (ShapeGrid& g, int i) : grid (g), index (i)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (Wavetables::nameOf (i));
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
        g.drawFittedText (Wavetables::nameOf (index), nameArea.toNearestInt(), juce::Justification::centred, 1, 0.8f);

        // Any table can be copied to draw on, and a drawn one drawn again or deleted, from buttons that show while the
        // pointer's over it.
        if (isMouseOver())
        {
            for (const auto& [action, label] : buttons())
            {
                const auto area = buttonArea (action);
                const auto over = area.contains (getMouseXYRelative().toFloat());
                g.setColour (Look::background.withAlpha (0.85f));
                g.fillRoundedRectangle (area, 8.0f);
                g.setColour (over ? Look::text.brighter (0.4f) : Look::outline.brighter (0.4f));
                g.drawRoundedRectangle (area, 8.0f, 1.0f);
                g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
                g.drawText (label, area, juce::Justification::centred);
            }
        }

        // The chosen table names what moves the position through it, in its colour.
        if (isSelected && grid.shownMovers.any())
        {
            const auto sourceColour = Look::sourceColour (grid.shownMovers.leadingSource());
            const auto badge = juce::Rectangle<float> (46.0f, 17.0f).withPosition (bounds.getRight() - 51.0f, bounds.getY() + 5.0f);
            g.setColour (sourceColour.withAlpha (0.18f));
            g.fillRoundedRectangle (badge, 8.5f);
            g.setColour (sourceColour);
            g.drawRoundedRectangle (badge, 8.5f, 1.0f);
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawFittedText (grid.shownMovers.getShortName(), badge.toNearestInt().reduced (3, 0), juce::Justification::centred, 1, 0.5f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            ModulationEditor::show (grid.processor, grid.positionTarget(), *this);
    }

    void mouseEnter (const juce::MouseEvent&) override    { repaint(); }
    void mouseExit (const juce::MouseEvent&) override     { repaint(); }
    void mouseMove (const juce::MouseEvent&) override     { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked() || e.mods.isPopupMenu())
            return;

        for (const auto& [action, label] : buttons())
        {
            if (! buttonArea (action).contains (e.position))
                continue;

            if (action == editAction && grid.onEdit)        grid.onEdit (grid.osc, index);
            if (action == copyAction && grid.onCopy)        grid.onCopy (grid.osc, index);
            if (action == deleteAction && grid.onDelete)    grid.onDelete (index);
            return;
        }

        grid.select (index);
    }

private:
    // Along the foot of the picture, just above the name.
    juce::Rectangle<float> buttonRow() const
    {
        const auto bounds = getLocalBounds().toFloat().reduced (3.0f);
        return { bounds.getX() + 8.0f, bounds.getBottom() - 7.0f - 16.0f - 3.0f - 18.0f, bounds.getWidth() - 16.0f, 18.0f };
    }

    enum Action { editAction, copyAction, deleteAction };

    /** The buttons the tile shows: Copy alone on a built-in table, and Edit, Copy and Delete on a drawn one or one
        made from a sample. */
    std::vector<std::pair<Action, const char*>> buttons() const
    {
        if (Wavetables::isCustom (index) || Wavetables::isSampled (index))
            return { { editAction, "Edit" }, { copyAction, "Copy" }, { deleteAction, "Delete" } };

        return { { copyAction, "Copy" } };
    }

    /** A button's place along the row, which they share evenly; Copy alone sits in the middle. */
    juce::Rectangle<float> buttonArea (Action action) const
    {
        const auto row = buttonRow();
        const auto shown = buttons();

        if (shown.size() == 1)
            return row.withSizeKeepingCentre (juce::jmin (row.getWidth(), 56.0f), row.getHeight());

        const auto width = (row.getWidth() - 4.0f * (float) (shown.size() - 1)) / (float) shown.size();
        for (size_t i = 0; i < shown.size(); ++i)
            if (shown[i].first == action)
                return row.withX (row.getX() + (float) i * (width + 4.0f)).withWidth (width);

        return {};
    }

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

/** The tile at the end of the Custom category, that opens the drawer to draw a new table there, and the one at the end
    of the Sample category, that opens the sample loader. */
class ShapeGrid::DrawTile final : public juce::Component
{
public:
    DrawTile (ShapeGrid& g, bool samples) : grid (g), forSamples (samples)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (forSamples ? "Make a wavetable from a sample" : "Draw a wavetable");
    }

    bool isFull() const
    {
        return Wavetables::tablesIn (Wavetables::categories().indexOf (forSamples ? "Sample" : "Custom")).size()
            >= (forSamples ? Wavetables::numSampled : Wavetables::numCustom);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (3.0f);
        const auto full = isFull();
        const auto colour = Look::oscColour (grid.osc, 0.5f);

        g.setColour (Look::panel.brighter (isMouseOver() && ! full ? 0.08f : 0.0f));
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour ((full ? Look::outline : colour).withAlpha (0.8f));
        const float dashes[] = { 5.0f, 4.0f };
        juce::Path outline;
        outline.addRoundedRectangle (bounds, 8.0f);
        juce::PathStrokeType (1.2f).createDashedStroke (outline, outline, dashes, 2);
        g.fillPath (outline);

        auto area = bounds.reduced (8.0f).toNearestInt();
        g.setFont (juce::FontOptions (30.0f));
        g.drawText (full ? "-" : "+", area.removeFromTop (area.getHeight() * 2 / 3), juce::Justification::centredBottom);
        g.setColour (full ? Look::dimText : Look::text);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawFittedText (forSamples ? (full ? "All 16 made" : "Load a sample") : (full ? "All 16 drawn" : "Draw a table"),
                          area, juce::Justification::centredTop, 1, 0.8f);
    }

    void mouseEnter (const juce::MouseEvent&) override    { repaint(); }
    void mouseExit (const juce::MouseEvent&) override     { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked() || isFull())
            return;

        if (forSamples && grid.onLoadSample)    grid.onLoadSample (grid.osc);
        if (! forSamples && grid.onDraw)        grid.onDraw (grid.osc);
    }

private:
    ShapeGrid& grid;
    const bool forSamples;
};

ShapeGrid::ShapeGrid (WavefrontsProcessor& p, int oscIndex)
    : processor (p),
      osc (oscIndex),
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

    drawTile = std::make_unique<DrawTile> (*this, false);
    addChildComponent (*drawTile);
    sampleTile = std::make_unique<DrawTile> (*this, true);
    addChildComponent (*sampleTile);
    shownCustomVersion = Wavetables::customVersion();

    attachment.sendInitialUpdate();
    startTimerHz (10);
}

ShapeGrid::~ShapeGrid() = default;

void ShapeGrid::timerCallback()
{
    // A table drawn or made from a sample (from either oscillator) shows in its category.
    if (const auto version = Wavetables::customVersion(); version != shownCustomVersion)
    {
        shownCustomVersion = version;
        showCategory (shownCategory);
    }

    const auto movers = processor.modulation.getMovers (positionTarget());
    const auto pointer = processor.modulation.getPointerAssignment (osc);

    if (movers != shownMovers || pointer != shownPointer)
    {
        shownMovers = movers;
        shownPointer = pointer;
        repaint();

        if (juce::isPositiveAndBelow (selected, tiles.size()))
            tiles[selected]->repaint();
    }
}

void ShapeGrid::select (int index)
{
    attachment.setValueAsCompleteGesture ((float) index);
}

void ShapeGrid::showCategory (int category)
{
    shownCategory = category;

    for (int i = 0; i < tiles.size(); ++i)
    {
        tiles[i]->setVisible (Wavetables::categoryOf (i) == category
                              && (! Wavetables::isCustom (i) || Wavetables::isDrawn (i))
                              && (! Wavetables::isSampled (i) || Wavetables::isLoaded (i)));
        if (tiles[i]->isVisible())
            tiles[i]->setTitle (Wavetables::nameOf (i));
    }

    drawTile->setVisible (Wavetables::categories()[category] == "Custom");
    sampleTile->setVisible (Wavetables::categories()[category] == "Sample");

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
    // What moves its position: the pointer, as it's set for it, and anything else.
    juce::StringArray movedBy;
    if (shownPointer.on)
        movedBy.add (juce::String (osc == 0 ? "up/down" : "left/right") + " on the pad");
    if (shownMovers.any())
        movedBy.add (shownMovers.getShortName());

    auto text = Wavetables::nameOf (selected);
    if (! movedBy.isEmpty())
        text << "  -  moved by " << movedBy.joinIntoString (" and ");
    text << ";  right-click a table to choose what moves it";

    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText (text, header, juce::Justification::centredLeft, 1, 0.8f);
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

    for (auto* tile : { drawTile.get(), sampleTile.get() })
        if (tile->isVisible())
            tile->setBounds (area.getX() + (place % columns) * tileWidth, area.getY() + (place / columns) * tileHeight, tileWidth, tileHeight);
}

GranularitySlider::GranularitySlider (WavefrontsProcessor& p, int oscIndex)
    : attachment (p.parameters, oscIndex == 0 ? ParamIDs::granularity1 : ParamIDs::granularity2, slider),
      osc (oscIndex)
{
    const auto colour = Look::oscColour (osc, 0.5f);
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    slider.setDoubleClickReturnValue (true, (double) Granularity::smooth);
    slider.setColour (juce::Slider::trackColourId, colour.withAlpha (0.7f));
    slider.setColour (juce::Slider::backgroundColourId, Look::outline);
    slider.setColour (juce::Slider::thumbColourId, colour);
    slider.setColour (juce::Slider::textBoxTextColourId, Look::text);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (slider);
}

void GranularitySlider::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto caption = area.removeFromTop (20);
    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Osc " + juce::String (osc + 1) + " Granularity", caption, juce::Justification::centredLeft);

    // What the ends mean, under the slider.
    auto ends = area.removeFromBottom (16).withTrimmedRight (64);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("8 steps", ends, juce::Justification::centredLeft);
    g.drawText ("Smooth", ends, juce::Justification::centredRight);
}

void GranularitySlider::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (20);
    area.removeFromBottom (16);
    slider.setBounds (area);
}

OscillatorsPage::OscillatorsPage (WavefrontsProcessor& p)
    : grid1 (p, 0),
      grid2 (p, 1),
      level1 (p.parameters, ParamIDs::level1, "Osc 1 Level", Look::oscColour (0, 0.5f)),
      level2 (p.parameters, ParamIDs::level2, "Osc 2 Level", Look::oscColour (1, 0.5f)),
      volume (p.parameters, ParamIDs::volume, "Volume", Look::text),
      granularity1 (p, 0),
      granularity2 (p, 1)
{
    for (auto* child : std::initializer_list<juce::Component*> { &grid1, &grid2, &level1, &level2, &volume, &granularity1, &granularity2 })
        addAndMakeVisible (child);

    // Drawing a table: the drawer covers the screen, and Done keeps the table and chooses it for the oscillator.
    addChildComponent (drawer);
    for (auto* grid : { &grid1, &grid2 })
        grid->onDraw = [this] (int osc)
        {
            drawer.start (osc);
            drawer.setVisible (true);
            drawer.toFront (true);
            drawer.grabKeyboardFocus();
        };

    drawer.onFinish = [this] (const std::vector<Wavetables::Curve>& curves)
    {
        if (! curves.empty())
        {
            const auto editing = drawer.getEditing();
            const auto index = editing >= 0 ? (Wavetables::replaceCustom (editing, curves) ? editing : -1)
                                            : Wavetables::addCustom (curves);
            if (index >= 0)
                (drawer.getOscillator() == 0 ? grid1 : grid2).select (index);
        }

        drawer.setVisible (false);
    };

    // Any table copied: the drawer opens with curves taken through it, to draw on and keep as a new table.
    for (auto* grid : { &grid1, &grid2 })
        grid->onCopy = [this] (int osc, int table)
        {
            drawer.copy (osc, table);
            drawer.setVisible (true);
            drawer.toFront (true);
            drawer.grabKeyboardFocus();
        };

    // A table made from a sample: the loader covers the screen, and Make table keeps it and chooses it.
    addChildComponent (loader);
    for (auto* grid : { &grid1, &grid2 })
        grid->onLoadSample = [this] (int osc)
        {
            loader.setVisible (true);
            loader.toFront (true);
            loader.grabKeyboardFocus();
            loader.start (osc);
        };

    loader.onFinish = [this] (const Wavetables::Sampled& sampled)
    {
        if (! sampled.cycles.empty())
        {
            const auto editing = loader.getEditing();
            const auto index = editing >= 0 ? (Wavetables::replaceSampled (editing, sampled) ? editing : -1)
                                            : Wavetables::addSampled (sampled);
            if (index >= 0)
                (loader.getOscillator() == 0 ? grid1 : grid2).select (index);

            // Made again in place, it may only have been renamed, which choosing it again doesn't show.
            for (auto* grid : { &grid1, &grid2 })
                grid->repaint();
        }

        loader.setVisible (false);
    };

    // A drawn table drawn again: the drawer opens with its curves. One made from a sample opens in the loader.
    for (auto* grid : { &grid1, &grid2 })
        grid->onEdit = [this] (int osc, int table)
        {
            if (Wavetables::isSampled (table))
            {
                loader.setVisible (true);
                loader.toFront (true);
                loader.grabKeyboardFocus();
                loader.edit (osc, table);
                return;
            }

            drawer.edit (osc, table);
            drawer.setVisible (true);
            drawer.toFront (true);
            drawer.grabKeyboardFocus();
        };

    // A drawn table (or one made from a sample) deleted, once that's confirmed: an oscillator playing it changes to Basic Shapes.
    for (auto* grid : { &grid1, &grid2 })
        grid->onDelete = [this] (int table)
        {
            const auto options = juce::MessageBoxOptions()
                                     .withIconType (juce::MessageBoxIconType::WarningIcon)
                                     .withTitle ("Delete " + Wavetables::nameOf (table) + "?")
                                     .withMessage ("It goes for good, and any sound that uses it will need another table.")
                                     .withButton ("Delete")
                                     .withButton ("Cancel")
                                     .withAssociatedComponent (this);

            juce::AlertWindow::showAsync (options, [safe = juce::Component::SafePointer (this), table] (int result)
            {
                if (result != 1 || safe == nullptr)
                    return;

                if (Wavetables::isSampled (table))
                    Wavetables::deleteSampled (table);
                else
                    Wavetables::deleteCustom (table);

                for (auto* g : { &safe->grid1, &safe->grid2 })
                    if (g->getSelected() == table)
                        g->select (Wavetables::indexOf ("Basic Shapes"));
            });
        };

    level1.setModulation (p, Modulation::level1);
    level2.setModulation (p, Modulation::level2);
    volume.setModulation (p, Modulation::volume);
}

void OscillatorsPage::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    // A rule between the tables and the levels.
    g.setColour (Look::outline);
    g.drawHorizontalLine (dividerY, 20.0f, (float) getWidth() - 20.0f);
}

void OscillatorsPage::resized()
{
    drawer.setBounds (getLocalBounds());
    loader.setBounds (getLocalBounds());

    auto area = getLocalBounds().reduced (20, 12);

    // Each oscillator's level under its tables, and the volume at the far right.
    auto bottom = area.removeFromBottom (Dial::preferredHeight);
    area.removeFromBottom (10);
    dividerY = area.getBottom() + 4;
    area.removeFromBottom (8);

    auto left = area.removeFromLeft ((area.getWidth() - 30) / 2);
    area.removeFromLeft (30);
    grid1.setBounds (left);
    grid2.setBounds (area);

    level1.setBounds (bottom.getX(), bottom.getY(), Dial::preferredWidth, Dial::preferredHeight);
    level2.setBounds (area.getX(), bottom.getY(), Dial::preferredWidth, Dial::preferredHeight);
    volume.setBounds (bottom.getRight() - Dial::preferredWidth, bottom.getY(), Dial::preferredWidth, Dial::preferredHeight);

    // Each oscillator's granularity beside its level, centred on the dial.
    const auto sliderArea = [&] (int fromX, int toX)
    {
        return juce::Rectangle<int> (fromX, bottom.getCentreY() - 34, juce::jmin (320, toX - fromX), 68);
    };
    granularity1.setBounds (sliderArea (level1.getRight() + 20, left.getRight()));
    granularity2.setBounds (sliderArea (level2.getRight() + 20, volume.getX() - 30));
}
