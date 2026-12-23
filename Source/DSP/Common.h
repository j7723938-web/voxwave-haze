#pragma once

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

/** Small building blocks shared by the texture generators. Nothing in here allocates. */
namespace haze
{
    /** The texture is generated in fixed chunks of about 0.7 ms, whatever the host's block size. */
    inline constexpr int maxChunk = 128;

    /** K-weighted RMS every source is levelled to before the FILL gain is applied (-20 dBFS). */
    inline constexpr float nominalLevel = 0.1f;

    inline constexpr float twoPi = juce::MathConstants<float>::twoPi;

    inline float dbToGain (float db) noexcept   { return std::exp (db * 0.115129255f); }
    inline float gainToDb (float g) noexcept    { return 8.68588964f * std::log (std::max (g, 1.0e-9f)); }
    inline float smoothstep (float x) noexcept  { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }

    /** One-pole coefficient for a step of `dt` seconds with time constant `tau`. */
    inline float onePole (float dt, float tau) noexcept { return 1.0f - std::exp (-dt / std::max (tau, 1.0e-6f)); }

    //==============================================================================
    /** Tiny seeded generator (xorshift32): the same seed always gives the same texture. */
    class Random
    {
    public:
        void seed (std::uint32_t s) noexcept
        {
            // Scramble, so that neighbouring seeds give unrelated sequences
            s += 0x9e3779b9u;
            s = (s ^ (s >> 16)) * 0x85ebca6bu;
            s = (s ^ (s >> 13)) * 0xc2b2ae35u;
            state = (s ^ (s >> 16)) | 1u;
        }

        std::uint32_t next() noexcept
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        }

        float unit() noexcept                      { return (float) (next() >> 8) * (1.0f / 16777216.0f); } // 0..1
        float bipolar() noexcept                   { return (float) (std::int32_t) next() * (1.0f / 2147483648.0f); }
        float range (float a, float b) noexcept    { return a + (b - a) * unit(); }
        float logRange (float a, float b) noexcept { return a * std::exp (unit() * std::log (b / a)); }
        float exponential() noexcept               { return -std::log (1.0f - 0.99999f * unit()); }         // mean 1
        float gauss() noexcept                     { return bipolar() + bipolar() + bipolar(); }            // sigma 1
        bool  chance (float p) noexcept            { return unit() < p; }

    private:
        std::uint32_t state = 1;
    };

    //==============================================================================
    /** A value that is set once per chunk and moves linearly within the chunk. */
    struct Ramp
    {
        float current = 0.0f, end = 0.0f;

        void snap (float v) noexcept { current = end = v; }

        /** Starts the next chunk; lands exactly on the target when close, so "off" means off. */
        void next (float target, float coefficient) noexcept
        {
            current = end;
            end += (target - end) * coefficient;
            if (std::abs (target - end) < 1.0e-5f)
                end = target;
        }

        float at (int i, float invLength) const noexcept { return current + (end - current) * (float) (i + 1) * invLength; }
        bool isZero() const noexcept { return juce::exactlyEqual (current, 0.0f) && juce::exactlyEqual (end, 0.0f); }
    };

    //==============================================================================
    /** Slow random drift between -1 and 1. Never periodic, unlike an LFO. */
    struct Wander
    {
        float value = 0.0f, stage = 0.0f, target = 0.0f, countdown = 0.0f;

        void reset() noexcept { value = stage = target = countdown = 0.0f; }

        float tick (Random& random, float dt, float interval) noexcept
        {
            countdown -= dt;
            if (countdown <= 0.0f)
            {
                target = random.bipolar();
                countdown = interval * random.range (0.35f, 1.65f);
            }

            const auto c = std::min (1.0f, dt / (interval * 0.35f));
            stage += (target - stage) * c;
            value += (stage - value) * c;
            return value;
        }
    };

    //==============================================================================
    /** Topology-preserving state variable filter, 12 dB/oct. */
    struct Svf
    {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 1.414f, ic1 = 0.0f, ic2 = 0.0f;

        void reset() noexcept { ic1 = ic2 = 0.0f; }

        void set (float frequency, float q, float sampleRate) noexcept
        {
            const auto g = std::tan (juce::MathConstants<float>::pi * std::min (frequency, sampleRate * 0.45f) / sampleRate);
            k  = 1.0f / q;
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }

        void copyCoefficients (const Svf& o) noexcept { a1 = o.a1; a2 = o.a2; a3 = o.a3; k = o.k; }

        struct Output { float low, band, high; }; // band has 0 dB gain at its centre

        Output process (float x) noexcept
        {
            const auto v3 = x - ic2;
            const auto v1 = a1 * ic1 + a2 * v3;
            const auto v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return { v2, k * v1, x - k * v1 - v2 };
        }

        float low  (float x) noexcept { return process (x).low; }
        float band (float x) noexcept { return process (x).band; }
        float high (float x) noexcept { return process (x).high; }
    };

    //==============================================================================
    /** Loudness weighting after BS.1770 (high-pass plus high shelf), four channels at once. */
    class KWeighting4
    {
    public:
        using Vec = juce::dsp::SIMDRegister<float>;

        void prepare (double sampleRate) noexcept
        {
            // Analogue prototypes from BS.1770, so that every sample rate gets the same curve
            {
                const auto k = std::tan (juce::MathConstants<double>::pi * 1681.974450955533 / sampleRate);
                const auto vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416);
                const auto q = 0.7071752369554196, a0 = 1.0 + k / q + k * k;
                set (shelf, (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                     2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0);
            }
            {
                const auto k = std::tan (juce::MathConstants<double>::pi * 38.13547087602444 / sampleRate);
                const auto q = 0.5003270373238773, a0 = 1.0 + k / q + k * k;
                set (highPass, 1.0 / a0, -2.0 / a0, 1.0 / a0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0);
            }
            reset();
        }

        void reset() noexcept
        {
            for (auto* f : { &shelf, &highPass })
                f->z1 = f->z2 = Vec::expand (0.0f);
        }

        Vec process (Vec x) noexcept { return run (highPass, run (shelf, x)); }

    private:
        struct Biquad { Vec b0, b1, b2, a1, a2, z1, z2; };

        static void set (Biquad& f, double b0, double b1, double b2, double a1, double a2) noexcept
        {
            f.b0 = Vec::expand ((float) b0);
            f.b1 = Vec::expand ((float) b1);
            f.b2 = Vec::expand ((float) b2);
            f.a1 = Vec::expand ((float) a1);
            f.a2 = Vec::expand ((float) a2);
        }

        static Vec run (Biquad& f, Vec x) noexcept
        {
            const auto y = f.b0 * x + f.z1;
            f.z1 = f.b1 * x - f.a1 * y + f.z2;
            f.z2 = f.b2 * x - f.a2 * y;
            return y;
        }

        Biquad shelf, highPass;
    };

    //==============================================================================
    /** Slow automatic level: brings a source to nominalLevel within a limited range.
        Much slower than the texture's own movement, so it evens out settings, not events. */
    class SlowLeveller
    {
    public:
        void prepare (float chunkSeconds, float rangeDb) noexcept
        {
            dt = chunkSeconds;
            maxGain = dbToGain (rangeDb);
            minGain = dbToGain (-rangeDb);
            reset();
        }

        void reset() noexcept
        {
            power = nominalLevel * nominalLevel;
            seconds = 1.0f; // the static calibration counts as one second of evidence
            gain.snap (1.0f);
        }

        /** `meanSquare` is the K-weighted power of the raw source in this chunk. */
        void update (float meanSquare) noexcept
        {
            seconds = std::min (seconds + dt, 6.0f);
            power += (meanSquare - power) * (dt / seconds);
            gain.next (juce::jlimit (minGain, maxGain, nominalLevel / std::sqrt (std::max (power, 1.0e-12f))), 0.01f);
        }

        Ramp gain;

    private:
        float dt = 0.001f, power = 0.01f, seconds = 1.0f, minGain = 0.5f, maxGain = 2.0f;
    };
}
