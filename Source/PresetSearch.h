#pragma once

#include "PresetBar.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** A panel for finding a preset, which the preset bar's magnifying glass opens, over the window, below the header.

    A search box at the top narrows the list as it's typed into: a preset is listed if every word typed is in its
    name, category or label. Beside it, Favorites lists only the presets starred as favorites, which have a star
    before their names. Under it, a chip for each category and each label: choosing some lists only the
    presets in one of the categories chosen, and with one of the labels chosen. With nothing typed or chosen, every
    preset is listed. The list shows each preset's name, category and label, and clicking a column's heading sorts
    it by that, again to turn it round. Clicking a preset, or stepping to it with the arrow keys, loads it, and the
    panel stays open so others can be tried; the one loaded is shown chosen. Escape, the cross, or the magnifying
    glass again closes it.
*/
class PresetSearch final : public juce::Component,
                           private juce::TableListBoxModel
{
public:
    PresetSearch (WavefrontsProcessor&, PresetBar&);
    ~PresetSearch() override;

    /** Called when the panel's closed. */
    std::function<void()> onClose;

    /** Reads the presets again, such as when the panel's opened, keeping what's typed and chosen. */
    void reload();

    /** Shows the preset loaded as the one chosen, if it's changed. */
    void refresh();

    /** What the list's narrowed to: words typed, and the categories and labels chosen, any of which will do. */
    struct Filter
    {
        juce::String text;
        juce::StringArray categories, labels;
        bool favoritesOnly = false;
    };

    /** Whether a preset is listed under a filter. */
    static bool matches (const PresetBar::Listed&, const Filter&);

    /** The columns the list can be sorted by. */
    enum Column { nameColumn = 1, categoryColumn, labelColumn };

    /** Sorts presets by a column, then by name and label, so the order's always the same. */
    static void sort (std::vector<PresetBar::Listed>&, Column, bool forwards);

    juce::TextEditor& getSearchBox() noexcept   { return searchBox; }

    /** The chip that lists only the favorites. */
    juce::Button& getFavoritesChip() noexcept   { return favoritesChip; }

    /** The chip for a category or a label, or nullptr if there's none. */
    juce::Button* getCategoryChip (const juce::String& category);
    juce::Button* getLabelChip (const juce::String& label);

    /** The presets listed, as they're sorted. */
    const std::vector<PresetBar::Listed>& getShown() const noexcept   { return shown; }

    /** Sorts the list by a column, as clicking its heading does. */
    void sortBy (Column, bool forwards);

    /** Loads the preset in a row of the list, as clicking it does. */
    void choose (int row);

    juce::TableListBox& getTable() noexcept   { return table; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;

private:
    /** A rounded chip that's on or off, for a category or a label. */
    class Chip final : public juce::Button
    {
    public:
        explicit Chip (const juce::String& text, bool withStar = false);
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        int getPreferredWidth() const;

    private:
        const bool withStar;
    };

    /** The cross in the corner, which closes the panel. */
    class CloseButton final : public juce::Button
    {
    public:
        CloseButton();
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };

    Filter getFilter() const;
    void update();
    void makeLabelChips();
    void close();

    /** Lays chips out in rows, from a point, wrapping at a width; returns the bottom of the last row. */
    static int flow (std::vector<std::unique_ptr<Chip>>&, juce::Rectangle<int> area);

    // TableListBoxModel
    int getNumRows() override;
    void paintRowBackground (juce::Graphics&, int row, int width, int height, bool selected) override;
    void paintCell (juce::Graphics&, int row, int column, int width, int height, bool selected) override;
    void sortOrderChanged (int column, bool forwards) override;
    void selectedRowsChanged (int lastRowSelected) override;

    WavefrontsProcessor& synthProcessor;
    PresetBar& presetBar;

    std::vector<PresetBar::Listed> all, shown;
    juce::TextEditor searchBox;
    std::vector<std::unique_ptr<Chip>> categoryChips, labelChips;
    juce::TextButton clearButton { "Clear" };
    Chip favoritesChip { "Favorites", true };
    int shownFavoritesVersion = -1;
    CloseButton closeButton;
    juce::TableListBox table { "Presets", this };

    Column sortColumn = nameColumn;
    bool sortForwards = true;
    bool showingLoaded = false;
    juce::String shownPresetName;
    int shownPresetVersion = -1;

    juce::Rectangle<int> titleArea, countArea, categoriesCaptionArea, labelsCaptionArea, emptyArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetSearch)
};
