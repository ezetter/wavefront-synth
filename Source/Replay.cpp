#include "Replay.h"

namespace
{
    template <typename Value>
    juce::String pack (const std::vector<Value>& values)
    {
        return juce::MemoryBlock (values.data(), values.size() * sizeof (Value)).toBase64Encoding();
    }

    template <typename Value>
    std::vector<Value> unpack (const juce::String& text)
    {
        juce::MemoryBlock data;
        if (text.isEmpty() || ! data.fromBase64Encoding (text) || data.getSize() % sizeof (Value) != 0)
            return {};

        std::vector<Value> values (data.getSize() / sizeof (Value));
        std::memcpy (values.data(), data.getData(), data.getSize());
        return values;
    }

    void keepFinite (std::vector<float>& values, float lowest, float highest)
    {
        for (auto& value : values)
            value = std::isfinite (value) ? juce::jlimit (lowest, highest, value) : lowest;
    }
}

std::unique_ptr<juce::XmlElement> Replay::toXml (const juce::String& tagName) const
{
    // Its lengths and frequency are packed as they are, like the tracks: written out as figures they'd come back a
    // hair off, and a table has to come back exactly as it was to be known as one that's already there.
    auto xml = std::make_unique<juce::XmlElement> (tagName);
    xml->setAttribute ("numbers", pack (std::vector<double> { length, step, centre, noiseStep }));
    xml->setAttribute ("rootNote", rootNote);
    xml->setAttribute ("pitched", pitched);
    xml->setAttribute ("cycles", cycles);
    xml->setAttribute ("position", pack (position));
    xml->setAttribute ("frequency", pack (frequency));
    xml->setAttribute ("level", pack (level));

    if (! noise.empty())
        xml->setAttribute ("noise", pack (noise));

    return xml;
}

std::shared_ptr<const Replay> Replay::fromXml (const juce::XmlElement& xml)
{
    const auto numbers = unpack<double> (xml.getStringAttribute ("numbers"));

    if (numbers.size() != 4)
        return nullptr;

    auto replay = std::make_shared<Replay>();
    replay->length = numbers[0];
    replay->step = numbers[1];
    replay->centre = numbers[2];
    replay->noiseStep = numbers[3];
    replay->rootNote = juce::jlimit (0, 127, xml.getIntAttribute ("rootNote", 60));
    replay->pitched = xml.getBoolAttribute ("pitched");
    replay->cycles = juce::jlimit (1, 4096, xml.getIntAttribute ("cycles", 1));
    replay->position = unpack<float> (xml.getStringAttribute ("position"));
    replay->frequency = unpack<float> (xml.getStringAttribute ("frequency"));
    replay->level = unpack<float> (xml.getStringAttribute ("level"));
    replay->noise = unpack<juce::uint8> (xml.getStringAttribute ("noise"));

    keepFinite (replay->position, 0.0f, 1.0f);
    keepFinite (replay->frequency, 1.0f, 30000.0f);
    keepFinite (replay->level, 0.0f, 64.0f);

    if (! std::isfinite (replay->length) || ! std::isfinite (replay->step) || ! std::isfinite (replay->centre)
        || ! std::isfinite (replay->noiseStep) || replay->noise.size() % (size_t) numBands != 0)
        return nullptr;

    return replay->isValid() ? replay : nullptr;
}
