#pragma once

#include "SampleAnalysis.h"
#include "Wavetables.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Makes a wavetable from a sample, over the Oscillators screen. Choose a sound file (or drop one on it), and it shows
    the whole sample; the stretch to take cycles from is shaded, between two markers that drag, and its start and end
    can be typed in seconds too. Waveforms says how many cycles to take, 1 to 128, evenly through that stretch: a
    line marks each one on the sample. The table they make shows below, crossfading from each cycle to the next,
    along with the pitch the cycles were found at (or, for a sound with no steady pitch, that it's cut into slices).

    Make table keeps it in the Sample category (or, when a table made from a sample is being made again, in its
    place) by the name typed for it, the file's own unless another's typed, and chooses it for the oscillator; Cancel
    leaves everything as it was. A table whose sample can't be found can still be renamed. The analysis runs in the background
    as things change, so dragging stays smooth even with a long sample. */
class SampleLoader final : public juce::Component,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    SampleLoader();
    ~SampleLoader() override;

    /** Opens for an oscillator (0 or 1), straight away asking for a file. Cancelling that closes the loader. */
    void start (int osc);

    /** Opens a table made from a sample to make it again, from the same file, stretch and number of waveforms. If the
        file has gone, says so and asks for another. */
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

    int osc = 0, editing = -1;
    juce::ThreadPool pool { 1 };                    // loads and analyses in the background
    int loadWanted = 0, analysisWanted = 0;         // which load and analysis are wanted: older ones are ignored
    std::shared_ptr<const SampleAnalysis::Audio> audio;
    SampleAnalysis::Result result;
    std::vector<float> display;                     // the result's cycles, to draw as a table
    double rangeStart = 0.0, rangeEnd = 0.0;    // the stretch cycles are taken from, in seconds
    bool loading = false, analysing = false, resultIsCurrent = false;
    juce::String problem;
    Wavetables::Sampled original;                   // the table being made again, as it was
    bool nameIsTyped = false;                       // once it is, choosing another file leaves the name alone

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<Overview> overview;
    juce::TextButton chooseButton { "Choose file..." }, cancel { "Cancel" }, make { "Make table" };
    juce::Label startBox, endBox;
    juce::TextEditor nameBox;
    juce::Slider waveforms;
    juce::Rectangle<int> titleArea, nameCaption, sourceArea, startCaption, endCaption, waveformsCaption, pitchArea, tableArea, tableCaption;
};
