// Offscreen PNG UI renderer & live hardware host verification for OpenAM-NL1.
// Boots the real Clavia Nord Lead 1 v2.70 EPROM, selects Program 41 (ROM Factory Patch),
// plays a rich chord so the live 2-digit 7-segment LED display, multiplexed panel LEDs,
// oscilloscope, stereo peak meters, and velocity keybed are authentically alive,
// and saves a crisp high-resolution PNG screenshot!
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <cstdio>
#include <memory>

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String outPath = (argc > 1) ? juce::String(argv[1]) : "docs/screenshots/preview.png";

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

    // Select ROM Factory Program 41 (MIDI PC 40) so Display shows [41] & panel LEDs are richly illuminated
    proc.uiSelectProgram(40);
    pumpBlocks(12);

    // Play a lush C-major-9 chord (C3, G3, B3, D4, E4) so oscilloscope & stereo meters & keybed glow!
    juce::MidiBuffer chord;
    const int notes[] = { 48, 55, 59, 62, 64 };
    for (int n : notes) {
        chord.addEvent(juce::MidiMessage::noteOn(1, n, uint8_t(108)), 0);
    }
    pumpBlocks(24, &chord); // ~256 ms of live 12-voice DSP56002 audio

    auto snap = proc.getUiSnapshot();
    std::printf("OpenAMNL1Shot: rom=%d (%s) voices=%d display=[%s] peakL=%.4f peakR=%.4f leds=0x%013llX\n",
        snap.romLoaded ? 1 : 0, snap.romLabel.toRawUTF8(), snap.detectedVoices,
        snap.displayText.c_str(), snap.peakL, snap.peakR, (unsigned long long)snap.ledMask);

    std::unique_ptr<OpenAmNl1Editor> ed(static_cast<OpenAmNl1Editor*>(proc.createEditor()));
    ed->setSize(nl1ui::NordLead1Panel::kLogicalW, nl1ui::NordLead1Panel::kLogicalH);
    ed->panel().refreshSnapshot();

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
