#include "WaveViewport.h"

namespace Look
{
juce::Colour oscColour (int osc, float position, float brightness)
{
    // Each runs most of the way round the colour wheel through its table. Oscillator 1 runs from cyan, through violet,
    // pink and orange, to yellow-green; oscillator 2 from ember, through gold, green and cyan, to violet. Oscillators
    // 3 and 4, softer, start at the other end of their tables, so their spans run backwards, to start (at position 1)
    // well apart from 1 and 2: oscillator 3 lime at the top, through green, aqua and blue, to violet at the bottom,
    // and oscillator 4 blue at the top, through violet, rose and orange, to yellow-green at the bottom.
    struct Span { float from, across, saturation; };
    static constexpr std::array<Span, Modulation::numOscillators> spans { { { 0.52f, 0.80f, 0.72f }, { 0.02f, 0.72f, 0.72f },
                                                                             { 0.74f, -0.52f, 0.55f }, { 1.32f, -0.72f, 0.50f } } };
    const auto& span = spans[(size_t) juce::jlimit (0, Modulation::numOscillators - 1, osc)];
    const auto hue = span.from + span.across * position;
    return juce::Colour::fromHSV (hue - std::floor (hue), span.saturation, juce::jlimit (0.0f, 1.0f, 0.95f * brightness), 1.0f);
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
        // With a trail, only the frames the wavefront has passed show, in the colour it had then, fading away: one
        // for every 128th of the table, however many frames it has, so the ripples stay as far apart.
        if (trail != nullptr)
        {
            if (f % juce::jmax (1, table.count / 128) != 0)
                continue;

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
    : processor (p)
{
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        shapes[(size_t) osc] = p.parameters.getParameter (ParamIDs::shape (osc));
        ons[(size_t) osc] = p.parameters.getRawParameterValue (ParamIDs::oscOn (osc));
        shown[(size_t) osc] = &Wavetables::get (shapeOf (osc));
    }

    setOpaque (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    startTimerHz (60);
}

int WaveViewport::shapeOf (int osc) const
{
    const auto* shape = shapes[(size_t) osc];
    return (int) shape->convertFrom0to1 (shape->getValue());
}

float WaveViewport::opacityOf (int osc) const
{
    // As bright as the oscillator is loud: unseen at level 0, or switched off, full at full level. A level an LFO or
    // envelope moves brightens and dims with it.
    if (ons[(size_t) osc]->load() < 0.5f)
        return 0.0f;

    return juce::jlimit (0.0f, 1.0f, processor.getMovedPosition (Modulation::levelTarget (osc)));
}

void WaveViewport::timerCallback()
{
    // The glow swells with the sound and fades after it.
    glow = juce::jmax (juce::jmin (1.0f, processor.getOutputLevel() * 3.0f), glow * 0.9f);

    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto elapsed = lastTick > 0.0 ? (float) juce::jmin (0.25, now - lastTick) : 0.0f;
    lastTick = now;

    // Where each wavefront is playing: where the pointer put it, moved by any LFO or envelope on it.
    for (int osc = 0; osc < numOscillators; ++osc)
        trails[(size_t) osc].update (osc, shapeOf (osc), processor.getPlayedPosition (osc),
                                     processor.modulation.getJumps (Modulation::positionTarget (osc)), opacityOf (osc), elapsed);

    if (isShowing())
        repaint();
}

WaveViewport::Layout WaveViewport::layout() const
{
    return layoutFor (getLocalBounds().toFloat());
}

WaveViewport::Layout WaveViewport::layoutFor (juce::Rectangle<float> bounds)
{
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
    // Oscillator 3 lies along it too, leaning the other way, so the two stay apart.
    result.projections[0] = { { w * 0.04f, result.bottom }, { w * 0.84f, 0.0f }, { 0.0f, -height1 },
                              { w * 0.08f, result.top - result.bottom } };
    result.projections[2] = { { w * 0.12f, result.bottom }, { w * 0.84f, 0.0f }, { 0.0f, -height1 },
                              { -w * 0.08f, result.top - result.bottom } };

    // Oscillator 2 stands up, rising from near the bottom. Its frames step across the pad, leaning a little upwards.
    // Oscillator 4 stands up too, leaning a little downwards.
    result.projections[1] = { { result.left, h * 0.92f }, { 0.0f, -h * 0.80f }, { height2, 0.0f },
                              { result.right - result.left, -h * 0.08f } };
    result.projections[3] = { { result.left, h * 0.84f }, { 0.0f, -h * 0.80f }, { height2, 0.0f },
                              { result.right - result.left, h * 0.08f } };

    return result;
}

void WaveViewport::moveTo (juce::Point<float> point)
{
    // The pointer moves each wavefront as its position's editor has it: as it starts, at 50%, each follows
    // the pointer, so it can be taken right to the pad's edges. Oscillators 1 and 3 follow it up and down, 2 and 4
    // left and right; 3 and 4 start inverted, so they move opposite 1 and 2.
    pointer = point;
    const auto l = layout();
    const auto up = juce::jlimit (0.0f, 1.0f, (l.bottom - point.y) / (l.bottom - l.top));
    const auto across = juce::jlimit (0.0f, 1.0f, (point.x - l.left) / (l.right - l.left));
    auto& modulation = processor.modulation;
    modulation.setPointer (up, across);

    for (int osc = 0; osc < numOscillators; ++osc)
        if (const auto assignment = modulation.getPointerAssignment (osc); assignment.on)
            processor.setParameterValue (ParamIDs::position (osc),
                                         assignment.positionAt (Modulation::movesUpAndDown (osc) ? up : across));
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

    std::array<float, numOscillators> positions {}, opacities {};
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        positions[(size_t) osc] = processor.getPlayedPosition (osc);
        opacities[(size_t) osc] = opacityOf (osc);
    }

    g.setGradientFill (juce::ColourGradient (Look::background.brighter (0.06f), w * 0.5f, h * 0.45f,
                                             Look::background.darker (0.4f), 0.0f, 0.0f, true));
    g.fillAll();

    const auto l = layout();
    drawPositionGuides (g, l, positions, opacities);

    // A newly chosen table shows once it has been made; until then, the one before it stays.
    for (int osc = 0; osc < numOscillators; ++osc)
        if (auto* table = Wavetables::tryGet (shapeOf (osc)))
            shown[(size_t) osc] = table;

    const auto scale = juce::jlimit (0.8f, 1.6f, std::min (w, h) / 520.0f);

    // The standing ones behind, then the lying ones, oscillator 1 in front.
    for (const int osc : { 3, 1, 2, 0 })
        if (opacities[(size_t) osc] > 0.0f)
            Look::drawTable (g, shown[(size_t) osc]->frames(), l.projections[(size_t) osc], osc, positions[(size_t) osc],
                             glow, scale, 2, &trails[(size_t) osc], opacities[(size_t) osc]);

    drawLabels (g, positions);
}

void WaveViewport::drawPositionGuides (juce::Graphics& g, const Layout& l, const std::array<float, numOscillators>& positions,
                                       const std::array<float, numOscillators>& opacities)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto w = bounds.getWidth(), h = bounds.getHeight();

    // Faint lines across the pad where the positions are, and a bright tick at an edge for each: the left edge for
    // those moving up and down, the bottom for those moving across. Each fades with its wavefront.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto position = positions[(size_t) osc], opacity = opacities[(size_t) osc];
        if (opacity <= 0.0f)
            continue;

        const auto colour = Look::oscColour (osc, position);

        if (Modulation::movesUpAndDown (osc))
        {
            const auto y = juce::jmap (position, l.bottom, l.top);
            g.setColour (colour.withAlpha (0.10f * opacity));
            g.drawHorizontalLine ((int) y, 0.0f, w);
            g.setColour (colour.withAlpha (opacity));
            g.fillRoundedRectangle (0.0f, y - 14.0f, 4.0f, 28.0f, 2.0f);
        }
        else
        {
            const auto x = juce::jmap (position, l.left, l.right);
            g.setColour (colour.withAlpha (0.10f * opacity));
            g.drawVerticalLine ((int) x, 0.0f, h);
            g.setColour (colour.withAlpha (opacity));
            g.fillRoundedRectangle (x - 14.0f, h - 4.0f, 28.0f, 4.0f, 2.0f);
        }
    }
}

void WaveViewport::drawLabels (juce::Graphics& g, const std::array<float, numOscillators>& positions)
{
    // A line for each oscillator that's on.
    auto area = getLocalBounds().reduced (18, 14);
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        if (ons[(size_t) osc]->load() < 0.5f)
            continue;

        const auto position = positions[(size_t) osc];
        const auto movers = processor.modulation.getMovers (Modulation::positionTarget (osc));
        const auto movedBy = movers.any() ? "   moved by " + movers.getShortName() : juce::String();
        auto row = area.removeFromTop (22);
        g.setColour (Look::oscColour (osc, position));
        g.setFont (Look::font (14.0f, juce::Font::bold));
        g.drawText ("OSC " + juce::String (osc + 1), row.removeFromLeft (52), juce::Justification::centredLeft);
        g.setColour (Look::text);
        g.setFont (Look::font (14.0f));
        g.drawText (shapes[(size_t) osc]->getCurrentValueAsText() + "   " + juce::String (juce::roundToInt (position * 100.0f)) + "%" + movedBy,
                    row, juce::Justification::centredLeft);
    }

    // What moving across the pad does, as each position's editor sets the pointer, for the oscillators that are on.
    juce::StringArray upAndDown, leftAndRight;
    for (int osc = 0; osc < numOscillators; ++osc)
        if (ons[(size_t) osc]->load() >= 0.5f && processor.modulation.getPointerAssignment (osc).on)
            (Modulation::movesUpAndDown (osc) ? upAndDown : leftAndRight).add ("Osc " + juce::String (osc + 1));

    const auto dash = juce::String (juce::CharPointer_UTF8 ("  \xe2\x80\x94  "));
    juce::String hint;
    if (! upAndDown.isEmpty() && ! leftAndRight.isEmpty())
        hint = "Move across the pad" + dash + "up/down: " + upAndDown.joinIntoString (", ")
                 + "    left/right: " + leftAndRight.joinIntoString (", ");
    else if (! upAndDown.isEmpty())
        hint = "Move up and down the pad" + dash + upAndDown.joinIntoString (", ");
    else if (! leftAndRight.isEmpty())
        hint = "Move across the pad" + dash + leftAndRight.joinIntoString (", ");
    else
        hint = "Right-click an oscillator's Position dial and switch on Pointer to move it from the pad";

    g.setColour (Look::dimText);
    g.setFont (Look::font (12.5f));
    g.drawText (hint, getLocalBounds().reduced (18, 14), juce::Justification::topRight);
}

void WaveViewport::paintIcon (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto w = area.getWidth(), h = area.getHeight();
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (area.toNearestInt());
    g.addTransform (juce::AffineTransform::translation (area.getX(), area.getY()));

    g.setGradientFill (juce::ColourGradient (Look::background.brighter (0.06f), w * 0.5f, h * 0.45f,
                                             Look::background.darker (0.4f), 0.0f, 0.0f, true));
    g.fillAll();

    // Each oscillator's starting table, swept over a second to where it's drawn, so it leaves ripples behind
    // it: 1 and 2 sweeping up their tables, 3 and 4 down theirs, as they would with the pointer moving.
    struct Sweep { const char* table; float from, to; };
    constexpr std::array<Sweep, numOscillators> sweeps { { { "Basic Shapes", 0.10f, 0.32f }, { "Sine \xe2\x86\x92 Saw", 0.02f, 0.20f },
                                                          { "PWM", 0.65f, 0.40f }, { "Sine \xe2\x86\x92 Square", 0.80f, 0.55f } } };
    const auto l = layoutFor ({ 0.0f, 0.0f, w, h });
    const auto scale = w / 320.0f;
    std::array<Look::Trail, numOscillators> trails;

    for (const int osc : { 3, 1, 2, 0 })
    {
        const auto& sweep = sweeps[(size_t) osc];
        const auto table = Wavetables::indexOf (juce::String (juce::CharPointer_UTF8 (sweep.table)));
        auto& trail = trails[(size_t) osc];
        constexpr int steps = 90;

        for (int step = 0; step <= steps; ++step)
            trail.update (osc, table, juce::jmap ((float) step / (float) steps, sweep.from, sweep.to), 0, 1.0f, 1.0f / (float) steps);

        Look::drawTable (g, Wavetables::get (table).frames(), l.projections[(size_t) osc], osc, sweep.to, 0.6f, scale, 2,
                         &trail, 1.0f);
    }
}

//==============================================================================
namespace
{
    juce::Font scaled (juce::Font font)       { return font.withHeight (font.getHeight() * Look::fontScale); }
}

juce::Font Look::Feel::getTextButtonFont (juce::TextButton& b, int h)    { return scaled (LookAndFeel_V4::getTextButtonFont (b, h)); }
juce::Font Look::Feel::getComboBoxFont (juce::ComboBox& box)             { return scaled (LookAndFeel_V4::getComboBoxFont (box)); }
juce::Font Look::Feel::getPopupMenuFont()                                { return scaled (LookAndFeel_V4::getPopupMenuFont()); }
juce::Font Look::Feel::getAlertWindowTitleFont()                         { return scaled (LookAndFeel_V4::getAlertWindowTitleFont()); }
juce::Font Look::Feel::getAlertWindowMessageFont()                       { return scaled (LookAndFeel_V4::getAlertWindowMessageFont()); }
juce::Font Look::Feel::getAlertWindowFont()                              { return scaled (LookAndFeel_V4::getAlertWindowFont()); }

juce::Font Look::Feel::getLabelFont (juce::Label& label)
{
    // A combo box sets its label's font itself, already at the scale.
    if (dynamic_cast<juce::ComboBox*> (label.getParentComponent()) != nullptr)
        return label.getFont();

    return scaled (label.getFont());
}

void Look::Feel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool down)
{
    // As JUCE draws it, with the text at the app's scale.
    const auto boxSize = juce::jmin (15.0f, (float) button.getHeight() * 0.75f);
    const auto tickWidth = boxSize * 1.1f;

    drawTickBox (g, button, 4.0f, ((float) button.getHeight() - tickWidth) * 0.5f, tickWidth, tickWidth,
                 button.getToggleState(), button.isEnabled(), highlighted, down);

    g.setColour (button.findColour (juce::ToggleButton::textColourId));
    g.setFont (font (boxSize));

    if (! button.isEnabled())
        g.setOpacity (0.5f);

    g.drawFittedText (button.getButtonText(), button.getLocalBounds().withTrimmedLeft (juce::roundToInt (tickWidth) + 10).withTrimmedRight (2),
                      juce::Justification::centredLeft, 10);
}
