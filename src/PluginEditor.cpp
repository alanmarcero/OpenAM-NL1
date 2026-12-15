#include "PluginEditor.h"

OpenAmNl1Look::OpenAmNl1Look() {
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF191C22));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFF4F6FA));
    setColour(juce::PopupMenu::headerTextColourId, juce::Colour(0xFFE2B463));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFFC01B23));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
}

void OpenAmNl1Look::drawCornerResizer(juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging) {
    const float alpha = (isMouseOver || isMouseDragging) ? 0.55f : 0.22f;
    g.setColour(juce::Colours::white.withAlpha(alpha));
    for (float offset = 4.0f; offset <= 12.0f; offset += 4.0f) {
        g.drawLine(float(w) - offset, float(h) - 1.5f, float(w) - 1.5f, float(h) - offset, 1.0f);
    }
}

OpenAmNl1Editor::OpenAmNl1Editor(OpenAmNl1Processor& proc)
    : AudioProcessorEditor(&proc), proc_(proc), panel_(proc) {
    setLookAndFeel(&look_);
    addAndMakeVisible(panel_);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(double(nl1ui::NordLead1Panel::kLogicalW) / double(nl1ui::NordLead1Panel::kLogicalH));
    setResizeLimits(int(nl1ui::NordLead1Panel::kLogicalW * 0.65),
                    int(nl1ui::NordLead1Panel::kLogicalH * 0.65),
                    int(nl1ui::NordLead1Panel::kLogicalW * 1.50),
                    int(nl1ui::NordLead1Panel::kLogicalH * 1.50));
    setSize(nl1ui::NordLead1Panel::kLogicalW, nl1ui::NordLead1Panel::kLogicalH);
    setWantsKeyboardFocus(true);

    panel_.onScaleRequest = [this](float scale) {
        setSize(int(std::lround(nl1ui::NordLead1Panel::kLogicalW * scale)),
                int(std::lround(nl1ui::NordLead1Panel::kLogicalH * scale)));
    };
}

OpenAmNl1Editor::~OpenAmNl1Editor() {
    setLookAndFeel(nullptr);
}

void OpenAmNl1Editor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xFF141213));
}

void OpenAmNl1Editor::resized() {
    auto b = getLocalBounds();
    panel_.setBounds(0, 0, nl1ui::NordLead1Panel::kLogicalW, nl1ui::NordLead1Panel::kLogicalH);
    float sx = float(b.getWidth()) / float(nl1ui::NordLead1Panel::kLogicalW);
    float sy = float(b.getHeight()) / float(nl1ui::NordLead1Panel::kLogicalH);
    float s = std::min(sx, sy);
    panel_.setTransform(juce::AffineTransform::scale(s));
    panel_.setDisplayedScale(s);
}

bool OpenAmNl1Editor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".bin" || ext == ".rom" || ext == ".zip" || ext == ".syx") return true;
    }
    return false;
}

void OpenAmNl1Editor::filesDropped(const juce::StringArray& files, int, int) {
    for (const auto& f : files) {
        juce::File file(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".syx") {
            proc_.loadSysexFile(file);
        } else if (ext == ".bin" || ext == ".rom" || ext == ".zip") {
            proc_.loadRomFile(file);
        }
    }
    panel_.refreshSnapshot();
}
