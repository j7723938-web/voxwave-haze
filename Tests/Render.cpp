// Runs a WAV file (or the built-in test beat) through factory presets and writes the full mix
// and the texture alone as 24-bit WAV files, plus a picture with level curves and spectrograms.
//
//   VoxWaveHazeRender <input.wav | beat> <preset name | all> <output directory> [seed]

#include "../Source/FactoryPresets.h"
#include "TestSignals.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

using namespace testsignals;

namespace
{
    bool writeWav (const juce::File& file, const Stereo& s, double sampleRate)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (stream == nullptr)
            return false;

        const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24);
        const auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
        const float* channels[] { s.left.data(), s.right.data() };
        return writer != nullptr && writer->writeFromFloatArrays (channels, 2, s.size());
    }

    bool readWav (const juce::File& file, Stereo& s, double& sampleRate)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 1 << 28)
            return false;

        juce::AudioBuffer<float> buffer (2, (int) reader->lengthInSamples);
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
        s = Stereo (buffer.getNumSamples());
        std::copy_n (buffer.getReadPointer (0), s.size(), s.left.begin());
        std::copy_n (buffer.getReadPointer (1), s.size(), s.right.begin());
        sampleRate = reader->sampleRate;
        return true;
    }

    /** Top: levels over time (beat grey, texture pink). Below: spectrograms, 100 Hz to 20 kHz, 90 dB range. */
    void drawPicture (const juce::File& file, const juce::String& title, const Stereo& beat, const Stereo& texture, double sampleRate)
    {
        static constexpr int width = 1200, levelHeight = 200, spectrumHeight = 230, order = 11, size = 1 << order;
        juce::Image image (juce::Image::RGB, width, levelHeight + 2 * spectrumHeight, true);
        juce::Graphics g (image);
        g.fillAll (juce::Colour (0xff14111a));

        const auto samplesPerPixel = juce::jmax (1, beat.size() / width);
        const auto levelY = [] (float decibels) { return juce::jmap (juce::jlimit (-80.0f, 0.0f, decibels), -80.0f, 0.0f, (float) levelHeight, 0.0f); };

        for (int x = 0; x < width; ++x)
        {
            const auto a = x * samplesPerPixel / sampleRate, b = (x + 1) * samplesPerPixel / sampleRate;
            g.setColour (juce::Colours::grey);
            g.drawVerticalLine (x, levelY (db (power (beat, sampleRate, a, b))), (float) levelHeight);
            g.setColour (juce::Colour (0xffff2d55));
            g.drawVerticalLine (x, levelY (db (power (texture, sampleRate, a, b))), (float) levelHeight);
        }

        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann);
        std::vector<float> data ((size_t) size * 2);

        int top = levelHeight;
        for (const auto* s : { &beat, &texture })
        {
            const auto range = s == &beat ? 0.0f : 30.0f; // the texture is shown 30 dB hotter
            for (int x = 0; x < width; ++x)
            {
                std::fill (data.begin(), data.end(), 0.0f);
                for (int i = 0; i < size; ++i)
                    if (const auto k = x * samplesPerPixel + i; k < s->size())
                        data[(size_t) i] = 0.5f * (s->left[(size_t) k] + s->right[(size_t) k]);
                window.multiplyWithWindowingTable (data.data(), (size_t) size);
                fft.performFrequencyOnlyForwardTransform (data.data(), true);

                for (int y = 0; y < spectrumHeight; ++y)
                {
                    const auto hz = 100.0 * std::pow (200.0, 1.0 - (double) y / spectrumHeight);
                    const auto bin = juce::jlimit (0, size / 2, (int) (hz * size / sampleRate));
                    const auto level = juce::Decibels::gainToDecibels (data[(size_t) bin] * 4.0f / (float) size, -140.0f) + range;
                    const auto v = juce::jlimit (0.0f, 1.0f, (level + 95.0f) / 80.0f);
                    image.setPixelAt (x, top + y, juce::Colour::fromHSV (0.75f - 0.65f * v, 0.85f, v, 1.0f));
                }
            }
            top += spectrumHeight;
        }

        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText (title + "   |   level, beat spectrum, texture spectrum (+30 dB)", 8, 4, width - 16, 18, juce::Justification::left);

        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const juce::ScopedNoDenormals noDenormals;

    if (argc < 4)
    {
        std::printf ("Usage: VoxWaveHazeRender <input.wav | beat> <preset name | all> <output directory> [seed]\n\nPresets:\n");
        for (const auto& preset : FactoryPresets::all)
            std::printf ("  %-20s %s\n", preset.name, preset.category);
        return 1;
    }

    const auto here = juce::File::getCurrentWorkingDirectory();
    const juce::String source (argv[1]), wanted (argv[2]);
    const auto directory = here.getChildFile (juce::String (argv[3]));

    RenderSettings settings;
    if (argc > 4)
        settings.seed = (std::uint32_t) juce::String (argv[4]).getLargeIntValue();

    Stereo input;
    if (source == "beat")
    {
        input = beat (settings.sampleRate, 16.0);
    }
    else if (! readWav (here.getChildFile (source), input, settings.sampleRate))
    {
        std::printf ("Cannot read %s\n", argv[1]);
        return 1;
    }

    if (! directory.createDirectory())
    {
        std::printf ("Cannot create %s\n", argv[3]);
        return 1;
    }

    const auto beatLoudness = loudness (input, settings.sampleRate);
    int count = 0;

    for (const auto& preset : FactoryPresets::all)
    {
        if (wanted != "all" && ! wanted.equalsIgnoreCase (preset.name))
            continue;

        ++count;
        const auto out = render (input, preset.toParameters(), settings);
        const auto name = juce::File::createLegalFileName (preset.name);

        if (! writeWav (directory.getChildFile (name + " - mix.wav"), out.mix, settings.sampleRate)
            || ! writeWav (directory.getChildFile (name + " - texture.wav"), out.texture, settings.sampleRate))
        {
            std::printf ("Cannot write to %s\n", argv[3]);
            return 1;
        }

        drawPicture (directory.getChildFile (name + ".png"), preset.name, input, out.texture, settings.sampleRate);
        std::printf ("%-20s texture %6.1f dB rel. beat, peak %6.1f dBFS, mix peak %5.1f dBFS\n", preset.name,
                     loudness (out.texture, settings.sampleRate) - beatLoudness,
                     juce::Decibels::gainToDecibels (peak (out.texture)), juce::Decibels::gainToDecibels (peak (out.mix)));
    }

    if (count == 0)
        std::printf ("No preset called \"%s\". Run without arguments for a list.\n", argv[2]);

    return count > 0 ? 0 : 1;
}
