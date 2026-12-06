#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Loads and saves presets: arrows to step through the factory presets and those saved, a magnifying glass, just
    after the left arrow, which opens the panel for finding one, the preset's name, which opens a menu of them, a
    star, solid yellow while the preset's a favorite, which stars it or unstars it, and Save as Preset, to save the
    sound as a preset. A dot after the name shows the sound has been
    changed since.

    The menu lists the presets by category, each category a submenu of its factory presets and the user's own,
    together by name, each with its label after it. Saving asks for the preset's name, category
    and label.
*/
/** The fonts the preset bar and search use. */
namespace PresetFonts
{
    /** Small, spaced-out capitals for labelling. */
    juce::Font caption();
    juce::Font body (float height = 13.0f);
}

class PresetBar final : public juce::Component
{
public:
    explicit PresetBar (WavefrontsProcessor&);

    /** Brings the preset's name, and whether it's been edited, up to date with the synth. */
    void refresh();

    /** Called when the magnifying glass is clicked, to open or close the panel for finding a preset. */
    std::function<void()> onSearch;

    /** Shows the magnifying glass lit while the panel's open. */
    void setSearchShown (bool);
    juce::Button& getSearchButton() noexcept   { return searchButton; }

    /** Every preset, factory and the user's own, in the order the menu lists them: by
        category, and in each, by name and then label.
    */
    struct Listed
    {
        juce::String category, name, label;
        juce::File file;   // none for a factory preset
        bool favorite = false;
    };

    static std::vector<Listed> listPresets();

    /** What a preset's kept by among the favorites (see favorites). */
    static juce::String getKey (const Listed&);

    /** The key of the preset loaded, or nothing if the sound isn't a preset's, such as Init. */
    juce::String getLoadedKey() const;

    /** Stars or unstars the preset loaded, as clicking the star does. */
    void toggleFavorite();

    juce::Button& getStarButton() noexcept   { return starButton; }

    /** Whether a preset listed is the one loaded. */
    bool isLoaded (const Listed&) const;

    /** Loads a preset listed, as choosing it from the menu does. */
    void loadListed (const Listed&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    /** A button with a chevron pointing back or forward, for stepping through the presets. */
    class StepButton final : public juce::Button
    {
    public:
        explicit StepButton (int direction);
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        const int direction;
    };

    /** A button with a magnifying glass, which opens the panel for finding a preset. */
    class SearchButton final : public juce::Button
    {
    public:
        SearchButton();
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };

public:
    /** A five-pointed star, solid yellow when it's on, and an outline when it's off. */
    static juce::Path makeStar (juce::Point<float> centre, float outerRadius);
    static const juce::Colour starColour;

private:
    /** The star that favorites the preset loaded: solid yellow while it's a favorite. */
    class StarButton final : public juce::Button
    {
    public:
        StarButton();
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };

    void showFavorite();

    void showMenu();
    void step (int direction);
    void load (const juce::File&);
    void loadFactory (const juce::String& name);

    void open();
    /** Asks for the preset's name and category, and saves it among the user's own, asking first before saving over
        another preset.
    */
    void save();
    void saveAs (const juce::String& name, const juce::String& category, const juce::String& label);

    WavefrontsProcessor& synthProcessor;
    StepButton previous { -1 }, next { 1 };
    SearchButton searchButton;
    StarButton starButton;
    juce::String shownKey;
    int shownFavoritesVersion = -1;
    juce::TextButton saveButton { "Save as Preset" };
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    juce::Rectangle<int> nameArea;
    juce::String shownName;
    bool shownEdited = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBar)
};
