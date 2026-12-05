#include "ModulationEditor.h"
#include "Controls.h"

namespace
{
    constexpr int width = 330, rowHeight = 30, captionWidth = 80;

    // The menu's item IDs: None is 1, then each source's number plus 2.
    constexpr int noneID = 1;
    constexpr int idOf (int source)     { return source + 2; }
}

ModulationEditor::ModulationEditor (WavefrontsProcessor& p, int t) : processor (p), target (t)
{
    source.addItem ("None", noneID);
    source.addSectionHeading ("LFOs");
    for (int s = 0; s < Modulation::numLfos; ++s)
        source.addItem (Modulation::getSourceName (s), idOf (s));
    source.addSectionHeading ("Envelopes");
    for (int e = 0; e < Modulation::numEnvelopes; ++e)
        source.addItem (Modulation::getSourceName (Modulation::envelopeSource (e)), idOf (Modulation::envelopeSource (e)));

    for (auto* slider : { &range, &phase })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
        addAndMakeVisible (*slider);
    }

    range.setRange (0.0, 100.0, 1.0);
    range.setTextValueSuffix ("%");
    range.setDoubleClickReturnValue (true, 50.0);
    phase.setRange (0.0, 359.0, 1.0);
    phase.setTextValueSuffix (juce::CharPointer_UTF8 ("\xc2\xb0"));
    phase.setDoubleClickReturnValue (true, 0.0);

    for (auto* button : { &normal, &inverted })
    {
        button->setRadioGroupId (1);
        button->setClickingTogglesState (true);
        button->setWantsKeyboardFocus (false);
        addAndMakeVisible (*button);
    }

    normal.setConnectedEdges (juce::Button::ConnectedOnRight);
    inverted.setConnectedEdges (juce::Button::ConnectedOnLeft);

    showAssignment();

    source.onChange = [this] { apply(); };
    range.onValueChange = [this] { apply(); };
    phase.onValueChange = [this] { apply(); };
    normal.onClick = [this] { apply(); };
    inverted.onClick = [this] { apply(); };
    addAndMakeVisible (source);

    setSize (width, 268);
}

void ModulationEditor::show (WavefrontsProcessor& p, int target, juce::Component& pointAt, std::optional<juce::Rectangle<int>> areaOfIt)
{
    auto* parent = pointAt.getTopLevelComponent();
    const auto area = parent->getLocalArea (&pointAt, areaOfIt.value_or (pointAt.getLocalBounds()));
    juce::CallOutBox::launchAsynchronously (std::make_unique<ModulationEditor> (p, target), area, parent);
}

void ModulationEditor::showAssignment()
{
    const auto assignment = processor.modulation.getAssignment (target);
    source.setSelectedId (assignment.isActive() ? idOf (assignment.source) : noneID, juce::dontSendNotification);
    range.setValue (assignment.range * 100.0, juce::dontSendNotification);
    phase.setValue (assignment.phase * 360.0, juce::dontSendNotification);
    normal.setToggleState (! assignment.inverted, juce::dontSendNotification);
    inverted.setToggleState (assignment.inverted, juce::dontSendNotification);

    // Only what moves it has a range and polarity, and only an LFO has a phase.
    const auto active = assignment.isActive();
    range.setEnabled (active);
    normal.setEnabled (active);
    inverted.setEnabled (active);
    phase.setEnabled (active && ! Modulation::isEnvelope (assignment.source));

    // The polarity chosen lights in the LFO's or envelope's colour.
    const auto colour = active ? Look::sourceColour (assignment.source) : Look::dimText;
    for (auto* button : { &normal, &inverted })
    {
        button->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.35f));
        button->setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.5f));
        button->setColour (juce::TextButton::textColourOffId, Look::dimText);
    }

    repaint();
}

void ModulationEditor::apply()
{
    Modulation::Assignment assignment;
    assignment.source = source.getSelectedId() - 2;
    assignment.range = (float) range.getValue() / 100.0f;
    assignment.phase = (float) phase.getValue() / 360.0f;
    assignment.inverted = inverted.getToggleState();
    processor.modulation.setAssignment (target, assignment);
    showAssignment();
}

juce::String ModulationEditor::describe() const
{
    const auto assignment = processor.modulation.getAssignment (target);

    if (! assignment.isActive())
        return "Nothing moves it. Choose an LFO or envelope to move it.";

    const auto name = Modulation::getSourceName (assignment.source);
    const auto percent = [] (float share) { return juce::String (juce::roundToInt (share * 100.0f)) + "%"; };
    const auto way = assignment.inverted ? "down" : "up";

    if (Modulation::isEnvelope (assignment.source))
    {
        const auto each = Modulation::isVoiceTarget (target) ? " for each note" : " with the newest note";
        const auto lasting = Modulation::isLoudness (target) ? " Notes fade out over its release." : "";
        return name + " moves it " + way + each + ", by " + percent (assignment.range)
             + " of its travel at its peak, and back as it falls." + lasting;
    }

    const auto unipolar = processor.parameters.getRawParameterValue (Modulation::Engine::lfoUnipolarID (assignment.source))->load() >= 0.5f;

    if (unipolar)
        return name + " moves it " + way + " from where it's set, by up to " + percent (assignment.range) + " of its travel.";

    return name + " swings it " + percent (assignment.range * 0.5f) + " of its travel either side of where it's set.";
}

void ModulationEditor::paint (juce::Graphics& g)
{
    const auto assignment = processor.modulation.getAssignment (target);
    const auto colour = assignment.isActive() ? Look::sourceColour (assignment.source) : Look::text;

    g.setColour (colour);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (Modulation::getTargetName (target), titleArea, juce::Justification::centredLeft);

    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Moved by", sourceCaption, juce::Justification::centredLeft);
    g.drawText ("Range", rangeCaption, juce::Justification::centredLeft);
    g.drawText ("Phase", phaseCaption, juce::Justification::centredLeft);
    g.drawText ("Polarity", polarityCaption, juce::Justification::centredLeft);

    g.setColour (Look::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (12.5f));
    g.drawFittedText (describe(), descriptionArea, juce::Justification::topLeft, 3, 0.9f);
}

void ModulationEditor::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    titleArea = area.removeFromTop (26);
    area.removeFromTop (8);

    const auto row = [&] (juce::Rectangle<int>& caption)
    {
        auto line = area.removeFromTop (rowHeight);
        area.removeFromTop (8);
        caption = line.removeFromLeft (captionWidth);
        return line;
    };

    source.setBounds (row (sourceCaption));
    range.setBounds (row (rangeCaption));
    phase.setBounds (row (phaseCaption));

    auto polarity = row (polarityCaption).withHeight (26);
    normal.setBounds (polarity.removeFromLeft (polarity.getWidth() / 2));
    inverted.setBounds (polarity);

    area.removeFromTop (4);
    descriptionArea = area;
}
