// Checks the wavetables and the synth's output without opening a window. Run it after building:
//     build/WavefrontsTests

#include "../Source/Tuning.h"
#include "../Source/FactoryPresets.h"
#include "../Source/Favorites.h"
#include "../Source/FiltersPage.h"
#include "../Source/ModulationEditor.h"
#include "../Source/PresetBar.h"
#include "../Source/Replaying.h"
#include "../Source/Resynthesis.h"
#include "../Source/SampleAnalysis.h"
#include "../Source/PluginProcessor.h"
#include "../Source/TableDrawer.h"
#include "../Source/Wavetables.h"
#include "../Source/WavetableFile.h"

#include <iostream>
#include <map>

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

    /** The level of a band limit as it's heard. A table resynthesised from a sample is read along a curve that passes
        not through the points it keeps but through a sixth of the one before, two thirds of that one and a sixth of
        the next (see Wavetables::readFine); any other is read straight between its points. */
    float heardRms (const Wavetables::Table& table, int level, int frame)
    {
        const auto* samples = table.frame (level, frame);
        const auto size = Wavetables::levelSize (level);

        if (table.highest.empty())
            return rms (samples, size);

        double sum = 0.0;
        for (int i = 0; i < size; ++i)
        {
            const auto heard = (samples[(i + size - 1) % size] + 4.0 * samples[i] + samples[(i + 1) % size]) / 6.0;
            sum += heard * heard;
        }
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
                // One resynthesised from a sample keeps its frames at their own heights.
                check (peak == 0.0f || std::abs (peak - 1.0f) < 0.01f || (Wavetables::replayOf (t) != nullptr && peak < 8.0f), name + ": frame " + juce::String (f) + " peaks at " + juce::String (peak));

                // Band limits 0 and 4 should have the same level, give or take the harmonics band limit 4 drops.
                const auto loud = heardRms (table, 0, f);
                const auto dull = heardRms (table, 4, f);
                check (dull <= loud * 1.05f + 1.0e-6f && (loud < 1.0e-6f || dull > loud * 0.3f),
                       name + ": band limit 4 is at " + juce::String (dull / loud) + " of band limit 0's level");
            }
        }

        std::cout << Wavetables::firstCustom() << " built-in tables in " << Wavetables::categories().size() - 1 << " categories; slowest to make: "
                  << slowestName << ", " << juce::roundToInt (slowest) << " ms\n";
    }

    static float peakOf (const Wavetables::Table& table)
    {
        float peak = 0.0f;
        for (int f = 0; f < Wavetables::numFrames; ++f)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (table.frame (0, f), Wavetables::frameSize);
            peak = juce::jmax (peak, range.getEnd(), -range.getStart());
        }
        return peak;
    }

    void checkCustom (const juce::File& file)
    {
        using namespace Wavetables;
        const auto category = categories().indexOf ("Custom");
        check (category >= 0 && tablesIn (category).isEmpty(), "the Custom category isn't there, or isn't empty to begin with");

        // A sine drawn first and a square drawn last.
        Curve sineCurve {}, squareCurve {};
        for (int i = 0; i < curvePoints; ++i)
        {
            sineCurve[(size_t) i] = (float) std::sin (juce::MathConstants<double>::twoPi * i / curvePoints);
            squareCurve[(size_t) i] = i < curvePoints / 2 ? 0.8f : -0.8f;
        }

        const auto index = addCustom ({ sineCurve, squareCurve });
        check (index == firstCustom() && isDrawn (index), "a drawn table didn't go in Custom 1");
        check (tablesIn (category) == juce::Array<int> { index }, "Custom doesn't show just the drawn table");

        // The first frame's a sine (nothing past its fundamental) and the last's a square (strong odd harmonics):
        // compare how far each strays from a pure sine.
        const auto straysFromSine = [&] (int frame)
        {
            const auto* samples = get (index).frame (0, frame);
            float most = 0.0f;
            for (int i = 0; i < frameSize; ++i)
                most = juce::jmax (most, std::abs (samples[i] - (float) std::sin (juce::MathConstants<double>::twoPi * i / frameSize)));
            return most;
        };
        check (straysFromSine (0) < 0.02f, "the first frame isn't the first curve drawn: " + juce::String (straysFromSine (0)));
        check (straysFromSine (numFrames - 1) > 0.2f, "the last frame is still a sine");
        check (straysFromSine (numFrames / 2) > straysFromSine (0) && straysFromSine (numFrames / 2) < straysFromSine (numFrames - 1),
               "the middle frames don't crossfade between the curves");

        // Kept in the file, and loaded from it again.
        useCustomFile (file);
        const auto loaded = curvesOf (index);
        check (loaded.size() == 2 && loaded[0] == sineCurve && loaded[1] == squareCurve, "a drawn table wasn't saved and loaded again");

        // Saved with a sound: the curves come back with it.
        {
            WavefrontsProcessor saver;
            saver.setParameterValue (ParamIDs::shape1, (float) index);
            juce::MemoryBlock state;
            saver.getStateInformation (state);

            const auto load = []  (const juce::MemoryBlock& block)
            {
                auto loader = std::make_unique<WavefrontsProcessor>();
                loader->setStateInformation (block.getData(), (int) block.getSize());
                return (int) loader->parameters.getRawParameterValue (ParamIDs::shape1)->load();
            };

            // On a machine without it, it goes back in its own slot.
            deleteCustom (index);
            check (load (state) == index && curvesOf (index) == std::vector<Curve> { sineCurve, squareCurve },
                   "a sound didn't bring its drawn table back to its slot");

            // Where the slot's since been drawn over, it comes back in a free slot, and the sound plays it there.
            replaceCustom (index, { squareCurve, squareCurve });
            const auto moved = load (state);
            check (moved != index && isDrawn (moved) && curvesOf (moved) == std::vector<Curve> { sineCurve, squareCurve },
                   "a sound whose drawn table was drawn over didn't get its own back");

            // Loaded again, it finds that copy rather than making another.
            const auto drawnBefore = tablesIn (category).size();
            check (load (state) == moved && tablesIn (category).size() == drawnBefore, "loading a sound twice copied its table twice");

            deleteCustom (moved);
            replaceCustom (index, { sineCurve, squareCurve });
        }

        // Sixteen at most.
        for (int i = 1; i < numCustom; ++i)
            addCustom ({ squareCurve, sineCurve });
        check (addCustom ({ sineCurve, sineCurve }) == -1, "a 17th table went somewhere");
        check (tablesIn (category).size() == numCustom, "not every drawn table shows");

        // Drawn again: the slot keeps its place, and its table changes to the new curves.
        check (replaceCustom (index, { squareCurve, squareCurve, sineCurve }), "a drawn table couldn't be drawn again");
        check (curvesOf (index).size() == 3 && straysFromSine (0) > 0.2f && straysFromSine (numFrames - 1) < 0.02f,
               "drawing a table again didn't change it");
        check (! replaceCustom (firstCustom() - 1, { sineCurve, sineCurve }), "a built-in table was drawn over");

        // Deleted: the slot's silent and hidden, and the next table drawn goes in it.
        const auto third = firstCustom() + 2;
        deleteCustom (third);
        check (! isDrawn (third) && ! tablesIn (category).contains (third), "a deleted table still shows");
        check (peakOf (get (third)) == 0.0f, "a deleted table still sounds");
        check (addCustom ({ sineCurve, squareCurve }) == third, "a new table didn't take the deleted one's place");

        useCustomFile (file);
        check (curvesOf (index).size() == 3 && isDrawn (third), "drawing again and deleting weren't saved");
    }

    void checkPointLines()
    {
        using Wavetables::Curve;
        Curve before {}, curve {};
        before.fill (0.3f);

        // Straight: joined in straight lines, and nothing past the last point changes.
        PointLines::draw (curve, before, { { 0.0f, 0.0f }, { 64.0f, 1.0f }, { 128.0f, -1.0f } }, false, false);
        check (std::abs (curve[32] - 0.5f) < 1.0e-5f && std::abs (curve[64] - 1.0f) < 1.0e-5f && std::abs (curve[96]) < 1.0e-5f
                   && std::abs (curve[128] + 1.0f) < 1.0e-5f, "straight lines don't run between the points");
        check (juce::exactlyEqual (curve[200], 0.3f), "a straight line changed the curve past its last point");

        // Begun on the curve: what's before the first point stays as it was.
        Curve sine {};
        for (int i = 0; i < Wavetables::curvePoints; ++i)
            sine[(size_t) i] = (float) std::sin (juce::MathConstants<double>::twoPi * i / Wavetables::curvePoints);
        PointLines::draw (curve, sine, { { 64.0f, PointLines::valueAt (sine, 64.0f) }, { 128.0f, 0.5f } }, true, true);
        check (std::equal (curve.begin(), curve.begin() + 64, sine.begin()), "a line begun on the curve changed what's before it");
        check (std::abs (curve[128] - 0.5f) < 1.0e-3f, "a curved line didn't reach its last point");

        // Curved: through every point, bowing out between them, never past -1 to 1, and without jumps.
        PointLines::draw (curve, before, { { 0.0f, 0.0f }, { 64.0f, 0.8f }, { 128.0f, 0.0f }, { 192.0f, -0.8f }, { 256.0f, 0.0f } }, true, false);
        check (std::abs (curve[64] - 0.8f) < 1.0e-3f && std::abs (curve[192] + 0.8f) < 1.0e-3f, "a curved line misses its points");
        check (curve[32] > 0.45f && curve[160] < -0.45f, "a curved line is no rounder than a straight one: " + juce::String (curve[32]));

        float biggestStep = 0.0f, mostOut = 0.0f;
        for (int i = 0; i < Wavetables::curvePoints; ++i)
        {
            biggestStep = juce::jmax (biggestStep, std::abs (curve[(size_t) ((i + 1) % Wavetables::curvePoints)] - curve[(size_t) i]));
            mostOut = juce::jmax (mostOut, std::abs (curve[(size_t) i]));
        }
        check (biggestStep < 0.05f && mostOut <= 1.0f, "a curved line jumps, by " + juce::String (biggestStep));

        // A line to the far end moves the near end with it.
        PointLines::draw (curve, before, { { 128.0f, 0.0f }, { 256.0f, 0.7f } }, false, false);
        check (std::abs (curve[0] - 0.7f) < 1.0e-5f, "a line to the far end didn't move the near end");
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

    /** Each effect's master mix: each oscillator's mix is a share of it, so a master at 50% and an oscillator at 50%
        sound as a master at 100% and an oscillator at 25% do, and a master at 0 leaves every oscillator dry. They
        start at 50% master and every oscillator at 100%, and a sound saved before there were masters loads with them
        at 100%, so it sounds as it did. */
    void checkMasterMixes()
    {
        const auto tailWith = [] (float master, float mix)
        {
            WavefrontsProcessor processor;
            processor.setParameterValue (ParamIDs::reverbOn, 1.0f);
            processor.setParameterValue (ParamIDs::reverbMaster, master);
            processor.setParameterValue (ParamIDs::reverbMix1, mix);
            processor.setParameterValue (ParamIDs::reverbMix2, mix);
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

        const auto half = tailWith (0.5f, 0.5f), quarter = tailWith (1.0f, 0.25f), full = tailWith (1.0f, 1.0f);
        check (quarter > 1.0e-4f && std::abs (half - quarter) < quarter * 0.01f,
               "50% of a 50% master rang at " + juce::String (half) + ", not as 25% did, at " + juce::String (quarter));
        check (half < full * 0.9f, "a 50% master didn't turn the reverb down");
        check (tailWith (0.0f, 1.0f) < 1.0e-6f, "a master at 0 left an oscillator ringing on");

        WavefrontsProcessor processor;
        const auto valueOf = [&] (const juce::String& id) { return processor.parameters.getRawParameterValue (id)->load(); };
        auto starts = true;
        for (const auto* master : { ParamIDs::chorusMaster, ParamIDs::delayMaster, ParamIDs::reverbMaster })
            starts = starts && std::abs (valueOf (master) - 0.5f) < 1.0e-6f;
        for (int osc = 0; osc < numOscillators; ++osc)
            for (const auto& id : { ParamIDs::chorusMix (osc), ParamIDs::delayMix (osc), ParamIDs::reverbMix (osc) })
                starts = starts && std::abs (valueOf (id) - 1.0f) < 1.0e-6f;
        check (starts, "the masters don't start at 50% and the oscillators' mixes at 100%");

        // A sound saved before there were masters: its oscillators' mixes as they were, and no masters.
        processor.setParameterValue (ParamIDs::reverbMix1, 0.3f);
        juce::MemoryBlock saved;
        processor.getStateInformation (saved);
        auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
        auto state = juce::ValueTree::fromXml (*xml);
        for (const auto* master : { ParamIDs::chorusMaster, ParamIDs::delayMaster, ParamIDs::reverbMaster })
            state.removeChild (state.getChildWithProperty ("id", master), nullptr);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*state.createXml(), old);

        WavefrontsProcessor loaded;
        loaded.setStateInformation (old.getData(), (int) old.getSize());
        const auto loadedValue = [&] (const juce::String& id) { return loaded.parameters.getRawParameterValue (id)->load(); };
        check (std::abs (loadedValue (ParamIDs::reverbMaster) - 1.0f) < 1.0e-6f && std::abs (loadedValue (ParamIDs::chorusMaster) - 1.0f) < 1.0e-6f
                   && std::abs (loadedValue (ParamIDs::reverbMix1) - 0.3f) < 1.0e-6f,
               "a sound saved before the masters didn't load with them at 100% and its own mixes kept");
    }

    /** Four oscillators: 1 and 2 on as they start, at the bottom of their tables, 3 and 4 off, at the top. Oscillator 3
        sounds only once it's switched on, and oscillator 4 through its own reverb mix. */
    void checkFourOscillators()
    {
        {
            WavefrontsProcessor processor;
            const auto value = [&] (const juce::String& id) { return processor.parameters.getRawParameterValue (id)->load(); };
            check (value (ParamIDs::oscOn (0)) > 0.5f && value (ParamIDs::oscOn (1)) > 0.5f
                       && value (ParamIDs::oscOn (2)) < 0.5f && value (ParamIDs::oscOn (3)) < 0.5f,
                   "oscillators 1 and 2 didn't start on and 3 and 4 off");
            check (value (ParamIDs::position (0)) == 0.0f && value (ParamIDs::position (1)) == 0.0f
                       && value (ParamIDs::position (2)) == 1.0f && value (ParamIDs::position (3)) == 1.0f,
                   "oscillators 3 and 4 didn't start at the other ends of their tables from 1 and 2");
        }

        // Oscillator 3 alone, with the others' levels at nothing (set before preparing, so they start there).
        const auto peakWith = [] (int osc, bool on, const juce::String& mixID, int tailFrom, float* tail)
        {
            WavefrontsProcessor processor;
            for (int other = 0; other < numOscillators; ++other)
                if (other != osc)
                    processor.setParameterValue (ParamIDs::level (other), 0.0f);
            processor.setParameterValue (ParamIDs::oscOn (osc), on ? 1.0f : 0.0f);
            if (mixID.isNotEmpty())
            {
                processor.setParameterValue (ParamIDs::reverbOn, 1.0f);
                for (int other = 0; other < numOscillators; ++other)
                    processor.setParameterValue (ParamIDs::reverbMix (other), 0.0f);
                processor.setParameterValue (mixID, 1.0f);
            }
            processor.prepareToPlay (48000.0, 512);

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            float peak = 0.0f;

            for (int block = 0; block < 200; ++block)
            {
                if (block == 30)
                    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);

                processor.processBlock (buffer, midi);
                midi.clear();
                peak = juce::jmax (peak, buffer.getMagnitude (0, 512));

                if (tail != nullptr && block >= tailFrom)
                    *tail = juce::jmax (*tail, buffer.getMagnitude (0, 512));
            }

            return peak;
        };

        const auto off = peakWith (2, false, {}, 0, nullptr), on = peakWith (2, true, {}, 0, nullptr);
        check (off < 1.0e-6f, "oscillator 3 sounds while it's off, at " + juce::String (off));
        check (on > 0.01f && on < 1.0f, "oscillator 3 switched on peaks at " + juce::String (on));

        float dry = 0.0f, wet = 0.0f;
        peakWith (3, true, ParamIDs::reverbMix (0), 100, &dry);
        peakWith (3, true, ParamIDs::reverbMix (3), 100, &wet);
        check (dry < 1.0e-6f, "oscillator 4 rings on in oscillator 1's reverb, at " + juce::String (dry));
        check (wet > 1.0e-4f, "oscillator 4's own reverb mix doesn't ring on");
    }

    void checkGranularity()
    {
        // The steps spread evenly from the first frame to the last, and Smooth leaves the position alone.
        check (juce::exactlyEqual (Granularity::snap (0.0f, 8), 0.0f) && juce::exactlyEqual (Granularity::snap (1.0f, 8), 1.0f),
               "8 steps don't reach both ends of the table");
        constexpr auto lastFrame = (float) (Wavetables::numFrames - 1);
        check (juce::exactlyEqual (Granularity::snap (0.3f, 8), (float) juce::roundToInt (2.0f * lastFrame / 7.0f) / lastFrame),
               "a position doesn't snap to its step's frame");
        check (juce::exactlyEqual (Granularity::snap (0.3f, Granularity::smooth), 0.3f), "Smooth moves the position");

        for (const auto steps : { 8, 13, 64, 128 })
        {
            int distinct = 0;
            float last = -1.0f;

            for (int i = 0; i <= 10000; ++i)
                if (const auto at = Granularity::snap ((float) i / 10000.0f, steps); ! juce::exactlyEqual (at, last))
                    ++distinct, last = at;

            check (distinct == steps, juce::String (steps) + " steps play " + juce::String (distinct) + " frames");
        }

        // Playing: two positions inside one of 8 steps sound the same, but differ when smooth.
        const auto playAt = [] (float position, int granularity)
        {
            WavefrontsProcessor processor;
            processor.setParameterValue (ParamIDs::level2, 0.0f);
            processor.setParameterValue (ParamIDs::position1, position);
            processor.setParameterValue (ParamIDs::granularity1, (float) granularity);
            processor.prepareToPlay (48000.0, 512);

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            std::vector<float> samples;

            for (int block = 0; block < 8; ++block)
            {
                processor.processBlock (buffer, midi);
                midi.clear();
                samples.insert (samples.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 512);
            }

            return samples;
        };

        const auto difference = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            float most = 0.0f;
            for (size_t i = 0; i < a.size(); ++i)
                most = juce::jmax (most, std::abs (a[i] - b[i]));
            return most;
        };

        const auto stepped = difference (playAt (0.26f, 8), playAt (0.37f, 8));
        const auto smooth = difference (playAt (0.26f, Granularity::smooth), playAt (0.37f, Granularity::smooth));
        check (stepped < 1.0e-6f, "two positions in one step sound different, by " + juce::String (stepped));
        check (smooth > 1.0e-3f, "smooth positions sound the same");
    }

    /** Plays silence through a processor for a number of blocks, with the MIDI given at the start of the first. */
    void run (WavefrontsProcessor& processor, int blocks, juce::MidiBuffer midi = {}, std::function<void()> afterEach = {})
    {
        juce::AudioBuffer<float> buffer (2, 512);

        for (int block = 0; block < blocks; ++block)
        {
            processor.processBlock (buffer, midi);
            midi.clear();

            if (afterEach)
                afterEach();
        }
    }

    void checkModulation()
    {
        using namespace Modulation;

        // Eight LFOs and eight envelopes, every one with its own settings and able to move a control; and a sound saved
        // when there were five of each keeps its envelopes, velocity and MIDI on the same ones.
        {
            WavefrontsProcessor processor;
            auto& engine = processor.modulation;
            check (engine.setAssignment (lfo8Rate, { numLfos - 1 - 1, 0.5f, 0.0f, false })
                       && engine.setAssignment (volume, { envelopeSource (numEnvelopes - 1), 0.5f, 0.0f, false })
                       && processor.parameters.getParameter (Engine::lfoShapeID (7)) != nullptr
                       && processor.parameters.getParameter (Engine::envelopeAttackID (7)) != nullptr,
                   "LFO 8 or Env 8 wasn't there to use");

            const auto saved = engine.toValueTree();
            engine.fromValueTree (saved);
            check (engine.getAssignment (volume, motionSlot).source == envelopeSource (7)
                       && engine.getAssignment (lfo8Rate, motionSlot).source == 6,
                   "Env 8 or LFO 7 didn't load back as saved");

            juce::ValueTree older (Engine::treeType);
            for (const auto& [target, source] : { std::pair { "volume", 6 }, std::pair { "level1", 10 }, std::pair { "chorusRate", 11 },
                                                  std::pair { "reverbMix1", 4 } })
                older.appendChild (juce::ValueTree ("Assignment", { { "target", target }, { "source", source }, { "range", 0.5f } }), nullptr);

            engine.fromValueTree (older);
            check (engine.getAssignment (volume, motionSlot).source == envelopeSource (1)
                       && engine.getAssignment (level1, velocitySlot).source == velocitySource
                       && engine.getAssignment (chorusRate, midiSlot).source == midiSource
                       && engine.getAssignment (reverbMix1, motionSlot).source == 4,
                   "a sound saved with five LFOs and envelopes didn't keep its envelopes, velocity and MIDI");
        }

        // An LFO on a position sweeps it through the whole table and back, with the pad holding it in the middle.
        {
            WavefrontsProcessor processor;
            processor.setParameterValue (ParamIDs::position1, 0.5f);
            processor.prepareToPlay (48000.0, 512);
            processor.modulation.setAssignment (position1, { 0, 1.0f, 0.0f, false });     // LFO 1, a 0.5 Hz sine

            float lowest = 1.0f, highest = 0.0f;
            run (processor, 200, {}, [&]
            {
                lowest = juce::jmin (lowest, processor.getMovedPosition (position1));
                highest = juce::jmax (highest, processor.getMovedPosition (position1));
            });

            check (lowest < 0.05f && highest > 0.95f, "an LFO on a position swept from " + juce::String (lowest) + " to " + juce::String (highest));
        }

        // A position moved past its end bounces back off it; anything else stops there.
        check (std::abs (applyOffset (position1, 0.9f, 0.3f) - 0.8f) < 1.0e-5f, "a position doesn't bounce off its end");
        check (std::abs (applyOffset (position2, 0.1f, -0.3f) - 0.2f) < 1.0e-5f, "a position doesn't bounce off its start");
        check (juce::exactlyEqual (applyOffset (level1, 0.9f, 0.3f), 1.0f), "a level isn't stopped at its end");

        // An envelope rises with a note, falls to its sustain, and lets go when the note ends.
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.modulation.setAssignment (reverbMix1, { envelopeSource (0), 1.0f, 0.0f, false });

            juce::MidiBuffer on, off;
            on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);

            float peak = 0.0f;
            run (processor, 4, on, [&] { peak = juce::jmax (peak, processor.modulation.getOffsetAtEnd (reverbMix1)); });
            check (peak > 0.9f, "Env 1 peaked at " + juce::String (peak));

            run (processor, 150);     // over a second and a half, long past its decay
            const auto held = processor.modulation.getOffsetAtEnd (reverbMix1);
            check (std::abs (held - 0.7f) < 0.02f, "Env 1 held at " + juce::String (held) + " rather than its sustain, 70%");

            run (processor, 100, off);
            const auto after = processor.modulation.getOffsetAtEnd (reverbMix1);
            check (after < 0.001f, "Env 1 was still at " + juce::String (after) + " a second after its note ended");
        }

        // Half a cycle's phase turns a triangle upside down; inverted does the same.
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.modulation.setAssignment (chorusDepth, { 1, 1.0f, 0.0f, false });     // LFO 2, a 2 Hz triangle
            processor.modulation.setAssignment (chorusFeedback, { 1, 1.0f, 0.5f, false });
            processor.modulation.setAssignment (chorusDelay, { 1, 1.0f, 0.0f, true });

            float phaseError = 0.0f, invertError = 0.0f, swing = 0.0f;
            run (processor, 60, {}, [&]
            {
                auto& engine = processor.modulation;
                for (int i = 0; i < 512; ++i)
                {
                    phaseError = juce::jmax (phaseError, std::abs (engine.getOffset (chorusDepth, i) + engine.getOffset (chorusFeedback, i)));
                    invertError = juce::jmax (invertError, std::abs (engine.getOffset (chorusDepth, i) + engine.getOffset (chorusDelay, i)));
                    swing = juce::jmax (swing, std::abs (engine.getOffset (chorusDepth, i)));
                }
            });

            check (phaseError < 0.002f, "half a cycle's phase is off by " + juce::String (phaseError));
            check (invertError < 1.0e-6f, "inverting is off by " + juce::String (invertError));
            check (std::abs (swing - 0.5f) < 0.01f, "a range of 100% swung " + juce::String (swing) + " either way, not 50%");
        }

        // A retriggered LFO starts its wave again with each note.
        {
            WavefrontsProcessor processor;
            processor.setParameterValue (Engine::lfoRetriggerID (0), 1.0f);
            processor.prepareToPlay (48000.0, 512);
            processor.modulation.setAssignment (volume, { 0, 1.0f, 0.0f, false });

            run (processor, 37);       // some way into its cycle
            juce::MidiBuffer on;
            on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 100);
            run (processor, 1, on);

            const auto atNote = processor.modulation.getOffset (volume, 100);
            const auto after = processor.modulation.getOffset (volume, 511);
            check (std::abs (atNote) < 1.0e-4f && after > 0.0f, "a retriggered sine didn't start again from 0 at the note");
        }

        // A sweep isn't a jump, but a note starting a saw over is, and so is the saw wrapping round, so the Play
        // screen leaves no ripples over what a jump skips. A ripple's no brighter than the oscillator was as it was
        // crossed, so one crossed in silence stays unseen when a note sounds.
        {
            WavefrontsProcessor processor;
            processor.setParameterValue (ParamIDs::position1, 1.0f);
            processor.setParameterValue (Engine::lfoShapeID (0), 2.0f);         // a saw
            processor.setParameterValue (Engine::lfoRateID (0), 0.5f);
            processor.setParameterValue (Engine::lfoRetriggerID (0), 1.0f);
            processor.setParameterValue (Engine::lfoUnipolarID (0), 1.0f);
            processor.setParameterValue (Engine::lfoShapeID (1), 0.0f);         // a 200 Hz sine, as fast as they go
            processor.setParameterValue (Engine::lfoRateID (1), 200.0f);
            processor.prepareToPlay (48000.0, 512);
            processor.modulation.setAssignment (position1, { 0, 1.0f, 0.0f, false });
            processor.modulation.setAssignment (position2, { 1, 1.0f, 0.0f, false });

            run (processor, 2);
            const auto jumpsBefore = processor.modulation.getJumps (position1);
            const auto fastBefore = processor.modulation.getJumps (position2);
            run (processor, 50);         // about half a second, sweeping
            check (processor.modulation.getJumps (position1) == jumpsBefore, "a saw sweeping counted as a jump");
            check (processor.modulation.getJumps (position2) == fastBefore, "the fastest sine sweeping counted as a jump");

            juce::MidiBuffer on;
            on.addEvent (juce::MidiMessage::noteOn (1, 38, 0.8f), 0);
            run (processor, 1, on);
            check (processor.modulation.getJumps (position1) > jumpsBefore, "a note starting a saw over wasn't a jump");

            const auto atNote = processor.modulation.getJumps (position1);
            run (processor, 200);        // past the saw's wrap, 2 seconds in
            check (processor.modulation.getJumps (position1) > atNote, "a saw wrapping round wasn't a jump");

            // The trail: frames swept in silence, then a jump, then a sweep while it sounds.
            Look::Trail trail;
            trail.update (0, 0, 0.4f, 0, 0.0f, 0.016f);
            trail.update (0, 0, 0.3f, 0, 0.0f, 0.016f);
            check (juce::exactlyEqual (trail.level[(size_t) (0.35f * (Wavetables::numFrames - 1))], 0.0f), "a ripple crossed in silence shows");

            // A jump from 0.3 to 0.9 leaves the wake of a half-second sweep: brightest at the new position, fading back
            // towards the old, and nothing past where it landed.
            trail.update (0, 0, 0.9f, 1, 0.8f, 0.016f);
            const auto at = [&] (float p) { return trail.strength[(size_t) std::lround (p * (Wavetables::numFrames - 1))]; };
            check (at (0.89f) > 0.95f, "a jump left no ripple where it landed");
            check (at (0.6f) > 0.55f && at (0.6f) < 0.75f, "a jump's wake wasn't half faded halfway back");
            check (at (0.45f) < at (0.6f) && at (0.45f) > 0.3f, "a jump's wake didn't fade back towards where it came from");
            check (std::abs (trail.level[(size_t) std::lround (0.6f * (Wavetables::numFrames - 1))] - 0.8f) < 1.0e-5f, "a jump's wake wasn't as loud as the oscillator");
            check (at (0.95f) <= 0.0f, "a jump left ripples past where it landed");

            trail.update (0, 0, 0.85f, 1, 0.8f, 0.016f);
            const auto swept = (size_t) (0.87f * (Wavetables::numFrames - 1));
            check (trail.strength[swept] > 0.9f && std::abs (trail.level[swept] - 0.8f) < 1.0e-5f, "a sweep left no ripples behind it");

            // Ripples fade with time, whatever the wavefront does: standing still, they're half gone within a second and
            // all but gone within three.
            for (int i = 0; i < 30; ++i)
                trail.update (0, 0, 0.85f, 1, 0.8f, 0.016f);
            check (trail.strength[swept] > 0.3f && trail.strength[swept] < 0.8f, "a stopped wavefront's ripples didn't fade at their usual pace");
            for (int i = 0; i < 150; ++i)
                trail.update (0, 0, 0.85f, 1, 0.8f, 0.016f);
            check (trail.strength[swept] < 0.05f, "a stopped wavefront's ripples never faded");
        }

        // What the LFOs and envelopes move is saved and loaded with the sound.
        {
            WavefrontsProcessor saved;
            const Assignment assignment { envelopeSource (2), 0.35f, 0.25f, true };
            saved.modulation.setAssignment (position2, assignment);
            saved.modulation.setAssignment (delayMix2, { 3, 0.8f, 0.0f, false });

            juce::MemoryBlock state;
            saved.getStateInformation (state);

            WavefrontsProcessor loaded;
            loaded.modulation.setAssignment (level1, { 1, 0.5f, 0.0f, false });     // not in the saved sound, so it goes
            loaded.setStateInformation (state.getData(), (int) state.getSize());

            check (loaded.modulation.getAssignment (position2, motionSlot) == assignment, "Osc 2 Position's envelope wasn't loaded");
            check (loaded.modulation.getAssignment (delayMix2, motionSlot).source == 3, "Delay Osc 2 Mix's LFO wasn't loaded");
            check (! loaded.modulation.getAssignment (level1, motionSlot).isActive(), "loading a sound left an LFO the sound doesn't have");

            // Saving again doesn't keep the old list alongside the new one.
            juce::MemoryBlock again;
            loaded.getStateInformation (again);
            auto xml = juce::AudioProcessor::getXmlFromBinary (again.getData(), (int) again.getSize());
            int lists = 0;
            for (auto* child : xml->getChildIterator())
                lists += child->hasTagName (Engine::treeType.toString()) ? 1 : 0;
            check (lists == 1, "the saved sound has " + juce::String (lists) + " lists of what's moved");
        }

        // Each note runs its own envelopes: a note held long enough for its envelope to close stays closed when
        // another starts, so the new note sounds just as it would alone.
        {
            const auto newNote = [] (bool afterAnother)
            {
                WavefrontsProcessor processor;
                processor.setParameterValue (ParamIDs::volume, 0.0f);
                processor.prepareToPlay (48000.0, 512);
                processor.modulation.setAssignment (volume, { envelopeSource (4), 1.0f, 0.0f, false });    // Env 5, a blip

                juce::MidiBuffer first, second;
                first.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                second.addEvent (juce::MidiMessage::noteOn (1, 64, 0.8f), 0);
                run (processor, 100, afterAnother ? first : juce::MidiBuffer());

                juce::AudioBuffer<float> buffer (2, 512);
                processor.processBlock (buffer, second);
                return buffer;
            };

            const auto alone = newNote (false), withAnother = newNote (true);
            float difference = 0.0f, peak = 0.0f;
            for (int i = 0; i < 512; ++i)
            {
                difference = juce::jmax (difference, std::abs (alone.getSample (0, i) - withAnother.getSample (0, i)));
                peak = juce::jmax (peak, std::abs (alone.getSample (0, i)));
            }

            check (peak > 0.001f, "Env 5 on the volume didn't let a note sound");
            check (difference < 1.0e-5f, "a new note brought back a held note its envelope had closed, by " + juce::String (difference));
        }

        // An envelope on the volume sets how long a note lasts: Env 4 releases over 2 seconds, not the usual 0.35.
        {
            const auto loudnessAfterRelease = [] (bool withEnvelope)
            {
                WavefrontsProcessor processor;
                processor.prepareToPlay (48000.0, 512);
                if (withEnvelope)
                    processor.modulation.setAssignment (volume, { envelopeSource (3), 0.3f, 0.0f, false });

                juce::MidiBuffer on, off;
                on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
                run (processor, 300, on);      // past Env 4's attack and decay
                run (processor, 94, off);      // a second after letting go

                juce::AudioBuffer<float> buffer (2, 512);
                juce::MidiBuffer none;
                processor.processBlock (buffer, none);
                return buffer.getMagnitude (0, 512);
            };

            const auto usual = loudnessAfterRelease (false), long_ = loudnessAfterRelease (true);
            check (usual < 1.0e-5f, "a note was still at " + juce::String (usual) + " a second after it ended");
            check (long_ > 1.0e-3f, "a note with Env 4 on the volume had faded to " + juce::String (long_) + " a second after it ended");
        }

        // Velocity: each note by its own. With Osc 1's level set to 50% and velocity's range at 100%, a note played
        // softer than half silences it, while one played hardest leaves it where it's set.
        {
            const auto peakAt = [] (float velocity)
            {
                WavefrontsProcessor processor;
                processor.setParameterValue (ParamIDs::level1, 0.5f);
                processor.setParameterValue (ParamIDs::level2, 0.0f);
                processor.prepareToPlay (48000.0, 512);
                processor.modulation.setAssignment (level1, { velocitySource, 1.0f, 0.0f, false });

                juce::MidiBuffer on;
                on.addEvent (juce::MidiMessage::noteOn (1, 60, velocity), 0);
                float peak = 0.0f;
                juce::AudioBuffer<float> buffer (2, 512);
                for (int block = 0; block < 20; ++block)
                {
                    processor.processBlock (buffer, on);
                    on.clear();
                    peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
                }
                return peak;
            };

            check (peakAt (0.4f) < 1.0e-6f, "a soft note wasn't silenced: " + juce::String (peakAt (0.4f)));
            check (peakAt (1.0f) > 0.01f, "the hardest note was silenced");
        }

        // Velocity given nothing to move leaves every note as loud as the hardest: soft and hard notes peak alike.
        {
            const auto peakAt = [] (float velocity)
            {
                WavefrontsProcessor processor;
                processor.prepareToPlay (48000.0, 512);

                juce::MidiBuffer on;
                on.addEvent (juce::MidiMessage::noteOn (1, 60, velocity), 0);
                float peak = 0.0f;
                juce::AudioBuffer<float> buffer (2, 512);
                for (int block = 0; block < 20; ++block)
                {
                    processor.processBlock (buffer, on);
                    on.clear();
                    peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
                }
                return peak;
            };

            const auto soft = peakAt (0.2f), hard = peakAt (1.0f);
            check (hard > 0.01f && std::abs (soft - hard) < hard * 1.0e-4f,
                   "velocity moving nothing still changed the loudness: soft " + juce::String (soft) + ", hard " + juce::String (hard));
        }

        // Velocity on a shared control follows the newest note's.
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.modulation.setAssignment (reverbMix1, { velocitySource, 1.0f, 0.0f, false });

            juce::MidiBuffer on;
            on.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 32), 0);
            run (processor, 1, on);
            const auto offset = processor.modulation.getOffsetAtEnd (reverbMix1);
            check (std::abs (offset - (32.0f / 127.0f - 1.0f)) < 0.001f, "velocity 32 moved Reverb Osc 1 Mix by " + juce::String (offset));
        }

        // A MIDI controller moves what it's linked to, gliding there; and Learn links the next one moved.
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            Assignment byController;
            byController.source = midiSource;
            byController.range = 0.6f;
            byController.controller = 74;
            processor.modulation.setAssignment (chorusRate, byController);

            juce::MidiBuffer turned;
            turned.addEvent (juce::MidiMessage::controllerEvent (1, 74, 127), 0);
            run (processor, 1, turned);
            const auto first = processor.modulation.getOffset (chorusRate, 0);
            run (processor, 20);
            const auto settled = processor.modulation.getOffsetAtEnd (chorusRate);
            check (first < 0.05f, "a controller jumped straight to " + juce::String (first) + " rather than gliding");
            check (std::abs (settled - 0.6f) < 0.001f, "CC 74 at the top moved Chorus Rate by " + juce::String (settled) + ", not its range");

            // Learn links a controller alongside the LFO already moving it, keeping the controller's own range and polarity.
            processor.modulation.setAssignment (delayFeedback, { 0, 0.7f, 0.0f, false });  // LFO 1, which stays
            Assignment unlearned;
            unlearned.source = midiSource;
            unlearned.range = 0.25f;
            unlearned.inverted = true;
            unlearned.controller = 5;
            processor.modulation.setAssignment (delayFeedback, unlearned);
            processor.modulation.learn (delayFeedback);
            juce::MidiBuffer moved;
            moved.addEvent (juce::MidiMessage::controllerEvent (1, 21, 64), 0);
            run (processor, 1, moved);

            const auto learned = processor.modulation.getAssignment (delayFeedback, midiSlot);
            check (learned.source == midiSource && learned.controller == 21, "Learn didn't link CC 21");
            check (juce::exactlyEqual (learned.range, 0.25f) && learned.inverted, "Learn lost the range or polarity");
            check (processor.modulation.getAssignment (delayFeedback, motionSlot).source == 0, "Learn took the place of the LFO");
            check (processor.modulation.getLearningTarget() == -1, "Learn kept waiting after linking a controller");
            check (processor.modulation.getAssignment (chorusRate, midiSlot).controller == 74, "Learn changed another control's controller");

            // Saved and loaded with the sound.
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            WavefrontsProcessor loaded;
            loaded.setStateInformation (state.getData(), (int) state.getSize());
            check (loaded.modulation.getAssignment (delayFeedback, midiSlot) == learned, "a learned controller wasn't loaded");
        }

        // An LFO or envelope, velocity and a MIDI controller can all move one control, adding up; another LFO or
        // envelope takes the place of the first, but velocity and a controller don't.
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            auto& engine = processor.modulation;
            Assignment byController;
            byController.source = midiSource;
            byController.range = 0.4f;
            byController.controller = 1;

            engine.setAssignment (reverbMix1, { envelopeSource (0), 0.3f, 0.0f, false });
            engine.setAssignment (reverbMix1, { velocitySource, 0.5f, 0.0f, false });
            engine.setAssignment (reverbMix1, byController);
            check (engine.getMovers (reverbMix1).getShortName() == "Env 1 + Vel + CC 1", "a control didn't keep all three moving it");

            engine.setAssignment (reverbMix1, { 2, 0.0f, 0.0f, false });    // LFO 3 at no range, in the envelope's place
            check (engine.getAssignment (reverbMix1, motionSlot).source == 2 && engine.getAssignment (reverbMix1, velocitySlot).isActive()
                       && engine.getAssignment (reverbMix1, midiSlot).isActive(), "an LFO took the place of velocity or the controller");
            check (engine.getTargetsOf (velocitySource) == juce::Array<int> { reverbMix1 }, "velocity's list didn't show the control");

            juce::MidiBuffer played;
            played.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 64), 0);
            played.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0);
            run (processor, 1, played);
            run (processor, 20);

            const auto expected = 0.5f * (64.0f / 127.0f - 1.0f) + 0.4f;
            const auto offset = engine.getOffsetAtEnd (reverbMix1);
            check (std::abs (offset - expected) < 0.002f, "velocity and a controller together moved Reverb Osc 1 Mix by "
                                                              + juce::String (offset) + ", not " + juce::String (expected));
            check (std::abs (engine.getCommonOffset (reverbMix1, 511) - 0.4f) < 0.002f, "what every note shares included velocity");

            engine.clearAssignment (reverbMix1, velocitySlot);
            check (! engine.getAssignment (reverbMix1, velocitySlot).isActive() && engine.getAssignment (reverbMix1, midiSlot).isActive(),
                   "taking velocity off took the controller too");

            // Saved and loaded, all of them.
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            WavefrontsProcessor loaded;
            loaded.setStateInformation (state.getData(), (int) state.getSize());
            check (loaded.modulation.getMovers (reverbMix1) == engine.getMovers (reverbMix1), "a control's movers weren't all loaded");
        }

        // An envelope and velocity move a level together: the newest note, played softer, sits lower.
        {
            const auto levelAt = [] (juce::uint8 velocity)
            {
                WavefrontsProcessor processor;
                processor.prepareToPlay (48000.0, 512);
                processor.setParameterValue (ParamIDs::level1, 0.0f);
                processor.modulation.setAssignment (level1, { envelopeSource (0), 1.0f, 0.0f, false });
                processor.modulation.setAssignment (level1, { velocitySource, 0.5f, 0.0f, false });
                juce::MidiBuffer on;
                on.addEvent (juce::MidiMessage::noteOn (1, 60, velocity), 0);
                run (processor, 1, on);
                run (processor, 40);
                return processor.getMovedPosition (level1);
            };

            const auto hard = levelAt (127), soft = levelAt (32);
            check (hard > 0.5f && soft < hard - 0.2f, "an envelope and velocity didn't add on a note's level: hard "
                                                          + juce::String (hard) + ", soft " + juce::String (soft));
        }

        // The pointer: off for every position as it starts, at 50% once it's on, following the pointer across the pad
        // as it always has; at 100% twice as fast, bouncing off the ends; inverted the other way; and kept alongside an
        // LFO.
        {
            WavefrontsProcessor processor;
            auto& engine = processor.modulation;
            check (engine.getPointerAssignment (0) == PointerAssignment {} && engine.getPointerAssignment (1) == PointerAssignment {}
                       && ! engine.getPointerAssignment (0).on, "the pointer didn't start off for both positions, at 50%");
            check (engine.getPointerAssignment (2) == PointerAssignment { false, 0.5f, true } && engine.getPointerAssignment (3) == PointerAssignment { false, 0.5f, true },
                   "the pointer didn't start off, and inverted, for oscillators 3 and 4");
            check (engine.getTargetsOf (pointerSource).isEmpty(), "the Pointer card's list wasn't empty as it starts");

            for (int osc = 0; osc < numOscillators; ++osc)
                engine.setPointerAssignment (osc, PointerAssignment::startedOnFor (osc));
            check (engine.getTargetsOf (pointerSource) == juce::Array<int> { position1, position2, position3, position4 },
                   "the Pointer card's list wasn't every position with the pointer on for all of them");
            for (int osc = 0; osc < numOscillators; ++osc)
                engine.setPointerAssignment (osc, PointerAssignment::startingFor (osc));

            for (const auto along : { 0.0f, 0.2f, 0.5f, 0.83f, 1.0f })
                check (std::abs (PointerAssignment {}.positionAt (along) - along) < 1.0e-6f, "at 50% the pointer didn't follow the pad at " + juce::String (along));

            PointerAssignment fast { true, 1.0f, false };
            check (std::abs (fast.positionAt (0.5f) - 0.5f) < 1.0e-6f && std::abs (fast.positionAt (0.75f) - 1.0f) < 1.0e-6f
                       && std::abs (fast.positionAt (0.875f) - 0.75f) < 1.0e-6f && std::abs (fast.positionAt (0.25f)) < 1.0e-6f,
                   "at 100% the pointer didn't move twice as fast, bouncing off the ends");
            check (std::abs (PointerAssignment { true, 0.5f, true }.positionAt (0.2f) - 0.8f) < 1.0e-6f, "an inverted pointer didn't run the other way");
            check (std::abs (PointerAssignment { true, 0.0f, false }.positionAt (0.9f) - 0.5f) < 1.0e-6f, "at 0 the pointer didn't hold the middle");

            // It has its own settings, alongside an LFO on the same position.
            engine.setAssignment (position1, { 0, 0.5f, 0.0f, false });

            // A sound that's never changed it saves nothing for it, and one that has keeps it.
            check (! engine.toValueTree().getChildWithName ("Pointer").isValid(), "the pointer as it starts was saved");
            engine.setPointerAssignment (1, { false, 0.4f, false });
            engine.setPointerAssignment (0, { true, 0.8f, true });
            engine.setPointerAssignment (2, PointerAssignment::startedOnFor (2));
            check (engine.getTargetsOf (pointerSource) == juce::Array<int> { position1, position3 }, "the Pointer card's list wasn't the positions it's on for");

            juce::MemoryBlock state;
            processor.getStateInformation (state);
            WavefrontsProcessor loaded;
            loaded.setStateInformation (state.getData(), (int) state.getSize());
            check (loaded.modulation.getPointerAssignment (0) == PointerAssignment { true, 0.8f, true }
                       && ! loaded.modulation.getPointerAssignment (1).on && loaded.modulation.getPointerAssignment (2).on
                       && ! loaded.modulation.getPointerAssignment (3).on, "the pointer's settings weren't loaded with the sound");
            check (loaded.modulation.getAssignment (position1, motionSlot).source == 0, "the LFO beside the pointer wasn't loaded");

            // A sound saved before the pointer started off kept nothing for a pointer left as it started, on: it reads
            // back on, as it was saved. One saved since reads back off.
            loaded.modulation.fromValueTree (juce::ValueTree (Engine::treeType));
            check (loaded.modulation.getPointerAssignment (0) == PointerAssignment::startedOnFor (0)
                       && loaded.modulation.getPointerAssignment (3) == PointerAssignment::startedOnFor (3),
                   "an older sound didn't put the pointer back on, as it started then");

            juce::ValueTree older (Engine::treeType);
            juce::ValueTree offThen ("Pointer");
            offThen.setProperty ("target", getParameterID (position2), nullptr);
            offThen.setProperty ("on", false, nullptr);
            older.appendChild (offThen, nullptr);
            loaded.modulation.fromValueTree (older);
            check (loaded.modulation.getPointerAssignment (0).on && ! loaded.modulation.getPointerAssignment (1).on,
                   "an older sound with the pointer off for Osc 2 didn't read back that way");

            loaded.modulation.fromValueTree (WavefrontsProcessor().modulation.toValueTree());
            check (! loaded.modulation.getPointerAssignment (0).on, "a sound saved now with the pointer as it starts didn't read back off");
        }

        // Init and every factory preset have the pointer off; a preset saved with it on has it on when it's chosen.
        {
            WavefrontsProcessor processor;
            const auto anyOn = [&]
            {
                for (int osc = 0; osc < numOscillators; ++osc)
                    if (processor.modulation.getPointerAssignment (osc).on)
                        return true;
                return false;
            };

            for (int osc = 0; osc < numOscillators; ++osc)
                processor.modulation.setPointerAssignment (osc, PointerAssignment::startedOnFor (osc));
            processor.loadInitPreset();
            check (! anyOn(), "Init has the pointer on");

            juce::StringArray onIn;
            for (const auto& recipe : FactoryPresets::all())
            {
                processor.modulation.setPointerAssignment (0, PointerAssignment::startedOnFor (0));
                processor.loadFactoryPreset (recipe.name);
                if (anyOn())
                    onIn.add (recipe.name);
            }
            check (onIn.isEmpty(), "factory presets with the pointer on: " + onIn.joinIntoString (", "));

            const juce::TemporaryFile presetFile (WavefrontsProcessor::presetExtension);
            processor.loadFactoryPreset (FactoryPresets::all().front().name);
            processor.modulation.setPointerAssignment (1, PointerAssignment::startedOnFor (1));
            check (processor.savePreset (presetFile.getFile()), "a preset with the pointer on couldn't be saved");
            processor.loadInitPreset();
            check (processor.loadPreset (presetFile.getFile()) && processor.modulation.getPointerAssignment (1).on
                       && ! processor.modulation.getPointerAssignment (0).on,
                   "a preset saved with the pointer on for Osc 2 didn't have it on, and only there, when chosen");
        }

        std::cout << "Modulation: checked\n";
    }

    /** The filters' responses, as the Filters screen draws them, and a filter's effect on a note. */
    /** An LFO on a position swings it about the table's middle, or up from its bottom unipolar, wherever the
        position's set, shifted by the pointer. */
    void checkLfoPositions()
    {
        using namespace Modulation;

        // How low and high Osc 1's position goes over two seconds of a 1 Hz sine at half range, with its Position
        // dial set where it's given.
        const auto sweep = [] (bool unipolar, float position)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (ParamIDs::position (0), position);
            processor.setParameterValue (Engine::lfoShapeID (0), (float) sine);
            processor.setParameterValue (Engine::lfoRateID (0), 1.0f);
            processor.setParameterValue (Engine::lfoUnipolarID (0), unipolar ? 1.0f : 0.0f);
            processor.modulation.setAssignment (position1, { 0, 0.5f, 0.0f, false });

            auto lowest = 1.0f, highest = 0.0f;
            run (processor, 2 * 48000 / 512, {}, [&]
            {
                const auto moved = processor.getMovedPosition (position1);
                lowest = juce::jmin (lowest, moved);
                highest = juce::jmax (highest, moved);
            });

            return std::pair { lowest, highest };
        };

        const auto near = [] (std::pair<float, float> got, float low, float high)
        {
            return std::abs (got.first - low) < 0.02f && std::abs (got.second - high) < 0.02f;
        };

        const auto middle = sweep (false, 0.5f);
        check (near (middle, 0.25f, 0.75f), "a bipolar LFO at 50% swept Osc 1 from " + juce::String (middle.first)
                                                + " to " + juce::String (middle.second) + ", not the middle half");

        const auto lower = sweep (false, 0.3f);
        check (near (lower, 0.05f, 0.55f), "a bipolar LFO at 50% about 30% swept Osc 1 from " + juce::String (lower.first)
                                               + " to " + juce::String (lower.second));

        const auto unipolar = sweep (true, 0.2f);
        check (near (unipolar, 0.2f, 0.7f), "a unipolar LFO at 50% from 20% swept Osc 1 from " + juce::String (unipolar.first)
                                               + " to " + juce::String (unipolar.second));
    }

    /** Each new note starts the envelopes' attack from nothing, so a position an envelope moves goes back to where
        it's set and sweeps out again: after a pause, with none (one note ending as the next begins), and with notes
        overlapping. */
    void checkEnvelopeRestarts()
    {
        using namespace Modulation;

        // How far the position's moved just after the second note starts, and how far it had got just before.
        const auto restart = [] (bool overlapping, int pauseBlocks)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (ParamIDs::position (0), 0.0f);
            processor.setParameterValue (Engine::envelopeAttackID (0), 0.5f);      // half a second
            processor.setParameterValue (Engine::envelopeSustainID (0), 1.0f);
            processor.setParameterValue (Engine::envelopeReleaseID (0), 1.0f);     // a second
            processor.modulation.setAssignment (position1, { envelopeSource (0), 1.0f, 0.0f, false });

            juce::AudioBuffer<float> buffer (2, 512), small (2, 32);
            const auto play = [&] (juce::AudioBuffer<float>& b, std::initializer_list<juce::MidiMessage> messages)
            {
                juce::MidiBuffer midi;
                for (const auto& m : messages)
                    midi.addEvent (m, 0);
                processor.processBlock (b, midi);
            };

            play (buffer, { juce::MidiMessage::noteOn (1, 60, 1.0f) });
            for (int b = 0; b < 40; ++b)
                play (buffer, {});

            if (! overlapping && pauseBlocks > 0)
            {
                play (buffer, { juce::MidiMessage::noteOff (1, 60) });
                for (int b = 0; b < pauseBlocks; ++b)
                    play (buffer, {});
            }

            const auto before = processor.getMovedPosition (position1);

            // With no pause, the note before ends on the very sample this one starts.
            if (! overlapping && pauseBlocks == 0)
                play (small, { juce::MidiMessage::noteOff (1, 60), juce::MidiMessage::noteOn (1, 62, 1.0f) });
            else
                play (small, { juce::MidiMessage::noteOn (1, 62, 1.0f) });
            return std::pair { before, processor.getMovedPosition (position1) };
        };

        for (const auto& [name, overlapping, pause] : { std::tuple { "after a pause", false, 2 },
                                                        std::tuple { "with no pause", false, 0 },
                                                        std::tuple { "overlapping", true, 0 } })
        {
            const auto [before, after] = restart (overlapping, pause);
            check (before > 0.5f && after < 0.05f, juce::String ("a note ") + name + " doesn't start its envelope again: the position went from "
                                                     + juce::String (before) + " to " + juce::String (after));
        }
    }

    /** An envelope on a position has a Base in its editor where an LFO has a Phase: where its attack starts, which is
        the position's own setting, so setting either sets the other. And the attack starts from there. */
    void checkEnvelopeBase()
    {
        using namespace Modulation;

        WavefrontsProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        processor.setParameterValue (ParamIDs::position (0), 0.3f);

        const auto shownSlider = [] (ModulationEditor& editor, double end, double doubleClick) -> juce::Slider*
        {
            for (auto* child : editor.getChildren())
                if (auto* slider = dynamic_cast<juce::Slider*> (child); slider != nullptr && slider->isVisible()
                        && juce::exactlyEqual (slider->getRange().getEnd(), end) && juce::exactlyEqual (slider->getDoubleClickReturnValue(), doubleClick))
                    return slider;
            return nullptr;
        };

        processor.modulation.setAssignment (position1, { 0, 0.5f, 0.0f, false });
        {
            ModulationEditor withLfo (processor, position1);
            check (shownSlider (withLfo, 359.0, 0.0) != nullptr && shownSlider (withLfo, 100.0, 0.0) == nullptr,
                   "an LFO's editor doesn't show its phase in place of a base");
        }

        processor.modulation.setAssignment (position1, { envelopeSource (0), 0.5f, 0.0f, false });
        ModulationEditor withEnvelope (processor, position1);
        auto* base = shownSlider (withEnvelope, 100.0, 0.0);
        check (base != nullptr && shownSlider (withEnvelope, 359.0, 0.0) == nullptr, "an envelope's editor doesn't show a base in place of its phase");

        if (base == nullptr)
            return;

        check (juce::approximatelyEqual (base->getValue(), 30.0), "an envelope's base shows " + juce::String (base->getValue()) + ", not the position's 30%");
        base->setValue (75.0, juce::sendNotificationSync);
        const auto set = processor.getTargetParameter (position1).getValue();
        check (std::abs (set - 0.75f) < 0.001f, "setting an envelope's base to 75% sets its position to " + juce::String (set));

        // Its attack starts from there: just after a note starts, the position's barely moved from the base.
        juce::AudioBuffer<float> small (2, 16);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
        processor.setParameterValue (Engine::envelopeAttackID (0), 0.5f);
        processor.processBlock (small, midi);
        const auto moved = processor.getMovedPosition (position1);
        check (moved >= 0.75f && moved < 0.77f, "an envelope's attack with its base at 75% starts from " + juce::String (moved));
    }

    /** The attack's and decay's curves: straight in the middle of their dials, convex (bowed out, above the straight
        line) to the left, concave (bowed in, below it) to the right. Each still takes its time, and at the dials'
        defaults the envelope runs as it always has. */
    void checkEnvelopeCurves()
    {
        using namespace Modulation;
        constexpr float rate = 48000.0f, attackTime = 0.2f, decayTime = 0.4f, sustain = 0.25f;

        // The level halfway through the attack and the decay, and how long the attack took, in seconds.
        const auto run = [&] (float attackCurve, float decayCurve)
        {
            EnvelopeSteps steps;
            steps.attack = Curves::Step::of (Curves::attackBendOf (attackCurve), attackTime * rate);
            steps.decay = Curves::Step::of (Curves::decayBendOf (decayCurve), decayTime * rate);
            steps.sustain = sustain;

            EnvelopeState envelope;
            envelope.start (true);
            float halfAttack = 0.0f, halfDecay = 0.0f, attackTook = 0.0f;
            std::vector<float> levels;

            for (int i = 1; i <= (int) ((attackTime + decayTime) * rate) + 200; ++i)
            {
                const auto level = envelope.tick (steps);
                levels.push_back (level);
                if (i == (int) (attackTime * rate / 2.0f))
                    halfAttack = level;
                if (envelope.stage == 2 && attackTook <= 0.0f)
                    attackTook = (float) i / rate;
                if (attackTook > 0.0f && i == (int) (attackTook * rate + decayTime * rate / 2.0f))
                    halfDecay = level;
            }

            return std::tuple { halfAttack, halfDecay, attackTook, levels.back() };
        };

        const auto halfway = sustain + 0.5f * (1.0f - sustain);

        {
            const auto [attack, decay, took, end] = run (0.0f, 0.0f);
            check (std::abs (attack - 0.5f) < 0.01f && std::abs (decay - halfway) < 0.01f && std::abs (took - attackTime) < 0.001f
                       && std::abs (end - sustain) < 0.001f,
                   "straight curves are at " + juce::String (attack) + " halfway through the attack and " + juce::String (decay)
                       + " halfway through the decay; the attack took " + juce::String (took) + " s and it settled at " + juce::String (end));
        }

        for (const auto curve : { -1.0f, -0.4f, 0.4f, 1.0f })
        {
            const auto [attack, decay, took, end] = run (curve, curve);
            const auto convex = curve < 0.0f;
            check ((convex ? attack > 0.55f : attack < 0.45f) && (convex ? decay > halfway + 0.03f : decay < halfway - 0.03f)
                       && std::abs (took - attackTime) < 0.002f && std::abs (end - sustain) < 0.001f,
                   "at a curve of " + juce::String (curve) + " the attack is at " + juce::String (attack) + " halfway, the decay at "
                       + juce::String (decay) + "; the attack took " + juce::String (took) + " s and it settled at " + juce::String (end));
        }

        // At the defaults, as it always ran: the attack aiming at 1.3, the decay falling away five time constants.
        {
            EnvelopeSteps steps;
            steps.attack = Curves::Step::of (Curves::attackBendOf (Curves::defaultAttack), attackTime * rate);
            steps.decay = Curves::Step::of (Curves::decayBendOf (Curves::defaultDecay), decayTime * rate);
            steps.sustain = sustain;
            EnvelopeState envelope;
            envelope.start (true);

            const auto attackStep = 1.0f - std::exp (-1.466f / (attackTime * rate));
            const auto decayFactor = std::exp (-5.0f / (decayTime * rate));
            float before = 0.0f, worst = 0.0f;
            int stage = 1;

            for (int i = 0; i < (int) ((attackTime + decayTime) * rate); ++i)
            {
                if (stage == 1)
                {
                    before += (1.3f - before) * attackStep;
                    if (before >= 1.0f)
                    {
                        before = 1.0f;
                        stage = 2;
                    }
                }
                else
                {
                    before = sustain + (before - sustain) * decayFactor;
                }

                worst = juce::jmax (worst, std::abs (envelope.tick (steps) - before));
            }

            check (worst < 0.01f, "at the curves' defaults, an envelope's " + juce::String (worst) + " off how it always ran");
        }

        // The release: from wherever it's let go, to nothing over its time, along its curve; at its default, as it
        // always fell.
        const auto release = [&] (float curve)
        {
            constexpr float releaseTime = 0.3f, letGo = 0.6f;
            EnvelopeSteps steps;
            steps.attack = Curves::Step::of (0.0f, 1.0f);
            steps.decay = Curves::Step::of (0.0f, 1.0f);
            steps.release = Curves::Step::of (Curves::releaseBendOf (curve), releaseTime * rate);
            steps.sustain = letGo;

            EnvelopeState envelope;
            envelope.start (true);
            for (int i = 0; i < 10; ++i)
                envelope.tick (steps);
            envelope.release();

            float half = 0.0f, took = 0.0f, worstFromBefore = 0.0f, before = letGo;
            const auto factor = std::exp (-5.0f / (releaseTime * rate));

            for (int i = 1; i <= (int) (releaseTime * rate) + 200; ++i)
            {
                const auto level = envelope.tick (steps);
                before *= factor;
                worstFromBefore = juce::jmax (worstFromBefore, std::abs (level - before));
                if (i == (int) (releaseTime * rate / 2.0f))
                    half = level / letGo;
                if (envelope.stage == 0 && took <= 0.0f)
                    took = (float) i / rate;
            }

            return std::tuple { half, took, worstFromBefore };
        };

        for (const auto curve : { -1.0f, -0.4f, 0.0f, 0.4f, 1.0f })
        {
            const auto [half, took, offBefore] = release (curve);
            const auto right = curve < 0.0f ? half > 0.55f : curve > 0.0f ? half < 0.45f : std::abs (half - 0.5f) < 0.01f;
            check (right && took > 0.0f && took <= 0.3f + 0.001f,
                   "at a curve of " + juce::String (curve) + " the release has " + juce::String (half) + " left halfway, and took "
                       + juce::String (took) + " s");
        }

        {
            const auto [half, took, offBefore] = release (Curves::defaultRelease);
            check (offBefore < 0.01f, "at its curve's default, a release is " + juce::String (offBefore) + " off how it always fell");
        }

        WavefrontsProcessor processor;
        const auto text = [&] (const juce::String& id, float value) { return processor.parameters.getParameter (id)->getText (value * 0.5f + 0.5f, 20); };
        check (text (Engine::envelopeAttackCurveID (0), 0.0f) == "Linear" && text (Engine::envelopeAttackCurveID (0), -0.4f) == "Convex 40%"
                   && text (Engine::envelopeDecayCurveID (7), 1.0f) == "Concave 100%"
                   && text (Engine::envelopeReleaseCurveID (3), 0.5f) == "Concave 50%",
               "the curves read " + text (Engine::envelopeAttackCurveID (0), 0.0f) + ", " + text (Engine::envelopeAttackCurveID (0), -0.4f)
                   + " and " + text (Engine::envelopeDecayCurveID (7), 1.0f));
    }

    /** An LFO's phase moved by another LFO: a stepped one makes it jump to another place in its cycle at each step;
        a smooth one moving it back faster than it runs runs it backwards. An LFO can't move its own phase, nor that of
        one moving it, through its rate or phase. */
    void checkLfoPhaseMoved()
    {
        using namespace Modulation;

        // What LFO 1 does over three seconds, block by block: its value, and how far along its wave it moved.
        const auto run = [] (int moverShape, float moverRate, float range, bool inverted)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 256);
            processor.setParameterValue (Engine::lfoShapeID (0), (float) sine);
            processor.setParameterValue (Engine::lfoRateID (0), 0.5f);
            processor.setParameterValue (Engine::lfoShapeID (1), (float) moverShape);
            processor.setParameterValue (Engine::lfoRateID (1), moverRate);
            const auto set = processor.modulation.setAssignment (lfoPhaseTarget (0), { 1, range, 0.0f, inverted });

            juce::AudioBuffer<float> buffer (2, 256);
            std::vector<float> values, steps;
            auto last = -1.0f;

            for (int b = 0; b < 3 * 48000 / 256; ++b)
            {
                juce::MidiBuffer midi;
                processor.processBlock (buffer, midi);
                values.push_back (processor.modulation.getSourceValue (0));

                const auto phase = processor.modulation.getLfoPhase (0);
                if (last >= 0.0f)
                {
                    auto step = phase - last;
                    step -= std::round (step);
                    steps.push_back (step);
                }
                last = phase;
            }

            return std::tuple { set, values, steps };
        };

        // Stepped: a square at 2 Hz at 50% moving the phase half a cycle at each step (at 100%, it would be a whole
        // cycle, back where it was), so LFO 1 jumps to the other side of its wave four times a second.
        {
            const auto [set, values, steps] = run (square, 2.0f, 0.5f, false);
            int jumps = 0, wide = 0;
            for (const auto step : steps)
                if (std::abs (step) > 0.4f)
                    ++jumps;
            for (size_t i = 1; i < values.size(); ++i)
                if (std::abs (values[i] - values[i - 1]) > 0.3f)
                    ++wide;

            check (set && jumps >= 11 && jumps <= 13 && wide >= 6, "a square moving an LFO's phase made it jump " + juce::String (jumps) + " times in 3 s");
        }

        // Smooth: a saw at 2 Hz, inverted, moving the phase a whole cycle back each of its cycles, faster than LFO 1's
        // half a cycle a second runs on, so it runs backwards; not inverted, it runs faster forwards.
        {
            const auto backwards = std::get<2> (run (saw, 2.0f, 1.0f, true));
            const auto forwards = std::get<2> (run (saw, 2.0f, 1.0f, false));
            const auto unmoved = std::get<2> (run (saw, 2.0f, 0.0f, false));
            const auto share = [] (const std::vector<float>& steps, bool back)
            {
                int count = 0;
                for (const auto step : steps)
                    if (back ? step < 0.0f : step > 0.0f)
                        ++count;
                return (float) count / (float) steps.size();
            };
            const auto median = [] (std::vector<float> steps)
            {
                std::nth_element (steps.begin(), steps.begin() + (long) steps.size() / 2, steps.end());
                return steps[steps.size() / 2] * 48000.0f / 256.0f;
            };

            check (share (backwards, true) > 0.9f && std::abs (median (backwards) + 1.5f) < 0.1f,
                   "an inverted saw moving an LFO's phase ran it backwards " + juce::String (share (backwards, true) * 100.0f, 0)
                       + "% of the time, at " + juce::String (median (backwards)) + " cycles a second");
            check (std::abs (median (forwards) - 2.5f) < 0.1f && std::abs (median (unmoved) - 0.5f) < 0.02f,
                   "a saw moving an LFO's phase ran it at " + juce::String (median (forwards)) + " cycles a second, and "
                       + juce::String (median (unmoved)) + " at no range");
        }

        // No loops, through a rate or a phase.
        {
            WavefrontsProcessor processor;
            auto& engine = processor.modulation;
            check (engine.wouldLoop (lfoPhaseTarget (2), 2) && ! engine.setAssignment (lfoPhaseTarget (2), { 2, 0.5f, 0.0f, false }),
                   "an LFO could move its own phase");
            engine.setAssignment (lfoRateTarget (3), { 2, 0.5f, 0.0f, false });     // LFO 3 moves LFO 4's rate
            engine.setAssignment (lfoPhaseTarget (4), { 3, 0.5f, 0.0f, false });    // LFO 4 moves LFO 5's phase
            check (engine.wouldLoop (lfoPhaseTarget (2), 4) && engine.wouldLoop (lfoRateTarget (2), 4) && ! engine.wouldLoop (lfoPhaseTarget (2), 5),
                   "an LFO could move the phase or rate of one moving it, round through a rate and a phase");
            check (getTargetName (lfoPhaseTarget (7)) == "LFO 8 Phase" && juce::String (getParameterID (lfoPhaseTarget (0))) == Engine::lfoPhaseID (0),
                   "an LFO's phase isn't named as a target, or isn't its Phase dial");
        }
    }

    /** A position that jumps (an LFO whose phase a sample and hold moves, moving it) crossfades from where it was to
        where it jumps to over a few milliseconds, so it doesn't click: the sound never steps from one sample to the
        next by more than it does with the position held anywhere in the table. */
    void checkPositionJumps()
    {
        using namespace Modulation;
        const auto table = Wavetables::indexOf ("Harmonic Sweep");

        const auto worstStep = [table] (bool jumping, float heldAt)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (ParamIDs::shape1, (float) table);
            processor.setParameterValue (ParamIDs::level2, 0.0f);
            processor.setParameterValue (ParamIDs::position (0), heldAt);

            if (jumping)
            {
                processor.setParameterValue (Engine::lfoShapeID (0), (float) sine);
                processor.setParameterValue (Engine::lfoRateID (0), 0.1f);
                processor.modulation.setAssignment (position1, { 0, 1.0f, 0.0f, false });
                processor.setParameterValue (Engine::lfoShapeID (1), (float) sampleAndHold);
                processor.setParameterValue (Engine::lfoRateID (1), 8.0f);
                processor.modulation.setAssignment (lfoPhaseTarget (0), { 1, 1.0f, 0.0f, false });
            }

            for (int i = 0; i < 300 && Wavetables::tryGet (table) == nullptr; ++i)
                juce::Thread::sleep (10);

            juce::AudioBuffer<float> buffer (2, 512);
            float last = 0.0f, worst = 0.0f;
            int jumps = 0;

            for (int b = 0; b < 3 * 48000 / 512; ++b)
            {
                juce::MidiBuffer midi;
                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 45, 1.0f), 0);
                processor.processBlock (buffer, midi);

                for (int i = 0; i < 512; ++i)
                {
                    const auto x = buffer.getSample (0, i);
                    if (b >= 20)
                        worst = juce::jmax (worst, std::abs (x - last));
                    last = x;
                }

                jumps = processor.modulation.getJumps (position1);
            }

            return std::pair { worst, jumps };
        };

        auto held = 0.0f;
        for (const auto at : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            held = juce::jmax (held, worstStep (false, at).first);

        const auto [jumped, jumps] = worstStep (true, 0.5f);
        check (jumps > 10 && jumped < held * 1.05f, "a position jumping " + juce::String (jumps) + " times steps by up to " + juce::String (jumped)
                                                       + " from sample to sample, against " + juce::String (held) + " held anywhere");
    }

    /** Some hosts send empty blocks between real ones, to pass on parameter changes. An envelope or LFO moving a
        position still shows where it's moved it, rather than where the position's set, whatever the last block was. */
    void checkEmptyBlocks()
    {
        using namespace Modulation;

        const auto highest = [] (int source)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (ParamIDs::position (0), 0.2f);
            processor.modulation.setAssignment (position1, { source, 0.5f, 0.0f, false });

            juce::AudioBuffer<float> buffer (2, 512), empty (2, 0);
            auto most = 0.0f;

            for (int b = 0; b < 100; ++b)
            {
                juce::MidiBuffer midi, none;
                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);

                processor.processBlock (buffer, midi);
                processor.processBlock (empty, none);
                most = juce::jmax (most, processor.getMovedPosition (position1));
            }

            return most;
        };

        const auto byEnvelope = highest (envelopeSource (0)), byLfo = highest (0);
        check (byEnvelope > 0.5f && byLfo > 0.35f, "with empty blocks between, an envelope moved a position to "
                                                     + juce::String (byEnvelope) + " and an LFO to " + juce::String (byLfo) + " as shown");
    }

    /** An LFO's amplitude shrinks its wave, and its centre (or base, unipolar) moves it through the room left over,
        never past either end. */
    void checkLfoAmplitude()
    {
        using namespace Modulation;

        // How low and high a square on LFO 1 moves Reverb Osc 1 Mix, at its full range, over a second.
        const auto swing = [] (float amplitude, float centre, bool unipolar, float base)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (Engine::lfoShapeID (0), (float) square);
            processor.setParameterValue (Engine::lfoRateID (0), 4.0f);
            processor.setParameterValue (Engine::lfoUnipolarID (0), unipolar ? 1.0f : 0.0f);
            processor.setParameterValue (Engine::lfoAmplitudeID (0), amplitude);
            processor.setParameterValue (Engine::lfoCentreID (0), centre);
            processor.setParameterValue (Engine::lfoBaseID (0), base);
            processor.modulation.setAssignment (reverbMix1, { 0, 1.0f, 0.0f, false });

            auto lowest = 2.0f, highest = -2.0f;
            run (processor, 48000 / 512, {}, [&]
            {
                for (int i = 0; i < 512; ++i)
                {
                    const auto offset = processor.modulation.getOffset (reverbMix1, i);
                    lowest = juce::jmin (lowest, offset);
                    highest = juce::jmax (highest, offset);
                }
            });

            return std::pair { lowest, highest };
        };

        // A bipolar LFO at 100% range moves a control half its travel either way; unipolar, its whole travel up.
        const auto expect = [&swing] (float amplitude, float centre, bool unipolar, float base, float low, float high)
        {
            const auto got = swing (amplitude, centre, unipolar, base);
            check (std::abs (got.first - low) < 0.001f && std::abs (got.second - high) < 0.001f,
                   juce::String (unipolar ? "unipolar" : "bipolar") + " at amplitude " + juce::String (amplitude) + ", centre "
                       + juce::String (centre) + ", base " + juce::String (base) + " swung from " + juce::String (got.first)
                       + " to " + juce::String (got.second) + ", not " + juce::String (low) + " to " + juce::String (high));
        };

        expect (1.0f, 0.0f, false, 0.0f, -0.5f, 0.5f);
        expect (1.0f, 1.0f, false, 0.0f, -0.5f, 0.5f);      // no room to move at full amplitude
        expect (0.9f, 0.0f, false, 0.0f, -0.45f, 0.45f);    // -0.9 to 0.9
        expect (0.9f, 1.0f, false, 0.0f, -0.4f, 0.5f);      // -0.8 to 1, the top at the top
        expect (0.9f, -1.0f, false, 0.0f, -0.5f, 0.4f);     // -1 to 0.8
        expect (0.9f, 0.0f, true, 0.0f, 0.0f, 0.9f);
        expect (0.9f, 0.0f, true, 1.0f, 0.1f, 1.0f);
        expect (0.5f, 0.0f, true, 0.5f, 0.25f, 0.75f);
        expect (0.5f, 1.0f, true, 0.0f, 0.0f, 0.5f);        // the centre does nothing unipolar

        // The pictures draw it the same way, a unipolar wave from the bottom.
        const LfoScale unipolar { 0.9f, 0.0f, 1.0f, true };
        check (std::abs (unipolar.applyDrawn (-1.0f) - -0.8f) < 0.0001f && std::abs (unipolar.applyDrawn (1.0f) - 1.0f) < 0.0001f,
               "a unipolar wave isn't drawn as it moves controls");
    }

    /** An LFO's phase shifts its wave for everything it moves, so a retriggered triangle can start each note at its
        bottom; a control's own phase shifts it on top. */
    void checkLfoPhase()
    {
        using namespace Modulation;

        // Where a retriggered triangle on LFO 1, at its full range, has Reverb Osc 1 Mix as a note starts.
        const auto startOf = [] (float degrees, float ownPhase)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (Engine::lfoShapeID (0), (float) triangle);
            processor.setParameterValue (Engine::lfoRateID (0), 1.0f);
            processor.setParameterValue (Engine::lfoRetriggerID (0), 1.0f);
            processor.setParameterValue (Engine::lfoPhaseID (0), degrees);
            processor.modulation.setAssignment (reverbMix1, { 0, 1.0f, ownPhase, false });
            run (processor, 30);

            juce::MidiBuffer played;
            played.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
            run (processor, 1, played);
            return processor.modulation.getOffset (reverbMix1, 0);
        };

        const auto unshifted = startOf (0.0f, 0.0f), bottom = startOf (270.0f, 0.0f), top = startOf (90.0f, 0.0f);
        check (std::abs (unshifted) < 0.01f, "an unshifted triangle started a note at " + juce::String (unshifted));
        check (std::abs (bottom + 0.5f) < 0.01f, "a triangle shifted 270 degrees started a note at " + juce::String (bottom) + ", not its bottom");
        check (std::abs (top - 0.5f) < 0.01f, "a triangle shifted 90 degrees started a note at " + juce::String (top) + ", not its top");

        // A control's own phase takes a quarter back off it.
        const auto both = startOf (90.0f, 0.25f);
        check (std::abs (both) < 0.01f, "the LFO's phase and a control's own didn't add up: " + juce::String (both));
    }

    /** LFOs and envelopes moving LFOs' rates, with no loops. */
    void checkLfoRates()
    {
        using namespace Modulation;

        // An LFO can't move its own rate, nor round in a loop through others, which a loaded sound can't have either.
        {
            WavefrontsProcessor processor;
            auto& engine = processor.modulation;
            const auto byLfo = [] (int lfo) { return Assignment { lfo, 0.5f, 0.0f, false }; };

            check (! engine.setAssignment (lfo1Rate, byLfo (0)) && ! engine.isModulated (lfo1Rate), "LFO 1 moved its own rate");
            check (engine.setAssignment (lfo2Rate, byLfo (0)), "LFO 1 couldn't move LFO 2's rate");
            check (engine.setAssignment (lfo3Rate, byLfo (1)), "LFO 2 couldn't move LFO 3's rate");
            check (engine.wouldLoop (lfo1Rate, 2) && ! engine.setAssignment (lfo1Rate, byLfo (2)) && ! engine.isModulated (lfo1Rate),
                   "LFO 3 moved LFO 1's rate, round in a loop");
            check (engine.wouldLoop (lfo2Rate, 2) && ! engine.wouldLoop (lfo2Rate, 3) && ! engine.wouldLoop (chorusRate, 0),
                   "the loops weren't found as they are");
            check (engine.setAssignment (lfo1Rate, byLfo (3)), "LFO 4 couldn't move LFO 1's rate, at the head of the line");
            check (engine.setAssignment (lfo1Rate, { envelopeSource (0), 0.5f, 0.0f, false })
                       && engine.setAssignment (lfo1Rate, { velocitySource, 0.5f, 0.0f, false }),
                   "an envelope or velocity couldn't move an LFO's rate");

            // LFO 3's rate moved by an envelope in LFO 2's place, it's free to move LFO 2's rate.
            check (! engine.setAssignment (lfo2Rate, byLfo (2)), "LFO 3 moved LFO 2's rate while LFO 2 moved its own");
            engine.setAssignment (lfo3Rate, { envelopeSource (1), 0.5f, 0.0f, false });
            check (engine.setAssignment (lfo2Rate, byLfo (2)), "LFO 3 couldn't move LFO 2's rate once LFO 2 let go of its own");

            juce::ValueTree tree (Engine::treeType);
            for (const auto& [target, lfo] : { std::pair { "lfo2Rate", 0 }, std::pair { "lfo1Rate", 1 } })
                tree.appendChild (juce::ValueTree ("Assignment", { { "target", target }, { "source", lfo }, { "range", 0.5f } }), nullptr);

            engine.fromValueTree (tree);
            check (engine.getAssignment (lfo2Rate, motionSlot).source == 0 && ! engine.isModulated (lfo1Rate),
                   "a sound with a loop in it loaded it");
        }

        // How many cycles LFO 1 runs in two seconds, at 1 Hz, with something moving its rate.
        const auto cyclesWith = [] (std::function<void (WavefrontsProcessor&)> setUp)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            processor.setParameterValue (Engine::lfoRateID (0), 1.0f);
            setUp (processor);

            juce::MidiBuffer played;
            played.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
            auto cycles = 0;
            auto last = processor.modulation.getLfoPhase (0);

            run (processor, 2 * 48000 / 512, played, [&]
            {
                const auto now = processor.modulation.getLfoPhase (0);
                cycles += now < last ? 1 : 0;
                last = now;
            });

            return cycles;
        };

        const auto unmoved = cyclesWith ([] (WavefrontsProcessor&) {});
        check (unmoved >= 1 && unmoved <= 2, "LFO 1 at 1 Hz ran " + juce::String (unmoved) + " cycles in two seconds");

        // Env 1 holding at 70%, at a quarter of the range, moves it 17.5% of the way through 0.02 to 200 Hz's four
        // decades: five times as fast.
        const auto byEnvelope = cyclesWith ([] (WavefrontsProcessor& p)
        {
            p.modulation.setAssignment (lfo1Rate, { envelopeSource (0), 0.25f, 0.0f, false });
        });
        check (byEnvelope >= 9 && byEnvelope <= 11, "Env 1 moving LFO 1's rate ran it " + juce::String (byEnvelope) + " cycles");

        // LFO 2, a unipolar square at 0.5 Hz, at a quarter of the range, runs it ten times as fast for a second, then
        // as set.
        const auto byLfo = cyclesWith ([] (WavefrontsProcessor& p)
        {
            p.setParameterValue (Engine::lfoShapeID (1), (float) square);
            p.setParameterValue (Engine::lfoRateID (1), 0.5f);
            p.setParameterValue (Engine::lfoUnipolarID (1), 1.0f);
            p.modulation.setAssignment (lfo1Rate, { 1, 0.25f, 0.0f, false });
        });
        check (byLfo >= 10 && byLfo <= 12, "LFO 2 moving LFO 1's rate ran it " + juce::String (byLfo) + " cycles");
    }

    void checkFilters()
    {
        const auto near = [] (float a, float b, float tolerance) { return std::abs (a - b) <= tolerance; };
        constexpr double rate = 48000.0;

        FilterStage::Settings low;
        low.on = true;
        low.type = FilterType::lowPass;
        low.cutoff = 1000.0f;
        low.resonance = 0.0f;
        check (near (FilterStage::responseAt (low, 1000.0f, rate), 0.7071f, 0.02f),
               "a low pass without resonance isn't 3 dB down at its cutoff: " + juce::String (FilterStage::responseAt (low, 1000.0f, rate)));
        check (near (FilterStage::responseAt (low, 50.0f, rate), 1.0f, 0.02f), "a low pass cuts low frequencies");
        check (FilterStage::responseAt (low, 10000.0f, rate) < 0.02f, "a low pass lets high frequencies through");

        auto high = low;
        high.type = FilterType::highPass;
        check (FilterStage::responseAt (high, 100.0f, rate) < 0.02f, "a high pass lets low frequencies through");
        check (near (FilterStage::responseAt (high, 15000.0f, rate), 1.0f, 0.05f), "a high pass cuts high frequencies");

        auto notch = low;
        notch.type = FilterType::notch;
        notch.depth = 40.0f;
        check (near (juce::Decibels::gainToDecibels (FilterStage::responseAt (notch, 1000.0f, rate)), -40.0f, 1.0f),
               "a 40 dB notch isn't 40 dB deep at its cutoff");
        check (near (FilterStage::responseAt (notch, 100.0f, rate), 1.0f, 0.05f), "a notch cuts far from its cutoff");

        // Together: a high pass at 200 Hz and a low pass at 5 kHz let the middle through and cut both ends.
        auto band = high;
        band.cutoff = 200.0f;
        auto top = low;
        top.cutoff = 5000.0f;
        const std::vector<FilterStage::Settings> both { band, top };
        check (near (FiltersPage::responseAt (both, 1000.0f, rate), 1.0f, 0.05f), "two filters together cut the middle");
        check (FiltersPage::responseAt (both, 30.0f, rate) < 0.05f && FiltersPage::responseAt (both, 18000.0f, rate) < 0.1f,
               "two filters together don't cut both ends");
        auto off = top;
        off.on = false;
        check (near (FiltersPage::responseAt ({ band, off }, 10000.0f, rate), 1.0f, 0.05f), "a filter that's off still cuts");

        // A low pass on a note: quieter than without it, unless neither oscillator goes through it.
        const auto play = [] (bool on, bool sends, float* cutoffShown)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (rate, 512);
            processor.setParameterValue (ParamIDs::filter (0, "On"), on ? 1.0f : 0.0f);
            processor.setParameterValue (ParamIDs::filter (0, "Type"), 0.0f);
            processor.setParameterValue (ParamIDs::filter (0, "Cutoff"), 150.0f);
            processor.setParameterValue (ParamIDs::filter (0, "Osc1"), sends ? 1.0f : 0.0f);
            processor.setParameterValue (ParamIDs::filter (0, "Osc2"), sends ? 1.0f : 0.0f);

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 72, 0.8f), 0);
            double sum = 0.0;

            for (int block = 0; block < 40; ++block)
            {
                processor.processBlock (buffer, midi);
                midi.clear();
                if (block >= 10)
                    sum += rms (buffer.getReadPointer (0), 512);
                juce::Thread::sleep (2);
            }

            if (cutoffShown != nullptr)
                *cutoffShown = processor.getShownFilter (0).cutoff;
            return (float) sum;
        };

        float shownCutoff = 0.0f;
        const auto plain = play (false, true, nullptr), filtered = play (true, true, &shownCutoff), bypassed = play (true, false, nullptr);
        check (filtered < plain * 0.5f, "a low pass at 150 Hz hardly quietens a C5: " + juce::String (filtered / plain));
        check (near (bypassed, plain, plain * 0.02f), "a filter neither oscillator goes through changes the sound");
        check (near (shownCutoff, 150.0f, 1.0f), "the screen is shown a cutoff of " + juce::String (shownCutoff));
        // An LFO on a cutoff moves the cutoff the screen shows, with or without a note.
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (rate, 512);
            processor.setParameterValue (ParamIDs::filter (0, "On"), 1.0f);
            processor.modulation.setAssignment (Modulation::filterTarget (0, Modulation::cutoffControl), { 1, 1.0f, 0.0f, false });

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            float lowest = 1.0e6f, highest = 0.0f;

            for (int block = 0; block < 60; ++block)
            {
                processor.processBlock (buffer, midi);
                const auto cutoff = processor.getShownFilter (0).cutoff;
                lowest = juce::jmin (lowest, cutoff);
                highest = juce::jmax (highest, cutoff);
            }

            check (highest > lowest * 4.0f, "an LFO on a cutoff hardly moves the cutoff shown: " + juce::String (lowest) + " to " + juce::String (highest));
        }

        std::cout << "Filters: a 150 Hz low pass leaves " << filtered / plain << " of a C5\n";
    }

    /** Presets, as EZ Synth has them: the factory ones load and play, a preset saves and loads the whole sound, and
        the sound shows as edited once it's changed. */
    void checkPresets()
    {
        // Every factory preset is in a category, uses tables that exist, and plays a note that's neither silent nor
        // too loud.
        const auto names = WavefrontsProcessor::getFactoryPresetNames();
        check (names.size() == (int) FactoryPresets::all().size(), "factory presets share a name");

        for (const auto& name : names)
        {
            WavefrontsProcessor processor;
            processor.prepareToPlay (48000.0, 512);
            check (processor.loadFactoryPreset (name), "factory preset " + name + " didn't load");
            check (processor.isFactoryPreset() && processor.getPresetName() == name, name + " isn't shown as loaded");
            check (! processor.isPresetEdited(), name + " shows as edited as it loads");

            const auto category = WavefrontsProcessor::getFactoryPresetCategory (name);
            check (category != WavefrontsProcessor::otherCategory && WavefrontsProcessor::getPresetCategories().contains (category),
                   name + " has no category of its own");

            const auto byVelocity = processor.modulation.getAssignment (Modulation::volume, Modulation::velocitySlot);
            check (byVelocity.isActive() && byVelocity.source == Modulation::velocitySource && ! byVelocity.inverted,
                   name + " doesn't have velocity turn softer notes down");

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.9f), 0);
            float loudest = 0.0f;
            bool finite = true;

            for (int block = 0; block < 200; ++block)
            {
                processor.processBlock (buffer, midi);
                midi.clear();
                loudest = juce::jmax (loudest, buffer.getMagnitude (0, 512));

                for (int i = 0; i < 512; ++i)
                    finite = finite && std::isfinite (buffer.getSample (0, i));

                juce::Thread::sleep (1);
            }

            check (finite, name + " plays a sample that isn't a number");
            check (loudest > 0.02f && loudest < 1.5f, name + " peaks at " + juce::String (loudest));
        }

        {
            WavefrontsProcessor processor;
            check (! processor.loadFactoryPreset ("No Such Preset"), "a factory preset that isn't there loaded");
            check (processor.getPresetName() == WavefrontsProcessor::initPresetName && ! processor.isPresetEdited(),
                   "the synth doesn't start as Init, unedited");
        }

        // Saving and loading a preset: the whole sound, its category and label, and its name from its file.
        const juce::TemporaryFile presetFile (WavefrontsProcessor::presetExtension);
        const auto file = presetFile.getFile();
        {
            WavefrontsProcessor saved;
            saved.loadFactoryPreset ("Phaser Wash");
            saved.setParameterValue (ParamIDs::level2, 0.25f);
            check (saved.isPresetEdited(), "changing a control doesn't show the preset as edited");
            check (saved.savePreset (file, "Pads", "Mine"), "a preset couldn't be saved");
            check (! saved.isPresetEdited() && ! saved.isFactoryPreset() && saved.getPresetFile() == file,
                   "a saved preset isn't shown as the user's own, unedited");
            check (WavefrontsProcessor::getPresetCategory (file) == "Pads", "a preset's category wasn't saved");
            check (WavefrontsProcessor::getPresetLabel (file) == "Mine", "a preset's label wasn't saved");

            saved.modulation.setAssignment (Modulation::level1, { 0, 0.5f, 0.0f, false });
            check (saved.isPresetEdited(), "changing what moves a control doesn't show the preset as edited");

            WavefrontsProcessor loaded;
            check (loaded.loadPreset (file), "a saved preset didn't load");
            check (juce::approximatelyEqual (loaded.parameters.getRawParameterValue (ParamIDs::level2)->load(), 0.25f),
                   "a preset didn't bring its controls");
            check (loaded.modulation.getAssignment (Modulation::position1, Modulation::motionSlot).source == 0, "a preset didn't bring what moves its controls");
            check (! loaded.modulation.getAssignment (Modulation::level1, Modulation::motionSlot).isActive(), "a preset brought a change made after saving it");
            check (loaded.getPresetName() == file.getFileNameWithoutExtension() && loaded.getPresetCategory() == "Pads",
                   "a loaded preset isn't named after its file, in its category");
            check (! loaded.isPresetEdited(), "a preset shows as edited as it loads");

            // Init puts everything back.
            loaded.loadInitPreset();
            check (! loaded.modulation.isModulated (Modulation::position1)
                       && juce::approximatelyEqual (loaded.parameters.getRawParameterValue (ParamIDs::level2)->load(), 0.7f),
                   "Init doesn't put the sound back as it starts");

            // A host's project keeps which preset it is.
            juce::MemoryBlock state;
            saved.getStateInformation (state);
            WavefrontsProcessor reopened;
            reopened.setStateInformation (state.getData(), (int) state.getSize());
            check (reopened.getPresetName() == saved.getPresetName() && reopened.isPresetEdited() && reopened.getPresetFile() == file,
                   "a project doesn't keep its preset's name, file and edited dot");
        }

        // A file that isn't a preset leaves the sound alone.
        {
            const juce::TemporaryFile junk (".wavefronts");
            junk.getFile().replaceWithText ("not a preset");
            WavefrontsProcessor processor;
            processor.loadFactoryPreset ("Glass Keys");
            check (! processor.loadPreset (junk.getFile()) && processor.getPresetName() == "Glass Keys", "a file that isn't a preset changed the sound");
        }

        // Favorites, in a file of the tests' own.
        {
            const juce::TemporaryFile favoritesFile (".txt");
            favorites::setFile (favoritesFile.getFile());
            check (! favorites::isFavorite ("Factory/Glass Keys"), "a preset's a favorite to begin with");
            favorites::setFavorite ("Factory/Glass Keys", true);
            check (favorites::isFavorite ("Factory/Glass Keys"), "starring a preset doesn't make it a favorite");
            favorites::setFavorite ("Factory/Glass Keys", false);
            check (! favorites::isFavorite ("Factory/Glass Keys"), "unstarring a preset leaves it a favorite");
            favorites::setFile ({});
        }

        std::cout << "Presets: " << names.size() << " factory presets checked\n";
    }

    /** Copying a table to draw on: curves taken through it, the fewest that come close, from any table. */
    void checkCopying()
    {
        std::map<int, int> counts;
        float worst = 0.0f;
        juce::String worstName;

        for (int index = 0; index < Wavetables::firstCustom(); ++index)
        {
            const auto curves = Wavetables::curvesFrom (index);
            const auto error = Wavetables::curveError (index, curves);
            ++counts[(int) curves.size()];

            check (curves.size() >= (size_t) Wavetables::fewestCurves && curves.size() <= (size_t) Wavetables::mostCurves,
                   Wavetables::names()[index] + " copies as " + juce::String ((int) curves.size()) + " curves");
            check (curves.size() == (size_t) Wavetables::mostCurves || error <= 0.1f,
                   Wavetables::names()[index] + " copies with fewer curves than it needs");

            for (const auto& curve : curves)
                for (const auto value : curve)
                    check (std::isfinite (value) && std::abs (value) <= 1.0f, Wavetables::names()[index] + " copies outside -1 to 1");

            if (error > worst)
            {
                worst = error;
                worstName = Wavetables::names()[index];
            }

            if (std::getenv ("WAVEFRONTS_LIST_COPIES") != nullptr)
                std::cout << "  " << Wavetables::names()[index] << ": " << curves.size() << " curves, " << juce::roundToInt (error * 100.0f) << "% off\n";
        }

        // A sine is a sine all the way through, so two curves copy it exactly, each one the sine.
        {
            const auto sine = Wavetables::curvesFrom (Wavetables::indexOf ("Basic Shapes"), 2);
            check (sine.size() == 2 && std::abs (sine[0][64] - 1.0f) < 0.02f && std::abs (sine[0][0]) < 0.02f,
                   "Basic Shapes doesn't start on a sine");
        }

        // Asked for a count, it's that many; a drawn table gives back its own curves.
        check (Wavetables::curvesFrom (Wavetables::indexOf ("Glass"), 7).size() == 7, "a copy doesn't take the curves asked for");

        // A copy kept as a table plays its curves: as many as 32 of them, saved and loaded with the rest.
        {
            const auto source = Wavetables::indexOf ("Harmonic Sweep");
            const auto curves = Wavetables::curvesFrom (source);
            Wavetables::deleteCustom (Wavetables::firstCustom() + Wavetables::numCustom - 1);   // a slot free for it
            const auto index = Wavetables::addCustom (curves);
            check (index >= 0 && Wavetables::curvesOf (index) == curves, "a copy with " + juce::String ((int) curves.size()) + " curves wasn't kept");

            if (index >= 0)
            {
                const auto& made = Wavetables::get (index);
                const auto& original = Wavetables::get (source);
                double difference = 0.0, loudness = 0.0;

                for (int f = 0; f < Wavetables::numFrames; ++f)
                    for (int i = 0; i < 256; ++i)
                    {
                        const auto a = (double) original.frame (3, f)[i], b = (double) made.frame (3, f)[i];
                        difference += (a - b) * (a - b);
                        loudness += a * a;
                    }

                check (std::sqrt (difference / loudness) < 0.25, "a copy plays far from the table it copies: "
                                                                    + juce::String (std::sqrt (difference / loudness)));
                Wavetables::deleteCustom (index);
            }
        }

        std::cout << "Copying: curves needed";
        for (const auto& [count, tables] : counts)
            std::cout << "  " << count << ": " << tables;
        std::cout << "; furthest off " << worstName << ", " << juce::roundToInt (worst * 100.0f) << "%\n";
    }

    /** Making tables from samples: a pitched sound's cycles found and lined up, a sound with no pitch sliced, and
        the tables kept, saved with a sound, and brought back. */
    /** Another synth's wavetable file read into a sample slot: its frame length found, each frame's harmonics kept
        in their own places, a long one cut down to 256 cycles, and the table saved with its frame length. */
    void checkImport()
    {
        // A wavetable file of frames of a frameSize each: frame f is harmonic (f % 8) + 1, at a height rising with f.
        const auto write = [] (const juce::File& file, int frameSize, int frames)
        {
            juce::AudioBuffer<float> buffer (1, frameSize * frames);
            for (int f = 0; f < frames; ++f)
                for (int n = 0; n < frameSize; ++n)
                    buffer.setSample (0, f * frameSize + n, (float) ((0.2 + 0.6 * f / juce::jmax (1, frames - 1))
                                                                      * std::sin (juce::MathConstants<double>::twoPi * (f % 8 + 1) * n / frameSize)));
            file.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
            const auto options = juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (32);
            if (auto writer = wav.createWriterFor (stream, options))
                writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
        };

        // How much of each harmonic a cycle holds.
        const auto harmonic = [] (const Wavetables::Cycle& cycle, int k)
        {
            std::complex<double> sum;
            for (int n = 0; n < Wavetables::cycleSize; ++n)
                sum += (double) cycle[(size_t) n] * std::polar (1.0, -juce::MathConstants<double>::twoPi * k * n / Wavetables::cycleSize);
            return std::abs (sum) * 2.0 / Wavetables::cycleSize;
        };

        const juce::TemporaryFile file (".wav");
        write (file.getFile(), 2048, 16);
        const auto read = WavetableFile::read (file.getFile());
        const auto& cycles = read.table.cycles;
        check (read.error.isEmpty() && cycles.size() == 16 && read.framesInFile == 16 && read.table.frameSize == 2048 && read.table.isImported(),
               "a wavetable file of 16 frames of 2048 came in as " + juce::String ((int) cycles.size()) + " cycles: " + read.error);

        if (cycles.size() == 16)
        {
            auto inPlace = true;
            for (int f = 0; f < 16; ++f)
                inPlace = inPlace && harmonic (cycles[(size_t) f], f % 8 + 1) > 0.1 && harmonic (cycles[(size_t) f], (f + 1) % 8 + 1) < 1.0e-3;
            check (inPlace, "an imported frame's harmonic moved");
            check (std::abs (harmonic (cycles.back(), 8) - 1.0) < 0.01 && std::abs (harmonic (cycles.front(), 1) - 0.25) < 0.01,
                   "imported frames didn't keep their heights against the tallest");
        }

        // One of 256 frames keeps every one; a longer one keeps 256, from its first to its last.
        const juce::TemporaryFile fullFile (".wav");
        write (fullFile.getFile(), 2048, 256);
        const auto fullRead = WavetableFile::read (fullFile.getFile());
        check (fullRead.table.cycles.size() == 256 && harmonic (fullRead.table.cycles[101], 101 % 8 + 1) > 0.3,
               "a wavetable file of 256 frames didn't keep every one");

        const juce::TemporaryFile longFile (".wav");
        write (longFile.getFile(), 1024, 515);
        const auto longRead = WavetableFile::read (longFile.getFile());
        check (longRead.table.cycles.size() == 256 && longRead.framesInFile == 515
                   && harmonic (longRead.table.cycles.back(), 514 % 8 + 1) > 0.5,
               "a wavetable file of 515 frames didn't keep 256, last to last");

        // Shorter frames, and the length a Serum or Surge file gives.
        const juce::TemporaryFile shortFile (".wav");
        write (shortFile.getFile(), 256, 3);
        const auto shortRead = WavetableFile::read (shortFile.getFile());
        check (shortRead.table.frameSize == 256 && shortRead.table.cycles.size() == 3 && harmonic (shortRead.table.cycles[2], 3) > 0.5,
               "a file of 3 frames of 256 came in with frames of " + juce::String (shortRead.table.frameSize));

        const auto chunked = [] (const char* id, std::initializer_list<juce::uint8> body)
        {
            juce::MemoryOutputStream out;
            out.write ("RIFF\0\0\0\0WAVE", 12);
            out.write (id, 4);
            out.writeInt ((int) body.size());
            for (auto b : body) out.writeByte ((char) b);
            out.write ("data\0\0\0\0", 8);
            return out.getMemoryBlock();
        };
        check (WavetableFile::frameSizeOf (chunked ("clm ", { '<', '!', '>', '1', '0', '2', '4', ' ', '0', '0' }), 4096) == 1024,
               "Serum's chunk didn't give its frame length");
        check (WavetableFile::frameSizeOf (chunked ("srge", { 1, 0, 0, 0, 0, 2, 0, 0 }), 4096) == 512, "Surge's chunk didn't give its frame length");
        check (WavetableFile::frameSizeOf ({}, 6144) == 2048 && WavetableFile::frameSizeOf ({}, 3000) == 3000 && WavetableFile::frameSizeOf ({}, 5000) == 0,
               "a wavetable file's frame length wasn't guessed as it should be");

        const juce::TemporaryFile notSound (".wav");
        notSound.getFile().replaceWithText ("not a sound");
        check (! WavetableFile::read (notSound.getFile()).error.isEmpty(), "a file that isn't a sound was read as a wavetable");

        // Kept in a sample slot, with no Edit (it can't open in the loader), and saved with its frame length.
        const juce::TemporaryFile sampledFile (".xml");
        Wavetables::useSampledFile (sampledFile.getFile());
        const auto index = Wavetables::addSampled (read.table);
        check (Wavetables::isImported (index) && Wavetables::nameOf (index) == file.getFile().getFileNameWithoutExtension(),
               "an imported table wasn't kept as one, by its file's name");
        const auto xml = Wavetables::sampledToXml (Wavetables::sampledOf (index), "Table");
        const auto back = Wavetables::sampledFromXml (*xml);
        check (back.frameSize == 2048 && back.cycles.size() == 16 && ! back.isResynthesised(), "an imported table didn't save as one");
        Wavetables::deleteSampled (index);
        check (! Wavetables::isImported (index), "a deleted imported table still counted as one");
    }

    void checkSamples()
    {
        constexpr double rate = 48000.0, pitch = 220.0, seconds = 2.0;

        // A sound that turns from a sine into a sawtooth-like wave over two seconds, wavering a little in pitch, saved
        // as a WAV file and read back.
        const juce::TemporaryFile wavFile (".wav");
        {
            juce::AudioBuffer<float> buffer (2, (int) (rate * seconds));
            double phase = 0.0;

            for (int n = 0; n < buffer.getNumSamples(); ++n)
            {
                const auto t = n / rate;
                const auto along = t / seconds;
                phase += pitch * (1.0 + 0.005 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * t)) / rate;
                double value = 0.0;

                for (int h = 1; h <= 20; ++h)
                    value += (h == 1 ? 1.0 : along) * std::sin (juce::MathConstants<double>::twoPi * h * phase) / h;

                buffer.setSample (0, n, (float) (0.5 * value));
                buffer.setSample (1, n, (float) (0.5 * value));
            }

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream (wavFile.getFile().createOutputStream());
            const auto options = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24);
            if (auto writer = wav.createWriterFor (stream, options))
                writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
        }

        juce::String error;
        const auto audio = SampleAnalysis::load (wavFile.getFile(), error);
        check (audio.has_value(), "a WAV file didn't load: " + error);

        if (! audio)
            return;

        check (std::abs (audio->getLength() - seconds) < 0.01, "a sample's length is " + juce::String (audio->getLength()));

        const auto result = SampleAnalysis::analyse (*audio, 0.0, audio->getLength(), 16);
        check (std::abs (result.pitch - pitch) < 3.0, "a 220 Hz sample's pitch was found as " + juce::String (result.pitch));
        check (result.cycles.size() == 16 && result.positions.front() < 0.001 && result.positions.back() > 1.9,
               "the cycles aren't spread from start to end");

        // The first cycle is a sine, turned to start rising through the middle; the last has the sawtooth's
        // harmonics. Every cycle starts the same way, so neighbours line up.
        const auto& first = result.cycles.front();
        check (std::abs (first[0]) < 0.05f && std::abs (first[Wavetables::cycleSize / 4] - 1.0f) < 0.05f,
               "the first cycle isn't a sine starting at zero: " + juce::String (first[0]) + ", " + juce::String (first[256]));

        auto lineUp = 0.0f;
        for (size_t c = 1; c < result.cycles.size(); ++c)
        {
            double sum = 0.0, a2 = 0.0, b2 = 0.0;
            for (int i = 0; i < Wavetables::cycleSize; ++i)
            {
                sum += result.cycles[c - 1][(size_t) i] * result.cycles[c][(size_t) i];
                a2 += result.cycles[c - 1][(size_t) i] * result.cycles[c - 1][(size_t) i];
                b2 += result.cycles[c][(size_t) i] * result.cycles[c][(size_t) i];
            }
            lineUp = juce::jmax (lineUp, 1.0f - (float) (sum / std::sqrt (a2 * b2)));
        }
        check (lineUp < 0.05f, "neighbouring cycles don't line up: " + juce::String (lineUp));

        // Part of it, from a start to an end.
        const auto part = SampleAnalysis::analyse (*audio, 0.5, 1.0, 3);
        check (part.cycles.size() == 3 && std::abs (part.positions.front() - 0.5) < 0.001 && part.positions.back() < 1.0,
               "a stretch of a sample isn't where its cycles come from");

        // Noise has no pitch, so it's sliced.
        {
            auto noise = *audio;
            juce::Random random (7);
            for (auto& value : noise.samples)
                value = random.nextFloat() * 2.0f - 1.0f;

            const auto sliced = SampleAnalysis::analyse (noise, 0.0, noise.getLength(), 8);
            check (juce::exactlyEqual (sliced.pitch, 0.0) && sliced.cycles.size() == 8, "noise was given a pitch of " + juce::String (sliced.pitch));
        }

        // Kept in the Sample category, in a file of the tests' own, and saved with a sound.
        const juce::TemporaryFile sampledFile (".xml");
        Wavetables::useSampledFile (sampledFile.getFile());

        Wavetables::Sampled sampled;
        sampled.cycles = result.cycles;
        sampled.source = wavFile.getFile().getFullPathName();
        sampled.end = audio->getLength();
        sampled.name = "Bright Pad";
        const auto index = Wavetables::addSampled (sampled);
        check (Wavetables::nameOf (index) == "Bright Pad", "a sample table isn't shown by its name");
        check (index == Wavetables::firstSampled() && Wavetables::isLoaded (index), "a table made from a sample didn't go in Sample 1");
        check (Wavetables::tablesIn (Wavetables::categories().indexOf ("Sample")).size() == 1, "the Sample category doesn't show it alone");
        check (! Wavetables::isCustom (index) && Wavetables::isSampled (index), "a sample table counts as drawn");

        const auto kept = Wavetables::sampledOf (index);
        auto worst = 0.0f;
        for (size_t c = 0; c < kept.cycles.size(); ++c)
            for (int i = 0; i < Wavetables::cycleSize; ++i)
                worst = juce::jmax (worst, std::abs (kept.cycles[c][(size_t) i] - result.cycles[c][(size_t) i]));
        check (worst < 1.0e-4f && kept.source == sampled.source, "a sample table isn't kept as it was made");

        // Its table plays its cycles: the first frame a sine.
        {
            const auto& table = Wavetables::get (index);
            const auto* frame = table.frame (3, 0);
            check (std::abs (frame[64] - 1.0f) < 0.05f, "a sample table's first frame isn't its first cycle");
        }

        // Saved with a sound and brought back, as a drawn table is.
        {
            WavefrontsProcessor saved;
            saved.setParameterValue (ParamIDs::shape2, (float) index);
            juce::MemoryBlock state;
            saved.getStateInformation (state);

            Wavetables::deleteSampled (index);
            check (! Wavetables::isLoaded (index), "a sample table wasn't deleted");

            WavefrontsProcessor loaded;
            loaded.setStateInformation (state.getData(), (int) state.getSize());
            check (Wavetables::isLoaded (index) && (int) loaded.parameters.getRawParameterValue (ParamIDs::shape2)->load() == index,
                   "a sound didn't bring back its sample table");
        }

        // Renamed, it keeps its slot and cycles; with no name, it goes by its slot's.
        {
            auto renamed = Wavetables::sampledOf (index);
            renamed.name = "Dark Pad";
            check (Wavetables::replaceSampled (index, renamed) && Wavetables::nameOf (index) == "Dark Pad"
                       && Wavetables::sampledOf (index).cycles.size() == result.cycles.size(),
                   "a sample table wasn't renamed");

            WavefrontsProcessor host;
            auto* shape = host.parameters.getParameter (ParamIDs::shape1);
            check (shape->getText (shape->convertTo0to1 ((float) index), 100) == "Dark Pad",
                   "a host shows a sample table by its slot, not its name");

            renamed.name = {};
            Wavetables::replaceSampled (index, renamed);
            check (Wavetables::nameOf (index) == "Sample 1", "a sample table with no name isn't called Sample 1");
        }

        Wavetables::deleteSampled (index);
        std::cout << "Samples: a 220 Hz sample's pitch found as " << result.pitch << " Hz, " << SampleAnalysis::describePitch (result.pitch) << "\n";
    }
}

/** Resynthesis: a short sound comes back all but sample for sample, pitched or not; a long one comes back with what
    its waveforms can't hold as noise; the table's kept with its replay; and a note replays it, each way a replay
    can go, or plays it as any other table, in tune. Every sound here is made up. */
static void checkResynthesis()
{
    constexpr double rate = 44100.0, twoPi = juce::MathConstants<double>::twoPi;

    const auto soundOf = [] (double seconds, const std::function<double (double)>& at)
    {
        SampleAnalysis::Audio audio;
        audio.sampleRate = rate;
        audio.samples.resize ((size_t) (seconds * rate));

        for (size_t n = 0; n < audio.samples.size(); ++n)
            audio.samples[n] = (float) at ((double) n / rate);

        return audio;
    };

    // Fading in and out over a few milliseconds, so nothing starts or ends with a step.
    const auto faded = [] (double t, double seconds)
    {
        return juce::jmin (1.0, t / 0.004, (seconds - t) / 0.004);
    };

    // How far a copy is from a sound, sample for sample, in decibels below the sound itself.
    const auto decibelsOff = [] (const std::vector<float>& sound, const std::vector<float>& copy, double gain = 1.0)
    {
        auto all = 0.0, off = 0.0;

        for (size_t n = 0; n < sound.size(); ++n)
        {
            const auto value = gain * (double) sound[n], other = n < copy.size() ? (double) copy[n] : 0.0;
            all += value * value;
            off += (value - other) * (value - other);
        }

        return 10.0 * std::log10 (juce::jmax (1.0e-30, all) / juce::jmax (1.0e-30, off));
    };

    const auto energyOf = [] (const std::vector<float>& sound, double from, double to)
    {
        auto sum = 0.0;
        for (auto n = (size_t) (from * rate); n < juce::jmin (sound.size(), (size_t) (to * rate)); ++n)
            sum += (double) sound[n] * sound[n];
        return sum;
    };

    // The pitch of a stretch of a sound: how often it repeats, by the shortest shift at which it lines up with
    // itself all but as well as it ever does.
    const auto pitchIn = [] (const std::vector<float>& sound, double from, double to)
    {
        const auto first = (int) (from * rate), last = juce::jmin ((int) sound.size(), (int) (to * rate));
        const auto longest = (int) (rate / 60.0), shortest = (int) (rate / 2500.0);
        const auto span = last - first - longest;
        std::vector<double> alike ((size_t) longest + 1, 0.0);
        auto best = 0.0;

        if (span < longest)
            return 0.0;

        for (int lag = shortest; lag <= longest; ++lag)
        {
            auto both = 0.0, here = 0.0, there = 0.0;

            for (int n = first; n < first + span; ++n)
            {
                both += (double) sound[(size_t) n] * sound[(size_t) (n + lag)];
                here += (double) sound[(size_t) n] * sound[(size_t) n];
                there += (double) sound[(size_t) (n + lag)] * sound[(size_t) (n + lag)];
            }

            alike[(size_t) lag] = both / std::sqrt (juce::jmax (1.0e-30, here * there));
            best = juce::jmax (best, alike[(size_t) lag]);
        }

        for (int lag = shortest + 1; lag < longest; ++lag)
        {
            const auto before = alike[(size_t) lag - 1], here = alike[(size_t) lag], after = alike[(size_t) lag + 1];

            if (here >= 0.9 * best && here >= before && here >= after)
            {
                const auto curve = before - 2.0 * here + after;
                return rate / (lag + (curve < 0.0 ? 0.5 * (before - after) / curve : 0.0));
            }
        }

        return 0.0;
    };

    Replaying::Settings bare;
    bare.noise = 0.0f;

    const juce::TemporaryFile sampledFile (".xml");
    Wavetables::useSampledFile (sampledFile.getFile());

    //==================================================================================================================
    // A quarter of a second of a bright note at 220 Hz, with vibrato, swelling and dying away: 55 cycles, few enough
    // to keep every one.
    constexpr double noteSeconds = 0.25;
    const auto note = soundOf (noteSeconds, [&] (double t)
    {
        const auto phase = 220.0 * t - 220.0 * 0.004 / (twoPi * 6.0) * std::cos (twoPi * 6.0 * t);
        auto value = 0.0;

        for (int h = 1; h <= 30; ++h)
            value += std::sin (twoPi * h * phase + 0.4 * h) / h * (1.0 + 0.5 * std::sin (twoPi * 3.0 * t + h));

        return 0.3 * value * faded (t, noteSeconds) * (0.4 + 0.6 * std::exp (-6.0 * t));
    });

    const auto made = Resynthesis::analyse (note, 0.0, noteSeconds);
    check (made.table.isResynthesised() && made.table.cycles.size() == (size_t) Wavetables::numFrames, "a note wasn't resynthesised into a table");

    if (! made.table.isResynthesised())
        return;

    auto stretchRate = 0.0;
    const auto stretch = Resynthesis::stretchOf (note, 0.0, noteSeconds, stretchRate);
    const auto noteTable = Wavetables::makeTable (made.table);
    const auto replayed = Replaying::render (*noteTable, rate, bare);
    const auto noteOff = decibelsOff (stretch, replayed);

    check (juce::approximatelyEqual (stretchRate, rate) && stretch.size() == note.samples.size(), "a stretch isn't the sample's own samples");
    check (std::abs (made.pitch - 220.0) < 2.0 && made.table.replay->rootNote == 57 && made.table.replay->pitched && made.table.replay->cycles == 1,
           "a 220 Hz note's pitch was found as " + juce::String (made.pitch) + ", its key as " + juce::String (made.table.replay->rootNote));
    check (made.whole && std::abs (made.cycles - 55.0) < 1.0 && made.held >= 19000.0,
           "a note of 55 cycles isn't kept whole: " + juce::String (made.cycles) + " cycles, up to " + juce::String (made.held) + " Hz");
    check (noteOff > 40.0, "a short note's replay is only " + juce::String (noteOff, 1) + " dB off the sample");
    check (made.closeness > 0.99 && made.exact > 0.999, "a short note's closeness is " + juce::String (made.closeness) + ", with " + juce::String (made.exact) + " in its waveforms");
    check (std::abs ((double) replayed.size() - noteSeconds * rate) < 3.0, "a replay isn't as long as its sample: " + juce::String ((int) replayed.size()));

    // The key that plays it as it was can be chosen, and how it's cut: the table remembers both.
    const auto chosen = Resynthesis::analyse (note, 0.0, noteSeconds, { Resynthesis::Way::slices, 48 });
    check (chosen.table.isResynthesised() && ! chosen.table.replay->pitched && chosen.table.replay->rootNote == 48
               && chosen.table.way == (int) Resynthesis::Way::slices && chosen.table.rootNote == 48 && juce::exactlyEqual (chosen.pitch, 0.0),
           "a table wasn't cut into slices with the key chosen for it");
    check (made.table.way == (int) Resynthesis::Way::closest && made.table.rootNote == -1, "a table says its key was chosen when it was found");

    //==================================================================================================================
    // A burst of noise with nothing above 12 kHz or so, dying away: no pitch, so it's cut into slices, few enough to
    // keep every one.
    constexpr double burstSeconds = 0.3;
    auto burst = soundOf (burstSeconds, [] (double) { return 0.0; });
    {
        juce::Random random (11);
        std::array<double, 6> stages {};

        for (size_t n = 0; n < burst.samples.size(); ++n)
        {
            const auto t = (double) n / rate;
            auto value = (double) random.nextFloat() * 2.0 - 1.0;

            for (auto& stage : stages)
                value = stage += 0.42 * (value - stage);

            burst.samples[n] = (float) (2.0 * value * faded (t, burstSeconds) * std::exp (-9.0 * t));
        }
    }

    const auto sliced = Resynthesis::analyse (burst, 0.0, burstSeconds);
    check (sliced.table.isResynthesised() && ! sliced.table.replay->pitched && juce::exactlyEqual (sliced.pitch, 0.0) && sliced.whole,
           "a burst of noise wasn't cut into slices and kept whole");

    if (sliced.table.isResynthesised())
    {
        const auto burstTable = Wavetables::makeTable (sliced.table);
        const auto burstOff = decibelsOff (Resynthesis::stretchOf (burst, 0.0, burstSeconds, stretchRate), Replaying::render (*burstTable, rate, bare));
        check (burstOff > 30.0 && sliced.closeness > 0.99,
               "a burst of noise's replay is only " + juce::String (burstOff, 1) + " dB off the sample, closeness " + juce::String (sliced.closeness));
        std::cout << "Resynthesis: a note's replay is " << juce::String (noteOff, 1) << " dB off its sample, a burst of noise's " << juce::String (burstOff, 1) << " dB\n";

        // Slices are the sample's own stretches: swept back through at the sample's own pace, they play it backwards
        // (give or take the sample or two it takes to tell which way it's going).
        {
            const auto forwards = Resynthesis::stretchOf (burst, 0.0, burstSeconds, stretchRate);
            const auto count = (int) forwards.size();
            Replaying::Player player;
            player.prepare (rate);
            player.start (1);
            auto phase = 0.0;
            std::vector<float> back ((size_t) count);

            for (int n = 0; n < count; ++n)
                back[(size_t) (count - 1 - n)] = player.next (*burstTable, bare, sliced.table.replay->rootFrequency(), phase,
                                                              1.0 - (double) n / (burstSeconds * rate), [] (float position) { return position; });

            auto best = -100.0;

            for (int shift = 0; shift <= 4; ++shift)
            {
                const std::vector<float> from (forwards.begin() + shift, forwards.end()), to (back.begin(), back.end() - shift);
                best = juce::jmax (best, decibelsOff (from, to));
            }

            check (best > 25.0, "a burst of noise swept backwards is only " + juce::String (best, 1) + " dB off the sample backwards");
        }
    }

    //==================================================================================================================
    // Twelve seconds of noise up to 16 kHz or so: too long for its waveforms to hold the top of it, which is kept as
    // noise, made afresh. Loudness tells whether it's all there.
    {
        constexpr double washSeconds = 12.0;
        auto wash = soundOf (washSeconds, [] (double) { return 0.0; });
        juce::Random random (5);
        std::array<double, 4> stages {};

        for (size_t n = 0; n < wash.samples.size(); ++n)
        {
            const auto t = (double) n / rate;
            auto value = (double) random.nextFloat() * 2.0 - 1.0;

            for (auto& stage : stages)
                value = stage += 0.8 * (value - stage);

            wash.samples[n] = (float) (0.5 * value * faded (t, washSeconds) * (0.6 + 0.4 * std::sin (twoPi * 0.4 * t)));
        }

        const auto washed = Resynthesis::analyse (wash, 0.0, washSeconds);
        check (washed.table.isResynthesised() && washed.table.replay->hasNoise() && washed.held < 12000.0,
               "a long wash of noise has no noise beside its waveforms, which go up to " + juce::String (washed.held) + " Hz");

        if (washed.table.isResynthesised())
        {
            const auto washTable = Wavetables::makeTable (washed.table);
            const auto original = Resynthesis::stretchOf (wash, 0.0, washSeconds, stretchRate);
            const auto all = energyOf (original, 0.5, washSeconds - 0.5);
            const auto withNoise = energyOf (Replaying::render (*washTable, rate), 0.5, washSeconds - 0.5) / all;
            const auto without = energyOf (Replaying::render (*washTable, rate, bare), 0.5, washSeconds - 0.5) / all;
            check (withNoise > 0.8 && withNoise < 1.25 && without < 0.85 * withNoise && washed.closeness > 0.9,
                   "a long wash of noise comes back with " + juce::String (withNoise) + " of its loudness, " + juce::String (without)
                       + " without its noise, closeness " + juce::String (washed.closeness));
        }
    }

    //==================================================================================================================
    // Kept with its replay: packed and unpacked, in the Sample category, and in the table a note plays.
    const auto packed = Wavetables::sampledToXml (made.table, "Table");
    const auto unpacked = Wavetables::sampledFromXml (*packed);
    check (unpacked.isResynthesised() && *unpacked.replay == *made.table.replay && unpacked.gains == made.table.gains
               && unpacked.way == made.table.way && unpacked.rootNote == made.table.rootNote,
           "a resynthesised table isn't packed and unpacked as it was");

    auto named = made.table;
    named.name = "Bright Note";
    const auto index = Wavetables::addSampled (named);
    check (index >= 0 && Wavetables::replayOf (index) != nullptr && Wavetables::replayOf (0) == nullptr
               && Wavetables::sampledOf (index).isResynthesised(),
           "a resynthesised table isn't kept with its replay");

    if (index < 0)
        return;

    const auto& table = Wavetables::get (index);
    check (table.replay != nullptr && ! table.highest.empty(), "a resynthesised table's replay didn't go into the table a note plays");

    // A sound saved with one finds it's the table that's already there, and with it gone, brings it back with its
    // replay.
    {
        WavefrontsProcessor saved;
        saved.setParameterValue (ParamIDs::shape1, (float) index);
        juce::MemoryBlock state;
        saved.getStateInformation (state);

        {
            WavefrontsProcessor again;
            again.setStateInformation (state.getData(), (int) state.getSize());
            check ((int) again.parameters.getRawParameterValue (ParamIDs::shape1)->load() == index && ! Wavetables::isLoaded (index + 1),
                   "a sound loaded with its resynthesised table still there kept it a second time");
        }

        Wavetables::deleteSampled (index);

        WavefrontsProcessor loaded;
        loaded.setStateInformation (state.getData(), (int) state.getSize());
        check (Wavetables::replayOf (index) != nullptr && *Wavetables::replayOf (index) == *made.table.replay,
               "a sound didn't bring back its resynthesised table");
    }

    //==================================================================================================================
    // Notes play it. With nothing else sounding, what comes out is the oscillator alone, as loud as its level and the
    // volume make it.
    const auto& kept = Wavetables::get (index);
    const auto reference = Replaying::render (kept, rate, bare);
    const auto gain = 0.7 * 0.7 * 0.7 * 0.25;           // its level, the volume squared, and the headroom

    // An LFO sweeping the position across the whole table, from its middle: a saw rises, and a ramp falls.
    const auto sweeping = [] (WavefrontsProcessor& processor, int shape, double hertz)
    {
        processor.setParameterValue (ParamIDs::position1, 0.5f);
        processor.setParameterValue (Modulation::Engine::lfoShapeID (0), (float) shape);
        processor.setParameterValue (Modulation::Engine::lfoRateID (0), (float) hertz);
        processor.setParameterValue (Modulation::Engine::lfoRetriggerID (0), 1.0f);
        processor.modulation.setAssignment (Modulation::positionTarget (0), { 0, 1.0f, 0.0f, false });
    };

    const auto playing = [&] (const std::function<void (WavefrontsProcessor&)>& setUp, int key, double held, double seconds,
                              const std::function<void (WavefrontsProcessor&, double)>& during = {})
    {
        WavefrontsProcessor processor;
        processor.setParameterValue (ParamIDs::shape1, (float) index);
        processor.setParameterValue (ParamIDs::oscOn (1), 0.0f);
        processor.setParameterValue (ParamIDs::replayNoise (0), 0.0f);

        if (setUp)
            setUp (processor);

        processor.prepareToPlay (rate, 512);
        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, 512);
        const auto blocks = (int) std::ceil (seconds * rate / 512.0), offBlock = (int) (held * rate / 512.0);

        for (int block = 0; block < blocks; ++block)
        {
            juce::MidiBuffer midi;
            if (block == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, key, 1.0f), 0);
            if (block == offBlock)
                midi.addEvent (juce::MidiMessage::noteOff (1, key), 0);

            processor.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 512);

            if (during)
                during (processor, (block + 1) * 512.0 / rate);
        }

        return out;
    };

    // A position jumping about the sample (a sample and hold on it) crossfades from where it was, so it doesn't
    // click: the sound never steps from one sample to the next by more than it does held at any place in the sample.
    {
        const auto worstStep = [] (const std::vector<float>& out)
        {
            auto worst = 0.0f;
            for (size_t i = (size_t) (0.1 * rate); i < (size_t) (0.55 * rate); ++i)
                worst = juce::jmax (worst, std::abs (out[i] - out[i - 1]));
            return worst;
        };

        auto held = 0.0f;
        for (int at = 0; at <= 20; ++at)
            held = juce::jmax (held, worstStep (playing ([at] (WavefrontsProcessor& processor)
                                                         { processor.setParameterValue (ParamIDs::position1, (float) at / 20.0f); }, 57, 1.0, 0.6)));

        const auto jumping = worstStep (playing ([] (WavefrontsProcessor& processor)
        {
            processor.setParameterValue (ParamIDs::position1, 0.5f);
            processor.setParameterValue (Modulation::Engine::lfoShapeID (0), (float) Modulation::sampleAndHold);
            processor.setParameterValue (Modulation::Engine::lfoRateID (0), 20.0f);
            processor.modulation.setAssignment (Modulation::positionTarget (0), { 0, 1.0f, 0.0f, false });
        }, 57, 1.0, 0.6));

        check (jumping < held * 1.1f, "a sample-following position jumping about steps by up to " + juce::String (jumping)
                                          + " from sample to sample, against " + juce::String (held) + " held anywhere");
    }

    // Nothing goes through the sample by itself. With its position held still, a note holds that moment of the
    // sample for as long as its key's held, and fades when it's let go.
    {
        auto shown = -1.0f;
        const auto out = playing ([] (WavefrontsProcessor& processor) { processor.setParameterValue (ParamIDs::position1, 0.5f); }, 57, 0.6, 1.4,
                                  [&] (WavefrontsProcessor& processor, double) { shown = processor.getPlayedPosition (0); });
        const auto pitch = pitchIn (out, 0.3, 0.6);
        check (energyOf (out, 0.4, 0.6) > 0.5 * energyOf (out, 0.05, 0.25) && energyOf (out, 0.05, 0.25) > 0.0,
               "a note with its position held still doesn't keep sounding while its key's held");
        check (std::abs (pitch - 220.0) < 2.0, "a note holding a place in its sample plays at " + juce::String (pitch) + " Hz");
        check (energyOf (out, 1.2, 1.4) < 1.0e-9, "a note holding a place in its sample doesn't fade once its key's let go");
        check (std::abs (shown - 0.5f) < 0.02f, "a position held midway shows at " + juce::String (shown));
    }

    // A saw LFO sweeping the whole table in the sample's own time plays the sample as it was, and then again, for as
    // long as the key's held.
    {
        const auto out = playing ([&] (WavefrontsProcessor& processor) { sweeping (processor, Modulation::saw, 1.0 / noteSeconds); }, 57, 1.0, 0.6);
        const auto off = decibelsOff (reference, out, gain);
        check (off > 30.0, "a steady sweep in the sample's own time is only " + juce::String (off, 1) + " dB off the sample's own sound");

        const auto again = energyOf (out, noteSeconds + 0.05, noteSeconds + 0.2) / energyOf (out, 0.05, 0.2);
        check (std::abs (again - 1.0) < 0.05, "a sweep's second time through is " + juce::String (again) + " times as loud as its first");
        std::cout << "Resynthesis: a saw LFO at the sample's own rate plays it back " << juce::String (off, 1) << " dB off\n";
    }

    // At half the rate it takes twice as long, at the same pitch; and an octave up it takes as long, at twice the pitch.
    {
        const auto slow = playing ([&] (WavefrontsProcessor& processor) { sweeping (processor, Modulation::saw, 0.5 / noteSeconds); }, 57, 1.0, 0.5);
        const auto pitch = pitchIn (slow, 0.1, 0.4);
        check (decibelsOff (reference, slow, gain) < 20.0, "a sweep at half the rate plays as the sample did");
        const auto later = energyOf (slow, 0.3, 0.45) / energyOf (reference, 0.15, 0.225) / (gain * gain);
        check (later > 1.6 && later < 2.4, "a sweep at half the rate has " + juce::String (later) + " times the sample's energy over twice the time");
        check (std::abs (pitch - 220.0) < 4.0, "a sweep at half the rate plays at " + juce::String (pitch) + " Hz");

        const auto high = playing ([&] (WavefrontsProcessor& processor) { sweeping (processor, Modulation::saw, 1.0 / noteSeconds); }, 69, 1.0, 0.25);
        const auto highPitch = pitchIn (high, 0.03, 0.22);
        check (std::abs (highPitch - 440.0) < 8.0, "a sweep an octave up plays at " + juce::String (highPitch) + " Hz");
    }

    // A ramp LFO goes back through it: from the sample's end to its start.
    {
        std::vector<float> shown;
        playing ([&] (WavefrontsProcessor& processor) { sweeping (processor, Modulation::ramp, 1.0 / noteSeconds); }, 57, 1.0, 0.2,
                 [&] (WavefrontsProcessor& processor, double) { shown.push_back (processor.getPlayedPosition (0)); });
        check (shown.size() > 8 && shown[1] > 0.8f && shown[8] < shown[1] - 0.3f && std::is_sorted (shown.begin() + 1, shown.begin() + 9, std::greater<float>()),
               "a ramp LFO doesn't go back through the table");
    }

    // The sample's own loudness goes with each place in it: swept through its quiet start and end, a note's quieter
    // there than midway; and with following switched off, it's as loud all the way.
    {
        const auto followed = playing ([&] (WavefrontsProcessor& processor) { sweeping (processor, Modulation::saw, 1.0 / noteSeconds); }, 57, 1.0, 0.25);
        const auto bare2 = playing ([&] (WavefrontsProcessor& processor)
        {
            sweeping (processor, Modulation::saw, 1.0 / noteSeconds);
            processor.setParameterValue (ParamIDs::replay (0), 0.0f);
        }, 57, 1.0, 0.25);
        const auto edges = [&] (const std::vector<float>& out) { return energyOf (out, 0.2485, 0.2498) / energyOf (out, 0.1, 0.1013); };
        check (edges (followed) < 0.05 && edges (bare2) > 0.2,
               "the sample's loudness doesn't go with its places: its end against its middle is " + juce::String (edges (followed)) + " followed, " + juce::String (edges (bare2)) + " not");
    }

    // With following switched off, it plays as any other table: for as long as the key's held, from its position.
    {
        const auto out = playing ([] (WavefrontsProcessor& processor)
        {
            processor.setParameterValue (ParamIDs::replay (0), 0.0f);
            processor.setParameterValue (ParamIDs::position1, 0.5f);
        }, 57, 1.0, 0.6);

        const auto pitch = pitchIn (out, 0.3, 0.6);
        check (energyOf (out, 0.3, 0.6) > 0.0 && std::abs (pitch - 220.0) < 2.0, "a resynthesised table played as any other plays at " + juce::String (pitch) + " Hz");
    }

    //==================================================================================================================
    // A higher note of 220 cycles: too many for a waveform each, so they're kept two to a waveform, and a note
    // playing the table as any other still plays in tune.
    {
        const auto high = soundOf (noteSeconds, [&] (double t)
        {
            return 0.5 * faded (t, noteSeconds) * (std::sin (twoPi * 880.0 * t) + 0.3 * std::sin (twoPi * 1760.0 * t + 1.0) + 0.1 * std::sin (twoPi * 2640.0 * t + 2.0));
        });

        auto severalEach = Resynthesis::analyse (high, 0.0, noteSeconds);
        check (severalEach.table.isResynthesised() && severalEach.whole && severalEach.table.replay->cycles == 2
                   && severalEach.table.replay->rootNote == 81 && std::abs (severalEach.pitch - 880.0) < 6.0,
               "a note of 220 cycles isn't kept two to a waveform: its pitch " + juce::String (severalEach.pitch) + ", "
                   + juce::String (severalEach.table.isResynthesised() ? severalEach.table.replay->cycles : 0) + " to a waveform");

        if (severalEach.table.isResynthesised())
        {
            const auto highTable = Wavetables::makeTable (severalEach.table);
            const auto highOff = decibelsOff (Resynthesis::stretchOf (high, 0.0, noteSeconds, stretchRate), Replaying::render (*highTable, rate, bare));
            check (highOff > 40.0, "a note kept three cycles to a waveform is only " + juce::String (highOff, 1) + " dB off the sample");

            check (Wavetables::replaceSampled (index, severalEach.table), "a resynthesised table wasn't made again in its slot");
            Wavetables::get (index);

            const auto out = playing ([] (WavefrontsProcessor& processor)
            {
                processor.setParameterValue (ParamIDs::replay (0), 0.0f);
                processor.setParameterValue (ParamIDs::position1, 0.5f);
            }, 81, 1.0, 0.5);

            const auto pitch = pitchIn (out, 0.2, 0.5);
            check (std::abs (pitch - 880.0) < 8.0, "a table with two cycles to a waveform, played as any other, plays at " + juce::String (pitch) + " Hz");
        }
    }

    //==================================================================================================================
    // Each oscillator's replay settings: as the sample was to begin with, and a sound saved before there were any
    // gets them that way.
    {
        WavefrontsProcessor processor;
        const auto valueOf = [&] (const juce::String& id) { return processor.parameters.getRawParameterValue (id)->load(); };

        const auto isOne = [&] (const juce::String& id) { return std::abs (valueOf (id) - 1.0f) < 1.0e-4f; };

        for (int osc = 0; osc < numOscillators; ++osc)
            check (valueOf (ParamIDs::replay (osc)) >= 0.5f && isOne (ParamIDs::replayPitch (osc)) && isOne (ParamIDs::replayNoise (osc)),
                   "oscillator " + juce::String (osc + 1) + "'s replay doesn't start as the sample was");

        juce::MemoryBlock state;
        processor.getStateInformation (state);
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        auto removed = 0;

        for (auto* child = xml->getFirstChildElement(); child != nullptr;)
        {
            auto* next = child->getNextElement();

            if (child->getStringAttribute ("id").startsWith ("replay"))
            {
                xml->removeChildElement (child, true);
                ++removed;
            }

            child = next;
        }

        juce::MemoryBlock older;
        juce::AudioProcessor::copyXmlToBinary (*xml, older);
        processor.setParameterValue (ParamIDs::replayNoise (2), 2.0f);
        processor.setParameterValue (ParamIDs::replay (2), 0.0f);
        processor.setStateInformation (older.getData(), (int) older.getSize());
        check (removed == 3 * numOscillators && isOne (ParamIDs::replayNoise (2)) && valueOf (ParamIDs::replay (2)) >= 0.5f,
               "a sound saved before the replay settings doesn't get them as they start (" + juce::String (removed) + " taken out)");
    }

    // The loader's preview plays a sound as it is, at its own sample rate, a quarter as loud, over whatever else is
    // playing, and says when it's done; stopped, it's silent from the next block.
    {
        WavefrontsProcessor processor;
        processor.prepareToPlay (48000.0, 512);

        const auto tone = std::make_shared<std::vector<float>> ((size_t) 24000);
        for (size_t n = 0; n < tone->size(); ++n)
            (*tone)[n] = (float) std::sin (twoPi * 1000.0 * (double) n / 24000.0);

        check (! processor.isPreviewPlaying(), "a preview's playing before there is one");
        processor.playPreview (tone, 24000.0);
        check (processor.isPreviewPlaying(), "a preview didn't start");

        juce::AudioBuffer<float> buffer (2, 512);
        auto furthest = 0.0, after = 0.0;

        for (int block = 0; block < 100; ++block)
        {
            juce::MidiBuffer midi;
            processor.processBlock (buffer, midi);

            for (int i = 0; i < 512; ++i)
            {
                const auto n = block * 512 + i;
                const auto value = (double) buffer.getSample (1, i);

                if (n < 47990)
                    furthest = juce::jmax (furthest, std::abs (value - 0.25 * std::sin (twoPi * 1000.0 * n / 48000.0)));
                else if (n >= 48000)
                    after = juce::jmax (after, std::abs (value));
            }
        }

        check (furthest < 0.004 && juce::exactlyEqual (after, 0.0), "a preview is " + juce::String (furthest) + " off its sound, and " + juce::String (after) + " after its end");
        check (! processor.isPreviewPlaying(), "a preview's still playing after its end");

        processor.playPreview (tone, 24000.0);
        juce::MidiBuffer midi;
        processor.processBlock (buffer, midi);
        check (buffer.getMagnitude (0, 512) > 0.2f && processor.isPreviewPlaying(), "a preview didn't play again");
        processor.stopPreview();
        processor.processBlock (buffer, midi);
        check (juce::exactlyEqual (buffer.getMagnitude (0, 512), 0.0f) && ! processor.isPreviewPlaying(), "a preview stopped carries on");
    }

    // A sound at another sample rate keeps its length in seconds, its pitch and its loudness.
    {
        std::vector<float> sine ((size_t) rate);
        for (size_t n = 0; n < sine.size(); ++n)
            sine[n] = (float) std::sin (twoPi * 1000.0 * (double) n / rate);

        const auto moved = Resynthesis::atRate (sine, rate, 48000.0);
        auto furthest = 0.0;
        for (size_t n = 2000; n + 2000 < moved.size(); ++n)
            furthest = juce::jmax (furthest, std::abs ((double) moved[n] - std::sin (twoPi * 1000.0 * (double) n / 48000.0)));

        check (moved.size() == 48000 && furthest < 1.0e-3, "a sound moved to another sample rate is " + juce::String (furthest) + " off");
    }

    Wavetables::deleteSampled (index);
}

/** An LFO synced to the tempo runs its cycles a beat at the host's tempo, or at 120 BPM with no host tempo, as in the
    standalone app, and carries on from where it is as the tempo changes. */
/** An oscillator tuned plays that many semitones from the note, alone among the oscillators, and its zoom sets how far
    what moves its tune moves it: at its full range, across the part of the scale shown. */
static void checkTuning()
{
    using namespace Modulation;

    // How many times a second oscillator 1 alone, a sine, crosses upwards through 0, playing A3 (220 Hz).
    const auto pitchOf = [] (float tune1, float tune2)
    {
        const auto sine = Wavetables::indexOf (juce::CharPointer_UTF8 ("Sine \u2192 Saw"));
        Wavetables::get (sine);

        WavefrontsProcessor processor;
        processor.setParameterValue (ParamIDs::shape1, (float) sine);
        processor.setParameterValue (ParamIDs::position1, 0.0f);
        processor.setParameterValue (ParamIDs::oscOn (1), 0.0f);
        processor.setParameterValue (ParamIDs::tune (0), tune1);
        processor.setParameterValue (ParamIDs::tune (1), tune2);
        processor.prepareToPlay (48000.0, 512);

        juce::MidiBuffer on;
        on.addEvent (juce::MidiMessage::noteOn (1, 57, 1.0f), 0);
        juce::AudioBuffer<float> buffer (2, 512);
        processor.processBlock (buffer, on);

        auto crossings = 0;
        auto last = buffer.getSample (0, 511);

        for (int block = 0; block < 375; ++block)       // 4 seconds
        {
            juce::MidiBuffer none;
            processor.processBlock (buffer, none);

            for (int i = 0; i < 512; ++i)
            {
                const auto sample = buffer.getSample (0, i);
                if (last < 0.0f && sample >= 0.0f)
                    ++crossings;
                last = sample;
            }
        }

        return crossings / 4.0;
    };

    const auto inTune = pitchOf (0.0f, 0.0f);
    check (std::abs (inTune - 220.0) < 1.0, "A3 in tune played at " + juce::String (inTune) + " Hz");
    const auto octaveUp = pitchOf (12.0f, 0.0f);
    check (std::abs (octaveUp - 440.0) < 1.0, "an octave up played at " + juce::String (octaveUp) + " Hz");
    const auto fifthDown = pitchOf (-7.0f, 0.0f);
    check (std::abs (fifthDown - 220.0 * std::pow (2.0, -7.0 / 12.0)) < 1.0, "a 5th down played at " + juce::String (fifthDown) + " Hz");
    const auto otherTuned = pitchOf (0.0f, 12.0f);
    check (std::abs (otherTuned - 220.0) < 1.0, "tuning oscillator 2 retuned oscillator 1, to " + juce::String (otherTuned) + " Hz");

    // An LFO at 100% swings the tune two octaves either side zoomed right out, and a semitone either side zoomed right in.
    for (const auto [zoom, reach] : { std::pair (0.0f, 24.0f), std::pair (1.0f, 1.0f) })
    {
        WavefrontsProcessor processor;
        processor.setParameterValue (Engine::lfoShapeID (0), 4.0f);         // a square, at its extremes
        processor.setParameterValue (Engine::lfoRateID (0), 0.5f);
        processor.setParameterValue (ParamIDs::tuneZoom (0), zoom);
        processor.prepareToPlay (48000.0, 512);
        processor.modulation.setAssignment (tuneTarget (0), { 0, 1.0f, 0.0f, false });

        auto furthest = 0.0f;
        run (processor, 200, {}, [&]
        {
            furthest = juce::jmax (furthest, std::abs (Tuning::fromPosition (processor.getMovedPosition (tuneTarget (0)))));
        });

        check (std::abs (furthest - reach) < 0.01f, "an LFO at 100%, zoomed to reach " + juce::String (reach) + " st, moved the tune "
                                                    + juce::String (furthest) + " st");
    }

    // The names and figures, as EZ Synth has them.
    check (Tuning::toText (7.0f) == "+7 st" && Tuning::getIntervalName (-7) == "perfect 5th below"
               && Tuning::reachToText (Tuning::zoomToReach (1.0f)) == juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + "1 st"
               && std::abs (Tuning::fromText (Tuning::toText (-0.15f)) + 0.15f) < 1.0e-6f,
           "the tune's figures aren't EZ Synth's");
}

static void checkTempoSync()
{
    using namespace Modulation;

    struct Host final : juce::AudioPlayHead
    {
        double bpm = 90.0, beat = 0.0;
        bool playing = false;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setIsPlaying (playing);
            info.setPpqPosition (beat);
            return info;
        }
    };

    // Where an LFO is through its cycle after some blocks of 512 samples at 48 kHz, from the start.
    const auto phaseAfter = [] (double hertz, int blocks)
    {
        const auto through = hertz * (blocks * 512 - 1) / 48000.0;
        return (float) (through - std::floor (through));
    };

    const auto near = [] (float a, float b)
    {
        const auto apart = std::abs (a - b);
        return juce::jmin (apart, 1.0f - apart) < 1.0e-3f;
    };

    // With no host tempo, 1 a beat is 2 Hz; its rate in hertz is left alone.
    {
        WavefrontsProcessor processor;
        processor.setParameterValue (Engine::lfoRateID (0), 0.5f);
        processor.setParameterValue (Engine::lfoSyncID (0), 1.0f);
        processor.prepareToPlay (48000.0, 512);
        run (processor, 30);

        check (! processor.modulation.isTempoFromHost() && std::abs (processor.modulation.getTempo() - defaultTempo) < 1.0e-9,
               "with no host, the tempo wasn't 120 BPM");
        check (std::abs (processor.modulation.getLfoHertz (0) - 2.0) < 1.0e-9, "1 per beat at 120 BPM wasn't 2 Hz");
        check (near (processor.modulation.getLfoPhase (0), phaseAfter (2.0, 30)), "a synced LFO didn't run at 2 Hz at 120 BPM");
        check (std::abs (processor.modulation.getLfoHertz (1) - 2.0) < 1.0e-6, "an LFO not synced didn't keep its rate");
    }

    // At the host's 90 BPM, 3 a beat is 4.5 Hz; when the tempo changes, it carries on from where it got to.
    {
        WavefrontsProcessor processor;
        Host host;
        processor.setPlayHead (&host);
        processor.setParameterValue (Engine::lfoSyncID (0), 1.0f);
        processor.setParameterValue (Engine::lfoBeatRateID (0), 8.0f);         // 3 per beat
        processor.prepareToPlay (48000.0, 512);
        run (processor, 20);

        check (processor.modulation.isTempoFromHost() && std::abs (processor.modulation.getTempo() - 90.0) < 1.0e-9, "the host's 90 BPM wasn't followed");
        const auto at90 = processor.modulation.getLfoPhase (0);
        check (near (at90, phaseAfter (4.5, 20)), "3 per beat at 90 BPM didn't run at 4.5 Hz");

        host.bpm = 140.0;      // 7 Hz
        run (processor, 20);
        auto expected = at90 + 7.0 * 20 * 512 / 48000.0;
        check (near (processor.modulation.getLfoPhase (0), (float) (expected - std::floor (expected))),
               "a synced LFO didn't carry on smoothly at the new tempo");

        processor.setPlayHead (nullptr);
    }

    // Start on Play, on to start with: when the host starts playing, a synced LFO lines up with the bar, as if it had
    // run from the song's start, and one not synced starts its cycle. Looping back while it plays doesn't restart
    // them, and one with Start on Play off runs on regardless.
    {
        WavefrontsProcessor processor;
        Host host;
        host.bpm = 120.0;
        processor.setPlayHead (&host);
        processor.setParameterValue (Engine::lfoSyncID (0), 1.0f);
        processor.setParameterValue (Engine::lfoBeatRateID (0), 3.0f);         // 1/4 per beat: a bar a cycle, 0.5 Hz
        processor.setParameterValue (Engine::lfoRateID (1), 3.0f);
        processor.setParameterValue (Engine::lfoRateID (2), 3.0f);
        processor.setParameterValue (Engine::lfoStartOnPlayID (2), 0.0f);
        processor.prepareToPlay (48000.0, 512);

        check (processor.modulation.isLfoStartedOnPlay (0), "Start on Play wasn't on to start with");

        run (processor, 17);         // running on their own, stopped
        const auto offBefore = processor.modulation.getLfoPhase (2);

        host.playing = true;
        host.beat = 5.0;             // a bar and a beat in: a quarter of the way through a bar's cycle
        run (processor, 1);

        const auto step = 511.0 / 48000.0;
        check (near (processor.modulation.getLfoPhase (0), (float) (0.25 + 0.5 * step)), "a synced LFO didn't line up with the bar");
        check (near (processor.modulation.getLfoPhase (1), (float) (3.0 * step)), "an LFO not synced didn't start its cycle");
        auto expected = offBefore + 3.0 * 512 / 48000.0;
        check (near (processor.modulation.getLfoPhase (2), (float) (expected - std::floor (expected))),
               "an LFO with Start on Play off didn't run on");

        const auto playingOn = processor.modulation.getLfoPhase (0);
        host.beat = 0.0;             // looping back
        run (processor, 1);
        expected = playingOn + 0.5 * 512 / 48000.0;
        check (near (processor.modulation.getLfoPhase (0), (float) (expected - std::floor (expected))),
               "looping back restarted an LFO");

        processor.setPlayHead (nullptr);
    }

    // The beat rates run from 1/16 to 8 a beat, starting at 1.
    {
        WavefrontsProcessor processor;
        auto* parameter = dynamic_cast<juce::AudioParameterChoice*> (processor.parameters.getParameter (Engine::lfoBeatRateID (2)));
        check (parameter != nullptr && parameter->choices.size() == (int) beatRates.size()
                   && parameter->getCurrentChoiceName() == "1 per beat" && std::abs (beatRates.front() - 0.0625) < 1.0e-12 && std::abs (beatRates.back() - 8.0) < 1.0e-12,
               "the beat rates aren't 1/16 to 8 a beat, starting at 1");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    // The tests' own custom tables, never the ones drawn in the app.
    const juce::TemporaryFile customFile (".xml");
    Wavetables::useCustomFile (customFile.getFile());

    checkPlaying();
    checkEffects();
    checkSeparateMixes();
    checkMasterMixes();
    checkFourOscillators();
    checkGranularity();
    checkModulation();
    checkLfoRates();
    checkLfoPositions();
    checkEmptyBlocks();
    checkEnvelopeRestarts();
    checkEnvelopeBase();
    checkEnvelopeCurves();
    checkLfoPhaseMoved();
    checkPositionJumps();
    checkLfoAmplitude();
    checkLfoPhase();
    checkTempoSync();
    checkTuning();
    checkTables();
    checkCustom (customFile.getFile());
    checkPointLines();
    checkFilters();
    checkPresets();
    checkCopying();
    checkSamples();
    checkImport();
    checkResynthesis();

    std::cout << (failures == 0 ? "All checks passed\n" : juce::String (failures) + " checks failed\n");
    return failures == 0 ? 0 : 1;
}
