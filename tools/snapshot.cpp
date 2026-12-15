// Offscreen PNG UI renderer & automated UI interaction verifier for OpenAM-NL1.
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

OpenAmNl1Processor::UiSnapshot makeDemoProgram41Snapshot(bool mode4v, float pitchOverride,
                                                         float modOverride, bool blackKeyChord) {
    OpenAmNl1Processor::UiSnapshot s;
    s.romLoaded = true;
    s.expansion12Voice = !mode4v;
    s.detectedVoices = mode4v ? 4 : 12;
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

    // Default C-major-9 (C3, G3, B3, D4, E4), or F#-minor-9 with black keys when requested
    const int whiteChord[] = { 48, 55, 59, 62, 64 };
    const int blackChord[] = { 42, 49, 54, 58, 61, 66 };
    const int* notes = blackKeyChord ? blackChord : whiteChord;
    const int count = blackKeyChord ? 6 : 5;
    for (int i = 0; i < count; ++i) {
        const int n = notes[i];
        if (n < 64) {
            s.activeNotesLo |= (1ULL << n);
            continue;
        }
        s.activeNotesHi |= (1ULL << (n - 64));
    }

    s.peakL = 0.62f;
    s.peakR = 0.58f;
    s.pitchStick = std::clamp(pitchOverride, -1.0f, 1.0f);
    s.modWheel = std::clamp(modOverride, 0.0f, 1.0f);

    constexpr float kTwoPi = 6.2831853071795864769f;
    for (int i = 0; i < OpenAmNl1Processor::kScopeSize; ++i) {
        const float t = float(i) / float(OpenAmNl1Processor::kScopeSize - 1);
        const float v = 0.42f * std::sin(t * kTwoPi * 3.0f)
                      + 0.24f * std::sin(t * kTwoPi * 6.0f + 0.4f)
                      + 0.16f * std::sin(t * kTwoPi * 9.0f + 1.1f)
                      + 0.09f * std::sin(t * kTwoPi * 4.5f + 0.7f)
                      - 0.06f * std::sin(t * kTwoPi * 12.0f + 0.2f);
        s.scopeL[size_t(i)] = v;
        s.scopeR[size_t(i)] = v * 0.94f;
    }
    return s;
}

juce::MouseEvent makeSyntheticMouse(juce::Component* comp, juce::Point<float> pos,
                                    juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier) {
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    return juce::MouseEvent(src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            comp, comp, juce::Time::getCurrentTime(), pos,
                            juce::Time::getCurrentTime(), 1, false);
}

int runUiInteractionChecks() {
    OpenAmNl1Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    std::unique_ptr<OpenAmNl1Editor> ed(static_cast<OpenAmNl1Editor*>(proc.createEditor()));
    auto& panel = ed->panel();
    int failures = 0;

    auto check = [&](bool cond, const char* msg) {
        if (!cond) {
            std::fprintf(stderr, "UI_CHECK FAIL: %s\n", msg);
            failures++;
        }
    };

    // 1. 12V / 4V button toggles cleanly even with no ROM loaded
    const auto modeBtn = panel.utilButtonBounds("mode_12v");
    check(!modeBtn.isEmpty(), "mode_12v button bounds exist");
    const bool initial12v = proc.getUiSnapshot().expansion12Voice;
    panel.mouseDown(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    check(proc.getUiSnapshot().expansion12Voice == !initial12v, "12V/4V toggled on first click without ROM");
    panel.mouseDown(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    check(proc.getUiSnapshot().expansion12Voice == initial12v, "12V/4V toggled back on second click");

    // 2. Pitch Stick drag updates synchronously and springs back to 0.0 on mouseUp
    const auto trough = panel.pitchTroughRect();
    panel.mouseDown(makeSyntheticMouse(&panel, { trough.getCentreX() + 28.0f, trough.getCentreY() }));
    check(proc.getUiSnapshot().pitchStick > 0.95f, "Pitch Stick right bend updates synchronously");
    panel.mouseDrag(makeSyntheticMouse(&panel, { trough.getCentreX() - 28.0f, trough.getCentreY() }));
    check(proc.getUiSnapshot().pitchStick < -0.95f, "Pitch Stick left drag updates synchronously");
    panel.mouseUp(makeSyntheticMouse(&panel, { trough.getCentreX() - 28.0f, trough.getCentreY() }));
    check(std::fabs(proc.getUiSnapshot().pitchStick) < 0.001f, "Pitch Stick springs back to 0.0 on mouseUp");

    // 3. Stone Mod Wheel direct drag, multi-tick wheel accumulation, and double-click reset
    const auto slot = panel.modWheelSlotRect();
    panel.mouseDown(makeSyntheticMouse(&panel, { slot.getCentreX(), slot.getY() + 16.0f }));
    check(proc.getUiSnapshot().modWheel > 0.98f, "Mod Wheel top click maps 1:1 to 1.0");
    panel.mouseDrag(makeSyntheticMouse(&panel, { slot.getCentreX(), slot.getBottom() - 16.0f }));
    check(proc.getUiSnapshot().modWheel < 0.02f, "Mod Wheel bottom drag maps 1:1 to 0.0");
    panel.mouseUp(makeSyntheticMouse(&panel, { slot.getCentreX(), slot.getBottom() - 16.0f }));

    juce::MouseWheelDetails wd{};
    wd.deltaY = 1.0f;
    panel.mouseWheelMove(makeSyntheticMouse(&panel, slot.getCentre(), juce::ModifierKeys()), wd);
    panel.mouseWheelMove(makeSyntheticMouse(&panel, slot.getCentre(), juce::ModifierKeys()), wd);
    panel.mouseWheelMove(makeSyntheticMouse(&panel, slot.getCentre(), juce::ModifierKeys()), wd);
    check(std::fabs(proc.getUiSnapshot().modWheel - 0.15f) < 0.005f, "Mod Wheel mouseWheel accumulates 3 consecutive ticks");
    panel.mouseDoubleClick(makeSyntheticMouse(&panel, slot.getCentre()));
    check(std::fabs(proc.getUiSnapshot().modWheel) < 0.001f, "Mod Wheel double-click resets to 0.0");

    // 4. All 49 keys (both white and black keys with Fatar offsets) hit-test 1:1
    for (int k = 0; k < 49; ++k) {
        const auto kr = panel.keyCenterRect(k);
        panel.mouseDown(makeSyntheticMouse(&panel, kr.getCentre()));
        const auto s = proc.getUiSnapshot();
        const int midi = 36 + k;
        const bool lit = (midi < 64) ? ((s.activeNotesLo & (1ULL << midi)) != 0)
                                     : ((s.activeNotesHi & (1ULL << (midi - 64))) != 0);
        if (!lit) {
            std::fprintf(stderr, "UI_CHECK FAIL: key %d (MIDI %d) failed hit-test\n", k, midi);
            failures++;
        }
        panel.mouseUp(makeSyntheticMouse(&panel, kr.getCentre()));
    }

    // 5. Focus loss releases held Pitch Stick & active key cleanly
    panel.mouseDown(makeSyntheticMouse(&panel, { trough.getCentreX() + 20.0f, trough.getCentreY() }));
    panel.focusLost(juce::Component::focusChangedDirectly);
    check(std::fabs(proc.getUiSnapshot().pitchStick) < 0.001f, "focusLost resets held Pitch Stick");

    // 6. Scale button sync
    const auto s75 = panel.utilButtonBounds("scale75");
    panel.mouseDown(makeSyntheticMouse(&panel, s75.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, s75.getCentre()));
    const int expectedW = int(std::lround(nl1ui::NordLead1Panel::kLogicalW * 0.75f));
    check(std::abs(ed->getWidth() - expectedW) <= 2, "scale75 resizes editor width cleanly");

    // 7. Single-mouse SHIFT & MORPH latching, SHIFT + button combos, and focusLost release
    const auto shiftBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_SHIFT);
    const auto storeBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_STORE);
    const auto morphBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_SPECIAL);
    check(!shiftBtn.isEmpty() && !storeBtn.isEmpty() && !morphBtn.isEmpty(), "SHIFT/STORE/MORPH bounds exist");

    const uint32_t shiftBit = 1u << OpenAmNl1Processor::BTN_SHIFT;
    const uint32_t storeBit = 1u << OpenAmNl1Processor::BTN_STORE;
    const uint32_t morphBit = 1u << OpenAmNl1Processor::BTN_SPECIAL;

    auto clickBtn = [&](const juce::Rectangle<float>& r) {
        panel.mouseDown(makeSyntheticMouse(&panel, r.getCentre()));
        panel.mouseUp(makeSyntheticMouse(&panel, r.getCentre()));
    };
    juce::AudioBuffer<float> audioBuf(2, 512);
    auto pumpAudioBlocks = [&](int blocks) {
        for (int b = 0; b < blocks; ++b) {
            audioBuf.clear();
            juce::MidiBuffer m;
            proc.processBlock(audioBuf, m);
        }
    };

    // 7a. SHIFT latches on click and unlatches on second click
    clickBtn(shiftBtn);
    check((proc.getUiSnapshot().buttonMask & shiftBit) != 0, "SHIFT stays held after mouseUp");
    clickBtn(shiftBtn);
    check((proc.getUiSnapshot().buttonMask & shiftBit) == 0, "SHIFT unlatches on second click");

    // 7b. Single-mouse SHIFT + STORE holds both simultaneously, then releases STORE (45ms) before SHIFT (65ms)
    clickBtn(shiftBtn);
    clickBtn(storeBtn);
    check((proc.getUiSnapshot().buttonMask & (shiftBit | storeBit)) == (shiftBit | storeBit),
          "SHIFT + STORE asserts both hardware bits simultaneously");
    pumpAudioBlocks(5); // 5 * 512 / 48000 = 53.3 ms (> 45 ms target tap, < 65 ms SHIFT hold)
    const uint32_t midMask = proc.getUiSnapshot().buttonMask;
    check((midMask & storeBit) == 0 && (midMask & shiftBit) != 0,
          "SHIFT stays held past STORE release for clean firmware debouncing");
    pumpAudioBlocks(3); // total 85.3 ms (> 65 ms SHIFT deferred release)
    check((proc.getUiSnapshot().buttonMask & (shiftBit | storeBit)) == 0,
          "SHIFT releases cleanly after combo window");

    // 7c. Re-latching SHIFT during an in-flight deferred release cancels the stale release timer
    clickBtn(shiftBtn);
    clickBtn(storeBtn);
    clickBtn(shiftBtn);
    pumpAudioBlocks(8); // 85.3 ms
    check((proc.getUiSnapshot().buttonMask & shiftBit) != 0,
          "Re-latching SHIFT cancels pending deferred release");
    panel.focusLost(juce::Component::focusChangedDirectly);
    check((proc.getUiSnapshot().buttonMask & shiftBit) == 0,
          "focusLost releases latched SHIFT");

    // 7d. MORPH latches for single-mouse knob programming, yields to SHIFT, and supports SHIFT + MORPH clear combo
    clickBtn(morphBtn);
    check((proc.getUiSnapshot().buttonMask & morphBit) != 0, "MORPH stays held after mouseUp");
    clickBtn(shiftBtn);
    check((proc.getUiSnapshot().buttonMask & morphBit) == 0
          && (proc.getUiSnapshot().buttonMask & shiftBit) != 0,
          "Latching SHIFT automatically releases latched MORPH");
    clickBtn(morphBtn);
    check((proc.getUiSnapshot().buttonMask & (shiftBit | morphBit)) == (shiftBit | morphBit),
          "SHIFT + MORPH asserts both hardware bits for Clear Morph / Special combo");
    pumpAudioBlocks(8);
    check((proc.getUiSnapshot().buttonMask & (shiftBit | morphBit)) == 0,
          "SHIFT + MORPH releases cleanly after combo window");

    // 7e. focusLost releases latched MORPH
    clickBtn(morphBtn);
    check((proc.getUiSnapshot().buttonMask & morphBit) != 0, "MORPH re-latches cleanly");
    panel.focusLost(juce::Component::focusChangedDirectly);
    check((proc.getUiSnapshot().buttonMask & morphBit) == 0, "focusLost releases latched MORPH");

    std::printf("OpenAMNL1Shot --verify-ui: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String outPath = "docs/screenshots/preview.png";
    bool forceNoRom = false;
    bool mode4v = false;
    bool blackKeyChord = false;
    bool verifyUi = false;
    float scale = 1.0f;
    float pitchOverride = 0.0f;
    float modOverride = 0.28f;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--verify-ui") == 0) {
            verifyUi = true;
            continue;
        }
        if (std::strcmp(argv[i], "--no-rom") == 0) {
            forceNoRom = true;
            continue;
        }
        if (std::strcmp(argv[i], "--4v") == 0) {
            mode4v = true;
            continue;
        }
        if (std::strcmp(argv[i], "--black-keys") == 0) {
            blackKeyChord = true;
            continue;
        }
        if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            scale = float(std::atof(argv[++i]));
            continue;
        }
        if (std::strcmp(argv[i], "--pitch") == 0 && i + 1 < argc) {
            pitchOverride = float(std::atof(argv[++i]));
            continue;
        }
        if (std::strcmp(argv[i], "--mod") == 0 && i + 1 < argc) {
            modOverride = float(std::atof(argv[++i]));
            continue;
        }
        outPath = argv[i];
    }

    if (verifyUi) {
        return runUiInteractionChecks();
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
        snap = makeDemoProgram41Snapshot(mode4v, pitchOverride, modOverride, blackKeyChord);
    }
    if (forceNoRom && mode4v) {
        snap.expansion12Voice = false;
    }

    std::printf("OpenAMNL1Shot: rom=%d (%s) demo=%d voices=%d display=[%s] peakL=%.4f peakR=%.4f leds=0x%013llX\n",
        snap.romLoaded ? 1 : 0, snap.romLabel.toRawUTF8(), useDemo ? 1 : 0, snap.detectedVoices,
        snap.displayText.c_str(), snap.peakL, snap.peakR, (unsigned long long)snap.ledMask);

    std::unique_ptr<OpenAmNl1Editor> ed(static_cast<OpenAmNl1Editor*>(proc.createEditor()));
    const int targetW = int(std::lround(float(nl1ui::NordLead1Panel::kLogicalW) * scale));
    const int targetH = int(std::lround(float(nl1ui::NordLead1Panel::kLogicalH) * scale));
    ed->setSize(targetW, targetH);
    if (useDemo || (forceNoRom && mode4v)) {
        ed->panel().setPreviewSnapshot(snap);
    }
    if (!useDemo && !(forceNoRom && mode4v)) {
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
