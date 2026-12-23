#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <array>
#include "LookAndFeel.h"

/** Output level meter (L/R): thin bars, green -> yellow (from -12 dB) -> red (from -3 dB). */
class LevelMeter : public juce::Component, private juce::Timer
{
public:
    /** source(channel) must return the linear peak since the last call. */
    LevelMeter (std::function<float (int)> peakSource, std::function<int()> channelCountSource)
        : getPeak (std::move (peakSource)), getChannelCount (std::move (channelCountSource))
    {
        startTimerHz (30);
    }

    ~LevelMeter() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const auto& t = VoxWaveLookAndFeel::theme (*this);
        auto r = getLocalBounds().toFloat();

        g.setFont (VoxWaveLookAndFeel::font (10.0f, true, 2.0f));
        g.setColour (t.textSecondary);
        g.drawText ("OUT", r.removeFromLeft (36.0f), Justification::centredLeft);

        const float maxPeak = jmax (peakHoldDb[0], channels > 1 ? peakHoldDb[1] : minDb);
        g.setFont (VoxWaveLookAndFeel::font (11.0f));
        g.setColour (maxPeak >= 0.0f ? t.meterRed : t.textPrimary);
        g.drawText (maxPeak <= minDb + 0.1f ? "-inf" : String (maxPeak, 1) + " dB",
                    r.removeFromRight (62.0f), Justification::centredRight);

        auto bars = r.reduced (6.0f, 0.0f);
        const float barHeight = 4.0f, gap = 4.0f;
        const float totalHeight = (float) channels * barHeight + (float) (channels - 1) * gap;
        float y = bars.getCentreY() - totalHeight * 0.5f;

        for (int ch = 0; ch < channels; ++ch, y += barHeight + gap)
        {
            const Rectangle<float> bar (bars.getX(), y, bars.getWidth(), barHeight);
            g.setColour (t.meterBackground);
            g.fillRoundedRectangle (bar, 2.0f);

            const float level = levelDb[(size_t) ch];
            if (level > minDb)
            {
                const auto filled = bar.withWidth (bar.getWidth() * dbToProportion (level));
                ColourGradient grad (t.meterGreen, bar.getX(), 0.0f, t.meterRed, bar.getRight(), 0.0f, false);
                grad.addColour (dbToProportion (-12.0f), t.meterGreen);
                grad.addColour (dbToProportion (-6.0f),  t.meterYellow);
                grad.addColour (dbToProportion (-3.0f),  t.meterYellow);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (filled, 2.0f);
            }

            // Peak-hold tick
            const float hold = peakHoldDbPerChannel[(size_t) ch];
            if (hold > minDb)
            {
                const float hx = bar.getX() + bar.getWidth() * dbToProportion (hold);
                g.setColour (hold >= -3.0f ? t.meterRed : t.textPrimary);
                g.fillRect (Rectangle<float> (hx - 1.0f, bar.getY(), 2.0f, barHeight));
            }
        }
    }

private:
    static float dbToProportion (float db) noexcept { return juce::jlimit (0.0f, 1.0f, (db - minDb) / (0.0f - minDb)); }

    void timerCallback() override
    {
        channels = juce::jlimit (1, 2, getChannelCount());
        bool changed = false;

        for (int ch = 0; ch < channels; ++ch)
        {
            const float db = juce::Decibels::gainToDecibels (getPeak (ch), minDb);
            auto& level = levelDb[(size_t) ch];
            const float next = db > level ? db : juce::jmax (minDb, level - 1.2f);   // ~36 dB/s fall-off
            changed |= std::abs (next - level) > 0.05f;
            level = next;

            auto& hold = peakHoldDbPerChannel[(size_t) ch];
            auto& age  = holdAge[(size_t) ch];
            if (db >= hold) { hold = db; age = 0; }
            else if (++age > 45) { hold = juce::jmax (minDb, hold - 1.5f); changed = true; }
        }

        peakHoldDb[0] = peakHoldDbPerChannel[0];
        peakHoldDb[1] = peakHoldDbPerChannel[1];

        if (changed)
            repaint();
    }

    static constexpr float minDb = -48.0f;
    std::function<float (int)> getPeak;
    std::function<int()> getChannelCount;
    int channels = 2;
    std::array<float, 2> levelDb { minDb, minDb }, peakHoldDb { minDb, minDb }, peakHoldDbPerChannel { minDb, minDb };
    std::array<int, 2> holdAge { 0, 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};

//==============================================================================
/** Vertical stereo output meter for VoxWave Master: per channel a bar with the
    RMS level (solid) over the peak level (translucent), a peak-hold tick, and
    the held peak in dB above. Same colours and ballistics as LevelMeter. */
class VerticalLevelMeter : public juce::Component, private juce::Timer
{
public:
    /** Both sources must return the linear maximum since the last call. */
    VerticalLevelMeter (std::function<float (int)> peakSource, std::function<float (int)> rmsSource,
                        std::function<int()> channelCountSource)
        : getPeak (std::move (peakSource)), getRms (std::move (rmsSource)), getChannelCount (std::move (channelCountSource))
    {
        startTimerHz (30);
    }

    ~VerticalLevelMeter() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const auto& t = VoxWaveLookAndFeel::theme (*this);
        auto r = getLocalBounds().toFloat();

        const float maxPeak = jmax (peakHoldDb[0], channels > 1 ? peakHoldDb[1] : minDb);
        g.setFont (VoxWaveLookAndFeel::font (11.0f, true));
        g.setColour (maxPeak >= 0.0f ? t.meterRed : t.textPrimary);
        g.drawText (maxPeak <= minDb + 0.1f ? "-inf" : String (maxPeak, 1), r.removeFromTop (16.0f), Justification::centred);

        auto labels = r.removeFromBottom (14.0f);
        r.removeFromTop (4.0f);

        // dB scale on the left
        auto scale = r.removeFromLeft (20.0f);
        g.setFont (VoxWaveLookAndFeel::font (8.5f));
        g.setColour (t.textSecondary.withMultipliedAlpha (0.8f));
        for (const auto db : { 0, -6, -12, -24, -36 })
        {
            const float y = r.getBottom() - r.getHeight() * dbToProportion ((float) db);
            g.drawText (String (db), Rectangle<float> (scale.getX(), y - 6.0f, scale.getWidth() - 3.0f, 12.0f), Justification::centredRight);
        }

        const float barWidth = 6.0f, gap = 6.0f;
        const float total = (float) channels * barWidth + (float) (channels - 1) * gap;
        float x = r.getCentreX() - total * 0.5f;

        g.setFont (VoxWaveLookAndFeel::font (9.0f, true, 1.0f));

        for (int ch = 0; ch < channels; ++ch, x += barWidth + gap)
        {
            const Rectangle<float> bar (x, r.getY(), barWidth, r.getHeight());
            g.setColour (t.meterBackground);
            g.fillRoundedRectangle (bar, 3.0f);

            ColourGradient grad (t.meterGreen, 0.0f, bar.getBottom(), t.meterRed, 0.0f, bar.getY(), false);
            grad.addColour (dbToProportion (-12.0f), t.meterGreen);
            grad.addColour (dbToProportion (-6.0f),  t.meterYellow);
            grad.addColour (dbToProportion (-3.0f),  t.meterYellow);

            const auto fill = [&] (float db, float alpha)
            {
                if (db <= minDb)
                    return;

                const auto h = bar.getHeight() * dbToProportion (db);
                g.setGradientFill (grad);
                g.setOpacity (alpha);
                g.fillRoundedRectangle (bar.withTop (bar.getBottom() - h), 3.0f);
                g.setOpacity (1.0f);
            };

            fill (peakDb[(size_t) ch], 0.35f);
            fill (rmsDb[(size_t) ch], 1.0f);

            const float hold = peakHoldDb[(size_t) ch];
            if (hold > minDb)
            {
                const float hy = bar.getBottom() - bar.getHeight() * dbToProportion (hold);
                g.setColour (hold >= -3.0f ? t.meterRed : t.textPrimary);
                g.fillRect (Rectangle<float> (bar.getX(), hy - 1.0f, barWidth, 2.0f));
            }

            g.setColour (t.textSecondary);
            g.drawText (channels == 1 ? "M" : (ch == 0 ? "L" : "R"), Rectangle<float> (x - 4.0f, labels.getY(), barWidth + 8.0f, labels.getHeight()), Justification::centred);
        }
    }

private:
    static float dbToProportion (float db) noexcept { return juce::jlimit (0.0f, 1.0f, (db - minDb) / (0.0f - minDb)); }

    void timerCallback() override
    {
        channels = juce::jlimit (1, 2, getChannelCount());
        bool changed = false;

        const auto follow = [&changed] (float& level, float db)
        {
            const float next = db > level ? db : juce::jmax (minDb, level - 1.2f);   // ~36 dB/s fall-off
            changed |= std::abs (next - level) > 0.05f;
            level = next;
        };

        for (int ch = 0; ch < channels; ++ch)
        {
            const float db = juce::Decibels::gainToDecibels (getPeak (ch), minDb);
            follow (peakDb[(size_t) ch], db);
            follow (rmsDb[(size_t) ch], juce::Decibels::gainToDecibels (getRms (ch), minDb));

            auto& hold = peakHoldDb[(size_t) ch];
            auto& age  = holdAge[(size_t) ch];
            if (db >= hold) { if (db > hold + 0.05f) changed = true; hold = db; age = 0; }
            else if (++age > 45) { hold = juce::jmax (minDb, hold - 1.5f); changed = true; }
        }

        if (changed)
            repaint();
    }

    static constexpr float minDb = -48.0f;
    std::function<float (int)> getPeak, getRms;
    std::function<int()> getChannelCount;
    int channels = 2;
    std::array<float, 2> peakDb { minDb, minDb }, rmsDb { minDb, minDb }, peakHoldDb { minDb, minDb };
    std::array<int, 2> holdAge { 0, 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerticalLevelMeter)
};
