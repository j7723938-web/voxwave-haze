#include "GapDisplay.h"

void GapDisplay::update()
{
    std::array<HazeEngine::DisplayPoint, 64> fresh;
    auto changed = false;

    for (int count; (count = read (fresh.data(), (int) fresh.size())) > 0;)
    {
        for (int i = 0; i < count; ++i)
        {
            points[(size_t) next] = fresh[(size_t) i];
            next = (next + 1) % numPoints;
        }
        changed = true;
    }

    if (changed)
        repaint();
}

void GapDisplay::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto& t = VoxWaveLookAndFeel::theme (*this);
    const auto r = getLocalBounds().toFloat();

    g.setColour (t.meterBackground);
    g.fillRoundedRectangle (r, 4.0f);

    const auto step = r.getWidth() / (float) numPoints;
    const auto draw = [&] (float HazeEngine::DisplayPoint::* member, Colour colour)
    {
        RectangleList<float> bars;
        for (int i = 0; i < numPoints; ++i)
        {
            const auto level = Decibels::gainToDecibels (points[(size_t) ((next + i) % numPoints)].*member, minDb);
            const auto height = jlimit (0.0f, 1.0f, 1.0f - level / minDb) * (r.getHeight() - 2.0f);
            if (height > 0.5f)
                bars.addWithoutMerging ({ r.getX() + (float) i * step, r.getBottom() - 1.0f - height, jmax (1.0f, step - 1.0f), height });
        }
        g.setColour (colour);
        g.fillRectList (bars);
    };

    draw (&HazeEngine::DisplayPoint::beat, t.textSecondary.withMultipliedAlpha (0.45f));
    draw (&HazeEngine::DisplayPoint::texture, t.accent);
}
