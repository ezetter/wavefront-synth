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
        processor.setParameterValue (ParamIDs::level2, 0.0f);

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

    /** With every effect on, a note stays finite and in range, and the reverb rings on after it ends. */
    void checkEffects()
    {
        WavefrontsProcessor processor;
        processor.prepareToPlay (48000.0, 512);

        for (auto* id : { ParamIDs::chorusOn, ParamIDs::delayOn, ParamIDs::reverbOn })
            processor.setParameterValue (id, 1.0f);

        processor.setReverbRoom (5);
        processor.setParameterValue (ParamIDs::chorusMix2, 0.0f);   // the oscillators mixed differently

        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);

        float loudest = 0.0f, tail = 0.0f;
        bool finite = true;

        for (int block = 0; block < 300; ++block)
        {
            if (block == 50)
                midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);

            processor.processBlock (buffer, midi);
            midi.clear();

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < 512; ++i)
                    finite = finite && std::isfinite (buffer.getSample (channel, i));

            loudest = juce::jmax (loudest, buffer.getMagnitude (0, 512));

            if (block >= 120)   // over half a second after the note's release has ended
                tail = juce::jmax (tail, buffer.getMagnitude (0, 512));
        }

        check (finite, "with effects on, the output has a sample that isn't a number");
        check (loudest > 0.01f && loudest < 1.5f, "with effects on, a note peaks at " + juce::String (loudest));
        check (tail > 1.0e-4f, "the reverb doesn't ring on after the note");
        std::cout << "Effects: peak " << loudest << ", tail " << tail << "\n";
    }

    /** Each oscillator's mix of an effect applies to it alone: oscillator 2 sounding alone, with the reverb all on
        oscillator 1, plays dry, so it stops dead after its note. */
    void checkSeparateMixes()
    {
        const auto tailWith = [] (float mix2)
        {
            // Set before preparing, so oscillator 1's level starts at nothing rather than gliding down to it.
            WavefrontsProcessor processor;
            processor.setParameterValue (ParamIDs::level1, 0.0f);
            processor.setParameterValue (ParamIDs::reverbOn, 1.0f);
            processor.setParameterValue (ParamIDs::reverbMix1, 1.0f);
            processor.setParameterValue (ParamIDs::reverbMix2, mix2);
            processor.prepareToPlay (48000.0, 512);

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            float tail = 0.0f;

            for (int block = 0; block < 200; ++block)
            {
                if (block == 30)
                    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);

                processor.processBlock (buffer, midi);
                midi.clear();

                if (block >= 100)
                    tail = juce::jmax (tail, buffer.getMagnitude (0, 512));
            }

            return tail;
        };

        const auto dry = tailWith (0.0f), wet = tailWith (1.0f);
        check (dry < 1.0e-6f, "oscillator 2 rings on in oscillator 1's reverb, at " + juce::String (dry));
        check (wet > 1.0e-4f, "oscillator 2's own reverb mix doesn't ring on");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    checkPlaying();
    checkEffects();
    checkSeparateMixes();
    checkTables();

    std::cout << (failures == 0 ? "All checks passed\n" : juce::String (failures) + " checks failed\n");
    return failures == 0 ? 0 : 1;
}
