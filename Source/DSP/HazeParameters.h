#pragma once

/** Everything the DSP needs to know, in plain units. Filled by the plugin once per block. */
struct HazeParameters
{
    enum Material { vinyl, tape, rain, wind, fire, room, staticNoise, cloth, shaker, metal, user, numMaterials };

    float fill = 0.35f;            // 0..1
    float blend = 0.5f;            // 0 = ECHO, 1 = MATERIAL
    float duck = 0.6f;             // 0..1
    float tone = 0.0f;             // -1..1
    float space = 0.25f;           // 0..1, already 0 when SPACE is off
    float width = 1.1f;            // 0..1.5
    bool  solo = false;

    float echoSizeMs = 140.0f;
    float echoScatter = 0.5f;
    int   echoMemory = 1;          // 1 beat, 2 beats, 1 bar, 2 bars
    int   echoPitch = 1;           // -12, 0, +12, mix

    int   material = vinyl;
    float density = 0.5f, move = 0.4f, age = 0.3f;

    float spaceMix = 0.6f, spaceSize = 0.45f;
    int   delayTime = 2;           // 1/16, 1/8, 1/8D, 1/4, 1/4D
    float feedback = 0.35f;        // 0..0.85

    float sense = 0.5f;
    float releaseMs = 220.0f;
    float lowCutHz = 220.0f;
    int   hold = 1;                // 1, 2, 4 bars, endless

    static constexpr float maxFeedback = 0.85f;
    static constexpr int endlessHold = 3;

    static float memoryBeats (int index) noexcept
    {
        constexpr float beats[] { 1.0f, 2.0f, 4.0f, 8.0f };
        return beats[index < 0 ? 0 : index > 3 ? 3 : index];
    }

    static float delayBeats (int index) noexcept
    {
        constexpr float beats[] { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f };
        return beats[index < 0 ? 0 : index > 4 ? 4 : index];
    }

    static float holdBeats (int index) noexcept
    {
        constexpr float beats[] { 4.0f, 8.0f, 16.0f };
        return beats[index < 0 ? 0 : index > 2 ? 2 : index];
    }
};

/** What the host says about its transport. */
struct HazeTransport
{
    bool   known = false;   // false: rely on the input alone
    bool   playing = false;
    double bpm = 120.0;
};
