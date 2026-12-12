#include "Modulation.h"

namespace Modulation
{
namespace
{
    struct TargetInfo
    {
        const char* parameterID;
        const char* name;
    };

    // In the order of the Target enum.
    constexpr std::array<TargetInfo, numTargets> targetInfo { {
        { "position1", "Osc 1 Position" }, { "position2", "Osc 2 Position" },
        { "position3", "Osc 3 Position" }, { "position4", "Osc 4 Position" },
        { "level1", "Osc 1 Level" }, { "level2", "Osc 2 Level" }, { "level3", "Osc 3 Level" }, { "level4", "Osc 4 Level" },
        { "tune1", "Osc 1 Tune" }, { "tune2", "Osc 2 Tune" }, { "tune3", "Osc 3 Tune" }, { "tune4", "Osc 4 Tune" },
        { "volume", "Volume" },
        { "filter1Cutoff", "Filter 1 Cutoff" }, { "filter1Resonance", "Filter 1 Resonance" }, { "filter1Width", "Filter 1 Width" },
        { "filter1Q", "Filter 1 Q" }, { "filter1Depth", "Filter 1 Depth" },
        { "filter2Cutoff", "Filter 2 Cutoff" }, { "filter2Resonance", "Filter 2 Resonance" }, { "filter2Width", "Filter 2 Width" },
        { "filter2Q", "Filter 2 Q" }, { "filter2Depth", "Filter 2 Depth" },
        { "filter3Cutoff", "Filter 3 Cutoff" }, { "filter3Resonance", "Filter 3 Resonance" }, { "filter3Width", "Filter 3 Width" },
        { "filter3Q", "Filter 3 Q" }, { "filter3Depth", "Filter 3 Depth" },
        { "filter4Cutoff", "Filter 4 Cutoff" }, { "filter4Resonance", "Filter 4 Resonance" }, { "filter4Width", "Filter 4 Width" },
        { "filter4Q", "Filter 4 Q" }, { "filter4Depth", "Filter 4 Depth" },
        { "filter5Cutoff", "Filter 5 Cutoff" }, { "filter5Resonance", "Filter 5 Resonance" }, { "filter5Width", "Filter 5 Width" },
        { "filter5Q", "Filter 5 Q" }, { "filter5Depth", "Filter 5 Depth" },
        { "chorusRate", "Chorus Rate" }, { "chorusDepth", "Chorus Depth" }, { "chorusDelay", "Chorus Delay" },
        { "chorusFeedback", "Chorus Feedback" }, { "chorusMix", "Chorus Mix" }, { "chorusMix1", "Chorus Osc 1 Mix" }, { "chorusMix2", "Chorus Osc 2 Mix" },
        { "chorusMix3", "Chorus Osc 3 Mix" }, { "chorusMix4", "Chorus Osc 4 Mix" },
        { "delayTime", "Delay Time" }, { "delayDivision", "Delay Note" }, { "delayFeedback", "Delay Feedback" }, { "delayMix", "Delay Mix" },
        { "delayMix1", "Delay Osc 1 Mix" }, { "delayMix2", "Delay Osc 2 Mix" }, { "delayMix3", "Delay Osc 3 Mix" }, { "delayMix4", "Delay Osc 4 Mix" },
        { "reverbDelay", "Reverb Pre-delay" }, { "reverbSize", "Reverb Size" }, { "reverbDecay", "Reverb Decay" }, { "reverbMix", "Reverb Mix" },
        { "reverbMix1", "Reverb Osc 1 Mix" }, { "reverbMix2", "Reverb Osc 2 Mix" }, { "reverbMix3", "Reverb Osc 3 Mix" }, { "reverbMix4", "Reverb Osc 4 Mix" },
        { "lfo1Rate", "LFO 1 Rate" }, { "lfo2Rate", "LFO 2 Rate" }, { "lfo3Rate", "LFO 3 Rate" }, { "lfo4Rate", "LFO 4 Rate" },
        { "lfo5Rate", "LFO 5 Rate" }, { "lfo6Rate", "LFO 6 Rate" }, { "lfo7Rate", "LFO 7 Rate" }, { "lfo8Rate", "LFO 8 Rate" },
        { "lfo1Phase", "LFO 1 Phase" }, { "lfo2Phase", "LFO 2 Phase" }, { "lfo3Phase", "LFO 3 Phase" }, { "lfo4Phase", "LFO 4 Phase" },
        { "lfo5Phase", "LFO 5 Phase" }, { "lfo6Phase", "LFO 6 Phase" }, { "lfo7Phase", "LFO 7 Phase" }, { "lfo8Phase", "LFO 8 Phase" },
    } };

    // Each LFO and envelope starts out different, so they're ready to use as they are.
    constexpr std::array<int, numLfos> defaultShapes { sine, triangle, saw, random, square, sampleAndHold, ramp, sine };
    constexpr std::array<float, numLfos> defaultRates { 0.5f, 2.0f, 5.0f, 0.2f, 8.0f, 4.0f, 1.0f, 0.1f };

    // How slow and fast an LFO can run, set or moved.
    constexpr float slowestRate = 0.02f, fastestRate = 200.0f;

    // How far an assignment moves its control, either way, at its full range.
    float scaleOf (const Assignment& a) noexcept     { return (a.inverted ? -1.0f : 1.0f) * a.range; }

    struct EnvelopeDefaults { float attack, decay, sustain, release; };
    constexpr std::array<EnvelopeDefaults, numEnvelopes> envelopeDefaults { {
        { 0.005f, 0.4f, 0.7f, 0.35f },      // a quick pluck that holds
        { 0.01f, 0.6f, 0.3f, 0.4f },        // falls back further
        { 0.5f, 1.0f, 0.5f, 1.0f },         // a slow swell
        { 2.0f, 2.0f, 0.6f, 2.0f },         // slower still
        { 0.001f, 0.15f, 0.0f, 0.1f },      // a short blip, for a snap of movement with each note
        { 0.02f, 1.5f, 0.0f, 0.5f },        // a long fall to nothing
        { 1.0f, 0.5f, 1.0f, 3.0f },         // a swell to the top that lingers
        { 0.005f, 3.0f, 0.2f, 1.5f },       // a slow fade from the start
    } };

    /** A range that runs evenly through the octaves, as rates and times feel. */
    juce::NormalisableRange<float> exponentialRange (float lowest, float highest)
    {
        return { lowest, highest,
                 [] (float start, float end, float proportion) { return start * std::pow (end / start, proportion); },
                 [] (float start, float end, float value) { return std::log (value / start) / std::log (end / start); } };
    }

    juce::String formatTime (float seconds)
    {
        if (const auto milliseconds = juce::roundToInt (seconds * 1000.0f); milliseconds < 1000)
            return juce::String (milliseconds) + " ms";

        return juce::String (seconds, seconds < 10.0f ? 2 : 1) + " s";
    }

    float parseTime (const juce::String& text)
    {
        const auto value = text.retainCharacters ("0123456789.").getFloatValue();
        return text.containsIgnoreCase ("ms") || ! text.containsIgnoreCase ("s") ? value / 1000.0f : value;
    }

    juce::String formatRate (float hertz)
    {
        return juce::String (hertz, hertz < 1.0f ? 2 : (hertz < 10.0f ? 1 : 0)) + " Hz";
    }

    float randomValue (juce::uint32 cycle, juce::uint32 seed) noexcept
    {
        // A hash of the cycle, so each cycle's value is the same however it's reached.
        auto x = cycle * 0x9E3779B1u + seed * 0x85EBCA6Bu + 0x0BAD5EEDu;
        x ^= x >> 15; x *= 0x2C1B3C6Du;
        x ^= x >> 12; x *= 0x297A2D39u;
        x ^= x >> 15;
        return (float) (x >> 8) / 8388608.0f - 1.0f;
    }
}

juce::StringArray getBeatRateNames()
{
    return { "1/16 per beat", "1/8 per beat", "1/6 per beat", "1/4 per beat", "1/3 per beat", "1/2 per beat", "1 per beat",
             "2 per beat", "3 per beat", "4 per beat", "6 per beat", "8 per beat" };
}

float shiftedShapeValue (int shape, float phase, juce::uint32 cycle, juce::uint32 seed, float shift) noexcept
{
    const auto shifted = phase + shift;
    const auto whole = std::floor (shifted);
    return shapeValue (shape, juce::jlimit (0.0f, 0.99999f, shifted - whole), cycle + (juce::uint32) (juce::int32) whole, seed);
}

juce::String getSourceName (int source)
{
    if (source == velocitySource)   return "Velocity";
    if (source == midiSource)       return "MIDI";
    if (source == pointerSource)    return "Pointer";

    return isEnvelope (source) ? "Env " + juce::String (source - numLfos + 1) : "LFO " + juce::String (source + 1);
}

juce::String getControllerName (int controller)
{
    const auto use = [controller]() -> juce::String
    {
        switch (controller)
        {
            case 1:  return "Mod wheel";
            case 2:  return "Breath";
            case 4:  return "Foot pedal";
            case 7:  return "Volume";
            case 10: return "Pan";
            case 11: return "Expression";
            case 64: return "Sustain pedal";
            case 71: return "Resonance";
            case 74: return "Brightness";
            default: return {};
        }
    }();

    return "CC " + juce::String (controller) + (use.isNotEmpty() ? " (" + use + ")" : juce::String());
}

juce::String Assignment::getShortName() const
{
    return source == midiSource ? "CC " + juce::String (controller) : getSourceName (source);
}

juce::String Movers::getShortName() const
{
    juce::StringArray names;

    for (const auto& assignment : slots)
        if (assignment.isActive())
            names.add (assignment.source == velocitySource ? juce::String ("Vel") : assignment.getShortName());

    return names.joinIntoString (" + ");
}

const char* getParameterID (int target)        { return targetInfo[(size_t) target].parameterID; }
juce::String getTargetName (int target)        { return targetInfo[(size_t) target].name; }

std::optional<int> findTarget (const juce::String& parameterID)
{
    for (int t = 0; t < numTargets; ++t)
        if (parameterID == targetInfo[(size_t) t].parameterID)
            return t;

    return std::nullopt;
}

juce::StringArray getShapeNames()
{
    return { "Sine", "Triangle", "Saw", "Ramp", "Square", "S&H", "Random" };
}

float shapeValue (int shape, float phase, juce::uint32 cycle, juce::uint32 seed) noexcept
{
    switch (shape)
    {
        case sine:          return std::sin (juce::MathConstants<float>::twoPi * phase);
        case triangle:      { const auto x = phase + 0.25f; return 1.0f - 4.0f * std::abs (x - std::floor (x) - 0.5f); }
        case saw:           return 2.0f * phase - 1.0f;
        case ramp:          return 1.0f - 2.0f * phase;
        case square:        return phase < 0.5f ? 1.0f : -1.0f;
        case sampleAndHold: return randomValue (cycle, seed);
        case random:
        {
            // Smoothly from one random value to the next over each cycle.
            const auto from = randomValue (cycle, seed), to = randomValue (cycle + 1, seed);
            const auto s = phase * phase * (3.0f - 2.0f * phase);
            return from + (to - from) * s;
        }
        default:            return 0.0f;
    }
}

//==============================================================================
Engine::Engine (juce::AudioProcessorValueTreeState& parameters)
{
    for (int i = 0; i < numLfos; ++i)
    {
        auto& lfo = lfos[(size_t) i];
        lfo.shape = parameters.getRawParameterValue (lfoShapeID (i));
        lfo.rate = parameters.getRawParameterValue (lfoRateID (i));
        lfo.retrigger = parameters.getRawParameterValue (lfoRetriggerID (i));
        lfo.unipolar = parameters.getRawParameterValue (lfoUnipolarID (i));
        lfo.sync = parameters.getRawParameterValue (lfoSyncID (i));
        lfo.beatRate = parameters.getRawParameterValue (lfoBeatRateID (i));
        lfo.startOnPlay = parameters.getRawParameterValue (lfoStartOnPlayID (i));
        lfo.amplitude = parameters.getRawParameterValue (lfoAmplitudeID (i));
        lfo.centre = parameters.getRawParameterValue (lfoCentreID (i));
        lfo.base = parameters.getRawParameterValue (lfoBaseID (i));
        lfo.phaseShift = parameters.getRawParameterValue (lfoPhaseID (i));
    }

    for (int i = 0; i < numEnvelopes; ++i)
    {
        auto& envelope = envelopes[(size_t) i];
        envelope.attack = parameters.getRawParameterValue (envelopeAttackID (i));
        envelope.decay = parameters.getRawParameterValue (envelopeDecayID (i));
        envelope.sustain = parameters.getRawParameterValue (envelopeSustainID (i));
        envelope.release = parameters.getRawParameterValue (envelopeReleaseID (i));
        envelope.attackCurve = parameters.getRawParameterValue (envelopeAttackCurveID (i));
        envelope.decayCurve = parameters.getRawParameterValue (envelopeDecayCurveID (i));
        envelope.releaseCurve = parameters.getRawParameterValue (envelopeReleaseCurveID (i));
    }

    for (int osc = 0; osc < numOscillators; ++osc)
        setPointerAssignment (osc, PointerAssignment::startingFor (osc));
}

void Engine::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using namespace juce;

    const auto timeAttributes = AudioParameterFloatAttributes()
                                    .withStringFromValueFunction ([] (float seconds, int) { return formatTime (seconds); })
                                    .withValueFromStringFunction (parseTime);

    // A curve as how far it bends, and which way: "Convex 40%", "Linear" or "Concave 40%".
    const auto curveText = [] (float curve, int)
    {
        const auto percent = roundToInt (std::abs (curve) * 100.0f);
        return percent == 0 ? String ("Linear") : (curve < 0.0f ? "Convex " : "Concave ") + String (percent) + "%";
    };

    const auto curveValue = [] (const String& text)
    {
        const auto amount = jlimit (0.0f, 1.0f, text.retainCharacters ("0123456789.").getFloatValue() / 100.0f);
        return text.containsIgnoreCase ("convex") || text.trimStart().startsWithChar ('-') ? -amount : amount;
    };

    for (int i = 0; i < numLfos; ++i)
    {
        const auto name = "LFO " + String (i + 1);
        auto rateRange = exponentialRange (slowestRate, fastestRate);

        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoShapeID (i), 1 }, name + " Shape", getShapeNames(),
                                                            defaultShapes[(size_t) i]));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfoRateID (i), 1 }, name + " Rate", rateRange,
                                                           defaultRates[(size_t) i],
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float hertz, int) { return formatRate (hertz); })
                                                               .withValueFromStringFunction ([] (const String& text) { return text.retainCharacters ("0123456789.").getFloatValue(); })));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoRetriggerID (i), 1 }, name + " Retrigger", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoUnipolarID (i), 1 }, name + " Unipolar", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoSyncID (i), 1 }, name + " Sync", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoBeatRateID (i), 1 }, name + " Beat Rate",
                                                            getBeatRateNames(), oneCycleABeat));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoStartOnPlayID (i), 1 }, name + " Start On Play", true));

        // Where in its wave it starts each cycle, in degrees.
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfoPhaseID (i), 1 }, name + " Phase",
                                                           NormalisableRange<float> (0.0f, 359.0f, 1.0f), 0.0f,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float degrees, int) { return String (roundToInt (degrees)) + String (CharPointer_UTF8 ("\xc2\xb0")); })
                                                               .withValueFromStringFunction ([] (const String& text) { return text.retainCharacters ("0123456789.").getFloatValue(); })));

        // How much of its whole swing the wave takes, and where in what's left over it sits.
        const auto percentage = AudioParameterFloatAttributes()
                                    .withStringFromValueFunction ([] (float value, int) { return String (roundToInt (value * 100.0f)) + "%"; })
                                    .withValueFromStringFunction ([] (const String& text) { return text.retainCharacters ("-0123456789.").getFloatValue() / 100.0f; });
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfoAmplitudeID (i), 1 }, name + " Amplitude",
                                                           NormalisableRange<float> (0.01f, 1.0f), 1.0f, percentage));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfoCentreID (i), 1 }, name + " Centre",
                                                           NormalisableRange<float> (-1.0f, 1.0f), 0.0f, percentage));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfoBaseID (i), 1 }, name + " Base",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.0f, percentage));
    }

    for (int i = 0; i < numEnvelopes; ++i)
    {
        const auto name = "Env " + String (i + 1);
        const auto& defaults = envelopeDefaults[(size_t) i];

        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { envelopeAttackID (i), 1 }, name + " Attack",
                                                           exponentialRange (0.001f, 10.0f), defaults.attack, timeAttributes));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { envelopeDecayID (i), 1 }, name + " Decay",
                                                           exponentialRange (0.005f, 10.0f), defaults.decay, timeAttributes));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { envelopeSustainID (i), 1 }, name + " Sustain",
                                                           NormalisableRange<float> (0.0f, 1.0f), defaults.sustain,
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction ([] (float value, int) { return String (roundToInt (value * 100.0f)) + "%"; })
                                                               .withValueFromStringFunction ([] (const String& text) { return text.retainCharacters ("0123456789.").getFloatValue() / 100.0f; })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { envelopeReleaseID (i), 1 }, name + " Release",
                                                           exponentialRange (0.005f, 10.0f), defaults.release, timeAttributes));

        // How the attack, decay and release curve: convex to the left, straight in the middle, concave to the right.
        for (const auto& [id, what, initial] : { std::tuple { envelopeAttackCurveID (i), " Attack Curve", Curves::defaultAttack },
                                                 std::tuple { envelopeDecayCurveID (i), " Decay Curve", Curves::defaultDecay },
                                                 std::tuple { envelopeReleaseCurveID (i), " Release Curve", Curves::defaultRelease } })
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name + what, NormalisableRange<float> (-1.0f, 1.0f), initial,
                                                               AudioParameterFloatAttributes().withStringFromValueFunction (curveText)
                                                                                              .withValueFromStringFunction (curveValue)));
    }
}

void Engine::prepare (double newSampleRate, int maximumBlockSize)
{
    sampleRate = newSampleRate;

    // A controller glides to where it's been moved over about 20 ms, so turning it never steps.
    controllerGlide = 1.0f - std::exp (-1.0f / (0.02f * (float) sampleRate));
    const auto size = (size_t) maximumBlockSize;

    for (auto& list : lfoPhases)        list.assign (size, 0.0f);
    for (auto& list : lfoCycles)        list.assign (size, 0);
    for (auto& list : lfoShifts)        list.assign (size, 0.0f);
    for (auto& list : sourceValues)     list.assign (size, 0.0f);
    for (auto& list : offsets)          list.assign (size, 0.0f);
    for (auto& list : commonOffsets)    list.assign (size, 0.0f);
}

void Engine::setTempo (double beatsPerMinute, bool fromHost) noexcept
{
    tempo = beatsPerMinute > 0.0 ? beatsPerMinute : defaultTempo;
    tempoShown.store (tempo, std::memory_order_relaxed);
    tempoFromHost.store (fromHost && beatsPerMinute > 0.0, std::memory_order_relaxed);
}

void Engine::setPlaying (bool isPlaying, std::optional<double> beat) noexcept
{
    const auto starting = isPlaying && ! hostWasPlaying;
    hostWasPlaying = isPlaying;

    if (! starting)
        return;

    for (auto& lfo : lfos)
    {
        if (lfo.startOnPlay->load() < 0.5f)
            continue;

        // Synced, it lines up with the bar from wherever the host starts, as if it had run from the song's start;
        // otherwise, or without the host's position, it starts its cycle.
        const auto rate = juce::jlimit (0, (int) beatRates.size() - 1, juce::roundToInt (lfo.beatRate->load()));
        const auto synced = lfo.sync->load() >= 0.5f;
        const auto periods = synced && beat.has_value() ? juce::jmax (0.0, *beat) * beatRates[(size_t) rate] : 0.0;
        lfo.cycle = (juce::uint32) std::floor (periods);
        lfo.phase = (float) (periods - std::floor (periods));
    }
}

float Engine::getLfoPhaseShift (int lfo) const noexcept
{
    return juce::jlimit (0.0f, 359.0f, lfos[(size_t) lfo].phaseShift->load()) / 360.0f;
}

LfoScale Engine::getLfoScale (int lfo) const noexcept
{
    const auto& state = lfos[(size_t) lfo];
    return { juce::jlimit (0.01f, 1.0f, state.amplitude->load()), juce::jlimit (-1.0f, 1.0f, state.centre->load()),
             juce::jlimit (0.0f, 1.0f, state.base->load()), state.unipolar->load() >= 0.5f };
}

double Engine::getLfoHertz (int lfo) const noexcept
{
    const auto& state = lfos[(size_t) lfo];

    if (state.sync->load() < 0.5f)
        return state.rate->load();

    const auto rate = juce::jlimit (0, (int) beatRates.size() - 1, juce::roundToInt (state.beatRate->load()));
    return beatRates[(size_t) rate] * getTempo() / 60.0;
}

void Engine::noteStarted()
{
    // The newest note's envelopes start their attack again from nothing, as each note's own do, even when the note
    // before is still held or ended just as this one began: what they move (and the screens show) goes back to where
    // it's set and sweeps out again with every note.
    for (auto& envelope : envelopes)
        envelope.newest.start (true);

    for (auto& lfo : lfos)
    {
        if (lfo.retrigger->load() >= 0.5f)
        {
            lfo.phase = 0.0f;
            ++lfo.cycle;        // a new random value for the random waves
        }
    }
}

void Engine::newestNoteEnded()
{
    newestKey = -1;

    for (auto& envelope : envelopes)
        envelope.newest.release();
}

void Engine::runSources (int start, int end)
{
    if (start >= end)
        return;

    const auto dt = 1.0 / sampleRate;

    // The envelopes first, as they can move the LFOs' rates.
    for (int e = 0; e < numEnvelopes; ++e)
    {
        auto& newest = envelopes[(size_t) e].newest;
        const auto& steps = envelopeSteps[(size_t) e];
        auto* values = sourceValues[(size_t) envelopeSource (e)].data();

        for (int i = start; i < end; ++i)
            values[i] = newest.tick (steps);
    }

    // Then the LFOs, those moving others' rates before the ones they move.
    const auto octaves = std::log ((double) fastestRate / (double) slowestRate);

    for (const auto l : lfoOrder)
    {
        auto& lfo = lfos[(size_t) l];
        // Synced to the tempo, it runs a number of cycles a beat, carrying on from where it is as the tempo changes.
        auto hertz = (double) lfo.rate->load();

        if (lfo.sync->load() >= 0.5f)
        {
            const auto rate = juce::jlimit (0, (int) beatRates.size() - 1, juce::roundToInt (lfo.beatRate->load()));
            hertz = beatRates[(size_t) rate] * tempo / 60.0;
        }

        const auto setStep = (float) (hertz * dt);
        const auto rateMoved = rateMovers[(size_t) l].any();
        const auto phaseMoved = phaseMovers[(size_t) l].any();
        const auto shape = (int) lfo.shape->load();
        const auto seed = (juce::uint32) (l * 77 + 1);
        const auto shift = getLfoPhaseShift (l);
        auto* phases = lfoPhases[(size_t) l].data();
        auto* cycles = lfoCycles[(size_t) l].data();
        auto* shifts = lfoShifts[(size_t) l].data();
        auto* values = sourceValues[(size_t) l].data();

        for (int i = start; i < end; ++i)
        {
            // Its phase moved along, a whole cycle across the Phase dial's travel.
            auto shiftNow = shift;
            if (phaseMoved)
                shiftNow += lfoControlOffsetAt (lfoPhaseTarget (l), phaseMovers[(size_t) l], smoothedPhaseControllers[(size_t) l], i);

            phases[i] = lfo.phase;
            cycles[i] = lfo.cycle;
            shifts[i] = shiftNow;
            values[i] = shiftedShapeValue (shape, lfo.phase, lfo.cycle, seed, shiftNow);

            // Its rate moved along the Rate dial's travel, evenly through the octaves, never past either end.
            auto step = setStep;
            if (rateMoved)
                step = (float) (juce::jlimit ((double) slowestRate, (double) fastestRate,
                                              hertz * std::exp ((double) lfoControlOffsetAt (lfoRateTarget (l), rateMovers[(size_t) l],
                                                                                             smoothedRateControllers[(size_t) l], i) * octaves)) * dt);

            lfo.phase += step;
            if (lfo.phase >= 1.0f)
            {
                lfo.phase -= std::floor (lfo.phase);
                ++lfo.cycle;
            }
        }
    }
}

std::array<int, 2> Engine::lfosMoving (int lfo) const noexcept
{
    const auto movingOf = [this] (int target)
    {
        const auto source = assignments[(size_t) target][(size_t) motionSlot].source.load();
        return juce::isPositiveAndBelow (source, numLfos) ? source : -1;
    };

    return { movingOf (lfoRateTarget (lfo)), movingOf (lfoPhaseTarget (lfo)) };
}

bool Engine::isMovedBy (int lfo, int by) const noexcept
{
    // Back through what moves each one, as far as there are LFOs (any further would be a loop already).
    std::array<bool, numLfos> seen {};
    std::array<int, numLfos * 2> waiting {};
    int numWaiting = 0;

    for (const auto moving : lfosMoving (lfo))
        if (moving >= 0)
            waiting[(size_t) numWaiting++] = moving;

    while (numWaiting > 0)
    {
        const auto next = waiting[(size_t) --numWaiting];
        if (next == by)
            return true;
        if (seen[(size_t) next])
            continue;

        seen[(size_t) next] = true;
        for (const auto moving : lfosMoving (next))
            if (moving >= 0 && ! seen[(size_t) moving] && numWaiting < (int) waiting.size())
                waiting[(size_t) numWaiting++] = moving;
    }

    return false;
}

float Engine::lfoControlOffsetAt (int lfoTarget, const Movers& movers, float& smoothedController, int sample) noexcept
{
    const auto& motion = movers.slots[motionSlot];
    const auto& velocity = movers.slots[velocitySlot];
    const auto& controller = movers.slots[midiSlot];
    const auto target = (size_t) lfoTarget;

    // What every note shares: the LFO moving it, which has run through this sample already, and a MIDI controller.
    auto common = 0.0f;

    if (motion.isActive() && ! isEnvelope (motion.source))
        common += scaleOf (motion) * lfoOutput (motion.source, sample, motion.phase);

    if (controller.isActive())
    {
        smoothedController += (controllerValues[(size_t) controller.controller].load (std::memory_order_relaxed) - smoothedController) * controllerGlide;
        common += scaleOf (controller) * smoothedController;
    }

    // Then the newest note's envelope and velocity.
    auto offset = common;

    if (motion.isActive() && isEnvelope (motion.source))
        offset += scaleOf (motion) * sourceValues[(size_t) motion.source][(size_t) sample];

    if (velocity.isActive())
        offset += scaleOf (velocity) * (newestVelocity.load (std::memory_order_relaxed) - 1.0f);

    commonOffsets[target][(size_t) sample] = common;
    offsets[target][(size_t) sample] = offset;
    return offset;
}

float Engine::lfoOutput (int lfo, int sample, float phaseShift) const noexcept
{
    const auto& state = lfos[(size_t) lfo];
    float value;

    if (phaseShift <= 0.0f)
    {
        value = sourceValues[(size_t) lfo][(size_t) sample];
    }
    else
    {
        // Where the wave was that share of a cycle ago, shifted as it is for everything it moves.
        value = shiftedShapeValue ((int) state.shape->load(), lfoPhases[(size_t) lfo][(size_t) sample],
                                   lfoCycles[(size_t) lfo][(size_t) sample], (juce::uint32) (lfo * 77 + 1),
                                   lfoShifts[(size_t) lfo][(size_t) sample] - phaseShift);
    }

    // Scaled and placed by its amplitude and centre (or base): a share of the control's travel, from -0.5 to 0.5,
    // or 0 to 1 unipolar, before the range.
    const auto scale = getLfoScale (lfo);
    return scale.unipolar ? scale.apply (value) : 0.5f * scale.apply (value);
}

void Engine::process (const juce::MidiBuffer& midi, int numSamples)
{
    // How each envelope moves this block, for the newest note's and every note's own.
    const auto dt = (float) (1.0 / sampleRate);

    for (int e = 0; e < numEnvelopes; ++e)
    {
        const auto& envelope = envelopes[(size_t) e];
        auto& steps = envelopeSteps[(size_t) e];
        steps.attack = Curves::Step::of (Curves::attackBendOf (envelope.attackCurve->load()), envelope.attack->load() / dt);
        steps.decay = Curves::Step::of (Curves::decayBendOf (envelope.decayCurve->load()), envelope.decay->load() / dt);
        steps.release = Curves::Step::of (Curves::releaseBendOf (envelope.releaseCurve->load()), envelope.release->load() / dt);
        steps.sustain = envelope.sustain->load();
    }

    // What moves each LFO's rate this block, and the order they run in: an LFO moving another's rate runs first, so
    // the one it moves can follow it sample by sample. (A loop can't be set, but one caught while being changed would
    // be let go of.)
    for (int l = 0; l < numLfos; ++l)
    {
        rateMovers[(size_t) l] = getMovers (lfoRateTarget (l));
        phaseMovers[(size_t) l] = getMovers (lfoPhaseTarget (l));
    }

    // Each LFO after those moving its rate or phase: round after round, those whose movers have all run. A loop (which
    // can't be set, but might be caught while being changed) is let go of, so the LFOs in it run as they're set.
    const auto movingLfo = [] (Movers& movers) -> int&
    {
        return movers.slots[motionSlot].source;
    };

    std::array<bool, numLfos> placed {};
    int numPlaced = 0;

    while (numPlaced < numLfos)
    {
        const auto before = numPlaced;

        for (int l = 0; l < numLfos; ++l)
        {
            if (placed[(size_t) l])
                continue;

            auto ready = true;
            for (auto* movers : { &rateMovers[(size_t) l], &phaseMovers[(size_t) l] })
                if (const auto by = movingLfo (*movers); juce::isPositiveAndBelow (by, numLfos) && ! placed[(size_t) by])
                    ready = false;

            if (ready)
            {
                placed[(size_t) l] = true;
                lfoOrder[(size_t) numPlaced++] = l;
            }
        }

        if (numPlaced == before)
        {
            for (int l = 0; l < numLfos; ++l)
            {
                if (placed[(size_t) l])
                    continue;

                for (auto* movers : { &rateMovers[(size_t) l], &phaseMovers[(size_t) l] })
                    if (const auto by = movingLfo (*movers); juce::isPositiveAndBelow (by, numLfos) && ! placed[(size_t) by])
                        movingLfo (*movers) = -1;
            }
        }
    }

    int done = 0;

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        const auto position = juce::jlimit (0, numSamples, metadata.samplePosition);
        runSources (done, position);
        done = juce::jmax (done, position);

        const auto key = (size_t) ((message.getChannel() - 1) * 128 + message.getNoteNumber());

        if (message.isNoteOn())
        {
            newestKey = (int) key;
            newestVelocity.store (message.getFloatVelocity(), std::memory_order_relaxed);
            noteStarted();
        }
        else if (message.isController())
        {
            const auto controller = message.getControllerNumber();
            controllerValues[(size_t) controller].store ((float) message.getControllerValue() / 127.0f, std::memory_order_relaxed);

            // Waiting to learn one: this is it.
            if (const auto target = learning.exchange (-1); target >= 0)
            {
                auto assignment = getAssignment (target, midiSlot);
                assignment.source = midiSource;
                assignment.controller = controller;
                setAssignment (target, assignment);
            }
        }
        else if (message.isNoteOff())
        {
            if ((int) key == newestKey)
                newestNoteEnded();
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            newestNoteEnded();
        }
    }

    runSources (done, numSamples);

    // How far each target's moved, sample by sample: what its LFO or envelope, velocity and MIDI controller move it
    // by, added up.
    for (int t = 0; t < numTargets; ++t)
    {
        // An LFO's rate was worked out as the LFO ran, from what moved it then.
        const auto rate = isLfoControl (t);
        const auto movers = isLfoRate (t) ? rateMovers[(size_t) lfoOfRate (t)]
                          : isLfoPhase (t) ? phaseMovers[(size_t) lfoOfPhase (t)] : getMovers (t);
        const auto& motion = movers.slots[motionSlot];
        const auto& velocity = movers.slots[velocitySlot];
        const auto& controller = movers.slots[midiSlot];

        moved[(size_t) t] = movers.any() && numSamples > 0;
        blockEnvelopes[(size_t) t] = motion.isActive() && isEnvelope (motion.source) ? motion.source - numLfos : -1;
        blockEnvelopeScales[(size_t) t] = scaleOf (motion);
        blockByVelocity[(size_t) t] = velocity.isActive();
        blockVelocityScales[(size_t) t] = scaleOf (velocity);

        // An empty block, which some hosts send between real ones to pass on parameter changes, plays nothing and
        // moves nothing: where each control was last moved to (as the screens show it) stays as the last real block
        // left it, rather than falling back to where it's set.
        if (numSamples <= 0)
            continue;

        constexpr float jumpSize = 0.02f;
        auto& lastOffset = lastOffsets[(size_t) t];

        if (! moved[(size_t) t])
        {
            if (std::abs (lastOffset) > jumpSize)
                jumps[(size_t) t].fetch_add (1, std::memory_order_relaxed);

            lastOffset = 0.0f;
            endOffsets[(size_t) t].store (0.0f, std::memory_order_relaxed);
            continue;
        }

        auto* out = offsets[(size_t) t].data();

        if (! rate)
        {
            auto* common = commonOffsets[(size_t) t].data();
            std::fill (common, common + numSamples, 0.0f);

            // What every note shares: an LFO, and a MIDI controller.
            if (motion.isActive() && ! isEnvelope (motion.source))
            {
                const auto scale = scaleOf (motion);
                for (int i = 0; i < numSamples; ++i)
                    common[i] += scale * lfoOutput (motion.source, i, motion.phase);
            }

            if (controller.isActive())
            {
                const auto scale = scaleOf (controller);
                const auto value = controllerValues[(size_t) controller.controller].load (std::memory_order_relaxed);
                auto& smoothed = smoothedControllers[(size_t) t];

                for (int i = 0; i < numSamples; ++i)
                {
                    smoothed += (value - smoothed) * controllerGlide;
                    common[i] += scale * smoothed;
                }
            }

            std::copy (common, common + numSamples, out);

            // Then the newest note's own: its envelope, and its velocity (none for the hardest, the whole range for the
            // softest).
            if (blockEnvelopes[(size_t) t] >= 0)
            {
                const auto scale = scaleOf (motion);
                const auto* values = sourceValues[(size_t) motion.source].data();
                for (int i = 0; i < numSamples; ++i)
                    out[i] += scale * values[i];
            }

            if (velocity.isActive())
            {
                const auto offset = scaleOf (velocity) * (newestVelocity.load (std::memory_order_relaxed) - 1.0f);
                for (int i = 0; i < numSamples; ++i)
                    out[i] += offset;
            }
        }

        // A jump anywhere in the block, from the block before's last sample on.
        for (int i = 0; i < numSamples; ++i)
        {
            if (std::abs (out[i] - lastOffset) > jumpSize)
            {
                jumps[(size_t) t].fetch_add (1, std::memory_order_relaxed);
                break;
            }

            lastOffset = out[i];
        }

        lastOffset = out[numSamples - 1];
        endOffsets[(size_t) t].store (out[numSamples - 1], std::memory_order_relaxed);
    }

    if (numSamples > 0)
    {
        for (int l = 0; l < numLfos; ++l)
        {
            // Where it is along its wave as drawn (shifted by its Phase dial), its phase moved too.
            const auto shown = lfoPhases[(size_t) l][(size_t) numSamples - 1] + lfoShifts[(size_t) l][(size_t) numSamples - 1] - getLfoPhaseShift (l);
            lfoPhaseShown[(size_t) l].store (shown - std::floor (shown), std::memory_order_relaxed);
        }

        for (int s = 0; s < numSources; ++s)
            sourceShown[(size_t) s].store (sourceValues[(size_t) s][(size_t) numSamples - 1], std::memory_order_relaxed);

        for (int e = 0; e < numEnvelopes; ++e)
            envelopeStageShown[(size_t) e].store (envelopes[(size_t) e].newest.stage, std::memory_order_relaxed);
    }
}

Assignment Engine::getAssignment (int target, int slot) const noexcept
{
    const auto& shared = assignments[(size_t) target][(size_t) slot];
    Assignment result;
    result.source = shared.source.load();
    result.range = shared.range.load();
    result.phase = shared.phase.load();
    result.inverted = shared.inverted.load();
    result.controller = shared.controller.load();
    return result;
}

Movers Engine::getMovers (int target) const noexcept
{
    Movers movers;
    for (int slot = 0; slot < numSlots; ++slot)
        movers.slots[(size_t) slot] = getAssignment (target, slot);
    return movers;
}

void Engine::clearAssignment (int target, int slot)
{
    assignments[(size_t) target][(size_t) slot].source.store (-1);
    ++version;
}

bool Engine::wouldLoop (int target, int source) const noexcept
{
    if (! isLfoControl (target) || ! juce::isPositiveAndBelow (source, numLfos))
        return false;

    // Back from the source through what moves each one's rate and phase: reaching the LFO it would move closes a loop.
    const auto movedLfo = lfoOfControl (target);
    return source == movedLfo || isMovedBy (source, movedLfo);
}

bool Engine::setAssignment (int target, const Assignment& assignment)
{
    // Only the sources with cards move any control; the pointer has its own.
    if (! juce::isPositiveAndBelow (assignment.source, numAllSources))
    {
        jassertfalse;
        return false;
    }

    if (wouldLoop (target, assignment.source))
        return false;

    auto& shared = assignments[(size_t) target][(size_t) slotOf (assignment.source)];
    shared.range.store (juce::jlimit (0.0f, 1.0f, assignment.range));
    shared.phase.store (juce::jlimit (0.0f, 0.9999f, assignment.phase));
    shared.inverted.store (assignment.inverted);
    shared.controller.store (juce::jlimit (0, 127, assignment.controller));
    shared.source.store (assignment.source);
    ++version;
    return true;
}

PointerAssignment Engine::getPointerAssignment (int osc) const noexcept
{
    const auto& shared = pointerAssignments[(size_t) osc];
    PointerAssignment result;
    result.on = shared.on.load();
    result.range = shared.range.load();
    result.inverted = shared.inverted.load();
    return result;
}

void Engine::setPointerAssignment (int osc, const PointerAssignment& assignment)
{
    auto& shared = pointerAssignments[(size_t) osc];
    shared.on.store (assignment.on);
    shared.range.store (juce::jlimit (0.0f, 1.0f, assignment.range));
    shared.inverted.store (assignment.inverted);
    ++version;
}

juce::Array<int> Engine::getTargetsOf (int source) const
{
    juce::Array<int> result;

    if (source == pointerSource)
    {
        for (int osc = 0; osc < numOscillators; ++osc)
            if (pointerAssignments[(size_t) osc].on.load())
                result.add (positionTarget (osc));

        return result;
    }

    for (int t = 0; t < numTargets; ++t)
        if (assignments[(size_t) t][(size_t) slotOf (source)].source.load() == source)
            result.add (t);

    return result;
}

juce::ValueTree Engine::toValueTree() const
{
    juce::ValueTree tree (treeType);

    // Sources are saved by number, so how many LFOs and envelopes there were goes with them (see fromValueTree).
    tree.setProperty ("lfos", numLfos, nullptr);
    tree.setProperty ("pointerStartsOff", true, nullptr);
    tree.setProperty ("envelopes", numEnvelopes, nullptr);

    // One for each source moving each control, as a sound saved when a control had only one moving it has.
    for (int t = 0; t < numTargets; ++t)
    for (int slot = 0; slot < numSlots; ++slot)
    {
        const auto assignment = getAssignment (t, slot);

        if (! assignment.isActive())
            continue;

        juce::ValueTree child ("Assignment");
        child.setProperty ("target", getParameterID (t), nullptr);
        child.setProperty ("source", assignment.source, nullptr);
        child.setProperty ("range", assignment.range, nullptr);
        child.setProperty ("phase", assignment.phase, nullptr);
        child.setProperty ("inverted", assignment.inverted, nullptr);
        if (assignment.source == midiSource)
            child.setProperty ("controller", assignment.controller, nullptr);
        tree.appendChild (child, nullptr);
    }

    // The pointer, only where it's been changed from how it starts, so a sound saved before it could be changed
    // reads back the same.
    for (int osc = 0; osc < numOscillators; ++osc)
    {
        const auto pointer = getPointerAssignment (osc);

        if (pointer == PointerAssignment::startingFor (osc))
            continue;

        juce::ValueTree child ("Pointer");
        child.setProperty ("target", getParameterID (positionTarget (osc)), nullptr);
        child.setProperty ("on", pointer.on, nullptr);
        child.setProperty ("range", pointer.range, nullptr);
        child.setProperty ("inverted", pointer.inverted, nullptr);
        tree.appendChild (child, nullptr);
    }

    return tree;
}

void Engine::fromValueTree (const juce::ValueTree& tree)
{
    // A sound saved with fewer LFOs and envelopes (five of each, before there were eight) numbered its envelopes,
    // velocity and MIDI from where its LFOs and envelopes ended, so each is moved to where it's numbered now.
    const int savedLfos = tree.getProperty ("lfos", 5), savedEnvelopes = tree.getProperty ("envelopes", 5);
    const auto sourceNow = [savedLfos, savedEnvelopes] (int saved)
    {
        if (saved < 0)                                  return -1;
        if (saved < savedLfos)                          return saved < numLfos ? saved : -1;
        if (saved < savedLfos + savedEnvelopes)         return saved - savedLfos < numEnvelopes ? envelopeSource (saved - savedLfos) : -1;
        if (saved == savedLfos + savedEnvelopes)        return velocitySource;
        if (saved == savedLfos + savedEnvelopes + 1)    return midiSource;
        return -1;
    };

    for (int t = 0; t < numTargets; ++t)
        for (int slot = 0; slot < numSlots; ++slot)
            clearAssignment (t, slot);

    // The pointer as it started when the sound was saved: off now, but on in a sound saved before it started off.
    const auto pointerStartsOff = (bool) tree.getProperty ("pointerStartsOff", false);
    const auto pointerStart = [pointerStartsOff] (int osc)
    {
        return pointerStartsOff ? PointerAssignment::startingFor (osc) : PointerAssignment::startedOnFor (osc);
    };

    for (int osc = 0; osc < numOscillators; ++osc)
        setPointerAssignment (osc, pointerStart (osc));

    for (const auto& child : tree)
    {
        if (child.hasType ("Pointer"))
        {
            const auto target = findTarget (child.getProperty ("target").toString());

            if (target.has_value() && isPosition (*target))
            {
                const auto osc = oscillatorOf (*target);
                auto pointer = pointerStart (osc);
                pointer.on = child.getProperty ("on", pointer.on);
                pointer.range = child.getProperty ("range", pointer.range);
                pointer.inverted = child.getProperty ("inverted", pointer.inverted);
                setPointerAssignment (osc, pointer);
            }

            continue;
        }

        if (const auto target = findTarget (child.getProperty ("target").toString()))
        {
            Assignment assignment;
            assignment.source = sourceNow (child.getProperty ("source", -1));
            assignment.range = child.getProperty ("range", 0.5f);
            assignment.phase = child.getProperty ("phase", 0.0f);
            assignment.inverted = child.getProperty ("inverted", false);
            assignment.controller = child.getProperty ("controller", 1);
            if (assignment.isActive() && assignment.source < numAllSources)
                setAssignment (*target, assignment);
        }
    }
}
}
