#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

/** The built-in wavetables. Each one is a table of single-cycle frames that morph from one end of the table to the
    other, and each frame is kept at several band limits (one per octave) so high notes don't alias.
*/
namespace Wavetables
{
    constexpr int frameSize = 2048;                 // samples in one cycle, in the brightest band limit
    constexpr int numFrames = 128;                  // frames from one end of a table to the other
    constexpr int numLevels = 11;                   // band limits: 1024, 512, ... 1 harmonics
    constexpr int maxHarmonics = frameSize / 2;
    constexpr int displayPoints = 256;              // points per frame for drawing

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

    /** The names of the tables, in the order the shape parameters use. */
    const juce::StringArray& names();
    int numTables();

    /** One table: every frame at every band limit, plus a smooth copy of each frame for drawing. */
    struct Table
    {
        std::vector<float> samples;                 // [frame][level][levelSize (level) + 1]
        std::vector<float> display;                 // [frame][displayPoints], each frame peaks at about 1

        const float* frame (int level, int frameIndex) const noexcept
        {
            return samples.data() + (size_t) frameIndex * frameStride + (size_t) levelOffset (level);
        }

        const float* displayFrame (int frameIndex) const noexcept
        {
            return display.data() + (size_t) frameIndex * displayPoints;
        }
    };

    /** Every table, made the first time it's asked for and shared by every instance of the synth. */
    const Table& get (int index);

    /** Makes every table now, so the audio thread never has to. */
    void prepareAll();

    /** The band limit to play a note at this frequency with, at this sample rate, without aliasing. */
    int levelFor (double frequency, double sampleRate) noexcept;
}
