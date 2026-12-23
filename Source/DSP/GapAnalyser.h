#pragma once

#include "Common.h"
#include "HazeParameters.h"

/** Splits beat and texture into the same four bands, watches how busy the beat is in each
    of them and turns the texture down where the beat needs the room.

    The beat occupies lanes 0/1 and the texture lanes 2/3 of one SIMD crossover, so both
    always share exactly the same band edges: 600 Hz, 2.5 kHz and 7 kHz (Linkwitz-Riley,
    24 dB/oct, phase-compensated). The beat is also high-passed at 150 Hz.
*/
class GapAnalyser
{
public:
    static constexpr int numBands = 4;
    static constexpr float onsetDepthDb = 22.0f, maxDuckDb = 24.0f;

    void prepare (double sampleRate, int chunkSize);
    void reset() noexcept;

    /** Looks at the beat and applies the band gains to the texture in place.
        `loudness` is the beat's long-term RMS, `recentPeak` its recent peak. */
    void process (const float* beatL, const float* beatR, float* textureL, float* textureR, int numSamples,
                  const HazeParameters&, float loudness, float recentPeak) noexcept;

    bool hadOnset() const noexcept                 { return onsetInChunk; }
    float getOnsetLevel() const noexcept           { return hitLevel; }
    /** Energy of the beat above 150 Hz in the last chunk, as RMS. */
    float getEchoLevel() const noexcept            { return echoLevel; }
    float getOccupancy (int band) const noexcept   { return occupancy[(size_t) band]; }
    float getBandGain (int band) const noexcept    { return gains[(size_t) band].end; }

private:
    using Vec = haze::KWeighting4::Vec;

    /** Linkwitz-Riley 24 dB/oct crossover, four channels at once. */
    struct Crossover
    {
        Vec g, h, r2g, s1, s2, s3, s4;

        void prepare (double frequency, double sampleRate) noexcept;
        void reset() noexcept;
        void split (Vec x, Vec& low, Vec& high) noexcept;
        Vec allpass (Vec x) noexcept;
    };

    struct OnsetDetector
    {
        float fast = 0.0f, slow = 0.0f, fastDecay = 0.0f, slowRise = 0.0f;
        bool process (float peak, float threshold) noexcept;
    };

    void updateOnset (float lowPeak, float highPeak, float recentPeak) noexcept;

    Crossover mid, lowSplit, highSplit, lowAllpass, highAllpass;
    std::array<std::array<haze::Svf, 2>, 2> detectorHighPass;
    haze::Svf kickLowPass;
    std::array<float, numBands> envelope {}, reference {}, referenceSeconds {}, occupancy {}, duckDb {};
    std::array<haze::Ramp, numBands> gains;

    OnsetDetector lowOnset, highOnset;
    float echoLevel = 0.0f, hitLevel = 0.0f, hitSeconds = 1.0f, hitStart = 0.0f;
    bool onsetInChunk = false;

    float rate = 48000.0f, dt = 0.001f, attack = 0.01f;
};
