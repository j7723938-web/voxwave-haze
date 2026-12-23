#pragma once

#include "EchoGrains.h"
#include "GapAnalyser.h"
#include "MaterialGenerator.h"
#include "SpaceProcessor.h"

/** The complete VoxWave Haze signal path.

        input -+------------------------- dry, untouched -------------------+
               +- analysis (bands, onsets, loudness) ----+                  |
               +- ECHO --+                               |                  |
                MATERIAL + BLEND -> SPACE -> TONE + LOW CUT -> WIDTH
                                 -> gap gain -> FILL -> safety cap -------(+)-> output

    The texture never needs the current input sample, so it is generated one short chunk
    ahead: no latency, and the result does not depend on the host's block size.
*/
class HazeEngine
{
public:
    void prepare (double sampleRate);

    /** Clears everything and restarts the random generators from the seed. */
    void reset() noexcept;

    void setSeed (std::uint32_t newSeed) noexcept { seed = newSeed; }

    /** Processes in place; `right` may be null (mono). Any number of samples. */
    void process (float* left, float* right, int numSamples, const HazeParameters&, const HazeTransport&) noexcept;

    /** Texture alone, as added to the output by the last process() call; for tests and rendering tools. */
    void setTextureCapture (float* left, float* right) noexcept { captureLeft = left; captureRight = right; }

    MaterialGenerator& getMaterial() noexcept   { return material; }
    const GapAnalyser& getAnalyser() const noexcept { return analyser; }

    /** Peak pairs for the display: called from the audio thread about every 20 ms. */
    struct DisplayPoint { float beat = 0.0f, texture = 0.0f; };
    static constexpr float displayInterval = 0.02f;

    /** Copies up to `maxPoints` waiting display points; one reader thread only. */
    int readDisplay (DisplayPoint* destination, int maxPoints) noexcept;

    static constexpr float fadeOutSeconds = 1.5f;
    static constexpr float maxLevelBelowPeak = 0.5f; // -6 dB

    /** FILL in linear gain relative to the beat's loudness: 35 % = -30 dB, 100 % = -12 dB. */
    static float fillGain (float fill) noexcept;

private:
    void renderChunk (const HazeParameters&, const HazeTransport&) noexcept;
    void measureBeat (const HazeParameters&, const HazeTransport&) noexcept;
    void shapeTexture (const HazeParameters&) noexcept;
    void pushDisplay (float beatPeak, float texturePeak) noexcept;

    EchoGrains echo;
    MaterialGenerator material;
    SpaceProcessor space;
    GapAnalyser analyser;

    // Loudness: lanes 0/1 are one stereo signal, lanes 2/3 another
    haze::KWeighting4 sourceWeighting, outputWeighting;
    haze::SlowLeveller echoLeveller, materialLeveller, textureLeveller;

    std::array<std::array<haze::Svf, 2>, 2> lowCut;
    std::array<haze::Svf, 2> toneLowPass;
    std::array<float, 2> tiltState {};
    haze::Ramp tiltLow, tiltHigh, width, echoGain, materialGain, outputGain, dryGain, cap;
    float smoothedLowCut = 220.0f, smoothedToneHz = 18000.0f;

    std::array<float, haze::maxChunk> beatL {}, beatR {}, textureL {}, textureR {}, materialL {}, materialR {};
    std::array<float, haze::maxChunk> nextL {}, nextR {};
    int chunk = 32, phase = 0;
    bool stereo = true, nextIsSilent = true;

    // Beat statistics
    float beatPower = 0.0f, beatSeconds = 0.0f, shortPower = 0.0f, echoPower = 0.0f, echoSeconds = 0.0f;
    float recentPeak = 0.0f, presence = 0.0f, silentSeconds = 0.0f, gate = 0.0f;
    bool heardInput = false, wasPlaying = false, firstChunk = true;

    // A restart must not click: whatever the texture was doing is faded out from its last sample
    std::array<float, 2> lastTexture {}, residue {};
    float residueDecay = 0.99f;

    float* captureLeft = nullptr;
    float* captureRight = nullptr;

    juce::AbstractFifo displayFifo { 512 };
    std::array<DisplayPoint, 512> displayPoints {};
    DisplayPoint displayMaximum;
    int displayCount = 0, displaySamples = 960;

    std::uint32_t seed = 1;
    float sampleRate = 48000.0f, dt = 0.001f;
};
