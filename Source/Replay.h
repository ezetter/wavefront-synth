#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>
#include <memory>
#include <vector>

/** How a sample played, kept with the table resynthesised from it (see Resynthesis), so a note can play the table
    back as the sample sounded: where it was in the table, how loud it was and what pitch it was at, moment by moment,
    and the noise that its waveforms don't hold.

    The tracks have a point every step seconds, from the start of the stretch the table was made from to its end, and
    are read straight between their points. An oscillator's position is a place through that stretch: a note plays
    the table where the position track has it then, at the pitch the frequency track gives (the key that plays it as
    it was is rootNote), as loud as the level track says, and nothing moves it through the stretch but the position. The table's waveforms were worked out against exactly these tracks, read exactly this way, which is
    what lets a short sound come back all but sample for sample.

    The noise is what the waveforms leave out: the hiss and breath between a pitched sound's harmonics, and whatever
    of an unpitched one is too high for its waveforms to hold. It's kept as how much of it there is, in each of a few
    bands of frequency, a frame every noiseStep seconds, against the level track. A replay makes it afresh by shaping
    random noise to those bands, so it never repeats. */
struct Replay
{
    double length = 0.0;                // the stretch, in seconds
    double step = 0.0;                  // seconds between the tracks' points
    std::vector<float> position;        // through the table, from 0 to 1
    std::vector<float> frequency;       // in hertz
    std::vector<float> level;           // as a gain: the table at this level is the sample, peaking at 1

    int rootNote = 60;                  // the key that plays it as it was (60 is middle C)
    double centre = 261.6255653005986;  // its typical frequency, in hertz, which the frequency track moves about
    bool pitched = false;               // whether its waveforms are cycles of a pitch (rather than slices of a set length)

    // A pitched one's waveform is one cycle of the sound, all but always. But it may hold several (so that all of a
    // long sound's cycles fit in the table), or be one turn of something slower than the pitch that's heard (a bell's
    // partials). This is how many cycles of the pitch its key was taken from a waveform holds: a note playing the
    // table as any other, with no replay, goes through a waveform once in that many cycles of its own, to be in tune.
    int cycles = 1;

    static constexpr int numBands = 32;
    double noiseStep = 0.0;             // seconds between the noise's frames, or 0 if there's none to speak of
    std::vector<juce::uint8> noise;     // [frame][band]: 0 for none, else how much, a half decibel a step

    int numPoints() const noexcept          { return (int) position.size(); }
    int numNoiseFrames() const noexcept     { return noiseStep > 0.0 ? (int) noise.size() / numBands : 0; }
    bool hasNoise() const noexcept          { return numNoiseFrames() > 0; }

    /** Whether it holds tracks that can be played. */
    bool isValid() const noexcept
    {
        return length > 0.0 && step > 0.0 && position.size() >= 2 && frequency.size() == position.size()
            && level.size() == position.size() && centre > 0.0;
    }

    bool operator== (const Replay& other) const noexcept
    {
        return juce::exactlyEqual (length, other.length) && juce::exactlyEqual (step, other.step)
            && position == other.position && frequency == other.frequency && level == other.level
            && rootNote == other.rootNote && juce::exactlyEqual (centre, other.centre) && pitched == other.pitched
            && cycles == other.cycles
            && juce::exactlyEqual (noiseStep, other.noiseStep) && noise == other.noise;
    }

    //==================================================================================================================
    /** The tracks at a moment, read straight between their points, and held at either end. */
    struct Point
    {
        float position, level, frequency;
    };

    Point at (double seconds) const noexcept
    {
        const auto last = numPoints() - 1;
        const auto place = juce::jlimit (0.0, (double) last, seconds / step);
        const auto i = juce::jmin ((int) place, last - 1);
        const auto f = (float) (place - i);
        const auto read = [i, f] (const std::vector<float>& track)
        {
            return track[(size_t) i] + f * (track[(size_t) i + 1] - track[(size_t) i]);
        };

        return { read (position), read (level), read (frequency) };
    }

    float frequencyAt (double seconds) const noexcept
    {
        const auto last = numPoints() - 1;
        const auto place = juce::jlimit (0.0, (double) last, seconds / step);
        const auto i = juce::jmin ((int) place, last - 1);
        return frequency[(size_t) i] + (float) (place - i) * (frequency[(size_t) i + 1] - frequency[(size_t) i]);
    }

    /** The frequency a key stands for, in tune. */
    static double keyFrequency (int note) noexcept      { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

    /** The frequency of the key that plays it as it was. */
    double rootFrequency() const noexcept               { return keyFrequency (rootNote); }

    //==================================================================================================================
    // The noise's bands: evenly spaced by pitch from lowestBand to highestBand hertz. A band's figure is how much
    // noise there is at its middle, and between two bands' middles it's read straight across (by pitch).
    static constexpr double lowestBand = 50.0, highestBand = 20000.0;

    /** The middle of a band, in hertz. */
    static double bandFrequency (double band) noexcept
    {
        return lowestBand * std::pow (highestBand / lowestBand, band / (double) (numBands - 1));
    }

    /** Where a frequency falls among the bands' middles: 0 at the lowest, numBands - 1 at the highest, and beyond
        either for a frequency beyond them. */
    static double bandOf (double hertz) noexcept
    {
        return std::log (juce::jmax (1.0e-3, hertz) / lowestBand) / std::log (highestBand / lowestBand) * (double) (numBands - 1);
    }

    /** A band's figure for an amount of noise, as its power in each hertz against the waveforms' (which play at
        about 1), and back again. A half decibel a step up from -150 dB; 0 is none at all. */
    static juce::uint8 toNoiseStep (double powerPerHertz) noexcept
    {
        if (! (powerPerHertz > 1.0e-15))
            return 0;

        return (juce::uint8) juce::jlimit (1, 255, juce::roundToInt ((10.0 * std::log10 (powerPerHertz) + 150.0) * 2.0));
    }

    static double fromNoiseStep (double value) noexcept
    {
        return value <= 0.0 ? 0.0 : std::pow (10.0, (value * 0.5 - 150.0) / 10.0);
    }

    //==================================================================================================================
    /** Packed into XML for keeping with its table, and unpacked again (nothing if it isn't one). */
    std::unique_ptr<juce::XmlElement> toXml (const juce::String& tagName) const;
    static std::shared_ptr<const Replay> fromXml (const juce::XmlElement&);
};
