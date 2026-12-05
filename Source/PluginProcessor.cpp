#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Wavetables.h"

namespace
{
    constexpr int numVoices = 16;
    constexpr float headroom = 0.25f;

    struct Sound final : public juce::SynthesiserSound
    {
        bool appliesToNote (int) override       { return true; }
        bool appliesToChannel (int) override    { return true; }
    };

    /** One note: both oscillators reading their tables at the positions the controls give, sample by sample. */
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
            const auto numChannels = output.getNumChannels();

            for (int i = startSample; i < startSample + numSamples; ++i)
            {
                const auto a = read (table1, controls.position1[(size_t) i]);
                const auto b = read (table2, controls.position2[(size_t) i]);
                const auto sample = (a * controls.gain1[(size_t) i] + b * controls.gain2[(size_t) i]) * gain * envelope.getNextSample();

                for (int channel = 0; channel < numChannels; ++channel)
                    output.addSample (channel, i, sample);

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
      parameters (*this, nullptr, "Wavefronts", createLayout())
{
    shape1Param = parameters.getRawParameterValue (ParamIDs::shape1);
    shape2Param = parameters.getRawParameterValue (ParamIDs::shape2);
    position1Param = parameters.getRawParameterValue (ParamIDs::position1);
    position2Param = parameters.getRawParameterValue (ParamIDs::position2);
    mixParam = parameters.getRawParameterValue (ParamIDs::mix);
    volumeParam = parameters.getRawParameterValue (ParamIDs::volume);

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
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::mix, 1 }, "Osc Mix", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::volume, 1 }, "Volume", 0.0f, 1.0f, 0.7f));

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

    for (auto* value : { &position1, &position2, &mix, &volume })
        value->reset (sampleRate, 0.03);

    position1.setCurrentAndTargetValue (position1Param->load());
    position2.setCurrentAndTargetValue (position2Param->load());
    mix.setCurrentAndTargetValue (mixParam->load());
    volume.setCurrentAndTargetValue (volumeParam->load());

    for (auto* list : { &controls.position1, &controls.position2, &controls.gain1, &controls.gain2 })
        list->assign ((size_t) samplesPerBlock, 0.0f);
}

void WavefrontsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();
    buffer.clear();

    // Notes from the on-screen keyboard join the incoming MIDI, and incoming notes light up its keys.
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    if ((size_t) numSamples > controls.position1.size())
        for (auto* list : { &controls.position1, &controls.position2, &controls.gain1, &controls.gain2 })
            list->resize ((size_t) numSamples);

    if (auto* table = Wavetables::tryGet ((int) shape1Param->load()))
        playing1 = table;
    if (auto* table = Wavetables::tryGet ((int) shape2Param->load()))
        playing2 = table;

    controls.table1 = playing1;
    controls.table2 = playing2;
    position1.setTargetValue (position1Param->load());
    position2.setTargetValue (position2Param->load());
    mix.setTargetValue (mixParam->load());
    volume.setTargetValue (volumeParam->load());

    for (int i = 0; i < numSamples; ++i)
    {
        controls.position1[(size_t) i] = position1.getNextValue();
        controls.position2[(size_t) i] = position2.getNextValue();

        // An equal-power crossfade between the oscillators.
        const auto angle = mix.getNextValue() * juce::MathConstants<float>::halfPi;
        const auto level = volume.getNextValue();
        const auto amount = level * level * headroom;
        controls.gain1[(size_t) i] = std::cos (angle) * amount;
        controls.gain2[(size_t) i] = std::sin (angle) * amount;
    }

    synth.renderNextBlock (buffer, midi, 0, numSamples);

    const auto peak = buffer.getMagnitude (0, numSamples);
    const auto decay = std::pow (0.5f, (float) numSamples / (float) (getSampleRate() * 0.15));
    outputLevel.store (juce::jmax (peak, outputLevel.load() * decay));
}

void WavefrontsProcessor::setParameterValue (const juce::String& id, float value)
{
    if (auto* parameter = parameters.getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

void WavefrontsProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void WavefrontsProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (parameters.state.getType()))
            parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* WavefrontsProcessor::createEditor()
{
    return new WavefrontsEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WavefrontsProcessor();
}
