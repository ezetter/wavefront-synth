#include "FiltersPage.h"

namespace
{
    constexpr float lowestShown = 20.0f, highestShown = 20000.0f;
    constexpr float topDecibels = 24.0f, bottomDecibels = -48.0f;
    constexpr int panelHeight = 320, panelGap = 12;

    float frequencyAt (float along)     { return lowestShown * std::pow (highestShown / lowestShown, along); }
    float alongAt (float frequency)     { return std::log (frequency / lowestShown) / std::log (highestShown / lowestShown); }

    juce::String shortFrequency (float hertz)
    {
        return hertz < 1000.0f ? juce::String (juce::roundToInt (hertz))
                               : juce::String (hertz / 1000.0f, hertz < 10000.0f ? 1 : 0) + "k";
    }

    juce::String longFrequency (float hertz)
    {
        return hertz < 1000.0f ? juce::String (juce::roundToInt (hertz)) + " Hz"
                               : juce::String (hertz / 1000.0f, hertz < 10000.0f ? 2 : 1) + " kHz";
    }
}

float FiltersPage::responseAt (const std::vector<FilterStage::Settings>& filters, float frequency, double sampleRate)
{
    auto gain = 1.0f;

    for (const auto& filter : filters)
        if (filter.on)
            gain *= FilterStage::responseAt (filter, frequency, sampleRate);

    return gain;
}

//======================================================================================================================
/** The graph of what the filters do together, kept up with the filters' controls as they move. */
class FiltersPage::Graph final : public juce::Component, private juce::Timer
{
public:
    explicit Graph (WavefrontsProcessor& p) : processor (p)
    {
        setInterceptsMouseClicks (false, false);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (Look::panel);
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (Look::outline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);

        const auto plot = plotArea();
        paintGrid (g, plot);

        const auto rate = processor.getPreparedSampleRate() > 0.0 ? processor.getPreparedSampleRate() : 48000.0;
        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());

        // Each filter that's on, on its own, faintly.
        for (int f = 0; f < Modulation::numFilters; ++f)
            if (shown[(size_t) f].on)
                strokeResponse (g, plot, { shown[(size_t) f] }, rate, Look::filterColour (f).withAlpha (0.6f), 1.4f);

        // What comes through all of them: one curve, or, where the oscillators that are on go through different ones,
        // one for each different chain, in the colour of the first oscillator through it.
        std::vector<int> drawn;      // the first oscillator with each different chain
        for (int osc = 0; osc < numOscillators; ++osc)
        {
            if (! oscOn[(size_t) osc] && ! (osc == 0 && std::none_of (oscOn.begin(), oscOn.end(), [] (bool on) { return on; })))
                continue;

            if (std::none_of (drawn.begin(), drawn.end(), [&] (int other) { return sameChain (other, osc); }))
                drawn.push_back (osc);
        }

        const auto same = drawn.size() <= 1;
        const auto first = drawn.empty() ? 0 : drawn.front();

        if (same)
        {
            strokeResponse (g, plot, chainFor (first), rate, Look::text.brighter (0.3f), 2.4f, true);
        }
        else
        {
            for (auto it = drawn.rbegin(); it != drawn.rend(); ++it)
                strokeResponse (g, plot, chainFor (*it), rate, Look::oscColour (*it, 0.5f), 2.2f, true);
        }

        g.restoreState();

        // Where what comes through has fallen 3 dB: the filters' cutoffs, all together.
        for (size_t i = 0; i < drawn.size() || i == 0; ++i)
        {
            const auto osc = drawn.empty() ? 0 : drawn[i];
            paintCutoffs (g, plot, chainFor (osc), rate, same ? Look::text : Look::oscColour (osc, 0.5f), (int) i);
            if (drawn.empty())
                break;
        }

        // Each filter's number at its cutoff, on the curve of what comes through.
        for (int f = 0; f < Modulation::numFilters; ++f)
        {
            if (! shown[(size_t) f].on)
                continue;

            auto through = first;
            for (const auto osc : drawn)
                if (sends[(size_t) f][(size_t) osc])
                {
                    through = osc;
                    break;
                }

            const auto chain = chainFor (through);
            const auto x = plot.getX() + alongAt (shown[(size_t) f].cutoff) * plot.getWidth();
            const auto y = yOf (plot, FiltersPage::responseAt (chain, shown[(size_t) f].cutoff, rate));
            const auto dot = juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ x, juce::jlimit (plot.getY() + 9.0f, plot.getBottom() - 9.0f, y) });
            g.setColour (Look::background);
            g.fillEllipse (dot);
            g.setColour (Look::filterColour (f));
            g.drawEllipse (dot, 1.6f);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (juce::String (f + 1), dot, juce::Justification::centred);
        }

        if (std::none_of (shown.begin(), shown.end(), [] (const auto& filter) { return filter.on; }))
        {
            g.setColour (Look::dimText);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText ("Every filter is off, so every frequency comes through. Switch one on below.",
                        plot.toNearestInt().withTrimmedTop (30).removeFromTop (24), juce::Justification::centred);
        }
    }

private:
    void timerCallback() override
    {
        // Redrawn only as the filters change.
        std::array<FilterStage::Settings, Modulation::numFilters> now;
        decltype (sends) nowSends;
        decltype (oscOn) nowOn;

        for (int f = 0; f < Modulation::numFilters; ++f)
        {
            now[(size_t) f] = processor.getShownFilter (f);
            nowSends[(size_t) f] = processor.getFilterSends (f);
        }

        for (int osc = 0; osc < numOscillators; ++osc)
            nowOn[(size_t) osc] = processor.isOscillatorOn (osc);

        const auto changed = [] (const FilterStage::Settings& a, const FilterStage::Settings& b)
        {
            return a.on != b.on || a.type != b.type || ! juce::approximatelyEqual (a.cutoff, b.cutoff)
                || ! juce::approximatelyEqual (a.resonance, b.resonance) || ! juce::approximatelyEqual (a.width, b.width)
                || ! juce::approximatelyEqual (a.q, b.q) || ! juce::approximatelyEqual (a.depth, b.depth);
        };

        auto anyChange = nowSends != sends || nowOn != oscOn;
        for (size_t f = 0; f < now.size(); ++f)
            anyChange |= changed (now[f], shown[f]);

        if (anyChange)
        {
            shown = now;
            sends = nowSends;
            oscOn = nowOn;
            repaint();
        }
    }

    juce::Rectangle<float> plotArea() const
    {
        return getLocalBounds().toFloat().reduced (14.0f, 12.0f).withTrimmedLeft (34.0f).withTrimmedBottom (18.0f);
    }

    static float yOf (juce::Rectangle<float> plot, float gain)
    {
        const auto decibels = juce::Decibels::gainToDecibels (gain, bottomDecibels - 12.0f);
        return juce::jmap (decibels, topDecibels, bottomDecibels, plot.getY(), plot.getBottom());
    }

    /** Whether two oscillators go through the same filters, of those that are on. */
    bool sameChain (int a, int b) const
    {
        for (int f = 0; f < Modulation::numFilters; ++f)
            if (shown[(size_t) f].on && sends[(size_t) f][(size_t) a] != sends[(size_t) f][(size_t) b])
                return false;
        return true;
    }

    std::vector<FilterStage::Settings> chainFor (int osc) const
    {
        std::vector<FilterStage::Settings> chain;
        for (int f = 0; f < Modulation::numFilters; ++f)
            if (shown[(size_t) f].on && sends[(size_t) f][(size_t) osc])
                chain.push_back (shown[(size_t) f]);
        return chain;
    }

    void paintGrid (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        g.setFont (juce::FontOptions (11.0f));

        for (const auto hertz : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            const auto x = plot.getX() + alongAt (hertz) * plot.getWidth();
            g.setColour (Look::outline.withAlpha (0.7f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Look::dimText);
            g.drawText (shortFrequency (hertz), juce::Rectangle<float> (40.0f, 16.0f).withCentre ({ x, plot.getBottom() + 10.0f }),
                        juce::Justification::centred);
        }

        for (auto decibels = topDecibels; decibels >= bottomDecibels; decibels -= 12.0f)
        {
            const auto y = juce::jmap (decibels, topDecibels, bottomDecibels, plot.getY(), plot.getBottom());
            g.setColour (juce::exactlyEqual (decibels, 0.0f) ? Look::outline.brighter (0.5f) : Look::outline.withAlpha (0.7f));
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (Look::dimText);
            g.drawText ((decibels > 0.0f ? "+" : "") + juce::String (juce::roundToInt (decibels)),
                        juce::Rectangle<float> (plot.getX() - 40.0f, y - 8.0f, 34.0f, 16.0f), juce::Justification::centredRight);
        }
    }

    void strokeResponse (juce::Graphics& g, juce::Rectangle<float> plot, const std::vector<FilterStage::Settings>& chain,
                         double rate, juce::Colour colour, float thickness, bool glow = false)
    {
        juce::Path path;
        const auto steps = juce::roundToInt (plot.getWidth() / 2.0f);

        for (int i = 0; i <= steps; ++i)
        {
            const auto along = (float) i / (float) steps;
            const auto point = juce::Point<float> (plot.getX() + along * plot.getWidth(),
                                                   yOf (plot, FiltersPage::responseAt (chain, frequencyAt (along), rate)));
            if (i == 0)
                path.startNewSubPath (point);
            else
                path.lineTo (point);
        }

        if (glow)
        {
            g.setColour (colour.withAlpha (0.15f));
            g.strokePath (path, juce::PathStrokeType (thickness * 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    /** Marks each place the response crosses 3 dB down, as it goes from letting the sound through to cutting it. */
    void paintCutoffs (juce::Graphics& g, juce::Rectangle<float> plot, const std::vector<FilterStage::Settings>& chain,
                       double rate, juce::Colour colour, int row)
    {
        if (chain.empty())
            return;

        constexpr int steps = 600;
        const auto threshold = juce::Decibels::decibelsToGain (-3.0f);
        auto previous = FiltersPage::responseAt (chain, frequencyAt (0.0f), rate);
        int marked = 0;

        for (int i = 1; i <= steps && marked < 4; ++i)
        {
            const auto along = (float) i / (float) steps;
            const auto now = FiltersPage::responseAt (chain, frequencyAt (along), rate);

            if ((previous >= threshold) != (now >= threshold))
            {
                // Between the two steps, where it crosses.
                const auto share = (threshold - previous) / (now - previous);
                const auto crossing = ((float) (i - 1) + share) / (float) steps;
                const auto x = plot.getX() + crossing * plot.getWidth();
                const auto y = yOf (plot, threshold);

                const float dashes[] = { 3.0f, 3.0f };
                juce::Path line;
                line.startNewSubPath (x, plot.getY());
                line.lineTo (x, plot.getBottom());
                juce::PathStrokeType (1.0f).createDashedStroke (line, line, dashes, 2);
                g.setColour (colour.withAlpha (0.55f));
                g.fillPath (line);

                g.setColour (colour);
                g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, y }));

                const auto label = "-3 dB  " + longFrequency (frequencyAt (crossing));
                const auto labelArea = juce::Rectangle<float> (110.0f, 16.0f)
                                           .withPosition (x + 6.0f > plot.getRight() - 116.0f ? x - 116.0f : x + 6.0f,
                                                          plot.getY() + 4.0f + 18.0f * (float) row);
                g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
                g.drawText (label, labelArea, x + 6.0f > plot.getRight() - 116.0f ? juce::Justification::centredRight
                                                                                  : juce::Justification::centredLeft);
                ++marked;
            }

            previous = now;
        }
    }

    WavefrontsProcessor& processor;
    std::array<FilterStage::Settings, Modulation::numFilters> shown {};
    std::array<std::array<bool, numOscillators>, Modulation::numFilters> sends {};
    std::array<bool, numOscillators> oscOn {};
};

//======================================================================================================================
/** A filter's type, as four buttons, each a small picture of what that type lets through. */
class FiltersPage::TypePicker final : public juce::Component
{
public:
    TypePicker (WavefrontsProcessor& p, int f, std::function<void (FilterType)> changed)
        : filter (f),
          onChange (std::move (changed)),
          attachment (*p.parameters.getParameter (ParamIDs::filter (f, "Type")),
                      [this] (float value)
                      {
                          chosen = juce::jlimit (0, (int) allFilterTypes.size() - 1, juce::roundToInt (value));
                          repaint();
                          if (onChange)
                              onChange ((FilterType) chosen);
                      })
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void start()     { attachment.sendInitialUpdate(); }

    void paint (juce::Graphics& g) override
    {
        const auto colour = Look::filterColour (filter);

        for (int t = 0; t < (int) allFilterTypes.size(); ++t)
        {
            const auto area = buttonArea (t);
            const auto isChosen = t == chosen;
            g.setColour (isChosen ? colour.withAlpha (0.16f) : Look::panel);
            g.fillRoundedRectangle (area, 5.0f);
            g.setColour (isChosen ? colour : Look::outline);
            g.drawRoundedRectangle (area, 5.0f, isChosen ? 1.5f : 1.0f);

            // What the type lets through, low frequencies at the left.
            const auto picture = area.reduced (5.0f, 6.0f);
            FilterStage::Settings settings;
            settings.on = true;
            settings.type = allFilterTypes[(size_t) t];
            settings.resonance = 0.2f;
            settings.width = 1.0f;
            settings.q = 1.5f;
            juce::Path path;

            for (int i = 0; i <= 40; ++i)
            {
                const auto along = (float) i / 40.0f;
                const auto gain = FilterStage::responseAt (settings, frequencyAt (0.2f + 0.6f * along), 48000.0);
                const auto y = picture.getBottom() - juce::jlimit (0.0f, 1.0f, gain / 1.6f) * picture.getHeight();
                const auto point = juce::Point<float> (picture.getX() + along * picture.getWidth(), y);
                if (i == 0) path.startNewSubPath (point); else path.lineTo (point);
            }

            g.setColour (isChosen ? colour : Look::dimText);
            g.strokePath (path, juce::PathStrokeType (1.4f));
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int t = 0; t < (int) allFilterTypes.size(); ++t)
            if (e.mouseWasClicked() && buttonArea (t).contains (e.position))
                attachment.setValueAsCompleteGesture ((float) t);
    }

private:
    juce::Rectangle<float> buttonArea (int t) const
    {
        const auto width = (float) getWidth() / (float) allFilterTypes.size();
        return juce::Rectangle<float> ((float) t * width, 0.0f, width, (float) getHeight()).reduced (2.0f, 0.0f);
    }

    const int filter;
    std::function<void (FilterType)> onChange;
    int chosen = 0;
    juce::ParameterAttachment attachment;
};

//======================================================================================================================
/** One filter's controls. Only the dials its type uses show: a low or high pass's resonance, a mid pass's width, or
    a notch's Q and depth. Switched off, it shows faintly. */
class FiltersPage::Panel final : public juce::Component
{
public:
    Panel (WavefrontsProcessor& p, int f)
        : filter (f),
          colour (Look::filterColour (f)),
          onSwitch (p.parameters, ParamIDs::filter (f, "On"), "On", colour),
          cutoff (p.parameters, ParamIDs::filter (f, "Cutoff"), "Cutoff", colour),
          resonance (p.parameters, ParamIDs::filter (f, "Resonance"), "Resonance", colour),
          width (p.parameters, ParamIDs::filter (f, "Width"), "Width", colour),
          q (p.parameters, ParamIDs::filter (f, "Q"), "Q", colour),
          depth (p.parameters, ParamIDs::filter (f, "Depth"), "Depth", colour),
          type (p, f, [this] (FilterType t) { showType (t); }),
          onWatch (*p.parameters.getParameter (ParamIDs::filter (f, "On")), [this] (float value) { showOn (value >= 0.5f); })
    {
        using namespace Modulation;
        cutoff.setModulation (p, filterTarget (f, cutoffControl));
        resonance.setModulation (p, filterTarget (f, resonanceControl));
        width.setModulation (p, filterTarget (f, widthControl));
        q.setModulation (p, filterTarget (f, qControl));
        depth.setModulation (p, filterTarget (f, depthControl));

        for (int osc = 0; osc < numOscillators; ++osc)
            addAndMakeVisible (sends.add (new Switch (p.parameters, ParamIDs::filterSend (f, osc), "Osc " + juce::String (osc + 1),
                                                      Look::oscColour (osc, 0.5f))));

        for (auto* child : std::initializer_list<juce::Component*> { &onSwitch, &cutoff, &resonance, &width, &q, &depth, &type })
            addAndMakeVisible (child);

        type.start();
        onWatch.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Look::panel);
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (on ? colour.withAlpha (0.6f) : Look::outline);
        g.drawRoundedRectangle (bounds, 10.0f, 1.0f);

        g.setColour (on ? colour : colour.withAlpha (0.45f));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText ("FILTER " + juce::String (filter + 1), titleArea, juce::Justification::centredLeft);

        g.setColour (Look::dimText.withAlpha (on ? 1.0f : 0.5f));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (FilterStage::getName (shownType), typeNameArea, juce::Justification::centredLeft);
        g.drawText ("Through it", sendsCaption, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (10, 8);
        auto top = area.removeFromTop (26);
        onSwitch.setBounds (top.removeFromRight (64));
        titleArea = top;
        area.removeFromTop (4);
        typeNameArea = area.removeFromTop (16);
        type.setBounds (area.removeFromTop (34));
        area.removeFromTop (8);

        const auto dialSize = juce::Point<int> (Dial::preferredWidth, Dial::preferredHeight);
        auto firstRow = area.removeFromTop (dialSize.y);
        const auto gap = juce::jmax (0, (firstRow.getWidth() - 2 * dialSize.x) / 3);
        cutoff.setBounds (firstRow.getX() + gap, firstRow.getY(), dialSize.x, dialSize.y);
        for (auto* second : { &resonance, &width, &q })
            second->setBounds (firstRow.getX() + 2 * gap + dialSize.x, firstRow.getY(), dialSize.x, dialSize.y);

        area.removeFromTop (6);
        auto secondRow = area.removeFromTop (dialSize.y);
        depth.setBounds (secondRow.getX() + gap, secondRow.getY(), dialSize.x, dialSize.y);

        // Which oscillators go through it, a switch for each, stacked beside the depth.
        auto sendsArea = juce::Rectangle<int> (secondRow.getX() + 2 * gap + dialSize.x - 6, secondRow.getY(), dialSize.x + 12, dialSize.y);
        sendsCaption = sendsArea.removeFromTop (16);
        for (auto* send : sends)
        {
            send->setBounds (sendsArea.removeFromTop (20));
            sendsArea.removeFromTop (2);
        }
    }

private:
    void showType (FilterType t)
    {
        shownType = t;
        resonance.setVisible (t == FilterType::lowPass || t == FilterType::highPass);
        width.setVisible (t == FilterType::midPass);
        q.setVisible (t == FilterType::notch);
        depth.setVisible (t == FilterType::notch);
        repaint();
    }

    void showOn (bool isOn)
    {
        on = isOn;
        for (auto* child : std::initializer_list<juce::Component*> { &cutoff, &resonance, &width, &q, &depth, &type })
            child->setAlpha (on ? 1.0f : 0.45f);
        for (auto* send : sends)
            send->setAlpha (on ? 1.0f : 0.45f);
        repaint();
    }

    const int filter;
    const juce::Colour colour;
    Switch onSwitch;
    juce::OwnedArray<Switch> sends;
    Dial cutoff, resonance, width, q, depth;
    TypePicker type;
    juce::ParameterAttachment onWatch;
    FilterType shownType = FilterType::lowPass;
    bool on = false;
    juce::Rectangle<int> titleArea, typeNameArea, sendsCaption;
};

//======================================================================================================================
FiltersPage::FiltersPage (WavefrontsProcessor& p) : graph (std::make_unique<Graph> (p))
{
    addAndMakeVisible (*graph);

    for (int f = 0; f < Modulation::numFilters; ++f)
        addAndMakeVisible (*panels.emplace_back (std::make_unique<Panel> (p, f)));
}

FiltersPage::~FiltersPage() = default;

void FiltersPage::paint (juce::Graphics& g)
{
    g.fillAll (Look::background);
}

void FiltersPage::resized()
{
    auto area = getLocalBounds().reduced (20, 12);
    auto bottom = area.removeFromBottom (panelHeight);
    area.removeFromBottom (12);
    graph->setBounds (area);

    const auto width = (bottom.getWidth() - panelGap * (Modulation::numFilters - 1)) / Modulation::numFilters;
    for (auto& panel : panels)
    {
        panel->setBounds (bottom.removeFromLeft (width));
        bottom.removeFromLeft (panelGap);
    }
}
