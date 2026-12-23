#pragma once

#include "PluginProcessor.h"
#include "UI/GapDisplay.h"
#include "UI/GlassKnob.h"
#include "UI/LookAndFeel.h"
#include "UI/SegmentedButtons.h"
#include "UI/ThemeToggle.h"

#include <array>

/** Preferences shared by all instances, independent of the host session. */
struct UserSettings
{
    UserSettings();

    juce::PropertiesFile file;
};

/** Modal sheet inside the plugin window that asks for a preset name. */
class SavePresetSheet final : public juce::Component
{
public:
    SavePresetSheet();

    void open (const juce::String& suggestedName);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (const juce::File&)> onSave;

private:
    void updateState();
    void confirm();
    void close();
    juce::Rectangle<int> getSheetBounds() const { return getLocalBounds().withSizeKeepingCentre (320, 156); }

    juce::TextEditor nameField;
    juce::TextButton cancelButton { "CANCEL" }, saveButton { "SAVE" };
    juce::String hint;
};

/** The whole interface at its design size; the editor scales it to the window. */
class HazeView final : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer
{
public:
    static constexpr int designWidth = 860, designHeight = 520;
    enum Tab { tabEcho, tabMaterial, tabSpace, tabGaps, numTabs };

    explicit HazeView (VoxWaveHazeProcessor&);
    ~HazeView() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseMove  (const juce::MouseEvent&) override;
    void mouseExit  (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { setDropTarget (true); }
    void fileDragExit (const juce::StringArray&) override            { setDropTarget (false); }
    void filesDropped (const juce::StringArray&, int, int) override;

    /** The open tab is a preference of the user interface, not a parameter. */
    void showTab (int);

    /** Brings display and sample status up to date; normally called by the timer. */
    void refresh();

private:
    enum { panelFill, panelSource, panelShape, panelSpace, panelDetail, panelFooter, numPanels };

    /** Title above a control that has none of its own. */
    struct Caption
    {
        juce::String text;
        juce::Rectangle<int> area;
        int tab;
    };

    void timerCallback() override;

    void renderStaticLayer (float scale);
    void paintLogo (juce::Graphics&) const;
    void setHoveredPanel (int index);
    void toggleTheme();
    void applyTheme();
    bool isLightMode() const;

    void refreshPresetList();
    void presetSelected();
    void stepPreset (int delta);
    void loadPresetFromFile();
    void showError (const juce::String& message);

    void rollDice();
    void setParameter (const char* id, float value);
    void chooseSample();
    void importSample (const juce::File&);
    void updateSampleButton();
    void setDropTarget (bool);
    std::vector<GlassKnob*> visibleKnobs();

    VoxWaveHazeProcessor& processor;
    juce::SharedResourcePointer<UserSettings> settings;
    VoxWaveLookAndFeel lookAndFeel;

    // Main row
    GlassKnob fill, blend, duck, tone, space, width;
    juce::TextButton solo { "SOLO" }, spaceOn { "ON" };
    juce::ComboBox sourceBox;

    // Detail row
    int currentTab = tabEcho;
    std::unique_ptr<SegmentedButtons> tabs;
    juce::TextButton dice { "DICE" };
    GlassKnob echoSize, echoScatter, density, move, age, spaceMix, spaceSize, feedback, sense, release, lowCut;
    SegmentedButtons echoMemory, echoPitch, delayTime, hold;
    juce::ComboBox typeBox;
    juce::TextButton sampleButton;
    std::array<std::vector<juce::Component*>, numTabs> tabControls;
    std::array<std::vector<GlassKnob*>, numTabs> tabKnobs;
    std::vector<Caption> captions;

    juce::AudioProcessorValueTreeState::ButtonAttachment soloAttachment, spaceOnAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttachment, typeAttachment;

    GapDisplay display;

    juce::ComboBox presetBox;
    juce::TextButton previousButton { "<" }, nextButton { ">" }, saveButton { "SAVE" }, loadButton { "LOAD" };
    ThemeToggle themeButton;
    SavePresetSheet saveSheet;
    juce::TooltipWindow tooltipWindow { this, 600 };
    std::unique_ptr<juce::FileChooser> fileChooser;

    juce::Array<juce::File> userPresets;
    juce::String shownPresetName, sampleText;
    SampleLoader::Status shownStatus = SampleLoader::Status::none;

    juce::Rectangle<int> headerArea, legendArea, blendLabelArea;
    std::array<juce::Rectangle<float>, numPanels> panels;

    std::array<LinearAnimation, numPanels> panelHover;
    LinearAnimation themeBlend { 200.0 };
    int hoveredPanel = -1, slowCounter = 0;
    float shownBlend = -1.0f;
    bool dropTarget = false;

    // Background, panels and shadows, re-rendered on size, tab or theme changes only
    juce::Image staticLayer;
    float staticLayerScale = 0.0f, staticLayerBlend = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HazeView)
};

class VoxWaveHazeEditor final : public juce::AudioProcessorEditor
{
public:
    explicit VoxWaveHazeEditor (VoxWaveHazeProcessor&);
    ~VoxWaveHazeEditor() override;

    void resized() override;

private:
    juce::SharedResourcePointer<UserSettings> settings;
    HazeView view;
    bool rememberSize = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxWaveHazeEditor)
};
