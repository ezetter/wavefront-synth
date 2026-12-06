#pragma once

#include <juce_core/juce_core.h>

/** The presets starred as favorites, kept in a file of their own beside the presets, Favorites.txt, a key on each
    line, so every copy of Wavefronts, the app and the plugins, shares them. A preset's key says where it is: a factory
    preset by its name, such as "Factory/Glass Keys", and a preset saved by its file, from
    the folder it's in, such as "Presets/Warm Bass.wavefronts". No preset is a favorite to
    begin with.
*/
namespace favorites
{
    /** The file they're kept in. */
    juce::File getFile();

    /** Keeps them in another file, such as for testing, or back in the usual one, given none. */
    void setFile (const juce::File&);

    bool isFavorite (const juce::String& key);
    void setFavorite (const juce::String& key, bool);

    /** Goes up whenever a preset's starred or unstarred, or the file's changed by another copy of Wavefronts, for
        anything showing them to know when to look again.
    */
    int getVersion();
}
