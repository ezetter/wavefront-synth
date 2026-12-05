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
}
