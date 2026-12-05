#include "Controls.h"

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
    knob.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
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
