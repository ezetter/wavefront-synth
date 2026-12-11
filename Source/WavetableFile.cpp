#include "WavetableFile.h"

#include <juce_dsp/juce_dsp.h>

namespace
{
    // The longest a cycle in a wavetable file can be, and the most of them read.
    constexpr int longestFrame = 16384;

    juce::uint32 littleEndian32 (const char* bytes)
    {
        return juce::ByteOrder::littleEndianInt (bytes);
    }

    /** The frame size a WAV file's own chunk gives: Serum's "clm " chunk ("<!>2048 ..."), or Surge's "srge" (a
        version, then the frame size). 0 if it has neither. */
    int frameSizeFromChunks (const juce::MemoryBlock& header)
    {
        const auto* data = static_cast<const char*> (header.getData());
        const auto size = header.getSize();

        if (size < 12 || std::memcmp (data, "RIFF", 4) != 0 || std::memcmp (data + 8, "WAVE", 4) != 0)
            return 0;

        for (size_t at = 12; at + 8 <= size;)
        {
            const auto length = (size_t) littleEndian32 (data + at + 4);
            const auto* body = data + at + 8;
            const auto available = std::min (length, size - at - 8);

            if (std::memcmp (data + at, "clm ", 4) == 0 && available > 3 && std::memcmp (body, "<!>", 3) == 0)
                return juce::String (body + 3, std::min<size_t> (available - 3, 16)).getIntValue();

            if (std::memcmp (data + at, "srge", 4) == 0 && available >= 8)
                return (int) littleEndian32 (body + 4);

            // The sound itself comes last in these files, so there's nothing more to find past it.
            if (std::memcmp (data + at, "data", 4) == 0)
                break;

            at += 8 + length + (length & 1);
        }

        return 0;
    }

    /** A cycle of any length redrawn at the table's cycle length, through its harmonics (those it can hold). */
    Wavetables::Cycle redraw (const float* samples, int size)
    {
        constexpr auto cycleSize = Wavetables::cycleSize;
        const auto harmonics = juce::jmin (size / 2, cycleSize / 2) - 1;
        std::vector<std::complex<double>> spectrum ((size_t) harmonics + 1);

        if (juce::isPowerOfTwo (size))
        {
            juce::dsp::FFT fft (juce::roundToInt (std::log2 (size)));
            std::vector<juce::dsp::Complex<float>> in ((size_t) size), out ((size_t) size);
            for (int n = 0; n < size; ++n)
                in[(size_t) n] = { samples[n], 0.0f };

            fft.perform (in.data(), out.data(), false);
            for (int k = 1; k <= harmonics; ++k)
                spectrum[(size_t) k] = { out[(size_t) k].real(), out[(size_t) k].imag() };
        }
        else
        {
            for (int k = 1; k <= harmonics; ++k)
            {
                std::complex<double> sum;
                for (int n = 0; n < size; ++n)
                    sum += (double) samples[n] * std::polar (1.0, -juce::MathConstants<double>::twoPi * k * n / size);
                spectrum[(size_t) k] = sum;
            }
        }

        // Back again at the table's length, with no middle to sit about (as the table has none).
        juce::dsp::FFT inverse (juce::roundToInt (std::log2 (cycleSize)));
        std::vector<juce::dsp::Complex<float>> bins ((size_t) cycleSize), cycle ((size_t) cycleSize);
        const auto scale = 1.0 / size;

        for (int k = 1; k <= harmonics; ++k)
        {
            const auto value = spectrum[(size_t) k] * scale;
            bins[(size_t) k] = { (float) value.real(), (float) value.imag() };
            bins[(size_t) (cycleSize - k)] = { (float) value.real(), (float) -value.imag() };
        }

        inverse.perform (bins.data(), cycle.data(), true);

        Wavetables::Cycle result;
        for (int n = 0; n < cycleSize; ++n)
            result[(size_t) n] = cycle[(size_t) n].real();
        return result;
    }
}

namespace WavetableFile
{
    int frameSizeOf (const juce::MemoryBlock& header, juce::int64 numSamples)
    {
        if (numSamples <= 0)
            return 0;

        if (const auto stated = frameSizeFromChunks (header); stated >= 4 && stated <= longestFrame && numSamples % stated == 0)
            return stated;

        for (const auto size : { 2048, 1024, 4096, 512, 256 })
            if (numSamples >= size && numSamples % size == 0)
                return size;

        return numSamples <= 4096 ? (int) numSamples : 0;
    }

    Result read (const juce::File& file)
    {
        Result result;

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
        {
            result.error = "It isn't a sound file Wavefronts can read (WAV, AIFF or FLAC).";
            return result;
        }

        juce::MemoryBlock header;
        if (auto stream = file.createInputStream())
            stream->readIntoMemoryBlock (header, 1 << 16);

        const auto numSamples = reader->lengthInSamples;
        const auto frameSize = frameSizeOf (header, numSamples);

        if (frameSize == 0)
        {
            result.error = "Couldn't tell how long its cycles are: it isn't a whole number of 2048, 1024, 4096, 512 or 256 samples.";
            return result;
        }

        const auto frames = (int) (numSamples / frameSize);
        if (frames > 4096)
        {
            result.error = "It's too long to be a wavetable: " + juce::String (frames) + " cycles of " + juce::String (frameSize) + " samples.";
            return result;
        }

        // The first channel; a wavetable's are all alike.
        juce::AudioBuffer<float> sound (1, (int) numSamples);
        reader->read (&sound, 0, (int) numSamples, 0, true, false);

        const auto kept = juce::jmin (frames, Wavetables::mostCycles);
        auto& table = result.table;
        result.framesInFile = frames;

        for (int c = 0; c < kept; ++c)
        {
            const auto frame = kept == 1 ? 0 : juce::roundToInt ((double) c * (frames - 1) / (kept - 1));
            table.cycles.push_back (redraw (sound.getReadPointer (0, frame * frameSize), frameSize));
        }

        // As tall against each other as they were, the tallest peaking at 1.
        float peak = 0.0f;
        for (const auto& cycle : table.cycles)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (cycle.data(), (int) cycle.size());
            peak = juce::jmax (peak, range.getEnd(), -range.getStart());
        }

        if (peak < 1.0e-6f)
        {
            result.table.cycles.clear();
            result.error = "It's silent.";
            return result;
        }

        for (auto& cycle : table.cycles)
            juce::FloatVectorOperations::multiply (cycle.data(), 1.0f / peak, (int) cycle.size());

        table.source = file.getFullPathName();
        table.name = file.getFileNameWithoutExtension().trim().substring (0, Wavetables::longestName);
        table.frameSize = frameSize;
        return result;
    }
}
