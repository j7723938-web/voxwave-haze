#pragma once

#include "Common.h"
#include "HazeParameters.h"

#include <vector>

/** SPACE: a tempo-synced stereo delay that feeds a diffuse, lightly modulated reverb
    (eight-line feedback delay network with a Hadamard matrix). Texture only. */
class SpaceProcessor
{
public:
    static constexpr int numLines = 8;
    static constexpr float maxDelaySeconds = 3.0f; // a dotted quarter at 30 BPM

    void prepare (double sampleRate, int chunkSize);
    void reset (std::uint32_t seed) noexcept;

    /** Processes one chunk in place. */
    void process (float* left, float* right, int numSamples, const HazeParameters&, double bpm) noexcept;

    /** Time until delay and reverb have both decayed by 60 dB. */
    static double getDecaySeconds (const HazeParameters&, double bpm) noexcept;
    static float getReverbSeconds (float size) noexcept { return 0.5f * std::pow (15.0f, size); }

private:
    static float getDelaySeconds (const HazeParameters&, double bpm) noexcept;

    struct Allpass
    {
        std::vector<float> buffer;
        int position = 0;

        float process (float x) noexcept
        {
            auto& stored = buffer[(size_t) position];
            const auto y = stored - 0.6f * x;
            stored = x + 0.6f * y;
            position = position + 1 < (int) buffer.size() ? position + 1 : 0;
            return y;
        }
    };

    struct Line
    {
        std::vector<float> buffer;
        float damping = 0.0f, phase = 0.0f, speed = 0.0f;
        haze::Ramp length, feedback;
    };

    std::array<std::vector<float>, 2> delayBuffer;
    std::int64_t delayWritten = 0;
    int delayMask = 0;
    float delaySamples = 0.0f;
    std::array<haze::Svf, 2> delayLow, delayHigh;

    std::array<std::array<Allpass, 3>, 2> diffusers;
    std::array<Line, numLines> lines;
    int lineMask = 0, lineWrite = 0;

    haze::Ramp dryGain, delayGain, reverbGain, feedbackGain, sizeRamp;
    bool snapNext = true;
    float sampleRate = 48000.0f, dt = 0.001f;
};
