#include "SampleLoader.h"
#include "WaveViewport.h"

namespace
{
    /** Where the last sample was chosen from, to start there next time. */
    juce::File& lastFolder()
    {
        static juce::File folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        return folder;
    }

    juce::String secondsText (double seconds)
    {
        return juce::String (seconds, 3);
    }

    /** Whether the last table made was resynthesised, to start that way next time: it is, to begin with. */
    bool& lastWasResynthesis()
    {
        static bool resynthesis = true;
        return resynthesis;
    }

    /** A key's name, such as "A2": middle C is C3, as on the keyboard. */
    juce::String keyName (int key)      { return juce::MidiMessage::getMidiNoteName (key, true, true, 3); }

    /** The key a typed name stands for, such as "A2", "c#3" or "Eb1", or a key's number from 0 to 127; -1 if it's
        neither. */
    int keyFromText (const juce::String& typed)
    {
        const auto text = typed.trim().toUpperCase();

        if (text.isEmpty())
            return -1;

        if (text.containsOnly ("0123456789"))
            return text.length() <= 3 && text.getIntValue() < 128 ? text.getIntValue() : -1;

        constexpr int semitones[] { 9, 11, 0, 2, 4, 5, 7 };     // A to G
        const auto letter = text[0];

        if (letter < 'A' || letter > 'G')
            return -1;

        auto key = semitones[letter - 'A'];
        auto rest = text.substring (1);

        for (; rest.startsWithChar ('#'); rest = rest.substring (1))
            ++key;

        for (; rest.startsWithChar ('B'); rest = rest.substring (1))     // a flat, typed as b
            --key;

        if (rest.isEmpty() || ! rest.containsOnly ("-0123456789"))
            return -1;

        key += (rest.getIntValue() + 2) * 12;
        return juce::isPositiveAndBelow (key, 128) ? key : -1;
    }

    /** A table's cycles with fewer points, to draw: each as tall as it stands in the table, where they have heights
        of their own. */
    std::vector<float> pointsOf (const std::vector<Wavetables::Cycle>& cycles, const std::vector<float>& gains)
    {
        std::vector<float> points;
        points.reserve (cycles.size() * Wavetables::displayPoints);

        for (size_t c = 0; c < cycles.size(); ++c)
        {
            const auto height = gains.size() == cycles.size() ? gains[c] : 1.0f;

            for (int i = 0; i < Wavetables::displayPoints; ++i)
                points.push_back (height * cycles[c][(size_t) (i * Wavetables::cycleSize / Wavetables::displayPoints)]);
        }

        return points;
    }
}

//======================================================================================================================
/** The whole sample, with the stretch the cycles are taken from shaded between its two markers, and a line at each
    cycle. Drag a marker (or click near one) to move it; double-click to take the whole sample again. */
class SampleLoader::Overview final : public juce::Component
{
public:
    explicit Overview (SampleLoader& l) : loader (l)
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    }

    /** Takes the loudest point, each way, of each of a few thousand stretches of the sample, to draw it quickly. */
    void setAudio (const SampleAnalysis::Audio* sample)
    {
        peaks.clear();

        if (sample == nullptr || sample->samples.empty())
            return;

        const auto& samples = sample->samples;
        const auto buckets = juce::jmin ((size_t) 4096, samples.size());
        peaks.resize (buckets);
        auto loudest = 1.0e-6f;

        for (size_t b = 0; b < buckets; ++b)
        {
            const auto from = b * samples.size() / buckets, to = juce::jmax (from + 1, (b + 1) * samples.size() / buckets);
            const auto [low, high] = std::minmax_element (samples.begin() + (std::ptrdiff_t) from, samples.begin() + (std::ptrdiff_t) to);
            peaks[b] = { *low, *high };
            loudest = juce::jmax (loudest, std::abs (*low), std::abs (*high));
        }

        // Quiet samples are drawn as tall as loud ones.
        for (auto& [low, high] : peaks)
        {
            low /= loudest;
            high /= loudest;
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (Look::panel);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (Look::outline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

        if (peaks.empty() || loader.audio == nullptr)
        {
            g.setColour (Look::dimText);
            g.setFont (::Look::font (14.0f));
            g.drawText (loader.loading ? "Reading the file..." : "Choose a sound file, or drop one here",
                        getLocalBounds(), juce::Justification::centred);
            return;
        }

        const auto wave = waveArea();
        const auto colour = Look::oscColour (loader.osc, 0.5f);
        const auto startX = xOf (loader.rangeStart), endX = xOf (loader.rangeEnd);

        // The stretch the cycles are taken from.
        g.setColour (colour.withAlpha (0.10f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (startX, wave.getY(), endX, wave.getBottom()));

        // The sample: lit inside the stretch, dim outside it.
        const auto columns = (int) wave.getWidth();
        for (int x = 0; x < columns; ++x)
        {
            const auto from = (size_t) x * peaks.size() / (size_t) columns;
            const auto to = juce::jmax (from + 1, (size_t) (x + 1) * peaks.size() / (size_t) columns);
            auto low = 1.0f, high = -1.0f;

            for (auto b = from; b < to; ++b)
            {
                low = juce::jmin (low, peaks[b].first);
                high = juce::jmax (high, peaks[b].second);
            }

            const auto px = wave.getX() + (float) x;
            const auto inside = px >= startX && px <= endX;
            g.setColour (inside ? colour.withAlpha (0.85f) : Look::dimText.withAlpha (0.4f));
            g.drawVerticalLine ((int) px, wave.getCentreY() - high * wave.getHeight() * 0.5f,
                                wave.getCentreY() - low * wave.getHeight() * 0.5f + 1.0f);
        }

        // A line where each cycle's taken from, brightening as it's found.
        g.setColour (Look::text.withAlpha (loader.resultIsCurrent ? 0.55f : 0.2f));
        for (const auto position : loader.result.positions)
            g.drawVerticalLine (juce::roundToInt (xOf (position)), wave.getY() + 2.0f, wave.getY() + 10.0f);

        // The two markers, each with a handle at its top to grab.
        for (const auto x : { startX, endX })
        {
            g.setColour (colour);
            g.fillRect (x - 1.0f, wave.getY(), 2.0f, wave.getHeight());
            g.fillRoundedRectangle (x - 6.0f, bounds.getY() + 4.0f, 12.0f, 12.0f, 3.0f);
        }

        // The ends of the sample in seconds.
        g.setColour (Look::dimText);
        g.setFont (::Look::font (11.0f));
        const auto ruler = getLocalBounds().removeFromBottom (18).reduced (10, 0);
        g.drawText ("0 s", ruler, juce::Justification::centredLeft);
        g.drawText (juce::String (loader.audio->getLength(), 2) + " s", ruler, juce::Justification::centredRight);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (loader.audio == nullptr)
        {
            loader.chooseFile (false);
            return;
        }

        // The nearer marker follows the pointer.
        draggingEnd = std::abs (e.position.x - xOf (loader.rangeEnd)) < std::abs (e.position.x - xOf (loader.rangeStart));
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (loader.audio == nullptr)
            return;

        const auto at = secondsAt (e.position.x);
        if (draggingEnd)
            loader.setRange (loader.rangeStart, juce::jmax (at, loader.rangeStart + shortest()));
        else
            loader.setRange (juce::jmin (at, loader.rangeEnd - shortest()), loader.rangeEnd);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (loader.audio != nullptr)
            loader.setRange (0.0, loader.audio->getLength());
    }

private:
    juce::Rectangle<float> waveArea() const
    {
        return getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedTop (20.0f).withTrimmedBottom (20.0f);
    }

    float xOf (double seconds) const
    {
        const auto wave = waveArea();
        return wave.getX() + wave.getWidth() * (float) (seconds / juce::jmax (1.0e-6, loader.audio->getLength()));
    }

    double secondsAt (float x) const
    {
        const auto wave = waveArea();
        return juce::jlimit (0.0, loader.audio->getLength(), (double) ((x - wave.getX()) / wave.getWidth()) * loader.audio->getLength());
    }

    /** The shortest stretch the markers close up to: about a cycle of the lowest pitch found. */
    double shortest() const     { return juce::jmin (0.04, loader.audio->getLength() * 0.5); }

    SampleLoader& loader;
    std::vector<std::pair<float, float>> peaks;
    bool draggingEnd = false;
};

//======================================================================================================================
SampleLoader::SampleLoader (WavefrontsProcessor& p) : processor (p), overview (std::make_unique<Overview> (*this))
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (*overview);

    for (auto* button : { &chooseButton, &cancel, &make, &playSample, &playTable })
    {
        button->setWantsKeyboardFocus (false);
        button->setColour (juce::TextButton::buttonColourId, Look::panel);
        button->setColour (juce::TextButton::textColourOffId, Look::text);
        addAndMakeVisible (*button);
    }

    chooseButton.onClick = [this] { chooseFile (false); };
    cancel.onClick = [this] { finish (false); };
    make.onClick = [this] { finish (true); };
    playSample.onClick = [this] { audition (theSample); };
    playTable.onClick = [this] { audition (theTable); };

    // Which way the table's made, and how a resynthesised one's cut: each a row of buttons, one of them lit.
    for (auto* button : { &resynthesisButton, &cyclesButton, &cutAuto, &cutPitch, &cutSlices })
    {
        button->setRadioGroupId (button == &resynthesisButton || button == &cyclesButton ? 1 : 2);
        button->setClickingTogglesState (true);
        button->setWantsKeyboardFocus (false);
        button->setColour (juce::TextButton::buttonColourId, Look::panel);
        button->setColour (juce::TextButton::textColourOnId, Look::text.brighter (0.5f));
        button->setColour (juce::TextButton::textColourOffId, Look::dimText);
        addAndMakeVisible (*button);
    }

    resynthesisButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    cyclesButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    cutAuto.setConnectedEdges (juce::Button::ConnectedOnRight);
    cutPitch.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    cutSlices.setConnectedEdges (juce::Button::ConnectedOnLeft);

    resynthesisButton.onClick = [this] { if (resynthesisButton.getToggleState()) setResynthesising (true); };
    cyclesButton.onClick = [this] { if (cyclesButton.getToggleState()) setResynthesising (false); };

    for (auto* button : { &cutAuto, &cutPitch, &cutSlices })
        button->onClick = [this, button]
        {
            const auto way = button == &cutAuto ? Resynthesis::Way::closest : button == &cutPitch ? Resynthesis::Way::pitched : Resynthesis::Way::slices;

            if (button->getToggleState() && way != options.way)
            {
                options.way = way;
                analyseSoon();
            }
        };

    // Start and end, in seconds, typed in, and the key that plays a resynthesised table as the sample was.
    for (auto* box : { &startBox, &endBox, &keyBox })
    {
        box->setEditable (true);
        box->setJustificationType (juce::Justification::centred);
        box->setColour (juce::Label::textColourId, Look::text);
        box->setColour (juce::Label::backgroundColourId, Look::panel);
        box->setColour (juce::Label::outlineColourId, Look::outline);
        box->setColour (juce::Label::textWhenEditingColourId, Look::text);
        box->setColour (juce::TextEditor::highlightColourId, Look::accent.withAlpha (0.4f));
        addAndMakeVisible (*box);
    }

    for (auto* box : { &startBox, &endBox })
        box->onTextChange = [this, box]
        {
            const auto typed = box->getText().retainCharacters ("0123456789.").getDoubleValue();

            if (box == &startBox)
                setRange (juce::jmin (typed, rangeEnd - 0.01), rangeEnd);
            else
                setRange (rangeStart, juce::jmax (typed, rangeStart + 0.01));

            showRange();
        };

    // A key typed is the key; anything else, or nothing, has it found again.
    keyBox.onTextChange = [this]
    {
        const auto typed = keyFromText (keyBox.getText());

        if (typed != options.rootNote)
        {
            options.rootNote = typed;
            analyseSoon();
        }

        showWay();
    };

    watch.look = [this]
    {
        if (auditioning != nothing && ! auditionPending && ! processor.isPreviewPlaying())
        {
            auditioning = nothing;
            showAudition();
        }
    };

    // The table's name: the file's, until another's typed.
    nameBox.setFont (::Look::font (15.0f));
    nameBox.setInputRestrictions (Wavetables::longestName);
    nameBox.setTextToShowWhenEmpty ("The file's name", Look::dimText);
    nameBox.setJustification (juce::Justification::centredLeft);
    nameBox.setIndents (8, 0);
    nameBox.setColour (juce::TextEditor::backgroundColourId, Look::panel);
    nameBox.setColour (juce::TextEditor::textColourId, Look::text);
    nameBox.setColour (juce::TextEditor::outlineColourId, Look::outline);
    nameBox.setColour (juce::TextEditor::focusedOutlineColourId, Look::accent);
    nameBox.setColour (juce::TextEditor::highlightColourId, Look::accent.withAlpha (0.4f));
    nameBox.onTextChange = [this]
    {
        nameIsTyped = nameBox.getText().trim().isNotEmpty();
        make.setEnabled (canMake());
    };
    nameBox.onReturnKey = [this] { if (canMake()) finish (true); };
    nameBox.onEscapeKey = [this] { finish (false); };
    addAndMakeVisible (nameBox);

    waveforms.setSliderStyle (juce::Slider::LinearHorizontal);
    waveforms.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 24);
    waveforms.setRange (1.0, (double) Wavetables::mostCycles, 1.0);
    waveforms.setValue (32.0, juce::dontSendNotification);
    waveforms.setDoubleClickReturnValue (true, 32.0);
    waveforms.setColour (juce::Slider::backgroundColourId, Look::outline);
    waveforms.setColour (juce::Slider::textBoxTextColourId, Look::text);
    waveforms.setColour (juce::Slider::textBoxOutlineColourId, Look::outline);
    waveforms.onValueChange = [this] { analyseSoon(); };
    addAndMakeVisible (waveforms);
    showWay();
    showAudition();
}

SampleLoader::~SampleLoader()
{
    watch.stopTimer();
    newestAnalysis->store (-1);
    pool.removeAllJobs (true, 5000);

    if (auditioning != nothing)
        processor.stopPreview();
}

void SampleLoader::start (int oscillator)
{
    reset (oscillator);
    chooseFile (true);
}

void SampleLoader::reset (int oscillator)
{
    osc = oscillator;
    editing = -1;
    ++loadWanted;
    ++analysisWanted;
    newestAnalysis->store (analysisWanted);
    stopTimer();
    forgetAuditions();
    audio.reset();
    overview->setAudio (nullptr);
    result = {};
    resynthesis = {};
    options = {};
    resynthesising = lastWasResynthesis();
    display.clear();
    problem.clear();
    loading = analysing = resultIsCurrent = false;
    rangeStart = rangeEnd = 0.0;
    waveforms.setValue (32.0, juce::dontSendNotification);
    original = {};
    nameIsTyped = false;
    nameBox.clear();

    const auto colour = Look::oscColour (osc, 0.5f);
    waveforms.setColour (juce::Slider::trackColourId, colour.withAlpha (0.7f));
    waveforms.setColour (juce::Slider::thumbColourId, colour);

    for (auto* button : { &resynthesisButton, &cyclesButton, &cutAuto, &cutPitch, &cutSlices })
        button->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.35f));

    showWay();
    showRange();
    resized();
    repaint();
}

void SampleLoader::setResynthesising (bool shouldResynthesise)
{
    if (resynthesising != shouldResynthesise)
    {
        resynthesising = shouldResynthesise;
        resized();

        if (audio != nullptr)
            analyseSoon();
    }

    showWay();
    repaint();
}

void SampleLoader::showWay()
{
    const auto has = audio != nullptr;
    resynthesisButton.setToggleState (resynthesising, juce::dontSendNotification);
    cyclesButton.setToggleState (! resynthesising, juce::dontSendNotification);
    cutAuto.setToggleState (options.way == Resynthesis::Way::closest, juce::dontSendNotification);
    cutPitch.setToggleState (options.way == Resynthesis::Way::pitched, juce::dontSendNotification);
    cutSlices.setToggleState (options.way == Resynthesis::Way::slices, juce::dontSendNotification);

    for (auto* button : { &resynthesisButton, &cyclesButton })
        button->setEnabled (has);

    for (auto* component : std::initializer_list<juce::Component*> { &cutAuto, &cutPitch, &cutSlices, &keyBox })
    {
        component->setVisible (resynthesising);
        component->setEnabled (has);
    }

    waveforms.setVisible (! resynthesising);
    playTable.setVisible (resynthesising);

    // The key typed, or fainter, the one found.
    if (! keyBox.isBeingEdited())
    {
        const auto typed = juce::isPositiveAndBelow (options.rootNote, 128);
        const auto found = resynthesis.table.replay != nullptr ? resynthesis.table.replay->rootNote
                                                               : (original.replay != nullptr && audio == nullptr ? original.replay->rootNote : -1);
        keyBox.setText (typed ? keyName (options.rootNote) : (found >= 0 ? keyName (found) : juce::String()), juce::dontSendNotification);
        keyBox.setColour (juce::Label::textColourId, typed ? Look::text.brighter (0.4f) : Look::dimText);
    }

    showAudition();
}

void SampleLoader::edit (int oscillator, int table)
{
    const auto sampled = Wavetables::sampledOf (table);
    reset (oscillator);
    editing = table;
    original = sampled;

    // Its name stays unless it's changed, whatever file it's made from now.
    nameBox.setText (sampled.name, juce::dontSendNotification);
    nameIsTyped = sampled.name.isNotEmpty();

    // The way it was made, and for a resynthesised one, how it was asked for.
    resynthesising = sampled.isResynthesised();

    if (resynthesising)
        options = { (Resynthesis::Way) juce::jlimit (0, 2, sampled.way), sampled.rootNote };

    showWay();
    resized();

    // What it was made from, to make it again; with the file gone, it shows as it is until another's chosen.
    const juce::File file (sampled.source);
    if (sampled.source.isNotEmpty() && file.existsAsFile())
    {
        loadFile (file, sampled.start, sampled.end, resynthesising ? -1 : (int) sampled.cycles.size());
        return;
    }

    display = pointsOf (sampled.cycles, sampled.gains);

    if (! resynthesising)
        waveforms.setValue ((double) sampled.cycles.size(), juce::dontSendNotification);
    problem = "Can't find " + (sampled.source.isEmpty() ? juce::String ("the sample it was made from")
                                                         : file.getFileName())
            + ". Choose it (or another) to make the table again, or just rename it.";
    showRange();
    repaint();
}

void SampleLoader::chooseFile (bool closeIfCancelled)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a sample to make a wavetable from", lastFolder(),
                                                   SampleAnalysis::getWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, closeIfCancelled] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();

                              if (file == juce::File())
                              {
                                  if (closeIfCancelled && audio == nullptr && ! loading)
                                      finish (false);
                                  return;
                              }

                              loadFile (file);
                          });
}

void SampleLoader::loadFile (const juce::File& file, double from, double to, int count)
{
    lastFolder() = file.getParentDirectory();
    nameFrom (file);
    loading = true;
    problem.clear();
    const auto wanted = ++loadWanted;
    repaint();
    overview->repaint();

    pool.addJob ([file, wanted, from, to, count, safe = juce::Component::SafePointer (this)]
    {
        juce::String error;
        auto loaded = SampleAnalysis::load (file, error);
        std::shared_ptr<const SampleAnalysis::Audio> shared;
        if (loaded.has_value())
            shared = std::make_shared<const SampleAnalysis::Audio> (std::move (*loaded));

        juce::MessageManager::callAsync ([safe, wanted, shared, error, from, to, count]
        {
            if (safe == nullptr || safe->loadWanted != wanted)
                return;

            auto& loader = *safe;
            loader.loading = false;

            if (shared == nullptr)
            {
                loader.problem = error;
                loader.repaint();
                loader.overview->repaint();
                return;
            }

            loader.forgetAuditions();
            loader.audio = shared;
            loader.overview->setAudio (shared.get());
            loader.result = {};
            loader.resynthesis = {};
            loader.display.clear();
            loader.showWay();

            if (count > 0)
                loader.waveforms.setValue ((double) count, juce::dontSendNotification);

            const auto length = shared->getLength();
            loader.rangeStart = -1.0;            // so setRange takes it as changed
            loader.setRange (juce::jlimit (0.0, length, from), to < 0.0 ? length : juce::jlimit (0.0, length, to));
        });
    });
}

void SampleLoader::setRange (double newStart, double newEnd)
{
    if (audio == nullptr)
        return;

    const auto length = audio->getLength();
    newStart = juce::jlimit (0.0, length, newStart);
    newEnd = juce::jlimit (newStart, length, newEnd);

    if (juce::exactlyEqual (newStart, rangeStart) && juce::exactlyEqual (newEnd, rangeEnd))
        return;

    rangeStart = newStart;
    rangeEnd = newEnd;
    showRange();
    analyseSoon();
}

void SampleLoader::showRange()
{
    startBox.setText (audio != nullptr ? secondsText (rangeStart) : juce::String(), juce::dontSendNotification);
    endBox.setText (audio != nullptr ? secondsText (rangeEnd) : juce::String(), juce::dontSendNotification);
    startBox.setEnabled (audio != nullptr);
    endBox.setEnabled (audio != nullptr);
    waveforms.setEnabled (audio != nullptr);
    make.setEnabled (canMake());
    showAudition();
    overview->repaint();
}

void SampleLoader::analyseSoon()
{
    // Whatever was made to play is of the stretch, or the table, as it was.
    forgetAuditions();
    resultIsCurrent = false;
    ++analysisWanted;
    newestAnalysis->store (analysisWanted);
    make.setEnabled (false);
    startTimer (120);
    showAudition();
    repaint();
    overview->repaint();
}

void SampleLoader::timerCallback()
{
    stopTimer();

    if (audio == nullptr)
        return;

    analysing = true;
    const auto wanted = ++analysisWanted;
    newestAnalysis->store (wanted);

    pool.addJob ([wanted, newest = newestAnalysis, sample = audio, from = rangeStart, to = rangeEnd, count = (int) waveforms.getValue(),
                  resynthesise = resynthesising, how = options, safe = juce::Component::SafePointer (this)]
    {
        // One that waited behind another may not be wanted by now: resynthesis takes a moment.
        if (newest->load() != wanted)
            return;

        SampleAnalysis::Result found;
        Resynthesis::Result made;

        if (resynthesise)
            made = Resynthesis::analyse (*sample, from, to, how);
        else
            found = SampleAnalysis::analyse (*sample, from, to, count);

        // Each cycle, drawn with fewer points.
        const auto points = resynthesise ? pointsOf (made.table.cycles, made.table.gains) : pointsOf (found.cycles, {});

        juce::MessageManager::callAsync ([safe, wanted, found, made, points]
        {
            if (safe == nullptr || safe->analysisWanted != wanted)
                return;

            safe->result = found;
            safe->resynthesis = made;
            safe->display = points;
            safe->analysing = false;
            safe->resultIsCurrent = true;
            safe->showRange();
            safe->showWay();
            safe->repaint();
        });
    });
}

juce::String SampleLoader::describeResult() const
{
    const auto& table = resynthesis.table;

    if (table.cycles.empty() || table.replay == nullptr)
        return rangeEnd - rangeStart > Resynthesis::longestStretch
                   ? "Resynthesis takes up to a minute of sound: bring the markers closer together, or take cycles instead."
                   : "There's too little in this stretch to make a table from.";

    // What it was cut into, and how much of that the table keeps.
    const auto& replay = *table.replay;
    const auto count = juce::jmax (1, juce::roundToInt (resynthesis.cycles * (replay.pitched ? replay.cycles : 1)));
    const juce::String unit (replay.pitched ? "cycle" : "slice");
    const auto units = juce::String (count) + " " + unit + (count == 1 ? "" : "s");
    const auto all = (count == 1 ? juce::String ("its ") : count == 2 ? juce::String ("both ") : juce::String ("all ")) + units;
    juce::String text;

    if (replay.pitched)
        text << "Pitch " << SampleAnalysis::describePitch (resynthesis.pitch) << " (" << juce::String (resynthesis.pitch, 1) << " Hz): ";
    else
        text << "Cut into slices: ";

    const auto top = juce::jmin (20000.0, 0.5 * audio->sampleRate);

    if (! resynthesis.whole)
        text << units << " are too many to keep each, so each waveform stands for the cycles around it, with the rest kept as noise.";
    else if (resynthesis.held >= 0.98 * top)
        text << all << " kept, so it plays back all but exactly as it was.";
    else
        text << all << " kept up to " << juce::String (resynthesis.held / 1000.0, 1) << " kHz, with what's above kept as noise.";

    return text + " Swept through in the sample's own time, it comes " + juce::String (100.0 * resynthesis.closeness, 1) + "% close to the sample.";
}

//======================================================================================================================
void SampleLoader::audition (Audition which)
{
    // Pressed again while it plays, it stops.
    const auto wasPlaying = auditioning;
    stopAudition();

    if (wasPlaying == which || audio == nullptr
        || (which == theTable && ! (resynthesising && resultIsCurrent && resynthesis.table.isResynthesised())))
        return;

    // The sounds are made for the output's own sample rate, once for the stretch as it is.
    const auto rate = processor.getPreparedSampleRate();

    if (! juce::approximatelyEqual (rate, soundRate))
    {
        sampleSound.reset();
        tableSound.reset();
        soundRate = rate;
    }

    auditioning = which;
    const auto wanted = ++auditionWanted;

    if (const auto& sound = which == theTable ? tableSound : sampleSound; sound != nullptr)
    {
        processor.playPreview (sound, rate);
        showAudition();
        return;
    }

    auditionPending = true;
    showAudition();

    pool.addJob ([which, wanted, rate, sample = audio, from = rangeStart, to = juce::jmin (rangeEnd, rangeStart + Resynthesis::longestStretch),
                  table = which == theTable ? resynthesis.table : Wavetables::Sampled(), safe = juce::Component::SafePointer (this)]
    {
        // The table's replay as a note of its own key plays it, or the stretch as the table was compared with it:
        // each with the sample's loudest point at 1, so they're as loud as each other.
        std::vector<float> sound;

        if (which == theTable)
        {
            if (const auto made = Wavetables::makeTable (table))
                sound = Replaying::render (*made, rate);
        }
        else
        {
            auto own = 0.0;
            const auto stretch = Resynthesis::stretchOf (*sample, from, to, own);
            sound = Resynthesis::atRate (stretch, own, rate);
        }

        const auto shared = std::make_shared<const std::vector<float>> (std::move (sound));

        juce::MessageManager::callAsync ([safe, which, wanted, rate, shared]
        {
            if (safe == nullptr || safe->auditionWanted != wanted)
                return;

            (which == theTable ? safe->tableSound : safe->sampleSound) = shared;
            safe->auditionPending = false;
            safe->processor.playPreview (shared, rate);
            safe->showAudition();
        });
    });
}

void SampleLoader::stopAudition()
{
    ++auditionWanted;
    auditionPending = false;

    if (auditioning != nothing)
        processor.stopPreview();

    auditioning = nothing;
    showAudition();
}

void SampleLoader::forgetAuditions()
{
    stopAudition();
    sampleSound.reset();
    tableSound.reset();
}

void SampleLoader::showAudition()
{
    playSample.setButtonText (auditioning == theSample ? "Stop" : "Play sample");
    playTable.setButtonText (auditioning == theTable ? "Stop" : "Play table");
    playSample.setEnabled (audio != nullptr);
    playTable.setEnabled (audio != nullptr && resynthesising && resultIsCurrent && resynthesis.table.isResynthesised());

    if (auditioning != nothing)
        watch.startTimerHz (15);
    else
        watch.stopTimer();
}

void SampleLoader::finish (bool keep)
{
    stopTimer();
    stopAudition();
    ++loadWanted;
    ++analysisWanted;
    newestAnalysis->store (analysisWanted);
    chooser.reset();

    Wavetables::Sampled sampled;
    const auto name = nameBox.getText().trim().substring (0, Wavetables::longestName);

    if (keep && audio != nullptr && resultIsCurrent)
    {
        if (resynthesising)
            sampled = resynthesis.table;
        else
            sampled.cycles = result.cycles;

        sampled.source = audio->file.getFullPathName();
        sampled.start = rangeStart;
        sampled.end = rangeEnd;
        sampled.name = name;

        // The next one starts out made the same way.
        lastWasResynthesis() = resynthesising;
    }
    else if (keep && canMake())
    {
        // Its sample's gone: it's only renamed.
        sampled = original;
        sampled.name = name;
    }

    if (onFinish)
        onFinish (sampled);
}

void SampleLoader::nameFrom (const juce::File& file)
{
    if (! nameIsTyped)
        nameBox.setText (file.getFileNameWithoutExtension().trim().substring (0, Wavetables::longestName), juce::dontSendNotification);
}

bool SampleLoader::canMake() const
{
    if (audio != nullptr)
        return resultIsCurrent && ! (resynthesising ? resynthesis.table.cycles : result.cycles).empty();

    // A table whose sample can't be found can still be renamed.
    return editing >= 0 && ! loading && ! original.cycles.empty()
        && nameBox.getText().trim() != original.name.trim();
}

bool SampleLoader::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        finish (false);
        return true;
    }

    if (key == juce::KeyPress::returnKey && make.isEnabled())
    {
        finish (true);
        return true;
    }

    return false;
}

bool SampleLoader::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1;
}

void SampleLoader::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() == 1)
        loadFile (juce::File (files[0]));
}

void SampleLoader::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);

    const auto colour = Look::oscColour (osc, 0.5f);
    const auto titleFont = ::Look::font (18.0f, juce::Font::bold);
    const auto title = editing >= 0 ? "Make " + Wavetables::nameOf (editing) + " again" : juce::String ("Make a wavetable from a sample");
    g.setColour (colour);
    g.setFont (titleFont);
    g.drawText (title, titleArea, juce::Justification::centredLeft);

    // Which file, and where the table goes.
    g.setColour (Look::dimText);
    g.setFont (::Look::font (13.0f));
    const auto source = audio != nullptr ? audio->file.getFileName() + "  -  " : juce::String();
    g.drawFittedText (source + (editing >= 0 ? juce::String ("Make table changes it for every sound that uses it")
                                             : "for Osc " + juce::String (osc + 1) + ", kept in Sample"),
                      sourceArea, juce::Justification::centredLeft, 1, 0.8f);

    g.drawText ("Name", nameCaption, juce::Justification::centredLeft);
    g.drawText ("Start", startCaption, juce::Justification::centredRight);
    g.drawText ("End", endCaption, juce::Justification::centredRight);

    if (resynthesising)
    {
        g.drawText ("Cut by", cutCaption, juce::Justification::centredRight);
        g.drawText ("Key", keyCaption, juce::Justification::centredRight);
    }
    else
    {
        g.drawText ("Waveforms", waveformsCaption, juce::Justification::centredRight);
    }

    // What was found, or how it's going.
    juce::String status;
    auto statusColour = Look::dimText;
    const juce::Colour warning (0xffe5a54b);

    if (problem.isNotEmpty())
    {
        status = problem;
        statusColour = warning;
    }
    else if (loading)
        status = "Reading the file...";
    else if (audio == nullptr)
        status = {};
    else if (! resultIsCurrent)
        status = resynthesising ? "Working out the table..." : "Finding the cycles...";
    else if (resynthesising)
    {
        status = describeResult();
        statusColour = resynthesis.table.cycles.empty() ? warning : Look::text;
    }
    else if (result.pitch > 0.0)
    {
        status = "Pitch " + SampleAnalysis::describePitch (result.pitch) + " (" + juce::String (result.pitch, 1)
               + " Hz): each waveform is one cycle";
        statusColour = Look::text;
    }
    else
        status = "No steady pitch, so it's cut into slices";

    g.setColour (statusColour);
    g.drawFittedText (status, pitchArea, juce::Justification::centredLeft, 2, 0.85f);

    // The table that makes.
    const auto count = (int) display.size() / Wavetables::displayPoints;
    const auto showsResynthesis = audio != nullptr ? resynthesising : original.isResynthesised();
    g.setColour (Look::dimText);
    g.drawText (count == 0 ? juce::String ("The table")
                           : "The table: " + juce::String (count) + (count == 1 ? " waveform" : " waveforms")
                                 + (showsResynthesis ? ", fitted to the whole stretch: swept through in the sample's own time, they play it back"
                                                     : ", crossfading from each to the next"),
                tableCaption, juce::Justification::centredLeft);

    if (count > 0)
    {
        // One waveform is drawn as two the same, from the front of the table to the back.
        std::vector<float> frames (display);
        if (count == 1)
            frames.insert (frames.end(), display.begin(), display.end());

        const auto area = tableArea.toFloat().reduced (10.0f, 6.0f);
        const auto w = area.getWidth(), h = area.getHeight();
        const Look::Projection projection { { area.getX(), area.getY() + h * 0.74f }, { w * 0.66f, 0.0f },
                                            { 0.0f, -h * 0.22f }, { w * 0.34f, -h * 0.50f } };
        Look::drawTable (g, { frames.data(), juce::jmax (2, count) }, projection, osc, 0.0f,
                         resultIsCurrent ? 0.5f : 0.0f, 1.0f, 2);
    }
}

void SampleLoader::resized()
{
    auto area = getLocalBounds().reduced (20, 14);

    auto top = area.removeFromTop (32);
    make.setBounds (top.removeFromRight (110));
    top.removeFromRight (8);
    cancel.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    chooseButton.setBounds (top.removeFromRight (120));
    top.removeFromRight (12);
    titleArea = top;
    area.removeFromTop (10);

    // Its name, then which file it's from and where it goes.
    auto naming = area.removeFromTop (30);
    nameCaption = naming.removeFromLeft (48);
    nameBox.setBounds (naming.removeFromLeft (280).withSizeKeepingCentre (280, 26));
    naming.removeFromLeft (16);
    sourceArea = naming;
    area.removeFromTop (8);

    // Which way it's made, the stretch, and then what that way goes by: how many waveforms, or how it's cut and
    // its key.
    auto controls = area.removeFromTop (34);
    auto way = controls.removeFromLeft (190).withSizeKeepingCentre (190, 26);
    resynthesisButton.setBounds (way.removeFromLeft (108));
    cyclesButton.setBounds (way);
    controls.removeFromLeft (6);
    startCaption = controls.removeFromLeft (40);
    controls.removeFromLeft (8);
    startBox.setBounds (controls.removeFromLeft (80).withSizeKeepingCentre (80, 26));
    endCaption = controls.removeFromLeft (44);
    controls.removeFromLeft (8);
    endBox.setBounds (controls.removeFromLeft (80).withSizeKeepingCentre (80, 26));

    auto forCycles = controls;
    waveformsCaption = forCycles.removeFromLeft (92);
    forCycles.removeFromLeft (8);
    waveforms.setBounds (forCycles.removeFromLeft (260).withSizeKeepingCentre (260, 28));

    auto forResynthesis = controls;
    cutCaption = forResynthesis.removeFromLeft (64);
    forResynthesis.removeFromLeft (8);
    auto cut = forResynthesis.removeFromLeft (180).withSizeKeepingCentre (180, 26);
    cutAuto.setBounds (cut.removeFromLeft (56));
    cutPitch.setBounds (cut.removeFromLeft (60));
    cutSlices.setBounds (cut);
    keyCaption = forResynthesis.removeFromLeft (44);
    forResynthesis.removeFromLeft (8);
    keyBox.setBounds (forResynthesis.removeFromLeft (64).withSizeKeepingCentre (64, 26));
    area.removeFromTop (6);

    // What was found, with the buttons that play the stretch and the table at its right.
    auto status = area.removeFromTop (36);

    if (resynthesising)
    {
        playTable.setBounds (status.removeFromRight (100).withSizeKeepingCentre (100, 28));
        status.removeFromRight (8);
    }

    playSample.setBounds (status.removeFromRight (110).withSizeKeepingCentre (110, 28));
    status.removeFromRight (16);
    pitchArea = status;
    area.removeFromTop (8);

    overview->setBounds (area.removeFromTop (juce::jmax (120, area.getHeight() * 2 / 5)));
    area.removeFromTop (12);
    tableCaption = area.removeFromTop (18);
    tableArea = area;
}
