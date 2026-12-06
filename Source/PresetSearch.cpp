#include "PresetSearch.h"

#include "Favorites.h"

#include "Controls.h"

namespace
{
    constexpr auto chipHeight = 26, chipGap = 6, rowHeight = 28;
}

//==============================================================================
PresetSearch::Chip::Chip (const juce::String& text, bool star)
    : Button (text),
      withStar (star)
{
    setClickingTogglesState (true);
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (false);
    setTooltip ("List only presets with this, or with any other chosen beside it");
}

int PresetSearch::Chip::getPreferredWidth() const
{
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (PresetFonts::body (13.0f).boldened(), getButtonText())) + 26 + (withStar ? 18 : 0);
}

void PresetSearch::Chip::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    const auto radius = bounds.getHeight() / 2.0f;
    const auto on = getToggleState();

    if (on)
    {
        g.setColour (Look::accent.brighter (highlighted || down ? 0.15f : 0.0f));
        g.fillRoundedRectangle (bounds, radius);
    }
    else
    {
        g.setColour (Look::background.brighter (highlighted ? 0.12f : 0.0f));
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (Look::outline.brighter (highlighted ? 0.3f : 0.0f));
        g.drawRoundedRectangle (bounds, radius, 1.0f);
    }

    g.setFont (PresetFonts::body (13.0f).boldened());
    g.setColour (on ? Look::background : (highlighted ? Look::text : Look::dimText));
    auto area = getLocalBounds();

    // A star before the text, solid yellow, or dark on the chip when it's on.
    if (withStar)
    {
        area.removeFromLeft (12);
        const auto starArea = area.removeFromLeft (14).toFloat();
        area.removeFromRight (12);
        const auto star = PresetBar::makeStar (starArea.getCentre(), 6.5f);
        g.setColour (on ? Look::background : PresetBar::starColour);
        g.fillPath (star);
        g.setColour (on ? Look::background : (highlighted ? Look::text : Look::dimText));
    }

    g.drawText (getButtonText(), area, juce::Justification::centred);
}

//==============================================================================
PresetSearch::CloseButton::CloseButton()
    : Button ("Close")
{
    setTooltip ("Close the search (Escape)");
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (false);
}

void PresetSearch::CloseButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat();

    if (highlighted || down)
    {
        g.setColour (Look::outline);
        g.fillRoundedRectangle (bounds.reduced (1.0f), 6.0f);
    }

    const auto cross = bounds.withSizeKeepingCentre (9.0f, 9.0f);
    g.setColour (highlighted ? Look::text : Look::dimText);
    g.drawLine ({ cross.getTopLeft(), cross.getBottomRight() }, 1.8f);
    g.drawLine ({ cross.getBottomLeft(), cross.getTopRight() }, 1.8f);
}

//==============================================================================
PresetSearch::PresetSearch (WavefrontsProcessor& processor, PresetBar& bar)
    : synthProcessor (processor),
      presetBar (bar)
{
    setWantsKeyboardFocus (true);

    searchBox.setTitle ("Search presets");
    searchBox.setFont (PresetFonts::body (15.0f));
    searchBox.setTextToShowWhenEmpty ("Search by name, category or label", Look::dimText);
    searchBox.setIndents (10, 0);
    searchBox.setJustification (juce::Justification::centredLeft);
    searchBox.setColour (juce::TextEditor::backgroundColourId, Look::background);
    searchBox.setColour (juce::TextEditor::textColourId, Look::text);
    searchBox.setColour (juce::TextEditor::outlineColourId, Look::outline);
    searchBox.setColour (juce::TextEditor::focusedOutlineColourId, Look::accent);
    searchBox.setColour (juce::TextEditor::highlightColourId, Look::accent.withAlpha (0.4f));
    searchBox.setColour (juce::CaretComponent::caretColourId, Look::text);
    searchBox.onTextChange = [this] { update(); };
    searchBox.onEscapeKey = [this] { close(); };

    // Return loads the first preset listed.
    searchBox.onReturnKey = [this]
    {
        if (! shown.empty())
            choose (0);
    };
    addAndMakeVisible (searchBox);

    favoritesChip.setTooltip ("List only the presets starred as favorites");
    favoritesChip.onClick = [this] { update(); };
    addAndMakeVisible (favoritesChip);

    for (const auto& category : WavefrontsProcessor::getPresetCategories())
    {
        auto& chip = categoryChips.emplace_back (std::make_unique<Chip> (category));
        chip->onClick = [this] { update(); };
        addAndMakeVisible (*chip);
    }

    clearButton.setTooltip ("Clear what's typed and chosen, listing every preset");
    clearButton.setMouseClickGrabsKeyboardFocus (false);
    clearButton.setWantsKeyboardFocus (false);
    clearButton.onClick = [this]
    {
        searchBox.clear();
        favoritesChip.setToggleState (false, juce::dontSendNotification);

        for (auto* chips : { &categoryChips, &labelChips })
            for (auto& chip : *chips)
                chip->setToggleState (false, juce::dontSendNotification);

        update();
    };
    addAndMakeVisible (clearButton);

    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);

    auto& header = table.getHeader();
    header.addColumn ("Name", nameColumn, 300, 120, -1, juce::TableHeaderComponent::defaultFlags);
    header.addColumn ("Category", categoryColumn, 160, 90, -1, juce::TableHeaderComponent::defaultFlags);
    header.addColumn ("Label", labelColumn, 160, 80, -1, juce::TableHeaderComponent::defaultFlags);
    header.setStretchToFitActive (true);
    header.setSortColumnId (nameColumn, true);
    header.setColour (juce::TableHeaderComponent::backgroundColourId, Look::background);
    header.setColour (juce::TableHeaderComponent::textColourId, Look::dimText);
    header.setColour (juce::TableHeaderComponent::outlineColourId, Look::outline);
    header.setColour (juce::TableHeaderComponent::highlightColourId, Look::outline);
    table.setHeaderHeight (28);
    table.setRowHeight (rowHeight);
    table.setColour (juce::ListBox::backgroundColourId, Look::background.withAlpha (0.5f));
    table.setColour (juce::ListBox::outlineColourId, Look::outline);
    table.setOutlineThickness (1);
    table.getViewport()->setScrollBarThickness (8);
    table.setMultipleSelectionEnabled (false);
    table.setTitle ("Presets");
    addAndMakeVisible (table);

    reload();
}

PresetSearch::~PresetSearch()
{
    table.setModel (nullptr);
}

//==============================================================================
bool PresetSearch::matches (const PresetBar::Listed& preset, const Filter& filter)
{
    if (filter.favoritesOnly && ! preset.favorite)
        return false;

    if (! filter.categories.isEmpty() && ! filter.categories.contains (preset.category))
        return false;

    if (! filter.labels.isEmpty() && ! filter.labels.contains (preset.label))
        return false;

    // Every word typed is somewhere in its name, category or label.
    const auto words = juce::StringArray::fromTokens (filter.text, " ", "\"");
    const auto all = preset.name + " " + preset.category + " " + preset.label;

    for (const auto& word : words)
        if (word.trim().isNotEmpty() && ! all.containsIgnoreCase (word.trim()))
            return false;

    return true;
}

void PresetSearch::sort (std::vector<PresetBar::Listed>& presets, Column column, bool forwards)
{
    const auto categories = WavefrontsProcessor::getPresetCategories();

    // Categories in the order the menu lists them, which is by name, but for Other last.
    const auto byCategory = [&categories] (const PresetBar::Listed& a, const PresetBar::Listed& b)
    {
        return categories.indexOf (a.category) - categories.indexOf (b.category);
    };

    std::stable_sort (presets.begin(), presets.end(), [&] (const PresetBar::Listed& a, const PresetBar::Listed& b)
    {
        const auto first = column == nameColumn     ? a.name.compareNatural (b.name)
                         : column == categoryColumn ? byCategory (a, b)
                                                    : a.label.compareNatural (b.label);

        if (first != 0)
            return forwards ? first < 0 : first > 0;

        // Then, always the same way round, by name, label and category.
        if (const auto byName = a.name.compareNatural (b.name); byName != 0)
            return byName < 0;

        if (const auto byLabel = a.label.compareNatural (b.label); byLabel != 0)
            return byLabel < 0;

        return byCategory (a, b) < 0;
    });
}

juce::Button* PresetSearch::getCategoryChip (const juce::String& category)
{
    for (auto& chip : categoryChips)
        if (chip->getButtonText() == category)
            return chip.get();

    return nullptr;
}

juce::Button* PresetSearch::getLabelChip (const juce::String& label)
{
    for (auto& chip : labelChips)
        if (chip->getButtonText() == label)
            return chip.get();

    return nullptr;
}

PresetSearch::Filter PresetSearch::getFilter() const
{
    Filter filter { searchBox.getText(), {}, {}, favoritesChip.getToggleState() };

    for (const auto& chip : categoryChips)
        if (chip->getToggleState())
            filter.categories.add (chip->getButtonText());

    for (const auto& chip : labelChips)
        if (chip->getToggleState())
            filter.labels.add (chip->getButtonText());

    return filter;
}

//==============================================================================
void PresetSearch::reload()
{
    all = PresetBar::listPresets();
    makeLabelChips();
    update();
    resized();
}

void PresetSearch::makeLabelChips()
{
    // A chip for every label a preset has: Factory first, then the user's own by name. Those chosen
    // stay chosen.
    juce::StringArray chosen, labels;

    for (const auto& chip : labelChips)
        if (chip->getToggleState())
            chosen.add (chip->getButtonText());

    for (const auto& preset : all)
        labels.addIfNotAlreadyThere (preset.label);

    labels.sortNatural();

    for (const auto* last : { WavefrontsProcessor::factoryLabel })
    {
        if (labels.contains (last))
        {
            labels.removeString (last);

            if (juce::String (last) == WavefrontsProcessor::factoryLabel)
                labels.insert (0, last);
            else
                labels.add (last);
        }
    }

    juce::StringArray had;

    for (const auto& chip : labelChips)
        had.add (chip->getButtonText());

    if (had == labels)
        return;

    labelChips.clear();

    for (const auto& label : labels)
    {
        auto& chip = labelChips.emplace_back (std::make_unique<Chip> (label));
        chip->setToggleState (chosen.contains (label), juce::dontSendNotification);
        chip->onClick = [this] { update(); };
        addAndMakeVisible (*chip);
    }
}

void PresetSearch::update()
{
    const auto filter = getFilter();
    shown.clear();

    for (const auto& preset : all)
        if (matches (preset, filter))
            shown.push_back (preset);

    sort (shown, sortColumn, sortForwards);
    table.updateContent();
    table.setVisible (! shown.empty());
    shownPresetName = {};
    refresh();
    repaint();
}

void PresetSearch::refresh()
{
    // A preset starred or unstarred, here or by another copy of Wavefronts, is shown so.
    if (const auto version = favorites::getVersion(); version != shownFavoritesVersion)
    {
        shownFavoritesVersion = version;

        for (auto& preset : all)
            preset.favorite = favorites::isFavorite (PresetBar::getKey (preset));

        update();
        return;
    }

    // The preset loaded, chosen in the list, without loading it again.
    const auto name = synthProcessor.getPresetName();
    const auto version = synthProcessor.getPresetVersion();

    if (name == shownPresetName && version == shownPresetVersion)
        return;

    shownPresetName = name;
    shownPresetVersion = version;
    auto loaded = -1;

    for (size_t i = 0; i < shown.size(); ++i)
        if (presetBar.isLoaded (shown[i]))
            loaded = (int) i;

    const juce::ScopedValueSetter<bool> showing (showingLoaded, true);

    if (loaded >= 0)
        table.selectRow (loaded);
    else
        table.deselectAllRows();

    table.repaint();
}

void PresetSearch::sortBy (Column column, bool forwards)
{
    table.getHeader().setSortColumnId (column, forwards);
    sortOrderChanged (column, forwards);
}

void PresetSearch::choose (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()))
        return;

    presetBar.loadListed (shown[(size_t) row]);
    refresh();
}

void PresetSearch::close()
{
    setVisible (false);

    if (onClose != nullptr)
        onClose();
}

//==============================================================================
int PresetSearch::getNumRows()
{
    return (int) shown.size();
}

void PresetSearch::paintRowBackground (juce::Graphics& g, int row, int width, int height, bool selected)
{
    if (selected)
    {
        g.setColour (Look::accent.withAlpha (0.28f));
        g.fillRect (0, 0, width, height);
    }
    else if (row % 2 == 1)
    {
        g.setColour (Look::panel.withAlpha (0.6f));
        g.fillRect (0, 0, width, height);
    }
}

void PresetSearch::paintCell (juce::Graphics& g, int row, int column, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()))
        return;

    const auto& preset = shown[(size_t) row];
    const auto area = juce::Rectangle<int> (width, height).reduced (10, 0);

    if (column == nameColumn)
    {
        // A favorite has a star before its name.
        auto nameArea = area;

        if (preset.favorite)
        {
            g.setColour (PresetBar::starColour);
            g.fillPath (PresetBar::makeStar (nameArea.removeFromLeft (14).toFloat().getCentre(), 6.0f));
            nameArea.removeFromLeft (6);
        }

        g.setFont (PresetFonts::body (14.0f).boldened());
        g.setColour (Look::text);
        g.drawText (preset.name, nameArea, juce::Justification::centredLeft, true);
        return;
    }

    g.setFont (PresetFonts::body (13.5f));
    g.setColour (selected ? Look::text : Look::dimText);
    g.drawText (column == categoryColumn ? preset.category : preset.label, area, juce::Justification::centredLeft, true);
}

void PresetSearch::sortOrderChanged (int column, bool forwards)
{
    sortColumn = (Column) column;
    sortForwards = forwards;
    update();
}

void PresetSearch::selectedRowsChanged (int lastRowSelected)
{
    if (! showingLoaded && lastRowSelected >= 0)
        choose (lastRowSelected);
}

//==============================================================================
int PresetSearch::flow (std::vector<std::unique_ptr<Chip>>& chips, juce::Rectangle<int> area)
{
    auto x = area.getX(), y = area.getY();

    for (auto& chip : chips)
    {
        const auto width = juce::jmin (area.getWidth(), chip->getPreferredWidth());

        if (x > area.getX() && x + width > area.getRight())
        {
            x = area.getX();
            y += chipHeight + chipGap;
        }

        chip->setBounds (x, y, width, chipHeight);
        x += width + chipGap;
    }

    return chips.empty() ? area.getY() : y + chipHeight;
}

void PresetSearch::resized()
{
    auto area = getLocalBounds().reduced (20, 16);

    auto title = area.removeFromTop (26);
    closeButton.setBounds (title.removeFromRight (26));
    title.removeFromRight (10);
    titleArea = title.removeFromLeft (160);
    countArea = title;
    area.removeFromTop (10);

    auto searchRow = area.removeFromTop (34);
    favoritesChip.setBounds (searchRow.removeFromRight (favoritesChip.getPreferredWidth()).withSizeKeepingCentre (favoritesChip.getPreferredWidth(), chipHeight));
    searchRow.removeFromRight (10);
    searchBox.setBounds (searchRow);
    area.removeFromTop (14);

    auto caption = area.removeFromTop (18);
    clearButton.setBounds (caption.removeFromRight (64).withSizeKeepingCentre (64, 22));
    categoriesCaptionArea = caption;
    area.removeFromTop (6);
    area.setTop (flow (categoryChips, area));
    area.removeFromTop (12);

    labelsCaptionArea = area.removeFromTop (18);
    area.removeFromTop (6);
    area.setTop (flow (labelChips, area));
    area.removeFromTop (14);

    table.setBounds (area);
    emptyArea = area;
}

void PresetSearch::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // A shadow, so the panel stands out from the window under it.
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 18, {}).drawForRectangle (g, getLocalBounds().reduced (6));
    g.setColour (Look::panel);
    g.fillRoundedRectangle (bounds.reduced (1.0f), 10.0f);
    g.setColour (Look::outline.brighter (0.2f));
    g.drawRoundedRectangle (bounds.reduced (1.5f), 10.0f, 1.0f);

    g.setFont (PresetFonts::caption());
    g.setColour (Look::dimText);
    g.drawText ("FIND A PRESET", titleArea, juce::Justification::centredLeft);
    g.drawText ("CATEGORIES", categoriesCaptionArea, juce::Justification::centredLeft);
    g.drawText ("LABELS", labelsCaptionArea, juce::Justification::centredLeft);

    g.setFont (PresetFonts::body (13.0f));
    const auto count = shown.size() == all.size() ? juce::String ((int) all.size()) + " presets"
                                                  : juce::String ((int) shown.size()) + " of " + juce::String ((int) all.size()) + " presets";
    g.drawText (count, countArea, juce::Justification::centredRight);

    if (shown.empty())
    {
        g.setColour (Look::background.withAlpha (0.5f));
        g.fillRoundedRectangle (emptyArea.toFloat(), 6.0f);
        g.setFont (PresetFonts::body (14.0f));
        g.setColour (Look::dimText);
        g.drawText (favoritesChip.getToggleState() && std::none_of (all.begin(), all.end(), [] (const PresetBar::Listed& p) { return p.favorite; })
                        ? "No favorites yet. Star a preset, with the star beside its name, to make it one."
                        : "No presets match. Try fewer words, or other categories or labels.",
                    emptyArea, juce::Justification::centred);
    }
}

bool PresetSearch::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }

    return false;
}

void PresetSearch::visibilityChanged()
{
    if (! isVisible())
        return;

    reload();

    if (isShowing())
        searchBox.grabKeyboardFocus();
}
