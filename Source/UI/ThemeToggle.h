#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "LookAndFeel.h"

/** Small Sun / Moon button. Shows the moon in Dark mode and the sun in Light mode;
    during the theme cross-fade the two icons blend and rotate into each other. */
class ThemeToggle : public juce::Button
{
public:
    ThemeToggle() : juce::Button ("Theme") {}

    /** 0 = dark (moon), 1 = light (sun). Driven by the editor's cross-fade. */
    void setBlend (float b)
    {
        if (! juce::exactlyEqual (blend, b))
        {
            blend = b;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        using namespace juce;
        const auto& t = VoxWaveLookAndFeel::theme (*this);
        const auto r = getLocalBounds().toFloat().reduced (0.5f);

        // Same glass button style as SAVE / LOAD (6 px radius)
        auto fill = t.knobBody;
        if (isButtonDown)      fill = fill.withMultipliedAlpha (1.6f);
        else if (isMouseOver)  fill = fill.withMultipliedAlpha (1.4f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, 6.0f);
        g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (0.5f), r.getX(), r.getY(),
                                           t.glassHighlight.withAlpha (0.0f), r.getX(), r.getCentreY(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (isMouseOver ? t.accent.withAlpha (0.6f) : t.panelBorder);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);

        const auto iconColour = isMouseOver ? t.textPrimary : t.textSecondary;
        const auto c = r.getCentre();
        const float size = jmin (r.getWidth(), r.getHeight());

        // Moon (fades out + rotates away as we go to light)
        if (blend < 1.0f)
        {
            Graphics::ScopedSaveState s (g);
            g.addTransform (AffineTransform::rotation (-blend * MathConstants<float>::halfPi, c.x, c.y));
            g.setColour (iconColour.withMultipliedAlpha (1.0f - blend));
            const float mr = size * 0.24f;
            Path cut;   // even-odd: everything except the "bite" circle
            cut.addRectangle (r.expanded (4.0f));
            cut.addEllipse (c.x - mr * 0.35f, c.y - mr * 1.35f, mr * 2.0f, mr * 2.0f);
            cut.setUsingNonZeroWinding (false);
            g.reduceClipRegion (cut);
            g.fillEllipse (c.x - mr, c.y - mr, mr * 2.0f, mr * 2.0f);
        }

        // Sun
        if (blend > 0.0f)
        {
            Graphics::ScopedSaveState s (g);
            g.addTransform (AffineTransform::rotation ((1.0f - blend) * MathConstants<float>::halfPi, c.x, c.y));
            g.setColour (iconColour.withMultipliedAlpha (blend));
            const float sr = size * 0.14f;
            g.fillEllipse (c.x - sr, c.y - sr, sr * 2.0f, sr * 2.0f);

            Path rays;
            for (int i = 0; i < 8; ++i)
            {
                const float a = (float) i * MathConstants<float>::twoPi / 8.0f;
                const float r1 = size * 0.23f, r2 = size * 0.31f;
                rays.startNewSubPath (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a));
                rays.lineTo (c.x + r2 * std::sin (a), c.y - r2 * std::cos (a));
            }
            g.strokePath (rays, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

private:
    float blend = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThemeToggle)
};
