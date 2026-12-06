#include "ModulationEditor.h"
#include "Controls.h"

namespace
{
    constexpr int width = 330, rowHeight = 30, captionWidth = 80;

    // The menu's item IDs: None is 1, then each source's number plus 2.
    constexpr int noneID = 1;
    constexpr int idOf (int source)     { return source + 2; }
}

ModulationEditor::ModulationEditor (WavefrontsProcessor& p, int t, bool pointer)
    : processor (p), target (t), forPointer (pointer && Modulation::isPosition (t))
{
    if (forPointer)
    {
        source.addItem ("Off", noneID);
        source.addItem (target == Modulation::position1 ? "Pointer (up and down)" : "Pointer (left and right)", idOf (Modulation::pointerSource));
    }
    else
    {
        source.addItem ("None", noneID);
        source.addSectionHeading ("LFOs");
        for (int s = 0; s < Modulation::numLfos; ++s)
            source.addItem (Modulation::getSourceName (s), idOf (s));
        source.addSectionHeading ("Envelopes");
        for (int e = 0; e < Modulation::numEnvelopes; ++e)
            source.addItem (Modulation::getSourceName (Modulation::envelopeSource (e)), idOf (Modulation::envelopeSource (e)));
        source.addSectionHeading ("Playing");
        source.addItem ("Velocity", idOf (Modulation::velocitySource));
        source.addItem ("MIDI controller", idOf (Modulation::midiSource));
    }

    // Which controller, by number (IDs are the number plus 1), or learned from the next one moved.
    for (int cc = 0; cc < 128; ++cc)
        controller.addItem (Modulation::getControllerName (cc), cc + 1);

    learn.setClickingTogglesState (false);
    learn.setWantsKeyboardFocus (false);
    learn.onClick = [this]
    {
        auto& engine = processor.modulation;
        engine.learn (engine.getLearningTarget() == target ? -1 : target);
        showAssignment();
    };
    // The pointer has no controller or phase.
    if (! forPointer)
    {
        addAndMakeVisible (controller);
        addAndMakeVisible (learn);
    }

    for (auto* slider : { &range, &phase })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
        if (slider == &range || ! forPointer)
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
    controller.onChange = [this] { apply(); };
    range.onValueChange = [this] { apply(); };
    phase.onValueChange = [this] { apply(); };
    normal.onClick = [this] { apply(); };
    inverted.onClick = [this] { apply(); };
    addAndMakeVisible (source);

    setSize (width, forPointer ? 230 : 306);
    startTimerHz (10);
}

ModulationEditor::~ModulationEditor()
{
    // Closed while waiting to learn a controller: it stops waiting.
    if (processor.modulation.getLearningTarget() == target)
        processor.modulation.learn (-1);
}

void ModulationEditor::timerCallback()
{
    // A controller learned shows as it's learned.
    if (const auto version = processor.modulation.getVersion(); version != shownVersion)
        showAssignment();
}

void ModulationEditor::show (WavefrontsProcessor& p, int target, juce::Component& pointAt, std::optional<juce::Rectangle<int>> areaOfIt)
{
    auto* parent = pointAt.getTopLevelComponent();
    const auto area = parent->getLocalArea (&pointAt, areaOfIt.value_or (pointAt.getLocalBounds()));
    juce::CallOutBox::launchAsynchronously (std::make_unique<ModulationEditor> (p, target), area, parent);
}

void ModulationEditor::showPointer (WavefrontsProcessor& p, int osc, juce::Component& pointAt, std::optional<juce::Rectangle<int>> areaOfIt)
{
    auto* parent = pointAt.getTopLevelComponent();
    const auto area = parent->getLocalArea (&pointAt, areaOfIt.value_or (pointAt.getLocalBounds()));
    juce::CallOutBox::launchAsynchronously (std::make_unique<ModulationEditor> (p, osc == 0 ? Modulation::position1 : Modulation::position2, true),
                                            area, parent);
}

void ModulationEditor::showAssignment()
{
    shownVersion = processor.modulation.getVersion();

    if (forPointer)
    {
        const auto pointer = processor.modulation.getPointerAssignment (osc());
        source.setSelectedId (pointer.on ? idOf (Modulation::pointerSource) : noneID, juce::dontSendNotification);
        range.setValue (pointer.range * 100.0, juce::dontSendNotification);
        normal.setToggleState (! pointer.inverted, juce::dontSendNotification);
        inverted.setToggleState (pointer.inverted, juce::dontSendNotification);

        for (auto* component : std::initializer_list<juce::Component*> { &range, &normal, &inverted })
            component->setEnabled (pointer.on);

        const auto colour = pointer.on ? Look::sourceColour (Modulation::pointerSource) : Look::dimText;
        for (auto* button : { &normal, &inverted })
        {
            button->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.35f));
            button->setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.5f));
            button->setColour (juce::TextButton::textColourOffId, Look::dimText);
        }

        repaint();
        return;
    }

    const auto assignment = processor.modulation.getAssignment (target);
    source.setSelectedId (assignment.isActive() ? idOf (assignment.source) : noneID, juce::dontSendNotification);
    controller.setSelectedId (assignment.controller + 1, juce::dontSendNotification);

    const auto isLearning = processor.modulation.getLearningTarget() == target;
    learn.setButtonText (isLearning ? "Move one..." : "Learn");
    learn.setToggleState (isLearning, juce::dontSendNotification);
    controller.setEnabled (assignment.source == Modulation::midiSource);
    range.setValue (assignment.range * 100.0, juce::dontSendNotification);
    phase.setValue (assignment.phase * 360.0, juce::dontSendNotification);
    normal.setToggleState (! assignment.inverted, juce::dontSendNotification);
    inverted.setToggleState (assignment.inverted, juce::dontSendNotification);

    // Only what moves it has a range and polarity, and only an LFO has a phase.
    const auto active = assignment.isActive();
    range.setEnabled (active);
    normal.setEnabled (active);
    inverted.setEnabled (active);
    phase.setEnabled (active && assignment.source < Modulation::numLfos);

    // The polarity chosen lights in the LFO's or envelope's colour.
    const auto colour = active ? Look::sourceColour (assignment.source) : Look::dimText;
    for (auto* button : { &normal, &inverted, &learn })
    {
        button->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.35f));
        button->setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.5f));
        button->setColour (juce::TextButton::textColourOffId, Look::dimText);
    }

    repaint();
}

void ModulationEditor::apply()
{
    if (forPointer)
    {
        Modulation::PointerAssignment pointer;
        pointer.on = source.getSelectedId() != noneID;
        pointer.range = (float) range.getValue() / 100.0f;
        pointer.inverted = inverted.getToggleState();
        processor.modulation.setPointerAssignment (osc(), pointer);
        showAssignment();
        return;
    }

    Modulation::Assignment assignment;
    assignment.source = source.getSelectedId() - 2;
    assignment.range = (float) range.getValue() / 100.0f;
    assignment.phase = (float) phase.getValue() / 360.0f;
    assignment.inverted = inverted.getToggleState();
    assignment.controller = juce::jmax (0, controller.getSelectedId() - 1);
    processor.modulation.setAssignment (target, assignment);
    showAssignment();
}

juce::String ModulationEditor::describe() const
{
    if (forPointer)
    {
        const auto pointer = processor.modulation.getPointerAssignment (osc());
        const auto way = target == Modulation::position1 ? (pointer.inverted ? "down" : "up") : (pointer.inverted ? "left" : "right");

        if (! pointer.on)
            return "The pointer leaves it alone. Its own control, and whatever else moves it, still do.";

        if (pointer.range <= 0.0f)
            return "Moving over the Play screen's pad holds it in the middle of its table.";

        return "Moving " + juce::String (way) + " the Play screen's pad sweeps it through "
             + juce::String (juce::roundToInt (pointer.range * 200.0f)) + "% of its table"
             + (pointer.range > 0.5f ? ", bouncing off the ends." : (pointer.range < 0.5f ? ", about the middle." : ", end to end."));
    }

    const auto assignment = processor.modulation.getAssignment (target);

    if (processor.modulation.getLearningTarget() == target)
        return "Move a knob, slider or pedal on your MIDI controller to have it move this.";

    if (! assignment.isActive())
        return "Nothing moves it. Choose what moves it, or press Learn and move a control on your MIDI controller.";

    const auto name = Modulation::getSourceName (assignment.source);
    const auto percent = [] (float share) { return juce::String (juce::roundToInt (share * 100.0f)) + "%"; };
    const auto way = assignment.inverted ? "down" : "up";

    if (assignment.source == Modulation::velocitySource)
    {
        const auto each = Modulation::isVoiceTarget (target) ? "each note's own velocity" : "the newest note's velocity";
        return juce::String ("The hardest notes leave it where it's set; softer ones move it ") + (assignment.inverted ? "up" : "down") + " by up to "
             + percent (assignment.range) + " of its travel, by " + each + ".";
    }

    if (assignment.source == Modulation::midiSource)
        return Modulation::getControllerName (assignment.controller) + " moves it " + way + " from where it's set as it's turned up, by "
             + percent (assignment.range) + " of its travel at the top.";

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
    const auto colour = forPointer ? (processor.modulation.getPointerAssignment (osc()).on ? Look::sourceColour (Modulation::pointerSource) : Look::text)
                                   : assignment.isActive() ? Look::sourceColour (assignment.source) : Look::text;

    g.setColour (colour);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (Modulation::getTargetName (target), titleArea, juce::Justification::centredLeft);

    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (forPointer ? "Pointer" : "Moved by", sourceCaption, juce::Justification::centredLeft);
    if (! forPointer)
        g.drawText ("Controller", controllerCaption, juce::Justification::centredLeft);
    g.drawText ("Range", rangeCaption, juce::Justification::centredLeft);
    if (! forPointer)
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
    if (! forPointer)
    {
        auto controllerRow = row (controllerCaption);
        learn.setBounds (controllerRow.removeFromRight (84));
        controllerRow.removeFromRight (6);
        controller.setBounds (controllerRow);
    }
    range.setBounds (row (rangeCaption));
    if (! forPointer)
        phase.setBounds (row (phaseCaption));

    auto polarity = row (polarityCaption).withHeight (26);
    normal.setBounds (polarity.removeFromLeft (polarity.getWidth() / 2));
    inverted.setBounds (polarity);

    area.removeFromTop (4);
    descriptionArea = area;
}
