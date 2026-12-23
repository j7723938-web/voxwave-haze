// Offline checks for VoxWave Haze. Exit code 0 = all passed.
//
//   VoxWaveHazeTests                  everything
//   VoxWaveHazeTests <group> ...      only: gaps levels materials presets44 presets48 presets96 plugin
//   VoxWaveHazeTests --levels         raw material levels, the source of MaterialGenerator's table
//   VoxWaveHazeTests --cpu            measured CPU load of the engine

#include "../Source/FactoryPresets.h"
#include "../Source/PluginProcessor.h"
#include "TestSignals.h"

#include <cstdio>
#include <cstring>
#include <limits>

using namespace testsignals;

namespace
{
    constexpr double sr = 48000.0;
    int failures = 0;

    constexpr const char* materialNames[] { "VINYL", "TAPE", "RAIN", "WIND", "FIRE", "ROOM", "STATIC", "CLOTH", "SHAKER", "METAL", "USER" };

    void check (bool ok, const juce::String& what, double value)
    {
        std::printf ("%s  %-74s %10.4f\n", ok ? "PASS" : "FAIL", what.toRawUTF8(), value);
        std::fflush (stdout);
        failures += ok ? 0 : 1;
    }

    Stereo sine (double hz, float level, double seconds, double rate = sr)
    {
        Stereo s ((int) (seconds * rate));
        for (int i = 0; i < s.size(); ++i)
        {
            const auto x = level * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate);
            s.add (i, x, x);
        }
        return s;
    }

    bool identical (const Stereo& a, const Stereo& b)
    {
        return a.size() == b.size()
            && std::memcmp (a.left.data(), b.left.data(), a.left.size() * sizeof (float)) == 0
            && std::memcmp (a.right.data(), b.right.data(), a.right.size() * sizeof (float)) == 0;
    }

    std::unique_ptr<TextureSample> makeSample()
    {
        auto sample = std::make_unique<TextureSample>();
        sample->sampleRate = 44100.0;
        sample->audio.setSize (2, 44100 * 3);
        haze::Random random;
        random.seed (5);
        haze::Svf filter;
        filter.set (1500.0f, 1.0f, 44100.0f);
        for (int i = 0; i < sample->audio.getNumSamples(); ++i)
        {
            const auto x = filter.band (random.bipolar()) * 0.35f * (0.6f + 0.4f * std::sin ((float) i * 0.0004f));
            sample->audio.setSample (0, i, x);
            sample->audio.setSample (1, i, x);
        }
        return sample;
    }

    /** One material on its own, without the engine around it. */
    Stereo renderMaterial (int type, float density, double seconds, double rate, bool calibrated, float move, float age, std::uint32_t seed = 99)
    {
        const auto generator = std::make_unique<MaterialGenerator>();
        const auto chunk = juce::jlimit (32, haze::maxChunk, 32 * juce::roundToInt (rate / 48000.0));
        generator->useLevelTable = calibrated;
        generator->prepare (rate, chunk);
        generator->reset (seed);
        if (type == HazeParameters::user)
            generator->getSampleSlot().publish (makeSample());

        HazeParameters p;
        p.material = type;
        p.density = density;
        p.move = move;
        p.age = age;

        Stereo out ((int) (seconds * rate) / chunk * chunk);
        for (int i = 0; i < out.size(); i += chunk)
            generator->render (out.left.data() + i, out.right.data() + i, chunk, p);
        return out;
    }

    //==============================================================================
    void testDryPath()
    {
        const auto input = beat (sr, 6.0);
        HazeParameters p;
        p.fill = 0.0f;
        const auto out = render (input, p);
        check (identical (out.mix, input), "1. FILL 0 % is bit-identical to the input", peak (out.texture));

        p.fill = 0.6f;
        const auto full = render (input, p);
        float error = 0.0f;
        for (size_t i = 0; i < input.left.size(); ++i)
            error = std::max (error, std::abs (full.mix.left[i] - (input.left[i] + full.texture.left[i])));
        check (error < 1.0e-6f && peak (full.texture) > 0.001f, "   output is input plus texture, dry unchanged (max error)", error);

        const auto silence = Stereo ((int) (sr * 3.0));
        check (peak (render (silence, p).mix) == 0.0f, "   silence in, silence out before the first input (peak)", peak (render (silence, p).mix));
    }

    void testGaps()
    {
        const auto q = 60.0 / beatBpm;
        const auto input = beat (sr, 33.0, false, true);

        for (const auto blend : { 0.0f, 0.5f, 1.0f })
        {
            HazeParameters p;
            p.duck = 0.8f;
            p.blend = blend;
            const auto out = render (input, p);

            double notes = 0.0, gaps = 0.0;
            int count = 0;
            for (int bar = 2; bar < 12; ++bar, ++count)
            {
                const auto start = bar * 4 * q;
                notes += power (out.texture, sr, start + 0.08, start + (chordBeats - 0.05) * q);
                gaps  += power (out.texture, sr, start + (chordBeats + 0.8) * q, start + 3.95 * q);
            }

            const auto difference = db (gaps / count) - db (notes / count);
            check (difference >= 8.0f, "2. texture in gaps vs. notes, DUCK 80 %, BLEND " + juce::String (blend * 100.0f) + " % (dB)", difference);
        }
    }

    void testBands()
    {
        HazeParameters p;
        p.duck = 1.0f;
        p.blend = 1.0f;
        p.move = 0.0f;
        p.material = HazeParameters::tape;
        p.spaceMix = 1.0f;

        // Reference: the same texture without any ducking
        auto open = p;
        open.duck = 0.0f;

        const auto bass = sine (55.0, 0.5f, 10.0);
        const auto bassUpper = db (power (filtered (render (bass, p).texture, sr, 2500.0f, 0.0f), sr, 3.0, 10.0));
        const auto bassOpen  = db (power (filtered (render (bass, open).texture, sr, 2500.0f, 0.0f), sr, 3.0, 10.0));
        check (bassUpper > -70.0f && bassUpper > bassOpen - 1.0f, "3. bass only: upper bands stay open (dB vs. no ducking)", bassUpper - bassOpen);

        Stereo bright ((int) (sr * 10.0));
        haze::Random random;
        random.seed (3);
        for (int i = 0; i < bright.size(); ++i)
            bright.add (i, 0.2f * random.bipolar(), 0.2f * random.bipolar());
        bright = filtered (bright, sr, 3000.0f, 0.0f);

        const auto brightUpper = db (power (filtered (render (bright, p).texture, sr, 3500.0f, 0.0f), sr, 3.0, 10.0));
        const auto brightOpen  = db (power (filtered (render (bright, open).texture, sr, 3500.0f, 0.0f), sr, 3.0, 10.0));
        check (brightUpper < brightOpen - 15.0f, "   bright input: upper bands duck (dB vs. no ducking)", brightUpper - brightOpen);
    }

    void testLowCut()
    {
        const auto input = beat (sr, 12.0);
        for (const auto cut : { 220.0f, 500.0f })
        {
            HazeParameters p;
            p.lowCutHz = cut;
            p.material = HazeParameters::room;
            const auto out = render (input, p);
            const auto low = db (power (filtered (out.texture, sr, 0.0f, cut * 0.5f), sr, 1.0, 12.0));
            const auto all = db (power (out.texture, sr, 1.0, 12.0));
            check (low < all - 25.0f, "4. energy an octave below LOW CUT " + juce::String (cut) + " Hz (dB re texture)", low - all);
        }
    }

    void testKick()
    {
        // A steady quiet bass note keeps the texture running; the kick arrives at 5 s
        auto input = sine (55.0, 0.06f, 7.0);
        addKick (input, 5.0, sr, 0.8f);

        HazeParameters p;
        p.duck = 0.8f;
        p.blend = 1.0f;
        p.material = HazeParameters::tape;
        p.move = 0.0f;
        p.space = 0.0f;
        p.fill = 0.6f;
        p.density = 0.0f;
        const auto out = render (input, p);

        // The same texture without ducking: every difference is the work of the gap gain
        p.duck = 0.0f;
        const auto open = render (input, p);
        const auto ducking = [&] (double from, double to) { return db (power (out.texture, sr, from, to)) - db (power (open.texture, sr, from, to)); };

        check (std::abs (ducking (4.8, 5.0)) < 1.0f, "5. before the kick nothing is ducked (dB)", ducking (4.8, 5.0));
        check (ducking (5.010, 5.018) < -9.0f, "   10 ms after a kick (dB vs. no ducking)", ducking (5.010, 5.018));
        check (std::abs (ducking (5.20, 5.40)) < 1.0f, "   recovered after 200 ms (dB vs. no ducking)", ducking (5.20, 5.40));

        // A click would show up as a jump far larger than the texture's normal sample-to-sample movement
        const auto largestStep = [] (const Stereo& s)
        {
            float step = 0.0f;
            for (auto i = (size_t) (5.0 * sr) + 1; i < (size_t) (5.4 * sr); ++i)
                step = std::max (step, std::abs (s.left[i] - s.left[i - 1]));
            return step;
        };
        const auto ratio = largestStep (out.texture) / largestStep (open.texture);
        check (ratio < 1.1f, "   no click while ducking (largest step vs. no ducking)", ratio);
    }

    //==============================================================================
    struct Repeat { float strength = 0.0f; double lag = 0.0; };

    /** Highest autocorrelation peak of the 10 ms envelope for lags between 0.5 and 30 s.
        A slow swell resembles itself for a moment (the main lobe around lag 0). That is not
        a repetition, so peaks count from the point where the correlation has first died down. */
    Repeat strongestRepeat (const Stereo& s, double rate)
    {
        const auto hop = (int) (rate * 0.01);
        std::vector<double> envelope;
        for (int i = 0; i + hop <= s.size(); i += hop)
            envelope.push_back (std::sqrt (power (s, rate, i / rate, (i + hop) / rate)));

        double mean = 0.0;
        for (auto e : envelope)
            mean += e;
        mean /= (double) envelope.size();
        for (auto& e : envelope)
            e -= mean;

        const auto correlate = [&envelope] (size_t lag)
        {
            double cross = 0.0, a = 0.0, b = 0.0;
            for (size_t i = 0; i + lag < envelope.size(); ++i)
            {
                cross += envelope[i] * envelope[i + lag];
                a += envelope[i] * envelope[i];
                b += envelope[i + lag] * envelope[i + lag];
            }
            return cross / std::sqrt (a * b + 1.0e-30);
        };

        size_t lobe = 1;
        while (lobe < 1000 && correlate (lobe) > 0.2)
            ++lobe;

        Repeat strongest;
        for (auto lag = std::max ((size_t) 50, lobe); lag <= 3000 && lag + 100 < envelope.size(); ++lag)
            if (const auto c = (float) correlate (lag); c > strongest.strength)
                strongest = { c, (double) lag * 0.01 };
        return strongest;
    }

    void testRepetition()
    {
        // Positive control: a 7 s loop must be caught by the same measurement
        auto loop = renderMaterial (HazeParameters::vinyl, 0.5f, 60.0, sr, true, 0.4f, 0.3f);
        for (size_t i = (size_t) (7.0 * sr); i < loop.left.size(); ++i)
        {
            loop.left[i]  = loop.left[i - (size_t) (7.0 * sr)];
            loop.right[i] = loop.right[i - (size_t) (7.0 * sr)];
        }
        const auto control = strongestRepeat (loop, sr);
        check (control.strength > 0.9f && std::abs (std::remainder (control.lag, 7.0)) < 0.02, "6. control: a real 7 s loop is detected (autocorrelation)", control.strength);

        for (int type = 0; type < HazeParameters::numMaterials; ++type)
        {
            const auto r = strongestRepeat (renderMaterial (type, 0.5f, 60.0, sr, true, 0.4f, 0.3f), sr);
            check (r.strength < 0.5f, juce::String ("   ") + materialNames[type] + ": no repetition within 60 s (highest peak, at " + juce::String (r.lag, 2) + " s)", r.strength);
        }
    }

    void testLevels()
    {
        // The complete engine with ducking off, against the level FILL asks for
        const auto input = beat (sr, 24.0);
        const auto beatLoudness = loudness (input, sr, 4.0, 24.0);
        float lowest = 100.0f, highest = -100.0f;

        const auto measure = [&] (float blend, int type)
        {
            HazeParameters p;
            p.duck = 0.0f;
            p.blend = blend;
            p.material = type;
            const auto engine = std::make_unique<HazeEngine>();
            engine->setSeed (4321);
            engine->prepare (sr);
            if (type == HazeParameters::user)
                engine->getMaterial().getSampleSlot().publish (makeSample());
            const auto level = loudness (render (*engine, input, p, {}).texture, sr, 4.0, 24.0) - beatLoudness;
            lowest = std::min (lowest, level);
            highest = std::max (highest, level);
            return level;
        };

        const auto echo = measure (0.0f, 0);
        check (std::abs (echo + 30.0f) < 2.0f, "7. ECHO at FILL 35 % (dB relative to the beat)", echo);

        for (int type = 0; type < HazeParameters::numMaterials; ++type)
        {
            const auto level = measure (1.0f, type);
            check (std::abs (level + 30.0f) < 2.0f, juce::String ("   ") + materialNames[type] + " at FILL 35 % (dB relative to the beat)", level);
        }

        const auto half = measure (0.5f, HazeParameters::vinyl);
        check (std::abs (half + 30.0f) < 2.0f, "   BLEND 50 % at FILL 35 % (dB relative to the beat)", half);
        check (highest - lowest <= 4.0f, "   spread between all sources (dB, +-2 allowed)", highest - lowest);
    }

    void testMaterialTable()
    {
        // The raw table has to be right too, or a new material would start at the wrong level
        for (int type = 0; type < HazeParameters::user; ++type)
        {
            auto worst = 0.0f;
            for (const auto density : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                // Random events need some averaging; other seeds than the ones used for the table
                double total = 0.0;
                for (std::uint32_t seed = 101; seed <= 104; ++seed)
                    total += std::pow (10.0, 0.1 * loudness (renderMaterial (type, density, 30.0, sr, true, 0.0f, 0.0f, seed), sr));
                const auto level = db (total / 4.0) + 20.0f;
                if (std::abs (level) > std::abs (worst))
                    worst = level;
            }
            check (std::abs (worst) < 2.0f, juce::String ("   ") + materialNames[type] + ": calibrated level over DENSITY (worst, dB)", worst);
        }
    }

    void testDecay()
    {
        HazeParameters p;
        p.space = 1.0f;
        p.spaceSize = 1.0f;
        p.feedback = 1.0f; // more than the parameter allows
        p.delayTime = 4;

        for (const auto mix : { 0.0f, 0.5f, 1.0f })
        {
            p.spaceMix = mix;
            const auto space = std::make_unique<SpaceProcessor>();
            space->prepare (sr, 32);

            Stereo s ((int) (sr * 60.0));
            haze::Random random;
            for (int i = 0; i < (int) (sr * 2.0); ++i)
                s.add (i, 0.3f * random.bipolar(), 0.3f * random.bipolar());
            for (int i = 0; i + 32 <= s.size(); i += 32)
                space->process (s.left.data() + i, s.right.data() + i, 32, p, 120.0);

            const auto early = db (power (s, sr, 1.0, 3.0)), end = db (power (s, sr, 58.0, 59.9));
            check (end < early - 60.0f && end < -80.0f, "8. SPACE at maximum decays, MIX " + juce::String (mix * 100.0f) + " % (dBFS after 56 s)", end);
        }
    }

    void testHoldAndTransport()
    {
        const auto bar = 4.0 * 60.0 / beatBpm;
        auto input = beat (sr, 6.0);
        input.left.resize ((size_t) (sr * 20.0), 0.0f);
        input.right.resize ((size_t) (sr * 20.0), 0.0f);
        const auto stop = 6.0;

        HazeParameters p;
        p.hold = 0;
        p.fill = 0.6f;
        const auto out = render (input, p);
        const auto held = db (power (out.texture, sr, stop + 0.5, stop + bar - 0.1)), playing = db (power (out.texture, sr, 3.0, 6.0));
        check (held > playing - 6.0f, "9. HOLD keeps the texture going (dB vs. while playing)", held - playing);
        const auto end = power (out.texture, sr, stop + bar + 1.5 + 0.4, 20.0);
        check (end == 0.0, "   HOLD 1 BAR: exact silence after hold and fade (power)", end);

        p.hold = HazeParameters::endlessHold;
        const auto endless = db (power (render (input, p).texture, sr, 17.0, 20.0));
        check (endless > playing - 6.0f, "   HOLD ENDLESS: still there after 12 s (dB vs. while playing)", endless - playing);

        // Transport: play 5 s, then stop although the input goes on
        const auto running = beat (sr, 10.0);
        const auto engine = std::make_unique<HazeEngine>();
        engine->setSeed (5);
        engine->prepare (sr);
        auto mix = running;
        Stereo texture (running.size());
        for (int i = 0; i + 480 <= running.size(); i += 480)
        {
            const HazeTransport transport { true, i < (int) (sr * 5.0), beatBpm };
            engine->setTextureCapture (texture.left.data() + i, texture.right.data() + i);
            engine->process (mix.left.data() + i, mix.right.data() + i, 480, p, transport);
        }
        check (power (texture, sr, 4.0, 5.0) > 0.0 && power (texture, sr, 6.6, 10.0) == 0.0,
               "   transport stop: silent after 1.5 s (power)", power (texture, sr, 6.6, 10.0));
        check (power (texture, sr, 5.0, 5.5) > 0.0, "   transport stop: fades instead of cutting (power)", power (texture, sr, 5.0, 5.5));
    }

    void testSafetyCap()
    {
        const auto input = beat (sr, 10.0);
        const auto beatPeak = peak (input);
        HazeParameters p;
        p.fill = 1.0f;
        p.duck = 0.0f;
        p.blend = 1.0f;
        p.material = HazeParameters::metal;
        p.density = 0.0f;
        const auto texture = peak (render (input, p).texture);
        check (texture <= 0.5f * beatPeak + 1.0e-5f, "   texture peak at least 6 dB below the beat's peak (dB)", juce::Decibels::gainToDecibels (texture / beatPeak));

        p.solo = true;
        const auto solo = render (input, p);
        const auto from = (size_t) (sr * 1.0);
        float dry = 0.0f;
        for (size_t i = from; i < input.left.size(); ++i)
            dry = std::max (dry, std::abs (solo.mix.left[i] - solo.texture.left[i]));
        check (dry < 1.0e-6f, "   SOLO contains no dry signal (max)", dry);
    }

    void testReproducible()
    {
        const auto input = beat (sr, 8.0);
        HazeParameters p = FactoryPresets::all[28].toParameters();
        RenderSettings a, b;
        b.blockSize = 77;
        const auto first = render (input, p, a);
        check (identical (first.texture, render (input, p, a).texture), "11. same seed, same texture (bit-identical)", 1.0);
        check (identical (first.texture, render (input, p, b).texture), "    same with another block size (bit-identical)", 1.0);
        a.seed = 9999;
        check (! identical (first.texture, render (input, p, a).texture), "    another seed gives another texture", 1.0);

        // Starting the transport twice on the same instance
        const auto engine = std::make_unique<HazeEngine>();
        engine->setSeed (5);
        engine->prepare (sr);
        RenderSettings playing, stopped;
        playing.transport = { true, true, beatBpm };
        stopped.transport = { true, false, beatBpm };
        const auto one = render (*engine, input, p, playing);
        render (*engine, Stereo ((int) sr / 4), p, stopped);
        const auto two = render (*engine, input, p, playing);
        double difference = 0.0;
        for (auto i = (size_t) (sr * 0.1); i < one.texture.left.size(); ++i)
            difference = std::max (difference, (double) std::abs (one.texture.left[i] - two.texture.left[i]));
        check (difference < 1.0e-6, "    second transport start repeats the first (max difference)", difference);
    }

    void testMono()
    {
        auto input = beat (sr, 6.0);
        const auto engine = std::make_unique<HazeEngine>();
        engine->prepare (sr);
        HazeParameters p;
        auto mono = input.left;
        for (int i = 0; i < input.size(); i += 512)
            engine->process (mono.data() + i, nullptr, std::min (512, input.size() - i), p, {});
        double sum = 0.0;
        for (size_t i = 0; i < mono.size(); ++i)
            sum += std::abs (mono[i] - input.left[i]);
        check (std::isfinite (sum) && sum > 0.0, "    mono works (summed texture)", sum);
    }

    void testBrokenInput()
    {
        auto input = beat (sr, 6.0);
        for (int i = 0; i < 100; ++i)
        {
            input.left[(size_t) (sr * 2.0) + (size_t) i]  = i % 2 == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
            input.right[(size_t) (sr * 2.0) + (size_t) i] = 1.0e30f;
        }
        const auto texture = render (input, {}).texture;
        auto finite = true;
        for (size_t i = 0; i < texture.left.size(); ++i)
            finite = finite && std::isfinite (texture.left[i]) && std::isfinite (texture.right[i]);
        const auto level = db (power (texture, sr, 3.0, 6.0));
        check (finite && level > -80.0f && level < -20.0f, "    NaN and infinity in the input do no lasting harm (dBFS after)", level);
    }

    //==============================================================================
    void testPresets (double rate)
    {
        const auto input = beat (rate, 7.0);
        const auto beatPeak = peak (input);
        const auto beatLoudness = loudness (input, rate);
        int bad = 0;
        float loudest = -200.0f, quietest = 200.0f;

        for (const auto& preset : FactoryPresets::all)
        {
            for (const auto blockSize : { 32, 512, 2048 })
            {
                RenderSettings settings;
                settings.sampleRate = rate;
                settings.blockSize = blockSize;
                const auto out = render (input, preset.toParameters(), settings);

                auto finite = true;
                for (size_t i = 0; i < out.mix.left.size(); ++i)
                    finite = finite && std::isfinite (out.mix.left[i]) && std::isfinite (out.mix.right[i]);

                const auto level = loudness (out.texture, rate, 1.0) - beatLoudness;
                const auto texturePeak = peak (out.texture);
                loudest = std::max (loudest, level);
                quietest = std::min (quietest, level);

                if (! finite || level < -55.0f || level > -10.0f || texturePeak > 0.5f * beatPeak + 1.0e-5f || peak (out.mix) >= 1.0f)
                {
                    ++bad;
                    std::printf ("      %s @ %d: finite %d, level %.1f dB, texture peak %.3f, mix peak %.3f\n",
                                 preset.name, blockSize, (int) finite, level, texturePeak, peak (out.mix));
                }
            }
        }

        check (bad == 0, "10. all presets at " + juce::String (rate) + " Hz, blocks 32/512/2048: bad renders", bad);
        check (true, "    quietest texture relative to the beat (dB)", quietest);
        check (true, "    loudest texture relative to the beat (dB)", loudest);
    }

    void printLevels()
    {
        // Paste the output into levelTable in MaterialGenerator.cpp
        for (int type = 0; type < HazeParameters::numMaterials; ++type)
        {
            std::printf ("        {");
            for (const auto density : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                double total = 0.0;
                for (std::uint32_t seed = 1; seed <= 8; ++seed)
                    total += std::pow (10.0, 0.1 * loudness (renderMaterial (type, density, 30.0, sr, false, 0.0f, 0.0f, seed), sr));
                std::printf (" %.1ff%s", -20.0f - db (total / 8.0), density < 1.0f ? "," : "");
            }
            std::printf (" }, // %s\n", materialNames[type]);
        }
    }

    void measureCpu()
    {
        constexpr double seconds = 8.0;
        const auto input = beat (sr, seconds);
        double worst = 0.0, total = 0.0;
        const char* worstName = "";

        for (const auto& preset : FactoryPresets::all)
        {
            // The best of three runs, so that other programs disturb the result as little as possible
            auto load = 1.0e9;
            for (int run = 0; run < 3; ++run)
            {
                const auto engine = std::make_unique<HazeEngine>();
                engine->prepare (sr);
                auto s = input;
                const auto p = preset.toParameters();
                const auto start = juce::Time::getHighResolutionTicks();
                for (int i = 0; i + 512 <= s.size(); i += 512)
                    engine->process (s.left.data() + i, s.right.data() + i, 512, p, {});
                load = std::min (load, 100.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / seconds);
            }

            total += load;
            if (load > worst)
            {
                worst = load;
                worstName = preset.name;
            }
        }

        std::printf ("CPU at 48 kHz / 512: average %.2f %% of one core, worst %.2f %% (%s)\n",
                     total / (double) FactoryPresets::all.size(), worst, worstName);
    }

   #include "PluginTests.inl"
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const juce::ScopedNoDenormals noDenormals;
    const juce::StringArray arguments (argv + 1, argc - 1);

    if (arguments.contains ("--levels")) { printLevels(); return 0; }
    if (arguments.contains ("--cpu"))    { measureCpu(); return 0; }

    const auto wants = [&arguments] (const char* group) { return arguments.isEmpty() || arguments.contains (group); };

    if (wants ("gaps"))
    {
        testDryPath();
        testGaps();
        testBands();
        testLowCut();
        testKick();
        testDecay();
        testHoldAndTransport();
        testSafetyCap();
        testReproducible();
        testMono();
        testBrokenInput();
    }

    if (wants ("materials"))  testRepetition();
    if (wants ("levels"))     { testLevels(); testMaterialTable(); }
    if (wants ("presets44"))  testPresets (44100.0);
    if (wants ("presets48"))  testPresets (48000.0);
    if (wants ("presets96"))  testPresets (96000.0);
    if (wants ("plugin"))     testPlugin();

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
