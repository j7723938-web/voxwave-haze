#include "PluginEditor.h"

namespace
{
    constexpr auto lightModeKey = "lightMode", editorWidthKey = "editorWidth", tabKey = "detailTab";
    constexpr int userPresetIdOffset = 1000;

    const VoxWaveTheme& darkTheme()  { static const auto t = VoxWaveTheme::dark();  return t; }
    const VoxWaveTheme& lightTheme() { static const auto t = VoxWaveTheme::light(); return t; }

    juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "VoxWave Haze";
        options.filenameSuffix = "settings";
        options.folderName = "VoxWave";
        options.osxLibrarySubFolder = "Application Support";
        options.millisecondsBeforeSaving = 500;
        return options;
    }
}

UserSettings::UserSettings() : file (settingsOptions()) {}

//==============================================================================
SavePresetSheet::SavePresetSheet()
{
    nameField.setFont (VoxWaveLookAndFeel::font (13.0f));
    nameField.setJustification (juce::Justification::centredLeft);
    nameField.setIndents (10, 0);
    nameField.setInputRestrictions (60);
    nameField.setTitle ("Preset name");
    nameField.onTextChange = [this] { updateState(); };
    nameField.onReturnKey  = [this] { confirm(); };
    nameField.onEscapeKey  = [this] { close(); };
    cancelButton.onClick   = [this] { close(); };
    saveButton.onClick     = [this] { confirm(); };

    for (auto* c : std::initializer_list<juce::Component*> { &nameField, &cancelButton, &saveButton })
        addAndMakeVisible (c);
}

void SavePresetSheet::open (const juce::String& suggestedName)
{
    nameField.applyFontToAllText (nameField.getFont());
    nameField.applyColourToAllText (findColour (juce::TextEditor::textColourId));
    nameField.setText (suggestedName, juce::dontSendNotification);
    updateState();
    setVisible (true);
    toFront (false);
    nameField.grabKeyboardFocus();
    nameField.selectAll();
}

void SavePresetSheet::updateState()
{
    const auto file = PresetManager::getFileForName (nameField.getText());
    const auto isFactory = PresetManager::getFactoryNames().contains (file.getFileNameWithoutExtension(), true);
    const auto exists = file.existsAsFile();

    hint = isFactory ? "This name belongs to a factory preset" : exists ? "Replaces the existing preset" : "";
    saveButton.setButtonText (exists && ! isFactory ? "REPLACE" : "SAVE");
    saveButton.setEnabled (file != juce::File() && ! isFactory);
    saveButton.setAlpha (saveButton.isEnabled() ? 1.0f : 0.4f);
    repaint();
}

void SavePresetSheet::confirm()
{
    if (! saveButton.isEnabled())
        return;

    const auto file = PresetManager::getFileForName (nameField.getText());
    close();
    onSave (file);
}

void SavePresetSheet::close()
{
    setVisible (false);
}

void SavePresetSheet::mouseDown (const juce::MouseEvent& e)
{
    if (! getSheetBounds().contains (e.getPosition()))
        close();
}

void SavePresetSheet::paint (juce::Graphics& g)
{
    const auto& t = VoxWaveLookAndFeel::theme (*this);
    const auto sheet = getSheetBounds().toFloat();

    g.fillAll (juce::Colours::black.withAlpha (0.45f));
    g.setColour (t.popupBackground);
    g.fillRoundedRectangle (sheet, VoxWaveLookAndFeel::panelRadius);
    g.setColour (t.panelBorder);
    g.drawRoundedRectangle (sheet.reduced (0.5f), VoxWaveLookAndFeel::panelRadius, 1.0f);

    auto text = getSheetBounds().reduced (20, 14);
    g.setColour (t.textSecondary);
    g.setFont (VoxWaveLookAndFeel::font (10.0f, true, 2.0f));
    g.drawText ("SAVE PRESET", text.removeFromTop (16), juce::Justification::centred);

    g.setFont (VoxWaveLookAndFeel::font (10.0f));
    g.drawText (hint, text.withTop (nameField.getBottom() + 2).withHeight (16), juce::Justification::centredLeft);
}

void SavePresetSheet::resized()
{
    auto area = getSheetBounds().reduced (20, 14);
    area.removeFromTop (24);
    nameField.setBounds (area.removeFromTop (32));

    auto buttons = area.removeFromBottom (32);
    cancelButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 4));
    saveButton.setBounds (buttons.withTrimmedLeft (8));
}

//==============================================================================
HazeView::HazeView (VoxWaveHazeProcessor& p)
    : processor (p),
      fill  ("Fill",  p.apvts, ParamID::fill),
      blend ("Blend", p.apvts, ParamID::blend),
      duck  ("Duck",  p.apvts, ParamID::duck),
      tone  ("Tone",  p.apvts, ParamID::tone),
      space ("Space", p.apvts, ParamID::space),
      width ("Width", p.apvts, ParamID::width),
      echoSize    ("Size",     p.apvts, ParamID::echoSize),
      echoScatter ("Scatter",  p.apvts, ParamID::echoScatter),
      density     ("Density",  p.apvts, ParamID::density),
      move        ("Move",     p.apvts, ParamID::move),
      age         ("Age",      p.apvts, ParamID::age),
      spaceMix    ("Mix",      p.apvts, ParamID::spaceMix),
      spaceSize   ("Size",     p.apvts, ParamID::spaceSize),
      feedback    ("Feedback", p.apvts, ParamID::feedback),
      sense       ("Sense",    p.apvts, ParamID::sense),
      release     ("Release",  p.apvts, ParamID::release),
      lowCut      ("Low Cut",  p.apvts, ParamID::lowCut),
      echoMemory (p.apvts, ParamID::echoMemory),
      echoPitch  (p.apvts, ParamID::echoPitch),
      delayTime  (p.apvts, ParamID::delayTime),
      hold       (p.apvts, ParamID::hold),
      soloAttachment    (p.apvts, ParamID::solo, solo),
      spaceOnAttachment (p.apvts, ParamID::spaceOn, spaceOn),
      display ([&p] (HazeEngine::DisplayPoint* points, int count) { return p.readDisplay (points, count); })
{
    setOpaque (true);

    fill.setLarge (true);
    tone.setBipolar();

    fill.setTooltip ("How much texture fills the quiet spots of your beat.");
    blend.setTooltip ("Left: texture made from your own beat. Right: the material chosen below.");
    duck.setTooltip ("How far the texture steps back while the beat is playing.");
    tone.setTooltip ("Makes the texture darker to the left and brighter to the right.");
    space.setTooltip ("Puts echo and room around the texture, never around the beat.");
    width.setTooltip ("How wide the texture spreads between the speakers; 0 % is mono.");
    solo.setTooltip ("Plays only the texture, so you can hear what is being added.");
    spaceOn.setTooltip ("Switches the echo and room on or off.");
    sourceBox.setTooltip ("The kind of noise or object you hear on the MATERIAL side.");

    echoSize.setTooltip ("Short grains sound sandy and nervous, long ones smoother and closer to the melody.");
    echoScatter.setTooltip ("More scatter sounds looser and wider, with some grains playing backwards.");
    echoMemory.setTooltip ("How far back the echo listens; short stays close to the current chord.");
    echoPitch.setTooltip ("Plays the echo an octave lower, as it is, an octave higher, or mixed.");
    typeBox.setTooltip ("The kind of noise or object you hear on the MATERIAL side.");
    density.setTooltip ("How much is happening, from a few single sounds to a busy layer.");
    move.setTooltip ("How strongly loudness, tone and position drift around over time.");
    age.setTooltip ("Makes the material sound older: duller, warmer and a little wobbly.");
    spaceMix.setTooltip ("Left you hear clear echoes, right a soft room.");
    spaceSize.setTooltip ("From a small, short room to a huge, long one.");
    delayTime.setTooltip ("The rhythm of the echoes, in time with your song.");
    feedback.setTooltip ("How many times each echo repeats before it is gone.");
    sense.setTooltip ("Higher values make the texture step back for quieter sounds too.");
    release.setTooltip ("How quickly the texture comes back after a note or drum has ended.");
    lowCut.setTooltip ("Removes everything below this pitch from the texture, so the bass stays clean.");
    hold.setTooltip ("How long the texture keeps playing after the beat goes silent.");
    dice.setTooltip ("Rolls new settings for the open tab only.");
    display.setTooltip ("The last four seconds: your beat in grey, the texture in pink.");

    solo.setClickingTogglesState (true);
    spaceOn.setClickingTogglesState (true);

    // Both dropdowns control the same parameter
    if (const auto* material = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (ParamID::material)))
        for (auto* box : { &sourceBox, &typeBox })
        {
            for (int i = 0; i < material->choices.size(); ++i)
                box->addItem (material->choices[i].toUpperCase(), i + 1);
            box->setJustificationType (juce::Justification::centred);
            box->setTitle ("Material");
        }
    sourceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ParamID::material, sourceBox);
    typeAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ParamID::material, typeBox);

    currentTab = juce::jlimit (0, (int) numTabs - 1, settings->file.getIntValue (tabKey, tabEcho));
    tabs = std::make_unique<SegmentedButtons> (juce::StringArray { "Echo", "Material", "Space", "Gaps" }, currentTab, [this] (int tab)
    {
        settings->file.setValue (tabKey, tab);
        showTab (tab);
    });
    tabs->setSegmentTooltip (tabEcho, "Fine-tunes the texture made from your own beat.");
    tabs->setSegmentTooltip (tabMaterial, "Fine-tunes the noise or object layer.");
    tabs->setSegmentTooltip (tabSpace, "Fine-tunes the echo and room around the texture.");
    tabs->setSegmentTooltip (tabGaps, "Fine-tunes when the texture makes room for the beat.");

    tabControls = { { { &echoSize, &echoScatter, &echoMemory, &echoPitch },
                      { &typeBox, &sampleButton, &density, &move, &age },
                      { &spaceMix, &spaceSize, &delayTime, &feedback },
                      { &sense, &release, &lowCut, &hold } } };
    tabKnobs = { { { &echoSize, &echoScatter }, { &density, &move, &age }, { &spaceMix, &spaceSize, &feedback }, { &sense, &release, &lowCut } } };

    dice.onClick = [this] { rollDice(); };
    sampleButton.onClick = [this] { chooseSample(); };

    presetBox.setJustificationType (juce::Justification::centred);
    presetBox.setTitle ("Preset");
    presetBox.onChange = [this] { presetSelected(); };

    previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    nextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    previousButton.setTitle ("Previous preset");
    nextButton.setTitle ("Next preset");
    presetBox.setTooltip ("Ready-made sounds, sorted by style.");
    previousButton.setTooltip ("Loads the previous preset.");
    nextButton.setTooltip ("Loads the next preset.");
    saveButton.setTooltip ("Saves the current sound as your own preset.");
    loadButton.setTooltip ("Opens a preset file from disk.");
    previousButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick     = [this] { stepPreset (+1); };
    loadButton.onClick     = [this] { loadPresetFromFile(); };
    themeButton.onClick    = [this] { toggleTheme(); };

    saveButton.onClick = [this]
    {
        const auto isFactory = PresetManager::getFactoryNames().contains (shownPresetName);
        saveSheet.open (isFactory ? juce::String ("My Preset") : shownPresetName);
    };

    saveSheet.onSave = [this] (const juce::File& file)
    {
        if (! processor.presets.save (file))
            showError ("The preset could not be saved to\n" + file.getFullPathName());

        refreshPresetList();
    };

    for (auto* c : std::initializer_list<juce::Component*> { &fill, &solo, &blend, &sourceBox, &duck, &tone, &space, &spaceOn, &width,
                                                            tabs.get(), &dice, &display,
                                                            &presetBox, &previousButton, &nextButton, &saveButton, &loadButton, &themeButton })
        addAndMakeVisible (c);

    for (const auto& controls : tabControls)
        for (auto* c : controls)
            addChildComponent (c);

    addChildComponent (saveSheet);

    // After adding the children, so that all of them are notified
    setLookAndFeel (&lookAndFeel);
    themeBlend.jumpTo (isLightMode() ? 1.0f : 0.0f);
    applyTheme();

    refreshPresetList();
    updateSampleButton();
    addMouseListener (this, true); // panel hover, also while the mouse is over a control

    setSize (designWidth, designHeight);
    showTab (currentTab);
    startTimerHz (60);
}

HazeView::~HazeView()
{
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
void HazeView::resized()
{
    auto area = getLocalBounds();
    headerArea = area.removeFromTop (72);
    const auto footerArea = area.removeFromBottom (52);

    {
        auto h = headerArea.reduced (16, 20);
        previousButton.setBounds (h.removeFromLeft (24));
        presetBox.setBounds (h.removeFromLeft (142));
        nextButton.setBounds (h.removeFromLeft (24));
        h.removeFromLeft (8);
        saveButton.setBounds (h.removeFromLeft (48));
        h.removeFromLeft (4);
        loadButton.setBounds (h.removeFromLeft (48));
        themeButton.setBounds (h.removeFromRight (h.getHeight()));
    }

    {
        panels[panelFooter] = footerArea.toFloat().withTrimmedBottom (6.0f).reduced (16.0f, 2.0f);
        auto f = panels[panelFooter].toNearestInt().reduced (12, 7);
        legendArea = f.removeFromLeft (76);
        display.setBounds (f);
    }

    const auto body = area.toFloat().reduced (16.0f, 0.0f).withTrimmedTop (6.0f).withTrimmedBottom (8.0f);
    constexpr float gap = 10.0f, detailHeight = 146.0f;

    // Top row: FILL | SOURCE | SHAPE | SPACE
    const auto topRow = body.withTrimmedBottom (detailHeight + gap);
    {
        constexpr std::array<float, 4> panelWidths { 198.0f, 184.0f, 208.0f, 208.0f };
        auto x = topRow.getX();
        for (size_t i = 0; i < panelWidths.size(); ++i)
        {
            panels[i] = topRow.withX (x).withWidth (panelWidths[i]);
            x += panelWidths[i] + gap;
        }
    }

    const auto top = juce::roundToInt (topRow.getY()), bottom = juce::roundToInt (topRow.getBottom());
    const auto centreOf = [this] (int panel) { return juce::roundToInt (panels[(size_t) panel].getCentreX()); };
    constexpr int buttonHeight = 26, margin = 14;
    const auto buttonTop = bottom - margin - buttonHeight;

    fill.place ({ centreOf (panelFill), top + 12 }, 156);
    solo.setBounds (centreOf (panelFill) - 40, buttonTop, 80, buttonHeight);

    blend.place ({ centreOf (panelSource), top + 12 }, 134);
    blendLabelArea = { centreOf (panelSource) - 84, blend.getBottom() - 14, 168, 14 };
    sourceBox.setBounds (centreOf (panelSource) - 66, buttonTop, 132, buttonHeight);

    // Two knobs side by side
    const auto placePair = [&] (GlassKnob& a, GlassKnob& b, int panel, int y)
    {
        const auto r = panels[(size_t) panel];
        a.place ({ juce::roundToInt (r.getX() + r.getWidth() * 0.26f), y }, 100);
        b.place ({ juce::roundToInt (r.getX() + r.getWidth() * 0.74f), y }, 100);
    };
    const auto pairTop = top + (bottom - top - GlassKnob::titleHeight - 100) / 2;
    placePair (duck, tone, panelShape, pairTop);
    placePair (space, width, panelSpace, pairTop);
    spaceOn.setBounds (space.getBounds().getCentreX() - 30, buttonTop, 60, buttonHeight);

    // Detail row: tabs and DICE on top, four controls below
    {
        panels[panelDetail] = body.withTop (body.getBottom() - detailHeight);
        auto r = panels[panelDetail].toNearestInt().reduced (14, 10);
        auto bar = r.removeFromTop (24);
        dice.setBounds (bar.removeFromRight (64));
        tabs->setBounds (bar.removeFromLeft (400));
        r.removeFromTop (6);

        captions.clear();
        constexpr int knobSize = 88;

        // Columns by weight: segmented switches need more room than knobs
        const auto place = [&] (int tab, std::initializer_list<std::pair<juce::Component*, float>> controls)
        {
            auto total = 0.0f;
            for (const auto& c : controls)
                total += c.second;

            auto x = (float) r.getX();
            for (const auto& [component, weight] : controls)
            {
                const auto columnWidth = (float) r.getWidth() * weight / total;
                const auto column = juce::Rectangle<float> (x, (float) r.getY(), columnWidth, (float) r.getHeight()).toNearestInt();
                x += columnWidth;

                if (auto* knob = dynamic_cast<GlassKnob*> (component))
                {
                    knob->place ({ column.getCentreX(), r.getY() }, knobSize);
                    continue;
                }

                const auto isType = component == &typeBox;
                const auto y = isType ? r.getY() + 20 : r.getY() + 38;
                component->setBounds (column.reduced (10, 0).withY (y).withHeight (26));
                captions.push_back ({ component == &echoMemory ? "MEMORY" : component == &echoPitch ? "PITCH"
                                      : component == &delayTime ? "TIME" : component == &hold ? "HOLD" : "TYPE",
                                      component->getBounds().withY (isType ? r.getY() : y - 20).withHeight (GlassKnob::titleHeight), tab });
                if (isType)
                    sampleButton.setBounds (component->getBounds().translated (0, 34));
            }
        };

        place (tabEcho,     { { &echoSize, 1.0f }, { &echoScatter, 1.0f }, { &echoMemory, 2.3f }, { &echoPitch, 1.9f } });
        place (tabMaterial, { { &typeBox, 1.5f }, { &density, 1.0f }, { &move, 1.0f }, { &age, 1.0f } });
        place (tabSpace,    { { &spaceMix, 1.0f }, { &spaceSize, 1.0f }, { &delayTime, 2.3f }, { &feedback, 1.0f } });
        place (tabGaps,     { { &sense, 1.0f }, { &release, 1.0f }, { &lowCut, 1.0f }, { &hold, 2.3f } });
    }

    saveSheet.setBounds (getLocalBounds());
    staticLayer = {};
}

void HazeView::renderStaticLayer (float scale)
{
    using namespace juce;
    const auto& t = lookAndFeel.getTheme();

    staticLayer = Image (Image::RGB, jmax (1, roundToInt ((float) getWidth() * scale)),
                         jmax (1, roundToInt ((float) getHeight() * scale)), false);
    staticLayerScale = scale;
    staticLayerBlend = themeBlend.getValue();

    Graphics g (staticLayer);
    g.addTransform (AffineTransform::scale (scale));
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill (ColourGradient (t.backgroundTop, 0.0f, 0.0f, t.backgroundBottom, bounds.getWidth(), bounds.getHeight(), false));
    g.fillAll();

    {
        const auto frame = bounds.reduced (1.0f);
        g.setColour (t.panelBorder);
        g.drawRoundedRectangle (frame.reduced (0.5f), 16.0f, 1.0f);

        ColourGradient edge (t.glassHighlight.withAlpha (0.0f), frame.getX() + 16.0f, 0.0f,
                             t.glassHighlight.withAlpha (0.0f), frame.getRight() - 16.0f, 0.0f, false);
        edge.addColour (0.5, t.glassHighlight.withMultipliedAlpha (0.6f));
        g.setGradientFill (edge);
        g.fillRect (Rectangle<float> (frame.getX() + 16.0f, frame.getY() + 1.0f, frame.getWidth() - 32.0f, 1.0f));
    }

    for (const auto& panel : panels)
        VoxWaveLookAndFeel::drawPanelShadow (g, t, panel, VoxWaveLookAndFeel::panelRadius);

    for (const auto& panel : panels)
        VoxWaveLookAndFeel::drawGlassPanel (g, t, panel);

    for (const auto* knob : visibleKnobs())
    {
        Path body;
        body.addEllipse (knob->getGeometryInParent().body());
        VoxWaveLookAndFeel::drawShadowOutside (g, body, DropShadow (t.shadow.withMultipliedAlpha (1.2f),
                                                                    roundToInt (t.shadowRadius * 1.4f), { 0, 3 }));
    }
}

void HazeView::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto& t = lookAndFeel.getTheme();

    const auto scale = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());

    if (staticLayer.isNull() || ! exactlyEqual (scale, staticLayerScale) || ! exactlyEqual (themeBlend.getValue(), staticLayerBlend))
        renderStaticLayer (scale);

    g.drawImageTransformed (staticLayer, AffineTransform::scale (1.0f / scale));

    for (size_t i = 0; i < panels.size(); ++i)
    {
        const auto h = panelHover[i].eased();

        if (h <= 0.0f)
            continue;

        const auto r = panels[i];
        const auto radius = VoxWaveLookAndFeel::panelRadius;
        const auto highlight = t.glassHighlightStrong.withMultipliedAlpha (h);

        g.setGradientFill (ColourGradient (highlight.withMultipliedAlpha (0.35f), r.getX(), r.getY(),
                                           highlight.withAlpha (0.0f), r.getX(), r.getY() + r.getHeight() * 0.35f, false));
        g.fillRoundedRectangle (r, radius);
        g.setColour (highlight.withMultipliedAlpha (0.35f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    paintLogo (g);

    g.setColour (t.textSecondary);
    g.setFont (VoxWaveLookAndFeel::font (10.0f, true, 2.0f));
    for (const auto& caption : captions)
        if (caption.tab == currentTab)
            g.drawText (caption.text, caption.area.withTrimmedRight (-2), Justification::centredTop);

    for (const auto& [panel, name] : { std::pair<int, const char*> { panelShape, "SHAPE" }, { panelSpace, "SPACE" } })
        g.drawText (name, panels[(size_t) panel].toNearestInt().withTrimmedTop (12).withHeight (GlassKnob::titleHeight), Justification::centredTop);

    // The two ends of BLEND
    const auto material = processor.apvts.getRawParameterValue (ParamID::blend)->load() * 0.01f;
    g.setFont (VoxWaveLookAndFeel::font (10.0f, true, 1.0f));
    g.setColour (t.textSecondary.interpolatedWith (t.textPrimary, 1.0f - material));
    g.drawText ("ECHO", blendLabelArea, Justification::centredLeft);
    g.setColour (t.textSecondary.interpolatedWith (t.textPrimary, material));
    g.drawText ("MATERIAL", blendLabelArea, Justification::centredRight);

    // Legend of the display; a missing sample is reported here whatever tab is open
    if (shownStatus == SampleLoader::Status::missing)
    {
        g.setFont (VoxWaveLookAndFeel::font (9.0f, true, 0.5f));
        g.setColour (t.meterRed);
        g.drawFittedText ("SAMPLE\nMISSING", legendArea, Justification::centredLeft, 2);
    }
    else
    {
        auto legend = legendArea;
        const auto entry = [&] (Rectangle<int> row, const char* text, Colour colour)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (row.removeFromLeft (8).toFloat().withSizeKeepingCentre (6.0f, 6.0f), 1.5f);
            g.setColour (t.textSecondary);
            g.drawText (text, row.withTrimmedLeft (5), Justification::centredLeft);
        };
        g.setFont (VoxWaveLookAndFeel::font (8.5f, true, 0.8f));
        entry (legend.removeFromTop (legend.getHeight() / 2), "BEAT", t.textSecondary.withMultipliedAlpha (0.8f));
        entry (legend, "TEXTURE", t.accent);
    }
}

void HazeView::paintOverChildren (juce::Graphics& g)
{
    if (! dropTarget)
        return;

    const auto& t = lookAndFeel.getTheme();
    g.setColour (t.popupBackground.withAlpha (0.85f));
    g.fillAll();
    g.setColour (t.accent);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (10.0f), 14.0f, 2.0f);
    g.setFont (VoxWaveLookAndFeel::font (16.0f, true, 3.0f));
    g.drawText ("DROP SAMPLE", getLocalBounds(), juce::Justification::centred);
}

void HazeView::paintLogo (juce::Graphics& g) const
{
    using namespace juce;
    const auto& t = lookAndFeel.getTheme();
    const auto cx = (float) headerArea.getCentreX();

    // Identical metrics to the 808 logo
    g.setFont (VoxWaveLookAndFeel::font (14.0f, true, 4.0f));
    g.setColour (t.accent);
    g.drawText ("VOXWAVE", Rectangle<float> (cx - 100.0f, 10.0f, 204.0f, 20.0f), Justification::centred);

    g.setFont (VoxWaveLookAndFeel::font (26.0f, true));
    g.setColour (t.textPrimary);
    g.drawText ("HAZE", Rectangle<float> (cx - 100.0f, 27.0f, 200.0f, 32.0f), Justification::centred);

    g.setColour (t.accent);
    g.fillRoundedRectangle (Rectangle<float> (cx - 30.0f, 61.0f, 60.0f, 2.0f), 1.0f);
}

//==============================================================================
void HazeView::setHoveredPanel (int index)
{
    if (std::exchange (hoveredPanel, index) != index)
        for (int i = 0; i < numPanels; ++i)
            panelHover[(size_t) i].setTarget (i == index ? 1.0f : 0.0f);
}

void HazeView::mouseMove (const juce::MouseEvent& e)
{
    const auto position = e.getEventRelativeTo (this).position;
    int index = -1;

    if (! saveSheet.isVisible())
        for (int i = 0; i < numPanels; ++i)
            if (panels[(size_t) i].contains (position))
                index = i;

    setHoveredPanel (index);
}

void HazeView::mouseEnter (const juce::MouseEvent& e) { mouseMove (e); }

void HazeView::mouseExit (const juce::MouseEvent& e)
{
    // Moving onto a child control also ends up here; only leaving the window clears the hover.
    if (getLocalBounds().reduced (1).contains (e.getEventRelativeTo (this).getPosition()))
        mouseMove (e);
    else
        setHoveredPanel (-1);
}

//==============================================================================
std::vector<GlassKnob*> HazeView::visibleKnobs()
{
    std::vector<GlassKnob*> knobs { &fill, &blend, &duck, &tone, &space, &width };
    const auto& detail = tabKnobs[(size_t) currentTab];
    knobs.insert (knobs.end(), detail.begin(), detail.end());
    return knobs;
}

void HazeView::showTab (int tab)
{
    currentTab = tab;
    tabs->select (tab);

    for (size_t i = 0; i < tabControls.size(); ++i)
        for (auto* c : tabControls[i])
            c->setVisible ((int) i == tab);

    staticLayer = {}; // it contains the knob shadows
    repaint();
}

void HazeView::setParameter (const char* id, float value)
{
    auto* parameter = processor.apvts.getParameter (id);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    parameter->endChangeGesture();
}

void HazeView::rollDice()
{
    auto& random = juce::Random::getSystemRandom();
    const auto roll = [&] (const char* id, float low, float high) { setParameter (id, low + (high - low) * random.nextFloat()); };
    const auto pick = [&] (const char* id, std::initializer_list<int> choices)
    {
        setParameter (id, (float) *(choices.begin() + random.nextInt ((int) choices.size())));
    };

    switch (currentTab)
    {
        case tabEcho:
            roll (ParamID::echoSize, 45.0f, 300.0f);
            roll (ParamID::echoScatter, 25.0f, 90.0f);
            pick (ParamID::echoMemory, { 0, 0, 1, 1, 2, 3 });
            pick (ParamID::echoPitch, { 0, 1, 1, 1, 2, 3 });
            break;

        case tabMaterial:
            setParameter (ParamID::material, (float) random.nextInt (HazeParameters::user)); // never lands on USER
            roll (ParamID::density, 25.0f, 80.0f);
            roll (ParamID::move, 20.0f, 80.0f);
            roll (ParamID::age, 5.0f, 70.0f);
            break;

        case tabSpace:
            roll (ParamID::spaceMix, 20.0f, 90.0f);
            roll (ParamID::spaceSize, 25.0f, 80.0f);
            pick (ParamID::delayTime, { 0, 1, 2, 2, 3, 4 });
            roll (ParamID::feedback, 15.0f, 60.0f);
            break;

        default:
            roll (ParamID::sense, 35.0f, 70.0f);
            roll (ParamID::release, 110.0f, 380.0f);
            roll (ParamID::lowCut, 160.0f, 450.0f);
            pick (ParamID::hold, { 0, 1, 1, 2 });
            break;
    }
}

//==============================================================================
bool HazeView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && SampleLoader::isSupported (files[0]) && ! saveSheet.isVisible();
}

void HazeView::filesDropped (const juce::StringArray& files, int, int)
{
    setDropTarget (false);
    importSample (juce::File (files[0]));
}

void HazeView::setDropTarget (bool active)
{
    if (std::exchange (dropTarget, active) != active)
        repaint();
}

void HazeView::chooseSample()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a sample (the first 60 seconds are used)", juce::File(), SampleLoader::filePatterns);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  if (const auto file = chooser.getResult(); file != juce::File())
                                      importSample (file);
                              });
}

void HazeView::importSample (const juce::File& file)
{
    processor.sampleLoader.import (file);
    setParameter (ParamID::material, (float) HazeParameters::user);
}

void HazeView::updateSampleButton()
{
    using Status = SampleLoader::Status;
    const auto status = processor.sampleLoader.getStatus();
    const auto text = status == Status::missing    ? juce::String ("SAMPLE MISSING")
                    : status == Status::unreadable ? juce::String ("CANNOT READ FILE")
                    : status == Status::loading    ? juce::String ("LOADING")
                    : status == Status::ready      ? processor.sampleLoader.getFileName()
                                                   : juce::String ("LOAD SAMPLE");

    if (std::exchange (shownStatus, status) != status)
        repaint (panels[panelFooter].getSmallestIntegerContainer());

    if (std::exchange (sampleText, text) != text)
    {
        sampleButton.setButtonText (text);
        sampleButton.setTooltip (status == Status::ready ? "Plays grains of " + text + "; click to choose another file."
                                 : status == Status::missing ? "Cannot find " + processor.sampleLoader.getFileName() + "; click to choose a file."
                                                             : juce::String ("Loads your own sound for the USER material; you can also drop a file here."));
    }
}

//==============================================================================
bool HazeView::isLightMode() const
{
    return settings->file.getBoolValue (lightModeKey, false);
}

void HazeView::toggleTheme()
{
    settings->file.setValue (lightModeKey, ! isLightMode());
}

void HazeView::applyTheme()
{
    const auto lightness = themeBlend.eased();
    lookAndFeel.setTheme (VoxWaveTheme::lerp (darkTheme(), lightTheme(), lightness));
    themeButton.setBlend (lightness);
    themeButton.setTooltip (isLightMode() ? "Switches to the dark look." : "Switches to the light look.");
    for (auto* box : { &presetBox, &sourceBox, &typeBox })
        box->sendLookAndFeelChange(); // the ComboBox caches its text colour
    repaint();
}

void HazeView::timerCallback()
{
    // Polling the shared setting keeps every open instance in step.
    themeBlend.setTarget (isLightMode() ? 1.0f : 0.0f);

    if (themeBlend.tick())
        applyTheme();

    for (size_t i = 0; i < panels.size(); ++i)
        if (panelHover[i].tick())
            repaint (panels[i].expanded (2.0f).getSmallestIntegerContainer());

    refresh();

    // The host may restore a session while the editor is open.
    if (++slowCounter >= 6)
    {
        slowCounter = 0;
        processor.sampleLoader.collect();

        if (processor.presets.getCurrentName() != shownPresetName)
            refreshPresetList();
    }
}

void HazeView::refresh()
{
    display.update();
    updateSampleButton();

    const auto blendNow = processor.apvts.getRawParameterValue (ParamID::blend)->load();
    if (! juce::exactlyEqual (std::exchange (shownBlend, blendNow), blendNow))
        repaint (blendLabelArea);
}

//==============================================================================
void HazeView::refreshPresetList()
{
    const auto factory = PresetManager::getFactoryNames();
    userPresets = PresetManager::getUserPresets();
    shownPresetName = processor.presets.getCurrentName();

    auto selectedId = factory.indexOf (shownPresetName) + 1; // 0 if it is not a factory preset

    presetBox.clear (juce::dontSendNotification);

    // One submenu per category
    for (size_t i = 0; i < FactoryPresets::all.size();)
    {
        const juce::String category (FactoryPresets::all[i].category);
        juce::PopupMenu menu;
        auto containsCurrent = false;

        for (; i < FactoryPresets::all.size() && category == FactoryPresets::all[i].category; ++i)
        {
            menu.addItem ((int) i + 1, FactoryPresets::all[i].name);
            containsCurrent = containsCurrent || (int) i + 1 == selectedId;
        }

        presetBox.getRootMenu()->addSubMenu (category, menu, true, nullptr, containsCurrent);
    }

    if (! userPresets.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("User");

        for (int i = 0; i < userPresets.size(); ++i)
        {
            const auto name = userPresets[i].getFileNameWithoutExtension();
            presetBox.addItem (name, userPresetIdOffset + i);

            if (selectedId == 0 && name == shownPresetName)
                selectedId = userPresetIdOffset + i;
        }
    }

    if (selectedId != 0)
        presetBox.setSelectedId (selectedId, juce::dontSendNotification);
    else
        presetBox.setText (shownPresetName, juce::dontSendNotification);
}

void HazeView::presetSelected()
{
    const auto id = presetBox.getSelectedId();

    if (id >= userPresetIdOffset)
    {
        if (! processor.presets.load (userPresets[id - userPresetIdOffset]))
        {
            showError ("This preset could not be read.");
            refreshPresetList();
        }
    }
    else if (id > 0)
    {
        processor.presets.loadFactory (id - 1);
    }

    shownPresetName = processor.presets.getCurrentName();
}

void HazeView::stepPreset (int delta)
{
    const auto count = presetBox.getNumItems();
    const auto current = presetBox.getSelectedItemIndex();
    const auto next = current < 0 ? (delta > 0 ? 0 : count - 1) : (current + delta + count) % count;
    presetBox.setSelectedItemIndex (next, juce::sendNotificationSync);
}

void HazeView::loadPresetFromFile()
{
    const auto directory = PresetManager::getUserDirectory();
    directory.createDirectory();

    fileChooser = std::make_unique<juce::FileChooser> ("Load VoxWave Haze preset", directory,
                                                       juce::String ("*") + PresetManager::fileExtension);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (file == juce::File())
                                      return;

                                  if (! processor.presets.load (file))
                                      showError ("This is not a VoxWave Haze preset.");

                                  refreshPresetList();
                              });
}

void HazeView::showError (const juce::String& message)
{
    juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "VoxWave Haze", message, this);
}

//==============================================================================
VoxWaveHazeEditor::VoxWaveHazeEditor (VoxWaveHazeProcessor& p)
    : AudioProcessorEditor (p), view (p)
{
    setOpaque (true);
    addAndMakeVisible (view);

    constexpr auto width = HazeView::designWidth, height = HazeView::designHeight;
    const auto saved = juce::jlimit (width * 3 / 4, width * 2, settings->file.getIntValue (editorWidthKey, width));

    setResizable (true, true);
    setResizeLimits (width * 3 / 4, height * 3 / 4, width * 2, height * 2);
    getConstrainer()->setFixedAspectRatio ((double) width / height);

    resizableCorner->setLookAndFeel (&view.getLookAndFeel());
    setSize (saved, juce::roundToInt ((double) saved * height / width));
    rememberSize = true;
}

VoxWaveHazeEditor::~VoxWaveHazeEditor()
{
    resizableCorner->setLookAndFeel (nullptr); // it outlives the view
}

void VoxWaveHazeEditor::resized()
{
    const auto scaleX = (float) getWidth() / (float) HazeView::designWidth;
    const auto scaleY = (float) getHeight() / (float) HazeView::designHeight;
    view.setTransform (juce::AffineTransform::scale (scaleX, scaleY));

    if (rememberSize) // setting the resize limits already resizes the window
        settings->file.setValue (editorWidthKey, getWidth());
}
