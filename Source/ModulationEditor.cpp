#include "ModulationEditor.h"
#include "Controls.h"

using namespace Modulation;

namespace
{
    constexpr int width = 470, rowHeight = 28, rowGap = 6, captionWidth = 92, polarityWidth = 150;

    // The LFO or envelope menu's item IDs: None is 1, then each source's number plus 2.
    constexpr int noneID = 1;
    constexpr int idOf (int source)     { return source + 2; }

    /** The rows each section takes: a heading with what moves it, then its range and polarity; an LFO's phase, or an
        envelope's base, too. */
    constexpr int rowsOf (int kind)     { return kind == 0 ? 3 : 2; }
}

ModulationEditor::ModulationEditor (WavefrontsProcessor& p, int t) : processor (p), target (t)
{
    sections[motionKind].shown = true;
    sections[velocityKind].shown = true;
    sections[midiKind].shown = true;
    sections[pointerKind].shown = isPosition (target);

    // The LFO or envelope, one of the sixteen.
    source.addItem ("None", noneID);
    source.addSectionHeading ("LFOs");
    for (int s = 0; s < numLfos; ++s)
        source.addItem (getSourceName (s), idOf (s));
    source.addSectionHeading ("Envelopes");
    for (int e = 0; e < numEnvelopes; ++e)
        source.addItem (getSourceName (envelopeSource (e)), idOf (envelopeSource (e)));
    source.onChange = [this] { apply (motionKind); };
    addAndMakeVisible (source);

    phase.setSliderStyle (juce::Slider::LinearHorizontal);
    phase.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
    phase.setRange (0.0, 359.0, 1.0);
    phase.setTextValueSuffix (juce::CharPointer_UTF8 ("\xc2\xb0"));
    phase.setDoubleClickReturnValue (true, 0.0);
    phase.onValueChange = [this] { apply (motionKind); };
    addAndMakeVisible (phase);

    // An envelope's base: where its attack starts, from the start of the control's travel (0) to its end (100), the
    // end of the table for a position. It's the control's own setting, moved here as by its dial.
    base.setSliderStyle (juce::Slider::LinearHorizontal);
    base.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
    base.setRange (0.0, 100.0, 1.0);
    base.setTextValueSuffix ("%");
    base.setDoubleClickReturnValue (true, 0.0);
    base.onDragStart = [this] { processor.getTargetParameter (target).beginChangeGesture(); };
    base.onDragEnd = [this] { processor.getTargetParameter (target).endChangeGesture(); };
    base.onValueChange = [this]
    {
        auto& parameter = processor.getTargetParameter (target);
        const auto value = (float) base.getValue() / 100.0f;

        if (! juce::approximatelyEqual (parameter.getValue(), value))
        {
            // Typed in, or set by a double-click: a gesture of its own.
            const auto dragging = base.isMouseButtonDown();
            if (! dragging)
                parameter.beginChangeGesture();
            parameter.setValueNotifyingHost (value);
            if (! dragging)
                parameter.endChangeGesture();
        }
    };
    addChildComponent (base);

    // Which MIDI controller, by number (IDs are the number plus 1), or learned from the next one moved.
    for (int cc = 0; cc < 128; ++cc)
        controller.addItem (getControllerName (cc), cc + 1);
    controller.onChange = [this] { apply (midiKind); };
    addAndMakeVisible (controller);

    learn.setClickingTogglesState (false);
    learn.setWantsKeyboardFocus (false);
    learn.onClick = [this]
    {
        auto& engine = processor.modulation;
        engine.learn (engine.getLearningTarget() == target ? -1 : target);
        showAssignments();
    };
    addAndMakeVisible (learn);

    for (int kind = 0; kind < numKinds; ++kind)
    {
        auto& section = sections[(size_t) kind];
        if (! section.shown)
            continue;

        if (kind != motionKind)
        {
            section.on.setButtonText ("On");
            section.on.setWantsKeyboardFocus (false);
            section.on.onClick = [this, kind] { apply (kind); };
            addAndMakeVisible (section.on);
        }

        section.range.setSliderStyle (juce::Slider::LinearHorizontal);
        section.range.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
        section.range.setRange (0.0, 100.0, 1.0);
        section.range.setTextValueSuffix ("%");
        section.range.setDoubleClickReturnValue (true, 50.0);
        section.range.onValueChange = [this, kind] { apply (kind); };
        addAndMakeVisible (section.range);

        for (auto* button : { &section.normal, &section.inverted })
        {
            button->setRadioGroupId (kind + 1);
            button->setClickingTogglesState (true);
            button->setWantsKeyboardFocus (false);
            button->onClick = [this, kind] { apply (kind); };
            addAndMakeVisible (*button);
        }

        section.normal.setConnectedEdges (juce::Button::ConnectedOnRight);
        section.inverted.setConnectedEdges (juce::Button::ConnectedOnLeft);
    }

    showAssignments();

    // As tall as its sections, with a gap between each and a note at the foot.
    auto height = 12 + 26 + 10 + 36;
    for (int kind = 0; kind < numKinds; ++kind)
        if (sections[(size_t) kind].shown)
            height += rowsOf (kind) * (rowHeight + rowGap) + 14;

    setSize (width, height);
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
    // A controller learned shows as it's learned, and the base follows the control's dial as it's turned.
    if (const auto version = processor.modulation.getVersion(); version != shownVersion)
        showAssignments();
    else if (! base.isMouseButtonDown())
        showBase();
}

bool ModulationEditor::isEnvelopeChosen() const
{
    const auto motion = processor.modulation.getAssignment (target, motionSlot);
    return motion.isActive() && isEnvelope (motion.source);
}

void ModulationEditor::showBase()
{
    base.setValue (processor.getTargetParameter (target).getValue() * 100.0, juce::dontSendNotification);
}

void ModulationEditor::show (WavefrontsProcessor& p, int target, juce::Component& pointAt, std::optional<juce::Rectangle<int>> areaOfIt)
{
    auto* parent = pointAt.getTopLevelComponent();
    const auto area = parent->getLocalArea (&pointAt, areaOfIt.value_or (pointAt.getLocalBounds()));
    juce::CallOutBox::launchAsynchronously (std::make_unique<ModulationEditor> (p, target), area, parent);
}

bool ModulationEditor::isOn (int kind) const
{
    auto& engine = processor.modulation;

    switch (kind)
    {
        case motionKind:    return engine.getAssignment (target, motionSlot).isActive();
        case velocityKind:  return engine.getAssignment (target, velocitySlot).isActive();
        case midiKind:      return engine.getAssignment (target, midiSlot).isActive();
        default:            return engine.getPointerAssignment (osc()).on;
    }
}

juce::Colour ModulationEditor::colourOf (int kind) const
{
    switch (kind)
    {
        case motionKind:
        {
            const auto assignment = processor.modulation.getAssignment (target, motionSlot);
            return Look::sourceColour (assignment.isActive() ? assignment.source : 0);
        }
        case velocityKind:  return Look::sourceColour (velocitySource);
        case midiKind:      return Look::sourceColour (midiSource);
        default:            return Look::sourceColour (pointerSource);
    }
}

juce::String ModulationEditor::captionOf (int kind) const
{
    switch (kind)
    {
        case motionKind:    return "LFO / Env";
        case velocityKind:  return "Velocity";
        case midiKind:      return "MIDI";
        default:            return movesUpAndDown (osc()) ? "Pointer (up/down)" : "Pointer (left/right)";
    }
}

void ModulationEditor::showAssignments()
{
    auto& engine = processor.modulation;
    shownVersion = engine.getVersion();

    const auto motion = engine.getAssignment (target, motionSlot);
    source.setSelectedId (motion.isActive() ? idOf (motion.source) : noneID, juce::dontSendNotification);
    phase.setValue (motion.phase * 360.0, juce::dontSendNotification);
    phase.setEnabled (motion.isActive() && motion.source < numLfos);

    // An envelope has no phase, but a base in its place.
    const auto envelope = isEnvelopeChosen();
    phase.setVisible (! envelope);
    base.setVisible (envelope);
    showBase();

    // An LFO can't move its own rate, nor that of one moving its rate, however many LFOs round.
    for (int s = 0; s < numLfos; ++s)
    {
        const auto loops = engine.wouldLoop (target, s);
        source.setItemEnabled (idOf (s), ! loops);
        source.changeItemText (idOf (s), getSourceName (s) + (! loops ? juce::String()
                                                              : isLfoRate (target) && lfoOfRate (target) == s ? "  (its own rate)"
                                                              : isLfoPhase (target) && lfoOfPhase (target) == s ? "  (its own phase)"
                                                                                                             : "  (would loop back)"));
    }

    const auto midi = engine.getAssignment (target, midiSlot);
    controller.setSelectedId (midi.controller + 1, juce::dontSendNotification);

    const auto isLearning = engine.getLearningTarget() == target;
    learn.setButtonText (isLearning ? "Move one..." : "Learn");
    learn.setToggleState (isLearning, juce::dontSendNotification);

    for (int kind = 0; kind < numKinds; ++kind)
    {
        auto& section = sections[(size_t) kind];
        if (! section.shown)
            continue;

        float range;
        bool inverted;

        if (kind == pointerKind)
        {
            const auto pointer = engine.getPointerAssignment (osc());
            range = pointer.range;
            inverted = pointer.inverted;
        }
        else
        {
            const auto assignment = engine.getAssignment (target, kind == motionKind ? motionSlot : kind == velocityKind ? velocitySlot : midiSlot);
            range = assignment.range;
            inverted = assignment.inverted;
        }

        const auto on = isOn (kind);
        section.on.setToggleState (on, juce::dontSendNotification);
        section.range.setValue (range * 100.0, juce::dontSendNotification);
        section.normal.setToggleState (! inverted, juce::dontSendNotification);
        section.inverted.setToggleState (inverted, juce::dontSendNotification);

        // Only what moves it has a range and polarity, lit in its colour.
        for (auto* component : std::initializer_list<juce::Component*> { &section.range, &section.normal, &section.inverted })
            component->setEnabled (on);

        const auto colour = on ? colourOf (kind) : Look::dimText;
        for (auto* button : { &section.normal, &section.inverted, kind == midiKind ? &learn : &section.normal })
        {
            button->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.35f));
            button->setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.5f));
            button->setColour (juce::TextButton::textColourOffId, Look::dimText);
        }

        section.on.setColour (juce::ToggleButton::tickColourId, colourOf (kind));
    }

    repaint();
}

void ModulationEditor::apply (int kind)
{
    auto& engine = processor.modulation;
    const auto& section = sections[(size_t) kind];
    const auto range = (float) section.range.getValue() / 100.0f;
    const auto inverted = section.inverted.getToggleState();

    if (kind == pointerKind)
    {
        engine.setPointerAssignment (osc(), { section.on.getToggleState(), range, inverted });
    }
    else
    {
        const auto slot = kind == motionKind ? motionSlot : kind == velocityKind ? velocitySlot : midiSlot;
        const auto chosen = kind == motionKind ? source.getSelectedId() - 2
                          : section.on.getToggleState() ? (kind == velocityKind ? velocitySource : midiSource) : -1;

        if (chosen < 0)
        {
            engine.clearAssignment (target, slot);
        }
        else
        {
            Assignment assignment;
            assignment.source = chosen;
            assignment.range = range;
            assignment.inverted = inverted;
            assignment.phase = kind == motionKind ? (float) phase.getValue() / 360.0f : 0.0f;
            assignment.controller = kind == midiKind ? juce::jmax (0, controller.getSelectedId() - 1)
                                                     : engine.getAssignment (target, midiSlot).controller;
            engine.setAssignment (target, assignment);
        }
    }

    showAssignments();
}

void ModulationEditor::paint (juce::Graphics& g)
{
    g.setColour (Look::text);
    g.setFont (::Look::font (16.0f, juce::Font::bold));
    g.drawText (getTargetName (target), titleArea, juce::Justification::centredLeft);

    for (int kind = 0; kind < numKinds; ++kind)
    {
        const auto& section = sections[(size_t) kind];
        if (! section.shown)
            continue;

        g.setColour (Look::outline.withAlpha (0.7f));
        g.fillRect (section.separator);

        g.setColour (isOn (kind) ? colourOf (kind) : Look::dimText);
        g.setFont (::Look::font (13.0f, juce::Font::bold));
        g.drawFittedText (captionOf (kind), section.captionArea, juce::Justification::centredLeft, 1, 0.8f);

        g.setColour (Look::dimText);
        g.setFont (::Look::font (12.5f));
        g.drawText ("Range", section.rangeCaption, juce::Justification::centredLeft);
    }

    g.drawText (isEnvelopeChosen() ? "Base" : "Phase", phaseCaption, juce::Justification::centredLeft);

    g.setColour (Look::text.withAlpha (0.75f));
    g.setFont (::Look::font (12.0f));
    g.drawFittedText (processor.modulation.getLearningTarget() == target
                          ? "Move a knob, slider or pedal on your MIDI controller to have it move this."
                          : "They all move it at once, adding up. One LFO or envelope at a time.",
                      noteArea, juce::Justification::topLeft, 2, 0.9f);
}

void ModulationEditor::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    titleArea = area.removeFromTop (26);
    area.removeFromTop (10);

    for (int kind = 0; kind < numKinds; ++kind)
    {
        auto& section = sections[(size_t) kind];
        if (! section.shown)
            continue;

        section.separator = area.removeFromTop (1);
        area.removeFromTop (8);

        const auto nextRow = [&]
        {
            auto row = area.removeFromTop (rowHeight);
            area.removeFromTop (rowGap);
            return row;
        };

        // The heading: what it is, and whether (or which) moves it.
        auto heading = nextRow();
        section.captionArea = heading.removeFromLeft (captionWidth + (kind == pointerKind ? 40 : 0));

        if (kind == motionKind)
        {
            source.setBounds (heading.removeFromLeft (180));
        }
        else
        {
            section.on.setBounds (heading.removeFromLeft (56));

            if (kind == midiKind)
            {
                learn.setBounds (heading.removeFromRight (84));
                heading.removeFromRight (6);
                controller.setBounds (heading);
            }
        }

        // Its range and polarity.
        auto rangeRow = nextRow();
        section.rangeCaption = rangeRow.removeFromLeft (captionWidth).withTrimmedLeft (12);
        auto polarity = rangeRow.removeFromRight (polarityWidth).withSizeKeepingCentre (polarityWidth, 24);
        rangeRow.removeFromRight (8);
        section.range.setBounds (rangeRow);
        section.normal.setBounds (polarity.removeFromLeft (polarityWidth / 2));
        section.inverted.setBounds (polarity);

        if (kind == motionKind)
        {
            auto phaseRow = nextRow();
            phaseCaption = phaseRow.removeFromLeft (captionWidth).withTrimmedLeft (12);
            phase.setBounds (phaseRow.withTrimmedRight (polarityWidth + 8));
            base.setBounds (phase.getBounds());
        }

        area.removeFromTop (4);
    }

    noteArea = area;
}
