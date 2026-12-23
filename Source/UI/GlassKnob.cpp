#include "GlassKnob.h"

namespace
{
    constexpr int knobOverlap = 4; // the arc starts 4 px inside the slider bounds
}

GlassKnob::GlassKnob (const juce::String& title, juce::AudioProcessorValueTreeState& state,
                      const juce::String& parameterID, std::optional<double> litWhen)
    : titleText (title.toUpperCase()),
      litValue (litWhen),
      attachment (state, parameterID, slider)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    slider.setTitle (title);
    addAndMakeVisible (slider);

    displayPosition = slider.valueToProportionOfLength (slider.getValue());
    slider.getProperties().set ("vwDisplayPos", displayPosition);
    slider.onValueChange = [this] { valueChanged(); };
    valueChanged();
}

void GlassKnob::valueChanged()
{
    if (litValue.has_value())
    {
        if (juce::approximatelyEqual (slider.getValue(), *litValue))
            slider.getProperties().set ("vwLit", true);
        else
            slider.getProperties().remove ("vwLit");
    }

    startTimerHz (60);
    slider.repaint();
}

void GlassKnob::setLarge (bool large)
{
    if (large)
        slider.getProperties().set ("vwLarge", true);
    else
        slider.getProperties().remove ("vwLarge");

    slider.repaint();
}

void GlassKnob::place (juce::Point<int> topCentre, int knobSize)
{
    setBounds (topCentre.x - knobSize / 2, topCentre.y, knobSize, titleHeight - knobOverlap + knobSize);
    slider.setBounds (0, titleHeight - knobOverlap, knobSize, knobSize);
}

void GlassKnob::paint (juce::Graphics& g)
{
    g.setColour (VoxWaveLookAndFeel::theme (*this).textSecondary);
    g.setFont (VoxWaveLookAndFeel::font (10.0f, true, 2.0f));
    g.drawText (titleText, 0, 0, getWidth() + 2, titleHeight, juce::Justification::centredTop); // +2: trailing letter-spacing
}

bool GlassKnob::hitTest (int x, int y)
{
    // Only the round part reacts, so overlapping bounds never steal each other's clicks.
    return slider.getBounds().getCentre().getDistanceFrom ({ x, y }) <= slider.getWidth() / 2;
}

VoxWaveLookAndFeel::KnobGeometry GlassKnob::getGeometryInParent() const
{
    auto k = VoxWaveLookAndFeel::knobGeometry (slider.getLocalBounds().toFloat(), slider.getProperties().contains ("vwLarge"));
    k.centre += (slider.getPosition() + getPosition()).toFloat();
    return k;
}

void GlassKnob::timerCallback()
{
    const auto target = slider.valueToProportionOfLength (slider.getValue());
    displayPosition += 0.35 * (target - displayPosition);

    if (std::abs (target - displayPosition) < 0.001)
    {
        displayPosition = target;
        stopTimer();
    }

    slider.getProperties().set ("vwDisplayPos", displayPosition);
    slider.repaint();
}
