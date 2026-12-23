#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
/** Central colour theme. Every colour painted by the UI comes from here –
    nothing in paint() code is hard-coded. Dark and Light share the accent and
    meter colours; the editor cross-fades between the two with lerp(). */
struct VoxWaveTheme
{
    using Colour = juce::Colour;

    // Backgrounds
    Colour backgroundTop;          // gradient start (top-left)
    Colour backgroundBottom;       // gradient end (bottom-right)
    Colour panelFill;              // glass panel fill
    Colour panelBorder;            // panel hairline

    // Text
    Colour textPrimary;            // values, main labels
    Colour textSecondary;          // secondary labels
    Colour textInactive;           // disabled elements (GR "OFF" etc.)
    Colour textOnAccent;           // text on the pink accent

    // Knobs
    Colour knobBody;
    Colour knobBorder;
    Colour knobArcBg;              // inactive arc
    Colour knobIndicator;          // position dot

    // Liquid Glass specular highlights
    Colour glassHighlight;         // light reflection on panels / knobs
    Colour glassHighlightStrong;   // stronger reflection (hover, knob specular spot)

    // Depth
    Colour shadow;                 // panel drop shadow
    float  shadowRadius = 6.0f;    // blur radius in px

    // Popups / meters
    Colour popupBackground;
    Colour meterBackground;

    // Accent – identical in both modes
    Colour accent      { 0xffff2d55 };
    Colour meterGreen  { 0xff30d158 };
    Colour meterYellow { 0xffffd60a };
    Colour meterRed    { 0xffff3b30 };

    //==========================================================================
    static VoxWaveTheme dark()
    {
        VoxWaveTheme t;
        t.backgroundTop        = Colour (0xff1e1b24);
        t.backgroundBottom     = Colour (0xff14111a);
        t.panelFill            = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.08f);
        t.panelBorder          = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.07f);
        t.textPrimary          = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.88f);
        t.textSecondary        = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.50f);
        t.textInactive         = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.15f);
        t.textOnAccent         = Colour (0xffffffff);
        t.knobBody             = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.06f);
        t.knobBorder           = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.10f);
        t.knobArcBg            = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.10f);
        t.knobIndicator        = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.70f);
        t.glassHighlight       = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.12f);
        t.glassHighlightStrong = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.20f);
        t.shadow               = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.25f);
        t.shadowRadius         = 6.0f;
        t.popupBackground      = Colour (0xff25212c);
        t.meterBackground      = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.04f);
        return t;
    }

    static VoxWaveTheme light()
    {
        VoxWaveTheme t;
        t.backgroundTop        = Colour (0xffededf2);
        t.backgroundBottom     = Colour (0xffe3e3e9);
        t.panelFill            = Colour (0xfff5f5f7);
        t.panelBorder          = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.08f);
        t.textPrimary          = Colour (0xff1d1d1f);
        t.textSecondary        = Colour (0xff1d1d1f).withAlpha (0.55f);
        t.textInactive         = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.20f);
        t.textOnAccent         = Colour (0xffffffff);
        t.knobBody             = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.04f);
        t.knobBorder           = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.10f);
        t.knobArcBg            = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.08f);
        t.knobIndicator        = Colour (0xff1d1d1f).withAlpha (0.75f);
        t.glassHighlight       = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.40f);
        t.glassHighlightStrong = Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, 0.60f);
        t.shadow               = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.12f);
        t.shadowRadius         = 8.0f;
        t.popupBackground      = Colour (0xfffbfafc);
        t.meterBackground      = Colour::fromFloatRGBA (0.0f, 0.0f, 0.0f, 0.07f);
        return t;
    }

    /** Colour-by-colour blend, used for the 200 ms Dark <-> Light cross-fade. */
    static VoxWaveTheme lerp (const VoxWaveTheme& a, const VoxWaveTheme& b, float t)
    {
        if (t <= 0.0f) return a;
        if (t >= 1.0f) return b;

        auto mix = [t] (Colour x, Colour y)
        {
            // Interpolate premultiplied, so white@8 % -> black@4 % doesn't flash grey
            auto pa = x.getPixelARGB(), pb = y.getPixelARGB();
            pa.premultiply(); pb.premultiply();
            auto ch = [t] (juce::uint8 u, juce::uint8 v) { return (juce::uint8) juce::roundToInt ((float) u + t * ((float) v - (float) u)); };
            juce::PixelARGB r (ch (pa.getAlpha(), pb.getAlpha()), ch (pa.getRed(), pb.getRed()),
                               ch (pa.getGreen(), pb.getGreen()), ch (pa.getBlue(), pb.getBlue()));
            r.unpremultiply();
            return Colour (r.getNativeARGB());
        };

        VoxWaveTheme r;
        r.backgroundTop        = mix (a.backgroundTop,        b.backgroundTop);
        r.backgroundBottom     = mix (a.backgroundBottom,     b.backgroundBottom);
        r.panelFill            = mix (a.panelFill,            b.panelFill);
        r.panelBorder          = mix (a.panelBorder,          b.panelBorder);
        r.textPrimary          = mix (a.textPrimary,          b.textPrimary);
        r.textSecondary        = mix (a.textSecondary,        b.textSecondary);
        r.textInactive         = mix (a.textInactive,         b.textInactive);
        r.textOnAccent         = mix (a.textOnAccent,         b.textOnAccent);
        r.knobBody             = mix (a.knobBody,             b.knobBody);
        r.knobBorder           = mix (a.knobBorder,           b.knobBorder);
        r.knobArcBg            = mix (a.knobArcBg,            b.knobArcBg);
        r.knobIndicator        = mix (a.knobIndicator,        b.knobIndicator);
        r.glassHighlight       = mix (a.glassHighlight,       b.glassHighlight);
        r.glassHighlightStrong = mix (a.glassHighlightStrong, b.glassHighlightStrong);
        r.shadow               = mix (a.shadow,               b.shadow);
        r.shadowRadius         = a.shadowRadius + t * (b.shadowRadius - a.shadowRadius);
        r.popupBackground      = mix (a.popupBackground,      b.popupBackground);
        r.meterBackground      = mix (a.meterBackground,      b.meterBackground);
        r.accent      = mix (a.accent,      b.accent);
        r.meterGreen  = mix (a.meterGreen,  b.meterGreen);
        r.meterYellow = mix (a.meterYellow, b.meterYellow);
        r.meterRed    = mix (a.meterRed,    b.meterRed);
        return r;
    }
};

//==============================================================================
/** Time-based linear animation (value moves towards target at a fixed duration
    for a full 0 -> 1 sweep). Call tick() from a timer; returns true while moving. */
class LinearAnimation
{
public:
    explicit LinearAnimation (double durationMs = 150.0, float initial = 0.0f) noexcept
        : duration (durationMs), value (initial), target (initial) {}

    void setDuration (double ms) noexcept      { duration = ms; }
    void setTarget (float newTarget) noexcept   { if (! juce::exactlyEqual (target, newTarget)) { target = newTarget; lastTime = now(); } }
    void jumpTo (float v) noexcept              { value = target = v; }
    float getValue() const noexcept             { return value; }
    float getTarget() const noexcept            { return target; }
    bool isMoving() const noexcept              { return ! juce::exactlyEqual (value, target); }

    bool tick() noexcept
    {
        if (! isMoving())
            return false;

        const double t  = now();
        const float step = (float) ((t - lastTime) / duration);
        lastTime = t;
        value = value < target ? juce::jmin (target, value + step) : juce::jmax (target, value - step);
        return true;
    }

    /** Smooth ease-in-out of the current value (for 0..1 animations). */
    float eased() const noexcept { return value * value * (3.0f - 2.0f * value); }

private:
    static double now() noexcept { return juce::Time::getMillisecondCounterHiRes(); }

    double duration;
    float value, target;
    double lastTime = now();
};
