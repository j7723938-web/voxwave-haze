#pragma once

#include "DSP/HazeParameters.h"

#include <array>

/** The factory presets in parameter units. Plain data, shared by plugin, tests and tools. */
struct FactoryPreset
{
    static constexpr int numValues = 22;

    /** Parameter IDs in the order of `values`. */
    static constexpr std::array<const char*, numValues> ids {
        "fill", "blend", "duck", "tone", "space", "width",
        "echosize", "echoscatter", "echomemory", "echopitch",
        "material", "density", "move", "age",
        "spacemix", "spacesize", "delaytime", "feedback",
        "sense", "release", "lowcut", "hold"
    };

    const char* category;
    const char* name;
    std::array<float, numValues> values;

    HazeParameters toParameters() const noexcept
    {
        const auto percent = [this] (size_t i) { return values[i] * 0.01f; };
        const auto index = [this] (size_t i) { return (int) values[i]; };

        HazeParameters p;
        p.fill = percent (0);        p.blend = percent (1);        p.duck = percent (2);
        p.tone = percent (3);        p.space = percent (4);        p.width = percent (5);
        p.echoSizeMs = values[6];    p.echoScatter = percent (7);  p.echoMemory = index (8);   p.echoPitch = index (9);
        p.material = index (10);     p.density = percent (11);     p.move = percent (12);      p.age = percent (13);
        p.spaceMix = percent (14);   p.spaceSize = percent (15);   p.delayTime = index (16);   p.feedback = percent (17);
        p.sense = percent (18);      p.releaseMs = values[19];     p.lowCutHz = values[20];    p.hold = index (21);
        return p;
    }
};

namespace FactoryPresets
{
    // Choices are stored as index:
    //   echo memory 1 BEAT, 2 BEATS, 1 BAR, 2 BARS | echo pitch -12, 0, +12, MIX
    //   type VINYL, TAPE, RAIN, WIND, FIRE, ROOM, STATIC, CLOTH, SHAKER, METAL, USER
    //   time 1/16, 1/8, 1/8D, 1/4, 1/4D | hold 1 BAR, 2 BARS, 4 BARS, ENDLESS
    inline constexpr std::array<FactoryPreset, 32> all {{
        // fill, blend, duck, tone, space, width | size, scatter, memory, pitch | type, density, move, age | mix, size, time, feedback | sense, release, low cut, hold
        { "Basics",            "Clean Start",       {{ 35, 50, 60, 0, 25, 110,   140, 50, 1, 1,   0, 45, 35, 25,   60, 45, 2, 35,   50, 220, 220, 1 }} },
        { "Basics",            "Barely There",      {{ 18, 60, 70, -10, 15, 100,   120, 40, 0, 1,   5, 40, 30, 15,   70, 35, 1, 20,   55, 260, 250, 1 }} },
        { "Basics",            "Full Background",   {{ 60, 50, 65, 0, 35, 130,   180, 60, 2, 1,   1, 65, 50, 30,   65, 60, 3, 40,   50, 240, 220, 2 }} },
        { "Basics",            "Own Echo",          {{ 45, 0, 60, 5, 30, 120,   130, 55, 1, 1,   0, 30, 30, 20,   50, 45, 2, 40,   50, 200, 250, 1 }} },
        { "Basics",            "Only Material",     {{ 40, 100, 60, 0, 15, 110,   140, 50, 1, 1,   2, 55, 45, 20,   75, 40, 1, 20,   50, 240, 220, 1 }} },
        { "Trap & Drill",      "Dark Trap",         {{ 40, 45, 75, -40, 35, 120,   170, 55, 1, 0,   3, 50, 60, 35,   75, 65, 2, 35,   55, 180, 260, 1 }} },
        { "Trap & Drill",      "Drill Fog",         {{ 42, 60, 80, -30, 30, 125,   110, 65, 0, 1,   6, 40, 55, 45,   65, 55, 1, 40,   60, 140, 280, 1 }} },
        { "Trap & Drill",      "808 Breathing",     {{ 45, 55, 85, 10, 20, 115,   120, 45, 0, 2,   1, 55, 45, 25,   60, 40, 1, 30,   65, 160, 400, 0 }} },
        { "Trap & Drill",      "Plug Sparkle",      {{ 32, 25, 65, 35, 40, 135,   80, 60, 0, 2,   9, 30, 50, 10,   45, 50, 2, 50,   50, 180, 450, 1 }} },
        { "Trap & Drill",      "Rage Static",       {{ 50, 70, 70, 25, 20, 120,   60, 75, 0, 3,   6, 70, 70, 50,   35, 30, 0, 45,   50, 120, 350, 0 }} },
        { "Trap & Drill",      "Night Drive",       {{ 38, 40, 65, -20, 45, 130,   200, 50, 2, 1,   2, 45, 50, 25,   70, 65, 4, 40,   50, 260, 240, 2 }} },
        { "Lo-Fi & Boom Bap",  "Dusty Record",      {{ 45, 85, 50, -15, 10, 90,   140, 40, 1, 1,   0, 65, 40, 60,   70, 30, 1, 20,   45, 240, 180, 2 }} },
        { "Lo-Fi & Boom Bap",  "Worn Cassette",     {{ 42, 75, 50, -25, 12, 85,   160, 40, 1, 1,   1, 60, 60, 75,   70, 30, 1, 20,   45, 260, 180, 2 }} },
        { "Lo-Fi & Boom Bap",  "Rainy Window",      {{ 45, 80, 55, -10, 25, 120,   150, 45, 1, 1,   2, 65, 50, 30,   75, 50, 3, 25,   45, 280, 220, 2 }} },
        { "Lo-Fi & Boom Bap",  "Study Room",        {{ 35, 80, 55, -20, 20, 100,   150, 40, 1, 1,   5, 55, 45, 35,   80, 40, 1, 15,   45, 280, 200, 2 }} },
        { "Lo-Fi & Boom Bap",  "Campfire",          {{ 42, 85, 55, -10, 20, 110,   140, 40, 1, 1,   4, 55, 50, 25,   75, 40, 1, 20,   50, 240, 220, 2 }} },
        { "Lo-Fi & Boom Bap",  "Old Radio",         {{ 38, 70, 60, 5, 15, 70,   100, 50, 0, 1,   6, 45, 50, 80,   60, 30, 1, 25,   50, 200, 400, 1 }} },
        { "Melodic",           "Behind the Keys",   {{ 38, 15, 60, -15, 40, 125,   160, 45, 1, 1,   1, 30, 30, 30,   70, 60, 2, 35,   50, 240, 260, 1 }} },
        { "Melodic",           "Guitar Dust",       {{ 38, 35, 60, 0, 30, 115,   110, 55, 0, 1,   7, 45, 40, 25,   60, 45, 2, 35,   50, 220, 260, 1 }} },
        { "Melodic",           "Octave Glitter",    {{ 32, 10, 65, 30, 45, 140,   90, 60, 1, 2,   8, 25, 40, 10,   60, 60, 2, 50,   50, 200, 400, 1 }} },
        { "Melodic",           "Backwards Memory",  {{ 42, 10, 60, -5, 40, 130,   300, 95, 2, 1,   1, 35, 45, 40,   60, 55, 3, 45,   50, 260, 260, 1 }} },
        { "Melodic",           "Soft R&B Air",      {{ 30, 55, 65, 20, 35, 130,   150, 45, 1, 1,   3, 40, 45, 10,   80, 60, 3, 25,   50, 280, 350, 1 }} },
        { "Movement",          "Shaken Loose",      {{ 38, 85, 70, 10, 20, 125,   80, 60, 0, 1,   8, 60, 65, 20,   40, 35, 1, 40,   55, 140, 400, 1 }} },
        { "Movement",          "Loose Change",      {{ 30, 80, 70, 15, 35, 135,   80, 55, 0, 1,   9, 40, 65, 15,   50, 50, 2, 50,   55, 160, 450, 1 }} },
        { "Movement",          "Rustle",            {{ 40, 85, 65, 5, 18, 120,   100, 55, 0, 1,   7, 65, 70, 20,   65, 35, 1, 25,   50, 160, 300, 1 }} },
        { "Movement",          "Echo Swarm",        {{ 45, 5, 70, 5, 45, 145,   40, 85, 0, 3,   6, 25, 60, 20,   25, 45, 0, 60,   50, 160, 350, 1 }} },
        { "Movement",          "Dub Shadows",       {{ 40, 20, 75, -25, 60, 125,   120, 55, 0, 1,   0, 35, 40, 45,   20, 50, 4, 65,   55, 180, 280, 2 }} },
        { "Cinematic",         "Empty Hall",        {{ 45, 40, 60, -15, 65, 140,   220, 55, 2, 1,   5, 45, 55, 15,   90, 85, 3, 30,   50, 320, 240, 2 }} },
        { "Cinematic",         "Storm Outside",     {{ 52, 80, 60, -20, 40, 145,   180, 60, 2, 0,   3, 70, 85, 25,   80, 70, 3, 30,   50, 320, 220, 2 }} },
        { "Cinematic",         "Deep Below",        {{ 45, 35, 65, -60, 50, 120,   280, 60, 3, 0,   5, 50, 60, 45,   85, 75, 4, 35,   50, 300, 180, 2 }} },
        { "Cinematic",         "Broken Signal",     {{ 45, 55, 70, 15, 45, 130,   50, 90, 1, 3,   6, 55, 80, 70,   40, 55, 2, 55,   55, 160, 350, 1 }} },
        { "Cinematic",         "Endless Haze",      {{ 50, 50, 55, -10, 55, 140,   260, 70, 3, 3,   2, 50, 60, 30,   75, 80, 3, 45,   45, 320, 240, 3 }} },
    }};
}
