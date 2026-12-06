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
float PointLines::valueAt (const Wavetables::Curve& curve, float x)
{
    const auto wrapped = x - std::floor (x / (float) points) * (float) points;
    const auto i = juce::jmin ((int) wrapped, points - 1);
    const auto between = wrapped - (float) i;
    return curve[(size_t) i] + between * (curve[(size_t) ((i + 1) % points)] - curve[(size_t) i]);
}

namespace
{
    /** Sets every point of a curve between two places along it, joined by a straight line. The far end is point 0. */
    void setLine (Wavetables::Curve& curve, juce::Point<float> from, juce::Point<float> to)
    {
        const auto set = [&] (int x, float value)
        {
            if (x >= 0 && x <= points)
                curve[(size_t) (x % points)] = juce::jlimit (-1.0f, 1.0f, value);
        };

        if (std::abs (to.x - from.x) < 1.0e-4f)
        {
            set (juce::roundToInt (to.x), to.y);
            return;
        }

        const auto left = from.x < to.x ? from : to, right = from.x < to.x ? to : from;

        for (auto x = (int) std::ceil (left.x); (float) x <= right.x; ++x)
            set (x, left.y + (right.y - left.y) * ((float) x - left.x) / (right.x - left.x));

        // Ends falling between points still mark the nearest one.
        set (juce::roundToInt (to.x), to.y);
    }

    /** A point along a centripetal Catmull-Rom curve from p1 (at t = 0) to p2 (at t = 1), which passes through each
        point without looping or overshooting much, however unevenly they're spaced. */
    juce::Point<float> catmullRom (juce::Point<float> p0, juce::Point<float> p1, juce::Point<float> p2, juce::Point<float> p3,
                                   float share, float valueScale)
    {
        const auto gap = [valueScale] (juce::Point<float> a, juce::Point<float> b)
        {
            const auto d = b - a;
            return juce::jmax (1.0e-3f, std::sqrt (std::hypot (d.x, d.y * valueScale)));
        };

        const auto t0 = 0.0f, t1 = t0 + gap (p0, p1), t2 = t1 + gap (p1, p2), t3 = t2 + gap (p2, p3);
        const auto t = t1 + share * (t2 - t1);
        const auto mix = [] (juce::Point<float> a, juce::Point<float> b, float ta, float tb, float tt)
        {
            return a * ((tb - tt) / (tb - ta)) + b * ((tt - ta) / (tb - ta));
        };

        const auto a1 = mix (p0, p1, t0, t1, t), a2 = mix (p1, p2, t1, t2, t), a3 = mix (p2, p3, t2, t3, t);
        const auto b1 = mix (a1, a2, t0, t2, t), b2 = mix (a2, a3, t1, t3, t);
        return mix (b1, b2, t1, t2, t);
    }
}

void PointLines::draw (Wavetables::Curve& curve, const Wavetables::Curve& before, const std::vector<juce::Point<float>>& placed,
                       bool curved, bool begunOnCurve, float valueScale)
{
    curve = before;

    if (placed.size() < 2)
        return;

    if (! curved)
    {
        for (size_t i = 1; i < placed.size(); ++i)
            setLine (curve, placed[i - 1], placed[i]);
        return;
    }

    // A curve needs a point before the first and after the last to know which way to head: begun on the curve, one
    // a little way back along it; otherwise, and at the end, carrying straight on.
    const auto count = placed.size();
    const auto first = placed.front(), last = placed.back();
    const auto beforeFirst = begunOnCurve ? juce::Point<float> (first.x - 4.0f, valueAt (before, first.x - 4.0f))
                                          : first * 2.0f - placed[1];
    const auto afterLast = last * 2.0f - placed[count - 2];

    for (size_t i = 0; i + 1 < count; ++i)
    {
        const auto p0 = i == 0 ? beforeFirst : placed[i - 1];
        const auto p3 = i + 2 < count ? placed[i + 2] : afterLast;
        const auto steps = juce::jmax (16, (int) std::abs (placed[i + 1].x - placed[i].x) * 4);
        auto previous = placed[i];

        for (int s = 1; s <= steps; ++s)
        {
            const auto next = catmullRom (p0, placed[i], placed[i + 1], p3, (float) s / (float) steps, valueScale);
            setLine (curve, previous, { juce::jlimit (0.0f, (float) points, next.x), next.y });
            previous = { juce::jlimit (0.0f, (float) points, next.x), next.y };
        }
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

        if (drawer.pointsMode)
            paintPoints (g, frame, colour);

        g.setColour (Look::dimText);
        g.setFont (juce::FontOptions (12.0f));
        const auto hint = ! drawer.pointsMode ? "Drag to draw. The two ends are one point, so the wave joins up as it cycles."
                        : placed.empty()      ? "Click to place a point: the line runs to it from the left edge, or click on the curve to start from there."
                                              : "Click to place the next point. Double-click, or press Return or Escape, to finish the line.";
        g.drawText (hint, getLocalBounds().removeFromBottom (24).reduced (16, 0), juce::Justification::centredLeft);
    }

    /** Finishes the line of points being placed: the next click starts a new one. */
    void endLine()
    {
        placed.clear();
        repaint();
    }

    bool isPlacingLine() const noexcept     { return ! placed.empty(); }

    LineState getLine() const               { return { placed, before, begunOnCurve }; }

    void setLine (const LineState& line)
    {
        placed = line.placed;
        before = line.before;
        begunOnCurve = line.begunOnCurve;
        repaint();
    }

    /** Draws the line of points again, as Straight or Curved is chosen. */
    void redrawLine()
    {
        if (! placed.empty())
            PointLines::draw (drawer.curves[(size_t) drawer.shown], before, placed, drawer.curvedLines, begunOnCurve, valueScale());
        drawer.repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        hover = e.position;
        if (drawer.pointsMode)
            repaint();
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hover.reset();
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (drawer.pointsMode)
        {
            placePoint (e);
            return;
        }

        drawer.remember();
        last = pointAt (e.position);
        set (last.first, last.second);
        drawer.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drawer.pointsMode)
            return;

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
    static constexpr float snapDistance = 10.0f;    // pixels from the curve that count as clicking on it

    /** In Points mode: the first click starts a line, from the curve where it's clicked if it's on it, otherwise from
        the curve's left end; each click after it carries the line on to it. */
    void placePoint (const juce::MouseEvent& e)
    {
        // The second click of a double-click finishes the line, the first having placed its last point.
        if (e.getNumberOfClicks() > 1)
        {
            endLine();
            return;
        }

        drawer.remember();
        const auto point = pointAlong (e.position);
        auto& curve = drawer.curves[(size_t) drawer.shown];

        if (placed.empty())
        {
            before = curve;
            begunOnCurve = isOnCurve (e.position);

            if (begunOnCurve)
                placed = { { point.x, PointLines::valueAt (before, point.x) } };
            else
                placed = { { 0.0f, before[0] }, point };
        }
        else
        {
            placed.push_back (point);
        }

        redrawLine();
    }

    bool isOnCurve (juce::Point<float> position) const
    {
        const auto frame = drawArea();
        const auto along = pointAlong (position).x;
        const auto y = frame.getCentreY() - PointLines::valueAt (drawer.curves[(size_t) drawer.shown], along) * frame.getHeight() * 0.5f;
        return std::abs (y - position.y) <= snapDistance;
    }

    juce::Point<float> toScreen (juce::Point<float> point, juce::Rectangle<float> frame) const
    {
        return { frame.getX() + frame.getWidth() * point.x / (float) points, frame.getCentreY() - point.y * frame.getHeight() * 0.5f };
    }

    /** How tall a step in value is on screen, against a step along. */
    float valueScale() const
    {
        const auto frame = drawArea();
        return (frame.getHeight() * 0.5f) / (frame.getWidth() / (float) points);
    }

    void paintPoints (juce::Graphics& g, juce::Rectangle<float> frame, juce::Colour colour)
    {
        // Where the next click would go: on to it from the last point, or a ring where it'd start on the curve.
        if (hover.has_value() && frame.expanded (4.0f).contains (*hover))
        {
            const auto at = toScreen (pointAlong (*hover), frame);

            if (! placed.empty())
            {
                juce::Path guide;
                guide.startNewSubPath (toScreen (placed.back(), frame));
                guide.lineTo (at);
                const float dashes[] = { 4.0f, 4.0f };
                juce::PathStrokeType (1.2f).createDashedStroke (guide, guide, dashes, 2);
                g.setColour (Look::text.withAlpha (0.5f));
                g.fillPath (guide);
            }
            else if (isOnCurve (*hover))
            {
                const auto onCurve = toScreen ({ pointAlong (*hover).x, PointLines::valueAt (drawer.curves[(size_t) drawer.shown], pointAlong (*hover).x) }, frame);
                g.setColour (Look::text);
                g.drawEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (onCurve), 1.5f);
            }
        }

        for (const auto& point : placed)
        {
            const auto at = toScreen (point, frame);
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (at));
            g.setColour (Look::background);
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (at));
        }
    }

    /** The place along (0 to points) and value under the pointer, in between points too. */
    juce::Point<float> pointAlong (juce::Point<float> position) const
    {
        const auto frame = drawArea();
        const auto along = juce::jlimit (0.0f, 1.0f, (position.x - frame.getX()) / frame.getWidth());
        const auto value = juce::jlimit (-1.0f, 1.0f, (frame.getCentreY() - position.y) / (frame.getHeight() * 0.5f));
        return { along * (float) points, value };
    }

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

    // The line of points being placed, the curve as it was before it, and whether it was begun on the curve.
    std::vector<juce::Point<float>> placed;
    Wavetables::Curve before {};
    bool begunOnCurve = false;
    std::optional<juce::Point<float>> hover;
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

    // How to draw: Freeform or Points, and for Points, Straight or Curved lines between them.
    const auto setUpChoice = [this] (juce::TextButton& button, int group, juce::Button::ConnectedEdgeFlags edges)
    {
        button.setRadioGroupId (group);
        button.setClickingTogglesState (true);
        button.setWantsKeyboardFocus (false);
        button.setConnectedEdges (edges);
        button.setColour (juce::TextButton::buttonColourId, Look::panel);
        button.setColour (juce::TextButton::textColourOffId, Look::dimText);
        button.setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.5f));
        addAndMakeVisible (button);
    };

    setUpChoice (freeform, 1, juce::Button::ConnectedOnRight);
    setUpChoice (pointsButton, 1, juce::Button::ConnectedOnLeft);
    setUpChoice (straight, 2, juce::Button::ConnectedOnRight);
    setUpChoice (curvedButton, 2, juce::Button::ConnectedOnLeft);
    freeform.setToggleState (true, juce::dontSendNotification);
    straight.setToggleState (true, juce::dontSendNotification);
    straight.setVisible (false);
    curvedButton.setVisible (false);

    freeform.onClick = pointsButton.onClick = [this] { setPointsMode (pointsButton.getToggleState()); };
    straight.onClick = curvedButton.onClick = [this]
    {
        if (canvas->isPlacingLine())
            remember();

        curvedLines = curvedButton.getToggleState();
        canvas->redrawLine();
    };

    previous.onClick = [this] { show (shown - 1); };
    next.onClick = [this] { show (shown + 1); };
    clear.onClick = [this] { remember(); canvas->endLine(); curves[(size_t) shown].fill (0.0f); repaint(); };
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
    countSlider.onValueChange = [this]
    {
        // A copy nothing's been drawn on yet takes the new number of curves afresh from the table it copies.
        const auto fresh = untouchedCopy;
        remember();
        untouchedCopy = fresh;

        if (fresh && copiedFrom >= 0)
        {
            const auto copied = Wavetables::curvesFrom (copiedFrom, (int) countSlider.getValue());
            std::copy (copied.begin(), copied.end(), curves.begin());
        }

        setCount ((int) countSlider.getValue());
    };
    addAndMakeVisible (countSlider);
}

TableDrawer::~TableDrawer() = default;

void TableDrawer::start (int oscIndex)
{
    osc = oscIndex;
    editing = -1;
    copiedFrom = -1;
    untouchedCopy = false;
    undoSteps.clear();
    redoSteps.clear();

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

void TableDrawer::copy (int oscIndex, int table)
{
    start (oscIndex);
    const auto copied = Wavetables::curvesFrom (table);

    if (copied.size() < (size_t) Wavetables::fewestCurves)
        return;

    copiedFrom = table;
    untouchedCopy = true;
    std::copy (copied.begin(), copied.begin() + (std::ptrdiff_t) juce::jmin (copied.size(), curves.size()), curves.begin());
    count = (int) juce::jmin (copied.size(), curves.size());
    countSlider.setValue (count, juce::dontSendNotification);
    show (0);
}

void TableDrawer::setPointsMode (bool shouldPlacePoints)
{
    pointsMode = shouldPlacePoints;
    canvas->endLine();
    straight.setVisible (pointsMode);
    curvedButton.setVisible (pointsMode);
    lineCaptionShown = pointsMode;
    repaint();
}

void TableDrawer::show (int curve)
{
    canvas->endLine();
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
    const auto title = editing >= 0    ? "Edit " + Wavetables::nameOf (editing)
                     : copiedFrom >= 0 ? "Copy of " + Wavetables::nameOf (copiedFrom)
                                       : juce::String ("Draw a wavetable");
    g.drawText (title, titleArea, juce::Justification::centredLeft);

    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    const auto titleWidth = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)), title);
    g.drawText (editing >= 0 ? juce::String ("Done changes it for every sound that uses it")
                             : "for Osc " + juce::String (osc + 1) + ", kept in Custom",
                titleArea.withTrimmedLeft (titleWidth + 16), juce::Justification::centredLeft);
    g.drawText ("Curves", countCaption, juce::Justification::centredRight);
    g.drawText ("Draw", modeCaption, juce::Justification::centredRight);

    if (lineCaptionShown)
        g.drawText ("Lines", lineCaption, juce::Justification::centredRight);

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
    // Closer together the more curves there are, so 32 still fit across.
    const auto gap = count > 12 ? 3.0f : 8.0f;
    const auto width = juce::jmin (100.0f, ((float) stripArea.getWidth() - gap * (float) (count - 1)) / (float) count);
    const auto total = width * (float) count + gap * (float) (count - 1);
    const auto left = (float) stripArea.getCentreX() - total * 0.5f;
    return { left + (float) curve * (width + gap), (float) stripArea.getY(), width, (float) stripArea.getHeight() };
}

void TableDrawer::mouseDown (const juce::MouseEvent& e)
{
    for (int c = 0; c < count; ++c)
        if (thumbnailArea (c).contains (e.position))
            show (c);
}

TableDrawer::Snapshot TableDrawer::snapshot() const
{
    return { curves, count, shown, canvas->getLine() };
}

void TableDrawer::remember()
{
    untouchedCopy = false;
    undoSteps.push_back (snapshot());
    redoSteps.clear();

    // Plenty to go back through, without keeping every step of a long session.
    constexpr size_t mostSteps = 500;
    if (undoSteps.size() > mostSteps)
        undoSteps.erase (undoSteps.begin());
}

void TableDrawer::restore (const Snapshot& state)
{
    curves = state.curves;
    count = state.count;
    countSlider.setValue (count, juce::dontSendNotification);
    show (state.shown);
    canvas->setLine (state.line);
    repaint();
}

void TableDrawer::undo()
{
    if (undoSteps.empty())
        return;

    redoSteps.push_back (snapshot());
    const auto state = undoSteps.back();
    undoSteps.pop_back();
    restore (state);
}

void TableDrawer::redo()
{
    if (redoSteps.empty())
        return;

    undoSteps.push_back (snapshot());
    const auto state = redoSteps.back();
    redoSteps.pop_back();
    restore (state);
}

bool TableDrawer::keyPressed (const juce::KeyPress& key)
{
    // Cmd-Z undoes and Shift-Cmd-Z redoes (the Z may come as a capital with Shift held).
    if (key.getModifiers().isCommandDown() && juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode()) == 'Z')
    {
        if (key.getModifiers().isShiftDown())
            redo();
        else
            undo();

        return true;
    }

    if (key == juce::KeyPress::leftKey)     { show (shown - 1); return true; }
    if (key == juce::KeyPress::rightKey)    { show (shown + 1); return true; }
    if ((key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey) && canvas->isPlacingLine())
    {
        canvas->endLine();
        return true;
    }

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
    auto left = controls.removeFromLeft (360);
    countCaption = left.removeFromLeft (46);
    left.removeFromLeft (8);
    countSlider.setBounds (left.removeFromLeft (100).withSizeKeepingCentre (100, 28));
    modeCaption = left.removeFromLeft (46);
    left.removeFromLeft (8);
    freeform.setBounds (left.removeFromLeft (76).withSizeKeepingCentre (76, 28));
    pointsButton.setBounds (left.removeFromLeft (76).withSizeKeepingCentre (76, 28));

    auto right = controls.removeFromRight (360);
    clear.setBounds (right.removeFromRight (120).withSizeKeepingCentre (120, 28));
    right.removeFromRight (16);
    curvedButton.setBounds (right.removeFromRight (76).withSizeKeepingCentre (76, 28));
    straight.setBounds (right.removeFromRight (76).withSizeKeepingCentre (76, 28));
    lineCaption = right.removeFromRight (54).withTrimmedRight (8);

    auto middle = controls.withSizeKeepingCentre (290, 36);
    previous.setBounds (middle.removeFromLeft (44).withSizeKeepingCentre (44, 30));
    next.setBounds (middle.removeFromRight (44).withSizeKeepingCentre (44, 30));
    curveLabelArea = middle;
    area.removeFromTop (10);

    stripArea = area.removeFromBottom (64);
    area.removeFromBottom (12);
    canvas->setBounds (area);
}
