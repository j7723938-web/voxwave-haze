#pragma once

#include "Common.h"
#include "HazeParameters.h"

#include <vector>

/** ECHO: up to 24 overlapping grains taken from the beat's own recent audio.

    The input is high-passed at 200 Hz and written to a ring buffer, but only while there
    is signal: when the beat stops, the last bars stay available for as long as HOLD needs
    them. Grains come in irregular clusters with real gaps in between, so the result never
    turns into a pad. A coarse map of level and onsets keeps grains away from drum hits
    and from silence.
*/
class EchoGrains
{
public:
    static constexpr int maxGrains = 24;
    static constexpr double maxMemorySeconds = 8.0; // 2 bars at 60 BPM

    void prepare (double sampleRate, int chunkSize);
    void reset (std::uint32_t seed) noexcept;

    /** Adds one chunk of input to the memory. `duck` (0..1) fades drum hits out of it. */
    void write (const float* left, const float* right, int numSamples, float duck, bool onset) noexcept;

    /** Renders one chunk (overwrites the buffers). */
    void render (float* left, float* right, int numSamples, const HazeParameters&, double bpm) noexcept;

    int getNumActiveGrains() const noexcept;

private:
    struct Grain
    {
        bool active = false, filtered = false;
        int delay = 0, length = 0, age = 0;
        double position = 0.0, increment = 1.0;
        float left = 0.0f, right = 0.0f, peakAt = 0.5f;
    };

    struct Segment { float level = 0.0f; bool onset = false; };

    void spawn (int offset, const HazeParameters&, double bpm) noexcept;
    float rate (std::int64_t start, int length) const noexcept;
    Segment& segmentAt (std::int64_t position) noexcept { return segments[(size_t) (position / segmentSize) % segments.size()]; }
    const Segment& segmentAt (std::int64_t position) const noexcept { return segments[(size_t) (position / segmentSize) % segments.size()]; }

    // Two copies of the memory: the second one is low-passed for grains an octave up
    std::array<std::vector<float>, 2> ring, softRing;
    std::vector<Segment> segments;
    std::int64_t written = 0;
    int mask = 0, segmentSize = 480;

    std::array<std::array<haze::Svf, 2>, 2> highPass, antiAlias;
    std::array<Grain, maxGrains> grains;
    std::array<float, 1025> window {};

    haze::Random random;
    float untilNext = 0.0f, clusterLeft = 0.0f, usualLevel = 0.0f;
    float sampleRate = 48000.0f;
};
