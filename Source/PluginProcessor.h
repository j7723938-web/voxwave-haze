#pragma once

#include "DSP/HazeEngine.h"
#include "PresetManager.h"
#include "SampleLoader.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

namespace ParamID
{
    // Main row
    inline constexpr auto fill        = "fill";         // 0-100 %
    inline constexpr auto blend       = "blend";        // 0-100 %, Echo <-> Material
    inline constexpr auto duck        = "duck";         // 0-100 %
    inline constexpr auto tone        = "tone";         // +-100
    inline constexpr auto space       = "space";        // 0-100 %
    inline constexpr auto spaceOn     = "spaceon";      // bool
    inline constexpr auto width       = "width";        // 0-150 %
    inline constexpr auto solo        = "solo";         // bool, not part of presets

    // ECHO
    inline constexpr auto echoSize    = "echosize";     // 20-500 ms
    inline constexpr auto echoScatter = "echoscatter";  // 0-100 %
    inline constexpr auto echoMemory  = "echomemory";   // 1 beat .. 2 bars
    inline constexpr auto echoPitch   = "echopitch";    // -12, 0, +12, mix

    // MATERIAL
    inline constexpr auto material    = "material";     // see HazeParameters::Material
    inline constexpr auto density     = "density";      // 0-100 %
    inline constexpr auto move        = "move";         // 0-100 %
    inline constexpr auto age         = "age";          // 0-100 %

    // SPACE
    inline constexpr auto spaceMix    = "spacemix";     // 0-100 %, Delay <-> Reverb
    inline constexpr auto spaceSize   = "spacesize";    // 0-100 %
    inline constexpr auto delayTime   = "delaytime";    // 1/16 .. 1/4D
    inline constexpr auto feedback    = "feedback";     // 0-85 %

    // GAPS
    inline constexpr auto sense       = "sense";        // 0-100 %
    inline constexpr auto release     = "release";      // 50-800 ms
    inline constexpr auto lowCut      = "lowcut";       // 80-800 Hz
    inline constexpr auto hold        = "hold";         // 1, 2, 4 bars, endless
}

class VoxWaveHazeProcessor final : public juce::AudioProcessor
{
public:
    VoxWaveHazeProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** For the editor's display; message thread only. */
    int readDisplay (HazeEngine::DisplayPoint* destination, int maxPoints) noexcept { return engine.readDisplay (destination, maxPoints); }

    /** Random seed of this instance, saved with the session. */
    std::uint32_t getSeed() const noexcept { return seed.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    HazeParameters readParameters() const noexcept;
    void storeSeed (std::uint32_t);

    HazeEngine engine;

public:
    SampleLoader sampleLoader;
    PresetManager presets;

private:
    std::array<std::atomic<float>*, FactoryPreset::numValues> values {};
    std::atomic<float>& spaceOn;
    std::atomic<float>& solo;

    std::atomic<std::uint32_t> seed { 1 };
    std::atomic<double> lastBpm { 120.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxWaveHazeProcessor)
};
