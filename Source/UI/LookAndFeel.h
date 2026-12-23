#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

//==============================================================================
/** VoxWave Liquid-Glass look. All colours come from the current
    VoxWaveTheme (see setTheme); components fetch it via theme (component). */
class VoxWaveLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxWaveLookAndFeel() { setTheme (VoxWaveTheme::dark()); }

    //==========================================================================
    void setTheme (const VoxWaveTheme& t)
    {
        currentTheme = t;

        setColour (juce::ResizableWindow::backgroundColourId, t.backgroundBottom);
        setColour (juce::Label::textColourId, t.textPrimary);

        setColour (juce::TextButton::buttonColourId,   t.knobBody);
        setColour (juce::TextButton::buttonOnColourId, t.accent);
        setColour (juce::TextButton::textColourOffId,  t.textSecondary);
        setColour (juce::TextButton::textColourOnId,   t.textOnAccent);

        setColour (juce::ComboBox::backgroundColourId,     t.knobBody);
        setColour (juce::ComboBox::outlineColourId,        t.panelBorder);
        setColour (juce::ComboBox::textColourId,           t.textPrimary);
        setColour (juce::ComboBox::arrowColourId,          t.textSecondary);
        setColour (juce::ComboBox::focusedOutlineColourId, t.accent);

        setColour (juce::PopupMenu::backgroundColourId,            t.popupBackground);
        setColour (juce::PopupMenu::textColourId,                  t.textPrimary);
        setColour (juce::PopupMenu::headerTextColourId,            t.textSecondary);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, t.accent);
        setColour (juce::PopupMenu::highlightedTextColourId,       t.textOnAccent);

        setColour (juce::Slider::rotarySliderFillColourId,    t.accent);
        setColour (juce::Slider::rotarySliderOutlineColourId, t.knobArcBg);

        setColour (juce::TextEditor::backgroundColourId,      t.knobBody);
        setColour (juce::TextEditor::textColourId,            t.textPrimary);
        setColour (juce::TextEditor::highlightColourId,       t.accent.withAlpha (0.4f));
        setColour (juce::TextEditor::highlightedTextColourId, t.textPrimary);
        setColour (juce::TextEditor::outlineColourId,         t.panelBorder);
        setColour (juce::TextEditor::focusedOutlineColourId,  t.accent.withAlpha (0.6f));
        setColour (juce::CaretComponent::caretColourId,       t.accent);

        setColour (juce::TooltipWindow::backgroundColourId, t.popupBackground);
        setColour (juce::TooltipWindow::textColourId,       t.textPrimary);
        setColour (juce::TooltipWindow::outlineColourId,    t.panelBorder);

        setColour (juce::AlertWindow::backgroundColourId, t.popupBackground);
        setColour (juce::AlertWindow::textColourId,       t.textPrimary);
        setColour (juce::AlertWindow::outlineColourId,    t.panelBorder);
    }

    const VoxWaveTheme& getTheme() const noexcept { return currentTheme; }

    /** Theme of the LookAndFeel a component is using (dark if it isn't ours). */
    static const VoxWaveTheme& theme (const juce::Component& c)
    {
        if (auto* lf = dynamic_cast<const VoxWaveLookAndFeel*> (&c.getLookAndFeel()))
            return lf->currentTheme;

        static const VoxWaveTheme fallback = VoxWaveTheme::dark();
        return fallback;
    }

    //==========================================================================
    /** System UI font: SF Pro (if installed) / Helvetica Neue on macOS, Segoe UI
        on Windows. Nothing is embedded, which keeps the binary small. */
    static const juce::String& uiFontFamily()
    {
        static const juce::String family = []
        {
            const auto available = juce::Font::findAllTypefaceNames();
            for (const auto* candidate : { "SF Pro Display", "SF Pro", "SF Pro Text", "Helvetica Neue", "Segoe UI" })
                if (available.contains (candidate))
                    return juce::String (candidate);
            return juce::Font::getDefaultSansSerifFontName();
        }();
        return family;
    }

    /** Font sized like CSS `font-size` in px (JUCE heights include ascent + descent). */
    static juce::Font font (float cssPx, bool bold = false, float letterSpacingPx = 0.0f)
    {
        const float height = cssPx * 1.2f;
        // Legacy metrics: the VoxWave 808 is built with JUCE 7, this keeps text the same size
        juce::Font f (juce::FontOptions (uiFontFamily(), height, bold ? juce::Font::bold : juce::Font::plain)
                          .withMetricsKind (juce::TypefaceMetricsKind::legacy));
        if (letterSpacingPx != 0.0f)
            f.setExtraKerningFactor (letterSpacingPx / height);
        return f;
    }

    //==========================================================================
    // Liquid Glass panel
    //==========================================================================
    static constexpr float panelRadius = 12.0f;

    /** Draws a drop shadow only *outside* the shape, so it doesn't darken
        translucent glass sitting on top of it. */
    static void drawShadowOutside (juce::Graphics& g, const juce::Path& shape, const juce::DropShadow& shadow)
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRectangle (shape.getBounds().expanded ((float) shadow.radius * 2.0f + 16.0f));
        clip.addPath (shape);
        clip.setUsingNonZeroWinding (false);
        g.reduceClipRegion (clip);
        shadow.drawForPath (g, shape);
    }

    /** Soft drop shadow below a panel (strength > 1 = element sits higher). */
    static void drawPanelShadow (juce::Graphics& g, const VoxWaveTheme& t,
                                 juce::Rectangle<float> r, float radius, float strength = 1.0f)
    {
        juce::Path p;
        p.addRoundedRectangle (r, radius);
        drawShadowOutside (g, p, juce::DropShadow (t.shadow.withMultipliedAlpha (strength),
                                                   juce::roundToInt (t.shadowRadius * (strength > 1.0f ? 1.6f : 1.0f)),
                                                   { 0, juce::roundToInt (2.0f * strength) }));
    }

    /** Glass panel: translucent fill, specular highlight towards the top,
        a 1 px "cut edge" light line and a hairline border.
        hover (0..1) brightens the highlight. */
    static void drawGlassPanel (juce::Graphics& g, const VoxWaveTheme& t,
                                juce::Rectangle<float> r, float hover = 0.0f, float radius = panelRadius)
    {
        using namespace juce;

        // 1. Fill
        g.setColour (t.panelFill);
        g.fillRoundedRectangle (r, radius);

        // 2. Specular highlight: light gradient fading out over the top 35 %
        const auto hl = t.glassHighlight.interpolatedWith (t.glassHighlightStrong, hover);
        g.setGradientFill (ColourGradient (hl.withMultipliedAlpha (0.55f), r.getX(), r.getY(),
                                           hl.withAlpha (0.0f), r.getX(), r.getY() + r.getHeight() * 0.35f, false));
        g.fillRoundedRectangle (r, radius);

        // 3. Inner light edge at the top (1 px), fading out towards the corners
        {
            const float y = r.getY() + 1.0f;
            ColourGradient edge (hl.withAlpha (0.0f), r.getX() + radius * 0.5f, y,
                                 hl.withAlpha (0.0f), r.getRight() - radius * 0.5f, y, false);
            edge.addColour (0.2, hl);
            edge.addColour (0.8, hl);
            g.setGradientFill (edge);
            g.fillRect (Rectangle<float> (r.getX() + radius * 0.5f, y, r.getWidth() - radius, 1.0f));
        }

        // 4. Border
        g.setColour (t.panelBorder.interpolatedWith (hl, hover * 0.35f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    //==========================================================================
    // Knobs
    //==========================================================================
    struct KnobGeometry
    {
        juce::Point<float> centre;
        float arcWidth, arcRadius, bodyRadius;
        juce::Rectangle<float> body() const { return juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f).withCentre (centre); }
    };

    /** Geometry for a knob drawn into the given slider bounds (shared with the editor's shadow layer). */
    static KnobGeometry knobGeometry (juce::Rectangle<float> sliderBounds, bool large)
    {
        const auto bounds = sliderBounds.reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        KnobGeometry k;
        k.centre     = bounds.getCentre();
        k.arcWidth   = large ? 3.0f : 2.5f;
        k.arcRadius  = radius - k.arcWidth;
        k.bodyRadius = k.arcRadius - (large ? 16.0f : 10.0f);
        return k;
    }

    /** Glass knob body: faint radial dome gradient, specular spot top-left, rim. */
    static void drawGlassKnobBody (juce::Graphics& g, const VoxWaveTheme& t,
                                   const KnobGeometry& k, bool hover, bool lit)
    {
        using namespace juce;
        const float cx = k.centre.x, cy = k.centre.y, r = k.bodyRadius;
        const auto body = k.body();

        g.setColour (lit ? t.accent : t.knobBody);
        g.fillEllipse (body);

        // Dome: centre-top slightly lighter, fading towards the rim
        g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (0.45f), cx, cy - r * 0.3f,
                                           t.glassHighlight.withAlpha (0.0f), cx, cy + r, true));
        g.fillEllipse (body);

        // Specular spot top-left (like light on a glass sphere)
        const float hr = r * 0.35f, hx = cx - r * 0.25f, hy = cy - r * 0.3f;
        g.setGradientFill (ColourGradient (t.glassHighlightStrong.withMultipliedAlpha (hover ? 0.9f : 0.6f), hx, hy,
                                           t.glassHighlightStrong.withAlpha (0.0f), hx + hr, hy + hr, true));
        g.fillEllipse (hx - hr * 1.45f, hy - hr * 1.45f, hr * 2.9f, hr * 2.9f);

        // Upper rim light (glass edge catching light)
        Path rim;
        rim.addCentredArc (cx, cy, r - 1.5f, r - 1.5f, 0.0f,
                           -MathConstants<float>::pi * 0.38f, MathConstants<float>::pi * 0.38f, true);
        g.setColour (t.glassHighlight);
        g.strokePath (rim, PathStrokeType (1.0f, PathStrokeType::curved, PathStrokeType::rounded));

        g.setColour (hover ? t.accent.withAlpha (0.45f) : t.knobBorder);
        g.drawEllipse (body.reduced (0.5f), 1.0f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle,
                           juce::Slider& slider) override
    {
        using namespace juce;
        const auto& t = currentTheme;

        const bool large = slider.getProperties().contains ("vwLarge");
        const bool lit   = slider.getProperties().contains ("vwLit");   // body filled with the accent colour
        const bool hover = slider.isMouseOverOrDragging();
        const auto k = knobGeometry (Rectangle<float> ((float) x, (float) y, (float) width, (float) height), large);

        // Smoothly interpolated display position (set by GlassKnob), falls back to the real one
        if (const auto* v = slider.getProperties().getVarPointer ("vwDisplayPos"))
            sliderPos = (float) static_cast<double> (*v);

        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        const auto& c = k.centre;

        // Background arc
        Path track;
        track.addCentredArc (c.x, c.y, k.arcRadius, k.arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (t.knobArcBg);
        g.strokePath (track, PathStrokeType (k.arcWidth, PathStrokeType::curved, PathStrokeType::rounded));

        // Active arc (+ soft glow), from the start or, for bipolar knobs, from the centre
        const bool bipolar = slider.getProperties().contains ("vwBipolar");
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.003f)
        {
            Path value;
            value.addCentredArc (c.x, c.y, k.arcRadius, k.arcRadius, 0.0f, from, angle, true);
            g.setColour (t.accent.withAlpha (hover ? 0.28f : 0.18f));
            g.strokePath (value, PathStrokeType (k.arcWidth + 5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (t.accent);
            g.strokePath (value, PathStrokeType (k.arcWidth, PathStrokeType::curved, PathStrokeType::rounded));
        }

        drawGlassKnobBody (g, t, k, hover, lit);

        // Position indicator dot
        const float dotRadius = large ? 3.0f : 2.2f;
        const float dotDist   = k.bodyRadius - (large ? 11.0f : 7.0f);
        const Point<float> dot (c.x + dotDist * std::sin (angle), c.y - dotDist * std::cos (angle));
        g.setColour (lit ? t.textOnAccent : t.knobIndicator);
        g.fillEllipse (Rectangle<float> (dotRadius * 2.0f, dotRadius * 2.0f).withCentre (dot));

        // Value inside the knob. "35.0 %  (+10.5 dB)" is split into two lines.
        const auto valueText = slider.getTextFromValue (slider.getValue());
        const auto main = valueText.upToFirstOccurrenceOf ("(", false, false).trim();
        const auto sub  = valueText.fromFirstOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false).trim();

        auto textArea = k.body().reduced (k.bodyRadius * 0.25f);
        g.setColour (lit ? t.textOnAccent : t.textPrimary);
        if (sub.isEmpty())
        {
            g.setFont (font (12.0f, true));
            g.drawFittedText (main, textArea.toNearestInt(), Justification::centred, 1);
        }
        else
        {
            g.setFont (font (large ? 16.0f : 12.0f, true));
            g.drawText (main, textArea.withBottom (c.y + 2.0f), Justification::centredBottom);
            g.setColour (t.textSecondary);
            g.setFont (font (11.0f));
            g.drawText (sub, textArea.withTop (c.y + 4.0f), Justification::centredTop);
        }
    }

    //==========================================================================
    // Buttons (6 px radius – concentric inside the 12 px panels)
    //==========================================================================
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                               bool isMouseOver, bool isButtonDown) override
    {
        using namespace juce;
        const auto& t = currentTheme;

        // Segments of the mode selector are painted by the selector itself
        if (button.getProperties().contains ("vwSegment"))
            return;

        const auto r  = button.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = button.getToggleState();
        const float corner = 6.0f;

        auto fill = on ? t.accent : t.knobBody;
        if (isButtonDown)      fill = on ? fill.darker (0.15f) : fill.withMultipliedAlpha (1.6f);
        else if (isMouseOver)  fill = on ? fill.brighter (0.1f) : fill.withMultipliedAlpha (1.4f);

        Path p;
        const bool flatL = button.isConnectedOnLeft(), flatR = button.isConnectedOnRight();
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), corner, corner,
                               ! flatL, ! flatR, ! flatL, ! flatR);

        if (on)
            DropShadow (t.accent.withAlpha (0.35f), 8, {}).drawForPath (g, p);

        g.setColour (fill);
        g.fillPath (p);

        // Glass sheen on the upper half
        g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (on ? 0.6f : 0.5f), r.getX(), r.getY(),
                                           t.glassHighlight.withAlpha (0.0f), r.getX(), r.getCentreY(), false));
        g.fillPath (p);

        g.setColour (on ? t.accent.brighter (0.2f)
                        : (isMouseOver ? t.accent.withAlpha (0.6f) : t.panelBorder));
        g.strokePath (p, PathStrokeType (1.0f));
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool isMouseOver, bool) override
    {
        if (button.getProperties().contains ("vwSegment"))
            return;

        const auto& t = currentTheme;
        const bool on = button.getToggleState();
        g.setFont (getTextButtonFont (button, button.getHeight()));
        g.setColour (on ? t.textOnAccent : (isMouseOver ? t.textPrimary : t.textSecondary));
        g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4, 0),
                          juce::Justification::centred, 1);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return font (juce::jmin (11.0f, (float) buttonHeight * 0.4f), true, 1.0f);
    }

    //==========================================================================
    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace juce;
        const auto& t = currentTheme;
        const auto r = Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        const bool hover = box.isMouseOver (true);

        g.setColour (hover ? t.knobBody.withMultipliedAlpha (1.4f) : t.knobBody);
        g.fillRoundedRectangle (r, 6.0f);
        g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (0.5f), r.getX(), r.getY(),
                                           t.glassHighlight.withAlpha (0.0f), r.getX(), r.getCentreY(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (hover || box.hasKeyboardFocus (true) ? t.accent.withAlpha (0.6f) : t.panelBorder);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);

        Path arrow;
        const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.0f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (t.textSecondary);
        g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawCornerResizer (juce::Graphics& g, int width, int height, bool isMouseOver, bool isMouseDragging) override
    {
        g.setColour (isMouseOver || isMouseDragging ? currentTheme.accent : currentTheme.textInactive);
        for (const auto inset : { 5.0f, 9.0f })
            g.drawLine ((float) width - 3.0f - inset, (float) height - 4.0f, (float) width - 4.0f, (float) height - 3.0f - inset, 1.2f);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (currentTheme.popupBackground);
        g.setColour (currentTheme.panelBorder);
        g.drawRect (0, 0, width, height, 1);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override   { return font (12.0f, true); }
    juce::Font getPopupMenuFont() override                  { return font (13.0f); }
    juce::Font getLabelFont (juce::Label& l) override       { return l.getFont(); }

    //==========================================================================
    // Vertical glass sliders (GlassSlider)
    //==========================================================================
    static constexpr float sliderThumbRadius = 9.0f;   // 18 px glass thumb
    static constexpr float sliderTrackWidth  = 6.0f;

    int getSliderThumbRadius (juce::Slider& slider) override
    {
        return slider.getProperties().contains ("vwGlassSlider") ? juce::roundToInt (sliderThumbRadius) + 1
                                                                 : LookAndFeel_V4::getSliderThumbRadius (slider);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        using namespace juce;

        if (! slider.getProperties().contains ("vwGlassSlider") || style != Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
            return;
        }

        const auto& t = currentTheme;
        const bool hover = slider.isMouseOverOrDragging();
        const bool bipolar = slider.getProperties().contains ("vwBipolar");
        const float cx = (float) x + (float) width * 0.5f;
        const float top = (float) y, bottom = (float) (y + height);

        // Smoothly interpolated display position (set by GlassSlider), falls back to the real one
        if (const auto* v = slider.getProperties().getVarPointer ("vwDisplayPos"))
            sliderPos = bottom - (float) static_cast<double> (*v) * (bottom - top);

        // Glass track
        const auto track = Rectangle<float> (cx - sliderTrackWidth * 0.5f, top - sliderTrackWidth * 0.5f,
                                             sliderTrackWidth, bottom - top + sliderTrackWidth);
        g.setColour (hover ? t.knobArcBg.withMultipliedAlpha (1.5f) : t.knobArcBg);
        g.fillRoundedRectangle (track, sliderTrackWidth * 0.5f);
        g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (hover ? 0.9f : 0.5f), track.getX(), 0.0f,
                                           t.glassHighlight.withAlpha (0.0f), track.getRight(), 0.0f, false));
        g.fillRoundedRectangle (track, sliderTrackWidth * 0.5f);
        g.setColour (hover ? t.accent.withAlpha (0.35f) : t.panelBorder);
        g.drawRoundedRectangle (track.reduced (0.5f), sliderTrackWidth * 0.5f, 1.0f);

        // Centre detent for bipolar sliders
        const float centreY = (top + bottom) * 0.5f;
        if (bipolar)
        {
            g.setColour (t.textInactive);
            g.fillRect (Rectangle<float> (cx - 8.0f, centreY - 0.5f, 16.0f, 1.0f));
        }

        // Active track: from the centre (bipolar) or the bottom to the thumb
        const float from = bipolar ? centreY : bottom;
        if (std::abs (sliderPos - from) > 0.5f)
        {
            const auto active = Rectangle<float> (cx - 1.5f, jmin (from, sliderPos), 3.0f, std::abs (sliderPos - from));
            Path p;
            p.addRoundedRectangle (active, 1.5f);
            DropShadow (t.accent.withAlpha (hover ? 0.45f : 0.3f), 6, {}).drawForPath (g, p);
            g.setColour (t.accent);
            g.fillPath (p);
        }

        // Glass thumb (same body as the knobs)
        KnobGeometry k;
        k.centre = { cx, sliderPos };
        k.bodyRadius = sliderThumbRadius;
        k.arcRadius = k.arcWidth = 0.0f;

        Path thumb;
        thumb.addEllipse (k.body());
        drawShadowOutside (g, thumb, DropShadow (t.shadow.withMultipliedAlpha (1.4f), 5, { 0, 2 }));
        g.setColour (t.popupBackground.withAlpha (0.85f)); // keeps the track from shining through
        g.fillEllipse (k.body());
        drawGlassKnobBody (g, t, k, hover, false);

        g.setColour (hover ? t.accent : t.knobIndicator);
        g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (k.centre));
    }

private:
    VoxWaveTheme currentTheme;
};
