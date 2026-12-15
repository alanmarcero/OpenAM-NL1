// Offscreen PNG UI renderer & live hardware host verification for OpenAM-NL1.
// Boots the real Clavia Nord Lead 1 v2.70 EPROM when available; otherwise renders
// a deterministic Program 41 demonstration snapshot so UI regressions can be
// verified without redistributing copyrighted firmware.
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace {

OpenAmNl1Processor::UiSnapshot makeDemoProgram41Snapshot() {
    OpenAmNl1Processor::UiSnapshot s;
    s.romLoaded = true;
    s.expansion12Voice = true;
    s.detectedVoices = 12;
    s.romLabel = "NL1 v2.70";
    // 7-segment bitmasks matching NordLead1Board::getDisplayText(): '4' = 0x66, '1' = 0x60
    s.displayRaw[0] = 0x66;
    s.displayRaw[1] = 0x60;
    s.displayText = "41";

    // Authentic Program 41 LED state captured from real v2.70 EPROM:
    // Slot A (16), Poly (23), Oct 0 (27), Mod Wheel FLT (30),
    // LFO1 Tri (34) + Dest 1+2 (38), LFO2 Rand (13),
    // Osc1 Saw (4), Osc2 Saw (7) + KbdTrack (42), Filter LP (44) + KbdTrack (48)
    const int litLeds[] = { 16, 23, 27, 30, 34, 38, 13, 4, 7, 42, 44, 48 };
    for (int id : litLeds) {
        s.ledMask |= (1ULL << id);
    }

    // Lush C-major-9 chord across C3..E4 (MIDI 48, 55, 59, 62, 64)
    const int notes[] = { 48, 55, 59, 62, 64 };
    for (int n : notes) {
        if (n < 64) {
            s.activeNotesLo |= (1ULL << n);
            continue;
        }
        s.activeNotesHi |= (1ULL << (n - 64));
    }

    s.peakL = 0.62f;
    s.peakR = 0.58f;
    s.pitchStick = 0.0f;
    s.modWheel = 0.28f;

    constexpr float kTwoPi = 6.2831853071795864769f;
    for (int i = 0; i < OpenAmNl1Processor::kScopeSize; ++i) {
        float t = float(i) / float(OpenAmNl1Processor::kScopeSize - 1);
        // Band-limited detuned dual-saw polyphonic chord trace
        float v = 0.42f * std::sin(t * kTwoPi * 3.0f)
                + 0.24f * std::sin(t * kTwoPi * 6.0f + 0.4f)
                + 0.16f * std::sin(t * kTwoPi * 9.0f + 1.1f)
                + 0.09f * std::sin(t * kTwoPi * 4.5f + 0.7f)
                - 0.06f * std::sin(t * kTwoPi * 12.0f + 0.2f);
        s.scopeL[size_t(i)] = v;
        s.scopeR[size_t(i)] = v * 0.94f;
    }
    return s;
}

} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String outPath = "docs/screenshots/preview.png";
    bool forceNoRom = false;
    float scale = 1.0f;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--no-rom") == 0) {
            forceNoRom = true;
            continue;
        }
        if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            scale = float(std::atof(argv[++i]));
            continue;
        }
        outPath = argv[i];
    }

    OpenAmNl1Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    juce::AudioBuffer<float> buf(2, 512);
    auto pumpBlocks = [&](int numBlocks, juce::MidiBuffer* midi = nullptr) {
        for (int b = 0; b < numBlocks; ++b) {
            buf.clear();
            juce::MidiBuffer m;
            if (b == 0 && midi != nullptr) m = *midi;
            proc.processBlock(buf, m);
        }
    };

    proc.uiSelectProgram(40);
    pumpBlocks(12);

    juce::MidiBuffer chord;
    const int notes[] = { 48, 55, 59, 62, 64 };
    for (int n : notes) {
        chord.addEvent(juce::MidiMessage::noteOn(1, n, uint8_t(108)), 0);
    }
    pumpBlocks(24, &chord);

    auto snap = proc.getUiSnapshot();
    const bool useDemo = (!snap.romLoaded && !forceNoRom);
    if (useDemo) {
        snap = makeDemoProgram41Snapshot();
    }

    std::printf("OpenAMNL1Shot: rom=%d (%s) demo=%d voices=%d display=[%s] peakL=%.4f peakR=%.4f leds=0x%013llX\n",
        snap.romLoaded ? 1 : 0, snap.romLabel.toRawUTF8(), useDemo ? 1 : 0, snap.detectedVoices,
        snap.displayText.c_str(), snap.peakL, snap.peakR, (unsigned long long)snap.ledMask);

    std::unique_ptr<OpenAmNl1Editor> ed(static_cast<OpenAmNl1Editor*>(proc.createEditor()));
    const int targetW = int(std::lround(float(nl1ui::NordLead1Panel::kLogicalW) * scale));
    const int targetH = int(std::lround(float(nl1ui::NordLead1Panel::kLogicalH) * scale));
    ed->setSize(targetW, targetH);
    if (useDemo) {
        ed->panel().setPreviewSnapshot(snap);
    }
    if (!useDemo) {
        ed->panel().refreshSnapshot();
    }

    juce::Image img(juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
    {
        juce::Graphics g(img);
        ed->paintEntireComponent(g, false);
    }

    juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile(outPath);
    outFile.getParentDirectory().createDirectory();
    juce::FileOutputStream fos(outFile);
    if (!fos.openedOk()) {
        std::fprintf(stderr, "ERROR: failed to open %s\n", outFile.getFullPathName().toRawUTF8());
        return 1;
    }
    fos.setPosition(0);
    fos.truncate();
    juce::PNGImageFormat png;
    bool ok = png.writeImageToStream(img, fos);
    std::printf("Wrote screenshot (%dx%d): %s [%s]\n",
        img.getWidth(), img.getHeight(), outFile.getFullPathName().toRawUTF8(), ok ? "OK" : "FAIL");
    return ok ? 0 : 1;
}
