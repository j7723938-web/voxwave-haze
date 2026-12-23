#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const juce::Identifier seedProperty { "seed" };
}

VoxWaveHazeProcessor::VoxWaveHazeProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VoxWaveHaze", createLayout()),
      sampleLoader (engine.getMaterial().getSampleSlot()),
      presets (apvts, sampleLoader),
      spaceOn (*apvts.getRawParameterValue (ParamID::spaceOn)),
      solo    (*apvts.getRawParameterValue (ParamID::solo))
{
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = apvts.getRawParameterValue (FactoryPreset::ids[i]);

    storeSeed ((std::uint32_t) juce::Random::getSystemRandom().nextInt());
    presets.loadFactory (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout VoxWaveHazeProcessor::createLayout()
{
    using namespace juce;
    using Attributes = AudioParameterFloatAttributes;

    const auto id = [] (const char* name) { return ParameterID { name, 1 }; };

    const auto percent = Attributes().withLabel ("%").withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + " %"; });
    const auto signedNumber = Attributes().withStringFromValueFunction (
        [] (float v, int) { const auto n = roundToInt (v); return (n > 0 ? "+" : "") + String (n); });
    const auto milliseconds = Attributes().withLabel ("ms").withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + " ms"; });
    const auto hertz = Attributes().withLabel ("Hz").withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + " Hz"; });

    const auto linear = [] (float low, float high) { return NormalisableRange<float> (low, high, 0.1f); };
    const auto skewed = [] (float low, float high, float centre)
    {
        NormalisableRange<float> range (low, high, 1.0f);
        range.setSkewForCentre (centre);
        return range;
    };

    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto addFloat = [&] (const char* name, const char* title, NormalisableRange<float> range, float value, const Attributes& attributes)
    {
        layout.add (std::make_unique<AudioParameterFloat> (id (name), title, range, value, attributes));
    };
    const auto addChoice = [&] (const char* name, const char* title, StringArray choices, int value)
    {
        layout.add (std::make_unique<AudioParameterChoice> (id (name), title, choices, value));
    };

    addFloat (ParamID::fill,  "Fill",  linear (0.0f, 100.0f), 35.0f, percent);
    addFloat (ParamID::blend, "Blend", linear (0.0f, 100.0f), 50.0f, percent);
    addFloat (ParamID::duck,  "Duck",  linear (0.0f, 100.0f), 60.0f, percent);
    addFloat (ParamID::tone,  "Tone",  linear (-100.0f, 100.0f), 0.0f, signedNumber);
    addFloat (ParamID::space, "Space", linear (0.0f, 100.0f), 25.0f, percent);
    layout.add (std::make_unique<AudioParameterBool> (id (ParamID::spaceOn), "Space On", true));
    addFloat (ParamID::width, "Width", linear (0.0f, 150.0f), 110.0f, percent);
    layout.add (std::make_unique<AudioParameterBool> (id (ParamID::solo), "Solo", false));

    addFloat  (ParamID::echoSize,    "Echo Size",    skewed (20.0f, 500.0f, 140.0f), 140.0f, milliseconds);
    addFloat  (ParamID::echoScatter, "Echo Scatter", linear (0.0f, 100.0f), 50.0f, percent);
    addChoice (ParamID::echoMemory,  "Echo Memory",  { "1 Beat", "2 Beats", "1 Bar", "2 Bars" }, 1);
    addChoice (ParamID::echoPitch,   "Echo Pitch",   { "-12", "0", "+12", "Mix" }, 1);

    addChoice (ParamID::material, "Material", { "Vinyl", "Tape", "Rain", "Wind", "Fire", "Room", "Static", "Cloth", "Shaker", "Metal", "User" }, 0);
    addFloat  (ParamID::density,  "Density", linear (0.0f, 100.0f), 50.0f, percent);
    addFloat  (ParamID::move,     "Move",    linear (0.0f, 100.0f), 40.0f, percent);
    addFloat  (ParamID::age,      "Age",     linear (0.0f, 100.0f), 30.0f, percent);

    addFloat  (ParamID::spaceMix,  "Space Mix",  linear (0.0f, 100.0f), 60.0f, percent);
    addFloat  (ParamID::spaceSize, "Space Size", linear (0.0f, 100.0f), 45.0f, percent);
    addChoice (ParamID::delayTime, "Delay Time", { "1/16", "1/8", "1/8D", "1/4", "1/4D" }, 2);
    addFloat  (ParamID::feedback,  "Feedback",   linear (0.0f, 85.0f), 35.0f, percent);

    addFloat  (ParamID::sense,   "Sense",   linear (0.0f, 100.0f), 50.0f, percent);
    addFloat  (ParamID::release, "Release", skewed (50.0f, 800.0f, 220.0f), 220.0f, milliseconds);
    addFloat  (ParamID::lowCut,  "Low Cut", skewed (80.0f, 800.0f, 250.0f), 220.0f, hertz);
    addChoice (ParamID::hold,    "Hold",    { "1 Bar", "2 Bars", "4 Bars", "Endless" }, 1);

    return layout;
}

//==============================================================================
void VoxWaveHazeProcessor::prepareToPlay (double sampleRate, int)
{
    // The engine works in its own short chunks, so any later block size is fine
    engine.setSeed (seed.load());
    engine.prepare (sampleRate);
}

void VoxWaveHazeProcessor::reset()
{
    engine.setSeed (seed.load());
    engine.reset();
}

bool VoxWaveHazeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

HazeParameters VoxWaveHazeProcessor::readParameters() const noexcept
{
    // Same order and units as the factory presets
    FactoryPreset current { nullptr, nullptr, {} };
    for (size_t i = 0; i < values.size(); ++i)
        current.values[i] = values[i]->load (std::memory_order_relaxed);

    auto p = current.toParameters();
    p.solo = solo.load (std::memory_order_relaxed) > 0.5f;
    if (spaceOn.load (std::memory_order_relaxed) < 0.5f)
        p.space = 0.0f;
    return p;
}

void VoxWaveHazeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() == 0)
        return;

    HazeTransport transport;
    if (auto* head = getPlayHead())
    {
        if (const auto position = head->getPosition())
        {
            transport.known = true;
            transport.playing = position->getIsPlaying();
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
                transport.bpm = *bpm;
        }
    }
    lastBpm.store (transport.bpm, std::memory_order_relaxed);

    const auto stereo = getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1;
    engine.setSeed (seed.load (std::memory_order_relaxed));
    engine.process (buffer.getWritePointer (0), stereo ? buffer.getWritePointer (1) : nullptr, numSamples, readParameters(), transport);

    for (int ch = stereo ? 2 : 1; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
}

double VoxWaveHazeProcessor::getTailLengthSeconds() const
{
    // The texture goes on for HOLD, fades out, and SPACE rings on underneath.
    // ENDLESS counts as four bars, because hosts would otherwise render forever.
    const auto p = readParameters();
    const auto bpm = juce::jlimit (20.0, 999.0, lastBpm.load (std::memory_order_relaxed));
    return HazeParameters::holdBeats (p.hold) * 60.0 / bpm + HazeEngine::fadeOutSeconds + SpaceProcessor::getDecaySeconds (p, bpm);
}

juce::AudioProcessorEditor* VoxWaveHazeProcessor::createEditor()
{
    return new VoxWaveHazeEditor (*this);
}

//==============================================================================
void VoxWaveHazeProcessor::storeSeed (std::uint32_t newSeed)
{
    seed.store (newSeed);
    apvts.state.setProperty (seedProperty, juce::String::toHexString ((int) newSeed), nullptr);
}

void VoxWaveHazeProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto state = apvts.copyState();
    state.setProperty (SampleLoader::stateProperty, sampleLoader.getFileName(), nullptr);

    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destination);
}

void VoxWaveHazeProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto oldSeed = seed.load();
            apvts.replaceState (juce::ValueTree::fromXml (*xml));

            const auto stored = apvts.state.getProperty (seedProperty).toString();
            storeSeed (stored.isNotEmpty() ? (std::uint32_t) stored.getHexValue32() : oldSeed);

            sampleLoader.restore (apvts.state.getProperty (SampleLoader::stateProperty).toString());
            presets.stateRestored();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxWaveHazeProcessor();
}
