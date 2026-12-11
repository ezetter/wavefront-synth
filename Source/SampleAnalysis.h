#pragma once

#include "Wavetables.h"

#include <juce_audio_formats/juce_audio_formats.h>

/** Turns a sample into a wavetable: single cycles of it, taken evenly through a stretch of it.

    Finding a cycle needs the sample's pitch. Its period is found where it repeats best (as the YIN pitch detector
    does), first over the whole stretch, to settle which octave it's in, and then at each place a cycle's taken,
    close to that, so a pitch that drifts or wavers is followed. A sound with no steady pitch, such as noise or a
    drum, is cut into slices of a set length instead.

    Each cycle is resampled to Wavetables::cycleSize points, keeping only the harmonics that fit, and bent so its end
    meets its start, so it loops without a click. Then it's turned so its fundamental starts at the same point of its
    wave as every other cycle's: otherwise neighbouring cycles, crossfaded, would partly cancel out. */
namespace SampleAnalysis
{
    /** A sample, mixed down to mono. */
    struct Audio
    {
        std::vector<float> samples;
        double sampleRate = 44100.0;
        juce::File file;

        double getLength() const noexcept   { return (double) samples.size() / sampleRate; }
    };

    /** The longest stretch of a file read: anything after it is left out. */
    inline constexpr double longestSeconds = 600.0;

    /** Reads a sound file (WAV, AIFF, FLAC, Ogg, MP3 and whatever else the system reads). Gives nothing, with why
        in error, if it can't. */
    std::optional<Audio> load (const juce::File&, juce::String& error);

    /** The file types load reads, as a wildcard for choosing one. */
    juce::String getWildcard();

    struct Result
    {
        std::vector<Wavetables::Cycle> cycles;
        std::vector<double> positions;          // where each cycle was taken from, in seconds
        double pitch = 0.0;                     // the typical pitch found, in hertz, or 0 if none was steady
    };

    /** Takes count cycles (1 to 256) evenly from start to end (in seconds): the first at the start, the last ending
        at the end. */
    Result analyse (const Audio&, double start, double end, int count);

    /** A pitch's name, such as "A3", with how far off it is in cents if that's more than a few. */
    juce::String describePitch (double hertz);
}
