#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <memory>
#include <mutex>

/** A decoded user sample. */
struct TextureSample
{
    juce::AudioBuffer<float> audio;   // always two channels, levelled for the engine; may be empty
    double sampleRate = 44100.0;
};

/** Hands decoded samples to the audio thread without locks or allocation there.
    Old samples travel back the same way and are deleted by the publishing side. */
class SampleSlot
{
public:
    ~SampleSlot()
    {
        delete incoming.load();
        delete outgoing.load();
        delete active;
    }

    /** Any thread except the audio thread. An empty sample means silence. */
    void publish (std::unique_ptr<TextureSample> sample)
    {
        const std::lock_guard<std::mutex> lock (publisher);
        delete incoming.exchange (sample.release());
        delete outgoing.exchange (nullptr); // last, so that the audio thread always finds room for its old sample
    }

    /** Frees a sample the audio thread is done with. Any thread except the audio thread. */
    void collect()
    {
        const std::lock_guard<std::mutex> lock (publisher);
        delete outgoing.exchange (nullptr);
    }

    // Audio thread
    bool hasIncoming() const noexcept { return incoming.load (std::memory_order_acquire) != nullptr; }
    const TextureSample* get() const noexcept { return active; }

    /** Switches to the new sample if there is one and the old one can be handed back. */
    void swap() noexcept
    {
        if (active != nullptr)
        {
            TextureSample* expected = nullptr;
            if (! outgoing.compare_exchange_strong (expected, active, std::memory_order_acq_rel))
                return;
            active = nullptr;
        }

        active = incoming.exchange (nullptr, std::memory_order_acq_rel);
    }

private:
    std::atomic<TextureSample*> incoming { nullptr }, outgoing { nullptr };
    TextureSample* active = nullptr;
    std::mutex publisher; // never taken by the audio thread
};
