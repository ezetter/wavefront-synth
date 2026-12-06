#include "Favorites.h"

namespace favorites
{
    namespace
    {
        struct Store
        {
            juce::File file;
            juce::StringArray keys;
            juce::Time readAt;
            bool read = false;
            int version = 0;
        };

        Store& getStore()
        {
            static Store store;
            return store;
        }

        juce::File getUsualFile()
        {
            return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Wavefronts").getChildFile ("Favorites.txt");
        }

        /** Reads the file again if it's changed since it was last read, such as by another copy of Wavefronts. */
        void readIfChanged()
        {
            auto& store = getStore();
            const auto file = getFile();
            const auto modified = file.getLastModificationTime();

            if (store.read && modified == store.readAt)
                return;

            juce::StringArray keys;

            if (file.existsAsFile())
                keys.addLines (file.loadFileAsString());

            keys.trim();
            keys.removeEmptyStrings();
            keys.removeDuplicates (false);

            if (store.read && keys != store.keys)
                ++store.version;

            store.keys = keys;
            store.readAt = modified;
            store.read = true;
        }
    }

    juce::File getFile()
    {
        const auto& store = getStore();
        return store.file != juce::File() ? store.file : getUsualFile();
    }

    void setFile (const juce::File& file)
    {
        auto& store = getStore();
        store.file = file;
        store.read = false;
        ++store.version;
    }

    bool isFavorite (const juce::String& key)
    {
        if (key.isEmpty())
            return false;

        readIfChanged();
        return getStore().keys.contains (key);
    }

    void setFavorite (const juce::String& key, bool favorite)
    {
        if (key.isEmpty())
            return;

        readIfChanged();
        auto& store = getStore();

        if (store.keys.contains (key) == favorite)
            return;

        if (favorite)
            store.keys.add (key);
        else
            store.keys.removeString (key);

        const auto file = getFile();
        file.getParentDirectory().createDirectory();
        file.replaceWithText (store.keys.joinIntoString ("\n") + (store.keys.isEmpty() ? "" : "\n"));
        store.readAt = file.getLastModificationTime();
        ++store.version;
    }

    int getVersion()
    {
        readIfChanged();
        return getStore().version;
    }
}
