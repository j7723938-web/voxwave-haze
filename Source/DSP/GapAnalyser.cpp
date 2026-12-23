#include "GapAnalyser.h"

using namespace haze;

namespace
{
    constexpr float hitAttack = 0.003f, hitHold = 0.012f, hitRelease = 0.12f, hitRetrigger = 0.07f;
}

//==============================================================================
void GapAnalyser::Crossover::prepare (double frequency, double sampleRate) noexcept
{
    const auto r2 = juce::MathConstants<double>::sqrt2;
    const auto w = std::tan (juce::MathConstants<double>::pi * std::min (frequency, sampleRate * 0.45) / sampleRate);
    g   = Vec::expand ((float) w);
    h   = Vec::expand ((float) (1.0 / (1.0 + r2 * w + w * w)));
    r2g = Vec::expand ((float) (r2 + w));
    reset();
}

void GapAnalyser::Crossover::reset() noexcept
{
    s1 = s2 = s3 = s4 = Vec::expand (0.0f);
}

void GapAnalyser::Crossover::split (Vec x, Vec& low, Vec& high) noexcept
{
    const auto r2 = Vec::expand (juce::MathConstants<float>::sqrt2);

    const auto yH = (x - r2g * s1 - s2) * h;
    const auto yB = g * yH + s1;
    s1 = g * yH + yB;
    const auto yL = g * yB + s2;
    s2 = g * yB + yL;

    const auto yH2 = (yL - r2g * s3 - s4) * h;
    const auto yB2 = g * yH2 + s3;
    s3 = g * yH2 + yB2;
    const auto yL2 = g * yB2 + s4;
    s4 = g * yB2 + yL2;

    low  = yL2;
    high = yL - r2 * yB + yH - yL2;
}

GapAnalyser::Vec GapAnalyser::Crossover::allpass (Vec x) noexcept
{
    const auto yH = (x - r2g * s1 - s2) * h;
    const auto yB = g * yH + s1;
    s1 = g * yH + yB;
    const auto yL = g * yB + s2;
    s2 = g * yB + yL;
    return yL - Vec::expand (juce::MathConstants<float>::sqrt2) * yB + yH;
}

//==============================================================================
void GapAnalyser::prepare (double sampleRate, int chunkSize)
{
    rate = (float) sampleRate;
    dt = (float) chunkSize / rate;
    attack = onePole (1.0f / rate, 0.005f);

    mid.prepare (2500.0, sampleRate);
    lowSplit.prepare (600.0, sampleRate);
    highSplit.prepare (7000.0, sampleRate);
    lowAllpass.prepare (7000.0, sampleRate);
    highAllpass.prepare (600.0, sampleRate);

    for (auto& channel : detectorHighPass)
    {
        channel[0].set (150.0f, 0.5412f, rate);
        channel[1].set (150.0f, 1.3066f, rate);
    }
    kickLowPass.set (150.0f, 0.7071f, rate);

    lowOnset.fastDecay  = std::exp (-dt / 0.030f);
    highOnset.fastDecay = std::exp (-dt / 0.012f);
    lowOnset.slowRise = highOnset.slowRise = onePole (dt, 0.045f);

    reset();
}

void GapAnalyser::reset() noexcept
{
    for (auto* c : { &mid, &lowSplit, &highSplit, &lowAllpass, &highAllpass })
        c->reset();

    for (auto& channel : detectorHighPass)
        for (auto& f : channel)
            f.reset();

    kickLowPass.reset();
    envelope.fill (0.0f);
    reference.fill (0.0f);
    referenceSeconds.fill (0.0f);
    occupancy.fill (0.0f);
    duckDb.fill (0.0f);

    for (auto& g : gains)
        g.snap (1.0f);

    lowOnset.fast = lowOnset.slow = highOnset.fast = highOnset.slow = 0.0f;
    echoLevel = hitLevel = hitStart = 0.0f;
    hitSeconds = 1.0f;
    onsetInChunk = false;
}

//==============================================================================
bool GapAnalyser::OnsetDetector::process (float peak, float threshold) noexcept
{
    fast = std::max (peak, fast * fastDecay);
    const auto hit = fast > threshold && fast > 2.0f * slow;
    slow = hit ? fast : slow + (fast - slow) * slowRise;
    return hit;
}

void GapAnalyser::updateOnset (float lowPeak, float highPeak, float recentPeak) noexcept
{
    // Quiet hats and notes stay below the threshold, kicks and snares do not
    const auto threshold = std::max (0.004f, 0.25f * recentPeak);
    const auto low = lowOnset.process (lowPeak, threshold), high = highOnset.process (highPeak, threshold);

    hitSeconds += dt;
    onsetInChunk = (low || high) && hitSeconds > hitRetrigger;

    if (onsetInChunk)
    {
        hitSeconds = 0.0f;
        hitStart = hitLevel;
    }

    // The attack already covers this chunk, so the drop starts right away
    if (hitSeconds < hitAttack)
        hitLevel = std::min (1.0f, hitStart + (1.0f - hitStart) * (hitSeconds + dt) / hitAttack);
    else if (hitSeconds < hitAttack + hitHold)
        hitLevel = 1.0f;
    else
        hitLevel = 1.0f - smoothstep ((hitSeconds - hitAttack - hitHold) / hitRelease);
}

//==============================================================================
void GapAnalyser::process (const float* beatL, const float* beatR, float* textureL, float* textureR, int numSamples,
                           const HazeParameters& p, float loudness, float recentPeak) noexcept
{
    jassert (numSamples <= maxChunk);

    alignas (16) float lanes[4];
    float bands[numBands][2][maxChunk];

    // RELEASE is the time an envelope needs to fall by 20 dB
    const auto release = onePole (1.0f / rate, p.releaseMs * 0.001f / 2.303f);
    auto env = envelope;
    float lowPeak = 0.0f, highPeak = 0.0f, energy = 0.0f;

    // 1. Same crossover for beat (lanes 0/1) and texture (lanes 2/3), beat envelopes
    for (int i = 0; i < numSamples; ++i)
    {
        const auto l = detectorHighPass[0][1].high (detectorHighPass[0][0].high (beatL[i]));
        const auto r = detectorHighPass[1][1].high (detectorHighPass[1][0].high (beatR[i]));
        lowPeak  = std::max (lowPeak, std::abs (kickLowPass.low (0.5f * (beatL[i] + beatR[i]))));
        highPeak = std::max (highPeak, std::max (std::abs (l), std::abs (r)));

        energy  += 0.5f * (l * l + r * r);

        lanes[0] = l;
        lanes[1] = r;
        lanes[2] = textureL[i];
        lanes[3] = textureR[i];

        Vec lower, upper, band[numBands];
        mid.split (Vec::fromRawArray (lanes), lower, upper);
        lowSplit.split (lowAllpass.allpass (lower), band[0], band[1]);
        highSplit.split (highAllpass.allpass (upper), band[2], band[3]);

        for (int b = 0; b < numBands; ++b)
        {
            band[b].copyToRawArray (lanes);
            const auto level = std::max (std::abs (lanes[0]), std::abs (lanes[1]));
            auto& e = env[(size_t) b];
            e += (level - e) * (level > e ? attack : release);
            bands[b][0][i] = lanes[2];
            bands[b][1][i] = lanes[3];
        }
    }

    envelope = env;
    echoLevel = std::sqrt (energy / (float) numSamples);
    updateOnset (lowPeak, highPeak, recentPeak);

    // 2. Occupancy: the band now, compared with how loud this band usually is.
    //    Nothing below -60 dBFS counts, and neither does crossover spill far below the beat itself.
    const auto floorLevel = std::max (0.001f, loudness * 0.0056f);
    const auto busyDb = 3.0f - 18.0f * p.sense; // SENSE 50 %: busy from 6 dB below the usual level
    const auto freeDb = busyDb - 12.0f;
    const auto hitDb = -onsetDepthDb * p.duck * hitLevel;
    const auto inv = 1.0f / (float) numSamples;

    for (size_t b = 0; b < (size_t) numBands; ++b)
    {
        const auto e = envelope[b];
        auto busy = 0.0f;

        if (e > floorLevel)
        {
            // The reference learns quickly at first, then settles to about 3 s
            referenceSeconds[b] = std::min (3.0f, referenceSeconds[b] + dt);
            reference[b] += (e * e - reference[b]) * (dt / referenceSeconds[b]);

            const auto ratioDb = gainToDb (e) - 0.5f * gainToDb (reference[b]);
            busy = smoothstep ((ratioDb - freeDb) / (busyDb - freeDb))
                 * smoothstep (gainToDb (e / floorLevel) / 6.0f); // no jump at the floor
        }

        occupancy[b] = busy;

        const auto target = -maxDuckDb * p.duck * busy;
        duckDb[b] += (target - duckDb[b]) * onePole (dt, target < duckDb[b] ? 0.006f : 0.030f);
        gains[b].next (dbToGain (std::min (duckDb[b], hitDb)), 1.0f);
    }

    // 3. Texture bands back together
    for (int i = 0; i < numSamples; ++i)
    {
        float l = 0.0f, r = 0.0f;

        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            const auto g = gains[b].at (i, inv);
            l += bands[b][0][i] * g;
            r += bands[b][1][i] * g;
        }

        textureL[i] = l;
        textureR[i] = r;
    }
}
