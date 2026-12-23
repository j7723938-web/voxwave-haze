#include "SpaceProcessor.h"

using namespace haze;

namespace
{
    constexpr float lineMs[SpaceProcessor::numLines] { 29.7f, 37.1f, 41.3f, 47.9f, 55.3f, 63.7f, 73.1f, 84.7f };
    constexpr float diffuserMs[2][3] { { 4.7f, 7.9f, 12.7f }, { 5.3f, 8.6f, 11.9f } };
    constexpr float modulationMs = 0.22f;
}

void SpaceProcessor::prepare (double newSampleRate, int chunkSize)
{
    sampleRate = (float) newSampleRate;
    dt = (float) chunkSize / sampleRate;

    const auto delaySize = juce::nextPowerOfTwo ((int) (newSampleRate * (maxDelaySeconds + 0.05)));
    delayMask = delaySize - 1;
    for (auto& channel : delayBuffer)
        channel.assign ((size_t) delaySize, 0.0f);

    const auto lineSize = juce::nextPowerOfTwo ((int) (newSampleRate * 0.16));
    lineMask = lineSize - 1;
    for (auto& line : lines)
        line.buffer.assign ((size_t) lineSize, 0.0f);

    for (size_t ch = 0; ch < 2; ++ch)
    {
        delayLow[ch].set (5500.0f, 0.6f, sampleRate);
        delayHigh[ch].set (180.0f, 0.6f, sampleRate);

        for (size_t i = 0; i < 3; ++i)
            diffusers[ch][i].buffer.assign ((size_t) (diffuserMs[ch][i] * 0.001f * sampleRate) + 1, 0.0f);
    }

    reset (1);
}

void SpaceProcessor::reset (std::uint32_t seed) noexcept
{
    delayWritten = 0; // makes everything already in the delay buffer unreachable
    lineWrite = 0;

    Random random;
    random.seed (seed);

    for (auto& line : lines)
    {
        std::fill (line.buffer.begin(), line.buffer.end(), 0.0f);
        line.damping = 0.0f;
        line.phase = random.unit() * twoPi;
        line.speed = twoPi * random.range (0.13f, 0.61f) * dt;
    }

    for (auto& channel : diffusers)
        for (auto& a : channel)
        {
            std::fill (a.buffer.begin(), a.buffer.end(), 0.0f);
            a.position = 0;
        }

    for (auto* filters : { &delayLow, &delayHigh })
        for (auto& f : *filters)
            f.reset();

    snapNext = true;
}

float SpaceProcessor::getDelaySeconds (const HazeParameters& p, double bpm) noexcept
{
    const auto beats = HazeParameters::delayBeats (p.delayTime);
    return juce::jlimit (0.01f, maxDelaySeconds, beats * 60.0f / (float) std::max (1.0, bpm));
}

double SpaceProcessor::getDecaySeconds (const HazeParameters& p, double bpm) noexcept
{
    const auto fb = juce::jlimit (0.001f, HazeParameters::maxFeedback, p.feedback);
    const auto repeats = 1.0 + 60.0 / (-20.0 * std::log10 ((double) fb));
    return (double) getDelaySeconds (p, bpm) * repeats + (double) getReverbSeconds (p.spaceSize);
}

void SpaceProcessor::process (float* left, float* right, int n, const HazeParameters& p, double bpm) noexcept
{
    const auto amount = juce::jlimit (0.0f, 1.0f, p.space), mix = juce::jlimit (0.0f, 1.0f, p.spaceMix);
    const auto fb = juce::jlimit (0.0f, HazeParameters::maxFeedback, p.feedback);
    const auto size = juce::jlimit (0.0f, 1.0f, p.spaceSize);
    const auto targetDelay = getDelaySeconds (p, bpm) * sampleRate;
    const auto smooth = snapNext ? 1.0f : onePole (dt, 0.03f);

    // Both wet paths are levelled, so more feedback or a bigger room does not mean louder
    const auto wet = std::sin (amount * juce::MathConstants<float>::halfPi * 0.85f);
    dryGain.next    (std::cos (amount * juce::MathConstants<float>::halfPi * 0.85f), smooth);
    delayGain.next  (wet * std::cos (mix * juce::MathConstants<float>::halfPi) * std::sqrt (1.0f - fb * fb), smooth);
    reverbGain.next (wet * std::sin (mix * juce::MathConstants<float>::halfPi), smooth);
    feedbackGain.next (fb, smooth);
    sizeRamp.next (size, snapNext ? 1.0f : onePole (dt, 0.25f));

    if (snapNext)
        delaySamples = targetDelay;

    const auto scale = 0.5f + 1.1f * sizeRamp.end, reverbSeconds = getReverbSeconds (sizeRamp.end);
    auto energy = 0.0f;

    for (size_t k = 0; k < (size_t) numLines; ++k)
    {
        auto& line = lines[k];
        line.phase += line.speed;
        if (line.phase > twoPi)
            line.phase -= twoPi;

        const auto seconds = lineMs[k] * 0.001f * scale;
        const auto gain = std::pow (10.0f, -3.0f * seconds / reverbSeconds);
        line.length.next ((seconds + 0.001f * modulationMs * std::sin (line.phase)) * sampleRate, 1.0f);
        line.feedback.next (gain, 1.0f);
        energy += 1.0f / (1.0f - gain * gain);

        if (snapNext)
        {
            line.length.current = line.length.end;
            line.feedback.current = line.feedback.end;
        }
    }

    if (snapNext)
        for (auto* ramp : { &dryGain, &delayGain, &reverbGain, &feedbackGain, &sizeRamp })
            ramp->current = ramp->end;

    snapNext = false;

    // High frequencies die faster; the factor in front makes up for the energy lost to damping
    const auto reverbLevel = 1.9f / std::sqrt (energy / (float) numLines);
    const auto damping = 1.0f - std::exp (-twoPi * 6500.0f / sampleRate);
    const auto glide = onePole (1.0f / sampleRate, 0.12f);
    const auto inv = 1.0f / (float) n;

    for (int i = 0; i < n; ++i)
    {
        // Delay with partly crossed feedback. The crossing never adds gain, so it always decays.
        delaySamples += (targetDelay - delaySamples) * glide;
        const auto whole = (std::int64_t) delaySamples;
        const auto fraction = delaySamples - (float) whole;
        float echo[2] { 0.0f, 0.0f };

        if (whole + 1 <= delayWritten)
        {
            const auto i0 = (size_t) ((delayWritten - whole) & delayMask), i1 = (size_t) ((delayWritten - whole - 1) & delayMask);
            for (size_t ch = 0; ch < 2; ++ch)
                echo[ch] = delayBuffer[ch][i0] + fraction * (delayBuffer[ch][i1] - delayBuffer[ch][i0]);
        }

        const auto f = feedbackGain.at (i, inv);
        const auto writeIndex = (size_t) (delayWritten & delayMask);
        delayBuffer[0][writeIndex] = left[i]  + f * delayHigh[0].high (delayLow[0].low (0.3f * echo[0] + 0.7f * echo[1]));
        delayBuffer[1][writeIndex] = right[i] + f * delayHigh[1].high (delayLow[1].low (0.3f * echo[1] + 0.7f * echo[0]));
        ++delayWritten;

        // Reverb
        auto inL = 0.8f * left[i] + 0.6f * echo[0], inR = 0.8f * right[i] + 0.6f * echo[1];
        for (size_t a = 0; a < 3; ++a)
        {
            inL = diffusers[0][a].process (inL);
            inR = diffusers[1][a].process (inR);
        }

        float x[numLines];
        for (size_t k = 0; k < (size_t) numLines; ++k)
        {
            auto& line = lines[k];
            const auto delay = line.length.at (i, inv);
            const auto d0 = (int) delay;
            const auto a = line.buffer[(size_t) ((lineWrite - d0) & lineMask)], b = line.buffer[(size_t) ((lineWrite - d0 - 1) & lineMask)];
            line.damping += (a + (delay - (float) d0) * (b - a) - line.damping) * damping;
            x[k] = line.damping * line.feedback.at (i, inv);
        }

        const auto wetL = x[0] - x[2] + x[4] - x[6], wetR = x[1] - x[3] + x[5] - x[7];

        for (int step = 1; step < numLines; step *= 2) // Hadamard matrix, energy-preserving with the factor below
            for (int block = 0; block < numLines; block += step * 2)
                for (int k = block; k < block + step; ++k)
                {
                    const auto a = x[k], b = x[k + step];
                    x[k] = a + b;
                    x[k + step] = a - b;
                }

        for (size_t k = 0; k < (size_t) numLines; ++k)
            lines[k].buffer[(size_t) (lineWrite & lineMask)] = x[k] * 0.35355339f + 0.5f * (k % 2 == 0 ? inL : inR);

        lineWrite = (lineWrite + 1) & lineMask;

        const auto dry = dryGain.at (i, inv), del = delayGain.at (i, inv), rev = reverbGain.at (i, inv) * reverbLevel;
        left[i]  = left[i]  * dry + echo[0] * del + wetL * 0.5f * rev;
        right[i] = right[i] * dry + echo[1] * del + wetR * 0.5f * rev;
    }
}
