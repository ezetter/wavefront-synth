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
        const auto buckets = (size_t) juce::jmin<size_t> (4096, samples.size());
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
            g.setFont (juce::FontOptions (14.0f));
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
        g.setFont (juce::FontOptions (11.0f));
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
SampleLoader::SampleLoader() : overview (std::make_unique<Overview> (*this))
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (*overview);

    for (auto* button : { &chooseButton, &cancel, &make })
    {
        button->setWantsKeyboardFocus (false);
        button->setColour (juce::TextButton::buttonColourId, Look::panel);
        button->setColour (juce::TextButton::textColourOffId, Look::text);
        addAndMakeVisible (*button);
    }

    chooseButton.onClick = [this] { chooseFile (false); };
    cancel.onClick = [this] { finish (false); };
    make.onClick = [this] { finish (true); };

    // Start and end, in seconds, typed in.
    for (auto* box : { &startBox, &endBox })
    {
        box->setEditable (true);
        box->setJustificationType (juce::Justification::centred);
        box->setColour (juce::Label::textColourId, Look::text);
        box->setColour (juce::Label::backgroundColourId, Look::panel);
        box->setColour (juce::Label::outlineColourId, Look::outline);
        box->setColour (juce::Label::textWhenEditingColourId, Look::text);
        box->setColour (juce::TextEditor::highlightColourId, Look::accent.withAlpha (0.4f));
        box->onTextChange = [this, box]
        {
            const auto typed = box->getText().retainCharacters ("0123456789.").getDoubleValue();

            if (box == &startBox)
                setRange (juce::jmin (typed, rangeEnd - 0.01), rangeEnd);
            else
                setRange (rangeStart, juce::jmax (typed, rangeStart + 0.01));

            showRange();
        };
        addAndMakeVisible (*box);
    }

    // The table's name: the file's, until another's typed.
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
}

SampleLoader::~SampleLoader()
{
    pool.removeAllJobs (true, 5000);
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
    stopTimer();
    audio.reset();
    overview->setAudio (nullptr);
    result = {};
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
    showRange();
    repaint();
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

    // What it was made from, to make it again; with the file gone, it shows as it is until another's chosen.
    const juce::File file (sampled.source);
    if (sampled.source.isNotEmpty() && file.existsAsFile())
    {
        loadFile (file, sampled.start, sampled.end, (int) sampled.cycles.size());
        return;
    }

    result.cycles = sampled.cycles;
    display.clear();
    for (const auto& cycle : sampled.cycles)
        for (int i = 0; i < Wavetables::displayPoints; ++i)
            display.push_back (cycle[(size_t) (i * Wavetables::cycleSize / Wavetables::displayPoints)]);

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

            loader.audio = shared;
            loader.overview->setAudio (shared.get());
            loader.result = {};
            loader.display.clear();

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
    overview->repaint();
}

void SampleLoader::analyseSoon()
{
    resultIsCurrent = false;
    ++analysisWanted;
    make.setEnabled (false);
    startTimer (120);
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

    pool.addJob ([wanted, sample = audio, from = rangeStart, to = rangeEnd, count = (int) waveforms.getValue(),
                  safe = juce::Component::SafePointer (this)]
    {
        auto found = SampleAnalysis::analyse (*sample, from, to, count);

        // Each cycle, drawn with fewer points.
        std::vector<float> points;
        points.reserve (found.cycles.size() * Wavetables::displayPoints);
        for (const auto& cycle : found.cycles)
            for (int i = 0; i < Wavetables::displayPoints; ++i)
                points.push_back (cycle[(size_t) (i * Wavetables::cycleSize / Wavetables::displayPoints)]);

        juce::MessageManager::callAsync ([safe, wanted, found, points]
        {
            if (safe == nullptr || safe->analysisWanted != wanted)
                return;

            safe->result = found;
            safe->display = points;
            safe->analysing = false;
            safe->resultIsCurrent = true;
            safe->showRange();
            safe->repaint();
        });
    });
}

void SampleLoader::finish (bool keep)
{
    stopTimer();
    ++loadWanted;
    ++analysisWanted;
    chooser.reset();

    Wavetables::Sampled sampled;
    const auto name = nameBox.getText().trim().substring (0, Wavetables::longestName);

    if (keep && audio != nullptr && resultIsCurrent)
        sampled = { result.cycles, audio->file.getFullPathName(), rangeStart, rangeEnd, name };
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
        return resultIsCurrent && ! result.cycles.empty();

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
    const juce::FontOptions titleFont (18.0f, juce::Font::bold);
    const auto title = editing >= 0 ? "Make " + Wavetables::nameOf (editing) + " again" : juce::String ("Make a wavetable from a sample");
    g.setColour (colour);
    g.setFont (titleFont);
    g.drawText (title, titleArea, juce::Justification::centredLeft);

    // Which file, and where the table goes.
    g.setColour (Look::dimText);
    g.setFont (juce::FontOptions (13.0f));
    const auto source = audio != nullptr ? audio->file.getFileName() + "  -  " : juce::String();
    g.drawFittedText (source + (editing >= 0 ? juce::String ("Make table changes it for every sound that uses it")
                                             : "for Osc " + juce::String (osc + 1) + ", kept in Sample"),
                      sourceArea, juce::Justification::centredLeft, 1, 0.8f);

    g.drawText ("Name", nameCaption, juce::Justification::centredLeft);
    g.drawText ("Start", startCaption, juce::Justification::centredRight);
    g.drawText ("End", endCaption, juce::Justification::centredRight);
    g.drawText ("Waveforms", waveformsCaption, juce::Justification::centredRight);

    // The pitch found, or how it's going.
    juce::String status;
    auto statusColour = Look::dimText;

    if (problem.isNotEmpty())
    {
        status = problem;
        statusColour = juce::Colour (0xffe5a54b);
    }
    else if (loading)
        status = "Reading the file...";
    else if (audio == nullptr)
        status = {};
    else if (! resultIsCurrent)
        status = "Finding the cycles...";
    else if (result.pitch > 0.0)
    {
        status = "Pitch " + SampleAnalysis::describePitch (result.pitch) + " (" + juce::String (result.pitch, 1)
               + " Hz): each waveform is one cycle";
        statusColour = Look::text;
    }
    else
        status = "No steady pitch, so it's cut into slices";

    g.setColour (statusColour);
    g.drawFittedText (status, pitchArea, juce::Justification::centredRight, 2, 0.85f);

    // The table the cycles make.
    const auto count = (int) display.size() / Wavetables::displayPoints;
    g.setColour (Look::dimText);
    g.drawText (count > 0 ? "The table: " + juce::String (count) + (count == 1 ? " waveform" : " waveforms")
                                + ", crossfading from each to the next"
                          : juce::String ("The table"),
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

    // Start, end and how many waveforms at the left, and the pitch found at the right.
    auto controls = area.removeFromTop (34);
    startCaption = controls.removeFromLeft (40);
    controls.removeFromLeft (8);
    startBox.setBounds (controls.removeFromLeft (80).withSizeKeepingCentre (80, 26));
    endCaption = controls.removeFromLeft (52);
    controls.removeFromLeft (8);
    endBox.setBounds (controls.removeFromLeft (80).withSizeKeepingCentre (80, 26));
    waveformsCaption = controls.removeFromLeft (92);
    controls.removeFromLeft (8);
    waveforms.setBounds (controls.removeFromLeft (260).withSizeKeepingCentre (260, 28));
    controls.removeFromLeft (16);
    pitchArea = controls;
    area.removeFromTop (12);

    overview->setBounds (area.removeFromTop (juce::jmax (120, area.getHeight() * 2 / 5)));
    area.removeFromTop (12);
    tableCaption = area.removeFromTop (18);
    tableArea = area;
}
