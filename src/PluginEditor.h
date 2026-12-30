#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "suite/ExtendedSettingsDialog.h"
#include "suite/PatchBrowserComponent.h"
#include "suite/SuiteToolbar.h"
#include "ui/NordLead1Panel.h"
#include <memory>

class OpenAmNl1Look final : public juce::LookAndFeel_V4 {
public:
    OpenAmNl1Look();
    void drawCornerResizer(juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

class OpenAmNl1Editor : public juce::AudioProcessorEditor,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer {
public:
    explicit OpenAmNl1Editor(OpenAmNl1Processor& proc);
    ~OpenAmNl1Editor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    nl1ui::NordLead1Panel& panel() { return panel_; }
    void setBrowserOverlayVisible(bool visible);
    void setSettingsOverlayVisible(bool visible);
    int totalHeightForScale(float scale) const noexcept;

private:
    void timerCallback() override;
    void openPatchBrowserOverlay();
    void openExtendedSettingsOverlay();
    void stopBrowserAudition();
    void updateOverlayQwertyBlock();
    void applyScalePreset(float scaleOrFit);
    void applyUiPreferences(const suite::ExtendedSettings& s);

    OpenAmNl1Look look_;
    OpenAmNl1Processor& proc_;
    nl1ui::NordLead1Panel panel_;
    std::unique_ptr<suite::SuiteToolbar> suiteToolbar_;
    suite::HoverInfoBar hoverInfoBar_;
    std::unique_ptr<suite::PatchBrowserComponent> patchBrowser_;
    std::unique_ptr<suite::ExtendedSettingsDialog> settingsDialog_;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow_;
    std::unique_ptr<juce::FileChooser> fileChooser_;

    bool hoverBarEnabled_ = true;
    bool wasLearningHover_ = false;
    bool qwertyEnabled_ = false;
    bool auditionActive_ = false;
    uint64_t auditionGen_ = 0;
    suite::UiTheme uiTheme_ = suite::UiTheme::Original;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OpenAmNl1Editor)
};
