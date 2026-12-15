#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/NordLead1Panel.h"

class OpenAmNl1Look final : public juce::LookAndFeel_V4 {
public:
    OpenAmNl1Look();
    void drawCornerResizer(juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

class OpenAmNl1Editor : public juce::AudioProcessorEditor,
                        public juce::FileDragAndDropTarget {
public:
    explicit OpenAmNl1Editor(OpenAmNl1Processor& proc);
    ~OpenAmNl1Editor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    nl1ui::NordLead1Panel& panel() { return panel_; }

private:
    OpenAmNl1Look look_;
    OpenAmNl1Processor& proc_;
    nl1ui::NordLead1Panel panel_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OpenAmNl1Editor)
};
