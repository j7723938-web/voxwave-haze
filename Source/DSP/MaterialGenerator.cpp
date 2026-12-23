#include "MaterialGenerator.h"

using namespace haze;

namespace
{
    // Correction in dB that brings every material to nominalLevel (K-weighted) at
    // DENSITY 0, 25, 50, 75 and 100 %. Measured with "VoxWaveHazeTests --levels".
    constexpr float levelTable[HazeParameters::numMaterials][5]
    {
        { 18.6f, 16.5f, 14.4f, 12.4f, 10.7f }, // VINYL
        { 7.3f, 7.4f, 7.5f, 7.6f, 7.6f }, // TAPE
        { 10.2f, 8.0f, 5.4f, 3.1f, 1.2f }, // RAIN
        { 9.2f, 7.9f, 6.4f, 4.9f, 3.2f }, // WIND
        { 15.6f, 14.3f, 13.3f, 12.6f, 12.1f }, // FIRE
        { 19.9f, 18.5f, 17.3f, 15.8f, 15.0f }, // ROOM
        { 11.8f, 11.5f, 11.0f, 10.2f, 9.3f }, // STATIC
        { 16.8f, 13.1f, 11.0f, 10.0f, 9.0f }, // CLOTH
        { 25.7f, 20.9f, 17.3f, 15.2f, 12.9f }, // SHAKER
        { 13.4f, 11.0f, 9.8f, 8.9f, 8.4f }, // METAL
        { 11.6f, 9.2f, 7.8f, 6.9f, 6.4f }, // USER
    };
}

void MaterialGenerator::prepare (double newSampleRate, int chunkSize)
{
    sampleRate = (float) newSampleRate;
    dt = (float) chunkSize / sampleRate;
    noiseScale = std::sqrt (sampleRate / 48000.0f); // same noise density in the audible range at every rate

    const auto size = juce::nextPowerOfTwo ((int) (newSampleRate * 0.03));
    wowMask = size - 1;
    for (auto& channel : wowBuffer)
        channel.assign ((size_t) size, 0.0f);

    reset (1);
}

void MaterialGenerator::reset (std::uint32_t seed) noexcept
{
    eventRandom.seed (seed);
    noiseRandom.seed (seed + 0x1000);
    driftRandom.seed (seed + 0x2000);

    for (auto* w : { &moveLevel, &movePan, &moveTone, &wow, &flutter })
        w->reset();

    moveLeft.snap (1.0f);
    moveRight.snap (1.0f);
    moveHigh.snap (1.0f);
    wowDelay.snap (0.0f);
    fade.snap (0.0f);
    trim.snap (0.0f);
    toneState = ageLow1 = ageLow2 = {};
    wowWrite = 0;

    for (auto& channel : wowBuffer)
        std::fill (channel.begin(), channel.end(), 0.0f);

    clearVoices();
}

void MaterialGenerator::clearVoices() noexcept
{
    for (auto& v : pings)        v.active = false;
    for (auto& v : bursts)       v.active = false;
    for (auto& v : sampleGrains) v.active = false;

    for (auto& pair : beds)
        for (auto& f : pair)
            f.reset();

    for (auto& e : events)
        e.remaining = eventRandom.unit() * 0.5f;

    for (auto& d : drift)
        d.reset();

    for (auto& l : levels)
        l.snap (0.0f);

    energy = energyLevel = dropout = dropoutLeft = dropoutDepth = clusterRate = clusterLeft = 0.0f;
}

//==============================================================================
void MaterialGenerator::ping (int offset, float frequency, float decaySeconds, float level, float pan, float sweep) noexcept
{
    for (auto& v : pings)
    {
        if (v.active)
            continue;

        const auto angle = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * twoPi * 0.125f;
        v.active = true;
        v.delay = offset;
        v.re = 1.0f; // the output is the sine part, so every ping starts at zero
        v.im = 0.0f;
        v.frequency = std::min (frequency, sampleRate * 0.42f);
        v.decay = std::exp (-1.0f / (decaySeconds * sampleRate));
        v.sweep = juce::approximatelyEqual (sweep, 0.0f) ? 1.0f : std::exp2 (sweep * dt);
        v.cosine = v.decay * std::cos (twoPi * v.frequency / sampleRate);
        v.sine   = v.decay * std::sin (twoPi * v.frequency / sampleRate);
        v.left  = level * std::cos (angle);
        v.right = level * std::sin (angle);
        return;
    }
}

void MaterialGenerator::burst (int offset, float frequency, float q, float attackSeconds, float decaySeconds, float level, float pan) noexcept
{
    for (auto& v : bursts)
    {
        if (v.active)
            continue;

        const auto angle = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * twoPi * 0.125f;
        v.active = v.rising = true;
        v.delay = offset;
        v.level = 0.0f;
        v.attackStep = 1.0f / std::max (1.0f, attackSeconds * sampleRate);
        v.decay = std::exp (-1.0f / (decaySeconds * sampleRate));
        v.left  = level * std::cos (angle);
        v.right = level * std::sin (angle);
        v.filter.reset();
        v.filter.set (frequency, q, sampleRate);
        return;
    }
}

void MaterialGenerator::renderVoices (float* l, float* r, int n) noexcept
{
    for (auto& v : pings)
    {
        if (! v.active)
            continue;

        if (! juce::exactlyEqual (v.sweep, 1.0f))
        {
            v.frequency = juce::jlimit (40.0f, sampleRate * 0.42f, v.frequency * v.sweep);
            v.cosine = v.decay * std::cos (twoPi * v.frequency / sampleRate);
            v.sine   = v.decay * std::sin (twoPi * v.frequency / sampleRate);
        }

        for (int i = v.delay; i < n; ++i)
        {
            l[i] += v.im * v.left;
            r[i] += v.im * v.right;
            const auto re = v.re * v.cosine - v.im * v.sine;
            v.im = v.re * v.sine + v.im * v.cosine;
            v.re = re;
        }

        v.delay = 0;
        v.active = v.re * v.re + v.im * v.im > 1.0e-7f;
    }

    for (auto& v : bursts)
    {
        if (! v.active)
            continue;

        for (int i = v.delay; i < n; ++i)
        {
            if (v.rising)
            {
                v.level += v.attackStep;
                v.rising = v.level < 1.0f;
            }
            else
            {
                v.level *= v.decay;
            }

            const auto x = v.filter.band (noise() * v.level);
            l[i] += x * v.left;
            r[i] += x * v.right;
        }

        v.delay = 0;
        v.active = v.rising || v.level > 3.0e-4f;
    }
}

//==============================================================================
void MaterialGenerator::renderVinyl (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;
    const auto busy = std::exp (0.9f * drift[0].tick (driftRandom, dt, 1.3f));

    // Crackle: tiny ticks with a wide spread of size and tone
    events[0].run (rnd, (5.0f + 70.0f * d * d) * busy, n, sampleRate, [&] (int at)
    {
        const auto level = 0.16f * std::exp (0.75f * rnd.gauss());
        if (rnd.chance (0.5f))
            ping (at, rnd.logRange (1200.0f, 7500.0f), rnd.logRange (0.00015f, 0.0012f), level, 0.7f * rnd.bipolar());
        else
            burst (at, rnd.logRange (900.0f, 6500.0f), 0.8f, 0.00005f, rnd.logRange (0.0002f, 0.0015f), level * 1.5f, 0.7f * rnd.bipolar());
    });

    // Pops: rarer, lower, bigger
    events[1].run (rnd, 0.35f + 2.2f * d, n, sampleRate, [&] (int at)
    {
        const auto level = 0.35f * std::exp (0.5f * rnd.gauss()), pan = 0.4f * rnd.bipolar();
        ping (at, rnd.logRange (280.0f, 1100.0f), rnd.logRange (0.0012f, 0.005f), level, pan);
        burst (at, rnd.logRange (1500.0f, 4000.0f), 0.7f, 0.00005f, 0.0008f, level, pan);
    });

    levels[0].next (0.030f * (1.0f + 0.35f * drift[1].tick (driftRandom, dt, 2.5f)), 0.1f);
    beds[0][0].set (4200.0f, 0.6f, sampleRate);
    beds[1][0].set (500.0f, 0.6f, sampleRate);
    beds[2][0].set (70.0f, 0.7f, sampleRate);

    const auto inv = 1.0f / (float) n;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        for (auto* bed : { &beds[0], &beds[1], &beds[2] })
            (*bed)[ch].copyCoefficients ((*bed)[0]);

        auto* out = ch == 0 ? l : r;
        for (int i = 0; i < n; ++i)
        {
            const auto x = noise();
            out[i] += beds[1][ch].high (beds[0][ch].low (x)) * levels[0].at (i, inv) + 0.05f * beds[2][ch].low (x);
        }
    }
}

void MaterialGenerator::renderTape (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;

    // Dropouts: the oxide is missing for a moment
    events[0].run (rnd, 0.25f + 1.6f * d, n, sampleRate, [&] (int)
    {
        dropoutLeft = rnd.logRange (0.025f, 0.16f);
        dropoutDepth = rnd.range (0.45f, 0.92f);
    });
    dropoutLeft -= dt;
    dropout += ((dropoutLeft > 0.0f ? dropoutDepth : 0.0f) - dropout) * onePole (dt, 0.012f);

    // Fine, uneven grain of the tape itself
    const auto grain = 0.35f * drift[1].tick (driftRandom, dt, 0.05f) + 0.3f * drift[0].tick (driftRandom, dt, 1.8f);
    levels[0].next (0.12f * (1.0f + (0.4f + 0.6f * d) * grain) * (1.0f - dropout), 0.5f);

    beds[0][0].set (1100.0f, 0.55f, sampleRate);
    beds[1][0].set (7600.0f + 1500.0f * drift[2].tick (driftRandom, dt, 2.2f), 0.6f, sampleRate);

    const auto inv = 1.0f / (float) n;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        beds[0][ch].copyCoefficients (beds[0][0]);
        beds[1][ch].copyCoefficients (beds[1][0]);

        auto* out = ch == 0 ? l : r;
        for (int i = 0; i < n; ++i)
        {
            const auto x = noise();
            const auto hiss = beds[0][ch].process (x);
            out[i] += beds[1][ch].low (hiss.high + 0.35f * hiss.low) * levels[0].at (i, inv);
        }
    }
}

void MaterialGenerator::renderRain (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;
    const auto shower = std::exp (0.5f * drift[0].tick (driftRandom, dt, 1.6f));

    events[0].run (rnd, (30.0f + 260.0f * d * d) * shower, n, sampleRate, [&] (int at)
    {
        const auto f = rnd.logRange (1300.0f, 6500.0f);
        ping (at, f, rnd.logRange (0.0012f, 0.006f), 0.11f * std::exp (0.65f * rnd.gauss()), rnd.bipolar(), rnd.range (0.0f, 25.0f));
    });

    // Bigger drops close by
    events[1].run (rnd, 1.0f + 7.0f * d, n, sampleRate, [&] (int at)
    {
        const auto level = 0.28f * std::exp (0.5f * rnd.gauss()), pan = 0.8f * rnd.bipolar();
        ping (at, rnd.logRange (450.0f, 1500.0f), rnd.logRange (0.004f, 0.016f), level, pan, rnd.range (8.0f, 30.0f));
        burst (at, rnd.logRange (2500.0f, 6000.0f), 0.8f, 0.0002f, 0.002f, level * 0.8f, pan);
    });

    levels[0].next (0.036f * shower, 0.1f);
    beds[0][0].set (900.0f, 0.6f, sampleRate);
    beds[1][0].set (5200.0f + 1500.0f * drift[1].tick (driftRandom, dt, 2.0f), 0.6f, sampleRate);

    const auto inv = 1.0f / (float) n;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        beds[0][ch].copyCoefficients (beds[0][0]);
        beds[1][ch].copyCoefficients (beds[1][0]);

        auto* out = ch == 0 ? l : r;
        for (int i = 0; i < n; ++i)
            out[i] += beds[1][ch].low (beds[0][ch].high (noise())) * levels[0].at (i, inv);
    }
}

void MaterialGenerator::renderWind (float* l, float* r, int n, float d) noexcept
{
    // Three band-passes that wander on their own; DENSITY adds gusts and the upper voices
    const auto gust = drift[0].tick (driftRandom, dt, 1.1f);
    const float centre[] { 420.0f, 1050.0f, 2700.0f }, q[] { 1.6f, 2.6f, 2.2f }, base[] { 0.34f, 0.20f, 0.10f };

    for (size_t v = 0; v < 3; ++v)
    {
        const auto wander = drift[1 + v].tick (driftRandom, dt, 0.8f + 0.35f * (float) v);
        const auto level = base[v] * std::exp ((0.6f + 0.9f * d) * (0.8f * gust + 0.7f * drift[4].value * (v == 1 ? 1.0f : -0.4f)));
        levels[v].next (level * (v == 0 ? 1.0f : 0.35f + 0.65f * d), 0.1f);

        for (size_t ch = 0; ch < 2; ++ch)
            beds[v][ch].set (centre[v] * std::exp2 (0.85f * wander + (ch == 0 ? -0.06f : 0.06f)), q[v], sampleRate);
    }
    drift[4].tick (driftRandom, dt, 0.7f);

    const auto inv = 1.0f / (float) n;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        auto* out = ch == 0 ? l : r;
        for (int i = 0; i < n; ++i)
        {
            const auto x = noise();
            out[i] += beds[0][ch].band (x) * levels[0].at (i, inv) + beds[1][ch].band (x) * levels[1].at (i, inv)
                    + beds[2][ch].band (x) * levels[2].at (i, inv);
        }
    }
}

void MaterialGenerator::renderFire (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;

    // Crackle comes in bursts of very different length and speed
    events[0].run (rnd, 0.8f + 3.2f * d, n, sampleRate, [&] (int)
    {
        clusterLeft = rnd.logRange (0.03f, 0.35f);
        clusterRate = rnd.logRange (25.0f, 160.0f);
    });
    clusterLeft -= dt;

    events[1].run (rnd, clusterLeft > 0.0f ? clusterRate : 2.0f + 5.0f * d, n, sampleRate, [&] (int at)
    {
        burst (at, rnd.logRange (900.0f, 5500.0f), rnd.range (0.7f, 2.0f), 0.0001f, rnd.logRange (0.0004f, 0.004f),
               0.34f * std::exp (0.7f * rnd.gauss()), 0.8f * rnd.bipolar());
    });

    // Snaps
    events[2].run (rnd, 0.25f + 1.0f * d, n, sampleRate, [&] (int at)
    {
        const auto level = 0.7f * std::exp (0.4f * rnd.gauss()), pan = 0.6f * rnd.bipolar();
        burst (at, rnd.logRange (1400.0f, 3200.0f), 0.9f, 0.0001f, rnd.logRange (0.003f, 0.010f), level, pan);
        ping (at, rnd.logRange (500.0f, 1300.0f), 0.003f, level * 0.5f, pan);
    });

    // Low flutter of the flames
    const auto flutterLevel = 0.5f + 0.9f * std::abs (drift[0].tick (driftRandom, dt, 0.11f));
    levels[0].next (0.11f * flutterLevel * (1.0f + 0.5f * drift[1].tick (driftRandom, dt, 1.4f)), 0.3f);
    beds[0][0].set (360.0f * std::exp2 (0.5f * drift[1].value), 0.8f, sampleRate);

    const auto inv = 1.0f / (float) n;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        beds[0][ch].copyCoefficients (beds[0][0]);
        auto* out = ch == 0 ? l : r;
        for (int i = 0; i < n; ++i)
            out[i] += beds[0][ch].band (noise()) * levels[0].at (i, inv);
    }
}

void MaterialGenerator::renderRoom (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;

    // Dull knocks somewhere else in the house
    events[0].run (rnd, 0.15f + 0.7f * d, n, sampleRate, [&] (int at)
    {
        const auto pan = 0.8f * rnd.bipolar(), level = 0.20f * std::exp (0.4f * rnd.gauss());
        const auto f = rnd.logRange (190.0f, 420.0f);
        ping (at, f, rnd.range (0.018f, 0.045f), level, pan, -4.0f);
        ping (at, f * rnd.range (1.6f, 2.4f), 0.014f, level * 0.45f, pan);
        burst (at, 600.0f, 0.7f, 0.002f, 0.018f, level * 0.8f, pan);
    });

    // Movement: soft, slow rustles
    events[1].run (rnd, 0.3f + 2.0f * d, n, sampleRate, [&] (int at)
    {
        burst (at, rnd.logRange (450.0f, 1900.0f), 0.8f, rnd.range (0.03f, 0.16f), rnd.logRange (0.04f, 0.2f),
               0.10f * std::exp (0.5f * rnd.gauss()), 0.9f * rnd.bipolar());
    });

    levels[0].next (0.075f * (1.0f + 0.4f * drift[0].tick (driftRandom, dt, 1.9f)), 0.1f);
    beds[0][0].set (170.0f, 0.6f, sampleRate);
    beds[1][0].set (950.0f * std::exp2 (0.5f * drift[1].tick (driftRandom, dt, 2.3f)), 0.55f, sampleRate);

    const auto inv = 1.0f / (float) n;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        beds[0][ch].copyCoefficients (beds[0][0]);
        beds[1][ch].copyCoefficients (beds[1][0]);

        auto* out = ch == 0 ? l : r;
        for (int i = 0; i < n; ++i)
            out[i] += beds[1][ch].low (beds[0][ch].high (noise())) * levels[0].at (i, inv);
    }
}

void MaterialGenerator::renderStatic (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;

    // The signal fades in and out as if the dial was never quite right
    const auto reception = std::exp (1.0f * drift[0].tick (driftRandom, dt, 0.45f) + 0.5f * drift[1].tick (driftRandom, dt, 0.07f));
    levels[0].next (0.055f * reception, 0.4f);

    events[0].run (rnd, 0.12f + 0.9f * d, n, sampleRate, [&] (int at)
    {
        ping (at, rnd.logRange (500.0f, 3200.0f), rnd.logRange (0.02f, 0.08f), rnd.range (0.05f, 0.13f), 0.5f * rnd.bipolar(),
              rnd.range (6.0f, 22.0f) * (rnd.chance (0.5f) ? 1.0f : -1.0f));
    });

    events[1].run (rnd, (4.0f + 55.0f * d * d) * std::exp (1.1f * drift[2].tick (driftRandom, dt, 0.6f)), n, sampleRate, [&] (int at)
    {
        burst (at, rnd.logRange (1300.0f, 6000.0f), 0.9f, 0.00005f, rnd.logRange (0.0003f, 0.003f),
               0.26f * std::exp (0.6f * rnd.gauss()), 0.6f * rnd.bipolar());
    });

    const auto tuning = std::exp2 (0.9f * drift[3].tick (driftRandom, dt, 0.9f));
    beds[0][0].set (2100.0f * tuning, 0.75f, sampleRate);

    const auto inv = 1.0f / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const auto common = noise(), side = noise(); // a radio is mostly mono
        const auto g = levels[0].at (i, inv);
        beds[0][1].copyCoefficients (beds[0][0]);
        l[i] += beds[0][0].band (common + 0.5f * side) * g;
        r[i] += beds[0][1].band (common - 0.5f * side) * g;
    }
}

void MaterialGenerator::renderCloth (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;
    const auto activity = std::exp (0.8f * drift[0].tick (driftRandom, dt, 0.9f));

    events[0].run (rnd, (1.5f + 8.0f * d) * activity, n, sampleRate, [&] (int at)
    {
        burst (at, rnd.logRange (1100.0f, 5500.0f), rnd.range (0.5f, 1.0f), rnd.logRange (0.008f, 0.06f), rnd.logRange (0.015f, 0.09f),
               0.20f * std::exp (0.5f * rnd.gauss()), 0.8f * rnd.bipolar());
    });

    // Fibres catching on each other
    events[1].run (rnd, (10.0f + 60.0f * d) * activity, n, sampleRate, [&] (int at)
    {
        burst (at, rnd.logRange (2000.0f, 7000.0f), 0.8f, 0.0008f, rnd.logRange (0.001f, 0.005f),
               0.08f * std::exp (0.6f * rnd.gauss()), 0.8f * rnd.bipolar());
    });

    juce::ignoreUnused (l, r);
}

void MaterialGenerator::renderShaker (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;

    // Particle model: a shake adds energy, colliding grains turn it into short noise
    events[0].run (rnd, 1.6f + 4.5f * d, n, sampleRate, [&] (int) { energy = std::min (2.0f, energy + 0.8f * rnd.logRange (0.25f, 1.3f)); });
    energyLevel += (energy - energyLevel) * onePole (dt, 0.018f);
    energy *= std::exp (-dt / 0.075f);

    events[1].run (rnd, 1.0f + (260.0f + 500.0f * d) * energyLevel, n, sampleRate, [&] (int at)
    {
        burst (at, rnd.logRange (3300.0f, 7800.0f), rnd.range (1.2f, 2.6f), 0.0002f, rnd.logRange (0.0012f, 0.005f),
               0.24f * (0.15f + energyLevel) * std::exp (0.4f * rnd.gauss()), 0.55f * rnd.bipolar());
    });

    juce::ignoreUnused (l, r);
}

void MaterialGenerator::renderMetal (float* l, float* r, int n, float d) noexcept
{
    auto& rnd = eventRandom;

    // Keys and coins: short groups of ticks, each with a few inharmonic partials
    events[0].run (rnd, 0.7f + 2.6f * d, n, sampleRate, [&] (int)
    {
        clusterLeft = rnd.logRange (0.03f, 0.30f);
        clusterRate = rnd.logRange (12.0f, 45.0f);
    });
    clusterLeft -= dt;

    events[1].run (rnd, clusterLeft > 0.0f ? clusterRate : 0.4f, n, sampleRate, [&] (int at)
    {
        const auto base = rnd.logRange (1900.0f, 4200.0f), pan = 0.9f * rnd.bipolar();
        const auto level = 0.15f * std::exp (0.6f * rnd.gauss()), decay = rnd.logRange (0.008f, 0.045f);
        const float ratios[] { 1.0f, 1.58f, 2.24f, 2.91f };

        for (const auto ratio : ratios)
            ping (at, base * ratio * rnd.range (0.96f, 1.04f), decay / std::sqrt (ratio), level * rnd.range (0.3f, 1.0f) / ratio, pan);

        burst (at, 6500.0f, 0.8f, 0.00005f, 0.0008f, level * 0.7f, pan);
    });

    juce::ignoreUnused (l, r);
}

void MaterialGenerator::renderUser (float* l, float* r, int n, float d) noexcept
{
    const auto* sample = sampleSlot.get();
    if (sample == nullptr || sample->audio.getNumSamples() < 64)
        return;

    auto& rnd = eventRandom;
    const auto total = sample->audio.getNumSamples();
    const auto step = sample->sampleRate / (double) sampleRate;

    events[0].run (rnd, 2.2f + 9.0f * d, n, sampleRate, [&] (int at)
    {
        const auto seconds = rnd.logRange (0.12f, 0.75f - 0.3f * d);
        const auto level = std::exp (0.35f * rnd.gauss()) * 0.7f, pan = 0.7f * rnd.bipolar(), place = rnd.unit();

        for (auto& g : sampleGrains)
        {
            if (g.active)
                continue;

            g.length = juce::jmin ((int) (seconds * sampleRate), (int) ((double) (total - 4) / step));
            g.position = (double) place * std::max (0.0, (double) (total - 3) - (double) g.length * step);
            g.active = g.length > 32;
            g.age = 0;
            g.delay = at;
            g.left  = level * std::min (1.0f, 1.0f - pan);
            g.right = level * std::min (1.0f, 1.0f + pan);
            break;
        }
    });

    const auto* sl = sample->audio.getReadPointer (0);
    const auto* sr = sample->audio.getReadPointer (1);

    for (auto& g : sampleGrains)
    {
        if (! g.active)
            continue;

        const auto edge = 1.0f / (0.3f * (float) g.length);
        const auto end = std::min (n, g.delay + g.length - g.age);

        for (int i = g.delay; i < end; ++i, ++g.age)
        {
            const auto w = smoothstep (std::min ((float) g.age, (float) (g.length - g.age)) * edge);
            const auto index = juce::jlimit (0, total - 2, (int) g.position);
            const auto fraction = (float) (g.position - (double) index);
            l[i] += (sl[index] + fraction * (sl[index + 1] - sl[index])) * w * g.left;
            r[i] += (sr[index] + fraction * (sr[index + 1] - sr[index])) * w * g.right;
            g.position += step;
        }

        g.delay = 0;
        if (g.age >= g.length)
            g.active = false;
    }
}

//==============================================================================
void MaterialGenerator::applyMove (float* l, float* r, int n, float move) noexcept
{
    const auto level = dbToGain (move * (7.0f * moveLevel.tick (driftRandom, dt, 1.7f) - 1.0f));
    const auto pan = 0.75f * move * movePan.tick (driftRandom, dt, 2.1f);
    const auto high = dbToGain (move * 9.0f * moveTone.tick (driftRandom, dt, 1.5f));

    moveLeft.next  (level * std::sqrt (1.0f - pan), 0.2f);
    moveRight.next (level * std::sqrt (1.0f + pan), 0.2f);
    moveHigh.next  (high, 0.2f);

    const auto inv = 1.0f / (float) n, c = 1.0f - std::exp (-twoPi * 1800.0f / sampleRate);
    for (int i = 0; i < n; ++i)
    {
        const auto h = moveHigh.at (i, inv);
        toneState[0] += (l[i] - toneState[0]) * c;
        toneState[1] += (r[i] - toneState[1]) * c;
        l[i] = (toneState[0] + (l[i] - toneState[0]) * h) * moveLeft.at (i, inv);
        r[i] = (toneState[1] + (r[i] - toneState[1]) * h) * moveRight.at (i, inv);
    }
}

void MaterialGenerator::applyAge (float* l, float* r, int n, float age) noexcept
{
    // Wow and flutter through a short, randomly drifting delay
    const auto depth = age * age;
    const auto slow = wow.tick (driftRandom, dt, 0.45f), fast = flutter.tick (driftRandom, dt, 0.035f);
    wowDelay.next (sampleRate * depth * (0.006f + 0.0045f * slow + 0.00016f * fast), 0.3f);

    const auto cutoff = 17000.0f * std::pow (0.17f, age);
    const auto c = 1.0f - std::exp (-twoPi * std::min (cutoff, sampleRate * 0.4f) / sampleRate);
    const auto drive = 1.0f + 5.0f * age, inv = 1.0f / (float) n;
    float* channels[] { l, r };

    for (size_t ch = 0; ch < 2; ++ch)
    {
        auto* x = channels[ch];
        auto& buffer = wowBuffer[ch];

        for (int i = 0; i < n; ++i)
        {
            const auto write = wowWrite + i;
            buffer[(size_t) (write & wowMask)] = x[i];

            const auto delay = std::max (0.0f, wowDelay.at (i, inv));
            const auto whole = (int) delay;
            const auto fraction = delay - (float) whole;
            const auto a = buffer[(size_t) ((write - whole) & wowMask)], b = buffer[(size_t) ((write - whole - 1) & wowMask)];
            auto y = a + fraction * (b - a);

            const auto driven = y * drive;
            y = driven / (1.0f + std::abs (driven) * 0.35f * age) / drive;

            ageLow1[ch] += (y - ageLow1[ch]) * c;
            ageLow2[ch] += (ageLow1[ch] - ageLow2[ch]) * c;
            x[i] = ageLow2[ch];
        }
    }

    wowWrite = (wowWrite + n) & wowMask;
}

//==============================================================================
void MaterialGenerator::render (float* l, float* r, int n, const HazeParameters& p) noexcept
{
    juce::FloatVectorOperations::clear (l, n);
    juce::FloatVectorOperations::clear (r, n);

    // A new material or sample fades in only after the old one has faded out
    const auto wanted = juce::jlimit (0, (int) HazeParameters::numMaterials - 1, p.material);
    const auto sampleWaiting = sampleSlot.hasIncoming();

    if ((wanted != current || sampleWaiting) && fade.isZero())
    {
        if (sampleWaiting)
            sampleSlot.swap();

        current = wanted;
        clearVoices();
        trim.snap (0.0f);
    }

    const auto d = juce::jlimit (0.0f, 1.0f, p.density);

    switch (current)
    {
        case HazeParameters::vinyl:       renderVinyl  (l, r, n, d); break;
        case HazeParameters::tape:        renderTape   (l, r, n, d); break;
        case HazeParameters::rain:        renderRain   (l, r, n, d); break;
        case HazeParameters::wind:        renderWind   (l, r, n, d); break;
        case HazeParameters::fire:        renderFire   (l, r, n, d); break;
        case HazeParameters::room:        renderRoom   (l, r, n, d); break;
        case HazeParameters::staticNoise: renderStatic (l, r, n, d); break;
        case HazeParameters::cloth:       renderCloth  (l, r, n, d); break;
        case HazeParameters::shaker:      renderShaker (l, r, n, d); break;
        case HazeParameters::metal:       renderMetal  (l, r, n, d); break;
        case HazeParameters::user:        renderUser   (l, r, n, d); break;
        default: break;
    }

    renderVoices (l, r, n);

    auto correction = 1.0f;
    if (useLevelTable)
    {
        const auto position = d * 4.0f;
        const auto index = juce::jmin (3, (int) position);
        const auto* row = levelTable[current];
        correction = dbToGain (row[index] + (position - (float) index) * (row[index + 1] - row[index]));
    }

    if (trim.isZero())
        trim.snap (correction);
    trim.next (correction, 0.05f);
    fade.next (wanted == current && ! sampleSlot.hasIncoming() ? 1.0f : 0.0f, onePole (dt, 0.004f));

    const auto inv = 1.0f / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const auto g = trim.at (i, inv);
        l[i] *= g;
        r[i] *= g;
    }

    applyMove (l, r, n, juce::jlimit (0.0f, 1.0f, p.move));
    applyAge (l, r, n, juce::jlimit (0.0f, 1.0f, p.age));

    for (int i = 0; i < n; ++i)
    {
        const auto g = fade.at (i, inv);
        l[i] *= g;
        r[i] *= g;
    }
}
