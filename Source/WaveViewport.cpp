#include "WaveViewport.h"

namespace Look
{
juce::Colour oscColour (int osc, float position, float brightness)
{
    // Oscillator 1 runs cyan, through violet, to pink; oscillator 2 from ember, through gold, to green.
    const auto hue = osc == 0 ? 0.52f + 0.40f * position : 0.02f + 0.36f * position;
    return juce::Colour::fromHSV (hue - std::floor (hue), 0.72f, juce::jlimit (0.0f, 1.0f, 0.95f * brightness), 1.0f);
}

namespace
{
    juce::Path framePath (const float* values, const Projection& projection, float depth, int stride)
    {
        juce::Path path;
        const auto points = Wavetables::displayPoints;

        for (int i = 0; i <= points; i += stride)
        {
            const auto point = projection.at ((float) i / points, values[i % points], depth);
            if (i == 0)
                path.startNewSubPath (point);
            else
                path.lineTo (point);
        }

        return path;
    }
}

void Trail::update (int osc, int newShape, float position, int jumps, float oscLevel, float secondsElapsed)
{
    constexpr float fadeSeconds = 0.6f;   // the time it takes a ripple to fade to about a third, whatever the wavefront does
    constexpr float jumpSeconds = 0.5f;   // a jump leaves the wake of a sweep this long from where it was to where it is
    const auto last = Wavetables::numFrames - 1;

    // A new table starts with no trail behind its wavefront.
    if (newShape != shape)
    {
        strength.fill (0.0f);
        shape = newShape;
        lastPosition = position;
    }

    const auto fade = std::exp (-secondsElapsed / fadeSeconds);
    for (auto& s : strength)
        s *= fade;

    if (lastPosition < 0.0f)
        lastPosition = position;

    // Every frame the wavefront crossed since last time lights up, in the colour the wavefront has now, as bright as
    // the oscillator is loud: crossed while it's silent, it stays unseen. A jump (a note starting an LFO or envelope
    // over, a saw wrapping round, a square or S&H stepping) leaves the wake a sweep would have, had the wavefront moved
    // smoothly from where it was to where it is over the last half second: brightest at the new position, fading back
    // towards the old, each frame in the colour the wavefront would have had there.
    const auto jumped = jumps != lastJumps;
    lastJumps = jumps;

    const auto from = juce::jmin (lastPosition, position) * last;
    const auto to = juce::jmax (lastPosition, position) * last;

    if (to > from && jumped)
    {
        const auto distance = std::abs (position - lastPosition) * last;

        for (int f = (int) std::ceil (from); f <= (int) std::floor (to); ++f)
        {
            const auto along = std::abs ((float) f - lastPosition * last) / distance;   // 0 at the old position, 1 at the new
            const auto wake = std::exp (-jumpSeconds * (1.0f - along) / fadeSeconds);

            if (wake >= strength[(size_t) f])
            {
                strength[(size_t) f] = wake;
                colour[(size_t) f] = oscColour (osc, (float) f / (float) last);
                level[(size_t) f] = juce::jlimit (0.0f, 1.0f, oscLevel);
            }
        }
    }
    else if (to > from)
    {
        const auto colourNow = oscColour (osc, position);

        for (int f = (int) std::ceil (from); f <= (int) std::floor (to); ++f)
        {
            strength[(size_t) f] = 1.0f;
            colour[(size_t) f] = colourNow;
            level[(size_t) f] = juce::jlimit (0.0f, 1.0f, oscLevel);
        }
    }

    lastPosition = position;
}

void drawTable (juce::Graphics& g, const Wavetables::Frames& table, const Projection& projection,
                int osc, float position, float glow, float lineScale, int stride, const Trail* trail, float opacity)
{
    opacity = juce::jlimit (0.0f, 1.0f, opacity);
    if (opacity <= 0.0f)
        return;

    const auto last = table.count - 1;
    const auto span = (float) last;
    const auto current = position * span;
    const juce::PathStrokeType thin (1.3f * lineScale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // From the back of the table to the front, so nearer frames are drawn over farther ones.
    for (int f = last; f >= 0; --f)
    {
        // With a trail, only the frames the wavefront has passed show, in the colour it had then, fading away.
        if (trail != nullptr)
        {
            const auto strength = trail->strength[(size_t) f];

            if (strength > 0.01f)
            {
                // A ripple shows as the oscillator was as it was crossed, or as it is now, whichever's quieter: one
                // crossed in silence stays unseen. It's dimmed less steeply than the wavefront, as the square root of
                // that level, since a thin line fades from sight long before the glowing wavefront does: whenever the
                // wavefront shows, so do the ripples behind it.
                const auto heard = std::sqrt (juce::jmin (opacity, trail->level[(size_t) f]));
                g.setColour (trail->colour[(size_t) f].withAlpha (0.75f * strength * heard));
                g.strokePath (framePath (table.frame (f), projection, (float) f / span, stride), thin);
            }

            continue;
        }

        // Without one, the whole table shows, as about 32 of its frames, so the picture stays open. Each frame's colour
        // leans a little along the table, and frames near the position are brighter.
        const auto shownEvery = juce::jmax (1, table.count / 32);
        if (f % shownEvery != 0)
            continue;

        const auto distance = std::abs ((float) f - current) / (float) shownEvery;
        const auto nearness = std::exp (-distance / 5.0f);
        const auto colour = oscColour (osc, juce::jlimit (0.0f, 1.0f, position + ((float) f / span - position) * 0.25f),
                                       0.55f + 0.45f * nearness);

        g.setColour (colour.withAlpha ((0.20f + 0.45f * nearness) * opacity));
        g.strokePath (framePath (table.frame (f), projection, (float) f / span, stride), thin);
    }

    // The frame being played, between the two either side of the position, in a glow.
    const auto below = juce::jmin ((int) current, last - 1);
    const auto mix = current - (float) below;
    const auto* a = table.frame (below);
    const auto* b = table.frame (below + 1);
    std::array<float, Wavetables::displayPoints> values;

    for (int i = 0; i < Wavetables::displayPoints; ++i)
        values[(size_t) i] = a[i] + mix * (b[i] - a[i]);

    const auto path = framePath (values.data(), projection, position, 1);
    const auto colour = oscColour (osc, position);

    constexpr std::pair<float, float> layers[] { { 14.0f, 0.06f }, { 8.0f, 0.12f }, { 4.5f, 0.30f } };

    for (auto [width, alpha] : layers)
    {
        g.setColour (colour.withAlpha (juce::jmin (1.0f, alpha * (1.0f + 1.5f * glow)) * opacity));
        g.strokePath (path, juce::PathStrokeType (width * lineScale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (colour.brighter (0.6f).withAlpha (opacity));
    g.strokePath (path, juce::PathStrokeType (2.2f * lineScale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}

WaveViewport::WaveViewport (WavefrontsProcessor& p)
    : processor (p),
      shape1 (p.parameters.getParameter (ParamIDs::shape1)),
      shape2 (p.parameters.getParameter (ParamIDs::shape2)),
      position1 (p.parameters.getParameter (ParamIDs::position1)),
      position2 (p.parameters.getParameter (ParamIDs::position2)),
      shown1 (&Wavetables::get ((int) shape1->convertFrom0to1 (shape1->getValue()))),
      shown2 (&Wavetables::get ((int) shape2->convertFrom0to1 (shape2->getValue())))
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    startTimerHz (60);
}

void WaveViewport::timerCallback()
{
    // The glow swells with the sound and fades after it.
    glow = juce::jmax (juce::jmin (1.0f, processor.getOutputLevel() * 3.0f), glow * 0.9f);

    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto elapsed = lastTick > 0.0 ? (float) juce::jmin (0.25, now - lastTick) : 0.0f;
    lastTick = now;

    // Where each wavefront is playing: where the pointer put it, moved by any LFO or envelope on it.
    trail1.update (0, (int) shape1->convertFrom0to1 (shape1->getValue()), processor.getPlayedPosition (0),
                   processor.modulation.getJumps (Modulation::position1), processor.getMovedPosition (Modulation::level1), elapsed);
    trail2.update (1, (int) shape2->convertFrom0to1 (shape2->getValue()), processor.getPlayedPosition (1),
                   processor.modulation.getJumps (Modulation::position2), processor.getMovedPosition (Modulation::level2), elapsed);

    if (isShowing())
        repaint();
}

WaveViewport::Layout WaveViewport::layout() const
{
    const auto bounds = getLocalBounds().toFloat();
    const auto w = bounds.getWidth(), h = bounds.getHeight();

    // Each wave's peaks reach a little past 1 where its band limit rings, so each margin allows for that.
    const auto height1 = h * 0.07f, height2 = w * 0.045f;
    const auto margin1 = height1 * 1.12f + 2.0f, margin2 = height2 * 1.12f + 2.0f;

    Layout result;
    result.bottom = h - margin1;
    result.top = margin1;
    result.left = margin2;
    result.right = w - margin2;

    // Oscillator 1 lies along the screen. Its frames step up the pad, leaning a little to the right as they go back.
    result.lying = { { w * 0.04f, result.bottom }, { w * 0.84f, 0.0f }, { 0.0f, -height1 },
                     { w * 0.08f, result.top - result.bottom } };

    // Oscillator 2 stands up, rising from near the bottom. Its frames step across the pad, leaning a little upwards.
    result.standing = { { result.left, h * 0.92f }, { 0.0f, -h * 0.80f }, { height2, 0.0f },
                        { result.right - result.left, -h * 0.08f } };

    return result;
}

void WaveViewport::moveTo (juce::Point<float> point)
{
    // The pointer moves each wavefront as the Modulation screen's Pointer has it: as it starts, at 50%, each follows
    // the pointer, so it can be taken right to the pad's edges.
    pointer = point;
    const auto l = layout();
    const auto up = juce::jlimit (0.0f, 1.0f, (l.bottom - point.y) / (l.bottom - l.top));
    const auto across = juce::jlimit (0.0f, 1.0f, (point.x - l.left) / (l.right - l.left));
    auto& modulation = processor.modulation;
    modulation.setPointer (up, across);

    if (const auto pointer1 = modulation.getPointerAssignment (0); pointer1.on)
        processor.setParameterValue (ParamIDs::position1, pointer1.positionAt (up));
    if (const auto pointer2 = modulation.getPointerAssignment (1); pointer2.on)
        processor.setParameterValue (ParamIDs::position2, pointer2.positionAt (across));
}

void WaveViewport::mouseMove (const juce::MouseEvent& e)   { moveTo (e.position); }
// Holding the mouse button down lets the pointer move without moving the wavefronts; they follow it again once it's let
// go and the pointer moves.
void WaveViewport::mouseDrag (const juce::MouseEvent&)     {}
void WaveViewport::mouseExit (const juce::MouseEvent&)     { pointer.reset(); }

void WaveViewport::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto w = bounds.getWidth(), h = bounds.getHeight();
    const auto p1 = processor.getPlayedPosition (0);
    const auto p2 = processor.getPlayedPosition (1);

    g.setGradientFill (juce::ColourGradient (Look::background.brighter (0.06f), w * 0.5f, h * 0.45f,
                                             Look::background.darker (0.4f), 0.0f, 0.0f, true));
    g.fillAll();

    // Each wavefront, and the line marking its position, is as bright as its oscillator is loud: unseen at level 0,
    // full at full level. A level an LFO or envelope moves brightens and dims with it.
    const auto level1 = juce::jlimit (0.0f, 1.0f, processor.getMovedPosition (Modulation::level1));
    const auto level2 = juce::jlimit (0.0f, 1.0f, processor.getMovedPosition (Modulation::level2));

    const auto l = layout();
    drawPositionGuides (g, l, p1, p2, level1, level2);

    // A newly chosen table shows once it has been made; until then, the one before it stays.
    if (auto* table = Wavetables::tryGet ((int) shape1->convertFrom0to1 (shape1->getValue())))
        shown1 = table;
    if (auto* table = Wavetables::tryGet ((int) shape2->convertFrom0to1 (shape2->getValue())))
        shown2 = table;

    const auto table1 = shown1->frames();
    const auto table2 = shown2->frames();
    const auto scale = juce::jlimit (0.8f, 1.6f, std::min (w, h) / 520.0f);

    Look::drawTable (g, table2, l.standing, 1, p2, glow, scale, 2, &trail2, level2);
    Look::drawTable (g, table1, l.lying, 0, p1, glow, scale, 2, &trail1, level1);

    drawLabels (g, p1, p2);
}

void WaveViewport::drawPositionGuides (juce::Graphics& g, const Layout& l, float p1, float p2, float level1, float level2)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto w = bounds.getWidth(), h = bounds.getHeight();
    const auto y = juce::jmap (p1, l.bottom, l.top);
    const auto x = juce::jmap (p2, l.left, l.right);

    // Faint lines across the pad where the two positions are, and a bright tick at each edge.
    // Each fades with its oscillator's level, as its wavefront does.
    g.setColour (Look::oscColour (0, p1).withAlpha (0.10f * level1));
    g.drawHorizontalLine ((int) y, 0.0f, w);
    g.setColour (Look::oscColour (1, p2).withAlpha (0.10f * level2));
    g.drawVerticalLine ((int) x, 0.0f, h);

    g.setColour (Look::oscColour (0, p1).withAlpha (level1));
    g.fillRoundedRectangle (0.0f, y - 14.0f, 4.0f, 28.0f, 2.0f);
    g.setColour (Look::oscColour (1, p2).withAlpha (level2));
    g.fillRoundedRectangle (x - 14.0f, h - 4.0f, 28.0f, 4.0f, 2.0f);
}

void WaveViewport::drawLabels (juce::Graphics& g, float p1, float p2)
{
    auto area = getLocalBounds().reduced (18, 14);
    const auto line = [&] (int osc, juce::RangedAudioParameter* shape, float position)
    {
        const auto assignment = processor.modulation.getAssignment (osc == 0 ? Modulation::position1 : Modulation::position2);
        const auto movedBy = assignment.isActive() ? "   moved by " + assignment.getShortName() : juce::String();
        auto row = area.removeFromTop (22);
        g.setColour (Look::oscColour (osc, position));
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText ("OSC " + juce::String (osc + 1), row.removeFromLeft (52), juce::Justification::centredLeft);
        g.setColour (Look::text);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (shape->getCurrentValueAsText() + "   " + juce::String (juce::roundToInt (position * 100.0f)) + "%" + movedBy,
                    row, juce::Justification::centredLeft);
    };

    line (0, shape1, p1);
    line (1, shape2, p2);

    // What moving across the pad does, as the Pointer's set on the Modulation screen.
    const auto on1 = processor.modulation.getPointerAssignment (0).on;
    const auto on2 = processor.modulation.getPointerAssignment (1).on;
    const auto hint = on1 && on2 ? juce::String (juce::CharPointer_UTF8 ("Move across the pad  \xe2\x80\x94  up/down: Osc 1    left/right: Osc 2"))
                    : on1        ? juce::String (juce::CharPointer_UTF8 ("Move up and down the pad  \xe2\x80\x94  Osc 1"))
                    : on2        ? juce::String (juce::CharPointer_UTF8 ("Move across the pad  \xe2\x80\x94  Osc 2"))
                                 : juce::String ("The pointer moves neither wavefront: see Pointer on the Modulation screen");
    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (hint, getLocalBounds().reduced (18, 14), juce::Justification::topRight);
}
