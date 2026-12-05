// Checks the wavetables and the synth's output without opening a window. Run it after building:
//     build/WavefrontsTests

#include "../Source/PluginProcessor.h"
#include "../Source/Wavetables.h"

#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        if (! ok)
        {
            ++failures;
            std::cout << "FAILED: " << what << "\n";
        }
    }

    float rms (const float* samples, int size)
    {
        double sum = 0.0;
        for (int i = 0; i < size; ++i)
            sum += samples[i] * samples[i];
        return (float) std::sqrt (sum / size);
    }

    /** Every table: finite, peaking at 1 in its brightest band limit, and at the same level in every band limit. */
    void checkTables()
    {
        double slowest = 0.0;
        juce::String slowestName;

        for (int t = 0; t < Wavetables::numTables(); ++t)
        {
            const auto name = Wavetables::names()[t];
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto& table = Wavetables::get (t);
            const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;

            if (elapsed > slowest)
            {
                slowest = elapsed;
                slowestName = name;
            }

            for (int f = 0; f < Wavetables::numFrames; f += 9)
            {
                for (int level = 0; level < Wavetables::numLevels; ++level)
                {
                    const auto* samples = table.frame (level, f);
                    const auto size = Wavetables::levelSize (level);

                    for (int i = 0; i <= size; ++i)
                        if (! std::isfinite (samples[i]))
                        {
                            check (false, name + ": a sample isn't a number");
                            return;
                        }
                }

                const auto* brightest = table.frame (0, f);
                const auto range = juce::FloatVectorOperations::findMinAndMax (brightest, Wavetables::frameSize);
                const auto peak = juce::jmax (range.getEnd(), -range.getStart());
                check (peak == 0.0f || std::abs (peak - 1.0f) < 0.01f, name + ": frame " + juce::String (f) + " peaks at " + juce::String (peak));

                // Band limits 0 and 4 should have the same level, give or take the harmonics band limit 4 drops.
                const auto loud = rms (table.frame (0, f), Wavetables::levelSize (0));
                const auto dull = rms (table.frame (4, f), Wavetables::levelSize (4));
                check (dull <= loud * 1.05f + 1.0e-6f && (loud < 1.0e-6f || dull > loud * 0.3f),
                       name + ": band limit 4 is at " + juce::String (dull / loud) + " of band limit 0's level");
            }
        }

        std::cout << Wavetables::numTables() << " tables in " << Wavetables::categories().size() << " categories; slowest to make: "
                  << slowestName << ", " << juce::roundToInt (slowest) << " ms\n";
    }

    /** The synth plays a note from a newly chosen table once it has been made, without the audio waiting for it. */
    void checkPlaying()
    {
        WavefrontsProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        processor.setParameterValue (ParamIDs::shape1, (float) Wavetables::indexOf ("Glass"));
        processor.setParameterValue (ParamIDs::mix, 0.0f);

        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);

        float loudest = 0.0f;
        bool finite = true;

        for (int block = 0; block < 100; ++block)
        {
            processor.processBlock (buffer, midi);
            midi.clear();
            loudest = juce::jmax (loudest, buffer.getMagnitude (0, 512));

            for (int i = 0; i < 512; ++i)
                finite = finite && std::isfinite (buffer.getSample (0, i));

            juce::Thread::sleep (2);
        }

        check (finite, "the output has a sample that isn't a number");
        check (loudest > 0.01f && loudest < 1.0f, "a note peaks at " + juce::String (loudest));
        check (Wavetables::tryGet (Wavetables::indexOf ("Glass")) != nullptr, "the newly chosen table was never made");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    checkPlaying();
    checkTables();

    std::cout << (failures == 0 ? "All checks passed\n" : juce::String (failures) + " checks failed\n");
    return failures == 0 ? 0 : 1;
}
