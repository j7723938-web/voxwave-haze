#include "EchoGrains.h"

using namespace haze;

void EchoGrains::prepare (double newSampleRate, int)
{
    sampleRate = (float) newSampleRate;

    // Room for the longest memory plus the longest grain an octave up
    const auto size = juce::nextPowerOfTwo ((int) (newSampleRate * (maxMemorySeconds + 1.2)));
    mask = size - 1;

    for (auto* r : { &ring, &softRing })
        for (auto& channel : *r)
            channel.assign ((size_t) size, 0.0f);

    segmentSize = juce::jmax (1, (int) (newSampleRate * 0.01));
    segments.assign ((size_t) (size / segmentSize + 2), {});

    for (size_t ch = 0; ch < 2; ++ch)
    {
        highPass[ch][0].set (200.0f, 0.5412f, sampleRate);
        highPass[ch][1].set (200.0f, 1.3066f, sampleRate);
        antiAlias[ch][0].set (sampleRate * 0.2f, 0.5412f, sampleRate);
        antiAlias[ch][1].set (sampleRate * 0.2f, 1.3066f, sampleRate);
    }

    for (size_t i = 0; i < window.size(); ++i)
        window[i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / (float) (window.size() - 1));

    reset (1);
}

void EchoGrains::reset (std::uint32_t seed) noexcept
{
    // Old audio stays in the ring, but `written` makes it unreachable
    written = 0;
    random.seed (seed);
    untilNext = clusterLeft = usualLevel = 0.0f;

    for (auto& g : grains)
        g.active = false;

    for (auto* filters : { &highPass, &antiAlias })
        for (auto& channel : *filters)
            for (auto& f : channel)
                f.reset();

    std::fill (segments.begin(), segments.end(), Segment());
}

void EchoGrains::write (const float* left, const float* right, int numSamples, float duck, bool onset) noexcept
{
    const float* input[] { left, right };
    const auto gain = 1.0f - 0.8f * duck;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto position = written + i;
        const auto index = (size_t) (position & mask);
        auto level = 0.0f;

        for (size_t ch = 0; ch < 2; ++ch)
        {
            const auto x = highPass[ch][1].high (highPass[ch][0].high (input[ch][i])) * gain;
            ring[ch][index] = x;
            softRing[ch][index] = antiAlias[ch][1].low (antiAlias[ch][0].low (x));
            level = std::max (level, std::abs (x));
        }

        auto& segment = segmentAt (position);
        if (position % segmentSize == 0)
            segment = {};
        segment.level = std::max (segment.level, level);
    }

    if (onset)
        segmentAt (written).onset = true;

    const auto level = segmentAt (written).level;
    usualLevel += (level - usualLevel) * 0.001f;
    written += numSamples;
}

float EchoGrains::rate (std::int64_t start, int length) const noexcept
{
    // High for musical content, low for drum hits and silence
    float level = 0.0f, onsets = 0.0f;
    int count = 0;

    for (auto p = start; p < start + length; p += segmentSize, ++count)
    {
        const auto& s = segmentAt (p);
        level += s.level;
        onsets += s.onset ? 1.0f : 0.0f;
    }

    level /= (float) juce::jmax (1, count);
    return std::min (1.0f, level / (usualLevel + 1.0e-6f)) - 0.6f * std::min (onsets, 3.0f);
}

void EchoGrains::spawn (int offset, const HazeParameters& p, double bpm) noexcept
{
    const auto grain = std::find_if (grains.begin(), grains.end(), [] (const Grain& g) { return ! g.active; });

    // Always draw the same amount of random numbers, whether or not a grain is free
    const auto scatter = p.echoScatter;
    const auto sizeFactor = 1.0f + scatter * 0.5f * random.bipolar();
    const auto pick = random.unit();
    const auto pan = random.bipolar() * (0.25f + 0.75f * scatter);
    const auto levelDb = -10.0f * scatter * random.unit();
    const auto reversed = random.chance (0.3f * scatter);
    const auto skew = 0.5f + 0.3f * scatter * random.bipolar();
    std::array<float, 5> candidates;
    for (auto& c : candidates)
        c = random.unit();

    if (grain == grains.end())
        return;

    auto octave = p.echoPitch - 1; // -1, 0, +1
    if (p.echoPitch == 3)
        octave = pick < 0.6f ? 0 : (pick < 0.8f ? -1 : 1);

    const auto speed = octave == 0 ? 1.0 : (octave < 0 ? 0.5 : 2.0);
    const auto memory = std::min (maxMemorySeconds, (double) HazeParameters::memoryBeats (p.echoMemory) * 60.0 / juce::jlimit (30.0, 400.0, bpm));
    const auto available = std::min (written, (std::int64_t) (memory * sampleRate)) - 8;

    auto length = (int) (p.echoSizeMs * 0.001f * sizeFactor * sampleRate);
    length = std::min (length, (int) ((double) available / speed));

    if (length < (int) (0.012f * sampleRate))
        return;

    const auto span = (int) ((double) length * speed) + 4;
    const auto oldest = written - available - 4;
    const auto freedom = (float) juce::jmax ((std::int64_t) 0, available - span);

    // Without SCATTER, grains stay close to the most recent audio
    const auto reach = 0.35f + 0.65f * scatter;
    auto best = oldest;
    auto bestRating = -100.0f;

    for (const auto c : candidates)
    {
        const auto start = oldest + (std::int64_t) (freedom * (1.0f - c * reach));
        if (const auto r = rate (start, span); r > bestRating)
        {
            bestRating = r;
            best = start;
        }
    }

    grain->active = true;
    grain->filtered = octave > 0;
    grain->delay = offset;
    grain->length = length;
    grain->age = 0;
    grain->increment = reversed ? -speed : speed;
    grain->position = (double) (reversed ? best + span - 2 : best + 1);
    grain->peakAt = skew;

    const auto level = dbToGain (levelDb), angle = (pan + 1.0f) * twoPi * 0.125f;
    grain->left = level * std::cos (angle) * juce::MathConstants<float>::sqrt2;
    grain->right = level * std::sin (angle) * juce::MathConstants<float>::sqrt2;
}

void EchoGrains::render (float* left, float* right, int numSamples, const HazeParameters& p, double bpm) noexcept
{
    juce::FloatVectorOperations::clear (left, numSamples);
    juce::FloatVectorOperations::clear (right, numSamples);

    if (written > 0)
    {
        const auto size = p.echoSizeMs * 0.001f * sampleRate;

        while (untilNext < (float) numSamples)
        {
            const auto offset = juce::jlimit (0, numSamples - 1, (int) untilNext);
            spawn (offset, p, bpm);

            // Irregular spacing inside a cluster, then a real gap
            const auto spacing = std::max (size / 3.0f, 0.004f * sampleRate);
            const auto step = spacing * (1.0f + (0.4f + 0.6f * p.echoScatter) * (random.exponential() - 1.0f));
            untilNext += std::max (step, 0.001f * sampleRate);
            clusterLeft -= step;

            if (clusterLeft <= 0.0f)
            {
                untilNext += size * random.range (0.6f, 1.1f) + sampleRate * random.range (0.04f, 0.12f + 0.4f * p.echoScatter);
                clusterLeft = size * random.range (0.5f, 2.5f) + sampleRate * random.range (0.08f, 0.6f);
            }
        }

        untilNext -= (float) numSamples;
    }

    for (auto& g : grains)
    {
        if (! g.active)
            continue;

        const auto& source = g.filtered ? softRing : ring;
        const auto rise = 0.5f / ((float) g.length * g.peakAt), fall = 0.5f / ((float) g.length * (1.0f - g.peakAt));
        const auto end = std::min (numSamples, g.delay + g.length - g.age);
        const auto interpolate = std::abs (g.increment) < 0.9;

        for (int i = g.delay; i < end; ++i, ++g.age)
        {
            const auto t = (float) g.age;
            const auto phase = t < (float) g.length * g.peakAt ? t * rise : 1.0f - ((float) g.length - t) * fall;
            const auto w = window[(size_t) juce::jlimit (0.0f, 1024.0f, phase * 1024.0f)];

            const auto whole = (std::int64_t) g.position;
            const auto i0 = (size_t) (whole & mask);
            auto l = source[0][i0], r = source[1][i0];

            if (interpolate) // an octave down reads every other sample half-way between two
            {
                const auto im = (size_t) ((whole - 1) & mask), i1 = (size_t) ((whole + 1) & mask), i2 = (size_t) ((whole + 2) & mask);
                if (g.position - (double) whole > 0.25)
                {
                    l = 0.5625f * (l + source[0][i1]) - 0.0625f * (source[0][im] + source[0][i2]);
                    r = 0.5625f * (r + source[1][i1]) - 0.0625f * (source[1][im] + source[1][i2]);
                }
            }

            left[i]  += l * w * g.left;
            right[i] += r * w * g.right;
            g.position += g.increment;
        }

        g.delay = 0;
        if (g.age >= g.length)
            g.active = false;
    }
}

int EchoGrains::getNumActiveGrains() const noexcept
{
    return (int) std::count_if (grains.begin(), grains.end(), [] (const Grain& g) { return g.active; });
}
