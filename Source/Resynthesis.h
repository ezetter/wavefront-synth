#pragma once

#include "SampleAnalysis.h"
#include "Wavetables.h"

/** Turns a stretch of a sample into a wavetable that can play it back: not a handful of single cycles, as
    SampleAnalysis takes, but the table and the motion through it that come closest to the sample itself.

    A wavetable oscillator can only play one cycle after another, crossfading between the two frames either side of
    where it is in its table. So the sample is first followed cycle by cycle: its pitch is tracked all the way
    through (candidate periods wherever it repeats, the likeliest path through them, then each cycle lined up against
    the one before), and it's read at a set number of points in every cycle, however long each cycle is, so that
    every cycle lines up with every other. Its loudness is divided out, so the frames hold its tone and the loudness
    is kept beside them. (The loudness is averaged over a cycle or two, so that it moves slowly: one that wavered as
    fast as the sound itself would put into the frames, all the way up, what the sound never had.)

    Then the table's 128 frames are worked out all together, as the frames whose crossfades, played back in step
    with the sample, come nearest to it (a least-squares fit: every point of every cycle counts, not just a cycle here
    and there, and a cycle or so either side of the stretch counts too, so the table's end frames join on to what
    was there). How much of the sample that keeps goes by how many cycles it has:

    With no more than two cycles for every three frames (about 85), each cycle has a waveform to itself and every one
    is kept: the sample comes back all but exactly, up to 20 kHz.

    With more, they can still all be kept, several cycles to a waveform. Each waveform then has fewer points for each
    cycle, so the more cycles there are, the less of the top of the sound the waveforms hold, and what's above that
    is measured and kept as noise.

    With a great many, each frame is instead the best stand-in for the cycles around it: the frames are placed closer
    together where the tone changes fastest, each harmonic is brought back up to the strength it had (cycles that
    waver cancel a little when they're averaged), and the hiss between the harmonics, which no frame can hold, is
    kept as noise. Where a sound could go either way, it's made both ways and the closer one is kept: closer to the
    ear (see closeness), or where there's nothing in that, the one whose waveforms hold more of the sample.

    A sound with no pitch to follow is cut into slices instead, each one a "cycle". A short one's slices are as long
    as a waveform has points, so a note of its own key plays the sample's own points back, and it too comes back all
    but exactly. A longer one's slices are longer, so that they still all fit, which leaves the highest frequencies
    out of the frames, and those are kept as noise.

    What comes out is a table with a replay (see Replay): the tracks of position, pitch and loudness the frames were
    fitted against, and the noise. */
namespace Resynthesis
{
    /** The longest stretch it takes, in seconds. */
    inline constexpr double longestStretch = 60.0;

    /** How it's cut into the cycles that the table's waveforms are made from.
        closest: by its pitch if it has one, unless it has too many cycles to keep and slices come out closer.
        pitched: by its pitch if it has one, whatever comes of it.
        slices: into slices, whatever it sounds like. */
    enum class Way { closest, pitched, slices };

    struct Options
    {
        Way way = Way::closest;
        int rootNote = -1;              // the key that plays it as it was, or -1 for the one nearest its pitch
    };

    struct Result
    {
        Wavetables::Sampled table;      // its cycles, their heights and its replay, or no cycles if there was nothing to go by
        double pitch = 0.0;             // the pitch its key was taken from, in hertz, or 0 if it was cut into slices
        double cycles = 0.0;            // how many cycles (or slices) of the sample the table stands for
        bool whole = false;             // whether every one of them is kept, so it comes back all but exactly
        double held = 0.0;              // how high the waveforms go, in hertz: what's above is kept as noise
        double closeness = 0.0;         // how close its replay comes to the sample, from 0 to 1 (see closeness())
        double exact = 0.0;             // how much of the sample its waveforms alone hold, sample for sample, from 0 to 1
    };

    /** Makes a table from the stretch of a sample from start to end, in seconds. */
    Result analyse (const SampleAnalysis::Audio&, double start, double end, const Options& = {});

    /** A stretch of a sample as it's compared with a replay: at the sample rate the analysis works at (the sample's
        own, or a whole fraction of it for one above 50 kHz), which it gives, and with its loudest point at 1. */
    std::vector<float> stretchOf (const SampleAnalysis::Audio&, double start, double end, double& sampleRate);

    /** A sound at another sample rate, read between its samples as it would have been there, keeping only what the
        lower of the two rates can hold: for playing a stretch through an output running at some other rate. */
    std::vector<float> atRate (const std::vector<float>& sound, double from, double to);

    /** How alike two sounds are to the ear, from 0 (nothing alike) to 1 (the same): how far apart their loudness is in
        each band of frequency (a third of an octave wide) at each moment, added up over the whole sound, measured
        both finely in time and finely in pitch. Noise made afresh counts as the same noise, as it does to the ear,
        where comparing the two sample by sample would call it all wrong. */
    double closeness (const std::vector<float>& original, const std::vector<float>& copy, double sampleRate);
}
