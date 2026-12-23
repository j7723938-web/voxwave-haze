#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"

#include <functional>

/** Segmented switch, one segment per choice, bound to a choice parameter or used as a tab bar.
    The active segment is a pink pill that glides to the new position in 150 ms;
    segment text and hover tint fade over the same time. */
class SegmentedButtons : public juce::Component, private juce::Timer
{
public:
    SegmentedButtons (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    {
        auto* param  = state.getParameter (paramId);
        auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param);
        jassert (choice != nullptr);

        createSegments (choice != nullptr ? choice->choices : juce::StringArray(), param->getName (64) + " ");

        attachment = std::make_unique<juce::ParameterAttachment> (*param,
            [this] (float value) { setSelected (juce::roundToInt (value)); });
        attachment->sendInitialUpdate();
        pillFrom = pillTo = (float) selected;
        pillAnim.jumpTo (1.0f);
    }

    /** Tab bar: `onSelect` is called whenever the user picks another segment. */
    SegmentedButtons (const juce::StringArray& names, int initial, std::function<void (int)> onSelect)
        : callback (std::move (onSelect))
    {
        createSegments (names, {});
        setSelected (initial);
    }

    ~SegmentedButtons() override { stopTimer(); }

    void setTooltip (const juce::String& text)
    {
        for (auto* b : buttons)
            b->setTooltip (text);
    }

    /** Tab bar only: shows another segment as selected without calling back. */
    void select (int index)
    {
        if (index != selected)
            setSelected (index);
    }

    void setSegmentTooltip (int index, const juce::String& text) { buttons[index]->setTooltip (text); }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const auto& t = VoxWaveLookAndFeel::theme (*this);
        const int count = buttons.size();
        if (count == 0)
            return;

        // Inactive segments (hover tint fades in/out)
        for (int i = 0; i < count; ++i)
        {
            const auto r = segmentBounds (i);
            g.setColour (t.knobBody.withMultipliedAlpha (1.0f + 0.8f * hover[i]->getValue()));
            g.fillRoundedRectangle (r, 6.0f);
            g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (0.5f), r.getX(), r.getY(),
                                               t.glassHighlight.withAlpha (0.0f), r.getX(), r.getCentreY(), false));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (t.panelBorder);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        }

        // Active pill
        const float pos = pillPosition();
        const auto a = segmentBounds (jlimit (0, count - 1, (int) std::floor (pos)));
        const auto b = segmentBounds (jlimit (0, count - 1, (int) std::ceil (pos)));
        const float frac = pos - std::floor (pos);
        const auto pill = a.withX (a.getX() + frac * (b.getX() - a.getX()));

        Path p;
        p.addRoundedRectangle (pill, 6.0f);
        DropShadow (t.accent.withAlpha (0.35f), 8, {}).drawForPath (g, p);
        g.setColour (t.accent);
        g.fillPath (p);
        g.setGradientFill (ColourGradient (t.glassHighlight.withMultipliedAlpha (0.6f), pill.getX(), pill.getY(),
                                           t.glassHighlight.withAlpha (0.0f), pill.getX(), pill.getCentreY(), false));
        g.fillPath (p);

        // Labels: colour fades with the pill's overlap of each segment
        g.setFont (VoxWaveLookAndFeel::font (11.0f, true, 1.0f));
        for (int i = 0; i < count; ++i)
        {
            const float onAmount = jlimit (0.0f, 1.0f, 1.0f - std::abs (pos - (float) i));
            const auto off = t.textSecondary.interpolatedWith (t.textPrimary, hover[i]->getValue());
            g.setColour (off.interpolatedWith (t.textOnAccent, onAmount));
            g.drawFittedText (buttons[i]->getButtonText(), segmentBounds (i).toNearestInt().reduced (4, 0),
                              Justification::centred, 1);
        }
    }

    void resized() override
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setBounds (segmentBounds (i).toNearestInt());
    }

    void mouseEnter (const juce::MouseEvent& e) override { updateHover (e.eventComponent, true); }
    void mouseExit  (const juce::MouseEvent& e) override { updateHover (e.eventComponent, false); }

private:
    void createSegments (const juce::StringArray& names, const juce::String& titlePrefix)
    {
        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = buttons.add (new juce::TextButton (names[i].toUpperCase()));
            b->setClickingTogglesState (false);
            b->setTitle (titlePrefix + names[i]);
            b->getProperties().set ("vwSegment", true);   // painted by this component
            b->addMouseListener (this, false);

            b->onClick = [this, i]
            {
                if (attachment != nullptr)
                    attachment->setValueAsCompleteGesture ((float) i);
                else if (i != selected)
                {
                    setSelected (i);
                    callback (i);
                }
            };
            addAndMakeVisible (b);
            hover.add (new LinearAnimation (150.0));
        }
    }

    juce::Rectangle<float> segmentBounds (int index) const
    {
        const float gap = 3.0f;
        const int count = juce::jmax (1, buttons.size());
        const float w = ((float) getWidth() - gap * (float) (count - 1)) / (float) count;
        return { (float) index * (w + gap), 0.0f, w, (float) getHeight() };
    }

    float pillPosition() const noexcept
    {
        const float e = pillAnim.eased();
        return pillFrom + e * (pillTo - pillFrom);
    }

    void updateHover (juce::Component* c, bool over)
    {
        for (int i = 0; i < buttons.size(); ++i)
            if (buttons[i] == c)
                hover[i]->setTarget (over && i != selected ? 1.0f : 0.0f);
        startTimerHz (60);
    }

    void setSelected (int index)
    {
        selected = index;
        for (int i = 0; i < buttons.size(); ++i)
        {
            buttons[i]->setToggleState (i == index, juce::dontSendNotification);
            if (i == index)
                hover[i]->setTarget (0.0f);
        }

        if (isShowing())
        {
            pillFrom = pillPosition();
            pillTo   = (float) selected;
            pillAnim.jumpTo (0.0f);
            pillAnim.setTarget (1.0f);
            startTimerHz (60);
        }
        else
        {
            pillFrom = pillTo = (float) selected;
            pillAnim.jumpTo (1.0f);
        }

        repaint();
    }

    void timerCallback() override
    {
        bool moving = pillAnim.tick();
        for (auto* h : hover)
            moving |= h->tick();

        repaint();
        if (! moving)
            stopTimer();
    }

    juce::OwnedArray<juce::TextButton> buttons;
    juce::OwnedArray<LinearAnimation> hover;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    std::function<void (int)> callback;
    int   selected = 0;
    float pillFrom = 0.0f, pillTo = 0.0f;
    LinearAnimation pillAnim { 150.0, 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentedButtons)
};
