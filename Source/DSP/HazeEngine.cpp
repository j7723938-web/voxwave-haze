#include "HazeEngine.h"

using namespace haze;

namespace
{
    constexpr float silenceThreshold = 0.001f;  // -60 dBFS
    constexpr float maxLoudnessGate = 0.01f;    // power 20 dB below the usual level does not count
}

float HazeEngine::fillGain (float fill) noexcept
{
    return fill <= 0.0f ? 0.0f : dbToGain (-12.0f - 27.7f * (1.0f - fill)) * smoothstep (fill * 10.0f);
}

void HazeEngine::prepare (double newSampleRate)
{
    sampleRate = (float) newSampleRate;
    chunk = juce::jlimit (32, maxChunk, 32 * juce::roundToInt (newSampleRate / 48000.0));
    dt = (float) chunk / sampleRate;

    echo.prepare (newSampleRate, chunk);
    material.prepare (newSampleRate, chunk);
    space.prepare (newSampleRate, chunk);
    analyser.prepare (newSampleRate, chunk);
    sourceWeighting.prepare (newSampleRate);
    outputWeighting.prepare (newSampleRate);

    echoLeveller.prepare (dt, 12.0f);
    materialLeveller.prepare (dt, 9.0f);
    textureLeveller.prepare (dt, 6.0f);

    residueDecay = std::exp (-1.0f / (0.004f * sampleRate));
    displaySamples = juce::jmax (1, (int) (displayInterval * sampleRate));

    reset();
    lastTexture = residue = {};
    wasPlaying = false;
}

void HazeEngine::reset() noexcept
{
    residue = lastTexture;

    echo.reset (seed);
    material.reset (seed ^ 0x51f15e1du);
    space.reset (seed ^ 0x2545f491u);
    analyser.reset();
    sourceWeighting.reset();
    outputWeighting.reset();
    echoLeveller.reset();
    materialLeveller.reset();
    textureLeveller.reset();

    for (auto& channel : lowCut)
        for (auto& f : channel)
            f.reset();
    for (auto& f : toneLowPass)
        f.reset();
    tiltState = {};

    nextL.fill (0.0f);
    nextR.fill (0.0f);
    phase = 0;
    nextIsSilent = true;
    outputGain.snap (0.0f);

    beatPower = beatSeconds = shortPower = echoPower = echoSeconds = 0.0f;
    recentPeak = presence = silentSeconds = gate = 0.0f;
    heardInput = false;
    firstChunk = true;
}

//==============================================================================
void HazeEngine::process (float* left, float* right, int numSamples, const HazeParameters& p, const HazeTransport& transport) noexcept
{
    const auto playing = transport.known && transport.playing;
    if (playing && ! wasPlaying)
        reset(); // every start plays the same texture again
    wasPlaying = playing;

    stereo = right != nullptr;

    if (firstChunk)
        dryGain.snap (p.solo ? 0.0f : 1.0f);

    const auto inv = 1.0f / (float) chunk;

    for (int start = 0; start < numSamples;)
    {
        const auto n = std::min (numSamples - start, chunk - phase);
        auto* l = left + start;
        auto* r = stereo ? right + start : nullptr;

        juce::FloatVectorOperations::copy (beatL.data() + phase, l, n);
        juce::FloatVectorOperations::copy (beatR.data() + phase, stereo ? r : l, n);

        const auto dryUntouched = juce::exactlyEqual (dryGain.current, 1.0f) && juce::exactlyEqual (dryGain.end, 1.0f);
        const auto residueActive = std::abs (residue[0]) + std::abs (residue[1]) > 1.0e-7f;

        if (! dryUntouched)
            for (int i = 0; i < n; ++i)
            {
                const auto g = dryGain.at (phase + i, inv);
                l[i] *= g;
                if (stereo)
                    r[i] *= g;
            }

        // Silent texture is skipped rather than added as zeros: the dry signal stays bit-identical
        if (! nextIsSilent || residueActive)
        {
            for (int i = 0; i < n; ++i)
            {
                const auto tl = nextL[(size_t) (phase + i)] + residue[0], tr = nextR[(size_t) (phase + i)] + residue[1];
                residue[0] *= residueDecay;
                residue[1] *= residueDecay;
                lastTexture = { tl, tr };
                l[i] += tl;
                if (stereo)
                    r[i] += tr;

                if (captureLeft != nullptr)
                {
                    captureLeft[start + i] = tl;
                    captureRight[start + i] = tr;
                }
            }
        }
        else
        {
            residue = lastTexture = {};
            if (captureLeft != nullptr)
            {
                juce::FloatVectorOperations::clear (captureLeft + start, n);
                juce::FloatVectorOperations::clear (captureRight + start, n);
            }
        }

        start += n;
        phase += n;

        if (phase == chunk)
        {
            phase = 0;
            renderChunk (p, transport);
        }
    }
}

//==============================================================================
void HazeEngine::measureBeat (const HazeParameters& p, const HazeTransport& transport) noexcept
{
    // Broken input (NaN, infinity) must not get stuck in any filter. The dry signal is not ours to repair.
    for (auto* channel : { &beatL, &beatR })
        for (int i = 0; i < chunk; ++i)
            if (auto& x = (*channel)[(size_t) i]; ! (x > -64.0f && x < 64.0f))
                x = 0.0f;

    auto peak = 0.0f;
    for (int i = 0; i < chunk; ++i)
        peak = std::max (peak, std::max (std::abs (beatL[(size_t) i]), std::abs (beatR[(size_t) i])));

    presence = std::max (peak, presence * std::exp (-dt / 0.03f));

    if (presence > silenceThreshold)
    {
        heardInput = true;
        silentSeconds = 0.0f;
        // Falls slowly, and only while there is signal
        recentPeak = std::max (peak, recentPeak * std::exp (-dt / 6.0f));
    }
    else
    {
        silentSeconds = std::min (silentSeconds + dt, 1.0e6f);
    }

    // Texture runs while the beat plays and for HOLD after it, never while the transport stands still
    const auto bpm = juce::jlimit (20.0, 999.0, transport.bpm);
    const auto holdSeconds = HazeParameters::holdBeats (p.hold) * 60.0f / (float) bpm;
    const auto holding = p.hold == HazeParameters::endlessHold || silentSeconds <= holdSeconds;
    const auto run = heardInput && holding && (! transport.known || transport.playing);
    gate = juce::jlimit (0.0f, 1.0f, gate + (run ? dt / 0.08f : -dt / fadeOutSeconds));
}

void HazeEngine::renderChunk (const HazeParameters& p, const HazeTransport& transport) noexcept
{
    measureBeat (p, transport);

    const auto n = chunk;
    const auto inv = 1.0f / (float) n;
    const auto present = presence > silenceThreshold;
    const auto bpm = juce::jlimit (20.0, 999.0, transport.bpm);
    const auto smooth = firstChunk ? 1.0f : onePole (dt, 0.02f);

    // 1. Sources
    if (present)
        echo.write (beatL.data(), beatR.data(), n, analyser.getOnsetLevel(), analyser.hadOnset());

    echo.render (textureL.data(), textureR.data(), n, p, bpm);
    material.render (materialL.data(), materialR.data(), n, p);

    // 2. BLEND, with both sources held at the same loudness
    const auto echoFeed = echoSeconds > 0.0f ? nominalLevel / std::sqrt (std::max (echoPower, 1.0e-9f)) : 0.0f;
    const auto blendAngle = juce::jlimit (0.0f, 1.0f, p.blend) * juce::MathConstants<float>::halfPi;
    echoGain.next (p.blend >= 1.0f ? 0.0f : std::cos (blendAngle), smooth); // exactly 0, where cos() is not
    materialGain.next (std::sin (blendAngle), smooth);

    {
        alignas (16) float lanes[4];
        auto echoSum = 0.0f, materialSum = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            const auto el = textureL[k] * echoFeed, er = textureR[k] * echoFeed, ml = materialL[k], mr = materialR[k];
            lanes[0] = el;
            lanes[1] = er;
            lanes[2] = ml;
            lanes[3] = mr;
            sourceWeighting.process (KWeighting4::Vec::fromRawArray (lanes)).copyToRawArray (lanes);
            echoSum     += lanes[0] * lanes[0] + lanes[1] * lanes[1];
            materialSum += lanes[2] * lanes[2] + lanes[3] * lanes[3];

            const auto eg = echoGain.at (i, inv) * echoLeveller.gain.at (i, inv);
            const auto mg = materialGain.at (i, inv) * materialLeveller.gain.at (i, inv);
            textureL[k] = el * eg + ml * mg;
            textureR[k] = er * eg + mr * mg;
        }

        if (echoFeed > 0.0f)
            echoLeveller.update (echoSum * 0.5f * inv);
        materialLeveller.update (materialSum * 0.5f * inv);
    }

    // 3. SPACE, TONE, LOW CUT, WIDTH
    space.process (textureL.data(), textureR.data(), n, p, bpm);
    shapeTexture (p);

    // 4. Loudness of the beat and of the finished texture
    {
        alignas (16) float lanes[4];
        auto beatSum = 0.0f, textureSum = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            lanes[0] = beatL[k];
            lanes[1] = beatR[k];
            lanes[2] = textureL[k];
            lanes[3] = textureR[k];
            outputWeighting.process (KWeighting4::Vec::fromRawArray (lanes)).copyToRawArray (lanes);
            beatSum    += lanes[0] * lanes[0] + lanes[1] * lanes[1];
            textureSum += lanes[2] * lanes[2] + lanes[3] * lanes[3];

            const auto g = textureLeveller.gain.at (i, inv);
            textureL[k] *= g;
            textureR[k] *= g;
        }

        if (heardInput)
            textureLeveller.update (textureSum * 0.5f * inv);

        const auto power = beatSum * 0.5f * inv;
        shortPower += (power - shortPower) * onePole (dt, 0.1f);

        if (present)
        {
            // Quick to learn at the start, about 8 s later on. Pauses inside the beat hardly count.
            const auto counts = shortPower > beatPower * maxLoudnessGate;
            beatSeconds = std::min (8.0f, beatSeconds + dt);
            beatPower += (power - beatPower) * (dt / beatSeconds) * (counts ? 1.0f : 0.1f);
        }
    }

    // 5. Room for the beat
    const auto loudness = std::sqrt (std::max (beatPower, 0.0f));
    analyser.process (beatL.data(), beatR.data(), textureL.data(), textureR.data(), n, p, loudness, recentPeak);

    // Level of what ECHO can hear, for its input gain
    if (present)
    {
        const auto level = std::max (analyser.getEchoLevel(), 1.0e-5f);
        echoSeconds = std::min (4.0f, echoSeconds + dt);
        echoPower += (level * level - echoPower) * (dt / echoSeconds);
    }

    // 6. FILL, fades and the safety cap
    const auto fill = fillGain (juce::jlimit (0.0f, 1.0f, p.fill));
    const auto fade = gate * gate;
    const auto target = fill * fade * loudness / nominalLevel;

    // Relative snapping, because the gain can be tiny on quiet beats
    outputGain.next (target, gate <= 0.0f ? 1.0f : onePole (dt, 0.02f));
    if (fill <= 0.0f && outputGain.end < 1.0e-4f)
        outputGain.end = 0.0f;

    dryGain.next (p.solo ? 0.0f : 1.0f, onePole (dt, 0.01f));
    cap.next (p.solo ? 1.0f : std::min (1.0f, recentPeak * maxLevelBelowPeak), firstChunk ? 1.0f : onePole (dt, 0.01f));

    nextIsSilent = outputGain.isZero();
    const auto monoGain = 0.70710678f;
    auto texturePeak = 0.0f, beatPeak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const auto k = (size_t) i;
        beatPeak = std::max (beatPeak, std::max (std::abs (beatL[k]), std::abs (beatR[k])));

        if (nextIsSilent)
        {
            nextL[k] = nextR[k] = 0.0f;
            continue;
        }

        const auto g = outputGain.at (i, inv), limit = p.solo ? 1.0f : std::min (cap.at (i, inv), 1.0f);
        const auto knee = 0.6f * limit, range = limit - knee;

        const auto soften = [knee, range] (float x) noexcept
        {
            const auto a = std::abs (x);
            if (a <= knee)
                return x;
            return std::copysign (range > 1.0e-9f ? knee + range * std::tanh ((a - knee) / range) : knee, x);
        };

        auto l = textureL[k] * g, r = textureR[k] * g;
        if (! stereo)
            l = r = (l + r) * monoGain;

        nextL[k] = soften (l);
        nextR[k] = soften (r);
        texturePeak = std::max (texturePeak, std::max (std::abs (nextL[k]), std::abs (nextR[k])));
    }

    pushDisplay (beatPeak, texturePeak);
    firstChunk = false;
}

void HazeEngine::shapeTexture (const HazeParameters& p) noexcept
{
    const auto n = chunk;
    const auto inv = 1.0f / (float) n;
    const auto tone = juce::jlimit (-1.0f, 1.0f, p.tone);
    const auto smooth = firstChunk ? 1.0f : onePole (dt, 0.02f);

    // TONE: a tilt around 1 kHz; to the left a low-pass closes in as well
    tiltLow.next  (dbToGain (-6.0f * tone), smooth);
    tiltHigh.next (dbToGain (8.0f * tone), smooth);
    width.next (juce::jlimit (0.0f, 1.5f, p.width), smooth);
    if (firstChunk)
        for (auto* ramp : { &tiltLow, &tiltHigh, &width, &echoGain, &materialGain })
            ramp->current = ramp->end;

    const auto toneHz = 18000.0f * std::pow (0.12f, std::max (0.0f, -tone));
    const auto cutHz = juce::jlimit (80.0f, 800.0f, p.lowCutHz);
    smoothedToneHz += (toneHz - smoothedToneHz) * smooth;
    smoothedLowCut += (cutHz - smoothedLowCut) * smooth;

    toneLowPass[0].set (smoothedToneHz, 0.6f, sampleRate);
    toneLowPass[1].copyCoefficients (toneLowPass[0]);
    lowCut[0][0].set (smoothedLowCut, 0.5412f, sampleRate);
    lowCut[0][1].set (smoothedLowCut, 1.3066f, sampleRate);
    lowCut[1][0].copyCoefficients (lowCut[0][0]);
    lowCut[1][1].copyCoefficients (lowCut[0][1]);

    const auto c = 1.0f - std::exp (-twoPi * 1000.0f / sampleRate);
    float* channels[] { textureL.data(), textureR.data() };

    for (size_t ch = 0; ch < 2; ++ch)
    {
        auto* x = channels[ch];
        for (int i = 0; i < n; ++i)
        {
            tiltState[ch] += (x[i] - tiltState[ch]) * c;
            const auto y = tiltState[ch] * tiltLow.at (i, inv) + (x[i] - tiltState[ch]) * tiltHigh.at (i, inv);
            x[i] = lowCut[ch][1].high (lowCut[ch][0].high (toneLowPass[ch].low (y)));
        }
    }

    for (int i = 0; i < n; ++i)
    {
        const auto k = (size_t) i;
        const auto mid = 0.5f * (textureL[k] + textureR[k]), side = 0.5f * (textureL[k] - textureR[k]) * width.at (i, inv);
        textureL[k] = mid + side;
        textureR[k] = mid - side;
    }
}

//==============================================================================
void HazeEngine::pushDisplay (float beatPeak, float texturePeak) noexcept
{
    displayMaximum.beat = std::max (displayMaximum.beat, beatPeak);
    displayMaximum.texture = std::max (displayMaximum.texture, texturePeak);
    displayCount += chunk;

    if (displayCount < displaySamples)
        return;

    displayCount -= displaySamples;
    const auto scope = displayFifo.write (1); // drops the point if nobody is reading
    if (scope.blockSize1 > 0)
        displayPoints[(size_t) scope.startIndex1] = displayMaximum;
    displayMaximum = {};
}

int HazeEngine::readDisplay (DisplayPoint* destination, int maxPoints) noexcept
{
    const auto scope = displayFifo.read (std::min (maxPoints, displayFifo.getNumReady()));
    auto count = 0;
    scope.forEach ([&] (int index) { destination[count++] = displayPoints[(size_t) index]; });
    return count;
}
