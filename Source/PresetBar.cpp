#include "PresetBar.h"

#include "Favorites.h"

juce::Font PresetFonts::caption()
{
    return juce::Font (juce::FontOptions (11.0f, juce::Font::bold)).withExtraKerningFactor (0.14f);
}

juce::Font PresetFonts::body (float height)
{
    return juce::FontOptions (height);
}

#include "Controls.h"

PresetBar::StepButton::StepButton (int stepDirection)
    : Button (stepDirection < 0 ? "Previous preset" : "Next preset"),
      direction (stepDirection)
{
}

void PresetBar::StepButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    getLookAndFeel().drawButtonBackground (g, *this, Look::panel, highlighted, down);

    const auto centre = getLocalBounds().toFloat().getCentre();
    const auto size = 4.5f;
    const auto pointing = (float) direction;
    const auto tipX = centre.x + pointing * size / 2.0f;

    juce::Path chevron;
    chevron.startNewSubPath (tipX - pointing * size, centre.y - size);
    chevron.lineTo (tipX, centre.y);
    chevron.lineTo (tipX - pointing * size, centre.y + size);

    g.setColour (Look::text);
    g.strokePath (chevron, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

PresetBar::SearchButton::SearchButton()
    : Button ("Find a preset")
{
    setClickingTogglesState (false);
}

void PresetBar::SearchButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto lit = getToggleState();
    getLookAndFeel().drawButtonBackground (g, *this, lit ? Look::accent.withAlpha (0.25f) : Look::panel, highlighted, down);

    // A lens, and its handle down to the right.
    const auto centre = getLocalBounds().toFloat().getCentre();
    const auto radius = 5.0f;
    const auto lens = centre.translated (-1.5f, -1.5f);
    const auto handle = juce::Point<float> (0.7071f, 0.7071f);

    g.setColour (lit ? Look::accent.brighter (0.4f) : Look::text);
    g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (lens), 1.8f);
    g.drawLine ({ lens + handle * radius, lens + handle * (radius + 5.0f) }, 2.2f);
}

const juce::Colour PresetBar::starColour { 0xfff5c518 };

juce::Path PresetBar::makeStar (juce::Point<float> centre, float outerRadius)
{
    juce::Path star;
    star.addStar (centre, 5, outerRadius * 0.45f, outerRadius, 0.0f);
    return star;
}

PresetBar::StarButton::StarButton()
    : Button ("Favorite")
{
    setClickingTogglesState (false);
}

void PresetBar::StarButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    getLookAndFeel().drawButtonBackground (g, *this, Look::panel, highlighted && isEnabled(), down);

    const auto star = makeStar (getLocalBounds().toFloat().getCentre().translated (0.0f, 0.5f), 8.5f);

    if (getToggleState())
    {
        g.setColour (starColour);
        g.fillPath (star);
    }
    else
    {
        g.setColour ((isEnabled() ? (highlighted ? starColour : Look::text) : Look::dimText).withAlpha (isEnabled() ? 1.0f : 0.4f));
        g.strokePath (star, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void PresetBar::setSearchShown (bool shown)
{
    searchButton.setToggleState (shown, juce::dontSendNotification);
}

PresetBar::PresetBar (WavefrontsProcessor& processor)
    : synthProcessor (processor)
{
    previous.setTooltip ("The preset before");
    next.setTooltip ("The next preset");
    saveButton.setTooltip ("Save the sound as a preset");
    searchButton.setTooltip ("Find a preset, by name, category or label");
    starButton.onClick = [this] { toggleFavorite(); };

    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    saveButton.onClick = [this] { save(); };
    searchButton.onClick = [this]
    {
        if (onSearch != nullptr)
            onSearch();
    };

    for (auto* button : std::initializer_list<juce::Button*> { &previous, &next, &searchButton, &starButton, &saveButton })
    {
        button->setMouseClickGrabsKeyboardFocus (false);
        button->setWantsKeyboardFocus (false);
        addAndMakeVisible (button);
    }

    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setMouseClickGrabsKeyboardFocus (false);
    refresh();
}

void PresetBar::refresh()
{
    const auto name = synthProcessor.getPresetName();
    const auto edited = synthProcessor.isPresetEdited();

    if (name != shownName || edited != shownEdited)
    {
        shownName = name;
        shownEdited = edited;
        repaint (nameArea);
    }

    showFavorite();
}

juce::String PresetBar::getKey (const Listed& preset)
{
    if (preset.file == juce::File())
        return "Factory/" + preset.name;

    return preset.file.getParentDirectory().getFileName() + "/" + preset.file.getFileName();
}

juce::String PresetBar::getLoadedKey() const
{
    if (synthProcessor.isFactoryPreset())
        return getKey ({ {}, synthProcessor.getPresetName(), {}, {} });

    if (const auto file = synthProcessor.getPresetFile(); file != juce::File())
        return getKey ({ {}, {}, {}, file });

    return {};
}

void PresetBar::showFavorite()
{
    const auto key = getLoadedKey();
    const auto version = favorites::getVersion();

    if (key == shownKey && version == shownFavoritesVersion)
        return;

    shownKey = key;
    shownFavoritesVersion = version;
    const auto favorite = favorites::isFavorite (key);
    starButton.setEnabled (key.isNotEmpty());
    starButton.setToggleState (favorite, juce::dontSendNotification);
    starButton.setTooltip (key.isEmpty() ? juce::String ("Save the sound as a preset to make it a favorite")
                         : favorite      ? "A favorite: click to unstar it"
                                         : "Star this preset as a favorite, to find it under Favorites when searching");
    starButton.repaint();
}

void PresetBar::toggleFavorite()
{
    const auto key = getLoadedKey();

    if (key.isEmpty())
        return;

    favorites::setFavorite (key, ! favorites::isFavorite (key));
    showFavorite();
}

void PresetBar::resized()
{
    auto area = getLocalBounds();
    saveButton.setBounds (area.removeFromRight (104));
    area.removeFromRight (8);
    previous.setBounds (area.removeFromLeft (30));
    area.removeFromLeft (4);
    searchButton.setBounds (area.removeFromLeft (34));
    next.setBounds (area.removeFromRight (30));
    area.removeFromRight (4);
    starButton.setBounds (area.removeFromRight (34));
    area.reduce (4, 0);
    nameArea = area;
}

void PresetBar::paint (juce::Graphics& g)
{
    const auto bounds = nameArea.toFloat().reduced (0.5f);
    g.setColour (isMouseOver() && nameArea.contains (getMouseXYRelative()) ? Look::panel.brighter (0.12f) : Look::panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (Look::outline);
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

    auto area = nameArea.reduced (10, 0);
    g.setFont (PresetFonts::caption());
    g.setColour (Look::dimText);

    // The caption, where there's room for it beside the name.
    if (area.getWidth() > 230)
        g.drawText ("PRESET", area.removeFromLeft (52), juce::Justification::centredLeft);

    // A small downward triangle says the name opens a menu.
    const auto arrowArea = area.removeFromRight (12).toFloat();
    juce::Path arrow;
    arrow.addTriangle (arrowArea.getCentreX() - 4.0f, arrowArea.getCentreY() - 2.0f,
                       arrowArea.getCentreX() + 4.0f, arrowArea.getCentreY() - 2.0f,
                       arrowArea.getCentreX(), arrowArea.getCentreY() + 3.0f);
    g.fillPath (arrow);
    area.removeFromRight (6);

    const auto font = juce::Font (juce::FontOptions (14.0f, juce::Font::bold));
    g.setFont (font);
    g.setColour (Look::text);

    // An edited preset has a dot after its name.
    const auto dotSpace = shownEdited ? 14 : 0;
    const auto nameWidth = juce::jmin (area.getWidth() - dotSpace,
                                       juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, shownName)) + 2);
    const auto textArea = area.removeFromLeft (nameWidth);
    g.drawText (shownName, textArea, juce::Justification::centredLeft, true);

    if (shownEdited)
    {
        g.setColour (Look::accent);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ (float) textArea.getRight() + 8.0f,
                                                                         (float) textArea.getCentreY() }));
    }
}

void PresetBar::mouseDown (const juce::MouseEvent& e)
{
    if (nameArea.contains (e.getPosition()))
        showMenu();
}

void PresetBar::mouseMove (const juce::MouseEvent&)
{
    repaint (nameArea);
}

void PresetBar::mouseExit (const juce::MouseEvent&)
{
    repaint (nameArea);
}

std::vector<PresetBar::Listed> PresetBar::listPresets()
{
    std::vector<Listed> all;

    for (const auto& name : WavefrontsProcessor::getFactoryPresetNames())
        all.push_back ({ WavefrontsProcessor::getFactoryPresetCategory (name), name, WavefrontsProcessor::factoryLabel, {} });

    for (const auto& file : WavefrontsProcessor::findPresets())
        all.push_back ({ WavefrontsProcessor::getPresetCategory (file), file.getFileNameWithoutExtension(),
                         WavefrontsProcessor::getPresetLabel (file), file });

    for (auto& preset : all)
        preset.favorite = favorites::isFavorite (getKey (preset));

    // Category by category, and in each, by name, numbers counted as numbers, then by label.
    const auto categories = WavefrontsProcessor::getPresetCategories();

    std::stable_sort (all.begin(), all.end(), [&categories] (const Listed& a, const Listed& b)
    {
        if (a.category != b.category)
            return categories.indexOf (a.category) < categories.indexOf (b.category);

        if (const auto byName = a.name.compareNatural (b.name); byName != 0)
            return byName < 0;

        return a.label.compareNatural (b.label) < 0;
    });

    return all;
}

bool PresetBar::isLoaded (const Listed& preset) const
{
    if (preset.file == juce::File())
        return synthProcessor.isFactoryPreset() && preset.name == synthProcessor.getPresetName();

    return preset.file == synthProcessor.getPresetFile();
}

void PresetBar::loadListed (const Listed& preset)
{
    if (preset.file == juce::File())
        loadFactory (preset.name);
    else
        load (preset.file);
}

void PresetBar::showMenu()
{
    const auto current = synthProcessor.getPresetFile();
    juce::PopupMenu menu;

    menu.addItem ("Init", true, current == juce::File() && shownName == WavefrontsProcessor::initPresetName, [this]
    {
        synthProcessor.loadInitPreset();
        refresh();
    });

    menu.addSeparator();

    // Each category's presets, factory and the user's own together, each labelled, the category of the
    // one loaded ticked.
    const auto listed = listPresets();

    for (const auto& category : WavefrontsProcessor::getPresetCategories())
    {
        juce::PopupMenu presets;
        auto holdsCurrent = false;

        for (const auto& preset : listed)
        {
            if (preset.category != category)
                continue;

            const auto ticked = isLoaded (preset);
            holdsCurrent = holdsCurrent || ticked;
            presets.addItem (preset.name + " (" + preset.label + ")", true, ticked, [this, preset] { loadListed (preset); });
        }

        if (presets.getNumItems() == 0)
            presets.addItem ("No presets yet", false, false, nullptr);

        menu.addSubMenu (category, presets, true, nullptr, holdsCurrent);
    }

    menu.addSeparator();
    menu.addItem ("Open a preset file...", [this] { open(); });
    menu.addItem ("Show the presets folder", []
    {
        const auto folder = WavefrontsProcessor::getPresetFolder();
        folder.createDirectory();
        folder.startAsProcess();
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                                                  .withTargetScreenArea (localAreaToGlobal (nameArea))
                                                  .withMinimumWidth (nameArea.getWidth()));
}

void PresetBar::step (int direction)
{
    // Stepping goes through the presets as the menu lists them, category by category, and round again.
    const auto listed = listPresets();
    const auto count = (int) listed.size();

    if (count == 0)
        return;

    auto index = -1;

    for (int i = 0; i < count; ++i)
        if (isLoaded (listed[(size_t) i]))
            index = i;

    // From Init, or a preset that isn't among them, stepping starts at one end of the list.
    const auto nextIndex = index < 0 ? (direction > 0 ? 0 : count - 1)
                                     : (index + direction + count) % count;
    loadListed (listed[(size_t) nextIndex]);
}

void PresetBar::load (const juce::File& file)
{
    if (! synthProcessor.loadPreset (file))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't load the preset",
                                                file.getFullPathName() + " isn't an Wavefronts preset.");

    refresh();
}

void PresetBar::loadFactory (const juce::String& name)
{
    synthProcessor.loadFactoryPreset (name);
    refresh();
}

void PresetBar::open()
{
    chooser = std::make_unique<juce::FileChooser> ("Open a preset", WavefrontsProcessor::getPresetFolder(),
                                                   juce::String ("*") + WavefrontsProcessor::presetExtension);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& finished)
                          {
                              if (const auto file = finished.getResult(); file != juce::File())
                                  load (file);
                          });
}

void PresetBar::save()
{
    // Saving suggests the current preset's name, category and label, so saving again over it is quick. Init isn't saved
    // over, and a factory preset is saved as a copy among the user's own, under its name and in its category.
    const auto name = shownName == WavefrontsProcessor::initPresetName ? juce::String ("New preset") : shownName;
    const auto categories = WavefrontsProcessor::getPresetCategories();

    saveWindow = std::make_unique<juce::AlertWindow> ("Save the sound as a preset", "", juce::MessageBoxIconType::NoIcon);
    saveWindow->addTextEditor ("name", name, "Name");
    saveWindow->addComboBox ("category", categories, "Category");
    saveWindow->getComboBoxComponent ("category")->setSelectedItemIndex (juce::jmax (0, categories.indexOf (synthProcessor.getPresetCategory())),
                                                                         juce::dontSendNotification);
    const auto presetFile = synthProcessor.getPresetFile();
    saveWindow->addTextEditor ("label", presetFile.existsAsFile() ? WavefrontsProcessor::getPresetLabel (presetFile)
                                                                  : juce::String (WavefrontsProcessor::customLabel), "Label");
    saveWindow->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    if (auto* editor = saveWindow->getTextEditor ("name"))
    {
        editor->selectAll();
        editor->grabKeyboardFocus();
    }

    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
    {
        const auto chosenName = juce::File::createLegalFileName (saveWindow->getTextEditorContents ("name").trim());
        const auto chosenCategory = saveWindow->getComboBoxComponent ("category")->getText();
        const auto chosenLabel = saveWindow->getTextEditorContents ("label").trim();
        saveWindow.reset();

        if (result == 1 && chosenName.isNotEmpty())
            saveAs (chosenName, chosenCategory, chosenLabel);
    }));
}

void PresetBar::saveAs (const juce::String& name, const juce::String& category, const juce::String& label)
{
    const auto folder = WavefrontsProcessor::getPresetFolder();
    folder.createDirectory();
    const auto file = folder.getChildFile (name + WavefrontsProcessor::presetExtension);

    const auto write = [this, file, category, label]
    {
        if (! synthProcessor.savePreset (file, category, label))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't save the preset",
                                                    "Wavefronts couldn't write " + file.getFullPathName() + ".");

        refresh();
    };

    // Saving over the preset loaded is what Save is for; saving over another one asks first.
    if (! file.existsAsFile() || file == synthProcessor.getPresetFile())
    {
        write();
        return;
    }

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace \"" + name + "\"?",
                                        "You already have a preset called \"" + name + "\". Saving replaces it.",
                                        "Replace", "Cancel", nullptr,
                                        juce::ModalCallbackFunction::create ([write] (int result)
                                        {
                                            if (result == 1)
                                                write();
                                        }));
}
