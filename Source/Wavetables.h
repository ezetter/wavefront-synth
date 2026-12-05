#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

/** The built-in wavetables. Each one is a table of single-cycle frames that morph from one end of the table to the
    other, and each frame is kept at several band limits (one per octave) so high notes don't alias.
*/
namespace Wavetables
{
    constexpr int frameSize = 2048;                 // samples in one cycle
    constexpr int numFrames = 32;                   // frames from one end of a table to the other
    constexpr int numLevels = 11;                   // band limits: 1024, 512, ... 1 harmonics
    constexpr int maxHarmonics = frameSize / 2;
    constexpr int displayPoints = 256;              // points per frame for drawing

    /** The names of the tables, in the order the shape parameters use. */
    const juce::StringArray& names();
    int numTables();

    /** One table: every frame at every band limit, plus a smooth copy of each frame for drawing. */
    struct Table
    {
        // samples[level][frame] holds frameSize + 1 samples; the last repeats the first, for interpolation.
        std::vector<float> samples;
        std::vector<float> display;                 // [frame][displayPoints], each frame peaks at 1

        const float* frame (int level, int frameIndex) const noexcept
        {
            return samples.data() + ((size_t) level * numFrames + (size_t) frameIndex) * (frameSize + 1);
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
