#include "OscillatorsPage.h"
#include "Controls.h"
#include "ModulationEditor.h"
#include "WavetableFile.h"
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
        g.setFont (::Look::font (12.0f, isSelected ? juce::Font::bold : juce::Font::plain));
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
                g.setFont (::Look::font (10.5f, juce::Font::bold));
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
            g.setFont (::Look::font (10.5f, juce::Font::bold));
            g.drawFittedText (grid.shownMovers.getShortName(), badge.toNearestInt().reduced (3, 0), juce::Justification::centred, 1, 0.5f);
        }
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

    /** The buttons the tile shows: Copy alone on a built-in table, Edit, Copy and Delete on a drawn one or one
        made from a sample, and Copy and Delete on one read from another synth's wavetable file. */
    std::vector<std::pair<Action, const char*>> buttons() const
    {
        if (Wavetables::isImported (index))
            return { { copyAction, "Copy" }, { deleteAction, "Delete" } };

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
        g.setFont (::Look::font (12.0f, isShown ? juce::Font::bold : juce::Font::plain));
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
    enum Kind { draw, sample, import };

    DrawTile (ShapeGrid& g, Kind k) : grid (g), kind (k), forSamples (k != draw)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (kind == draw ? "Draw a wavetable" : kind == sample ? "Make a wavetable from a sample"
                                                                     : "Import a wavetable from another synth's file");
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
        g.setFont (::Look::font (30.0f));
        g.drawText (full ? "-" : "+", area.removeFromTop (area.getHeight() * 2 / 3), juce::Justification::centredBottom);
        g.setColour (full ? Look::dimText : Look::text);
        g.setFont (::Look::font (12.0f, juce::Font::bold));
        g.drawFittedText (full ? (forSamples ? "All 16 made" : "All 16 drawn")
                               : (kind == draw ? "Draw a table" : kind == sample ? "Load a sample" : "Import a wavetable"),
                          area, juce::Justification::centredTop, 1, 0.8f);
    }

    void mouseEnter (const juce::MouseEvent&) override    { repaint(); }
    void mouseExit (const juce::MouseEvent&) override     { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked() || isFull())
            return;

        if (kind == sample && grid.onLoadSample)    grid.onLoadSample (grid.osc);
        if (kind == import && grid.onImport)        grid.onImport (grid.osc);
        if (kind == draw && grid.onDraw)            grid.onDraw (grid.osc);
    }

private:
    ShapeGrid& grid;
    const Kind kind;
    const bool forSamples;
};

ShapeGrid::ShapeGrid (WavefrontsProcessor& p, int oscIndex)
    : processor (p),
      osc (oscIndex),
      parameterID (ParamIDs::shape (oscIndex)),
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

    drawTile = std::make_unique<DrawTile> (*this, DrawTile::draw);
    addChildComponent (*drawTile);
    sampleTile = std::make_unique<DrawTile> (*this, DrawTile::sample);
    addChildComponent (*sampleTile);
    importTile = std::make_unique<DrawTile> (*this, DrawTile::import);
    addChildComponent (*importTile);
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
    importTile->setVisible (Wavetables::categories()[category] == "Sample");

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
    g.setFont (::Look::font (16.0f, juce::Font::bold));
    g.drawText ("OSC " + juce::String (osc + 1), header.removeFromLeft (70), juce::Justification::centredLeft);
    // What moves its position: the pointer, as it's set for it, and anything else.
    juce::StringArray movedBy;
    if (shownPointer.on)
        movedBy.add (juce::String (Modulation::movesUpAndDown (osc) ? "up/down" : "left/right") + " on the pad");
    if (shownMovers.any())
        movedBy.add (shownMovers.getShortName());

    auto text = Wavetables::nameOf (selected);
    if (! movedBy.isEmpty())
        text << "  -  moved by " << movedBy.joinIntoString (" and ");
    text << ";  right-click Position to choose what moves it";

    g.setColour (Look::dimText);
    g.setFont (::Look::font (13.0f));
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

    // The tiles keep one size whatever the category, sized for the biggest one, counting the tiles that add one.
    constexpr int columns = 5;
    int mostTables = 1;
    for (int c = 0; c < tabs.size(); ++c)
    {
        const auto& name = Wavetables::categories()[c];
        mostTables = juce::jmax (mostTables, Wavetables::tablesIn (c).size() + (name == "Sample" ? 2 : name == "Custom" ? 1 : 0));
    }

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

    for (auto* tile : { drawTile.get(), sampleTile.get(), importTile.get() })
        if (tile->isVisible())
        {
            tile->setBounds (area.getX() + (place % columns) * tileWidth, area.getY() + (place / columns) * tileHeight, tileWidth, tileHeight);
            ++place;
        }
}

GranularitySlider::GranularitySlider (WavefrontsProcessor& p, int oscIndex)
    : attachment (p.parameters, ParamIDs::granularity (oscIndex), slider),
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
    g.setFont (::Look::font (13.0f));
    g.drawText ("Osc " + juce::String (osc + 1) + " Granularity", caption, juce::Justification::centredLeft);

    // What the ends mean, under the slider.
    auto ends = area.removeFromBottom (16).withTrimmedRight (64);
    g.setFont (::Look::font (11.0f));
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

//==============================================================================
namespace
{
    const juce::String dot (juce::CharPointer_UTF8 ("\xc2\xb7"));

    /** How near a whole semitone, on screen, dragging the tune snaps to it, however far it's zoomed in. */
    constexpr double snapPixels = 3.0;
}

/** Draws the tune slider's track: a dim line, lit in the oscillator's colour from the note itself (or the end of the
    part shown nearest it) to the tune, and a round thumb; and the zoom slider as a thin line and a small thumb. */
class TuneControl::Look final : public ::Look::Feel
{
public:
    explicit Look (TuneControl& c) : control (c) {}

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& drawn) override
    {
        const auto isTune = &drawn != &control.zoomSlider;
        const auto midY = (float) y + (float) height * 0.5f;
        const auto left = (float) x, right = (float) (x + width);

        g.setColour (::Look::outline.brighter (0.2f));
        g.fillRoundedRectangle (left, midY - 1.5f, right - left, 3.0f, 1.5f);

        if (isTune)
        {
            const auto origin = juce::jlimit (left, right, (float) drawn.getPositionOfValue (0.0) + left - (float) x);
            g.setColour (control.colour.withAlpha (0.75f));
            g.fillRoundedRectangle (juce::jmin (origin, sliderPos), midY - 1.5f, std::abs (sliderPos - origin), 3.0f, 1.5f);
        }

        const auto size = isTune ? 13.0f : 9.0f;
        g.setColour (isTune ? control.colour : ::Look::dimText);
        g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ sliderPos, midY }));
        g.setColour (::Look::background.withAlpha (0.6f));
        g.drawEllipse (juce::Rectangle<float> (size, size).withCentre ({ sliderPos, midY }), 1.0f);
    }

private:
    TuneControl& control;
};

/** The tune's slider: it snaps to whole semitones as it's dragged, unless Option is held; double-clicking puts the
    tune back to 0 even when that's beyond the part shown; and right-clicking (or Control-clicking) chooses what moves it. */
class TuneControl::TuneSlider final : public juce::Slider
{
public:
    std::function<double (double)> snap;
    std::function<void()> onAlternateClick, onDoubleClickReset;

    double snapValue (double attemptedValue, DragMode dragMode) override
    {
        if (snap == nullptr || dragMode == notDragging || juce::ModifierKeys::currentModifiers.isAltDown())
            return attemptedValue;

        return snap (attemptedValue);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        alternateClick = e.mods.isPopupMenu();

        if (alternateClick)
        {
            if (onAlternateClick != nullptr)
                onAlternateClick();
            return;
        }

        Slider::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! alternateClick)
            Slider::mouseDrag (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! alternateClick)
            Slider::mouseUp (e);

        alternateClick = false;
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (onDoubleClickReset != nullptr)
            onDoubleClickReset();
    }

private:
    bool alternateClick = false;
};

TuneControl::TuneControl (WavefrontsProcessor& p, int oscIndex)
    : processor (p),
      osc (oscIndex),
      colour (::Look::oscColour (oscIndex, 0.5f)),
      look (std::make_unique<Look> (*this)),
      slider (std::make_unique<TuneSlider>()),
      attachment (*p.parameters.getParameter (ParamIDs::tune (oscIndex)), [this] (float semitones) { showTune (semitones); }),
      zoomAttachment (p.parameters, ParamIDs::tuneZoom (oscIndex), zoomSlider)
{
    const auto name = "Osc " + juce::String (osc + 1);

    slider->setSliderStyle (juce::Slider::LinearHorizontal);
    slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider->setLookAndFeel (look.get());
    slider->setWantsKeyboardFocus (false);
    slider->setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    slider->setTitle (name + " tune");
    slider->snap = [this] (double semitones) { return Tuning::snap (semitones, getSnapDistance()); };
    slider->onAlternateClick = [this] { ModulationEditor::show (processor, Modulation::tuneTarget (osc), *slider); };
    slider->onDoubleClickReset = [this] { attachment.setValueAsCompleteGesture (0.0f); };

    // The slider shows only part of the tune's range, so it sets the tune itself, and only when it's moved: showing
    // the tune never sets it, even if the tune lies beyond the part shown.
    slider->onDragStart = [this]
    {
        dragging = true;
        attachment.beginGesture();
    };
    slider->onDragEnd = [this]
    {
        dragging = false;
        attachment.endGesture();
    };
    slider->onValueChange = [this]
    {
        if (dragging)
            attachment.setValueAsPartOfGesture ((float) slider->getValue());
        else
            attachment.setValueAsCompleteGesture ((float) slider->getValue());
    };
    addAndMakeVisible (*slider);

    zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    zoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    zoomSlider.setLookAndFeel (look.get());
    zoomSlider.setWantsKeyboardFocus (false);
    zoomSlider.setDoubleClickReturnValue (true, 0.0);
    zoomSlider.setTitle (name + " tune zoom");
    zoomSlider.setTooltip ("Zoom in on the tune, to set small tunings. Zooming in also makes what moves the tune move it less.");
    zoomSlider.onValueChange = [this] { moveWindow(); };
    addAndMakeVisible (zoomSlider);

    window = Tuning::getWindow (0.0f, Tuning::zoomToReach ((float) zoomSlider.getValue()));
    attachment.sendInitialUpdate();
    moveWindow();
    startTimerHz (30);
}

TuneControl::~TuneControl()
{
    slider->setLookAndFeel (nullptr);
    zoomSlider.setLookAndFeel (nullptr);
}

void TuneControl::showTune (float semitones)
{
    tune = semitones;

    // A tune set from elsewhere, such as a preset, that lies beyond the part of the scale shown moves it there.
    if (! dragging && ! window.contains (tune))
        moveWindow();
    else
        slider->setValue (tune, juce::dontSendNotification);

    repaint();
}

void TuneControl::moveWindow()
{
    window = Tuning::getWindow (tune, Tuning::zoomToReach ((float) zoomSlider.getValue()));
    slider->setRange (window.low, window.high);
    slider->setValue (tune, juce::dontSendNotification);
    repaint();
}

double TuneControl::getSnapDistance() const
{
    return snapPixels * (window.high - window.low) / std::max (1, slider->getWidth());
}

float TuneControl::xOf (float semitones) const
{
    return (float) slider->getX() + (float) slider->getPositionOfValue (juce::jlimit (window.low, window.high, semitones));
}

void TuneControl::timerCallback()
{
    if (! isShowing())
        return;

    const auto target = Modulation::tuneTarget (osc);
    const auto movers = processor.modulation.getMovers (target);
    const auto moved = movers.any() ? Tuning::fromPosition (processor.getMovedPosition (target)) : tune;

    if (movers != shownMovers || std::abs (moved - shownMoved) > 0.005f)
    {
        shownMovers = movers;
        shownMoved = moved;
        repaint();
    }
}

void TuneControl::paint (juce::Graphics& g)
{
    // The caption, and how far it's tuned (or moved to), naming the interval on a whole semitone.
    const auto moving = shownMovers.any();
    const auto shown = moving ? shownMoved : tune;
    const auto whole = Tuning::toWholeSemitones (shown);
    auto caption = captionArea;

    g.setColour (::Look::dimText);
    g.setFont (::Look::font (13.0f));
    const auto title = "Osc " + juce::String (osc + 1) + " Tune";
    g.drawText (title, caption.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), title) + 12),
                juce::Justification::centredLeft);

    const auto figure = Tuning::toText (shown) + (whole.has_value() && *whole != 0 ? "  " + dot + "  " + Tuning::getIntervalName (*whole)
                                                                                    : juce::String());
    g.setColour (moving ? ::Look::sourceColour (shownMovers.leadingSource()).brighter (0.3f) : ::Look::text);
    g.drawFittedText (figure + (moving ? "  (" + shownMovers.getShortName() + ")" : juce::String()), caption,
                      juce::Justification::centredLeft, 1, 0.8f);

    // How far either side the scale reaches, beside the zoom.
    g.setColour (::Look::dimText);
    g.setFont (::Look::font (12.0f));
    g.drawText ("Zoom " + Tuning::reachToText ((window.high - window.low) / 2.0f), zoomCaptionArea, juce::Justification::centredRight);

    const auto ticksTop = (float) tickArea.getY();
    const auto pixelsPerSemitone = (float) slider->getWidth() / (window.high - window.low);

    // Zoomed in, the finest steps between semitones that fit, as faint ticks.
    auto step = 0.0f;

    for (const auto candidate : { 0.5f, 0.25f, 0.1f })
        if (candidate * pixelsPerSemitone >= 7.0f)
            step = candidate;

    if (step > 0.0f)
    {
        g.setColour (::Look::outline.brighter (0.25f));

        for (auto i = (int) std::ceil (window.low / step - 0.001f); (float) i * step <= window.high + 0.001f; ++i)
            if (! Tuning::toWholeSemitones ((float) i * step).has_value())
                g.fillRect (juce::Rectangle<float> (1.0f, 2.0f).withPosition (xOf ((float) i * step) - 0.5f, ticksTop));
    }

    // A tick at each semitone: a longer, bright one at the note itself, and longer, numbered ones at the intervals
    // marked, above the note and below it. The interval the tune is on is picked out. Zoomed out too far for every
    // interval's number to fit, only the 5ths and octaves are numbered.
    g.setFont (::Look::font (10.5f));
    const auto numberedAll = pixelsPerSemitone >= 14.0f;
    const auto setWhole = Tuning::toWholeSemitones (tune);

    for (auto semitone = (int) std::ceil (window.low); semitone <= (int) std::floor (window.high); ++semitone)
    {
        const auto x = xOf ((float) semitone);
        const auto marked = std::find_if (Tuning::markedIntervals.begin(), Tuning::markedIntervals.end(),
                                          [semitone] (const Tuning::Interval& interval) { return interval.semitones == std::abs (semitone); });

        if (semitone == 0)
        {
            g.setColour (setWhole == 0 ? colour : ::Look::text.withAlpha (0.8f));
            g.fillRect (juce::Rectangle<float> (1.5f, 8.0f).withPosition (x - 0.75f, ticksTop));
        }
        else if (marked == Tuning::markedIntervals.end())
        {
            g.setColour (::Look::outline.brighter (0.45f));
            g.fillRect (juce::Rectangle<float> (1.0f, 3.0f).withPosition (x - 0.5f, ticksTop));
        }
        else
        {
            g.setColour (setWhole == semitone ? colour : ::Look::dimText);
            g.fillRect (juce::Rectangle<float> (1.0f, 5.0f).withPosition (x - 0.5f, ticksTop));

            if (numberedAll || marked->number == 5 || marked->number == 8 || marked->number == 12 || marked->number == 15)
                g.drawText (juce::String (marked->number), juce::Rectangle<float> (20.0f, 10.0f).withCentre ({ x, ticksTop + 10.0f }),
                            juce::Justification::centred);
        }
    }
}

void TuneControl::paintOverChildren (juce::Graphics& g)
{
    // What moves the tune: a line in its colour from where it's set to where it's been moved to, kept to the part shown.
    if (! shownMovers.any())
        return;

    const auto ringColour = ::Look::sourceColour (shownMovers.leadingSource());
    const auto y = (float) slider->getBounds().getCentreY() + 7.0f;
    const auto from = xOf (tune), to = xOf (shownMoved);

    g.setColour (ringColour.withAlpha (0.8f));
    g.fillRoundedRectangle (juce::jmin (from, to), y - 1.0f, std::abs (to - from), 2.0f, 1.0f);
    g.setColour (ringColour.withAlpha (0.3f));
    g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ to, y }));
    g.setColour (ringColour);
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ to, y }));
}

void TuneControl::resized()
{
    auto area = getLocalBounds();

    // The caption, with the zoom at the right; then the slider; then its scale.
    auto top = area.removeFromTop (20);
    zoomSlider.setBounds (top.removeFromRight (juce::jmin (110, top.getWidth() / 4)).reduced (0, 2));
    zoomCaptionArea = top.removeFromRight (84);
    top.removeFromRight (6);
    captionArea = top;

    area.removeFromTop (2);
    slider->setBounds (area.removeFromTop (20));
    tickArea = area.removeFromTop (16).withX (slider->getX()).withWidth (slider->getWidth());
    moveWindow();
}

//==============================================================================
ReplayPanel::ReplayPanel (WavefrontsProcessor& p, int oscIndex)
    : processor (p),
      osc (oscIndex),
      colour (Look::oscColour (oscIndex, 0.5f)),
      on (p.parameters, ParamIDs::replay (oscIndex), "Follow the sample", colour),
      pitch (p.parameters, ParamIDs::replayPitch (oscIndex), "Pitch motion", colour),
      noise (p.parameters, ParamIDs::replayNoise (oscIndex), "Noise", colour),
      onAttachment (*p.parameters.getParameter (ParamIDs::replay (oscIndex)), [this] (float value) { showOn (value >= 0.5f); })
{
    addAndMakeVisible (on);

    for (auto* dial : { &pitch, &noise })
        addAndMakeVisible (*dial);

    onAttachment.sendInitialUpdate();
    setSize (336, 330);
}

void ReplayPanel::showOn (bool isOn)
{
    // Only following the sample is there any of its pitch or noise to have more or less of.
    shownOn = isOn;

    for (auto* dial : { &pitch, &noise })
    {
        dial->setEnabled (isOn);
        dial->setAlpha (isOn ? 1.0f : 0.4f);
    }

    repaint();
}

void ReplayPanel::paint (juce::Graphics& g)
{
    g.setColour (colour);
    g.setFont (::Look::font (16.0f, juce::Font::bold));
    g.drawText ("Osc " + juce::String (osc + 1) + " sample", titleArea, juce::Justification::centredLeft);

    g.setColour (Look::text.withAlpha (0.75f));
    g.setFont (::Look::font (12.0f));
    g.drawFittedText (shownOn ? "Each place in the table plays as loud as the sample was there, following its pitch, with its noise. "
                                "Nothing moves through it by itself: the position does, wherever it's set and moved."
                              : "Off, the table plays its waveforms alone, all as loud as each other and steady in pitch.",
                      modeArea, juce::Justification::topLeft, 4, 0.9f);

    // What plays the sample as it was: a steady sweep from one end to the other in the sample's own time.
    juce::String recipe ("To move through it, give the position something to move it (right-click its Position dial).");

    if (const auto replay = Wavetables::replayOf (juce::roundToInt (processor.parameters.getRawParameterValue (ParamIDs::shape (osc))->load())))
    {
        const auto rate = 1.0 / replay->length;
        recipe = "The sample lasts " + juce::String (replay->length, replay->length < 10.0 ? 2 : 1) + " s. To hear it as it was, sweep the whole table in that time: "
                 "a Saw LFO at " + juce::String (rate, rate < 1.0 ? 3 : 2) + " Hz with Retrigger on, moving the position at 100% with Position at 50%. "
                 "Slower, faster, backwards or uneven, it follows whatever moves it.";
    }

    g.drawFittedText (recipe, noteArea, juce::Justification::topLeft, 6, 0.9f);
}

void ReplayPanel::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    titleArea = area.removeFromTop (24);
    area.removeFromTop (8);
    on.setBounds (area.removeFromTop (24).removeFromLeft (220));
    area.removeFromTop (8);
    modeArea = area.removeFromTop (58);
    area.removeFromTop (6);

    auto dials = area.removeFromTop (Dial::preferredHeight);
    const auto each = dials.getWidth() / 2;
    for (auto* dial : { &pitch, &noise })
        dial->setBounds (dials.removeFromLeft (each).withSizeKeepingCentre (Dial::preferredWidth, Dial::preferredHeight));

    area.removeFromTop (8);
    noteArea = area;
}

ReplayButton::ReplayButton (WavefrontsProcessor& p, int oscIndex) : Button ("Sample"), processor (p), osc (oscIndex)
{
    setWantsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("How this oscillator's table follows the sample it was made from");
    onClick = [this]
    {
        auto* top = getTopLevelComponent();
        juce::CallOutBox::launchAsynchronously (std::make_unique<ReplayPanel> (processor, osc), top->getLocalArea (this, getLocalBounds()), top);
    };

    refresh();
}

void ReplayButton::refresh()
{
    const auto isOn = processor.parameters.getRawParameterValue (ParamIDs::replay (osc))->load() >= 0.5f;

    if (isOn != shownOn || ! drawn)
    {
        shownOn = isOn;
        drawn = true;
        repaint();
    }
}

void ReplayButton::paintButton (juce::Graphics& g, bool isOver, bool)
{
    const auto colour = Look::oscColour (osc, 0.5f);
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f, 1.0f);

    g.setColour (shownOn ? colour.withAlpha (isOver ? 0.24f : 0.16f) : Look::panel.brighter (isOver ? 0.10f : 0.03f));
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (shownOn ? colour.withAlpha (0.9f) : Look::outline.brighter (0.2f));
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

    g.setColour (shownOn ? Look::text.brighter (0.3f) : Look::dimText);
    g.setFont (::Look::font (12.5f, juce::Font::bold));
    g.drawFittedText (shownOn ? "Follows its sample" : "Sample: tone only", getLocalBounds().reduced (6, 0), juce::Justification::centred, 1, 0.75f);
}

OscillatorsPage::OscillatorsPage (WavefrontsProcessor& p)
    : processor (p),
      volume (p.parameters, ParamIDs::volume, "Volume", Look::text),
      loader (p)
{
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto colour = Look::oscColour (osc, 0.5f);
        addAndMakeVisible (grids.add (new ShapeGrid (p, osc)));
        addAndMakeVisible (ons.add (new Switch (p.parameters, ParamIDs::oscOn (osc), "On", colour)));
        addAndMakeVisible (levels.add (new Dial (p.parameters, ParamIDs::level (osc), "Osc " + juce::String (osc + 1) + " Level", colour)));
        addAndMakeVisible (granularities.add (new GranularitySlider (p, osc)));
        addAndMakeVisible (tunes.add (new TuneControl (p, osc)));
        addChildComponent (replays.add (new ReplayButton (p, osc)));
        levels.getLast()->setModulation (p, Modulation::levelTarget (osc));

        // Where it plays through its table, from its start to its end; or, while something moves it, where that
        // moves it from (an LFO swings about it). Right-click it for what moves it.
        addAndMakeVisible (positions.add (new Dial (p.parameters, ParamIDs::position (osc), "Osc " + juce::String (osc + 1) + " Position", colour)));
        positions.getLast()->setModulation (p, Modulation::positionTarget (osc));
    }
    addAndMakeVisible (volume);

    randomizeButton.setWantsKeyboardFocus (false);
    randomizeButton.setTooltip ("Give every oscillator a table chosen at random from all of them, your own included");
    randomizeButton.setColour (juce::TextButton::buttonColourId, Look::panel);
    randomizeButton.setColour (juce::TextButton::textColourOffId, Look::text);
    randomizeButton.onClick = [this] { randomize(); };
    addAndMakeVisible (randomizeButton);

    // Drawing a table: the drawer covers the screen, and Done keeps the table and chooses it for the oscillator.
    addChildComponent (drawer);
    for (auto* grid : grids)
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
                grids[drawer.getOscillator()]->select (index);
        }

        drawer.setVisible (false);
    };

    // Any table copied: the drawer opens with curves taken through it, to draw on and keep as a new table.
    for (auto* grid : grids)
        grid->onCopy = [this] (int osc, int table)
        {
            drawer.copy (osc, table);
            drawer.setVisible (true);
            drawer.toFront (true);
            drawer.grabKeyboardFocus();
        };

    // A table made from a sample: the loader covers the screen, and Make table keeps it and chooses it.
    addChildComponent (loader);
    for (auto* grid : grids)
        grid->onLoadSample = [this] (int osc)
        {
            loader.setVisible (true);
            loader.toFront (true);
            loader.grabKeyboardFocus();
            loader.start (osc);
        };

    // A table read from another synth's wavetable file goes straight into a sample slot, chosen for the oscillator.
    for (auto* grid : grids)
        grid->onImport = [this] (int osc) { importWavetable (osc); };

    loader.onFinish = [this] (const Wavetables::Sampled& sampled)
    {
        if (! sampled.cycles.empty())
        {
            const auto editing = loader.getEditing();
            const auto index = editing >= 0 ? (Wavetables::replaceSampled (editing, sampled) ? editing : -1)
                                            : Wavetables::addSampled (sampled);
            if (index >= 0)
            {
                const auto osc = loader.getOscillator();
                grids[osc]->select (index);

                // A new table resynthesised from a sample starts out following it, with all of its pitch and noise.
                if (editing < 0 && sampled.isResynthesised())
                {
                    processor.setParameterValue (ParamIDs::replay (osc), 1.0f);
                    processor.setParameterValue (ParamIDs::replayPitch (osc), 1.0f);
                    processor.setParameterValue (ParamIDs::replayNoise (osc), 1.0f);
                }
            }

            // Made again in place, it may only have been renamed, which choosing it again doesn't show.
            for (auto* grid : grids)
                grid->repaint();
        }

        loader.setVisible (false);
    };

    // A drawn table drawn again: the drawer opens with its curves. One made from a sample opens in the loader.
    for (auto* grid : grids)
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
    for (auto* grid : grids)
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

                for (auto* g : safe->grids)
                    if (g->getSelected() == table)
                        g->select (Wavetables::indexOf ("Basic Shapes"));
            });
        };

    volume.setModulation (p, Modulation::volume);

    timerCallback();
    startTimerHz (10);
}

void OscillatorsPage::randomize()
{
    // Every table there is: the built-in ones, and the drawn and sample slots that hold one.
    juce::Array<int> available;
    for (int i = 0; i < Wavetables::numTables(); ++i)
        if ((! Wavetables::isCustom (i) || Wavetables::isDrawn (i)) && (! Wavetables::isSampled (i) || Wavetables::isLoaded (i)))
            available.add (i);

    auto& random = juce::Random::getSystemRandom();
    for (int osc = 0; osc < numOscillators; ++osc)
        processor.setParameterValue (ParamIDs::shape (osc), (float) available[random.nextInt (available.size())]);
}

void OscillatorsPage::importWavetable (int osc)
{
    chooser = std::make_unique<juce::FileChooser> ("Import a wavetable", importFolder, WavetableFile::filePatterns);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer (this), osc] (const juce::FileChooser& chosen)
    {
        const auto file = chosen.getResult();
        if (safe == nullptr || file == juce::File())
            return;

        safe->importFolder = file.getParentDirectory();
        const auto read = WavetableFile::read (file);

        if (read.table.cycles.empty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import " + file.getFileName(), read.error);
            return;
        }

        const auto index = Wavetables::addSampled (read.table);
        if (index < 0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import " + file.getFileName(),
                                                    "All 16 sample slots are taken: delete one to make room.");
            return;
        }

        safe->grids[osc]->select (index);
    });
}

void OscillatorsPage::timerCallback()
{
    // An oscillator that's off shows faintly, though it can still be set up.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto on = processor.parameters.getRawParameterValue (ParamIDs::oscOn (osc))->load() >= 0.5f;
        const auto alpha = on ? 1.0f : 0.4f;
        grids[osc]->setAlpha (alpha);
        levels[osc]->setAlpha (alpha);
        positions[osc]->setAlpha (alpha);
        granularities[osc]->setAlpha (alpha);
        tunes[osc]->setAlpha (alpha);

        // Its Replay button shows while its table's one resynthesised from a sample.
        const auto table = (int) processor.parameters.getRawParameterValue (ParamIDs::shape (osc))->load();
        replays[osc]->setVisible (Wavetables::replayOf (table) != nullptr);
        replays[osc]->setAlpha (alpha);
        replays[osc]->refresh();
    }
}

void OscillatorsPage::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    // Rules between the oscillators.
    g.setColour (Look::outline);
    g.drawHorizontalLine (dividerY, 20.0f, (float) volume.getX() - 20.0f);
    g.drawVerticalLine (dividerX, 12.0f, (float) gridBottom);
}

void OscillatorsPage::resized()
{
    drawer.setBounds (getLocalBounds());
    loader.setBounds (getLocalBounds());

    auto area = getLocalBounds().reduced (20, 12);

    // The volume at the far right, halfway down.
    auto volumeColumn = area.removeFromRight (Dial::preferredWidth);
    volume.setBounds (volumeColumn.withSizeKeepingCentre (Dial::preferredWidth, Dial::preferredHeight));
    area.removeFromRight (20);

    // Randomize at the bottom left, under the oscillators.
    randomizeButton.setBounds (area.removeFromBottom (28).withWidth (110));
    area.removeFromBottom (10);
    gridBottom = area.getBottom();

    // The oscillators in two rows of two: 1 and 2 above, 3 and 4 below.
    constexpr int gap = 24;
    const auto cellWidth = (area.getWidth() - gap) / 2, cellHeight = (area.getHeight() - gap) / 2;
    dividerX = area.getX() + cellWidth + gap / 2;
    dividerY = area.getY() + cellHeight + gap / 2;

    for (int osc = 0; osc < numOscillators; ++osc)
    {
        juce::Rectangle<int> cell (area.getX() + (osc % 2) * (cellWidth + gap), area.getY() + (osc / 2) * (cellHeight + gap),
                                   cellWidth, cellHeight);

        // Its tables on the left, with its tune under them; on the right, whether it's on, its level and position,
        // then its granularity. The position goes under the level where there's room, and beside it where there isn't.
        constexpr int stackedHeight = 32 + 2 * Dial::preferredHeight + 8 + 8 + 68 + 36;
        const auto stacked = cell.getHeight() >= stackedHeight;
        auto column = cell.removeFromRight (stacked ? 150 : 2 * Dial::preferredWidth);
        cell.removeFromRight (12);
        tunes[osc]->setBounds (cell.removeFromBottom (TuneControl::preferredHeight));
        cell.removeFromBottom (6);
        grids[osc]->setBounds (cell);

        ons[osc]->setBounds (column.removeFromTop (26).withSizeKeepingCentre (70, 22));
        column.removeFromTop (6);
        if (stacked)
        {
            levels[osc]->setBounds (column.removeFromTop (Dial::preferredHeight).withSizeKeepingCentre (Dial::preferredWidth, Dial::preferredHeight));
            column.removeFromTop (8);
            positions[osc]->setBounds (column.removeFromTop (Dial::preferredHeight).withSizeKeepingCentre (Dial::preferredWidth, Dial::preferredHeight));
        }
        else
        {
            auto dials = column.removeFromTop (Dial::preferredHeight);
            levels[osc]->setBounds (dials.removeFromLeft (Dial::preferredWidth));
            positions[osc]->setBounds (dials);
        }
        column.removeFromTop (8);
        granularities[osc]->setBounds (column.removeFromTop (68));

        // Its Replay button in what's left, close under the granularity when the window's at its smallest.
        column.removeFromTop (juce::jlimit (0, 10, column.getHeight() - 26));
        replays[osc]->setBounds (column.removeFromTop (juce::jmin (26, column.getHeight())));
    }
}
