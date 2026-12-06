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
    // envelopes a mint green, velocity a peach and MIDI controllers a lilac.
    if (source == Modulation::velocitySource)   return juce::Colour::fromHSV (0.07f, 0.45f, 1.0f, 1.0f);
    if (source == Modulation::midiSource)       return juce::Colour::fromHSV (0.78f, 0.32f, 1.0f, 1.0f);

    return Modulation::isEnvelope (source) ? juce::Colour::fromHSV (0.40f, 0.42f, 0.95f, 1.0f)
                                           : juce::Colour::fromHSV (0.58f, 0.40f, 1.0f, 1.0f);
}

juce::Colour Look::filterColour (int filter)
{
    // Five warm-to-cool colours, apart from the oscillators' own.
    constexpr float hues[] { 0.98f, 0.10f, 0.16f, 0.50f, 0.70f };
    return juce::Colour::fromHSV (hues[juce::jlimit (0, 4, filter)], 0.55f, 1.0f, 1.0f);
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
class Dial::Look final : public juce::LookAndFeel_V4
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

        // The disc.
        g.setGradientFill (juce::ColourGradient (::Look::panel.brighter (0.18f), centre.x, centre.y - radius,
                                                 ::Look::background, centre.x, centre.y + radius, false));
        g.fillEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (centre));
        g.setColour (::Look::outline);
        g.drawEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (centre), 1.0f);

        // The track, and the value lit along it, glowing.
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (::Look::outline.brighter (0.1f));
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (position > 0.001f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
            g.setColour (fill.withAlpha (0.25f));
            g.strokePath (value, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (fill);
            g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // The pointer, from near the middle out to the disc's edge, with a bright tip.
        const auto direction = juce::Point<float> (std::sin (angle), -std::cos (angle));
        const auto inner = centre + direction * radius * 0.22f;
        const auto tip = centre + direction * radius * 0.62f;
        g.setColour (::Look::text.brighter (0.3f));
        g.drawLine ({ inner, tip }, 2.2f);
        g.setColour (fill.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (tip));
        g.setColour (fill.brighter (0.5f));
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

    const auto assignment = processor->modulation.getAssignment (target);
    const auto position = assignment.isActive() ? processor->getMovedPosition (target) : -1.0f;

    if (assignment != shownAssignment || std::abs (position - shownPosition) > 0.001f)
    {
        shownAssignment = assignment;
        shownPosition = position;
        repaint();
    }
}

void Dial::paintOverChildren (juce::Graphics& g)
{
    if (! shownAssignment.isActive() || shownPosition < 0.0f)
        return;

    // The same circle the knob's track is on, a little further out.
    const auto bounds = knob.getBounds().toFloat().reduced (6.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto ringRadius = radius + 2.5f;
    const auto ringColour = ::Look::sourceColour (shownAssignment.source);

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
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText (shownAssignment.getShortName(),
                juce::Rectangle<float> (60.0f, 12.0f).withCentre ({ centre.x, centre.y + radius * 0.86f }),
                juce::Justification::centred);
}

void Dial::setColour (juce::Colour c)
{
    colour = c;
    knob.setColour (juce::Slider::rotarySliderFillColourId, colour);
    repaint();
}

void Dial::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.setColour (::Look::text);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawFittedText (caption, area.removeFromTop (18), juce::Justification::centred, 1, 0.8f);

    g.setColour (::Look::dimText);
    g.setFont (juce::FontOptions (12.0f));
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
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (getButtonText(), area.withTrimmedLeft (8.0f), juce::Justification::centredLeft);
    }
}
