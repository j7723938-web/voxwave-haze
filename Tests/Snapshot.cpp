// Renders the editor in both themes and with every tab open to PNG files.
// Usage: VoxWaveHazeSnapshot <output directory>
//
// screenshot.png and screenshot-light.png are the ones shown in the README.

#include "../Source/PluginEditor.h"
#include "TestSignals.h"

#include <cstdio>

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto directory = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : ".");
    directory.createDirectory();

    juce::SharedResourcePointer<UserSettings> settings;
    const auto wasLight = settings->file.getBoolValue ("lightMode", false);
    const char* tabNames[] { "echo", "material", "space", "gaps" };

    // Something to see in the display: the last seconds of the built-in test beat
    const auto beat = testsignals::beat (48000.0, 9.6);

    for (const auto light : { false, true })
    {
        settings->file.setValue ("lightMode", light);

        VoxWaveHazeProcessor processor;
        processor.presets.loadFactory (light ? 11 : 10); // Dusty Record, Night Drive
        processor.prepareToPlay (48000.0, 512);

        HazeView view (processor);
        view.setBounds (0, 0, HazeView::designWidth, HazeView::designHeight);

        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        for (int start = 0; start + 512 <= beat.size(); start += 512)
        {
            buffer.copyFrom (0, 0, beat.left.data() + start, 512);
            buffer.copyFrom (1, 0, beat.right.data() + start, 512);
            processor.processBlock (buffer, midi);
            view.refresh();
        }

        const auto write = [&] (juce::Component& component, const juce::String& name)
        {
            const auto image = component.createComponentSnapshot (component.getLocalBounds(), true, 2.0f);
            const auto file = directory.getChildFile (name + (light ? "-light.png" : ".png"));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (image, out);
            std::printf ("%s\n", file.getFullPathName().toRawUTF8());
        };

        for (int tab = 0; tab < HazeView::numTabs; ++tab)
        {
            view.showTab (tab);
            write (view, juce::String ("tab-") + tabNames[tab]);
            if (tab == HazeView::tabMaterial)
                write (view, "screenshot");
        }

        // A session whose sample has gone, together with the longest texts
        processor.presets.loadFactory (20); // Backwards Memory
        processor.sampleLoader.restore ("This file does not exist.wav");
        processor.sampleLoader.waitUntilIdle (5000);
        processor.apvts.getParameter ("material")->setValueNotifyingHost (1.0f);
        processor.apvts.getParameter ("solo")->setValueNotifyingHost (1.0f);
        processor.apvts.getParameter ("tone")->setValueNotifyingHost (0.0f);
        processor.apvts.getParameter ("fill")->setValueNotifyingHost (1.0f);
        HazeView missing (processor); // a new view shows all knobs at their final position
        missing.setBounds (view.getBounds());
        missing.showTab (HazeView::tabMaterial);
        missing.refresh();
        write (missing, "sample-missing");
    }

    settings->file.setValue ("lightMode", wasLight);
    settings->file.saveIfNeeded();
    return 0;
}
