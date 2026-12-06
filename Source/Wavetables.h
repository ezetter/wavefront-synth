#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

/** The built-in wavetables, in categories. Each one is a table of single-cycle frames that morph from one end of the
    table to the other, and each frame is kept at several band limits (one per octave) so high notes don't alias.

    A table's full sound data is made the first time it's needed and kept from then on, as there are too many tables
    to make them all up front. Every table also has a small preview, for showing it before it's chosen.
*/
namespace Wavetables
{
    constexpr int frameSize = 2048;                 // samples in one cycle, in the brightest band limit
    constexpr int numFrames = 128;                  // frames from one end of a table to the other
    constexpr int numLevels = 11;                   // band limits: 1024, 512, ... 1 harmonics
    constexpr int maxHarmonics = frameSize / 2;
    constexpr int displayPoints = 256;              // points per frame for drawing
    constexpr int previewFrames = 32;               // frames in a preview

    /** Samples in one cycle at a band limit. Duller band limits need fewer, down to a floor that keeps reading
        between samples smooth. */
    constexpr int levelSize (int level)             { return juce::jmax (256, frameSize >> level); }

    /** Where a band limit's cycle starts within a frame's samples. Each cycle has one extra sample at its end,
        repeating its first, for reading between the last sample and the first. */
    constexpr int levelOffset (int level)
    {
        int offset = 0;
        for (int l = 0; l < level; ++l)
            offset += levelSize (l) + 1;
        return offset;
    }

    constexpr int frameStride = levelOffset (numLevels);   // samples in one frame, across every band limit

    /** The names of the tables, in the order the shape parameters use: category by category. */
    const juce::StringArray& names();
    int numTables();
    int indexOf (const juce::String& name);

    /** The categories, in order, and which one each table is in. */
    const juce::StringArray& categories();
    int categoryOf (int table);
    juce::Array<int> tablesIn (int category);

    /** Frames to draw: each is displayPoints values, peaking at about 1. */
    struct Frames
    {
        const float* data = nullptr;
        int count = 0;

        const float* frame (int index) const noexcept   { return data + (size_t) index * displayPoints; }
    };

    /** One table: every frame at every band limit, plus a smooth copy of each frame for drawing. */
    struct Table
    {
        std::vector<float> samples;                 // [frame][level][levelSize (level) + 1]
        std::vector<float> display;                 // [frame][displayPoints]

        const float* frame (int level, int frameIndex) const noexcept
        {
            return samples.data() + (size_t) frameIndex * frameStride + (size_t) levelOffset (level);
        }

        Frames frames() const noexcept              { return { display.data(), numFrames }; }
    };

    /** A table, made now if it hasn't been yet (which takes a moment), and kept for as long as the synth runs. */
    const Table& get (int index);

    /** A table if it has been made, or nullptr if not. Never waits, so the audio thread can use it. */
    const Table* tryGet (int index) noexcept;

    /** A small, rough picture of a table, previewFrames frames long. All the previews are made the first time
        one is asked for. */
    Frames preview (int index);

    /** The band limit to play a note at this frequency with, at this sample rate, without aliasing. */
    int levelFor (double frequency, double sampleRate) noexcept;

    //==================================================================================================================
    /** Tables drawn by hand, kept in the Custom category, after every built-in table: Custom 1 to Custom 16. Each is
        drawn as a few curves, each one cycle of a wave, spread evenly through the table from its first frame to its
        last, and the frames between them crossfade from one curve to the next. A slot that hasn't been drawn yet is
        silent and isn't shown. What's drawn is kept in a file, for every sound and every instance of the synth. */
    constexpr int numCustom = 16;
    constexpr int curvePoints = 256;                // points across one cycle of a drawn curve
    constexpr int fewestCurves = 2, mostCurves = 32;

    /** One drawn cycle, each point from -1 to 1. Point 0 is both ends of the cycle, so a wave always joins up. */
    using Curve = std::array<float, curvePoints>;

    /** The index of Custom 1, which is also how many built-in tables there are. */
    int firstCustom();
    bool isCustom (int index);

    /** Whether a custom slot has been drawn. */
    bool isDrawn (int index);

    /** The curves a custom slot was drawn with, or none if it hasn't been. */
    std::vector<Curve> curvesOf (int index);

    /** Makes a table from curves (2 to 32) in the first custom slot not yet drawn, saves it, and gives its index,
        or -1 if every slot's been drawn. */
    int addCustom (const std::vector<Curve>& curves);

    /** Draws a drawn table again with new curves, keeping its slot. Notes playing it change to the new one. Gives
        false if the slot hasn't been drawn or there are too few or too many curves. */
    bool replaceCustom (int index, const std::vector<Curve>& curves);

    /** Deletes a drawn table: its slot goes silent and free to draw in again. */
    void deleteCustom (int index);

    /** Brings back a drawn table a sound was saved with, and gives the index it's at now: the slot it was saved in,
        if that holds the same curves or nothing; otherwise whichever slot already holds the same curves; otherwise
        the first free slot. Gives -1 if it's nowhere and every slot's been drawn. */
    int restoreCustom (int savedIndex, const std::vector<Curve>& curves);

    //==================================================================================================================
    /** Tables made from samples, kept in the Sample category, after the drawn ones: Sample 1 to Sample 16. Each is a
        few single cycles (1 to 128) taken from a sample, spread evenly through the table from its first frame to its
        last, and the frames between them crossfade from one to the next. A slot that hasn't been loaded is silent
        and isn't shown. Like the drawn tables, they're kept in a file for every sound and every instance of the
        synth, and a sound saved with one brings it along. */
    constexpr int numSampled = 16;
    constexpr int cycleSize = 1024;                 // points in one cycle taken from a sample: up to 511 harmonics
    constexpr int mostCycles = 128;

    /** One cycle taken from a sample, peaking at no more than 1. */
    using Cycle = std::array<float, cycleSize>;

    /** A table made from a sample: its cycles, and where they came from, so it can be loaded again to change it. */
    struct Sampled
    {
        std::vector<Cycle> cycles;
        juce::String source;                        // the sample's file
        double start = 0.0, end = 0.0;              // the stretch of it the cycles were taken from, in seconds
        juce::String name;                          // what it's called, or empty to go by its slot's name

        bool operator== (const Sampled& other) const   { return cycles == other.cycles; }
    };

    int firstSampled();
    bool isSampled (int index);

    /** Whether a sample slot holds a table. */
    bool isLoaded (int index);

    /** A table's name as it's shown: one made from a sample by the name it was given, if it was, and every other by
        its place in names(). */
    juce::String nameOf (int index);

    /** The longest name a table made from a sample can have. */
    constexpr int longestName = 40;

    /** A sample slot's table, or one with no cycles if it hasn't been loaded. */
    Sampled sampledOf (int index);

    /** Keeps a table made from a sample in the first free sample slot, and gives its index, or -1 if all are taken. */
    int addSampled (const Sampled&);

    /** Makes a loaded sample slot's table again from new cycles, keeping its slot. */
    bool replaceSampled (int index, const Sampled&);

    /** Deletes a table made from a sample (or a drawn one): its slot goes silent and free again. */
    void deleteSampled (int index);

    /** Brings back a table made from a sample that a sound was saved with, as restoreCustom does for drawn ones. */
    int restoreSampled (int savedIndex, const Sampled&);

    /** A table made from a sample, packed into XML for saving with a sound, and unpacked again (with no cycles if
        it isn't one). */
    std::unique_ptr<juce::XmlElement> sampledToXml (const Sampled&, const juce::String& tagName);
    Sampled sampledFromXml (const juce::XmlElement&);

    /** Keeps the sample tables in this file rather than the usual one (for the tests). */
    void useSampledFile (const juce::File&);

    /** Curves that make a copy of any table, built-in or drawn, to draw on: frames taken evenly through it from its
        first to its last, each one cycle of curvePoints points (its frame with up to 128 harmonics, as many as a
        curve holds), scaled down only if it would go past -1 to 1. With a count of 0, it's the fewest curves (from 2
        to 32) whose crossfades come within 10% of every frame of the table, or 32 for a table that changes too much
        along its length for any fewer, such as the sync sweeps, whose waves slide sideways as they go. A drawn table gives back its own curves when no count's asked for. */
    std::vector<Curve> curvesFrom (int index, int count = 0);

    /** How closely curves crossfaded through a table come to its frames: how far off they are on average, against
        how loud the table is, so 0 is exact. */
    float curveError (int index, const std::vector<Curve>& curves);

    /** Curves packed into text, for saving with a sound, and unpacked again (none if the text isn't curves). */
    juce::String curvesToText (const std::vector<Curve>&);
    std::vector<Curve> curvesFromText (const juce::String&);

    /** Counts changes to the drawn tables and those made from samples, so a screen showing them can tell when to
        look again. */
    int customVersion();

    /** Keeps the custom tables in this file rather than the usual one (for the tests). Call before anything else. */
    void useCustomFile (const juce::File&);
}
