#include "PluginProcessor.h"
#include "Tuning.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"
#include "Wavetables.h"

namespace
{
    constexpr int numVoices = 16;
    constexpr float headroom = 0.25f;
    constexpr float usualRelease = 0.35f;     // seconds, for an oscillator no envelope on its loudness sets
    constexpr float previewGain = 0.25f;      // a preview at full scale is about as loud as a note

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

    juce::String formatFrequency (float hertz)
    {
        return hertz < 1000.0f ? juce::String (juce::roundToInt (hertz)) + " Hz"
                               : juce::String (hertz / 1000.0f, hertz < 10000.0f ? 2 : 1) + " kHz";
    }

    /** A filter's settings from its targets' places along their travels, from 0 to 1. */
    template <typename PlaceOf>
    FilterStage::Settings filterSettings (const BlockControls::Filter& filter, const PlaceOf& placeOf, int f)
    {
        using namespace Modulation;
        return { filter.on, filter.type,
                 FilterStage::positionToCutoff (placeOf (filterTarget (f, cutoffControl))),
                 placeOf (filterTarget (f, resonanceControl)),
                 FilterStage::widthRange().convertFrom0to1 (placeOf (filterTarget (f, widthControl))),
                 FilterStage::qRange().convertFrom0to1 (placeOf (filterTarget (f, qControl))),
                 FilterStage::depthRange().convertFrom0to1 (placeOf (filterTarget (f, depthControl))) };
    }

    struct Sound final : public juce::SynthesiserSound
    {
        bool appliesToNote (int) override       { return true; }
        bool appliesToChannel (int) override    { return true; }
    };

    /** One note: each oscillator that's on reading its table at the positions the controls give, sample by sample,
        each into its own pair of channels (0 and 1 for oscillator 1, 2 and 3 for oscillator 2, and so on), for its own
        effects. Switching an oscillator on or off fades it in or out over a few milliseconds, so it doesn't click.
        Each note runs the five envelopes for itself, from its start, and moves its own positions and levels with
        them. Once its key's let go, each oscillator fades out over its own release (see BlockControls).

        An oscillator replaying a table resynthesised from a sample (see Replaying) goes through it as the sample
        did instead: the sample's own motion takes the place of where its position's set (whatever moves the
        position moves it from there), and the sample's own loudness the place of the note's shape, so its attack
        is the sample's. Playing a one shot, it carries on to the sample's end whether or not its key's held. */
    class Voice final : public juce::SynthesiserVoice
    {
    public:
        explicit Voice (const BlockControls& c) : controls (c)
        {
            // The note's own loudness envelope; its release is the voice's own, so an envelope can set it.
            envelope.setParameters ({ 0.005f, 0.25f, 0.8f, usualRelease });
        }

        bool canPlaySound (juce::SynthesiserSound* sound) override { return dynamic_cast<Sound*> (sound) != nullptr; }

        void setCurrentPlaybackSampleRate (double newRate) override
        {
            juce::SynthesiserVoice::setCurrentPlaybackSampleRate (newRate);

            if (newRate > 0.0)
                for (auto& player : players)
                    player.prepare (newRate);
        }

        /** Whether the note's replaying an oscillator's table, and where it's got to in it. */
        bool isReplaying (int osc) const noexcept           { return isVoiceActive() && replaying[(size_t) osc] && ! players[(size_t) osc].isFinished(); }
        float getReplayedPosition (int osc) const noexcept  { return players[(size_t) osc].getPosition(); }

        void startNote (int note, float velocity, juce::SynthesiserSound*, int pitchWheel) override
        {
            noteNumber = note;
            gain = velocity;
            phases.fill (0.0);

            // In tune with itself to start with; its tunes, as they're set, follow at its first sample.
            shownTunes.fill (Tuning::toPosition (0.0f));
            setBend (pitchWheel);
            envelope.setSampleRate (getSampleRate());
            envelope.reset();
            envelope.noteOn();
            releasing = false;
            fades.fill (1.0f);
            replaying.fill (false);

            // Each replay from the start of its sample, with noise of its own.
            for (auto& player : players)
            {
                seed = seed * 1664525u + 1013904223u;
                player.start (seed);
            }

            // An oscillator that's on starts sounding at once; one that's off stays silent.
            for (int osc = 0; osc < numOscillators; ++osc)
                onGains[(size_t) osc] = controls.on[(size_t) osc] ? 1.0f : 0.0f;

            for (auto& own : envelopes)
                own.start (true);

            // The note's filters start afresh, set as they are at its first sample.
            for (auto& stage : filters)
                stage.prepare (getSampleRate(), {});
            for (auto& pair : memories)
                pair = {};
            filtersStarting = true;
            untilFilterUpdate = 0;
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (allowTailOff)
            {
                // Held where it's got to, then faded out by each oscillator's release.
                releasing = true;
                heldLevel = lastLevel;

                for (auto& own : envelopes)
                    own.release();
            }
            else
            {
                envelope.reset();
                replaying.fill (false);
                clearCurrentNote();
            }
        }

        void pitchWheelMoved (int value) override     { setBend (value); }
        void controllerMoved (int, int) override      {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int startSample, int numSamples) override
        {
            if (! isVoiceActive())
                return;

            jassert (output.getNumChannels() == 2 * numOscillators);
            auto* const* channels = output.getArrayOfWritePointers();
            const auto onStep = (float) (1.0 / (0.01 * getSampleRate()));     // switching on or off takes 10 ms

            for (int i = startSample; i < startSample + numSamples; ++i)
            {
                // This note's envelopes, then its positions, levels and volume, each moved by what every note shares
                // (an LFO, a MIDI controller), and by this note's own envelope and velocity, all added up.
                for (size_t e = 0; e < envelopes.size(); ++e)
                    envelopes[e].tick (controls.envelopes[e]);

                const auto offsetOf = [&] (int target)
                {
                    const auto& control = controls.targets[(size_t) target];
                    auto offset = control.sharedOffset[(size_t) i];
                    if (control.envelope >= 0)
                        offset += control.envelopeScale * envelopes[(size_t) control.envelope].level;
                    if (control.byVelocity)
                        offset += control.velocityScale * (gain - 1.0f);     // none for the hardest notes
                    return offset * control.offsetScale;
                };

                const auto valueOf = [&] (int target)
                {
                    return Modulation::applyOffset (target, controls.targets[(size_t) target].setTo[(size_t) i], offsetOf (target));
                };

                // How hard the note's played changes nothing by itself: only velocity given something to move, such
                // as a level or the volume, makes softer notes quieter.
                const auto volume = valueOf (Modulation::volume);
                const auto loudness = volume * volume * headroom;

                if (releasing)
                {
                    for (size_t osc = 0; osc < fades.size(); ++osc)
                        fades[osc] *= controls.releaseFactor[osc];
                }
                else
                {
                    lastLevel = envelope.getNextSample();
                }

                // This note's filters, moved by its own envelopes, follow their controls every few samples, and
                // glide between.
                if (--untilFilterUpdate <= 0)
                {
                    untilFilterUpdate = filterUpdateInterval;

                    for (int f = 0; f < Modulation::numFilters; ++f)
                    {
                        const auto& filter = controls.filters[(size_t) f];
                        auto& stage = filters[(size_t) f];

                        if (filtersStarting)
                            stage.jumpTo (filterSettings (filter, valueOf, f));
                        else if (filter.on || stage.isActive())
                            stage.setTargets (filterSettings (filter, valueOf, f));
                    }

                    filtersStarting = false;
                }

                // Each oscillator that's on (or fading out after being switched off), through the filters it's sent to.
                std::array<float, numOscillators> raw {};
                std::array<bool, numOscillators> sounding {};
                auto steps = increments;        // how far each moves on through its cycle this sample

                for (int osc = 0; osc < numOscillators; ++osc)
                {
                    auto& onGain = onGains[(size_t) osc];
                    onGain = controls.on[(size_t) osc] ? juce::jmin (1.0f, onGain + onStep) : juce::jmax (0.0f, onGain - onStep);
                    sounding[(size_t) osc] = onGain > 0.0f;

                    if (! sounding[(size_t) osc])
                    {
                        // Switched off, it replays nothing: so there's no end of a sample for the note to wait for.
                        replaying[(size_t) osc] = false;
                        continue;
                    }

                    // Each oscillator plays at its own pitch, the note's tuned by its tune, as that's moved.
                    const auto tune = valueOf (Modulation::tuneTarget (osc));
                    if (! juce::exactlyEqual (tune, shownTunes[(size_t) osc]))
                        retune (osc, tune);

                    const auto& table = *controls.tables[(size_t) osc];
                    const auto positionTarget = Modulation::positionTarget (osc);
                    const auto granularity = controls.granularity[(size_t) osc];
                    replaying[(size_t) osc] = controls.replayOn[(size_t) osc] && table.replay != nullptr;

                    if (replaying[(size_t) osc])
                    {
                        // The sample's own motion through the table, moved by whatever moves the position. The
                        // player moves the oscillator on through its cycle itself, by the sample's own pitch.
                        const auto moved = offsetOf (positionTarget);
                        raw[(size_t) osc] = players[(size_t) osc].next (table, controls.replays[(size_t) osc], frequencies[(size_t) osc], phases[(size_t) osc],
                                                                        [&] (float position)
                                                                        {
                                                                            return Granularity::snap (Modulation::applyOffset (positionTarget, position, moved), granularity);
                                                                        });
                        steps[(size_t) osc] = 0.0;
                        continue;
                    }

                    const auto position = Granularity::snap (valueOf (positionTarget), granularity);

                    if (table.highest.empty())
                    {
                        raw[(size_t) osc] = read (table, position, phases[(size_t) osc], levels[(size_t) osc]);
                        continue;
                    }

                    // A resynthesised table played as any other: read the way it's made to be, at the band limit
                    // its own harmonics call for, and in tune however many cycles its waveforms hold.
                    steps[(size_t) osc] = increments[(size_t) osc] / Wavetables::cyclesIn (table);
                    raw[(size_t) osc] = Wavetables::readFine (table, position, phases[(size_t) osc],
                                                              Wavetables::levelFor (table, position, steps[(size_t) osc]));
                }

                for (size_t f = 0; f < filters.size(); ++f)
                {
                    if (! filters[f].isActive())
                        continue;

                    const auto step = filters[f].advance();
                    const auto& sends = controls.filters[f].sends;

                    for (size_t osc = 0; osc < (size_t) numOscillators; ++osc)
                        if (sounding[osc])
                            raw[osc] = filters[f].filter (raw[osc], memories[f][osc], step, sends[osc] ? 1.0f : 0.0f);
                }

                const auto shape = releasing ? heldLevel : lastLevel;

                for (int osc = 0; osc < numOscillators; ++osc)
                {
                    if (! sounding[(size_t) osc])
                        continue;

                    // A replay has the sample's own shape rather than the note's, and a one shot doesn't fade when
                    // its key's let go.
                    const auto own = ! replaying[(size_t) osc] ? shape * fades[(size_t) osc]
                                   : (controls.replays[(size_t) osc].mode == Replaying::oneShot ? 1.0f : fades[(size_t) osc]);
                    const auto out = raw[(size_t) osc] * valueOf (Modulation::levelTarget (osc)) * loudness * own * onGains[(size_t) osc];
                    channels[osc * 2][i] += out;
                    channels[osc * 2 + 1][i] += out;
                }

                for (size_t osc = 0; osc < phases.size(); ++osc)
                {
                    phases[osc] += steps[osc];
                    if (phases[osc] >= 1.0)
                        phases[osc] -= std::floor (phases[osc]);
                }

                // The note's over once every oscillator is: faded out after its key's let go or, replaying, at the
                // end of its sample, which a one shot always plays to.
                auto over = true;

                for (size_t osc = 0; osc < fades.size() && over; ++osc)
                {
                    const auto faded = releasing && fades[osc] < 0.0003f;
                    over = ! replaying[osc] ? faded
                                            : players[osc].isFinished() || (faded && controls.replays[osc].mode != Replaying::oneShot);
                }

                if (over)
                {
                    envelope.reset();
                    replaying.fill (false);
                    clearCurrentNote();
                    break;
                }
            }
        }

    private:
        void setBend (int pitchWheel)
        {
            const auto semitones = (pitchWheel - 8192) / 8192.0 * 2.0;
            noteFrequency = 440.0 * std::pow (2.0, (noteNumber - 69 + semitones) / 12.0);

            for (int osc = 0; osc < numOscillators; ++osc)
                retune (osc, shownTunes[(size_t) osc]);
        }

        /** Sets an oscillator's pitch: the note's, tuned by its tune, as a place along the tune's travel. */
        void retune (int osc, float tune)
        {
            shownTunes[(size_t) osc] = tune;
            const auto frequency = noteFrequency * Tuning::toRatio (Tuning::fromPosition (tune));
            frequencies[(size_t) osc] = frequency;
            increments[(size_t) osc] = frequency / getSampleRate();
            levels[(size_t) osc] = Wavetables::levelFor (frequency, getSampleRate());
        }

        // Linear between samples, and between the two frames either side of the position.
        float read (const Wavetables::Table& table, float position, double phase, int level) const noexcept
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
        std::array<Modulation::EnvelopeState, Modulation::numEnvelopes> envelopes;

        // The note's own filters, and what each remembers of each oscillator's sound.
        static constexpr int filterUpdateInterval = 16;     // samples
        std::array<FilterStage, Modulation::numFilters> filters;
        std::array<std::array<FilterStage::Memory, numOscillators>, Modulation::numFilters> memories {};
        bool filtersStarting = true;
        int untilFilterUpdate = 0;

        bool releasing = false;
        float lastLevel = 0.0f, heldLevel = 0.0f;
        std::array<float, numOscillators> fades { 1.0f, 1.0f, 1.0f, 1.0f };
        std::array<float, numOscillators> onGains {};     // each oscillator fading in or out as it's switched on or off
        int noteNumber = 60;
        float gain = 0.0f;
        double noteFrequency = 440.0;

        // Each oscillator's place through its cycle, from 0 to 1, how far that moves each sample, the level of its
        // table it reads for its pitch, and its tune as a place along the tune's travel, as last worked out.
        std::array<double, numOscillators> phases {}, increments {}, frequencies {};
        std::array<int, numOscillators> levels {};
        std::array<float, numOscillators> shownTunes { 0.5f, 0.5f, 0.5f, 0.5f };

        // Each oscillator's replay of its table, and whether it's replaying it now.
        std::array<Replaying::Player, numOscillators> players;
        std::array<bool, numOscillators> replaying {};
        juce::uint32 seed = nextSeed();

        static juce::uint32 nextSeed() noexcept
        {
            static std::atomic<juce::uint32> last { 0x1234abcdu };
            return last.fetch_add (0x9e3779b9u) * 2654435761u + 1u;
        }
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

    for (int osc = 0; osc < numOscillators; ++osc)
        oscParams[(size_t) osc] = { parameters.getRawParameterValue (ParamIDs::shape (osc)),
                                    parameters.getRawParameterValue (ParamIDs::position (osc)),
                                    parameters.getRawParameterValue (ParamIDs::level (osc)),
                                    parameters.getRawParameterValue (ParamIDs::granularity (osc)),
                                    parameters.getRawParameterValue (ParamIDs::oscOn (osc)),
                                    parameters.getRawParameterValue (ParamIDs::tune (osc)),
                                    parameters.getRawParameterValue (ParamIDs::tuneZoom (osc)),
                                    parameters.getRawParameterValue (ParamIDs::replay (osc)),
                                    parameters.getRawParameterValue (ParamIDs::replayMode (osc)),
                                    parameters.getRawParameterValue (ParamIDs::replaySpeed (osc)),
                                    parameters.getRawParameterValue (ParamIDs::replayPitch (osc)),
                                    parameters.getRawParameterValue (ParamIDs::replayNoise (osc)) };

    volumeParam = parameters.getRawParameterValue (ParamIDs::volume);

    for (int f = 0; f < Modulation::numFilters; ++f)
    {
        auto& params = filterParams[(size_t) f];
        params.on = parameters.getRawParameterValue (ParamIDs::filter (f, "On"));
        params.type = parameters.getRawParameterValue (ParamIDs::filter (f, "Type"));
        for (int osc = 0; osc < numOscillators; ++osc)
            params.sends[(size_t) osc] = parameters.getRawParameterValue (ParamIDs::filterSend (f, osc));
    }

    const auto find = [this] (const char* id) { return parameters.getRawParameterValue (id); };
    fx = { find (ParamIDs::chorusOn), find (ParamIDs::chorusRate), find (ParamIDs::chorusDepth), find (ParamIDs::chorusDelay),
           find (ParamIDs::chorusFeedback),
           find (ParamIDs::delayOn), find (ParamIDs::delaySync), find (ParamIDs::delayTime), find (ParamIDs::delayDivision),
           find (ParamIDs::delayFeedback),
           find (ParamIDs::reverbOn), find (ParamIDs::reverbDelay), find (ParamIDs::reverbSize), find (ParamIDs::reverbDecay) };

    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new Voice (controls));

    synth.addSound (new Sound());

    // The starting tables are made now; any others are made in the background as they're chosen.
    for (int osc = 0; osc < numOscillators; ++osc)
        playing[(size_t) osc] = &Wavetables::get ((int) oscParams[(size_t) osc].shape->load());
    tableMaker.startThread (juce::Thread::Priority::low);

    // Init is the sound as it starts. Any control changed from then on edits the preset.
    initState = createSoundState();
    modulationAsLoaded = modulation.toValueTree();
    seenModulationVersion = modulation.getVersion();

    for (auto* parameter : getParameters())
        if (auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
            parameters.addParameterListener (withID->paramID, this);
}

WavefrontsProcessor::~WavefrontsProcessor()
{
    for (auto* parameter : getParameters())
        if (auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
            parameters.removeParameterListener (withID->paramID, this);

    tableMaker.stopThread (5000);
}

void WavefrontsProcessor::TableMaker::run()
{
    while (! threadShouldExit())
    {
        for (const auto& params : processor.oscParams)
            Wavetables::get ((int) params.shape->load());
        wait (30);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout WavefrontsProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    // A table made from a sample shows by the name it was given.
    const auto shapeText = AudioParameterChoiceAttributes().withStringFromValueFunction ([] (int index, int maximumLength)
    {
        const auto name = Wavetables::nameOf (index);
        return maximumLength > 0 ? name.substring (0, maximumLength) : name;
    });

    // The oscillators: 1 and 2 on, 3 and 4 off to begin with. 3 and 4 start at the far end of their tables, opposite
    // where 1 and 2 start.
    const std::array<juce::String, numOscillators> startingTables { "Basic Shapes", juce::CharPointer_UTF8 ("Sine \u2192 Saw"),
                                                                    "PWM", juce::CharPointer_UTF8 ("Sine \u2192 Square") };

    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto name = "Osc " + String (osc + 1);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::shape (osc), 1 }, name + " Shape", Wavetables::names(),
                                                            juce::jmax (0, Wavetables::indexOf (startingTables[(size_t) osc])), shapeText));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::position (osc), 1 }, name + " Position", 0.0f, 1.0f,
                                                           osc < 2 ? 0.0f : 1.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::level (osc), 1 }, name + " Level",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.7f, asPercentage()));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::oscOn (osc), 1 }, name + " On", osc < 2));

        // Its tune, from two octaves down to two octaves up, in tune to start with, and how far its slider's zoomed
        // in, as EZ Synth has them.
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::tune (osc), 1 }, name + " Tune",
                                                           NormalisableRange<float> (Tuning::lowest, Tuning::highest), 0.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float semitones, int) { return Tuning::toText (semitones); })
                                                               .withValueFromStringFunction (Tuning::fromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::tuneZoom (osc), 1 }, name + " Tune Zoom",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float zoom, int) { return Tuning::reachToText (Tuning::zoomToReach (zoom)); })));
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::volume, 1 }, "Volume", NormalisableRange<float> (0.0f, 1.0f), 0.7f, asPercentage()));

    // The filters, as EZ Synth has them, each switched off to begin with: a low pass, a high pass, a mid pass, a notch
    // and another low pass, at cutoffs that change the sound clearly once they're switched on.
    {
        juce::StringArray typeNames;
        for (const auto type : allFilterTypes)
            typeNames.add (FilterStage::getName (type));

        const std::array<std::pair<FilterType, float>, Modulation::numFilters> defaults { {
            { FilterType::lowPass, 1000.0f }, { FilterType::highPass, 250.0f }, { FilterType::midPass, 800.0f },
            { FilterType::notch, 1500.0f }, { FilterType::lowPass, 5000.0f } } };

        // Cutoffs are spread evenly by octave, as pitch is heard.
        const NormalisableRange<float> cutoffRange (FilterStage::lowestCutoff, FilterStage::highestCutoff,
                                                    [] (float, float, float position) { return FilterStage::positionToCutoff (position); },
                                                    [] (float, float, float hertz) { return FilterStage::cutoffToPosition (hertz); });

        for (int f = 0; f < Modulation::numFilters; ++f)
        {
            const auto name = "Filter " + String (f + 1);
            const auto id = [f] (const char* what) { return ParameterID { ParamIDs::filter (f, what), 1 }; };

            layout.add (std::make_unique<AudioParameterBool> (id ("On"), name + " On", false));
            layout.add (std::make_unique<AudioParameterChoice> (id ("Type"), name + " Type", typeNames, (int) defaults[(size_t) f].first));
            layout.add (std::make_unique<AudioParameterFloat> (id ("Cutoff"), name + " Cutoff", cutoffRange, defaults[(size_t) f].second,
                AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float hertz, int) { return formatFrequency (hertz); })
                    .withValueFromStringFunction ([] (const String& text) { return number (text) * (text.containsIgnoreCase ("k") ? 1000.0f : 1.0f); })));
            layout.add (std::make_unique<AudioParameterFloat> (id ("Resonance"), name + " Resonance", NormalisableRange<float> (0.0f, 1.0f), 0.0f, asPercentage()));
            layout.add (std::make_unique<AudioParameterFloat> (id ("Width"), name + " Width", FilterStage::widthRange(), 2.0f,
                AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float octaves, int) { return String (octaves, 1) + " oct"; })
                    .withValueFromStringFunction ([] (const String& text) { return number (text); })));
            layout.add (std::make_unique<AudioParameterFloat> (id ("Q"), name + " Q", FilterStage::qRange(), 2.0f,
                AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float q, int) { return String (q, q < 10.0f ? 1 : 0); })
                    .withValueFromStringFunction ([] (const String& text) { return number (text); })));
            layout.add (std::make_unique<AudioParameterFloat> (id ("Depth"), name + " Depth", FilterStage::depthRange(), 60.0f,
                AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float decibels, int) { return String (roundToInt (decibels)) + " dB"; })
                    .withValueFromStringFunction ([] (const String& text) { return number (text); })));
            for (int osc = 0; osc < numOscillators; ++osc)
                layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::filterSend (f, osc), 1 },
                                                                  name + " Osc " + String (osc + 1), true));
        }
    }

    // Smooth is the top of each granularity's range, past 128 steps.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto attributes = AudioParameterIntAttributes()
            .withStringFromValueFunction ([] (int steps, int) { return steps >= Granularity::smooth ? String ("Smooth") : String (steps); })
            .withValueFromStringFunction ([] (const String& text)
            {
                return text.containsIgnoreCase ("smooth") || text.trim().isEmpty() ? Granularity::smooth
                                                                                     : jlimit (Granularity::fewest, Granularity::most, text.getIntValue());
            });
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIDs::granularity (osc), 1 },
                                                         "Osc " + String (osc + 1) + " Granularity",
                                                         Granularity::fewest, Granularity::smooth, Granularity::smooth, attributes));
    }

    // How each oscillator plays a table resynthesised from a sample: replaying it as the sample went, once through,
    // to begin with. Its speed is spread evenly by ratio, as its pitch would be, with the sample's own in the middle.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto name = "Osc " + String (osc + 1) + " Replay";
        NormalisableRange<float> speedRange (Replaying::slowest, Replaying::fastest);
        speedRange.setSkewForCentre (1.0f);

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::replay (osc), 1 }, name, true));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::replayMode (osc), 1 }, name + " Mode",
                                                            Replaying::modeNames(), (int) Replaying::once));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::replaySpeed (osc), 1 }, name + " Speed", speedRange, 1.0f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::replayPitch (osc), 1 }, name + " Pitch",
                                                           NormalisableRange<float> (0.0f, 1.0f), 1.0f, asPercentage()));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::replayNoise (osc), 1 }, name + " Noise",
                                                           NormalisableRange<float> (0.0f, Replaying::mostNoise), 1.0f, asPercentage()));
    }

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
        // Its master mix, at 50%, and each oscillator's share of it, all of it to begin with.
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusMaster, 1 }, "Chorus Mix",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        for (int osc = 0; osc < numOscillators; ++osc)
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::chorusMix (osc), 1 }, "Chorus Osc " + String (osc + 1) + " Mix",
                                                               NormalisableRange<float> (0.0f, 1.0f), 1.0f, asPercentage()));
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
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::delayMaster, 1 }, "Delay Mix",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        for (int osc = 0; osc < numOscillators; ++osc)
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::delayMix (osc), 1 }, "Delay Osc " + String (osc + 1) + " Mix",
                                                               NormalisableRange<float> (0.0f, 1.0f), 1.0f, asPercentage()));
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
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbMaster, 1 }, "Reverb Mix",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.5f, asPercentage()));
        for (int osc = 0; osc < numOscillators; ++osc)
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::reverbMix (osc), 1 }, "Reverb Osc " + String (osc + 1) + " Mix",
                                                               NormalisableRange<float> (0.0f, 1.0f), 1.0f, asPercentage()));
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
    preparedSampleRate = sampleRate;
    synth.setCurrentPlaybackSampleRate (sampleRate);

    for (int osc = 0; osc < numOscillators; ++osc)
    {
        auto& params = oscParams[(size_t) osc];
        positions[(size_t) osc].reset (sampleRate, 0.03);
        levels[(size_t) osc].reset (sampleRate, 0.03);
        tunes[(size_t) osc].reset (sampleRate, 0.03);
        positions[(size_t) osc].setCurrentAndTargetValue (params.position->load());
        levels[(size_t) osc].setCurrentAndTargetValue (params.level->load());
        tunes[(size_t) osc].setCurrentAndTargetValue (Tuning::toPosition (params.tune->load()));
    }

    volume.reset (sampleRate, 0.03);
    volume.setCurrentAndTargetValue (volumeParam->load());

    for (auto& control : controls.targets)
    {
        control.setTo.assign ((size_t) samplesPerBlock, 0.0f);
        control.sharedOffset.assign ((size_t) samplesPerBlock, 0.0f);
    }

    for (int osc = 0; osc < numOscillators; ++osc)
    {
        chorus[(size_t) osc].prepare (sampleRate, 1);
        delay[(size_t) osc].prepare (sampleRate);
        reverb[(size_t) osc].prepare (sampleRate);
    }

    effectsBuffer.setSize (2 * numOscillators, samplesPerBlock);
    modulation.prepare (sampleRate, samplesPerBlock);

    for (auto& position : replayedPositions)
        position.store (-1.0f);
}

void WavefrontsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();
    buffer.clear();

    // Notes from the on-screen keyboard join the incoming MIDI, and incoming notes light up its keys.
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    if ((size_t) numSamples > controls.targets[0].setTo.size())
    {
        for (auto& control : controls.targets)
        {
            control.setTo.resize ((size_t) numSamples);
            control.sharedOffset.resize ((size_t) numSamples);
        }

        modulation.prepare (preparedSampleRate, numSamples);
    }

    // The host's tempo, for the LFOs and the delay synced to it, kept from the last block that gave one, or 120 BPM if
    // none has, as in the standalone app.
    // Whether it's playing, and from where, starts the LFOs that start when it does.
    auto tempoFromHost = false, hostPlaying = false;
    std::optional<double> beat;

    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
            {
                tempo = *bpm;
                tempoFromHost = true;
            }

            hostPlaying = position->getIsPlaying();

            if (const auto ppq = position->getPpqPosition(); ppq.hasValue())
                beat = *ppq;
        }
    }

    modulation.setTempo (tempo, tempoFromHost);
    modulation.setPlaying (hostPlaying, beat);

    // The LFOs and envelopes run through the block first, following its notes.
    modulation.process (midi, numSamples);
    using namespace Modulation;

    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto& params = oscParams[(size_t) osc];

        if (auto* table = Wavetables::tryGet ((int) params.shape->load()))
            playing[(size_t) osc] = table;

        controls.tables[(size_t) osc] = playing[(size_t) osc];
        controls.granularity[(size_t) osc] = (int) params.granularity->load();
        controls.on[(size_t) osc] = params.on->load() >= 0.5f;
        controls.replayOn[(size_t) osc] = params.replay->load() >= 0.5f;
        controls.replays[(size_t) osc] = { juce::jlimit (0, (int) Replaying::numModes - 1, juce::roundToInt (params.replayMode->load())),
                                           juce::jlimit (Replaying::slowest, Replaying::fastest, params.replaySpeed->load()),
                                           juce::jlimit (0.0f, 1.0f, params.replayPitch->load()),
                                           juce::jlimit (0.0f, Replaying::mostNoise, params.replayNoise->load()) };
        positions[(size_t) osc].setTargetValue (params.position->load());
        levels[(size_t) osc].setTargetValue (params.level->load());
        tunes[(size_t) osc].setTargetValue (Tuning::toPosition (params.tune->load()));
    }

    for (int f = 0; f < numFilters; ++f)
    {
        const auto& params = filterParams[(size_t) f];
        auto& filter = controls.filters[(size_t) f];
        filter.on = params.on->load() >= 0.5f;
        filter.type = (FilterType) juce::jlimit (0, (int) allFilterTypes.size() - 1, juce::roundToInt (params.type->load()));
        for (int osc = 0; osc < numOscillators; ++osc)
            filter.sends[(size_t) osc] = params.sends[(size_t) osc]->load() >= 0.5f;
    }

    volume.setTargetValue (volumeParam->load());

    // Where each of the notes' own controls is set (the positions by the pad, say), and how far an LFO or MIDI
    // controller moves it: they add, so moving across the pad with an LFO speeds the wavefront up, and against it
    // slows it, or turns it back. An envelope or velocity on one is left to each note to work out, on top.
    // The filters' controls, as places along their travels, aren't smoothed here, as each note's filters glide.
    std::array<juce::SmoothedValue<float>*, Modulation::volume + 1> setValues {};
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        setValues[(size_t) positionTarget (osc)] = &positions[(size_t) osc];
        setValues[(size_t) levelTarget (osc)] = &levels[(size_t) osc];
        setValues[(size_t) tuneTarget (osc)] = &tunes[(size_t) osc];
    }
    setValues[(size_t) Modulation::volume] = &volume;

    for (int t = 0; t < numVoiceTargets; ++t)
    {
        auto& control = controls.targets[(size_t) t];
        control.envelope = modulation.getEnvelopeOf (t);
        control.envelopeScale = modulation.getEnvelopeScale (t);
        control.byVelocity = modulation.isMovedByVelocity (t);
        control.velocityScale = modulation.getVelocityScale (t);
        control.offsetScale = offsetScaleOf (t);
        const auto shared = modulation.isMoved (t);
        const auto place = isFilterTarget (t) ? targetParameters[(size_t) t]->convertTo0to1 (targetValues[(size_t) t]->load()) : 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            control.setTo[(size_t) i] = isFilterTarget (t) ? place : setValues[(size_t) t]->getNextValue();
            control.sharedOffset[(size_t) i] = shared ? modulation.getCommonOffset (t, i) : 0.0f;
        }
    }

    for (int e = 0; e < numEnvelopes; ++e)
        controls.envelopes[(size_t) e] = modulation.getEnvelopeSteps (e);

    // Each oscillator fades out over the longest release of the envelopes on its level and the volume.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        auto release = 0.0f;

        for (const auto target : { levelTarget (osc), (int) Target::volume })
            if (const auto envelope = modulation.getEnvelopeOf (target); envelope >= 0)
                release = juce::jmax (release, modulation.getReleaseSeconds (envelope));

        controls.releaseFactor[(size_t) osc] = std::exp (-5.0f / ((release > 0.0f ? release : usualRelease) * (float) preparedSampleRate));
    }

    // The voices play each oscillator in stereo for the effects, whatever the output's channels.
    if (effectsBuffer.getNumSamples() < numSamples)
        effectsBuffer.setSize (2 * numOscillators, numSamples, false, false, true);

    effectsBuffer.clear (0, numSamples);
    juce::AudioBuffer<float> voices (effectsBuffer.getArrayOfWritePointers(), 2 * numOscillators, numSamples);
    synth.renderNextBlock (voices, midi, 0, numSamples);

    // Where the newest note replaying each oscillator's table has got to in it, for showing.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const Voice* newest = nullptr;

        for (int v = 0; v < synth.getNumVoices(); ++v)
            if (const auto* voice = static_cast<const Voice*> (synth.getVoice (v)); voice->isReplaying (osc))
                if (newest == nullptr || newest->wasStartedBefore (*voice))
                    newest = voice;

        replayedPositions[(size_t) osc].store (newest != nullptr ? newest->getReplayedPosition (osc) : -1.0f, std::memory_order_relaxed);
    }

    // Then each oscillator through its own chain of effects: chorus, delay, reverb. The effects' settings are shared,
    // but each oscillator has its own mix of each. The delay syncs to the host's tempo if it has one.
    const auto delayTime = getDelayTime();

    for (int osc = 0; osc < numOscillators; ++osc)
    {
        auto* left = voices.getWritePointer (osc * 2);
        auto* right = voices.getWritePointer (osc * 2 + 1);
        const Chorus::Pair pair { left, right };

        chorus[(size_t) osc].process (&pair, 1, numSamples, { valueOf (chorusRate), valueOf (chorusDepth), valueOf (chorusDelay),
                                                              valueOf (chorusFeedback), mixOf (fx.chorusOn, chorusMaster, chorusMixTarget (osc)) });
        delay[(size_t) osc].process (left, right, numSamples, { delayTime, valueOf (delayFeedback),
                                                                mixOf (fx.delayOn, delayMaster, delayMixTarget (osc)) });
        reverb[(size_t) osc].process (left, right, numSamples, { valueOf (reverbDelay), valueOf (reverbSize), valueOf (reverbDecay),
                                                                 mixOf (fx.reverbOn, reverbMaster, reverbMixTarget (osc)) });
    }

    // The oscillators together, after their effects.
    for (int osc = 1; osc < numOscillators; ++osc)
    {
        voices.addFrom (0, 0, voices, osc * 2, 0, numSamples);
        voices.addFrom (1, 0, voices, osc * 2 + 1, 0, numSamples);
    }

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

    // The preview, as it is, over everything.
    if (previewPlaying.load (std::memory_order_acquire))
    {
        const juce::SpinLock::ScopedTryLockType guard (previewLock);

        if (guard.isLocked())
        {
            const auto size = previewSound != nullptr ? previewSound->size() : (size_t) 0;
            const auto step = previewRate / preparedSampleRate;
            auto stillPlaying = size > 1;

            for (int i = 0; i < numSamples && stillPlaying; ++i)
            {
                const auto index = (size_t) previewPlace;

                if (index + 1 >= size)
                {
                    stillPlaying = false;
                    break;
                }

                const auto* sound = previewSound->data();
                const auto value = previewGain * (sound[index] + (float) (previewPlace - (double) index) * (sound[index + 1] - sound[index]));

                for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                    buffer.getWritePointer (channel)[i] += value;

                previewPlace += step;
            }

            if (! stillPlaying)
                previewPlaying.store (false, std::memory_order_release);
        }
    }

    const auto peak = buffer.getMagnitude (0, numSamples);
    const auto decay = std::pow (0.5f, (float) numSamples / (float) (preparedSampleRate * 0.15));
    outputLevel.store (juce::jmax (peak, outputLevel.load() * decay));
}

void WavefrontsProcessor::playPreview (std::shared_ptr<const std::vector<float>> sound, double sampleRate)
{
    // The sound before is let go of here, once the lock is, never on the audio thread.
    {
        const juce::SpinLock::ScopedLockType guard (previewLock);
        std::swap (previewSound, sound);
        previewRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        previewPlace = 0.0;
        previewPlaying.store (previewSound != nullptr && previewSound->size() > 1, std::memory_order_release);
    }
}

void WavefrontsProcessor::stopPreview()
{
    playPreview (nullptr, 0.0);
}

float WavefrontsProcessor::mixOf (const std::atomic<float>* on, int masterTarget, int mixTarget) const
{
    return on->load() >= 0.5f ? valueOf (masterTarget) * valueOf (mixTarget) : 0.0f;
}

float WavefrontsProcessor::valueOf (int target) const
{
    const auto value = targetValues[(size_t) target]->load();

    if (! modulation.isMoved (target))
        return value;

    // Moved along the control's travel, as its dial turns, so a rate or a time moves evenly through its range.
    const auto* parameter = targetParameters[(size_t) target];
    return parameter->convertFrom0to1 (Modulation::applyOffset (target, parameter->convertTo0to1 (value),
                                                                modulation.getOffsetAtEnd (target) * offsetScaleOf (target)));
}

float WavefrontsProcessor::offsetScaleOf (int target) const
{
    if (! Modulation::isTune (target))
        return 1.0f;

    const auto osc = target - Modulation::tune1;
    return Tuning::getModulationScale (Tuning::zoomToReach (oscParams[(size_t) osc].tuneZoom->load()));
}

FilterStage::Settings WavefrontsProcessor::getShownFilter (int f) const
{
    const auto& params = filterParams[(size_t) f];
    const BlockControls::Filter filter { params.on->load() >= 0.5f,
                                         (FilterType) juce::jlimit (0, (int) allFilterTypes.size() - 1, juce::roundToInt (params.type->load())) };
    return filterSettings (filter, [this] (int target) { return getMovedPosition (target); }, f);
}

std::array<bool, numOscillators> WavefrontsProcessor::getFilterSends (int f) const
{
    std::array<bool, numOscillators> sends {};
    for (int osc = 0; osc < numOscillators; ++osc)
        sends[(size_t) osc] = filterParams[(size_t) f].sends[(size_t) osc]->load() >= 0.5f;
    return sends;
}

float WavefrontsProcessor::getPlayedPosition (int osc) const
{
    if (const auto replayed = replayedPositions[(size_t) osc].load (std::memory_order_relaxed); replayed >= 0.0f)
        return replayed;

    return Granularity::snap (getMovedPosition (Modulation::positionTarget (osc)),
                              (int) oscParams[(size_t) osc].granularity->load());
}

float WavefrontsProcessor::getMovedPosition (int target) const
{
    const auto* parameter = targetParameters[(size_t) target];
    const auto position = parameter->convertTo0to1 (targetValues[(size_t) target]->load());

    if (! modulation.isModulated (target))
        return position;

    return Modulation::applyOffset (target, position, modulation.getOffsetAtEnd (target) * offsetScaleOf (target));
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

juce::ValueTree WavefrontsProcessor::createSoundState()
{
    // The parameters, with what the LFOs and envelopes move alongside them.
    auto state = parameters.copyState();
    state.removeChild (state.getChildWithName (Modulation::Engine::treeType), nullptr);
    state.appendChild (modulation.toValueTree(), nullptr);

    for (const auto* property : { "presetName", "presetEdited", "presetFactory", "presetCategory", "presetFile", "presetLabel" })
        state.removeProperty (property, nullptr);

    // The curves of any drawn table the oscillators play, so the sound brings them with it.
    state.removeChild (state.getChildWithName (drawnTablesType), nullptr);
    juce::ValueTree drawn (drawnTablesType);

    for (const auto& params : oscParams)
    {
        const auto index = (int) params.shape->load();
        if (Wavetables::isDrawn (index) && ! drawn.getChildWithProperty ("index", index).isValid())
            drawn.appendChild (juce::ValueTree ("Table", { { "index", index },
                                                           { "curves", Wavetables::curvesToText (Wavetables::curvesOf (index)) } }),
                               nullptr);
    }

    if (drawn.getNumChildren() > 0)
        state.appendChild (drawn, nullptr);

    // And the cycles of any table made from a sample.
    state.removeChild (state.getChildWithName (sampledTablesType), nullptr);
    juce::ValueTree sampledTables (sampledTablesType);

    for (const auto& params : oscParams)
    {
        const auto index = (int) params.shape->load();

        if (Wavetables::isLoaded (index) && ! sampledTables.getChildWithProperty ("index", index).isValid())
        {
            auto table = juce::ValueTree::fromXml (*Wavetables::sampledToXml (Wavetables::sampledOf (index), "Table"));
            table.setProperty ("index", index, nullptr);
            sampledTables.appendChild (table, nullptr);
        }
    }

    if (sampledTables.getNumChildren() > 0)
        state.appendChild (sampledTables, nullptr);

    return state;
}

void WavefrontsProcessor::loadSoundState (juce::ValueTree state)
{
    const juce::ScopedValueSetter<bool> loading (loadingSound, true);

    for (const auto* property : { "presetName", "presetEdited", "presetFactory", "presetCategory", "presetFile", "presetLabel" })
        state.removeProperty (property, nullptr);

    const auto moves = state.getChildWithName (Modulation::Engine::treeType);
    modulation.fromValueTree (moves);
    state.removeChild (moves, nullptr);
    const auto drawn = state.getChildWithName (drawnTablesType);
    state.removeChild (drawn, nullptr);
    const auto sampledTables = state.getChildWithName (sampledTablesType);
    state.removeChild (sampledTables, nullptr);

    // A sound saved before a parameter was added leaves it as it starts, rather than as it was. But a sound saved
    // before the effects had master mixes has them all the way up, so each oscillator's mix is what it was.
    for (const auto& child : initState)
    {
        if (! child.hasProperty ("id") || state.getChildWithProperty ("id", child["id"]).isValid())
            continue;

        auto added = child.createCopy();
        const auto id = child["id"].toString();
        if (id == ParamIDs::chorusMaster || id == ParamIDs::delayMaster || id == ParamIDs::reverbMaster)
            added.setProperty ("value", 1.0f, nullptr);
        state.appendChild (added, nullptr);
    }

    parameters.replaceState (state);

    // The drawn tables it was saved with come back: where they were if they can, or wherever they now are, with the
    // oscillators that played them following.
    for (const auto& table : drawn)
    {
        const auto saved = (int) table.getProperty ("index", -1);
        const auto now = Wavetables::restoreCustom (saved, Wavetables::curvesFromText (table.getProperty ("curves").toString()));

        if (now >= 0 && now != saved)
            for (int osc = 0; osc < numOscillators; ++osc)
                if ((int) oscParams[(size_t) osc].shape->load() == saved)
                    setParameterValue (ParamIDs::shape (osc), (float) now);
    }

    // So do the tables made from samples.
    for (const auto& table : sampledTables)
    {
        const auto saved = (int) table.getProperty ("index", -1);
        const auto xml = table.createXml();
        const auto now = xml != nullptr ? Wavetables::restoreSampled (saved, Wavetables::sampledFromXml (*xml)) : -1;

        if (now >= 0 && now != saved)
            for (int osc = 0; osc < numOscillators; ++osc)
                if ((int) oscParams[(size_t) osc].shape->load() == saved)
                    setParameterValue (ParamIDs::shape (osc), (float) now);
    }

    modulationAsLoaded = modulation.toValueTree();
    seenModulationVersion = modulation.getVersion();
}

void WavefrontsProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // The sound, and which preset it is, so a host's project (and the app) opens with the preset's name shown.
    auto state = createSoundState();
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("presetEdited", isPresetEdited(), nullptr);
    state.setProperty ("presetFactory", factoryPreset, nullptr);
    state.setProperty ("presetCategory", presetCategory, nullptr);
    state.setProperty ("presetFile", presetFile.getFullPathName(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void WavefrontsProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    const auto path = state.getProperty ("presetFile").toString();
    const auto name = state.getProperty ("presetName", initPresetName).toString();
    // A sound saved before there were presets isn't Init, so it shows as Init edited.
    const auto edited = (bool) state.getProperty ("presetEdited", ! state.hasProperty ("presetName"));
    const auto factory = (bool) state.getProperty ("presetFactory", false);
    const auto category = state.getProperty ("presetCategory", otherCategory).toString();
    loadSoundState (state);

    presetName = name;
    presetEdited = edited;
    factoryPreset = factory;
    presetCategory = category;
    presetFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    ++presetVersion;
}

//======================================================================================================================
namespace
{
    /** Whether a name comes before another, as Finder orders them: numbers counted as numbers, case ignored. */
    bool comesBefore (const juce::String& a, const juce::String& b)
    {
        return a.compareNatural (b) < 0;
    }

    /** The start of a file, enough to hold its first tag's attributes, read without parsing the whole of it. */
    juce::String readStart (const juce::File& file)
    {
        juce::FileInputStream stream (file);

        if (! stream.openedOk())
            return {};

        juce::MemoryBlock start;
        stream.readIntoMemoryBlock (start, 4096);
        return start.toString();
    }

    /** An attribute of the first element in some XML (after any declaration), read without parsing it. */
    juce::String findAttribute (const juce::String& xmlStart, const juce::String& attribute)
    {
        auto tagStart = xmlStart.indexOfChar ('<');

        while (tagStart >= 0 && (xmlStart[tagStart + 1] == '?' || xmlStart[tagStart + 1] == '!'))
            tagStart = xmlStart.indexOfChar (tagStart + 1, '<');

        if (tagStart < 0)
            return {};

        const auto tagEnd = xmlStart.indexOfChar (tagStart, '>');
        const auto tag = xmlStart.substring (tagStart, tagEnd < 0 ? xmlStart.length() : tagEnd);
        const auto start = tag.indexOf (" " + attribute + "=\"");

        if (start < 0)
            return {};

        const auto valueStart = start + attribute.length() + 3;
        const auto valueEnd = tag.indexOfChar (valueStart, '"');
        return tag.substring (valueStart, valueEnd < 0 ? tag.length() : valueEnd)
                  .replace ("&quot;", "\"").replace ("&apos;", "'").replace ("&lt;", "<").replace ("&gt;", ">").replace ("&amp;", "&");
    }

    juce::String findCategory (const juce::String& xmlStart)
    {
        const auto category = findAttribute (xmlStart, "presetCategory");
        return WavefrontsProcessor::getPresetCategories().contains (category) ? category : juce::String (WavefrontsProcessor::otherCategory);
    }
}

juce::File WavefrontsProcessor::getPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Wavefronts").getChildFile ("Presets");
}

juce::Array<juce::File> WavefrontsProcessor::findPresets (const juce::File& folder)
{
    auto presets = folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + presetExtension);

    std::sort (presets.begin(), presets.end(), [] (const juce::File& a, const juce::File& b)
    {
        return comesBefore (a.getFileNameWithoutExtension(), b.getFileNameWithoutExtension());
    });

    return presets;
}

bool WavefrontsProcessor::savePreset (const juce::File& file, const juce::String& category, const juce::String& label)
{
    const auto named = file.withFileExtension (presetExtension);
    const auto chosenCategory = getPresetCategories().contains (category) ? category : presetCategory;

    // The preset's name is its file's, so a preset renamed in Finder takes on the new name.
    auto xml = createSoundState().createXml();

    if (xml != nullptr)
    {
        xml->setAttribute ("presetCategory", chosenCategory);

        if (label.trim().isNotEmpty())
            xml->setAttribute ("presetLabel", label.trim());
    }

    if (xml == nullptr || ! named.getParentDirectory().createDirectory() || ! xml->writeTo (named))
        return false;

    // Saved, a factory preset becomes one of the user's own.
    presetName = named.getFileNameWithoutExtension();
    presetFile = named;
    presetCategory = chosenCategory;
    presetEdited = false;
    factoryPreset = false;
    modulationAsLoaded = modulation.toValueTree();
    seenModulationVersion = modulation.getVersion();
    ++presetVersion;
    return true;
}

bool WavefrontsProcessor::loadPresetXml (const juce::XmlElement* xml, const juce::String& name)
{
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return false;

    const auto category = xml->getStringAttribute ("presetCategory", otherCategory);
    loadSoundState (juce::ValueTree::fromXml (*xml));

    presetName = name;
    presetCategory = getPresetCategories().contains (category) ? category : juce::String (otherCategory);
    presetEdited = false;
    factoryPreset = false;
    ++presetVersion;
    return true;
}

bool WavefrontsProcessor::loadPreset (const juce::File& file)
{
    if (! loadPresetXml (juce::XmlDocument::parse (file).get(), file.getFileNameWithoutExtension()))
        return false;

    presetFile = file;
    return true;
}

void WavefrontsProcessor::loadInitPreset()
{
    loadSoundState (initState.createCopy());
    presetName = initPresetName;
    presetCategory = otherCategory;
    presetFile = juce::File();
    presetEdited = false;
    factoryPreset = false;
    ++presetVersion;
}

juce::StringArray WavefrontsProcessor::getFactoryPresetNames()
{
    juce::StringArray names;

    for (const auto& recipe : FactoryPresets::all())
        names.add (recipe.name);

    names.sortNatural();
    return names;
}

juce::String WavefrontsProcessor::getFactoryPresetCategory (const juce::String& name)
{
    for (const auto& recipe : FactoryPresets::all())
        if (name == recipe.name)
            return recipe.category;

    return otherCategory;
}

bool WavefrontsProcessor::loadFactoryPreset (const juce::String& name)
{
    for (const auto& recipe : FactoryPresets::all())
    {
        if (name != recipe.name)
            continue;

        // From Init, with the recipe's changes made on top.
        {
            const juce::ScopedValueSetter<bool> loading (loadingSound, true);
            loadSoundState (initState.createCopy());
            FactoryPresets::Sound sound { *this };
            recipe.make (sound);
            modulationAsLoaded = modulation.toValueTree();
            seenModulationVersion = modulation.getVersion();
        }

        presetName = name;
        presetCategory = recipe.category;
        presetFile = juce::File();
        presetEdited = false;
        factoryPreset = true;
        ++presetVersion;
        return true;
    }

    return false;
}

bool WavefrontsProcessor::isPresetEdited()
{
    // What moves the controls is edited too, but its version also goes up for things that aren't the sound, such as
    // waiting to learn a controller, so it's compared with what it was.
    if (const auto version = modulation.getVersion(); version != seenModulationVersion)
    {
        seenModulationVersion = version;

        if (! loadingSound && ! modulation.toValueTree().isEquivalentTo (modulationAsLoaded))
            presetEdited = true;
    }

    return presetEdited;
}

juce::StringArray WavefrontsProcessor::getPresetCategories()
{
    return { "Bass", "Keys", "Leads", "Pads", "Plucks", "Sweeps", "Textures", otherCategory };
}

juce::String WavefrontsProcessor::getPresetCategory (const juce::File& file)
{
    return findCategory (readStart (file));
}

juce::String WavefrontsProcessor::getPresetLabel (const juce::File& file)
{
    const auto label = findAttribute (readStart (file), "presetLabel").trim();
    return label.isNotEmpty() ? label : juce::String (customLabel);
}

void WavefrontsProcessor::parameterChanged (const juce::String&, float)
{
    if (! loadingSound)
        presetEdited = true;
}

juce::AudioProcessorEditor* WavefrontsProcessor::createEditor()
{
    return new WavefrontsEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WavefrontsProcessor();
}
