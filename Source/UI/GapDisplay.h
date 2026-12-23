#pragma once

#include "../DSP/HazeEngine.h"
#include "LookAndFeel.h"

#include <functional>

/** Slim scrolling view of the last four seconds: the beat in grey, the texture in pink.
    The scale is in dB, because the texture usually sits 20 to 35 dB below the beat. */
class GapDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    using Reader = std::function<int (HazeEngine::DisplayPoint*, int)>;

    explicit GapDisplay (Reader source) : read (std::move (source)) { setInterceptsMouseClicks (true, false); }

    /** Fetches what the audio thread has produced since the last call. */
    void update();
    void paint (juce::Graphics&) override;

private:
    static constexpr int numPoints = (int) (4.0f / HazeEngine::displayInterval + 0.5f);
    static constexpr float minDb = -66.0f;

    Reader read;
    std::array<HazeEngine::DisplayPoint, (size_t) numPoints> points {};
    int next = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GapDisplay)
};
