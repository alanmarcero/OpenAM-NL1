#include "PluginEditor.h"

OpenAmNl1Editor::OpenAmNl1Editor(OpenAmNl1Processor& proc)
    : AudioProcessorEditor(&proc), proc_(proc), panel_(proc) {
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
