/** Makes the app's icon, Resources/Icon.png, from the Play screen's wavefronts: a 1024-pixel macOS app icon, the
    picture in a rounded square inset from the edges, as macOS draws its own icons. Run it from the project's folder
    (build/WavefrontsIcon) after changing how the wavefronts look, then build again to take the new icon in. */

#include "../Source/WaveViewport.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;

    constexpr int size = 1024;
    constexpr float inset = 100.0f, corner = 185.0f;   // Apple's icon grid: an 824-pixel square, rounded, centred

    juce::Image image (juce::Image::ARGB, size, size, true);
    {
        juce::Graphics g (image);
        const juce::Rectangle<float> square (inset, inset, size - 2 * inset, size - 2 * inset);

        juce::Path rounded;
        rounded.addRoundedRectangle (square, corner);

        // A soft shadow under it, then the picture clipped to the rounded square, with a fine edge.
        juce::DropShadow ({ juce::Colours::black.withAlpha (0.45f), 28, { 0, 12 } }).drawForPath (g, rounded);
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (rounded);
            WaveViewport::paintIcon (g, square);
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (rounded, juce::PathStrokeType (2.0f));
    }

    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "Resources/Icon.png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk() || ! juce::PNGImageFormat().writeImageToStream (image, out))
    {
        std::cerr << "Couldn't write " << file.getFullPathName() << "\n";
        return 1;
    }

    std::cout << "Wrote " << file.getFullPathName() << "\n";
    return 0;
}
