#include "TableDrawer.h"
#include "WaveViewport.h"

namespace
{
    constexpr auto points = Wavetables::curvePoints;

    /** Draws a curve across an area, from one end of its cycle to the other, joining back up with its first point. */
    juce::Path pathOf (const Wavetables::Curve& curve, juce::Rectangle<float> area)
    {
        juce::Path path;

        for (int i = 0; i <= points; ++i)
        {
            const auto x = area.getX() + area.getWidth() * (float) i / (float) points;
            const auto y = area.getCentreY() - curve[(size_t) (i % points)] * area.getHeight() * 0.5f;

            if (i == 0)
                path.startNewSubPath (x, y);
            else
                path.lineTo (x, y);
        }

        return path;
    }
}

//======================================================================================================================
/** The frame the curve's drawn in. Dragging sets every point the pointer crosses, joined up in straight lines, so a
    fast stroke leaves no gaps. The right-hand end is point 0 again, so drawing at either end moves both. */
class TableDrawer::Canvas final : public juce::Component
{
public:
    explicit Canvas (TableDrawer& d) : drawer (d)
    {
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto frame = drawArea();
        const auto colour = drawer.colourOf (drawer.shown);

        g.setColour (Look::panel);
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (Look::outline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);

        // A grid: quarters of the cycle across, and the middle and halfway lines up and down.
        g.setColour (Look::outline.withAlpha (0.6f));
        for (int i = 1; i < 4; ++i)
            g.drawVerticalLine (juce::roundToInt (frame.getX() + frame.getWidth() * (float) i / 4.0f), frame.getY(), frame.getBottom());
        for (const auto level : { -0.5f, 0.5f })
            g.drawHorizontalLine (juce::roundToInt (frame.getCentreY() - level * frame.getHeight() * 0.5f), frame.getX(), frame.getRight());
        g.setColour (Look::outline.brighter (0.3f));
        g.drawHorizontalLine (juce::roundToInt (frame.getCentreY()), frame.getX(), frame.getRight());
        g.drawRect (frame, 1.0f);

        // The neighbouring curves, faintly, to draw against.
        for (const auto neighbour : { drawer.shown - 1, drawer.shown + 1 })
        {
            if (juce::isPositiveAndBelow (neighbour, drawer.count))
            {
                g.setColour (drawer.colourOf (neighbour).withAlpha (0.28f));
                g.strokePath (pathOf (drawer.curves[(size_t) neighbour], frame), juce::PathStrokeType (1.5f));
            }
        }

        // The curve, glowing.
        const auto path = pathOf (drawer.curves[(size_t) drawer.shown], frame);
        g.setColour (colour.withAlpha (0.18f));
        g.strokePath (path, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // The ends, which are one point.
        const auto endY = frame.getCentreY() - drawer.curves[(size_t) drawer.shown][0] * frame.getHeight() * 0.5f;
        for (const auto x : { frame.getX(), frame.getRight() })
        {
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ x, endY }));
            g.setColour (Look::background);
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x, endY }));
        }

        g.setColour (Look::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Drag to draw. The two ends are one point, so the wave joins up as it cycles.",
                    getLocalBounds().removeFromBottom (24).reduced (16, 0), juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        last = pointAt (e.position);
        set (last.first, last.second);
        drawer.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto now = pointAt (e.position);
        const auto from = last.first, to = now.first;
        const auto steps = std::abs (to - from);

        for (int s = 0; s <= steps; ++s)
        {
            const auto share = steps == 0 ? 1.0f : (float) s / (float) steps;
            set (from + (to > from ? s : -s), last.second + (now.second - last.second) * share);
        }

        last = now;
        drawer.repaint();
    }

private:
    juce::Rectangle<float> drawArea() const
    {
        return getLocalBounds().toFloat().reduced (22.0f, 18.0f).withTrimmedBottom (18.0f);
    }

    /** The point (0 to points, where points is the far end) and value under the pointer. */
    std::pair<int, float> pointAt (juce::Point<float> position) const
    {
        const auto frame = drawArea();
        const auto along = juce::jlimit (0.0f, 1.0f, (position.x - frame.getX()) / frame.getWidth());
        const auto value = juce::jlimit (-1.0f, 1.0f, (frame.getCentreY() - position.y) / (frame.getHeight() * 0.5f));
        return { juce::roundToInt (along * (float) points), value };
    }

    void set (int point, float value)
    {
        // The far end is the first point again.
        drawer.curves[(size_t) drawer.shown][(size_t) (point % points)] = value;
    }

    TableDrawer& drawer;
    std::pair<int, float> last { 0, 0.0f };
};

//======================================================================================================================
TableDrawer::TableDrawer() : canvas (std::make_unique<Canvas> (*this))
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (*canvas);

    for (auto* button : { &previous, &next, &clear, &cancel, &done })
    {
        button->setWantsKeyboardFocus (false);
        button->setColour (juce::TextButton::buttonColourId, Look::panel);
        button->setColour (juce::TextButton::textColourOffId, Look::text);
        addAndMakeVisible (*button);
    }

    previous.onClick = [this] { show (shown - 1); };
    next.onClick = [this] { show (shown + 1); };
    clear.onClick = [this] { curves[(size_t) shown].fill (0.0f); repaint(); };
    cancel.onClick = [this] { if (onFinish) onFinish ({}); };
    done.onClick = [this]
    {
        if (onFinish)
            onFinish (std::vector<Wavetables::Curve> (curves.begin(), curves.begin() + count));
    };

    countSlider.setSliderStyle (juce::Slider::IncDecButtons);
    countSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 26);
    countSlider.setRange (Wavetables::fewestCurves, Wavetables::mostCurves, 1.0);
    countSlider.setIncDecButtonsMode (juce::Slider::incDecButtonsNotDraggable);
    countSlider.setColour (juce::Slider::textBoxTextColourId, Look::text);
    countSlider.setColour (juce::Slider::textBoxOutlineColourId, Look::outline);
    countSlider.setColour (juce::TextButton::buttonColourId, Look::panel);
    countSlider.onValueChange = [this] { setCount ((int) countSlider.getValue()); };
    addAndMakeVisible (countSlider);
}

TableDrawer::~TableDrawer() = default;

void TableDrawer::start (int oscIndex)
{
    osc = oscIndex;
    editing = -1;

    for (auto& curve : curves)
        curve.fill (0.0f);

    count = 4;
    countSlider.setValue (count, juce::dontSendNotification);
    show (0);
}

void TableDrawer::edit (int oscIndex, int table)
{
    start (oscIndex);
    const auto drawn = Wavetables::curvesOf (table);

    if (drawn.size() < (size_t) Wavetables::fewestCurves)
        return;

    editing = table;
    std::copy (drawn.begin(), drawn.begin() + (std::ptrdiff_t) juce::jmin (drawn.size(), curves.size()), curves.begin());
    count = (int) juce::jmin (drawn.size(), curves.size());
    countSlider.setValue (count, juce::dontSendNotification);
    show (0);
}

void TableDrawer::show (int curve)
{
    shown = juce::jlimit (0, count - 1, curve);
    previous.setEnabled (shown > 0);
    next.setEnabled (shown < count - 1);
    repaint();
}

void TableDrawer::setCount (int newCount)
{
    // Curves taken away keep what was drawn on them, should they be put back; ones added come back as they were.
    count = juce::jlimit (Wavetables::fewestCurves, Wavetables::mostCurves, newCount);
    show (shown);
}

juce::Colour TableDrawer::colourOf (int curve) const
{
    // The oscillator's colour where the curve sits in the table.
    return Look::oscColour (osc, (float) curve / (float) (count - 1));
}

void TableDrawer::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    g.setColour (Look::oscColour (osc, 0.5f));
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    const auto title = editing >= 0 ? "Edit " + Wavetables::names()[editing] : juce::String ("Draw a wavetable");
    g.drawText (title, titleArea, juce::Justification::centredLeft);

    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    const auto titleWidth = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)), title);
    g.drawText (editing >= 0 ? juce::String ("Done changes it for every sound that uses it")
                             : "for Osc " + juce::String (osc + 1) + ", kept in Custom",
                titleArea.withTrimmedLeft (titleWidth + 16), juce::Justification::centredLeft);
    g.drawText ("Curves", countCaption, juce::Justification::centredRight);

    const auto through = juce::roundToInt (100.0f * (float) shown / (float) (count - 1));
    g.setColour (Look::text);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText ("Curve " + juce::String (shown + 1) + " of " + juce::String (count), curveLabelArea.withTrimmedBottom (16), juce::Justification::centred);
    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String (through) + "% through the table", curveLabelArea.withTrimmedTop (curveLabelArea.getHeight() - 16), juce::Justification::centred);

    // Every curve, small, in the order they come through the table. Click one to draw it.
    for (int c = 0; c < count; ++c)
    {
        const auto area = thumbnailArea (c);
        const auto isShown = c == shown;
        g.setColour (isShown ? colourOf (c).withAlpha (0.14f) : Look::panel);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (isShown ? colourOf (c) : Look::outline);
        g.drawRoundedRectangle (area, 6.0f, isShown ? 2.0f : 1.0f);
        g.setColour (colourOf (c).withAlpha (isShown ? 1.0f : 0.7f));
        g.strokePath (pathOf (curves[(size_t) c], area.reduced (6.0f, 8.0f)), juce::PathStrokeType (1.4f));
    }
}

juce::Rectangle<float> TableDrawer::thumbnailArea (int curve) const
{
    const auto width = juce::jmin (100.0f, ((float) stripArea.getWidth() - 8.0f * (float) (count - 1)) / (float) count);
    const auto total = width * (float) count + 8.0f * (float) (count - 1);
    const auto left = (float) stripArea.getCentreX() - total * 0.5f;
    return { left + (float) curve * (width + 8.0f), (float) stripArea.getY(), width, (float) stripArea.getHeight() };
}

void TableDrawer::mouseDown (const juce::MouseEvent& e)
{
    for (int c = 0; c < count; ++c)
        if (thumbnailArea (c).contains (e.position))
            show (c);
}

bool TableDrawer::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::leftKey)     { show (shown - 1); return true; }
    if (key == juce::KeyPress::rightKey)    { show (shown + 1); return true; }
    if (key == juce::KeyPress::escapeKey)   { cancel.triggerClick(); return true; }
    return false;
}

void TableDrawer::resized()
{
    auto area = getLocalBounds().reduced (20, 14);

    auto top = area.removeFromTop (32);
    done.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    cancel.setBounds (top.removeFromRight (90));
    titleArea = top;
    area.removeFromTop (12);

    // The curve's arrows and name in the middle, how many curves at the left, and flattening at the right.
    auto controls = area.removeFromTop (36);
    auto left = controls.removeFromLeft (200);
    countCaption = left.removeFromLeft (56);
    left.removeFromLeft (8);
    countSlider.setBounds (left.removeFromLeft (110).withSizeKeepingCentre (110, 28));
    clear.setBounds (controls.removeFromRight (130).withSizeKeepingCentre (130, 28));

    auto middle = controls.withSizeKeepingCentre (340, 36);
    previous.setBounds (middle.removeFromLeft (44).withSizeKeepingCentre (44, 30));
    next.setBounds (middle.removeFromRight (44).withSizeKeepingCentre (44, 30));
    curveLabelArea = middle;
    area.removeFromTop (10);

    stripArea = area.removeFromBottom (64);
    area.removeFromBottom (12);
    canvas->setBounds (area);
}
