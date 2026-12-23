// Checks of the plugin around the engine: parameters, presets, state and samples.
// Included by HazeTests.cpp.

float parameterValue (VoxWaveHazeProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

void setParameterValue (VoxWaveHazeProcessor& p, const char* id, float value)
{
    auto* parameter = p.apvts.getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

struct FakePlayHead final : juce::AudioPlayHead
{
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setBpm (beatBpm);
        return info;
    }
};

Stereo runProcessor (VoxWaveHazeProcessor& p, const Stereo& input, int blockSize)
{
    auto out = input;
    juce::MidiBuffer midi;
    for (int i = 0; i < out.size(); i += blockSize)
    {
        float* channels[] { out.left.data() + i, out.right.data() + i };
        juce::AudioBuffer<float> buffer (channels, 2, std::min (blockSize, out.size() - i));
        p.processBlock (buffer, midi);
    }
    return out;
}

void testPlugin()
{
    // Presets
    {
        VoxWaveHazeProcessor p;
        check (p.presets.getCurrentName() == "Clean Start" && p.getLatencySamples() == 0, "12. opens with Clean Start, no latency", p.getLatencySamples());

        setParameterValue (p, "solo", 1.0f);
        int wrong = 0;
        for (int i = 0; i < (int) FactoryPresets::all.size(); ++i)
        {
            p.presets.loadFactory (i);
            for (size_t v = 0; v < FactoryPreset::ids.size(); ++v)
                wrong += std::abs (parameterValue (p, FactoryPreset::ids[v]) - FactoryPresets::all[(size_t) i].values[v]) > 0.051f ? 1 : 0;
        }
        check (wrong == 0, "    factory presets reach every parameter exactly (wrong values)", wrong);
        check (parameterValue (p, "solo") > 0.5f, "    loading presets leaves SOLO alone", parameterValue (p, "solo"));

        const auto file = juce::File::createTempFile (PresetManager::fileExtension);
        setParameterValue (p, "fill", 71.0f);
        const auto saved = p.presets.save (file);
        const auto text = file.loadFileAsString();
        p.presets.loadFactory (0);
        const auto loaded = p.presets.load (file);
        check (saved && loaded && std::abs (parameterValue (p, "fill") - 71.0f) < 0.1f, "    user preset round trip (FILL)", parameterValue (p, "fill"));
        check (! text.contains ("\"solo\""), "    SOLO is not written to presets", 0.0);

        file.replaceWithText ("<Something/>");
        check (! p.presets.load (file), "    foreign files are refused", 0.0);
        file.deleteFile();
    }

    // Session state
    {
        VoxWaveHazeProcessor a, b;
        a.presets.loadFactory (31);
        juce::MemoryBlock state;
        a.getStateInformation (state);
        b.setStateInformation (state.getData(), (int) state.getSize());
        check (a.getSeed() == b.getSeed() && b.presets.getCurrentName() == "Endless Haze", "    session restores preset name and seed", b.getSeed());

        a.prepareToPlay (sr, 512);
        b.prepareToPlay (sr, 512);
        const auto input = beat (sr, 3.0);
        check (identical (runProcessor (a, input, 512), runProcessor (b, input, 512)), "    restored session sounds identical", 1.0);
        check (a.getTailLengthSeconds() > SpaceProcessor::getDecaySeconds (FactoryPresets::all[31].toParameters(), 120.0),
               "    reported tail covers delay and reverb (s)", a.getTailLengthSeconds());
        b.setStateInformation ("garbage", 7);
        check (b.presets.getCurrentName() == "Endless Haze", "    broken state is ignored", 0.0);
    }

    // Samples
    {
        VoxWaveHazeProcessor p;
        setParameterValue (p, "material", (float) HazeParameters::user);
        setParameterValue (p, "blend", 100.0f);
        p.sampleLoader.restore ("../../does not exist.wav");
        p.sampleLoader.waitUntilIdle (10000);
        p.prepareToPlay (sr, 512);
        const auto input = beat (sr, 3.0);
        const auto out = runProcessor (p, input, 512);
        check (p.sampleLoader.getStatus() == SampleLoader::Status::missing, "    missing sample is reported", (double) p.sampleLoader.getStatus());
        float difference = 0.0f;
        for (size_t i = 0; i < out.left.size(); ++i)
            difference = std::max (difference, std::abs (out.left[i] - input.left[i]));
        check (identical (out, input), "    missing sample: silent, no crash (max difference)", difference);

        // Decoding: 70 s of noise in a temporary file come back as 60 s at the engine's level
        const auto file = juce::File::createTempFile (".wav");
        {
            std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
            const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (22050.0)
                                                                                    .withNumChannels (1).withBitsPerSample (16));
            juce::AudioBuffer<float> noise (1, 22050 * 70);
            haze::Random random;
            for (int i = 0; i < noise.getNumSamples(); ++i)
                noise.setSample (0, i, 0.02f * random.bipolar());
            if (writer != nullptr)
                writer->writeFromAudioSampleBuffer (noise, 0, noise.getNumSamples());
        }
        const auto sample = SampleLoader::decode (file);
        check (sample != nullptr && sample->audio.getNumSamples() == 22050 * 60, "    samples are limited to 60 s (samples)",
               sample != nullptr ? sample->audio.getNumSamples() : 0);
        if (sample != nullptr)
        {
            Stereo s (sample->audio.getNumSamples());
            std::copy_n (sample->audio.getReadPointer (0), s.size(), s.left.begin());
            std::copy_n (sample->audio.getReadPointer (1), s.size(), s.right.begin());
            const auto level = loudness (s, 22050.0);
            check (std::abs (level + 20.0f) < 0.5f, "    samples are levelled (dBFS, K-weighted)", level);
        }
        file.replaceWithText ("not audio");
        check (SampleLoader::decode (file) == nullptr, "    unreadable files are refused", 0.0);
        file.deleteFile();
    }

    // Host behaviour
    {
        VoxWaveHazeProcessor p;
        FakePlayHead head;
        p.setPlayHead (&head);
        p.prepareToPlay (sr, 64);
        const auto input = beat (sr, 3.0);
        const auto first = runProcessor (p, input, 4096); // far larger than announced
        head.playing = false;
        runProcessor (p, Stereo (4096), 512);
        head.playing = true;
        const auto second = runProcessor (p, input, 333);
        double difference = 0.0;
        for (auto i = (size_t) (sr * 0.1); i < first.left.size(); ++i)
            difference = std::max (difference, (double) std::abs (first.left[i] - second.left[i]));
        check (difference < 1.0e-6 && ! identical (first, input), "    exporting twice gives the same result (max difference)", difference);

        for (const auto rate : { 44100.0, 88200.0, 192000.0 })
        {
            p.prepareToPlay (rate, 512);
            const auto out = runProcessor (p, beat (rate, 1.5), 512);
            auto sum = 0.0;
            for (const auto x : out.left)
                sum += std::abs (x);
            check (std::isfinite (sum) && peak (out) < 1.0f, "    runs at " + juce::String (rate) + " Hz (peak)", peak (out));
        }
        p.setPlayHead (nullptr);
    }
}
