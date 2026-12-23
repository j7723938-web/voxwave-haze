#pragma once

#include "DSP/SampleSlot.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>

/** Loads the user's sample: copies it into the plugin's sample folder, decodes it on a
    background thread and hands it to the engine.

      macOS:   ~/Library/Application Support/VoxWave/Haze/Samples
      Windows: %APPDATA%\VoxWave\Haze\Samples

    Sessions and presets only store the file name. */
class SampleLoader
{
public:
    enum class Status { none, loading, ready, missing, unreadable };

    static constexpr auto stateProperty = "sampleFile";
    static constexpr double maxSeconds = 60.0;

    explicit SampleLoader (SampleSlot&);
    ~SampleLoader();

    /** A file picked or dropped by the user. */
    void import (const juce::File&);

    /** A file name from a session or preset; empty means no sample. */
    void restore (const juce::String& fileName);

    Status getStatus() const noexcept { return status.load(); }
    juce::String getFileName() const;

    /** Frees samples the engine no longer uses; called from the editor's timer. */
    void collect() { slot.collect(); }

    static bool isSupported (const juce::String& path);
    static juce::File getDirectory();
    static constexpr auto filePatterns = "*.wav;*.aif;*.aiff;*.flac;*.mp3";

    /** Reads at most 60 s and levels them for the engine; null if the file cannot be read. */
    static std::unique_ptr<TextureSample> decode (const juce::File&);

    /** Blocks until the background thread is idle; for tests. */
    bool waitUntilIdle (int milliseconds);

private:
    void start (const juce::File&, bool copyFirst);
    static juce::File copyIntoLibrary (const juce::File&);
    void setFileName (const juce::String&);

    SampleSlot& slot;
    std::atomic<Status> status { Status::none };
    std::atomic<int> generation { 0 };
    juce::CriticalSection nameLock; // never taken by the audio thread
    juce::String name;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("VoxWave Haze sample loader").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleLoader)
};
