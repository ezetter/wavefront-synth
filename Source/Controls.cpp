#include "Controls.h"
#include "ModulationEditor.h"

namespace
{
    constexpr float dialStart = juce::MathConstants<float>::pi * 1.25f;    // 225 degrees, at the bottom left
    constexpr float dialEnd = juce::MathConstants<float>::pi * 2.75f;      // 495 degrees, at the bottom right
}

juce::Colour Look::sourceColour (int source)
{
    // Pale, so they stand apart from the oscillators' and the effects' stronger colours: the LFOs a sky blue, the
    // envelopes a mint green, velocity a peach, MIDI controllers a lilac and the pointer a pale gold.
    if (source == Modulation::velocitySource)   return juce::Colour::fromHSV (0.07f, 0.45f, 1.0f, 1.0f);
    if (source == Modulation::midiSource)       return juce::Colour::fromHSV (0.78f, 0.32f, 1.0f, 1.0f);
    if (source == Modulation::pointerSource)    return juce::Colour::fromHSV (0.13f, 0.38f, 1.0f, 1.0f);

    return Modulation::isEnvelope (source) ? juce::Colour::fromHSV (0.40f, 0.42f, 0.95f, 1.0f)
                                           : juce::Colour::fromHSV (0.58f, 0.40f, 1.0f, 1.0f);
}

juce::Colour Look::filterColour (int filter)
{
    // Five warm-to-cool colours, apart from the oscillators' own.
    constexpr float hues[] { 0.98f, 0.10f, 0.16f, 0.50f, 0.70f };
    return juce::Colour::fromHSV (hues[juce::jlimit (0, 4, filter)], 0.55f, 1.0f, 1.0f);
}

juce::Colour Look::shadeAround (juce::Colour colour, float along)
{
    // Over a fifth of the colour wheel, the warm end a touch brighter, as light catching it.
    const auto offset = along - 0.5f;
    return colour.withRotatedHue (offset * 0.2f)
                 .withMultipliedBrightness (1.0f + offset * 0.25f)
                 .withMultipliedSaturation (1.0f + std::abs (offset) * 0.3f);
}

void Dial::Knob::mouseDown (const juce::MouseEvent& e)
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

void Dial::Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! alternateClick)
        Slider::mouseDrag (e);
}

void Dial::Knob::mouseUp (const juce::MouseEvent& e)
{
    if (! alternateClick)
        Slider::mouseUp (e);

    alternateClick = false;
}

/** Draws a dial's knob: everything but the caption and value, which the dial draws itself. */
class Dial::Look final : public ::Look::Feel
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto fill = slider.findColour (juce::Slider::rotarySliderFillColourId);
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (6.0f);
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const auto angle = startAngle + position * (endAngle - startAngle);
        const auto arcRadius = radius - 3.0f;

        // The disc: metal, brushed in rings, lit from the top left in the dial's own colours.
        const auto disc = juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (centre);
        const auto discRadius = disc.getWidth() * 0.5f;
        const auto light = ::Look::shadeAround (fill, 1.0f), shadow = ::Look::shadeAround (fill, 0.0f);
        const auto steel = juce::Colour (0xff3a3f4a);
        const auto lit = steel.interpolatedWith (light, 0.4f).brighter (0.45f);
        const auto mid = steel.interpolatedWith (fill, 0.12f);
        const auto dark = juce::Colour (0xff08090d).interpolatedWith (shadow, 0.3f);

        // The bevel round its edge, lit the other way, so the face sits in it.
        g.setGradientFill (juce::ColourGradient (dark, disc.getX(), disc.getY(), lit, disc.getRight(), disc.getBottom(), false));
        g.fillEllipse (disc);

        const auto face = disc.reduced (juce::jmax (1.5f, discRadius * 0.09f));
        juce::ColourGradient metal (lit, face.getX(), face.getY(), dark, face.getRight(), face.getBottom(), false);
        metal.addColour (0.3, mid.brighter (0.15f));
        metal.addColour (0.5, mid.darker (0.25f));
        metal.addColour (0.68, steel.interpolatedWith (shadow, 0.3f).brighter (0.2f));
        g.setGradientFill (metal);
        g.fillEllipse (face);

        // Brushing: fine rings, alternately a little lighter and darker.
        for (auto r = face.getWidth() * 0.5f - 1.0f; r > 2.0f; r -= 1.4f)
        {
            const auto lighter = (juce::roundToInt (r / 1.4f) % 2) == 0;
            g.setColour ((lighter ? light : juce::Colours::black).withAlpha (lighter ? 0.035f : 0.05f));
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (centre), 0.7f);
        }

        // A soft sheen at the top left, in the warm end of its colours.
        juce::ColourGradient sheen (light.withAlpha (0.38f), face.getX() + face.getWidth() * 0.3f, face.getY() + face.getHeight() * 0.25f,
                                    light.withAlpha (0.0f), face.getCentreX(), face.getCentreY() + face.getHeight() * 0.1f, true);
        g.setGradientFill (sheen);
        g.fillEllipse (face);

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawEllipse (disc, 1.0f);

        // The track, and the value lit along it, glowing, its colour sweeping round with it.
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (::Look::outline.brighter (0.1f));
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Lit from its start, or for a dial lit from its middle, from there either way.
        const auto fromMiddle = (bool) slider.getProperties().getWithDefault ("litFromMiddle", false);
        const auto lowest = fromMiddle ? juce::jmin (0.5f, position) : 0.0f;
        const auto highest = fromMiddle ? juce::jmax (0.5f, position) : position;

        if (highest - lowest > 0.001f)
        {
            // In short pieces, each its own colour along the whole track's sweep, so the colours stay where they are
            // on the track as the value moves.
            const auto pieces = juce::jmax (2, juce::roundToInt ((highest - lowest) * 64.0f));
            const auto colourAt = [&] (float share) { return ::Look::shadeAround (fill, share); };

            for (const auto [thickness, alpha] : { std::pair { 8.0f, 0.22f }, std::pair { 3.0f, 1.0f } })
            {
                for (int i = 0; i < pieces; ++i)
                {
                    const auto from = lowest + (highest - lowest) * (float) i / (float) pieces;
                    const auto to = lowest + (highest - lowest) * (float) (i + 1) / (float) pieces;
                    juce::Path piece;
                    piece.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                         startAngle + from * (endAngle - startAngle),
                                         startAngle + juce::jmin (highest, to + 0.004f) * (endAngle - startAngle), true);
                    const auto end = i == 0 || i == pieces - 1;
                    g.setColour (colourAt ((from + to) * 0.5f).withAlpha (alpha));
                    g.strokePath (piece, juce::PathStrokeType (thickness, juce::PathStrokeType::curved,
                                                               end ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt));
                }
            }
        }

        // The pointer, engraved in the metal from near the middle out to the face's edge, with a glowing tip in the
        // colour the arc has reached.
        const auto direction = juce::Point<float> (std::sin (angle), -std::cos (angle));
        const auto inner = centre + direction * radius * 0.2f;
        const auto tip = centre + direction * radius * 0.6f;
        const auto tipColour = ::Look::shadeAround (fill, position);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawLine ({ inner, tip }, 3.4f);
        g.setColour (tipColour.brighter (0.6f));
        g.drawLine ({ inner, tip }, 1.6f);
        g.setColour (tipColour.withAlpha (0.4f));
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (tip));
        g.setColour (tipColour.brighter (0.7f));
        g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (tip));
    }
};

Dial::Dial (juce::AudioProcessorValueTreeState& state, const juce::String& parameterID, const juce::String& captionText, juce::Colour c)
    : attachment (state, parameterID, knob),
      caption (captionText),
      colour (c)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setRotaryParameters (dialStart, dialEnd, true);
    knob.setLookAndFeel (&look.get());
    knob.setColour (juce::Slider::rotarySliderFillColourId, colour);
    knob.setWantsKeyboardFocus (false);
    knob.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    knob.onValueChange = [this] { repaint(); };

    if (auto* parameter = state.getParameter (parameterID))
        knob.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));

    setTitle (caption);
    addAndMakeVisible (knob);
}

Dial::~Dial()
{
    knob.setLookAndFeel (nullptr);
}

void Dial::setModulation (WavefrontsProcessor& p, int newTarget)
{
    processor = &p;
    target = newTarget;
    knob.onAlternateClick = [this] { showModulationEditor(); };
    timerCallback();
    startTimerHz (30);
}

void Dial::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showModulationEditor();
}

void Dial::showModulationEditor()
{
    if (processor != nullptr)
        ModulationEditor::show (*processor, target, knob);
}

void Dial::timerCallback()
{
    if (processor == nullptr || ! isShowing())
        return;

    const auto movers = processor->modulation.getMovers (target);
    const auto position = movers.any() ? processor->getMovedPosition (target) : -1.0f;

    if (movers != shownMovers || std::abs (position - shownPosition) > 0.001f)
    {
        shownMovers = movers;
        shownPosition = position;
        repaint();
    }
}

void Dial::paintOverChildren (juce::Graphics& g)
{
    if (! shownMovers.any() || shownPosition < 0.0f)
        return;

    // The same circle the knob's track is on, a little further out.
    const auto bounds = knob.getBounds().toFloat().reduced (6.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto ringRadius = radius + 2.5f;
    const auto ringColour = ::Look::sourceColour (shownMovers.leadingSource());

    const auto setAngle = dialStart + (float) knob.valueToProportionOfLength (knob.getValue()) * (dialEnd - dialStart);
    const auto movedAngle = dialStart + shownPosition * (dialEnd - dialStart);

    juce::Path ring;
    ring.addCentredArc (centre.x, centre.y, ringRadius, ringRadius, 0.0f, juce::jmin (setAngle, movedAngle), juce::jmax (setAngle, movedAngle), true);
    g.setColour (ringColour.withAlpha (0.8f));
    g.strokePath (ring, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const auto dot = centre + juce::Point<float> (std::sin (movedAngle), -std::cos (movedAngle)) * ringRadius;
    g.setColour (ringColour.withAlpha (0.3f));
    g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (dot));
    g.setColour (ringColour);
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (dot));

    // What moves it, in the gap at the foot of the track.
    g.setFont (::Look::font (10.0f, juce::Font::bold));
    g.drawFittedText (shownMovers.getShortName(),
                      juce::Rectangle<float> (70.0f, 12.0f).withCentre ({ centre.x, centre.y + radius * 0.86f }).toNearestInt(),
                      juce::Justification::centred, 1, 0.6f);
}

void Dial::setColour (juce::Colour c)
{
    colour = c;
    knob.setColour (juce::Slider::rotarySliderFillColourId, colour);
    repaint();
}

void Dial::setLitFromMiddle (bool fromMiddle)
{
    knob.getProperties().set ("litFromMiddle", fromMiddle);
    knob.repaint();
}

void Dial::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.setColour (::Look::text);
    g.setFont (::Look::font (12.5f, juce::Font::bold));
    g.drawFittedText (caption, area.removeFromTop (18), juce::Justification::centred, 1, 0.8f);

    g.setColour (::Look::dimText);
    g.setFont (::Look::font (12.0f));
    g.drawFittedText (knob.getTextFromValue (knob.getValue()), area.removeFromBottom (18), juce::Justification::centred, 1, 0.8f);
}

void Dial::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (18);
    area.removeFromBottom (18);
    knob.setBounds (area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()), area.getHeight()));
}

Switch::Switch (juce::AudioProcessorValueTreeState& state, const juce::String& parameterID, const juce::String& label, juce::Colour c)
    : Button (label),
      attachment (state, parameterID, *this),
      colour (c)
{
    setClickingTogglesState (true);
    setWantsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Switch::paintButton (juce::Graphics& g, bool isMouseOver, bool)
{
    const auto on = getToggleState();
    auto area = getLocalBounds().toFloat();
    const auto pill = area.removeFromLeft (38.0f).withSizeKeepingCentre (38.0f, 20.0f);

    g.setColour (on ? colour.withAlpha (0.30f) : ::Look::panel.brighter (isMouseOver ? 0.12f : 0.05f));
    g.fillRoundedRectangle (pill, 10.0f);
    g.setColour (on ? colour : ::Look::outline.brighter (0.2f));
    g.drawRoundedRectangle (pill, 10.0f, 1.2f);

    const auto knobArea = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ on ? pill.getRight() - 10.0f : pill.getX() + 10.0f, pill.getCentreY() });

    if (on)
    {
        g.setColour (colour.withAlpha (0.35f));
        g.fillEllipse (knobArea.expanded (3.0f));
    }

    g.setColour (on ? colour.brighter (0.4f) : ::Look::dimText);
    g.fillEllipse (knobArea);

    if (getButtonText().isNotEmpty())
    {
        g.setColour (on ? ::Look::text.brighter (0.3f) : ::Look::dimText);
        g.setFont (::Look::font (13.0f, juce::Font::bold));
        g.drawText (getButtonText(), area.withTrimmedLeft (8.0f), juce::Justification::centredLeft);
    }
}
