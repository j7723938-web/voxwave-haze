#pragma once

#include "FactoryPresets.h"
#include "SampleLoader.h"

#include <juce_audio_processors/juce_audio_processors.h>

/** Factory presets plus user presets, stored as XML files (*.hazepreset) in
      macOS:   ~/Library/Application Support/VoxWave/Haze/Presets
      Windows: %APPDATA%\VoxWave\Haze\Presets

    SOLO is a monitoring switch: it is neither saved in presets nor changed by them.
    Use from the message thread only, except for stateRestored().
*/
class PresetManager
{
public:
    static constexpr auto fileExtension = ".hazepreset";

    PresetManager (juce::AudioProcessorValueTreeState&, SampleLoader&);

    static juce::StringArray getFactoryNames();
    void loadFactory (int index);

    static juce::File getUserDirectory();
    static juce::Array<juce::File> getUserPresets();
    static juce::File getFileForName (const juce::String& name);

    bool save (const juce::File&);
    bool load (const juce::File&);

    /** Name of the preset loaded last; saved with the session. */
    juce::String getCurrentName() const;

    /** Call after the host has replaced the state. */
    void stateRestored();

private:
    template <typename ValueForParameter> void apply (const juce::String& name, ValueForParameter&&);

    juce::AudioProcessorValueTreeState& state;
    SampleLoader& sampleLoader;
};
