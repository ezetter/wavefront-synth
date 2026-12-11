#pragma once

#include "PluginProcessor.h"
#include "Resynthesis.h"
#include "SampleAnalysis.h"
#include "Wavetables.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Makes a wavetable from a sample, over the Oscillators screen. Choose a sound file (or drop one on it), and it shows
    the whole sample; the stretch the table's made from is shaded, between two markers that drag, and its start and
    end can be typed in seconds too. The table's made one of two ways:

    Resynthesis makes the table that comes closest to the stretch itself, and keeps the stretch's own motion through
    it, its loudness and its pitch beside it (see Resynthesis), so that a note plays the sample back. Cut by says how
    the stretch is cut into the table's waveforms: Auto, by its pitch if it has one, and into slices if it has none
    or they keep more of it; Pitch; or Slices. Key is the key that plays it as it was: the one nearest its pitch,
    unless another's typed (clear it, and it's found again). Under them it says what was found, how much of the
    stretch the table keeps, and how close the table, swept through in the sample's own time, comes to the sample.

    Cycles takes single cycles evenly through the stretch, as many as Waveforms says, 1 to 256: a line marks each one
    on the sample, and it says what pitch they were found at (or, for a sound with no steady pitch, that it's cut
    into slices). That makes a table to sweep through by hand, crossfading from each cycle to the next.

    Play sample plays the stretch through the synth's output, and Play table a resynthesised table swept through in the sample's own time, to
    hear them side by side. The table itself shows below.

    Make table keeps it in the Sample category (or, when a table made from a sample is being made again, in its
    place) by the name typed for it, the file's own unless another's typed, and chooses it for the oscillator; Cancel
    leaves everything as it was. A table whose sample can't be found can still be renamed. The analysis runs in the background
    as things change, so dragging stays smooth even with a long sample. */
class SampleLoader final : public juce::Component,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    explicit SampleLoader (WavefrontsProcessor&);
    ~SampleLoader() override;

    /** Opens for an oscillator (0 or 1), straight away asking for a file. Cancelling that closes the loader. */
    void start (int osc);

    /** Opens a table made from a sample to make it again, the way it was made, from the same file and stretch. If
        the file has gone, says so and asks for another. */
    void edit (int osc, int table);

    int getOscillator() const noexcept      { return osc; }

    /** The table made from a sample being made again, or -1 for a new one. */
    int getEditing() const noexcept         { return editing; }

    /** Called with the table when Make table's pressed, and with no cycles when Cancel is. */
    std::function<void (const Wavetables::Sampled&)> onFinish;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    class Overview;

    void reset (int osc);
    void chooseFile (bool closeIfCancelled);
    void loadFile (const juce::File&, double start = 0.0, double end = -1.0, int waveforms = -1);
    void setRange (double start, double end);
    void showRange();
    void analyseSoon();
    void timerCallback() override;
    void finish (bool keep);
    void nameFrom (const juce::File&);
    bool canMake() const;
    void setResynthesising (bool);
    void showWay();
    juce::String describeResult() const;

    // Playing the stretch, or the table swept through in its time, through the synth's output.
    enum Audition { nothing, theSample, theTable };
    void audition (Audition);
    void stopAudition();
    void forgetAuditions();
    void showAudition();

    WavefrontsProcessor& processor;
    int osc = 0, editing = -1;
    juce::ThreadPool pool { 1 };                    // loads and analyses in the background
    int loadWanted = 0, analysisWanted = 0;         // which load and analysis are wanted: older ones are ignored
    std::shared_ptr<std::atomic<int>> newestAnalysis = std::make_shared<std::atomic<int>> (0);    // so one that's waiting can tell it's not wanted
    std::shared_ptr<const SampleAnalysis::Audio> audio;
    bool resynthesising = true;                     // which way the table's made
    Resynthesis::Options options;                   // resynthesising: how it's cut, and the key if one's typed
    Resynthesis::Result resynthesis;                // resynthesising: what was made
    SampleAnalysis::Result result;                  // taking cycles: what was found
    std::vector<float> display;                     // the result's cycles, to draw as a table
    double rangeStart = 0.0, rangeEnd = 0.0;    // the stretch cycles are taken from, in seconds
    bool loading = false, analysing = false, resultIsCurrent = false;
    juce::String problem;
    Wavetables::Sampled original;                   // the table being made again, as it was
    bool nameIsTyped = false;                       // once it is, choosing another file leaves the name alone

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<Overview> overview;
    juce::TextButton chooseButton { "Choose file..." }, cancel { "Cancel" }, make { "Make table" };
    juce::TextButton resynthesisButton { "Resynthesis" }, cyclesButton { "Cycles" };
    juce::TextButton cutAuto { "Auto" }, cutPitch { "Pitch" }, cutSlices { "Slices" };
    juce::TextButton playSample { "Play sample" }, playTable { "Play table" };
    juce::Label startBox, endBox, keyBox;
    juce::TextEditor nameBox;
    juce::Slider waveforms;
    juce::Rectangle<int> titleArea, nameCaption, sourceArea, startCaption, endCaption, waveformsCaption, cutCaption, keyCaption,
                         pitchArea, tableArea, tableCaption;

    // What's playing, or being made to play, and the sounds made so far for the stretch as it is.
    int auditioning = nothing, auditionWanted = 0;
    bool auditionPending = false;
    std::shared_ptr<const std::vector<float>> sampleSound, tableSound;
    double soundRate = 0.0;                         // the output's sample rate they were made for

    /** Looks, a few times a second, for whether what was playing has finished. */
    struct Watch final : public juce::Timer
    {
        std::function<void()> look;
        void timerCallback() override   { if (look) look(); }
    } watch;
};
