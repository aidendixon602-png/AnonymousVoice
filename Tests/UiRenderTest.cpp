// Headless UI render test: paints MainComponent into an offscreen image,
// writes a PNG, and checks the result is non-trivial.
#include <JuceHeader.h>
#include "MainComponent.h"

#include <cstdio>
#include <set>

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::File outFile = argc > 1
        ? juce::File(juce::String(argv[1]))
        : juce::File::getCurrentWorkingDirectory().getChildFile("ui-render.png");

    MainComponent component;
    component.setSize(1600, 900);

    juce::Image image(juce::Image::ARGB, 1600, 900, true);
    {
        juce::Graphics g(image);
        component.paintEntireComponent(g, true);
    }

    outFile.deleteFile();
    juce::FileOutputStream stream(outFile);
    if (! stream.openedOk())
    {
        std::printf("FAIL: cannot open %s for writing\n", outFile.getFullPathName().toRawUTF8());
        return 1;
    }
    juce::PNGImageFormat png;
    if (! png.writeImageToStream(image, stream))
    {
        std::printf("FAIL: PNG encode failed\n");
        return 1;
    }
    stream.flush();

    if (! outFile.existsAsFile() || outFile.getSize() <= 0)
    {
        std::printf("FAIL: PNG not written\n");
        return 1;
    }

    // Count distinct colours (sample every pixel; 1600x900 is fine).
    std::set<juce::uint32> colours;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            colours.insert(image.getPixelAt(x, y).getARGB());

    std::printf("PNG: %s (%lld bytes), %zu distinct colours\n",
                outFile.getFullPathName().toRawUTF8(),
                static_cast<long long>(outFile.getSize()),
                colours.size());

    if (colours.size() < 2)
    {
        std::printf("FAIL: render is a flat image (%zu colours)\n", colours.size());
        return 1;
    }

    std::printf("UI render test passed.\n");
    return 0;
}
