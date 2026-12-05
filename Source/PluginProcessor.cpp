#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Wavetables.h"

namespace
{
    constexpr int numVoices = 16;
    constexpr float headroom = 0.25f;

    juce::AudioParameterFloatAttributes asPercentage()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float value, int) { return juce::String (juce::roundToInt (value * 100.0f)) + "%"; })
            .withValueFromStringFunction ([] (const juce::String& text) { return text.retainCharacters ("0123456789.").getFloatValue() / 100.0f; });
    }

    float number (const juce::String& text)    { return text.retainCharacters ("0123456789.").getFloatValue(); }

    juce::String formatTime (float seconds)
    {
        // Compared once rounded, as a second comes back from its range as 999.99 ms.
        if (const auto milliseconds = juce::roundToInt (seconds * 1000.0f); milliseconds < 1000)
            return juce::String (milliseconds) + " ms";

        return juce::String (seconds, seconds < 10.0f ? 2 : 1) + " s";
    }

    struct Sound final : public juce::SynthesiserSound
    {
        bool appliesToNote (int) override       { return true; }
        bool appliesToChannel (int) override    { return true; }
    };

    /** One note: both oscillators reading their tables at the positions the controls give, sample by sample, each
        into its own pair of channels (0 and 1 for oscillator 1, 2 and 3 for oscillator 2), for its own effects. */
    class Voice final : public juce::SynthesiserVoice
    {
    public:
        explicit Voice (const BlockControls& c) : controls (c)
        {
            envelope.setParameters ({ 0.005f, 0.25f, 0.8f, 0.35f });
        }

        bool canPlaySound (juce::SynthesiserSound* sound) override { return dynamic_cast<Sound*> (sound) != nullptr; }

        void startNote (int note, float velocity, juce::SynthesiserSound*, int pitchWheel) override
        {
            noteNumber = note;
            gain = velocity;
            phase = 0.0;
            setBend (pitchWheel);
            envelope.setSampleRate (getSampleRate());
            envelope.noteOn();
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (allowTailOff)
            {
                envelope.noteOff();
            }
            else
            {
                envelope.reset();
                clearCurrentNote();
            }
        }

        void pitchWheelMoved (int value) override     { setBend (value); }
        void controllerMoved (int, int) override      {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int startSample, int numSamples) override
        {
            if (! isVoiceActive())
                return;

            const auto& table1 = *controls.table1;
            const auto& table2 = *controls.table2;
            jassert (output.getNumChannels() == 4);
            auto* const* channels = output.getArrayOfWritePointers();

            for (int i = startSample; i < startSample + numSamples; ++i)
            {
                const auto amount = gain * envelope.getNextSample();
                const auto a = read (table1, controls.position1[(size_t) i]) * controls.gain1[(size_t) i] * amount;
                const auto b = read (table2, controls.position2[(size_t) i]) * controls.gain2[(size_t) i] * amount;

                channels[0][i] += a;
                channels[1][i] += a;
                channels[2][i] += b;
                channels[3][i] += b;

                phase += increment;
                if (phase >= 1.0)
                    phase -= 1.0;

                if (! envelope.isActive())
                {
                    clearCurrentNote();
                    break;
                }
            }
        }

    private:
        void setBend (int pitchWheel)
        {
            const auto semitones = (pitchWheel - 8192) / 8192.0 * 2.0;
            const auto frequency = 440.0 * std::pow (2.0, (noteNumber - 69 + semitones) / 12.0);
            increment = frequency / getSampleRate();
            level = Wavetables::levelFor (frequency, getSampleRate());
        }

        // Linear between samples, and between the two frames either side of the position.
        float read (const Wavetables::Table& table, float position) const noexcept
        {
            const auto framePosition = juce::jlimit (0.0f, 1.0f, position) * (Wavetables::numFrames - 1);
            const auto frame = juce::jmin ((int) framePosition, Wavetables::numFrames - 2);
            const auto frameMix = framePosition - (float) frame;

            const auto place = phase * Wavetables::levelSize (level);
            const auto index = juce::jmin ((int) place, Wavetables::levelSize (level) - 1);
            const auto between = (float) (place - index);

            const auto* a = table.frame (level, frame);
            const auto* b = table.frame (level, frame + 1);
            const auto sampleA = a[index] + between * (a[index + 1] - a[index]);
            const auto sampleB = b[index] + between * (b[index + 1] - b[index]);
            return sampleA + frameMix * (sampleB - sampleA);
        }

        const BlockControls& controls;
        juce::ADSR envelope;
        int noteNumber = 60;
        int level = 0;
        float gain = 0.0f;
        double phase = 0.0, increment = 0.0;     // through one cycle, 0 to 1
    };
}

WavefrontsProcessor::WavefrontsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "Wavefronts", createLayout()),
      modulation (parameters)
{
    for (int t = 0; t < Modulation::numTargets; ++t)
    {
        targetParameters[(size_t) t] = parameters.getParameter (Modulation::getParameterID (t));
        targetValues[(size_t) t] = parameters.getRawParameterValue (Modulation::getParameterID (t));
        jassert (targetParameters[(size_t) t] != nullptr);
    }

    shape1Param = parameters.getRawParameterValue (ParamIDs::shape1);
    shape2Param = parameters.getRawParameterValue (ParamIDs::shape2);
    position1Param = parameters.getRawParameterValue (ParamIDs::position1);
    position2Param = parameters.getRawParameterValue (ParamIDs::position2);
    level1Param = parameters.getRawParameterValue (ParamIDs::level1);
    level2Param = parameters.getRawParameterValue (ParamIDs::level2);
    volumeParam = parameters.getRawParameterValue (ParamIDs::volume);

    const auto find = [this] (const char* id) { return parameters.getRawParameterValue (id); };
    fx = { find (ParamIDs::chorusOn), find (ParamIDs::chorusRate), find (ParamIDs::chorusDepth), find (ParamIDs::chorusDelay),
           find (ParamIDs::chorusFeedback), { find (ParamIDs::chorusMix1), find (ParamIDs::chorusMix2) },
           find (ParamIDs::delayOn), find (ParamIDs::delaySync), find (ParamIDs::delayTime), find (ParamIDs::delayDivision),
           find (ParamIDs::delayFeedback), { find (ParamIDs::delayMix1), find (ParamIDs::delayMix2) },
           find (ParamIDs::reverbOn), find (ParamIDs::reverbDelay), find (ParamIDs::reverbSize), find (ParamIDs::reverbDecay),
           { find (ParamIDs::reverbMix1), find (ParamIDs::reverbMix2) } };

    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new Voice (controls));

    synth.addSound (new Sound());

    // The starting tables are made now; any others are made in the background as they're chosen.
    playing1 = &Wavetables::get ((int) shape1Param->load());
    playing2 = &Wavetables::get ((int) shape2Param->load());
    tableMaker.startThread (juce::Thread::Priority::low);
}

WavefrontsProcessor::~WavefrontsProcessor()
{
    tableMaker.stopThread (5000);
}

void WavefrontsProcessor::TableMaker::run()
{
    while (! threadShouldExit())
    {
        Wavetables::get ((int) processor.shape1Param->load());
        Wavetables::get ((int) processor.shape2Param->load());
        wait (30);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout WavefrontsProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::shape1, 1 }, "Osc 1 Shape", Wavetables::names(), Wavetables::indexOf ("Basic Shapes")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::shape2, 1 }, "Osc 2 Shape", Wavetables::names(),
                                                        Wavetables::indexOf (juce::CharPointer_UTF8 ("Sine \u2192 Saw"))));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::position1, 1 }, "Osc 1 Position", 0.0f, 1.0f, 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::position2, 1 }, "Osc 2 Position", 0.0f, 1.0f, 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::level1, 1 }, "Osc 1 Level", NormalisableRange<float> (0.0f, 1.0f), 0.7f, asPercentage()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::level2, 1 }, "Osc 2 Level", NormalisableRange<float> (0.0f, 1.0f), 0.7f, asPercentage()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::volume, 1 }, "Volume", NormalisableRange<float> (0.0f, 1.0f), 0.7f, asPercentage()));

    // The effects, as EZ Synth has them, each switched off to begin with, so the sound plays dry until it's switched on.
    {
        NormalisableRange<float> rateRange (Chorus::slowestRate, Chorus::fastestRate);
        rateRange.setSkewForCentre (1.0f);
        NormalisableRange<float> delayRange (Chorus::shortestDelay, Chorus::longestDelay);
        delayRange.setSkewForCentre (10.0f);

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::chorusOn, 1 }, "Chorus On", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusRate, 1 }, "Chorus Rate", rateRange, 0.8f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float hertz, int) { return String (hertz, hertz < 1.005f ? 2 : 1) + " Hz"; })
                                                               .withValueFromStringFunction (number)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusDepth, 1 }, "Chorus Depth", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusDelay, 1 }, "Chorus Delay", delayRange, 7.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float ms, int) { return String (ms, ms < 9.95f ? 1 : 0) + " ms"; })
                                                               .withValueFromStringFunction (number)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusFeedback, 1 }, "Chorus Feedback",
                                                           NormalisableRange<float> (0.0f, Chorus::mostFeedback), 0.0f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusMix1, 1 }, "Chorus Osc 1 Mix", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusMix2, 1 }, "Chorus Osc 2 Mix", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
    }

    {
        NormalisableRange<float> timeRange (Delay::shortestTime, Delay::longestSetTime);
        timeRange.setSkewForCentre (400.0f);

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::delayOn, 1 }, "Delay On", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::delaySync, 1 }, "Delay Sync", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::delayTime, 1 }, "Delay Time", timeRange, 375.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float ms, int) { return formatTime (ms / 1000.0f); })
                                                               .withValueFromStringFunction ([] (const String& text)
                                                               {
                                                                   const auto value = text.retainCharacters ("0123456789.").getFloatValue();
                                                                   return text.containsIgnoreCase ("ms") || ! text.containsIgnoreCase ("s") ? value : value * 1000.0f;
                                                               })));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::delayDivision, 1 }, "Delay Note",
                                                            Delay::getDivisionNames(), Delay::quarterDivision));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::delayFeedback, 1 }, "Delay Feedback", NormalisableRange<float> (0.0f, 1.0f), 0.35f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::delayMix1, 1 }, "Delay Osc 1 Mix", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::delayMix2, 1 }, "Delay Osc 2 Mix", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
    }

    {
        NormalisableRange<float> decayRange (::Reverb::shortestDecay, ::Reverb::longestDecay);
        decayRange.setSkewForCentre (2.0f);

        // Up to a second, with the first 200 ms taking half the dial, as short pre-delays are the most used.
        NormalisableRange<float> delayRange (0.0f, ::Reverb::longestDelay);
        delayRange.setSkewForCentre (200.0f);

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::reverbOn, 1 }, "Reverb On", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbDelay, 1 }, "Reverb Pre-delay", delayRange, 20.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float ms, int) { return String (roundToInt (ms)) + " ms"; })
                                                               .withValueFromStringFunction (number)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbSize, 1 }, "Reverb Size",
                                                           NormalisableRange<float> (::Reverb::smallestSize, ::Reverb::largestSize), 50.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float size, int) { return String (roundToInt (size)); })
                                                               .withValueFromStringFunction (number)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbDecay, 1 }, "Reverb Decay", decayRange, 2.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float seconds, int) { return formatTime (seconds); })
                                                               .withValueFromStringFunction ([] (const String& text)
                                                               {
                                                                   const auto value = text.retainCharacters ("0123456789.").getFloatValue();
                                                                   return text.containsIgnoreCase ("ms") ? value / 1000.0f : value;
                                                               })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbMix1, 1 }, "Reverb Osc 1 Mix", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbMix2, 1 }, "Reverb Osc 2 Mix", NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
    }

    Modulation::Engine::addParameters (layout);
    return layout;
}

bool WavefrontsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void WavefrontsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);

    for (auto* value : { &position1, &position2, &level1, &level2, &volume })
        value->reset (sampleRate, 0.03);

    position1.setCurrentAndTargetValue (position1Param->load());
    position2.setCurrentAndTargetValue (position2Param->load());
    level1.setCurrentAndTargetValue (level1Param->load());
    level2.setCurrentAndTargetValue (level2Param->load());
    volume.setCurrentAndTargetValue (volumeParam->load());

    for (auto* list : { &controls.position1, &controls.position2, &controls.gain1, &controls.gain2 })
        list->assign ((size_t) samplesPerBlock, 0.0f);

    for (int osc = 0; osc < 2; ++osc)
    {
        chorus[(size_t) osc].prepare (sampleRate, 1);
        delay[(size_t) osc].prepare (sampleRate);
        reverb[(size_t) osc].prepare (sampleRate);
    }

    effectsBuffer.setSize (4, samplesPerBlock);
    modulation.prepare (sampleRate, samplesPerBlock);
}

void WavefrontsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();
    buffer.clear();

    // Notes from the on-screen keyboard join the incoming MIDI, and incoming notes light up its keys.
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    if ((size_t) numSamples > controls.position1.size())
    {
        for (auto* list : { &controls.position1, &controls.position2, &controls.gain1, &controls.gain2 })
            list->resize ((size_t) numSamples);

        modulation.prepare (getSampleRate(), numSamples);
    }

    // The LFOs and envelopes run through the block first, following its notes.
    modulation.process (midi, numSamples);
    using namespace Modulation;

    if (auto* table = Wavetables::tryGet ((int) shape1Param->load()))
        playing1 = table;
    if (auto* table = Wavetables::tryGet ((int) shape2Param->load()))
        playing2 = table;

    controls.table1 = playing1;
    controls.table2 = playing2;
    position1.setTargetValue (position1Param->load());
    position2.setTargetValue (position2Param->load());
    level1.setTargetValue (level1Param->load());
    level2.setTargetValue (level2Param->load());
    volume.setTargetValue (volumeParam->load());

    for (int i = 0; i < numSamples; ++i)
    {
        // Where each is set (by the pad, say), moved by its LFO or envelope: the two add, so moving across the pad
        // with an LFO speeds the wavefront up, and against it slows it, or turns it back.
        controls.position1[(size_t) i] = applyOffset (Target::position1, position1.getNextValue(), modulation.getOffset (Target::position1, i));
        controls.position2[(size_t) i] = applyOffset (Target::position2, position2.getNextValue(), modulation.getOffset (Target::position2, i));

        // Each oscillator at its own level, both under the volume.
        const auto level = applyOffset (Target::volume, volume.getNextValue(), modulation.getOffset (Target::volume, i));
        const auto amount = level * level * headroom;
        controls.gain1[(size_t) i] = applyOffset (Target::level1, level1.getNextValue(), modulation.getOffset (Target::level1, i)) * amount;
        controls.gain2[(size_t) i] = applyOffset (Target::level2, level2.getNextValue(), modulation.getOffset (Target::level2, i)) * amount;
    }

    // The voices play each oscillator in stereo for the effects, whatever the output's channels.
    if (effectsBuffer.getNumSamples() < numSamples)
        effectsBuffer.setSize (4, numSamples, false, false, true);

    effectsBuffer.clear (0, numSamples);
    juce::AudioBuffer<float> voices (effectsBuffer.getArrayOfWritePointers(), 4, numSamples);
    synth.renderNextBlock (voices, midi, 0, numSamples);

    // Then each oscillator through its own chain of effects: chorus, delay, reverb. The effects' settings are shared,
    // but each oscillator has its own mix of each. The delay syncs to the host's tempo if it has one.
    if (auto* playHead = getPlayHead())
        if (const auto position = playHead->getPosition())
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
                tempo = *bpm;

    const auto delayTime = getDelayTime();

    for (int osc = 0; osc < 2; ++osc)
    {
        auto* left = voices.getWritePointer (osc * 2);
        auto* right = voices.getWritePointer (osc * 2 + 1);
        const Chorus::Pair pair { left, right };

        chorus[(size_t) osc].process (&pair, 1, numSamples, { valueOf (chorusRate), valueOf (chorusDepth), valueOf (chorusDelay),
                                                              valueOf (chorusFeedback), mixOf (fx.chorusOn, osc == 0 ? chorusMix1 : chorusMix2) });
        delay[(size_t) osc].process (left, right, numSamples, { delayTime, valueOf (delayFeedback),
                                                                mixOf (fx.delayOn, osc == 0 ? delayMix1 : delayMix2) });
        reverb[(size_t) osc].process (left, right, numSamples, { valueOf (reverbDelay), valueOf (reverbSize), valueOf (reverbDecay),
                                                                 mixOf (fx.reverbOn, osc == 0 ? reverbMix1 : reverbMix2) });
    }

    // The two oscillators together, after their effects.
    voices.addFrom (0, 0, voices, 2, 0, numSamples);
    voices.addFrom (1, 0, voices, 3, 0, numSamples);

    if (buffer.getNumChannels() == 1)
    {
        buffer.addFrom (0, 0, voices, 0, 0, numSamples, 0.5f);
        buffer.addFrom (0, 0, voices, 1, 0, numSamples, 0.5f);
    }
    else
    {
        buffer.copyFrom (0, 0, voices, 0, 0, numSamples);
        buffer.copyFrom (1, 0, voices, 1, 0, numSamples);
    }

    const auto peak = buffer.getMagnitude (0, numSamples);
    const auto decay = std::pow (0.5f, (float) numSamples / (float) (getSampleRate() * 0.15));
    outputLevel.store (juce::jmax (peak, outputLevel.load() * decay));
}

float WavefrontsProcessor::mixOf (const std::atomic<float>* on, int mixTarget) const
{
    return on->load() >= 0.5f ? valueOf (mixTarget) : 0.0f;
}

float WavefrontsProcessor::valueOf (int target) const
{
    const auto value = targetValues[(size_t) target]->load();

    if (! modulation.isMoved (target))
        return value;

    // Moved along the control's travel, as its dial turns, so a rate or a time moves evenly through its range.
    const auto* parameter = targetParameters[(size_t) target];
    return parameter->convertFrom0to1 (Modulation::applyOffset (target, parameter->convertTo0to1 (value), modulation.getOffsetAtEnd (target)));
}

float WavefrontsProcessor::getMovedPosition (int target) const
{
    const auto* parameter = targetParameters[(size_t) target];
    const auto position = parameter->convertTo0to1 (targetValues[(size_t) target]->load());

    if (! modulation.getAssignment (target).isActive())
        return position;

    return Modulation::applyOffset (target, position, modulation.getOffsetAtEnd (target));
}

float WavefrontsProcessor::getDelayTime() const
{
    if (fx.delaySync->load() < 0.5f)
        return valueOf (Modulation::delayTime);

    return (float) (Delay::getDivisionBeats (juce::roundToInt (valueOf (Modulation::delayDivision))) * 60000.0 / tempo);
}

const std::vector<WavefrontsProcessor::ReverbRoom>& WavefrontsProcessor::getReverbRooms()
{
    // A small size with a long decay rings metallic; the bigger the room, the later its first reflection and the
    // longer it rings.
    static const std::vector<ReverbRoom> rooms {
        { "Metal Tank", 0.0f, 4.0f, 3.5f },
        { "Small Room", 4.0f, 16.0f, 0.5f },
        { "Studio", 8.0f, 28.0f, 0.9f },
        { "Lounge", 15.0f, 45.0f, 1.4f },
        { "Concert Hall", 30.0f, 82.0f, 2.6f },
        { "Cathedral", 55.0f, 100.0f, 6.0f },
    };

    return rooms;
}

void WavefrontsProcessor::setReverbRoom (int room)
{
    const auto& rooms = getReverbRooms();

    if (! juce::isPositiveAndBelow (room, (int) rooms.size()))
        return;

    const auto& chosen = rooms[(size_t) room];

    for (const auto& [id, value] : { std::pair (ParamIDs::reverbDelay, chosen.preDelay), std::pair (ParamIDs::reverbSize, chosen.size),
                                     std::pair (ParamIDs::reverbDecay, chosen.decay) })
    {
        if (auto* parameter = parameters.getParameter (id))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
            parameter->endChangeGesture();
        }
    }
}

int WavefrontsProcessor::getReverbRoom() const
{
    const auto close = [] (float value, float target) { return std::abs (value - target) <= 0.005f * std::max (1.0f, std::abs (target)); };
    const auto& rooms = getReverbRooms();

    for (size_t i = 0; i < rooms.size(); ++i)
        if (close (fx.reverbDelay->load(), rooms[i].preDelay) && close (fx.reverbSize->load(), rooms[i].size)
            && close (fx.reverbDecay->load(), rooms[i].decay))
            return (int) i;

    return -1;
}

void WavefrontsProcessor::setParameterValue (const juce::String& id, float value)
{
    if (auto* parameter = parameters.getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

void WavefrontsProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // The parameters, with what the LFOs and envelopes move alongside them.
    auto state = parameters.copyState();
    state.removeChild (state.getChildWithName (Modulation::Engine::treeType), nullptr);
    state.appendChild (modulation.toValueTree(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void WavefrontsProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (parameters.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            const auto moves = state.getChildWithName (Modulation::Engine::treeType);
            modulation.fromValueTree (moves);
            state.removeChild (moves, nullptr);
            parameters.replaceState (state);
        }
    }
}

juce::AudioProcessorEditor* WavefrontsProcessor::createEditor()
{
    return new WavefrontsEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WavefrontsProcessor();
}
