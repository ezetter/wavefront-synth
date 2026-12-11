#pragma once

#include "Wavetables.h"

#include <juce_audio_formats/juce_audio_formats.h>

/** Reading a wavetable made by another synth (Pigments, Serum, Vital, Surge and the like) from its file, as a table
    in a sample slot, frame by frame as it was made rather than resynthesised.

    Such a file is a sound file of single cycles, one after another, all the same length. Serum's and Surge's say how
    long (in a chunk of their own); any other is taken to have 2048 samples to a cycle, the usual length, or failing
    that 1024, 4096, 512 or 256, whichever divides it evenly, and a file no longer than 4096 samples that none do is
    taken as one cycle. Each cycle is redrawn at the table's own cycle length, keeping every harmonic it can hold (up
    to 511), and a file with more than 128 cycles keeps 128 spread evenly through it; the table then crossfades from
    each to the next, as it does for cycles taken from a sample. The cycles keep their heights against each other. */
namespace WavetableFile
{
    /** The file types it can read. */
    inline const char* const filePatterns = "*.wav;*.aif;*.aiff;*.flac";

    struct Result
    {
        Wavetables::Sampled table;      // named after the file, with frameSize set; no cycles if it couldn't be read
        int framesInFile = 0;
        juce::String error;             // why it couldn't be read, if it couldn't
    };

    /** Reads a wavetable file. */
    Result read (const juce::File&);

    /** How many samples each cycle has in a wavetable file of this many samples, going by a Serum or Surge chunk's
        if it has one (pass the file's first bytes), or else by what divides it evenly; 0 if it can't tell. */
    int frameSizeOf (const juce::MemoryBlock& header, juce::int64 numSamples);
}
