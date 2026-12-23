#pragma once

#include "Common.h"
#include "HazeParameters.h"
#include "SampleSlot.h"

#include <vector>

/** MATERIAL: vinyl, tape, rain and so on, synthesised live from random events, filtered
    noise and slow random drift. There is no precomputed loop anywhere, so nothing repeats.

    Three kinds of voices do the work: pings (decaying sine partials), bursts (short
    filtered noise) and noise beds. Every material combines them in its own way.
*/
class MaterialGenerator
{
public:
    void prepare (double sampleRate, int chunkSize);
    void reset (std::uint32_t seed) noexcept;

    /** Renders one chunk (overwrites the buffers). */
    void render (float* left, float* right, int numSamples, const HazeParameters&) noexcept;

    /** Off for calibration only: raw levels without the correction table. */
    bool useLevelTable = true;

    SampleSlot& getSampleSlot() noexcept { return sampleSlot; }

private:
    struct Ping
    {
        bool active = false;
        int delay = 0;
        float re = 0.0f, im = 0.0f, cosine = 0.0f, sine = 0.0f, left = 0.0f, right = 0.0f;
        float frequency = 0.0f, decay = 0.0f, sweep = 1.0f;
    };

    struct Burst
    {
        bool active = false;
        int delay = 0;
        float level = 0.0f, attackStep = 0.0f, decay = 0.0f, left = 0.0f, right = 0.0f;
        bool rising = true;
        haze::Svf filter;
    };

    struct SampleGrain
    {
        bool active = false;
        int delay = 0, length = 0, age = 0;
        double position = 0.0;
        float left = 0.0f, right = 0.0f;
    };

    /** Random events at an average rate; the rate may change at any time. */
    struct Events
    {
        float remaining = 0.0f; // events still to wait for, exponentially distributed

        template <typename Callback>
        void run (haze::Random& random, float eventsPerSecond, int numSamples, float rate, Callback&& callback) noexcept
        {
            const auto perSample = eventsPerSecond / rate;
            remaining -= perSample * (float) numSamples;

            while (remaining < 0.0f)
            {
                callback (juce::jlimit (0, numSamples - 1, numSamples + (int) (remaining / perSample)));
                remaining += random.exponential();
            }
        }
    };

    void ping (int offset, float frequency, float decaySeconds, float level, float pan, float sweepOctavesPerSecond = 0.0f) noexcept;
    void burst (int offset, float frequency, float q, float attackSeconds, float decaySeconds, float level, float pan) noexcept;

    void renderVinyl  (float* l, float* r, int n, float density) noexcept;
    void renderTape   (float* l, float* r, int n, float density) noexcept;
    void renderRain   (float* l, float* r, int n, float density) noexcept;
    void renderWind   (float* l, float* r, int n, float density) noexcept;
    void renderFire   (float* l, float* r, int n, float density) noexcept;
    void renderRoom   (float* l, float* r, int n, float density) noexcept;
    void renderStatic (float* l, float* r, int n, float density) noexcept;
    void renderCloth  (float* l, float* r, int n, float density) noexcept;
    void renderShaker (float* l, float* r, int n, float density) noexcept;
    void renderMetal  (float* l, float* r, int n, float density) noexcept;
    void renderUser   (float* l, float* r, int n, float density) noexcept;

    void renderVoices (float* l, float* r, int n) noexcept;
    void applyMove (float* l, float* r, int n, float move) noexcept;
    void applyAge (float* l, float* r, int n, float age) noexcept;
    void clearVoices() noexcept;

    float noise() noexcept { return noiseRandom.bipolar() * noiseScale; }

    std::array<Ping, 96> pings;
    std::array<Burst, 32> bursts;
    std::array<SampleGrain, 10> sampleGrains;
    std::array<std::array<haze::Svf, 2>, 4> beds; // four filters per channel, use depends on the material
    std::array<Events, 4> events;
    std::array<haze::Wander, 6> drift;
    std::array<haze::Ramp, 4> levels;

    haze::Random eventRandom, noiseRandom, driftRandom;
    SampleSlot sampleSlot;

    // Shared small state of single materials
    float energy = 0.0f, energyLevel = 0.0f, dropout = 0.0f, dropoutLeft = 0.0f, dropoutDepth = 0.0f;
    float clusterRate = 0.0f, clusterLeft = 0.0f;

    // MOVE and AGE
    haze::Wander moveLevel, movePan, moveTone, wow, flutter;
    haze::Ramp moveLeft, moveRight, moveHigh, wowDelay, trim, fade;
    std::array<float, 2> toneState {}, ageLow1 {}, ageLow2 {};
    std::array<std::vector<float>, 2> wowBuffer;
    int wowMask = 0, wowWrite = 0;

    int current = HazeParameters::vinyl;
    float sampleRate = 48000.0f, dt = 0.001f, noiseScale = 1.0f;
};
