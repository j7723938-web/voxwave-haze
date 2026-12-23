#include "PresetManager.h"

#include <cmath>
#include <optional>

namespace
{
    constexpr auto presetTag = "VoxWaveHazePreset";
    constexpr auto sampleAttribute = "sample";
    const juce::Identifier nameProperty { "presetName" };

    bool belongsToPresets (const juce::String& parameterID) { return parameterID != "solo"; }
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s, SampleLoader& loader) : state (s), sampleLoader (loader) {}

template <typename ValueForParameter>
void PresetManager::apply (const juce::String& name, ValueForParameter&& valueFor)
{
    for (auto* p : state.processor.getParameters())
    {
        if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p); parameter != nullptr && belongsToPresets (parameter->paramID))
        {
            const std::optional<float> value = valueFor (parameter->paramID);
            const auto normalised = value.has_value() && std::isfinite (*value) ? parameter->convertTo0to1 (*value)
                                                                                : parameter->getDefaultValue();
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (normalised);
            parameter->endChangeGesture();
        }
    }

    state.state.setProperty (nameProperty, name, nullptr);
}

juce::StringArray PresetManager::getFactoryNames()
{
    juce::StringArray names;

    for (const auto& preset : FactoryPresets::all)
        names.add (preset.name);

    return names;
}

void PresetManager::loadFactory (int index)
{
    const auto& preset = FactoryPresets::all[(size_t) index];

    apply (preset.name, [&preset] (const juce::String& id) -> std::optional<float>
    {
        for (size_t i = 0; i < preset.values.size(); ++i)
            if (id == FactoryPreset::ids[i])
                return preset.values[i];

        return std::nullopt; // SPACE ON uses its default
    });
}

juce::File PresetManager::getUserDirectory()
{
    auto directory = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

   #if JUCE_MAC
    directory = directory.getChildFile ("Application Support");
   #endif

    return directory.getChildFile ("VoxWave").getChildFile ("Haze").getChildFile ("Presets");
}

juce::Array<juce::File> PresetManager::getUserPresets()
{
    auto files = getUserDirectory().findChildFiles (juce::File::findFiles, false, juce::String ("*") + fileExtension);
    files.sort();
    return files;
}

juce::File PresetManager::getFileForName (const juce::String& name)
{
    const auto legal = juce::File::createLegalFileName (name.trim()).trimCharactersAtStart (".");
    return legal.isEmpty() ? juce::File() : getUserDirectory().getChildFile (legal + fileExtension);
}

bool PresetManager::save (const juce::File& file)
{
    juce::XmlElement xml (presetTag);
    xml.setAttribute ("version", 1);

    for (auto* p : state.processor.getParameters())
    {
        if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p); parameter != nullptr && belongsToPresets (parameter->paramID))
        {
            auto* element = xml.createNewChildElement ("PARAM");
            element->setAttribute ("id", parameter->paramID);
            element->setAttribute ("value", parameter->convertFrom0to1 (parameter->getValue()));
        }
    }

    if (const auto sample = sampleLoader.getFileName(); sample.isNotEmpty())
        xml.setAttribute (sampleAttribute, sample);

    if (! file.getParentDirectory().createDirectory() || ! xml.writeTo (file))
        return false;

    state.state.setProperty (nameProperty, file.getFileNameWithoutExtension(), nullptr);
    return true;
}

bool PresetManager::load (const juce::File& file)
{
    const auto xml = juce::parseXMLIfTagMatches (file, presetTag);

    if (xml == nullptr)
        return false;

    apply (file.getFileNameWithoutExtension(), [&xml] (const juce::String& id) -> std::optional<float>
    {
        if (const auto* element = xml->getChildByAttribute ("id", id); element != nullptr && element->hasAttribute ("value"))
            return (float) element->getDoubleAttribute ("value");

        return std::nullopt;
    });

    // Presets without a sample leave the current one alone
    if (const auto sample = xml->getStringAttribute (sampleAttribute); sample.isNotEmpty())
        sampleLoader.restore (sample);

    return true;
}

juce::String PresetManager::getCurrentName() const
{
    return state.state.getProperty (nameProperty).toString();
}

void PresetManager::stateRestored()
{
    // A session without a preset name holds settings that are not a known preset.
    if (! state.state.hasProperty (nameProperty))
        state.state.setProperty (nameProperty, "Custom", nullptr);
}
