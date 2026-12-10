// Wavefronts's standalone app, which only the standalone build includes. It's JUCE's own standalone app, except that it
// plays from every MIDI input that's plugged in, as soon as it's plugged in, without choosing it in the settings first.
// The VST3 takes its MIDI from its host.

#include <juce_audio_plugin_client/detail/juce_CheckSettingMacros.h>
#include <juce_audio_plugin_client/detail/juce_IncludeSystemHeaders.h>
#include <juce_audio_plugin_client/detail/juce_IncludeModuleHeaders.h>
#include <juce_audio_plugin_client/detail/juce_PluginUtilities.h>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace
{
    class StandaloneApp final : public juce::JUCEApplication
    {
    public:
        StandaloneApp()
        {
            juce::PropertiesFile::Options options;
            options.applicationName = juce::CharPointer_UTF8 (JucePlugin_Name);
            options.filenameSuffix = ".settings";
            options.osxLibrarySubFolder = "Application Support";
            appProperties.setStorageParameters (options);
        }

        const juce::String getApplicationName() override              { return juce::CharPointer_UTF8 (JucePlugin_Name); }
        const juce::String getApplicationVersion() override           { return JucePlugin_VersionString; }
        bool moreThanOneInstanceAllowed() override                    { return true; }
        void anotherInstanceStarted (const juce::String&) override    {}

        void initialise (const juce::String&) override
        {
            constexpr auto autoOpenMidiDevices = true;
            auto holder = std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(), false, juce::String(),
                                                                          nullptr, juce::Array<juce::StandalonePluginHolder::PluginInOuts>(),
                                                                          autoOpenMidiDevices);

            if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
            {
                pluginHolder = std::move (holder);
                return;
            }

            mainWindow = std::make_unique<juce::StandaloneFilterWindow> (getApplicationName(), juce::Colour (0xff0d1117), std::move (holder));

            // It starts out filling the screen it opens on, but for the menu bar and the Dock (as far as the window
            // can grow: see the editor's resize limits).
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                mainWindow->setBounds (display->userBounds.toNearestInt());

            mainWindow->setVisible (true);
        }

        void shutdown() override
        {
            pluginHolder = nullptr;
            mainWindow = nullptr;
            appProperties.saveIfNeeded();
        }

        void systemRequestedQuit() override
        {
            if (pluginHolder != nullptr)
                pluginHolder->savePluginState();

            if (mainWindow != nullptr)
                mainWindow->pluginHolder->savePluginState();

            if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
            {
                juce::Timer::callAfterDelay (100, []
                {
                    if (auto* app = juce::JUCEApplicationBase::getInstance())
                        app->systemRequestedQuit();
                });
            }
            else
            {
                quit();
            }
        }

    private:
        juce::ApplicationProperties appProperties;
        std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
        std::unique_ptr<juce::StandaloneFilterWindow> mainWindow;
    };
}

juce::JUCEApplicationBase* juce_CreateApplication();

juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new StandaloneApp();
}
