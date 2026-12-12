#include "ModulationPage.h"
#include "ModulationEditor.h"

using namespace Modulation;

namespace
{
    constexpr int cardHeight = 62, cardRowGap = 6;
    constexpr int movesRowHeight = 40;

    juce::uint32 seedOf (int lfo)   { return (juce::uint32) (lfo * 77 + 1); }

    float raw (WavefrontsProcessor& p, const juce::String& id)          { return p.parameters.getRawParameterValue (id)->load(); }
    float normalised (WavefrontsProcessor& p, const juce::String& id)   { return p.parameters.getParameter (id)->getValue(); }

    /** Where an LFO's value, from -1 to 1, sits up an area: across the whole height, or for a unipolar LFO, which
        moves controls one way from where they're set, the same, but read from the bottom. */
    float yOf (juce::Rectangle<float> area, float value)
    {
        return area.getCentreY() - value * area.getHeight() * 0.5f;
    }

    /** An LFO's wave across an area, scaled and placed by its amplitude and centre: one cycle of it, or for the
        random waves, four cycles' worth, as each cycle is different. */
    juce::Path lfoPath (juce::Rectangle<float> area, int shape, int lfo, const LfoScale& scale, float shift)
    {
        const auto cycles = shape >= sampleAndHold ? 4.0f : 1.0f;
        constexpr int points = 160;
        juce::Path path;

        for (int i = 0; i <= points; ++i)
        {
            const auto along = (float) i / (float) points;
            const auto through = juce::jmin (along * cycles, cycles - 0.0001f);
            const auto value = shiftedShapeValue (shape, through - std::floor (through), (juce::uint32) through, seedOf (lfo), shift);
            const juce::Point<float> point { area.getX() + along * area.getWidth(), yOf (area, scale.applyDrawn (value)) };

            if (i == 0)
                path.startNewSubPath (point);
            else
                path.lineTo (point);
        }

        return path;
    }

    /** An envelope's shape, and where in it a level at a stage sits. Each stage's width follows its time along its
        dial, so a long stage looks long without a 10-second attack squeezing everything else away. */
    struct EnvelopeShape
    {
        float attack, decay, sustainWidth = 0.55f, release, sustain, attackBend, decayBend, releaseBend;

        EnvelopeShape (WavefrontsProcessor& p, int envelope)
            : attack (0.12f + 0.88f * normalised (p, Engine::envelopeAttackID (envelope))),
              decay (0.12f + 0.88f * normalised (p, Engine::envelopeDecayID (envelope))),
              release (0.12f + 0.88f * normalised (p, Engine::envelopeReleaseID (envelope))),
              sustain (raw (p, Engine::envelopeSustainID (envelope))),
              attackBend (Curves::attackBendOf (raw (p, Engine::envelopeAttackCurveID (envelope)))),
              decayBend (Curves::decayBendOf (raw (p, Engine::envelopeDecayCurveID (envelope)))),
              releaseBend (Curves::releaseBendOf (raw (p, Engine::envelopeReleaseCurveID (envelope))))
        {}

        float total() const     { return attack + decay + sustainWidth + release; }

        /** The level at a point across the shape, from 0 to total(). */
        float levelAt (float x) const
        {
            if (x < attack)
                return Curves::at (x / attack, attackBend);
            x -= attack;
            if (x < decay)
                return sustain + (1.0f - sustain) * (1.0f - Curves::at (x / decay, decayBend));
            x -= decay;
            if (x < sustainWidth)
                return sustain;
            x -= sustainWidth;
            return sustain * (1.0f - Curves::at (juce::jmin (x, release) / release, releaseBend));
        }

        /** Where across the shape a level at a stage is, worked back from the curves. */
        std::optional<float> placeOf (int stage, float level) const
        {
            switch (stage)
            {
                case 1:
                {
                    return attack * juce::jlimit (0.0f, 1.0f, Curves::timeOf (juce::jlimit (0.0f, 1.0f, level), attackBend));
                }
                case 2:
                {
                    // Close enough to the sustain, it sits in the middle of the sustain.
                    const auto above = (level - sustain) / juce::jmax (0.0001f, 1.0f - sustain);
                    if (above < 0.01f)
                        return attack + decay + sustainWidth * 0.5f;
                    return attack + decay * juce::jlimit (0.0f, 1.0f, Curves::timeOf (juce::jlimit (0.0f, 1.0f, 1.0f - above), decayBend));
                }
                case 3:
                {
                    const auto from = sustain > 0.01f ? sustain : 1.0f;
                    const auto fallen = juce::jlimit (0.0f, 1.0f, 1.0f - level / from);
                    return attack + decay + sustainWidth + release * juce::jlimit (0.0f, 1.0f, Curves::timeOf (fallen, releaseBend));
                }
                default:
                    return std::nullopt;
            }
        }
    };

    juce::Path envelopePath (juce::Rectangle<float> area, const EnvelopeShape& shape)
    {
        constexpr int points = 200;
        juce::Path path;

        for (int i = 0; i <= points; ++i)
        {
            const auto x = shape.total() * (float) i / (float) points;
            const juce::Point<float> point { area.getX() + area.getWidth() * (float) i / (float) points,
                                             area.getBottom() - shape.levelAt (x) * area.getHeight() };
            if (i == 0)
                path.startNewSubPath (point);
            else
                path.lineTo (point);
        }

        return path;
    }

    /** The glowing line drawn in a source's colour, and the dot showing where it's got to. */
    void drawGlowing (juce::Graphics& g, const juce::Path& path, juce::Colour colour, float width)
    {
        g.setColour (colour.withAlpha (0.18f));
        g.strokePath (path, juce::PathStrokeType (width * 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawDot (juce::Graphics& g, juce::Point<float> at, juce::Colour colour, float size)
    {
        g.setColour (colour.withAlpha (0.3f));
        g.fillEllipse (juce::Rectangle<float> (size * 2.4f, size * 2.4f).withCentre (at));
        g.setColour (colour.brighter (0.6f));
        g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (at));
    }

    /** Draws a source in an area, with where it's got to. */
    /** A level as a glowing bar rising from the bottom of an area, with a label under it if there's room. */
    void drawBar (juce::Graphics& g, juce::Rectangle<float> area, float value, juce::Colour colour, const juce::String& label)
    {
        if (label.isNotEmpty() && area.getHeight() > 60.0f)
        {
            g.setColour (Look::dimText);
            g.setFont (::Look::font (12.0f));
            g.drawFittedText (label, area.removeFromBottom (18.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
            area.removeFromBottom (4.0f);
        }

        const auto width = juce::jmin (area.getWidth(), area.getHeight() > 60.0f ? 46.0f : area.getWidth());
        const auto track = area.withSizeKeepingCentre (width, area.getHeight());
        g.setColour (Look::outline.withAlpha (0.6f));
        g.drawRoundedRectangle (track, 4.0f, 1.0f);

        const auto lit = track.withTop (track.getBottom() - track.getHeight() * juce::jlimit (0.0f, 1.0f, value));
        g.setColour (colour.withAlpha (0.18f));
        g.fillRoundedRectangle (lit.expanded (2.0f), 5.0f);
        g.setColour (colour.withAlpha (0.75f));
        g.fillRoundedRectangle (lit, 4.0f);
    }

    /** The MIDI controllers something's linked to, in order. */
    juce::Array<int> controllersInUse (WavefrontsProcessor& p)
    {
        juce::Array<int> result;
        for (const auto target : p.modulation.getTargetsOf (midiSource))
            result.addIfNotAlreadyThere (p.modulation.getAssignment (target, midiSlot).controller);
        result.sort();
        return result;
    }

    void drawSource (juce::Graphics& g, WavefrontsProcessor& p, int source, juce::Rectangle<float> area, float lineWidth, float dotSize)
    {
        const auto colour = Look::sourceColour (source);
        auto& engine = p.modulation;
        const auto large = area.getHeight() > 60.0f;

        if (source == velocitySource)
        {
            const auto velocity = engine.getNewestVelocity();
            drawBar (g, area, velocity, colour, "Newest note: " + juce::String (juce::roundToInt (velocity * 127.0f)) + " of 127");
            return;
        }

        if (source == pointerSource)
        {
            // The pad, with a line for each position the pointer moves and a dot where it was last.
            const auto pad = large ? area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight() * 1.6f), area.getHeight())
                                   : area;
            g.setColour (Look::outline.withAlpha (0.6f));
            g.drawRoundedRectangle (pad, large ? 6.0f : 3.0f, 1.0f);

            const auto up = engine.getPointerUp(), across = engine.getPointerAcross();
            if (up < 0.0f || across < 0.0f)
            {
                if (large)
                {
                    g.setColour (Look::dimText);
                    g.setFont (::Look::font (13.0f));
                    g.drawFittedText ("Move across the Play screen's pad.", pad.toNearestInt(), juce::Justification::centred, 2, 0.9f);
                }
                return;
            }

            const juce::Point<float> at { pad.getX() + across * pad.getWidth(), pad.getBottom() - up * pad.getHeight() };
            const auto movesAny = [&] (bool upAndDown)
            {
                for (int osc = 0; osc < Modulation::numOscillators; ++osc)
                    if (Modulation::movesUpAndDown (osc) == upAndDown && engine.getPointerAssignment (osc).on)
                        return true;
                return false;
            };
            if (movesAny (true))
            {
                g.setColour (colour.withAlpha (0.35f));
                g.drawHorizontalLine (juce::roundToInt (at.y), pad.getX(), pad.getRight());
            }
            if (movesAny (false))
            {
                g.setColour (colour.withAlpha (0.35f));
                g.drawVerticalLine (juce::roundToInt (at.x), pad.getY(), pad.getBottom());
            }
            drawDot (g, at, colour, dotSize);
            return;
        }


        if (source == midiSource)
        {
            // A bar for each controller in use, at where it was last moved.
            const auto controllers = controllersInUse (p);

            if (controllers.isEmpty())
            {
                if (large)
                {
                    g.setColour (Look::dimText);
                    g.setFont (::Look::font (13.0f));
                    g.drawFittedText ("No controllers linked yet. Right-click a dial, press Learn, and move a knob, slider or pedal on your MIDI controller.",
                                      area.reduced (30.0f, 0.0f).toNearestInt(), juce::Justification::centred, 3, 0.9f);
                }
                return;
            }

            const auto slot = area.getWidth() / (float) controllers.size();
            for (int i = 0; i < controllers.size(); ++i)
                drawBar (g, area.withX (area.getX() + slot * (float) i).withWidth (slot).reduced (large ? 8.0f : 1.0f, 0.0f),
                         engine.getControllerValue (controllers[i]), colour, large ? getControllerName (controllers[i]) : juce::String());
            return;
        }

        if (isEnvelope (source))
        {
            const auto envelope = source - numLfos;
            const EnvelopeShape shape (p, envelope);
            const auto path = envelopePath (area, shape);

            juce::Path fill (path);
            fill.lineTo (area.getBottomRight());
            fill.lineTo (area.getBottomLeft());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.16f), 0.0f, area.getY(), colour.withAlpha (0.0f), 0.0f, area.getBottom(), false));
            g.fillPath (fill);
            drawGlowing (g, path, colour, lineWidth);

            const auto level = engine.getSourceValue (source);
            if (const auto place = shape.placeOf (engine.getEnvelopeStage (envelope), level))
                drawDot (g, { area.getX() + area.getWidth() * *place / shape.total(), area.getBottom() - level * area.getHeight() }, colour, dotSize);

            return;
        }

        const auto shape = (int) raw (p, Engine::lfoShapeID (source));
        const auto unipolar = raw (p, Engine::lfoUnipolarID (source)) >= 0.5f;

        // The middle, where a bipolar LFO leaves a control where it's set; a unipolar one leaves it there at the bottom.
        g.setColour (Look::outline.withAlpha (0.8f));
        g.drawHorizontalLine (juce::roundToInt (unipolar ? area.getBottom() : area.getCentreY()), area.getX(), area.getRight());

        const auto scale = engine.getLfoScale (source);
        drawGlowing (g, lfoPath (area, shape, source, scale, engine.getLfoPhaseShift (source)), colour.withAlpha (shape >= sampleAndHold ? 0.55f : 1.0f), lineWidth);

        const auto phase = engine.getLfoPhase (source);
        const auto value = engine.getSourceValue (source);
        const auto y = yOf (area, scale.applyDrawn (value));

        if (shape >= sampleAndHold)
        {
            // The random waves differ every cycle: a line across at the value now.
            g.setColour (colour.withAlpha (0.4f));
            g.drawHorizontalLine (juce::roundToInt (y), area.getX(), area.getRight());
            drawDot (g, { area.getX() + area.getWidth() * phase * 0.25f, y }, colour, dotSize);
        }
        else
        {
            drawDot (g, { area.getX() + area.getWidth() * phase, y }, colour, dotSize);
        }
    }
}

//==============================================================================
/** A source's card: its name, a small picture of it, and how many controls it moves. */
class ModulationPage::SourceCard final : public juce::Component
{
public:
    SourceCard (ModulationPage& p, int s) : page (p), source (s)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (getSourceName (source));
    }

    void paint (juce::Graphics& g) override
    {
        const auto isSelected = page.selected == source;
        const auto colour = Look::sourceColour (source);
        const auto bounds = getLocalBounds().toFloat().reduced (2.0f);

        g.setColour (isSelected ? colour.withAlpha (0.10f) : Look::panel.brighter (isMouseOver() ? 0.06f : 0.0f));
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (isSelected ? colour : Look::outline);
        g.drawRoundedRectangle (bounds, 8.0f, isSelected ? 1.8f : 1.0f);

        auto area = bounds.reduced (9.0f, 6.0f);
        auto top = area.removeFromTop (16.0f);
        const auto count = page.processor.modulation.getTargetsOf (source).size();

        // How many controls it moves, as a small count at the right, if any.
        if (count > 0)
        {
            const auto badge = top.removeFromRight (18.0f).withSizeKeepingCentre (18.0f, 15.0f);
            g.setColour (colour.withAlpha (0.2f));
            g.fillRoundedRectangle (badge, 7.5f);
            g.setColour (Look::text.brighter (0.3f));
            g.setFont (::Look::font (10.5f, juce::Font::bold));
            g.drawText (juce::String (count), badge, juce::Justification::centred);
            top.removeFromRight (3.0f);
        }

        g.setColour (isSelected ? colour : colour.withAlpha (0.8f));
        g.setFont (::Look::font (13.0f, juce::Font::bold));
        g.drawFittedText (getSourceName (source), top.toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);

        area.removeFromTop (6.0f);
        drawSource (g, page.processor, source, area.reduced (2.0f, 3.0f), 1.3f, 4.0f);
    }

    void mouseEnter (const juce::MouseEvent&) override    { repaint(); }
    void mouseExit (const juce::MouseEvent&) override     { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked())
            page.select (source);
    }

private:
    ModulationPage& page;
    const int source;
};

//==============================================================================
/** The chosen source, large, with where it's got to. */
class ModulationPage::Picture final : public juce::Component
{
public:
    explicit Picture (ModulationPage& p) : page (p)
    {
        setInterceptsMouseClicks (false, false);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (Look::background.withAlpha (0.7f));
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (Look::outline.withAlpha (0.7f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

        drawSource (g, page.processor, page.selected, bounds.reduced (18.0f, 16.0f), 2.2f, 7.0f);
    }

private:
    ModulationPage& page;
};

//==============================================================================
/** An LFO's wave, chosen from a row of pills. */
class ModulationPage::ShapePicker final : public juce::Component
{
public:
    ShapePicker (WavefrontsProcessor& p, int lfo)
        : colour (Look::sourceColour (lfo)),
          attachment (*p.parameters.getParameter (Engine::lfoShapeID (lfo)), [this] (float value)
                      {
                          shape = (int) value;
                          repaint();
                      })
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        const auto names = getShapeNames();

        for (int i = 0; i < numShapes; ++i)
        {
            const auto area = pillArea (i).toFloat().reduced (2.0f, 1.0f);
            const auto isChosen = i == shape;

            g.setColour (isChosen ? colour.withAlpha (0.22f) : Look::panel.brighter (0.06f));
            g.fillRoundedRectangle (area, area.getHeight() * 0.5f);
            g.setColour (isChosen ? colour : Look::outline.brighter (0.15f));
            g.drawRoundedRectangle (area, area.getHeight() * 0.5f, isChosen ? 1.5f : 1.0f);

            g.setColour (isChosen ? Look::text.brighter (0.4f) : Look::dimText);
            g.setFont (::Look::font (12.0f, isChosen ? juce::Font::bold : juce::Font::plain));
            g.drawFittedText (names[i], area.toNearestInt().reduced (4, 0), juce::Justification::centred, 1, 0.75f);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;

        for (int i = 0; i < numShapes; ++i)
            if (pillArea (i).contains (e.getPosition()))
                attachment.setValueAsCompleteGesture ((float) i);
    }

private:
    juce::Rectangle<int> pillArea (int i) const
    {
        const auto left = getWidth() * i / numShapes;
        return { left, 0, getWidth() * (i + 1) / numShapes - left, getHeight() };
    }

    juce::Colour colour;
    juce::ParameterAttachment attachment;
    int shape = 0;
};

//==============================================================================
/** What the chosen source moves: a row for each control, with how, and a cross to stop it; and a button to give it
    another. */
class ModulationPage::MovesList final : public juce::Component
{
public:
    explicit MovesList (ModulationPage& p) : page (p)
    {
        add.setColour (juce::TextButton::buttonColourId, Look::panel.brighter (0.08f));
        add.setColour (juce::TextButton::textColourOffId, Look::text);
        add.setWantsKeyboardFocus (false);
        add.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (add);
    }

    void paint (juce::Graphics& g) override
    {
        const auto source = page.selected;
        const auto colour = Look::sourceColour (source);
        auto& engine = page.processor.modulation;

        auto area = getLocalBounds();
        g.setColour (Look::dimText);
        g.setFont (::Look::font (12.0f, juce::Font::bold));
        g.drawText ("MOVES", area.removeFromTop (22), juce::Justification::centredLeft);

        const auto targets = engine.getTargetsOf (source);

        if (targets.isEmpty())
        {
            g.setColour (Look::dimText.withAlpha (0.8f));
            g.setFont (::Look::font (12.5f));
            g.drawFittedText (source == pointerSource ? "Nothing: moving across the Play screen's pad leaves every wavefront alone. Add a position below."
                            : source == midiSource ? "Nothing yet. Right-click a dial, press Learn, and move a control on your MIDI controller; or add a control below."
                                                   : "Nothing yet. Right-click a dial, or add a control below.",
                              area.removeFromTop (60).reduced (0, 4), juce::Justification::topLeft, 3, 0.9f);
            return;
        }

        for (int i = 0; i < targets.size(); ++i)
        {
            const auto row = rowArea (i).toFloat();
            const auto target = targets[i];
            const auto assignment = source == pointerSource ? Assignment {} : engine.getAssignment (target, slotOf (source));
            const auto isOver = hoveredRow == i;

            g.setColour (Look::panel.brighter (isOver ? 0.10f : 0.04f));
            g.fillRoundedRectangle (row.reduced (0.0f, 2.0f), 6.0f);
            g.setColour (colour.withAlpha (0.7f));
            g.fillRoundedRectangle (row.reduced (0.0f, 2.0f).withWidth (3.0f), 1.5f);

            auto text = row.reduced (12.0f, 4.0f);
            text.removeFromRight (22.0f);

            g.setColour (Look::text.brighter (0.2f));
            g.setFont (::Look::font (13.0f, juce::Font::bold));
            g.drawText (getTargetName (target), text.removeFromTop (text.getHeight() * 0.5f), juce::Justification::bottomLeft);

            juce::String how;
            how << "Range " << juce::roundToInt (assignment.range * 100.0f) << "%";

            if (source == midiSource)
                how = "CC " + juce::String (assignment.controller) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + how;
            if (source < numLfos && assignment.phase > 0.0f)
                how << juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) << juce::roundToInt (assignment.phase * 360.0f) << juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));
            if (assignment.inverted)
                how << juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  Inverted"));

            if (source == pointerSource)
            {
                const auto pointer = engine.getPointerAssignment (Modulation::oscillatorOf (target));
                how = Modulation::movesUpAndDown (Modulation::oscillatorOf (target)) ? "Up and down" : "Left and right";
                how << juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  Range ")) << juce::roundToInt (pointer.range * 100.0f) << "%";
                if (pointer.inverted)
                    how << juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  Inverted"));
            }

            g.setColour (Look::dimText);
            g.setFont (::Look::font (11.5f));
            g.drawText (how, text, juce::Justification::topLeft);

            // The cross, to stop it moving this.
            const auto cross = crossArea (i).toFloat().reduced (5.0f);
            g.setColour (isOver && hoveredCross ? Look::text : Look::dimText.withAlpha (0.7f));
            g.drawLine ({ cross.getTopLeft(), cross.getBottomRight() }, 1.5f);
            g.drawLine ({ cross.getTopRight(), cross.getBottomLeft() }, 1.5f);
        }
    }

    void resized() override
    {
        add.setBounds (getLocalBounds().removeFromBottom (30));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto row = rowAt (e.getPosition());
        const auto onCross = row >= 0 && crossArea (row).contains (e.getPosition());

        if (row != hoveredRow || onCross != hoveredCross)
        {
            hoveredRow = row;
            hoveredCross = onCross;
            setMouseCursor (row >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hoveredRow = -1;
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto row = rowAt (e.getPosition());

        if (row < 0 || ! e.mouseWasClicked())
            return;

        auto& modulation = page.processor.modulation;
        const auto target = modulation.getTargetsOf (page.selected)[row];

        // The pointer's cross turns it off for that position; its row opens the position's editor, as the others' do.
        if (page.selected == pointerSource && crossArea (row).contains (e.getPosition()))
        {
            const auto osc = Modulation::oscillatorOf (target);
            auto pointer = modulation.getPointerAssignment (osc);
            pointer.on = false;
            modulation.setPointerAssignment (osc, pointer);
        }
        else if (crossArea (row).contains (e.getPosition()))
            modulation.clearAssignment (target, slotOf (page.selected));
        else
            ModulationEditor::show (page.processor, target, *this, rowArea (row));
    }

private:
    juce::Rectangle<int> rowArea (int i) const          { return { 0, 26 + i * movesRowHeight, getWidth(), movesRowHeight }; }
    juce::Rectangle<int> crossArea (int i) const        { return rowArea (i).removeFromRight (28).withSizeKeepingCentre (22, 22); }

    int rowAt (juce::Point<int> point) const
    {
        const auto count = page.processor.modulation.getTargetsOf (page.selected).size();

        for (int i = 0; i < count; ++i)
            if (rowArea (i).contains (point) && rowArea (i).getBottom() <= add.getY())
                return i;

        return -1;
    }

    void showAddMenu()
    {
        const auto source = page.selected;
        auto& engine = page.processor.modulation;
        juce::PopupMenu menu;

        // The pointer moves only the positions, alongside whatever else moves them.
        if (source == pointerSource)
        {
            menu.addSectionHeader ("Oscillators");
            for (int osc = 0; osc < Modulation::numOscillators; ++osc)
                menu.addItem (osc + 1, "Osc " + juce::String (osc + 1) + " Position ("
                                           + (Modulation::movesUpAndDown (osc) ? "up and down)" : "left and right)"),
                              true, engine.getPointerAssignment (osc).on);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add),
                                [safeThis = juce::Component::SafePointer<MovesList> (this)] (int result)
                                {
                                    if (safeThis == nullptr || result <= 0)
                                        return;

                                    auto& modulation = safeThis->page.processor.modulation;
                                    auto pointer = modulation.getPointerAssignment (result - 1);
                                    pointer.on = true;
                                    modulation.setPointerAssignment (result - 1, pointer);
                                });
            return;
        }

        const auto addTarget = [&] (juce::PopupMenu& to, int target, juce::String name)
        {
            // An LFO or envelope takes the place of another; velocity and a controller move it as well as anything else.
            const auto assignment = engine.getAssignment (target, slotOf (source));
            const auto loops = engine.wouldLoop (target, source);

            // An LFO can't move its own rate or phase, nor that of one moving it, however many LFOs round.
            if (loops)
                name << (lfoOfControl (target) != source ? "  (would loop back)" : isLfoRate (target) ? "  (its own rate)" : "  (its own phase)");
            else if (assignment.isActive() && assignment.source != source)
                name << "  (instead of " << assignment.getShortName() << ")";

            to.addItem (target + 1, name, ! loops, assignment.source == source);
            return assignment.source == source;
        };

        const auto group = [&] (const juce::String& heading, std::initializer_list<int> targets)
        {
            menu.addSectionHeader (heading);

            for (const auto target : targets)
                addTarget (menu, target, getTargetName (target));
        };

        group ("Oscillators", { Modulation::position1, Modulation::position2, Modulation::position3, Modulation::position4,
                                Modulation::level1, Modulation::level2, Modulation::level3, Modulation::level4,
                                Modulation::tune1, Modulation::tune2, Modulation::tune3, Modulation::tune4, Modulation::volume });

        // The filters' controls, a submenu for each filter, ticked where this moves one.
        menu.addSectionHeader ("Filters");
        for (int f = 0; f < Modulation::numFilters; ++f)
        {
            juce::PopupMenu controls;
            auto movesOne = false;

            for (int c = 0; c < Modulation::numFilterControls; ++c)
            {
                const auto target = Modulation::filterTarget (f, c);
                movesOne |= addTarget (controls, target, getTargetName (target).fromFirstOccurrenceOf (" ", false, false)
                                                                               .fromFirstOccurrenceOf (" ", false, false));
            }

            menu.addSubMenu ("Filter " + juce::String (f + 1), controls, true, nullptr, movesOne);
        }

        group ("Chorus", { chorusRate, chorusDepth, chorusDelay, chorusFeedback, chorusMaster, chorusMix1, chorusMix2, chorusMix3, chorusMix4 });
        group ("Delay", { delayTime, delayDivision, delayFeedback, delayMaster, delayMix1, delayMix2, delayMix3, delayMix4 });
        group ("Reverb", { reverbDelay, reverbSize, reverbDecay, reverbMaster, reverbMix1, reverbMix2, reverbMix3, reverbMix4 });
        group ("LFOs", { lfo1Rate, lfo1Phase, lfo2Rate, lfo2Phase, lfo3Rate, lfo3Phase, lfo4Rate, lfo4Phase,
                         lfo5Rate, lfo5Phase, lfo6Rate, lfo6Phase, lfo7Rate, lfo7Phase, lfo8Rate, lfo8Phase });

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add),
                            [safeThis = juce::Component::SafePointer<MovesList> (this), source] (int result)
                            {
                                if (safeThis == nullptr || result <= 0)
                                    return;

                                // A control's moved by one LFO or envelope at a time, so this takes its place.
                                auto& modulation = safeThis->page.processor.modulation;
                                const auto target = result - 1;

                                if (modulation.getAssignment (target, slotOf (source)).source != source)
                                {
                                    Assignment assignment;
                                    assignment.source = source;
                                    modulation.setAssignment (target, assignment);
                                }
                            });
    }

    ModulationPage& page;
    juce::TextButton add { "Add a modulation" };
    int hoveredRow = -1;
    bool hoveredCross = false;
};

//==============================================================================
ModulationPage::ModulationPage (WavefrontsProcessor& p) : processor (p)
{
    for (int s = 0; s < numCards; ++s)
        addAndMakeVisible (cards.add (new SourceCard (*this, s)));

    picture = std::make_unique<Picture> (*this);
    addAndMakeVisible (*picture);

    for (int l = 0; l < numLfos; ++l)
    {
        auto& controls = lfoControls[(size_t) l];
        const auto colour = Look::sourceColour (l);
        controls.shape = std::make_unique<ShapePicker> (processor, l);
        controls.rate = std::make_unique<Dial> (processor.parameters, Engine::lfoRateID (l), "Rate", colour);
        controls.rate->setModulation (processor, lfoRateTarget (l));
        controls.retrigger = std::make_unique<Switch> (processor.parameters, Engine::lfoRetriggerID (l), "Retrigger", colour);
        controls.unipolar = std::make_unique<Switch> (processor.parameters, Engine::lfoUnipolarID (l), "Unipolar", colour);
        controls.beatRate = std::make_unique<Dial> (processor.parameters, Engine::lfoBeatRateID (l), "Rate", colour);
        controls.sync = std::make_unique<Switch> (processor.parameters, Engine::lfoSyncID (l), "Sync", colour);
        controls.sync->onStateChange = [this] { showLfoDials(); };
        controls.amplitude = std::make_unique<Dial> (processor.parameters, Engine::lfoAmplitudeID (l), "Amplitude", colour);
        controls.centre = std::make_unique<Dial> (processor.parameters, Engine::lfoCentreID (l), "Centre", colour);
        controls.base = std::make_unique<Dial> (processor.parameters, Engine::lfoBaseID (l), "Base", colour);
        controls.phase = std::make_unique<Dial> (processor.parameters, Engine::lfoPhaseID (l), "Phase", colour);
        controls.phase->setModulation (processor, lfoPhaseTarget (l));
        controls.unipolar->onStateChange = [this] { showLfoDials(); };
        controls.startOnPlay = std::make_unique<Switch> (processor.parameters, Engine::lfoStartOnPlayID (l), "Start on Play", colour);
        controls.startOnPlay->setTooltip ("Starts this LFO when the host starts playing: synced, lined up with the bar; "
                                          "otherwise from the start of its cycle.");

        for (auto* child : controls.all())
            addChildComponent (child);
    }

    for (int e = 0; e < numEnvelopes; ++e)
    {
        auto& controls = envelopeControls[(size_t) e];
        const auto colour = Look::sourceColour (envelopeSource (e));
        controls.dials[0] = std::make_unique<Dial> (processor.parameters, Engine::envelopeAttackID (e), "Attack", colour);
        controls.dials[1] = std::make_unique<Dial> (processor.parameters, Engine::envelopeDecayID (e), "Decay", colour);
        controls.dials[2] = std::make_unique<Dial> (processor.parameters, Engine::envelopeSustainID (e), "Sustain", colour);
        controls.dials[3] = std::make_unique<Dial> (processor.parameters, Engine::envelopeReleaseID (e), "Release", colour);
        controls.dials[4] = std::make_unique<Dial> (processor.parameters, Engine::envelopeAttackCurveID (e), "Attack Curve", colour);
        controls.dials[5] = std::make_unique<Dial> (processor.parameters, Engine::envelopeDecayCurveID (e), "Decay Curve", colour);
        controls.dials[4]->setLitFromMiddle (true);
        controls.dials[5]->setLitFromMiddle (true);
        controls.dials[6] = std::make_unique<Dial> (processor.parameters, Engine::envelopeReleaseCurveID (e), "Release Curve", colour);
        controls.dials[6]->setLitFromMiddle (true);

        for (auto& dial : controls.dials)
            addChildComponent (*dial);
    }

    moves = std::make_unique<MovesList> (*this);
    addAndMakeVisible (*moves);

    select (0);
    startTimerHz (30);
}

ModulationPage::~ModulationPage() = default;

std::array<juce::Component*, 11> ModulationPage::LfoControls::all() const
{
    return { shape.get(), rate.get(), beatRate.get(), phase.get(), amplitude.get(), centre.get(), base.get(), retrigger.get(),
             unipolar.get(), sync.get(), startOnPlay.get() };
}

void ModulationPage::select (int source)
{
    selected = source;

    for (int l = 0; l < numLfos; ++l)
    {
        for (auto* child : lfoControls[(size_t) l].all())
            child->setVisible (l == source);
    }

    showLfoDials();

    for (int e = 0; e < numEnvelopes; ++e)
        for (auto& dial : envelopeControls[(size_t) e].dials)
            dial->setVisible (envelopeSource (e) == source);

    resized();
    repaint();

    for (auto* card : cards)
        card->repaint();
}

void ModulationPage::showLfoDials()
{
    // Synced to the tempo, the Rate dial turns through the cycles a beat it can run, snapping to each. (The switch
    // calls this as it's hovered over too, so it only repaints when something's changed.)
    auto changed = false;

    for (int l = 0; l < numLfos; ++l)
    {
        auto& controls = lfoControls[(size_t) l];
        if (controls.sync == nullptr || controls.beatRate == nullptr)
            continue;

        const auto synced = controls.sync->getToggleState();
        changed = changed || controls.rate->isVisible() != (l == selected && ! synced);
        controls.rate->setVisible (l == selected && ! synced);
        controls.beatRate->setVisible (l == selected && synced);

        // Unipolar, the Base dial in the Centre's place, raising the wave from the bottom.
        if (controls.unipolar != nullptr && controls.centre != nullptr && controls.base != nullptr)
        {
            const auto unipolar = controls.unipolar->getToggleState();
            changed = changed || controls.centre->isVisible() != (l == selected && ! unipolar);
            controls.centre->setVisible (l == selected && ! unipolar);
            controls.base->setVisible (l == selected && unipolar);
        }
    }

    if (changed)
        repaint();
}

void ModulationPage::timerCallback()
{
    if (! isShowing())
        return;

    // The tempo synced LFOs follow, as the host changes it.
    const auto tempo = juce::String (processor.modulation.getTempo(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".")
                     + " BPM" + (processor.modulation.isTempoFromHost() ? juce::String() : juce::String (", no host tempo"));

    if (tempo != shownTempo)
    {
        shownTempo = tempo;
        repaint (tempoArea);
    }

    // The pictures move as the LFOs and envelopes run.
    picture->repaint();

    for (auto* card : cards)
        card->repaint();

    if (const auto version = processor.modulation.getVersion(); version != shownVersion)
    {
        shownVersion = version;
        moves->repaint();
    }
}

void ModulationPage::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    // The chosen one's panel, edged in its colour.
    const auto colour = Look::sourceColour (selected);
    g.setColour (Look::panel);
    g.fillRoundedRectangle (panelArea.toFloat(), 10.0f);
    g.setColour (colour.withAlpha (0.6f));
    g.drawRoundedRectangle (panelArea.toFloat(), 10.0f, 1.2f);

    g.setColour (Look::outline);
    g.drawVerticalLine (movesPanelArea.getX() - 14, (float) movesPanelArea.getY(), (float) movesPanelArea.getBottom());

    g.setColour (colour);
    g.setFont (::Look::font (20.0f, juce::Font::bold));
    g.drawText (getSourceName (selected).toUpperCase(), titleArea, juce::Justification::centredLeft);

    const auto description = selected == pointerSource
        ? "Moving across the Play screen's pad: up and down for Osc 1's position, left and right for Osc 2's, alongside "
          "anything else moving them. At 50% it covers the table; at 100%, twice as fast."
        : selected == velocitySource
        ? "How hard each note's played. The hardest notes leave controls where they're set; softer ones move them down "
          "(or up, inverted). Each note moves its own; the effects follow the newest note."
        : selected == midiSource
        ? "Knobs, sliders and pedals on a MIDI controller. Each control chooses which one moves it: right-click it, press "
          "Learn, and move one. It moves the control up from where it's set as it's turned up."
        : isEnvelope (selected)
        ? "Runs for each note on its own, moving controls one way from where they're set: up over the attack, down to "
          "the sustain while the key's held, and back over the release once it's let go. The effects follow the newest note."
        : lfoControls[(size_t) selected].sync->getToggleState()
        ? "Swings controls either side of where they're set (or one way, if Unipolar), all the time, synced to the "
          "tempo: the Rate dial sets how many cycles it runs a beat. At 1 per beat, a cycle lasts a quarter note in 4/4."
        : "Swings controls either side of where they're set (or one way, if Unipolar), all the time. With Retrigger, "
          "its wave starts again with each note; with Sync, it follows the tempo.";

    g.setColour (Look::dimText);
    g.setFont (::Look::font (12.5f));
    g.drawFittedText (description, descriptionArea, juce::Justification::centredLeft, 2, 0.9f);

    // The tempo the synced LFOs follow, beside the Sync switch.
    if (selected < numLfos)
    {
        g.setColour (lfoControls[(size_t) selected].sync->getToggleState() ? Look::text : Look::dimText);
        g.drawFittedText (shownTempo, tempoArea, juce::Justification::centredLeft, 1, 0.8f);
    }
}

void ModulationPage::resized()
{
    auto area = getLocalBounds().reduced (20, 14);

    // The cards, in two rows: the LFOs, a gap, then velocity and MIDI; and under them, the envelopes, each under the
    // LFO of the same number, a gap, then the pointer, under velocity.
    auto cardRows = area.removeFromTop (2 * cardHeight + cardRowGap);
    area.removeFromTop (12);
    constexpr int groupGap = 16;
    constexpr int perRow = numLfos + 2;
    static_assert (numEnvelopes == numLfos, "the envelopes sit under the LFOs");
    const auto cardWidth = (cardRows.getWidth() - groupGap) / perRow;

    const auto place = [&] (int source, int row, int column)
    {
        const auto x = cardRows.getX() + column * cardWidth + (column >= numLfos ? groupGap : 0);
        cards[source]->setBounds (x, cardRows.getY() + row * (cardHeight + cardRowGap), cardWidth - 6, cardHeight);
    };

    for (int l = 0; l < numLfos; ++l)
        place (l, 0, l);
    for (int e = 0; e < numEnvelopes; ++e)
        place (envelopeSource (e), 1, e);
    place (velocitySource, 0, numLfos);
    place (midiSource, 0, numLfos + 1);
    place (pointerSource, 1, numLfos);

    panelArea = area;
    auto inside = area.reduced (18, 14);

    movesPanelArea = inside.removeFromRight (juce::jlimit (220, 320, inside.getWidth() / 3));
    inside.removeFromRight (28);
    moves->setBounds (movesPanelArea);

    auto heading = inside.removeFromTop (44);
    titleArea = heading.removeFromLeft (110);
    descriptionArea = heading;
    inside.removeFromTop (8);

    // The controls along the bottom, the picture above them. Velocity, MIDI and the pointer have no settings of their own.
    if (selected >= numSources)
    {
        picture->setBounds (inside);
        return;
    }

    auto controlsRow = inside.removeFromBottom (Dial::preferredHeight);
    inside.removeFromBottom (12);
    picture->setBounds (inside);

    if (isEnvelope (selected))
    {
        // Each curve beside its stage's time: Attack and its curve, Decay and its curve, Sustain, then Release and
        // its curve.
        auto& controls = envelopeControls[(size_t) (selected - numLfos)];
        for (const auto index : { 0, 4, 1, 5, 2, 3, 6 })
        {
            controls.dials[(size_t) index]->setBounds (controlsRow.removeFromLeft (Dial::preferredWidth));
            controlsRow.removeFromLeft (index == 4 || index == 5 || index == 2 ? 26 : 12);
        }
    }
    else
    {
        auto& controls = lfoControls[(size_t) selected];
        // Four dials, a little narrower than usual so the switches fit beside them.
        constexpr int dialWidth = 76;
        const auto rateArea = controlsRow.removeFromLeft (dialWidth);
        controls.rate->setBounds (rateArea);
        controls.beatRate->setBounds (rateArea);
        controls.phase->setBounds (controlsRow.removeFromLeft (dialWidth));
        controls.amplitude->setBounds (controlsRow.removeFromLeft (dialWidth));
        const auto centreArea = controlsRow.removeFromLeft (dialWidth);
        controls.centre->setBounds (centreArea);
        controls.base->setBounds (centreArea);
        controlsRow.removeFromLeft (16);

        // The waves, then how it runs, then syncing it to the tempo, with the tempo it follows beside it.
        auto column = controlsRow.withTrimmedTop (4);
        controls.shape->setBounds (column.removeFromTop (30).withWidth (juce::jmin (column.getWidth(), 480)));
        column.removeFromTop (8);
        auto switches = column.removeFromTop (26);
        controls.retrigger->setBounds (switches.removeFromLeft (112));
        controls.unipolar->setBounds (switches.removeFromLeft (110));
        controls.startOnPlay->setBounds (switches.removeFromLeft (138));
        column.removeFromTop (8);
        auto syncRow = column.removeFromTop (26);
        controls.sync->setBounds (syncRow.removeFromLeft (84));
        tempoArea = syncRow.withTrimmedLeft (4).withTrimmedRight (8);
    }
}
