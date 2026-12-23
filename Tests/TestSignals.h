#pragma once

#include "../Source/DSP/HazeEngine.h"

#include <vector>

/** Signals and measurements shared by the tests and the renderer. Everything is generated in code. */
namespace testsignals
{
    struct Stereo
    {
        std::vector<float> left, right;

        Stereo() = default;
        explicit Stereo (int n) : left ((size_t) n, 0.0f), right ((size_t) n, 0.0f) {}
        int size() const { return (int) left.size(); }
        void add (int i, float l, float r)
        {
            if (i >= 0 && i < size())
            {
                left[(size_t) i] += l;
                right[(size_t) i] += r;
            }
        }
    };

    inline constexpr double beatBpm = 90.0;

    /** Position of the chords in beats within one bar: 1.1 beats of sound, then a real gap. */
    inline constexpr double chordBeats = 1.1;

    inline void addKick (Stereo& s, double at, double sr, float level = 0.75f)
    {
        double phase = 0.0;
        for (int i = 0; i < (int) (0.28 * sr); ++i)
        {
            const auto t = i / sr;
            phase += juce::MathConstants<double>::twoPi * (48.0 + 140.0 * std::exp (-t / 0.025)) / sr;
            const auto x = level * (float) (std::sin (phase) * std::exp (-t / 0.075));
            s.add ((int) (at * sr) + i, x, x);
        }
    }

    inline void addNoiseHit (Stereo& s, double at, double sr, float level, float decay, float highPassHz, haze::Random& random)
    {
        haze::Svf filter;
        filter.set (highPassHz, 0.7f, (float) sr);
        for (int i = 0; i < (int) (decay * 7.0 * sr); ++i)
        {
            const auto x = filter.high (random.bipolar()) * level * std::exp ((float) (-i / sr) / decay);
            s.add ((int) (at * sr) + i, x, x);
        }
    }

    inline void addNote (Stereo& s, double at, double sr, double hz, double seconds, float level, float pan)
    {
        for (int i = 0; i < (int) ((seconds + 0.1) * sr); ++i)
        {
            const auto t = i / sr;
            const auto envelope = (1.0 - std::exp (-t / 0.004)) * std::exp (-t / 1.2) * (t > seconds ? std::exp (-(t - seconds) / 0.02) : 1.0);
            double x = 0.0;
            for (int h = 1; h <= 14 && hz * h < 11000.0; ++h)
                x += std::sin (juce::MathConstants<double>::twoPi * hz * h * t + h * 0.7) / std::pow (h, 1.15);
            const auto y = level * (float) (x * envelope);
            s.add ((int) (at * sr) + i, y * (1.0f - pan), y * (1.0f + pan));
        }
    }

    /** Kick, snare, hats and a sparse four-chord melody with gaps. */
    inline Stereo beat (double sr, double seconds, bool drums = true, bool melody = true)
    {
        Stereo s ((int) (sr * seconds));
        haze::Random random;
        random.seed (77);
        const auto q = 60.0 / beatBpm;
        const double chords[4][3] { { 220.0, 261.63, 329.63 }, { 174.61, 220.0, 261.63 }, { 196.0, 261.63, 329.63 }, { 196.0, 246.94, 293.66 } };

        for (int bar = 0; bar * 4 * q < seconds; ++bar)
        {
            const auto start = bar * 4 * q;

            if (drums)
            {
                for (const auto b : { 0.0, 1.75, 2.5 })
                    addKick (s, start + b * q, sr);
                for (const auto b : { 1.0, 3.0 })
                    addNoiseHit (s, start + b * q, sr, 0.55f, 0.045f, 900.0f, random);
                for (int h = 0; h < 8; ++h)
                    addNoiseHit (s, start + h * 0.5 * q, sr, 0.09f, 0.018f, 7000.0f, random);
            }

            if (melody)
                for (int n = 0; n < 3; ++n)
                    addNote (s, start, sr, chords[bar % 4][n], chordBeats * q, 0.085f, (float) (n - 1) * 0.4f);
        }

        return s;
    }

    struct RenderSettings
    {
        double sampleRate = 48000.0;
        int blockSize = 512;
        std::uint32_t seed = 1234;
        HazeTransport transport { false, false, beatBpm };
    };

    struct Rendered { Stereo mix, texture; };

    inline Rendered render (HazeEngine& engine, const Stereo& input, const HazeParameters& p, const RenderSettings& settings)
    {
        Rendered out { input, Stereo (input.size()) };

        for (int start = 0; start < input.size(); start += settings.blockSize)
        {
            const auto n = std::min (settings.blockSize, input.size() - start);
            engine.setTextureCapture (out.texture.left.data() + start, out.texture.right.data() + start);
            engine.process (out.mix.left.data() + start, out.mix.right.data() + start, n, p, settings.transport);
        }

        engine.setTextureCapture (nullptr, nullptr);
        return out;
    }

    inline Rendered render (const Stereo& input, const HazeParameters& p, const RenderSettings& settings = {})
    {
        const auto engine = std::make_unique<HazeEngine>();
        engine->setSeed (settings.seed);
        engine->prepare (settings.sampleRate);
        return render (*engine, input, p, settings);
    }

    //==============================================================================
    inline float db (double power) { return (float) (10.0 * std::log10 (std::max (power, 1.0e-20))); }

    /** Mean power (both channels) between two times. */
    inline double power (const Stereo& s, double sr, double from, double to)
    {
        double sum = 0.0;
        const auto a = juce::jlimit (0, s.size(), (int) (from * sr)), b = juce::jlimit (0, s.size(), (int) (to * sr));
        for (auto i = (size_t) a; i < (size_t) b; ++i)
            sum += 0.5 * ((double) s.left[i] * s.left[i] + (double) s.right[i] * s.right[i]);
        return sum / std::max (1, b - a);
    }

    inline float peak (const Stereo& s)
    {
        float p = 0.0f;
        for (size_t i = 0; i < s.left.size(); ++i)
            p = std::max (p, std::max (std::abs (s.left[i]), std::abs (s.right[i])));
        return p;
    }

    inline Stereo filtered (const Stereo& s, double sr, float highPassHz, float lowPassHz)
    {
        auto out = s;
        for (auto* channel : { &out.left, &out.right })
        {
            haze::Svf h[4], l[4];
            for (int k = 0; k < 4; ++k)
            {
                const float qs[] { 0.5098f, 0.6013f, 0.9f, 2.5629f }; // Butterworth, 48 dB/oct
                h[k].set (std::max (highPassHz, 1.0f), qs[k], (float) sr);
                l[k].set (std::max (lowPassHz, 1.0f), qs[k], (float) sr);
            }
            for (auto& x : *channel)
                for (int k = 0; k < 4; ++k)
                {
                    if (highPassHz > 0.0f) x = h[k].high (x);
                    if (lowPassHz > 0.0f)  x = l[k].low (x);
                }
        }
        return out;
    }

    /** K-weighted loudness in dB (mean power of both channels). */
    inline float loudness (const Stereo& s, double sr, double from = 0.0, double to = 1.0e9)
    {
        haze::KWeighting4 k;
        k.prepare (sr);
        double sum = 0.0;
        int count = 0;
        alignas (16) float lanes[4] {};
        for (int i = 0; i < s.size(); ++i)
        {
            lanes[0] = s.left[(size_t) i];
            lanes[1] = s.right[(size_t) i];
            lanes[2] = lanes[3] = 0.0f;
            k.process (haze::KWeighting4::Vec::fromRawArray (lanes)).copyToRawArray (lanes);
            if (i >= from * sr && i < to * sr)
            {
                sum += 0.5 * ((double) lanes[0] * lanes[0] + (double) lanes[1] * lanes[1]);
                ++count;
            }
        }
        return db (sum / std::max (1, count));
    }
}
