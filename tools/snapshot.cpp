// Offscreen PNG UI renderer & automated UI interaction verifier for OpenAM-NL1.
// Boots the real Lead 1 v2.70 EPROM when available; otherwise renders
// a deterministic Program 41 demonstration snapshot so UI regressions can be
// verified without redistributing copyrighted firmware.
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "NL1Presets.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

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

    // Authentic Program 41 LED state verified against real v2.70 EPROM:
    // Slot A (16), Poly (23), Oct 0 (27), Mod Wheel FLT (30),
    // LFO1 Tri (3) + Dest 1+2 (6), LFO2 Rand (11+12),
    // Osc1 Saw (35), Osc2 Saw (39) + KbdTrack (42), Filter LP (44) + KbdTrack (48)
    const int litLeds[] = { 16, 23, 27, 30, 3, 6, 11, 12, 35, 39, 42, 44, 48 };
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

juce::Button* findButtonByTitle(juce::Component& c, const juce::String& title) {
    if (auto* b = dynamic_cast<juce::Button*>(&c); b != nullptr && b->getTitle() == title) return b;
    for (auto* child : c.getChildren())
        if (auto* found = findButtonByTitle(*child, title)) return found;
    return nullptr;
}

juce::MouseEvent makeSyntheticMouse(juce::Component* comp, juce::Point<float> pos,
                                    juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier) {
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    return juce::MouseEvent(src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            comp, comp, juce::Time::getCurrentTime(), pos,
                            juce::Time::getCurrentTime(), 1, false);
}

void collectTexts(juce::Component& c, juce::StringArray& out) {
    if (auto* b = dynamic_cast<juce::Button*>(&c)) out.add(b->getButtonText());
    if (auto* l = dynamic_cast<juce::Label*>(&c)) out.add(l->getText());
    if (auto* tabs = dynamic_cast<juce::TabbedComponent*>(&c))
        for (int i = 0; i < tabs->getNumTabs(); ++i)
            if (auto* page = tabs->getTabContentComponent(i)) collectTexts(*page, out);
    for (auto* child : c.getChildren()) collectTexts(*child, out);
}

std::vector<uint8_t> buildShiftComboProbeRom() {
    std::vector<uint8_t> rom(nl1::NordLead1Board::kRomSize, 0xFF);
    auto w16 = [&](uint32_t addr, uint16_t v) {
        rom[addr] = uint8_t(v >> 8);
        rom[addr + 1] = uint8_t(v & 0xFFu);
    };
    auto w32 = [&](uint32_t addr, uint32_t v) {
        w16(addr, uint16_t(v >> 16));
        w16(addr + 2, uint16_t(v & 0xFFFFu));
    };

    w32(0x0000, 0x00140000u); // SSP in 256 KB SRAM
    w32(0x0004, 0x00000100u); // PC in bootloader region

    uint32_t p = 0x0100;
    auto emit = [&](uint16_t w) { w16(p, w); p += 2; };

    // A0 = 0x00202000 (front-panel latches & button matrix), display '8 ' so fastBoot() finishes quickly
    emit(0x207C); emit(0x0020); emit(0x2000); // MOVEA.L #$00202000, A0
    emit(0x117C); emit(0x0001); emit(0x0008); // MOVE.B #$01, 8(A0)  (~0x01 = 0xFE = '8')
    emit(0x117C); emit(0x007F); emit(0x000C); // MOVE.B #$7F, 12(A0) (left 7-seg digit)
    emit(0x7E00);                             // MOVEQ #0, D7 (observed transition bits -> ledCols_[0])

    const uint32_t loopAddr = p;
    emit(0x1028); emit(0x0006);               // MOVE.B 6(A0), D0 (active-low ~(buttonMask & 0xFF))
    emit(0x4600);                             // NOT.B D0
    emit(0x0200); emit(0x0080);               // ANDI.B #$80, D0  (bit 7 = BTN_SHIFT)
    emit(0xEE08);                             // LSR.B  #7, D0    (bit 0 = BTN_SHIFT)
    emit(0x1228); emit(0x0004);               // MOVE.B 4(A0), D1 (active-low ~(buttonMask >> 8))
    emit(0x4601);                             // NOT.B D1
    emit(0x0201); emit(0x0004);               // ANDI.B #$04, D1  (bit 2 = BTN_STORE)
    emit(0x8001);                             // OR.B D1, D0      (5=both, 1=shift, 4=store, 0=none)

    // Bit 0 (logical LED 0): saw SHIFT + STORE simultaneously
    emit(0x0C00); emit(0x0005);               // CMPI.B #5, D0
    emit(0x6604);                             // BNE.S +4
    emit(0x0007); emit(0x0001);               // ORI.B #$01, D7

    // Bit 3 (logical LED 25): ERROR if STORE seen without SHIFT
    emit(0x0C00); emit(0x0004);               // CMPI.B #4, D0
    emit(0x6604);                             // BNE.S +4
    emit(0x0007); emit(0x0008);               // ORI.B #$08, D7

    // Bit 1 (logical LED 46): after seeing both, saw STORE release while SHIFT stayed held
    emit(0x0C00); emit(0x0001);               // CMPI.B #1, D0
    emit(0x660A);                             // BNE.S +10
    emit(0x0807); emit(0x0000);               // BTST #0, D7
    emit(0x6704);                             // BEQ.S +4
    emit(0x0007); emit(0x0002);               // ORI.B #$02, D7

    // Bit 2 (logical LED 36): after ordered release, saw both released
    emit(0x4A00);                             // TST.B D0
    emit(0x660A);                             // BNE.S +10
    emit(0x0807); emit(0x0001);               // BTST #1, D7
    emit(0x6704);                             // BEQ.S +4
    emit(0x0007); emit(0x0004);               // ORI.B #$04, D7

    emit(0x1147); emit(0x0008);               // MOVE.B D7, 8(A0)
    emit(0x117C); emit(0x003E); emit(0x000C); // MOVE.B #$3E, 12(A0) -> ledCols_[0]
    emit(0x6000);                             // BRA.W loopAddr
    emit(uint16_t(int16_t(int32_t(loopAddr) - int32_t(p))));
    return rom;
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

    // 0. Startup default patch selection
    check(proc.getNumPrograms() == 99, "getNumPrograms() remains 99");
    if (proc.getUiSnapshot().romLoaded) {
        check(proc.currentPatchUri() == "nl1_hw::40" && proc.currentPatchName() == "ROM 41"
                  && !proc.isPatchDirty(),
              "Startup with ROM selects factory ROM 41 without marking patch dirty");
        check(!proc.lastSessionForTesting().isDirty() && proc.patchBankManager().recents().isEmpty(),
              "Startup default patch load does not dirty LastSessionState or record recents");
        juce::String toolbarPatchText;
        for (int i = 0; i < ed->getNumChildComponents() && toolbarPatchText.isEmpty(); ++i) {
            if (auto* child = ed->getChildComponent(i)) {
                for (int j = 0; j < child->getNumChildComponents(); ++j) {
                    if (auto* btn = dynamic_cast<juce::TextButton*>(child->getChildComponent(j));
                        btn != nullptr && btn->getTitle() == "Patch Browser") {
                        toolbarPatchText = btn->getButtonText();
                        break;
                    }
                }
            }
        }
        check(toolbarPatchText == "ROM 41  v", "Editor toolbar shows ROM 41 immediately on ROM startup");
        std::printf("  Startup LED display: %s\n", proc.getUiSnapshot().displayText.c_str());
        check(proc.getUiSnapshot().displayText == "41", "LED display shows 41 immediately on ROM startup");
    } else {
        check(proc.currentPatchUri() == "nl1_hw::0" && !proc.isPatchDirty(),
              "No-ROM startup stays safely on hardware slot 0");
    }

    // 1. 12V / 4V button toggles cleanly even with no ROM loaded
    const auto uniOnBtn = panel.hwButtonBounds(nl1ui::NordLead1Panel::kUnisonOnBtn);
    const auto uniModBtn = panel.hwButtonBounds(nl1ui::NordLead1Panel::kUnisonModelBtn);
    check(!uniOnBtn.isEmpty() && !uniModBtn.isEmpty() && !uniOnBtn.intersects(uniModBtn),
          "Analog Unison module buttons exist without overlap");
    check(proc.apvts().getRawParameterValue("openam_unison_on") != nullptr
              && proc.apvts().getRawParameterValue("openam_unison_on")->load() < 0.5f
              && std::lround(proc.apvts().getRawParameterValue("openam_unison_model")->load()) == 1
              && std::lround(proc.apvts().getRawParameterValue("openam_unison_voices")->load()) == 4
              && std::fabs(proc.apvts().getRawParameterValue("openam_unison_detune")->load() - 14.0f) < 0.05f
              && std::fabs(proc.apvts().getRawParameterValue("openam_unison_spread")->load() - 75.0f) < 0.05f,
          "Analog Unison APVTS parameters default to off, model=1, voices=4, detune=14ct, spread=75%");
    panel.mouseDown(makeSyntheticMouse(&panel, uniOnBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, uniOnBtn.getCentre()));
    check(proc.apvts().getRawParameterValue("openam_unison_on")->load() >= 0.5f, "Analog Unison button toggles ON");
    panel.mouseDown(makeSyntheticMouse(&panel, uniModBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, uniModBtn.getCentre()));
    check(std::lround(proc.apvts().getRawParameterValue("openam_unison_model")->load()) == 2,
          "Analog Unison model button cycles 1 -> 2");
    panel.mouseDown(makeSyntheticMouse(&panel, uniModBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, uniModBtn.getCentre()));
    panel.mouseDown(makeSyntheticMouse(&panel, uniModBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, uniModBtn.getCentre()));
    panel.mouseDown(makeSyntheticMouse(&panel, uniOnBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, uniOnBtn.getCentre()));
    check(proc.apvts().getRawParameterValue("openam_unison_on")->load() < 0.5f
              && std::lround(proc.apvts().getRawParameterValue("openam_unison_model")->load()) == 1,
          "Analog Unison buttons cycle back to default state");

    const auto modeBtn = panel.utilButtonBounds("mode_12v");
    check(!modeBtn.isEmpty(), "mode_12v button bounds exist");
    const bool initial12v = proc.getUiSnapshot().expansion12Voice;
    panel.mouseDown(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    check(proc.getUiSnapshot().expansion12Voice == !initial12v, "12V/4V toggled on first click without ROM");
    panel.mouseDown(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    panel.mouseUp(makeSyntheticMouse(&panel, modeBtn.getCentre()));
    check(proc.getUiSnapshot().expansion12Voice == initial12v, "12V/4V toggled back on second click");

    // 1b. Bundled "Alan M Bank A" (read-only, 40 patches, preserved across rescan, safe without ROM)
    proc.syncPatchBankManager();
    const auto& banks = proc.patchBankManager().banks();
    check(banks.size() >= 3 && banks[0].name == "Alan M Bank A" && banks[0].readOnly
              && banks[0].kind == suite::BankKind::Factory && banks[0].patches.size() == 40,
          "Alan M Bank A is exposed read-only at top of bank list with 40 patches");
    if (!banks.empty() && banks[0].patches.size() == 40) {
        const auto& firstPatch = banks[0].patches.front();
        const auto& lastPatch = banks[0].patches.back();
        check(firstPatch.name == "BA Bass 2" && firstPatch.stdCategory == "Bass"
                  && firstPatch.readOnly && firstPatch.contentHash != 0
                  && lastPatch.name == "PLK Pluck 9" && lastPatch.stdCategory == "Pluck"
                  && lastPatch.readOnly && lastPatch.contentHash != firstPatch.contentHash,
              "Alan M Bank A exposes real patch names, categories, and distinct content hashes");
        if (!proc.getUiSnapshot().romLoaded) {
            check(!proc.loadPatch(firstPatch) && proc.currentPatchUri() == "nl1_hw::0",
                  "Loading a bundled patch degrades gracefully without a ROM");
            proc.stepPatch(-1);
            check(proc.currentPatchUri() == "nl1_hw::98", "stepPatch wraps hardware 0..98 without a ROM");
            proc.stepPatch(1);
            check(proc.currentPatchUri() == "nl1_hw::0", "stepPatch wraps back to hardware 0 without a ROM");
        }
    }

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

    // 6b. The LIM button lights only while the safety limiter is on
    auto* limBtn = findButtonByTitle(*ed, "Safety Limiter");
    auto* prevBtn = findButtonByTitle(*ed, "Previous Patch");
    check(limBtn != nullptr && prevBtn != nullptr, "Toolbar has the LIM and Previous Patch buttons");
    if (limBtn != nullptr && prevBtn != nullptr) {
        const auto unlit = prevBtn->findColour(juce::TextButton::buttonColourId);
        const auto startText = limBtn->getButtonText();
        while (limBtn->getButtonText() != "LIM:-") limBtn->onClick();
        const bool offUnlit = limBtn->findColour(juce::TextButton::buttonColourId) == unlit;
        limBtn->onClick();
        const bool softLit = limBtn->findColour(juce::TextButton::buttonColourId) != unlit;
        while (limBtn->getButtonText() != startText) limBtn->onClick();
        check(offUnlit && softLit, "LIM button colour follows the limiter mode");
    }

    // 6c. "A>B" fits its button in Verdana, a wide default font
    auto* abCopy = dynamic_cast<juce::TextButton*>(findButtonByTitle(*ed, "Copy A/B"));
    check(abCopy != nullptr, "Toolbar has the Copy A/B button");
    if (abCopy != nullptr) {
        const auto font = abCopy->getLookAndFeel().getTextButtonFont(*abCopy, abCopy->getHeight());
        const juce::Font verdana(juce::FontOptions("Verdana", font.getHeight(), juce::Font::plain).withMetricsKind(font.getMetricsKind()));
        // Same indent as LookAndFeel_V2::drawButtonText.
        const int indent = std::min(juce::roundToInt(font.getHeight() * 0.6f),
                                    2 + std::min(abCopy->getWidth(), abCopy->getHeight()) / 2 / 2);
        const int textW = abCopy->getWidth() - 2 * indent;
        const float neededW = juce::GlyphArrangement::getStringWidth(verdana, "A>B")
                            * juce::Font::getDefaultMinimumHorizontalScaleFactor();
        std::printf("  A>B needs %.1f px, button text area %d px\n", neededW, textW);
        check(neededW <= float(textW), "A>B fits its toolbar button without truncation");
    }

    // 7. Single-mouse SHIFT & MORPH latching, SHIFT + button combos, v2.70 bit/LED regression checks, and focusLost release
    check(OpenAmNl1Processor::BTN_SHIFT == 7 && OpenAmNl1Processor::BTN_MORPH_SET == 16
              && OpenAmNl1Processor::BTN_MORPH_CLEAR == 24,
          "NL1 v2.70 firmware button bits: Shift=7, MorphSet=16, MorphClear=24");
    check(panel.ledPositionForId(3).x < 200.0f && panel.ledPositionForId(6).x < 200.0f
              && panel.ledPositionForId(34).x > 250.0f && panel.ledPositionForId(38).x > 300.0f,
          "NL1 v2.70 LED mapping: LFO1 Wave/Dest (3..9) not swapped with Osc1/Osc2 Wave (34..41)");
    check(panel.ledPositionForId(32).y < panel.ledPositionForId(31).y,
          "NL1 v2.70 Mod Wheel Dest LEDs: OSC 2 (32) above FM AMT (31)");

    // The OSC 1+2 and ARP DOWN labels end before the arpeggiator bracket at x 191
    {
        juce::Image face(juce::Image::ARGB, 2 * nl1ui::NordLead1Panel::kLogicalW, 2 * nl1ui::NordLead1Panel::kLogicalH, true);
        {
            juce::Graphics g(face);
            g.addTransform(juce::AffineTransform::scale(2.0f));
            panel.paintEntireComponent(g, false);
        }
        const auto plate = face.getPixelAt(376, 214);
        int inked = 0;
        for (const auto rows : { juce::Range<int>(184, 198), juce::Range<int>(246, 262) })
            for (int y = rows.getStart(); y < rows.getEnd(); ++y)
                for (const int x : { 380, 381 }) {
                    const auto c = face.getPixelAt(x, y);
                    // The plate grain differs by up to about 65; label ink by 200 or more.
                    if (std::abs(c.getRed() - plate.getRed()) + std::abs(c.getGreen() - plate.getGreen())
                            + std::abs(c.getBlue() - plate.getBlue()) > 140)
                        ++inked;
                }
        std::printf("  label pixels at x 190-191: %d\n", inked);
        check(inked == 0, "OSC 1+2 and ARP DOWN labels end before the arpeggiator bracket");
    }

    const auto shiftBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_SHIFT);
    const auto storeBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_STORE);
    const auto morphBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_MORPH_SET);
    check(!shiftBtn.isEmpty() && !storeBtn.isEmpty() && !morphBtn.isEmpty(), "SHIFT/STORE/MORPH bounds exist");

    const uint32_t shiftBit = 1u << OpenAmNl1Processor::BTN_SHIFT;
    const uint32_t storeBit = 1u << OpenAmNl1Processor::BTN_STORE;
    const uint32_t morphBit = 1u << OpenAmNl1Processor::BTN_MORPH_SET;
    const uint32_t clearBit = 1u << OpenAmNl1Processor::BTN_MORPH_CLEAR;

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

    const auto destination = panel.hwButtonBounds(nl1ui::NordLead1Panel::kModWheelDestBtn);
    clickBtn(destination);
    check(proc.getUiSnapshot().buttonMask == shiftBit,
          "Wheel legend taps shared bit 7 cleanly without latching Shift");
    pumpAudioBlocks(8);
    clickBtn(panel.hwButtonBounds(nl1ui::NordLead1Panel::kClearMorph));
    check(proc.getUiSnapshot().buttonMask == clearBit, "Morph Clear taps dedicated hardware bit 24");
    pumpAudioBlocks(8);
    check(proc.getUiSnapshot().buttonMask == 0, "Morph Clear releases cleanly");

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

    // 7f. Deferred SHIFT release never leaks onto a subsequent MORPH latch or plain button click
    const auto slotBBtn = panel.hwButtonBounds(OpenAmNl1Processor::BTN_SLOT_B);
    const uint32_t slotBBit = 1u << OpenAmNl1Processor::BTN_SLOT_B;
    clickBtn(shiftBtn);
    clickBtn(storeBtn);
    pumpAudioBlocks(5); // 53.3 ms: STORE released, SHIFT still in 20 ms deferred tail
    clickBtn(morphBtn);
    check((proc.getUiSnapshot().buttonMask & morphBit) != 0
          && (proc.getUiSnapshot().buttonMask & shiftBit) == 0,
          "Clicking MORPH during deferred SHIFT tail cancels SHIFT instead of firing SHIFT + MORPH");
    panel.focusLost(juce::Component::focusChangedDirectly);

    clickBtn(shiftBtn);
    clickBtn(storeBtn);
    // Audio paused (0 blocks): immediate plain SLOT B click must not inherit stale SHIFT
    clickBtn(slotBBtn);
    check((proc.getUiSnapshot().buttonMask & slotBBit) != 0
          && (proc.getUiSnapshot().buttonMask & shiftBit) == 0,
          "Clicking SLOT B while deferred SHIFT is pending cancels stale SHIFT");
    pumpAudioBlocks(8);

    // 7g. Right-clicks on non-knob controls never mutate hardware or utility state
    auto rightClickAt = [&](juce::Point<float> pos) {
        panel.mouseDown(makeSyntheticMouse(&panel, pos, juce::ModifierKeys::rightButtonModifier));
        panel.mouseUp(makeSyntheticMouse(&panel, pos, juce::ModifierKeys::rightButtonModifier));
    };
    const bool modeBeforeRightClick = proc.getUiSnapshot().expansion12Voice;
    juce::PopupMenu::dismissAllActiveMenus();
    rightClickAt(modeBtn.getCentre());
    check(proc.getUiSnapshot().expansion12Voice == modeBeforeRightClick, "Right-click on mode_12v is ignored");
    check(juce::PopupMenu::dismissAllActiveMenus(), "Right-click on mode_12v opens the 12V EXP menu");
    rightClickAt(shiftBtn.getCentre());
    check((proc.getUiSnapshot().buttonMask & shiftBit) == 0, "Right-click on SHIFT does not latch SHIFT");
    rightClickAt(storeBtn.getCentre());
    check((proc.getUiSnapshot().buttonMask & storeBit) == 0, "Right-click on STORE does not trigger STORE");
    rightClickAt(panel.keyCenterRect(12).getCentre());
    check(proc.getUiSnapshot().activeNotesLo == 0 && proc.getUiSnapshot().activeNotesHi == 0,
          "Right-click on keybed does not trigger notes");
    rightClickAt(uniModBtn.getCentre());
    check(juce::PopupMenu::dismissAllActiveMenus(), "Right-click on ANALOG opens the unison model menu");
    juce::PopupMenu analogMenu;
    panel.buildUnisonModelMenu(analogMenu);
    juce::PopupMenu::MenuItemIterator menuIt(analogMenu);
    int lockMenuId = 0;
    while (menuIt.next()) {
        if (menuIt.getItem().text == "Lock / MIDI CC...")
            lockMenuId = menuIt.getItem().itemID;
    }
    panel.applyUnisonModelMenuResult(lockMenuId);
    const bool openedGroupMenu = juce::PopupMenu::dismissAllActiveMenus();
    const std::vector<juce::String> unisonIds{ "openam_unison_model", "openam_unison_body", "openam_unison_vintage" };
    std::vector<std::vector<float>> unisonVals;
    const auto groupMenu = proc.midiCc().buildGroupMenu(unisonIds, unisonVals);
    const juce::PopupMenu* lockSubMenu = nullptr;
    const juce::PopupMenu* learnSubMenu = nullptr;
    juce::PopupMenu::MenuItemIterator groupIt(groupMenu);
    while (groupIt.next()) {
        if (groupIt.getItem().text == "Lock Param")
            lockSubMenu = groupIt.getItem().subMenu.get();
        if (groupIt.getItem().text == "MIDI Learn")
            learnSubMenu = groupIt.getItem().subMenu.get();
    }
    const auto countUnisonSub = [&](const juce::PopupMenu* sub) {
        return (sub == nullptr) ? 0 : std::count_if(unisonIds.begin(), unisonIds.end(), [&](const juce::String& id) {
            const auto targetName = proc.apvts().getParameter(id)->getName(64);
            juce::PopupMenu::MenuItemIterator subIt(*sub);
            while (subIt.next()) {
                if (subIt.getItem().text == targetName)
                    return true;
            }
            return false;
        });
    };
    const auto unisonParamsListed = countUnisonSub(lockSubMenu);
    const auto unisonLearnListed = countUnisonSub(learnSubMenu);
    check(lockMenuId != 0 && openedGroupMenu && unisonParamsListed == 3 && unisonLearnListed == 3,
          "ANALOG menu's Lock / MIDI CC item opens the menu with Lock Param and MIDI Learn for model, body and vintage");

    // 7h. setStateInformation without ROM clears latched SHIFT and refreshes snapshot
    juce::MemoryBlock savedState;
    proc.getStateInformation(savedState);
    clickBtn(shiftBtn);
    check((proc.getUiSnapshot().buttonMask & shiftBit) != 0, "SHIFT latched prior to state restore");
    proc.setStateInformation(savedState.getData(), int(savedState.getSize()));
    panel.refreshSnapshot();
    check((proc.getUiSnapshot().buttonMask & shiftBit) == 0, "setStateInformation without ROM clears latched SHIFT");

    // 7j. The Semitones readout spans the panel's +/-60 st
    juce::String hoverValue;
    const auto savedHoverInfo = panel.onHoverInfo;
    panel.onHoverInfo = [&](const juce::String&, const juce::String& value, int, bool, bool, const juce::String&) { hoverValue = value; };
    auto* semiParam = proc.apvts().getParameter("osc2_semi");
    semiParam->setValueNotifyingHost(1.0f);
    panel.mouseMove(makeSyntheticMouse(&panel, { 1.0f, 1.0f }));
    panel.mouseMove(makeSyntheticMouse(&panel, { 334.0f, 65.0f }));
    check(hoverValue == "+60 st", "Semitones readout reads +60 st at full scale");
    semiParam->setValueNotifyingHost(0.5f);
    panel.onHoverInfo = savedHoverInfo;

    // 7i. Real MC68331 CPU button-matrix polling verifies sample-accurate SHIFT + STORE ordering
    //     across 44.1k/2048, 48k/4096, 48k/512, and 11.025k/512 buffers
    const auto probeRom = buildShiftComboProbeRom();
    struct BufferCase { double sr; int blockSize; const char* label; };
    static constexpr BufferCase kCases[] = {
        { 44100.0, 2048, "44.1kHz/2048" },
        { 48000.0, 4096, "48kHz/4096" },
        { 48000.0,  512, "48kHz/512" },
        { 11025.0,  512, "11.025kHz/512" },
    };
    for (const auto& c : kCases) {
        OpenAmNl1Processor hwProc;
        hwProc.setPlayConfigDetails(0, 2, c.sr, c.blockSize);
        hwProc.prepareToPlay(c.sr, c.blockSize);
        const bool loaded = hwProc.loadRomMemory(probeRom.data(), probeRom.size(), "ProbeROM");
        check(loaded, c.label);
        if (!loaded) continue;

        std::unique_ptr<OpenAmNl1Editor> hwEd(static_cast<OpenAmNl1Editor*>(hwProc.createEditor()));
        auto& hwPanel = hwEd->panel();
        const auto sBtn = hwPanel.hwButtonBounds(OpenAmNl1Processor::BTN_SHIFT);
        const auto stBtn = hwPanel.hwButtonBounds(OpenAmNl1Processor::BTN_STORE);

        hwPanel.mouseDown(makeSyntheticMouse(&hwPanel, sBtn.getCentre()));
        hwPanel.mouseUp(makeSyntheticMouse(&hwPanel, sBtn.getCentre()));
        hwPanel.mouseDown(makeSyntheticMouse(&hwPanel, stBtn.getCentre()));
        hwPanel.mouseUp(makeSyntheticMouse(&hwPanel, stBtn.getCentre()));

        const int totalSamples = int(std::ceil(c.sr * 0.12)); // 120 ms covers 45 ms + 65 ms + idle tail
        const int blocks = (totalSamples + c.blockSize - 1) / c.blockSize;
        juce::AudioBuffer<float> buf(2, c.blockSize);
        for (int b = 0; b < blocks; ++b) {
            buf.clear();
            juce::MidiBuffer m;
            hwProc.processBlock(buf, m);
        }

        const auto snap = hwProc.getUiSnapshot();
        const bool sawBoth        = (snap.ledMask & (1ULL << 0)) != 0;  // ledCols_[0] bit 0
        const bool sawShiftTail   = (snap.ledMask & (1ULL << 46)) != 0; // ledCols_[0] bit 1
        const bool sawFullRelease = (snap.ledMask & (1ULL << 36)) != 0; // ledCols_[0] bit 2
        const bool sawBadOrder    = (snap.ledMask & (1ULL << 25)) != 0; // ledCols_[0] bit 3
        if (!sawBoth || !sawShiftTail || !sawFullRelease || sawBadOrder || snap.buttonMask != 0) {
            std::fprintf(stderr, "UI_CHECK FAIL: MC68331 %s combo probe (both=%d tail=%d rel=%d bad=%d mask=0x%X)\n",
                         c.label, sawBoth, sawShiftTail, sawFullRelease, sawBadOrder, snap.buttonMask);
            failures++;
        }
    }

    // 7k. A knob's menu opens at the knob, not at the panel edge
    juce::PopupMenu::dismissAllActiveMenus();
    rightClickAt({ 334.0f, 65.0f });
    auto& desktop = juce::Desktop::getInstance();
    const auto* knobMenu = desktop.getNumComponents() > 0 ? desktop.getComponent(desktop.getNumComponents() - 1) : nullptr;
    const auto knobScreen = panel.localPointToGlobal(juce::Point<float>(334.0f, 65.0f));
    std::printf("  knob menu x %d, knob x %.0f\n", knobMenu != nullptr ? knobMenu->getScreenX() : -1, knobScreen.x);
    check(knobMenu != nullptr && std::abs(float(knobMenu->getScreenX()) - knobScreen.x) < 40.0f, "Knob menu opens at the knob");
    juce::PopupMenu::dismissAllActiveMenus();

    // 7l. Wave 2A/2B/2C/2D: JUCE 8 mouseUp, off-keybed glissando, CC override reset at default, overlay guards, and ROM label height
    {
        const juce::ModifierKeys leftMods(juce::ModifierKeys::leftButtonModifier);
        const juce::ModifierKeys rightOnlyMods(juce::ModifierKeys::rightButtonModifier);
        const auto k0 = panel.keyCenterRect(0).getCentre();
        panel.mouseDown(makeSyntheticMouse(&panel, k0, leftMods));
        check((proc.getUiSnapshot().activeNotesLo & (1ULL << 36)) != 0, "Wave 2A: key 0 mouseDown triggers MIDI 36");
        panel.mouseUp(makeSyntheticMouse(&panel, k0, rightOnlyMods));
        check((proc.getUiSnapshot().activeNotesLo & (1ULL << 36)) != 0, "Wave 2A: stray right-only mouseUp does not drop left-held key");
        // Drag above keybed (off-keybed glissando) releases activeMouseKey_ immediately
        panel.mouseDrag(makeSyntheticMouse(&panel, { k0.x, 220.0f }, leftMods));
        check((proc.getUiSnapshot().activeNotesLo & (1ULL << 36)) == 0, "Wave 2A: off-keybed glissando drag releases held key");
        panel.mouseUp(makeSyntheticMouse(&panel, { k0.x, 220.0f }, leftMods));

        // Pitch stick snaps back to 0.0 on JUCE 8 leftButtonModifier mouseUp
        const auto psC = panel.pitchTroughRect().getCentre();
        panel.mouseDown(makeSyntheticMouse(&panel, psC, leftMods));
        panel.mouseDrag(makeSyntheticMouse(&panel, { psC.x + 24.0f, psC.y }, leftMods));
        check(std::fabs(proc.getUiSnapshot().pitchStick) > 0.1f, "Wave 2A: pitch stick drag bends away from center");
        panel.mouseUp(makeSyntheticMouse(&panel, { psC.x + 24.0f, psC.y }, leftMods));
        check(std::fabs(proc.getUiSnapshot().pitchStick) < 1e-4f, "Wave 2A: JUCE 8 leftButtonModifier mouseUp centers pitch stick");

        // CC override reset when host parameter is ALREADY at default
        proc.midiCc().resetParamToDefault("filt_freq");
        proc.midiCc().assignCc("filt_freq", 74);
        proc.midiCc().applyCc(74, 12);
        check(proc.midiCc().hasOverride("filt_freq"), "Wave 2C: CC 74 creates override on filt_freq");
        proc.midiCc().resetParamToDefault("filt_freq");
        check(!proc.midiCc().hasOverride("filt_freq"),
              "Wave 2C: resetParamToDefault clears CC override even when host param was already at default");
        proc.midiCc().assignCc("filt_freq", -1);

        // Interactive MIDI Learn: arm, ignore CC 120/121/123, capture CC 0 and normal CC through processBlock,
        // immediate apply, flushHostNotification, unlearn, and Esc banner cancel.
        {
            auto sendCcBlock = [&](std::initializer_list<std::pair<int, int>> ccs) {
                juce::AudioBuffer<float> buf(2, 256);
                buf.clear();
                juce::MidiBuffer midi;
                int pos = 0;
                for (const auto& kv : ccs)
                    midi.addEvent(juce::MidiMessage::controllerEvent(1, kv.first, kv.second), pos++);
                proc.processBlock(buf, midi);
            };

            proc.midiCc().resetParamToDefault("filt_freq");
            const float defaultFilt = proc.midiCc().valueFor("filt_freq");
            const int baseChildren = ed->getNumChildComponents();
            proc.midiCc().startLearn("filt_freq", ed.get());
            const bool armedOk = proc.midiCc().isLearning("filt_freq")
                              && proc.midiCc().learningDisplayName() == "Filter Frequency"
                              && ed->getNumChildComponents() == baseChildren + 1;
            sendCcBlock({ { 120, 0 }, { 121, 0 }, { 123, 0 } });
            const bool ignoredMode = proc.midiCc().isLearning("filt_freq")
                                  && proc.midiCc().assignment("filt_freq") == -1;
            sendCcBlock({ { 0, 64 } });
            const float exp64 = 64.0f / 127.0f;
            const bool learnedCc0 = !proc.midiCc().isLearning()
                                 && proc.midiCc().assignment("filt_freq") == 0
                                 && proc.midiCc().hasMapping(0)
                                 && std::fabs(proc.midiCc().valueFor("filt_freq") - exp64) < 0.02f
                                 && proc.midiCc().flushHostNotification()
                                 && !proc.midiCc().flushHostNotification();
            proc.midiCc().startLearn("filt_freq", ed.get());
            sendCcBlock({ { 74, 100 } });
            const float exp100 = 100.0f / 127.0f;
            const bool learnedCc74 = !proc.midiCc().isLearning()
                                  && proc.midiCc().assignment("filt_freq") == 74
                                  && std::fabs(proc.midiCc().valueFor("filt_freq") - exp100) < 0.02f
                                  && proc.midiCc().flushHostNotification()
                                  && !proc.midiCc().hasMapping(0);
            proc.midiCc().assignCc("filt_freq", -1);
            const bool unlearnedOk = proc.midiCc().assignment("filt_freq") == -1
                                  && !proc.midiCc().hasMapping(74)
                                  && std::fabs(proc.midiCc().valueFor("filt_freq") - defaultFilt) < 0.02f;
            proc.midiCc().startLearn("filt_freq", ed.get());
            const bool escCancelled = ed->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey))
                                   && !proc.midiCc().isLearning()
                                   && ed->getNumChildComponents() == baseChildren;
            check(armedOk && ignoredMode && learnedCc0 && learnedCc74 && unlearnedOk && escCancelled,
                  "MIDI Learn ignores CC 120/121/123, captures CC 0 and normal CC through processBlock with immediate apply, flushHostNotification, unlearn, and Esc banner cancel");
        }

        // Overlay Cmd+Z guard, Esc close, and ExtendedSettingsDialog Interface & HW ROM label height >= 180
        ed->setBrowserOverlayVisible(true);
        check(!ed->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)),
              "Wave 2B: Cmd+Z blocked while Patch Browser overlay is open");
        check(ed->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),
              "Wave 2C: Esc closes Patch Browser overlay");

        ed->setSettingsOverlayVisible(true);
        int maxRomLblH = 0;
        std::function<void(juce::Component&)> scanRomLbl = [&](juce::Component& c) {
            if (auto* lbl = dynamic_cast<juce::Label*>(&c))
                if (lbl->getText().contains("Expected:") && lbl->getText().contains("SHA-256:"))
                    maxRomLblH = std::max(maxRomLblH, lbl->getHeight());
            if (auto* tabs = dynamic_cast<juce::TabbedComponent*>(&c))
                for (int ti = 0; ti < tabs->getNumTabs(); ++ti)
                    if (auto* page = tabs->getTabContentComponent(ti))
                        scanRomLbl(*page);
            for (auto* ch : c.getChildren())
                scanRomLbl(*ch);
        };
        scanRomLbl(*ed);
        ed->setSettingsOverlayVisible(false);
        check(maxRomLblH >= 180, "Wave 2D: ExtendedSettingsDialog Interface & HW ROM label height >= 180 px");
    }

    // 8. Phase 0/1/2/3 Regression Tests: Cold/Warm State Restore + Live Edit-Buffer Recall +
    //    Program Index Recall + ROM SHA-256/CRC32 + MidiOutFramer + LastSessionState + ExtendedSettings + Undo/A-B
    {
        const auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getChildFile("nl1-suite-test-" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64()));
        tmpDir.createDirectory();
        const auto probeRomFile = tmpDir.getChildFile("probe_nl1.rom");
        probeRomFile.replaceWithData(probeRom.data(), probeRom.size());

        OpenAmNl1Processor p1;
        p1.prepareToPlay(48000.0, 512);
        check(p1.loadRomFile(probeRomFile), "Cold ROM file load succeeded");
        check(p1.currentPatchUri() == "nl1_hw::40" && p1.currentPatchName() == "ROM 41",
              "Interactive loadRomFile selects factory ROM 41");
        check(p1.getRomSha256().length() == 64 && p1.getRomCrc32Hex().length() == 8, "ROM SHA-256 & CRC32 computed");

        const auto& p1Banks = p1.patchBankManager().banks();
        if (!p1Banks.empty() && p1Banks[0].patches.size() > 5) {
            check(p1.loadPatch(p1Banks[0].patches[0])
                      && p1.currentPatchUri() == "nl1_alan_m_bank_a::0"
                      && p1.currentPatchName() == "BA Bass 2",
                  "Loading bundled slot 0 updates active URI and name when ROM is loaded");
            p1.stepPatch(-1);
            check(p1.currentPatchUri() == "nl1_alan_m_bank_a::39" && p1.currentPatchName() == "PLK Pluck 9",
                  "stepPatch(-1) wraps bundled slot 0 to 39 (PLK Pluck 9)");
            p1.stepPatch(1);
            check(p1.currentPatchUri() == "nl1_alan_m_bank_a::0" && p1.currentPatchName() == "BA Bass 2",
                  "stepPatch(1) wraps bundled slot 39 back to 0 (BA Bass 2)");
            p1.stepPatch(1);
            check(p1.currentPatchUri() == "nl1_alan_m_bank_a::1" && p1.currentPatchName() == "BA Bass 6",
                  "stepPatch(1) advances bundled slot 0 to 1 (BA Bass 6)");
        }

        const auto noopSyx = tmpDir.getChildFile("noop.syx");
        const uint8_t noopBytes[4] = { 0xF0u, 0x33u, 0x0Fu, 0xF7u };
        noopSyx.replaceWithData(noopBytes, sizeof(noopBytes));
        check(p1.loadSysexFile(noopSyx) && p1.currentPatchUri() == "nl1_hw::40",
              "loadSysexFile clears active bundled patch selection");

        if (!p1Banks.empty() && p1Banks[0].patches.size() > 5) {
            check(p1.loadPatch(p1Banks[0].patches[5])
                      && p1.currentPatchUri() == "nl1_alan_m_bank_a::5"
                      && p1.currentPatchName() == "BA Bass 13",
                  "Loading bundled slot 5 updates active URI and name when ROM is loaded");
            juce::MemoryBlock bundledBlob;
            p1.getStateInformation(bundledBlob);
            OpenAmNl1Processor pBundled;
            pBundled.prepareToPlay(48000.0, 512);
            pBundled.setStateInformation(bundledBlob.getData(), int(bundledBlob.getSize()));
            check(pBundled.currentPatchUri() == "nl1_alan_m_bank_a::5" && pBundled.currentPatchName() == "BA Bass 13",
                  "State round-trip restores active bundled slot 5");

            p1.uiSelectProgram(0);
            check(p1.currentPatchUri() == "nl1_hw::0" && p1.currentPatchName() == "User 01",
                  "Selecting a hardware program clears active bundled patch selection");
            p1.stepPatch(-1);
            check(p1.currentPatchUri() == "nl1_hw::98" && p1.getCurrentProgram() == 98,
                  "stepPatch(-1) wraps hardware program 0 to 98");
            p1.stepPatch(1);
            check(p1.currentPatchUri() == "nl1_hw::0" && p1.getCurrentProgram() == 0,
                  "stepPatch(1) wraps hardware program 98 back to 0");
        }

        // Tweak program + live knob edit + Lock Param + CC assignment + ExtendedSettings + A/B Compare
        p1.uiSelectProgram(27);
        p1.uiSetKnobAdc(nl1::NordLead1Board::ADC_FILT_FREQ, 0.23f);
        p1.uiSetKnobAdc(nl1::NordLead1Board::ADC_FILT_RES, 0.81f);
        {
            juce::AudioBuffer<float> abuf(2, 512);
            juce::MidiBuffer mb;
            p1.processBlock(abuf, mb);
        }
        p1.midiCc().assignCc("filt_freq", 74);
        p1.midiCc().setLocked("filt_res", true);
        auto ext = p1.getExtendedSettings();
        ext.rt.limiterMode = static_cast<int>(suite::SafetyLimiter::Mode::Lookahead);
        ext.rt.postFx.enabled = true;
        ext.rt.postFx.delayOn = true;
        p1.applyExtendedSettings(ext);
        p1.prepareToPlay(48000.0, 512);
        check(p1.getLatencySamples() == suite::SafetyLimiter::kLookaheadSamples, "Lookahead PDC = 64 samples");
        p1.selectAbSlot(1);
        p1.uiSetKnobAdc(nl1::NordLead1Board::ADC_FILT_FREQ, 0.67f);

        juce::MemoryBlock stateBlob;
        p1.getStateInformation(stateBlob);

        // Cold restore into brand-new processor (no ROM pre-loaded!) must restore ROM + program 27 + live edits + A/B + ExtendedSettings!
        OpenAmNl1Processor pCold;
        pCold.prepareToPlay(48000.0, 512);
        pCold.setStateInformation(stateBlob.getData(), int(stateBlob.getSize()));
        check(pCold.getUiSnapshot().romLoaded, "Cold setStateInformation loads saved ROM without early-return bug");
        check(pCold.getCurrentProgram() == 27 && pCold.currentPatchUri() == "nl1_hw::27"
                  && pCold.currentPatchName() == "User 28",
              "Cold setStateInformation restores hardware program 27 overriding startup default");
        check(std::fabs(pCold.apvts().getRawParameterValue("filt_freq")->load() - 0.67f) < 0.01f,
              "Cold setStateInformation preserves live unsaved APVTS knob edit");
        check(std::fabs(pCold.apvts().getRawParameterValue("filt_res")->load() - 0.81f) < 0.01f,
              "Cold setStateInformation preserves live resonance edit");
        check(pCold.midiCc().assignment("filt_freq") == 74 && pCold.midiCc().isLocked("filt_res"),
              "MIDI CC + Lock Param survive state round-trip");
        check(pCold.abActiveSlot() == 1, "A/B active slot survives state round-trip");
        pCold.selectAbSlot(0);
        check(std::fabs(pCold.apvts().getRawParameterValue("filt_freq")->load() - 0.23f) < 0.01f,
              "A/B Slot A survives state round-trip");
        check(pCold.getExtendedSettings().rt.postFx.delayOn, "ExtendedSettings Post-FX survives round-trip");

        // SysEx export + LastSessionState persistence
        const auto syxOut = tmpDir.getChildFile("export.syx");
        check(!pCold.exportCurrentSysex(syxOut) && !syxOut.existsAsFile(),
              "SysEx export writes no file when the firmware sends no program dump");

        const auto sessFile = tmpDir.getChildFile("last-session.bin");
        {
            OpenAmNl1Processor psA;
            psA.lastSessionForTesting().enableForTesting(sessFile);
            psA.uiSelectProgram(14);
            psA.uiSetKnobAdc(nl1::NordLead1Board::ADC_AMP_REL, 0.77f);
            psA.lastSessionForTesting().saveNow();
        }
        {
            OpenAmNl1Processor psB;
            psB.lastSessionForTesting().enableForTesting(sessFile);
            check(psB.getCurrentProgram() == 14 && psB.currentPatchUri() == "nl1_hw::14",
                  "LastSessionState recalls hardware program overriding startup default");
            check(std::fabs(psB.apvts().getRawParameterValue("amp_rel")->load() - 0.77f) < 0.01f,
                  "LastSessionState recalls knob edits across restart");
        }
        check(suite::LastSessionState::isPluginHelperProcessName("auvaltool")
                  && suite::LastSessionState::isPluginHelperProcessName("pluginval")
                  && suite::LastSessionState::isPluginHelperProcessName("vst3plugintesthost")
                  && suite::LastSessionState::isPluginHelperProcessName("python")
                  && suite::LastSessionState::isPluginHelperProcessName("python3")
                  && suite::LastSessionState::isPluginHelperProcessName("python3.12")
                  && suite::LastSessionState::isPluginHelperProcessName("pythonw")
                  && !suite::LastSessionState::isPluginHelperProcessName("reaper"),
              "Validators, Python helpers, and test hosts do not write the last-session file");
#if JUCE_MAC
        suite::LastSessionState settingsProbe(pCold, "OpenAM-NL1");
        check(settingsProbe.standaloneSettingsFile() == juce::File("~/Library/Application Support/OpenAM-NL1.settings"),
              "Crash recovery checks the settings file the Standalone writes");
#endif

        // Undo / Redo test
        pCold.recordUndoSnapshot();
        pCold.uiSetKnobAdc(nl1::NordLead1Board::ADC_OSC_MIX, 0.91f);
        pCold.recordUndoSnapshot();
        check(pCold.performUndo(), "Undo executes cleanly");
        check(pCold.performRedo() && std::fabs(pCold.apvts().getRawParameterValue("osc_mix")->load() - 0.91f) < 0.01f,
              "Redo restores edited knob cleanly");

        // Regression: lockMasterSection preserves master volume & limiter across setStateInformation()
        auto lockExt = pCold.getExtendedSettings();
        lockExt.rt.lockMasterSection = true;
        lockExt.rt.masterVolumeDb = -5.0f;
        lockExt.rt.limiterMode = 2;
        pCold.applyExtendedSettings(lockExt, false);
        if (auto* ml = pCold.apvts().getParameter("master_level"))
            ml->setValueNotifyingHost(0.39f);
        pCold.setStateInformation(stateBlob.getData(), int(stateBlob.getSize()));
        const auto afterExt = pCold.getExtendedSettings();
        const float lockedMaster = pCold.apvts().getParameter("master_level") != nullptr
                                       ? pCold.apvts().getParameter("master_level")->getValue()
                                       : 0.0f;
        check(afterExt.rt.lockMasterSection
                  && std::fabs(afterExt.rt.masterVolumeDb - (-5.0f)) < 0.01f
                  && afterExt.rt.limiterMode == 2
                  && std::fabs(lockedMaster - 0.39f) < 0.01f,
              "lockMasterSection preserves master volume & limiter across setStateInformation()");

        // Regression: pastePatchFromClipboard preserves locked master_level & locked parameters
        if (auto* ml = pCold.apvts().getParameter("master_level")) ml->setValueNotifyingHost(0.90f);
        pCold.copyPatchToClipboard();
        if (auto* ml = pCold.apvts().getParameter("master_level")) ml->setValueNotifyingHost(0.25f);
        if (auto* ff = pCold.apvts().getParameter("filt_freq")) ff->setValueNotifyingHost(0.84f);
        pCold.midiCc().setLocked("filt_freq", true);
        pCold.pastePatchFromClipboard();
        const float pasteMaster = pCold.apvts().getParameter("master_level") != nullptr
                                      ? pCold.apvts().getParameter("master_level")->getValue()
                                      : 0.0f;
        const float pasteFreq = pCold.apvts().getParameter("filt_freq") != nullptr
                                    ? pCold.apvts().getParameter("filt_freq")->getValue()
                                    : 0.0f;
        check(std::fabs(pasteMaster - 0.25f) < 0.01f && std::fabs(pasteFreq - 0.84f) < 0.01f,
              "pastePatchFromClipboard preserves locked master_level and locked parameters");
        pCold.midiCc().setLocked("filt_freq", false);

        tmpDir.deleteRecursively();
    }

    // 8b. SoftClip passes -6 dBFS unchanged and holds +6 dBFS at the -0.3 dB ceiling
    {
        suite::SafetyLimiter softClip;
        softClip.prepare(48000.0);
        softClip.setMode(suite::SafetyLimiter::Mode::SoftClip);
        float maxDiff = 0.0f;
        float maxLoud = 0.0f;
        for (const float amp : { 0.5012f, 1.9953f }) { // -6 and +6 dBFS
            std::vector<float> sine(4800);
            for (size_t i = 0; i < sine.size(); ++i)
                sine[i] = amp * float(std::sin(2.0 * juce::MathConstants<double>::pi * 1000.0 * double(i) / 48000.0));
            auto out = sine;
            softClip.process(out.data(), out.data(), int(out.size()));
            for (size_t i = 0; i < out.size(); ++i) {
                if (amp < 1.0f) maxDiff = std::max(maxDiff, std::fabs(out[i] - sine[i]));
                else maxLoud = std::max(maxLoud, std::fabs(out[i]));
            }
        }
        std::printf("  SoftClip: -6 dBFS max change %.6f, +6 dBFS peak %.6f\n", maxDiff, maxLoud);
        check(maxDiff == 0.0f && maxLoud <= std::pow(10.0f, -0.3f / 20.0f) + 1.0e-6f,
              "SoftClip is transparent at -6 dBFS and stays at the ceiling at +6 dBFS");
    }

    // 9. Stuck notes on the real v2.70 firmware. ctest sets NL1_TEST_ROM when roms/ holds the EPROM.
    if (const char* romPath = std::getenv("NL1_TEST_ROM")) {
        OpenAmNl1Processor sp;
        sp.setPlayConfigDetails(0, 2, 48000.0, 4096);
        sp.prepareToPlay(48000.0, 4096);
        check(sp.loadRomFile(juce::File(romPath)), "Real NL1 ROM loads for the stuck-note checks");
        // Use short-release Alan M Bank A slot 0; default ROM 41 has a ~2 s release tail.
        const auto& spBanks = sp.patchBankManager().banks();
        check(!spBanks.empty() && !spBanks[0].patches.empty() && sp.loadPatch(spBanks[0].patches[0]),
              "Loaded short-release patch for stuck-note checks");
        struct TimedMidi { int at; juce::MidiMessage msg; };
        // Plays the events like a host and returns the peak of the last 100 ms, 500 ms after the last event
        auto tailPeak = [&](int blockSize, const std::vector<TimedMidi>& events, int bypassFrom = -1, int bypassTo = -1) {
            const int total = events.back().at + 24000;
            juce::AudioBuffer<float> b(2, blockSize);
            float peak = 0.0f;
            for (int start = 0; start < total; start += blockSize) {
                juce::MidiBuffer midi;
                for (const auto& e : events)
                    if (e.at >= start && e.at < start + blockSize) midi.addEvent(e.msg, e.at - start);
                b.clear();
                if (start >= bypassFrom && start < bypassTo) sp.processBlockBypassed(b, midi);
                else sp.processBlock(b, midi);
                if (start + blockSize > total - 4800)
                    peak = std::max({ peak, b.getMagnitude(0, 0, blockSize), b.getMagnitude(1, 0, blockSize) });
            }
            return peak;
        };
        const auto on = [](int note) { return juce::MidiMessage::noteOn(1, note, uint8_t(100)); };
        const auto off = [](int note) { return juce::MidiMessage::noteOff(1, note); };
        float worst = 0.0f;
        for (int bs : { 1, 7, 64, 512, 4096 }) {
            const int offAt = bs * ((4800 + bs - 1) / bs) - 1; // last sample of a block
            const auto offMsg = (bs % 2 != 0) ? juce::MidiMessage::noteOn(1, 48, uint8_t(0)) : off(48);
            const float pk = tailPeak(bs, { { 0, on(48) }, { offAt, offMsg } });
            std::printf("  stuck notes: block %4d, on at 0, off at %d: tail peak %.2e\n", bs, offAt, pk);
            worst = std::max(worst, pk);
        }
        check(worst < 1e-4f, "Host note on/off at block edges ends silent for block sizes 1 to 4096");
        const std::vector<std::vector<TimedMidi>> cases = {
            { { 0, on(48) }, { 2400, on(48) }, { 4800, off(48) }, { 7200, off(48) } },
            { { 0, on(48) }, { 4800, off(48) }, { 4800, on(48) }, { 9600, off(48) } },
            { { 0, on(48) }, { 4800, on(48) }, { 4800, off(48) } },
            { { 0, on(48) }, { 4810, off(48) }, { 4900, on(48) }, { 9600, off(48) } },
        };
        worst = 0.0f;
        for (const auto& c : cases)
            worst = std::max(worst, tailPeak(512, c));
        std::vector<TimedMidi> chord;
        for (int i = 0; i < 10; ++i) chord.push_back({ 4800 + i, on(40 + 3 * i) });
        for (int i = 0; i < 10; ++i) chord.push_back({ 4810 + i, off(40 + 3 * i) });
        worst = std::max(worst, tailPeak(512, chord));
        std::printf("  stuck notes: same key twice, same-sample on/off, 10-note chord in one block: worst tail peak %.2e\n", worst);
        check(worst < 1e-4f, "Repeated keys, same-sample note pairs and a one-block chord end silent");
        const float bypassPk = tailPeak(512, { { 0, on(48) }, { 4800, off(48) } }, 4608, 4608 + 4 * 512);
        std::printf("  stuck notes: note-off sent while bypassed: tail peak %.2e\n", bypassPk);
        check(bypassPk < 1e-4f, "A note-off sent while the host bypasses the plugin still ends the note");

        // A SysEx load holds the board. A note-off sent meanwhile must still end the note.
        const auto bankFile = juce::File::createTempFile(".syx");
        bankFile.replaceWithData(nl1presets::Alan_M_NL1_Bank_A_syx, size_t(nl1presets::Alan_M_NL1_Bank_A_syxSize));
        juce::AudioBuffer<float> b(2, 512);
        juce::MidiBuffer midi;
        midi.addEvent(on(48), 0);
        for (int i = 0; i < 20; ++i) {
            b.clear();
            sp.processBlock(b, midi);
            midi.clear();
        }
        std::thread sysexLoad([&] { sp.loadSysexFile(bankFile); });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        midi.addEvent(off(48), 0);
        b.clear();
        sp.processBlock(b, midi);
        const bool hitLoad = b.getMagnitude(0, 0, 512) == 0.0f;
        sysexLoad.join();
        bankFile.deleteFile();
        midi.clear();
        // The firmware is still storing the bank for about 0.75 s, so it handles the note-off late
        float loadPk = 0.0f;
        for (int i = 0; i < 160; ++i) {
            b.clear();
            sp.processBlock(b, midi);
            if (i >= 150) loadPk = std::max({ loadPk, b.getMagnitude(0, 0, 512), b.getMagnitude(1, 0, 512) });
        }
        std::printf("  stuck notes: note-off sent during a SysEx load (hit=%d): tail peak %.2e\n", int(hitLoad), loadPk);
        check(hitLoad && loadPk < 1e-4f, "A note-off sent during a SysEx load still ends the note");

        // Notes held only by the sustain pedal must end when bypass or CC 120 releases everything
        const auto cc = [](int number, int value) { return juce::MidiMessage::controllerEvent(1, number, value); };
        const float pedalBypassPk = tailPeak(512, { { 0, cc(64, 127) }, { 100, on(48) }, { 2400, off(48) }, { 4800, cc(64, 0) } }, 4608, 4608 + 4 * 512);
        const float pedalCc120Pk = tailPeak(512, { { 0, cc(64, 127) }, { 100, on(48) }, { 2400, off(48) }, { 4800, cc(120, 0) } });
        std::printf("  stuck notes: sustained note, pedal-up sent while bypassed: %.2e, CC 120 with the pedal down: %.2e\n",
                    pedalBypassPk, pedalCc120Pk);
        check(pedalBypassPk < 1e-4f && pedalCc120Pk < 1e-4f, "Bypass and CC 120 end notes held by the sustain pedal");

        // Regression: fresh real-ROM startup seeds blank User 01-40 with Alan M Bank A and keeps ROM 41 active.
        auto playPeak = [&](OpenAmNl1Processor& proc, int holdBlocks) {
            juce::AudioBuffer<float> buf(2, 512);
            juce::MidiBuffer m;
            m.addEvent(on(60), 0);
            float pk = 0.0f;
            for (int i = 0; i < holdBlocks; ++i) {
                buf.clear();
                proc.processBlock(buf, m);
                m.clear();
                pk = std::max({ pk, buf.getMagnitude(0, 0, 512), buf.getMagnitude(1, 0, 512) });
            }
            m.addEvent(off(60), 0);
            buf.clear();
            proc.processBlock(buf, m);
            return pk;
        };
        auto checkAllUserSlotsPopulated = [&](OpenAmNl1Processor& proc) {
            const auto eeFile = juce::File::createTempFile(".bin");
            const bool exported = proc.exportEepromDump(eeFile);
            juce::MemoryBlock eeMb;
            const bool loaded = exported && eeFile.loadFileAsData(eeMb) && eeMb.getSize() == nl1::I2cEeprom24C16::kSize;
            eeFile.deleteFile();
            if (!loaded) return false;
            const auto* ee = static_cast<const uint8_t*>(eeMb.getData());
            for (int s = 0; s < 40; ++s) {
                bool anyData = false;
                for (int k = 0; k < 50; ++k)
                    if (ee[s * 50 + k] != 0xFFu) anyData = true;
                if (!anyData) return false;
            }
            return true;
        };

        {
            OpenAmNl1Processor seedProc;
            seedProc.setPlayConfigDetails(0, 2, 48000.0, 512);
            seedProc.prepareToPlay(48000.0, 512);
            check(seedProc.loadRomFile(juce::File(romPath)), "Seed test loads real NL1 ROM");
            check(checkAllUserSlotsPopulated(seedProc), "Fresh ROM load seeds all 40 blank User EEPROM slots");
            check(seedProc.currentPatchUri() == "nl1_hw::40" && seedProc.getUiSnapshot().displayText == "41",
                  "Fresh ROM load leaves display and program on ROM 41");

            seedProc.uiSelectProgram(0);
            const float user1Pk = playPeak(seedProc, 32);
            seedProc.uiSelectProgram(39);
            const float user40Pk = playPeak(seedProc, 32);
            check(user1Pk > 0.02f && user40Pk > 0.02f, "Seeded User 01 and User 40 produce audible audio");

            // 12V <-> 4V toggle preserves ROM 41 instead of dropping onto User 01
            seedProc.uiSelectProgram(40);
            (void)playPeak(seedProc, 4);
            seedProc.uiSetExpansion12Voice(false);
            check(seedProc.getCurrentProgram() == 40 && seedProc.getUiSnapshot().displayText == "41",
                  "Switching 12V -> 4V preserves ROM 41");
            const float mode4Pk = playPeak(seedProc, 32);
            check(mode4Pk > 0.02f, "ROM 41 remains audible after switching to 4V mode");
            seedProc.uiSetExpansion12Voice(true);
            check(seedProc.getCurrentProgram() == 40 && seedProc.getUiSnapshot().displayText == "41",
                  "Switching 4V -> 12V preserves ROM 41");

            // Reset restores ROM 41 instead of leaving currentProgram_ out of sync with User 01
            seedProc.uiSelectProgram(12);
            seedProc.uiHardReset(false);
            check(seedProc.getCurrentProgram() == 40 && seedProc.getUiSnapshot().displayText == "41",
                  "uiHardReset(false) resets both hardware display and currentProgram_ to ROM 41");

            // Program Change 99 selects Percussion Kit P0. Keep this before the bank load below:
            // right after that load, Program Change 98 and 99 left the display at 40.
            juce::AudioBuffer<float> pcBuf(2, 512);
            juce::MidiBuffer pcMidi;
            pcMidi.addEvent(juce::MidiMessage::programChange(1, 99), 0);
            for (int i = 0; i < 16; ++i) {
                pcBuf.clear();
                seedProc.processBlock(pcBuf, pcMidi);
                pcMidi.clear();
            }
            std::printf("  Program Change 99 display: %s\n", seedProc.getUiSnapshot().displayText.c_str());
            check(seedProc.getUiSnapshot().displayText == "P0", "Program Change 99 selects Percussion Kit P0");
            seedProc.uiSelectProgram(40);
            (void)playPeak(seedProc, 4);

            // Full-bank SysEx load under turboMidi=true writes through slot 40 before returning
            auto turboExt = seedProc.getExtendedSettings();
            turboExt.rt.turboMidi = true;
            seedProc.applyExtendedSettings(turboExt, false);
            auto readEeprom = [&](OpenAmNl1Processor& proc) {
                std::vector<uint8_t> out;
                const auto f = juce::File::createTempFile(".bin");
                juce::MemoryBlock mb;
                if (proc.exportEepromDump(f) && f.loadFileAsData(mb) && mb.getSize() == nl1::I2cEeprom24C16::kSize) {
                    const auto* ptr = static_cast<const uint8_t*>(mb.getData());
                    out.assign(ptr, ptr + mb.getSize());
                }
                f.deleteFile();
                return out;
            };
            const auto eeBefore = readEeprom(seedProc);
            std::vector<uint8_t> mutatedBank(
                reinterpret_cast<const uint8_t*>(nl1presets::Alan_M_NL1_Bank_A_syx),
                reinterpret_cast<const uint8_t*>(nl1presets::Alan_M_NL1_Bank_A_syx) + nl1presets::Alan_M_NL1_Bank_A_syxSize);
            // Flip Osc 2 semitone nibble in slot 40 (last frame in the bank) to detect truncated queue drains.
            mutatedBank[39 * 139 + 6] ^= 0x01u;
            const auto fullBankFile = juce::File::createTempFile(".syx");
            fullBankFile.replaceWithData(mutatedBank.data(), mutatedBank.size());
            const bool loadedBank = seedProc.loadSysexFile(fullBankFile);
            fullBankFile.deleteFile();
            const auto eeAfter = readEeprom(seedProc);
            const bool slot40Updated = eeBefore.size() == nl1::I2cEeprom24C16::kSize
                && eeAfter.size() == nl1::I2cEeprom24C16::kSize
                && !std::equal(eeBefore.begin() + 39 * 50, eeBefore.begin() + 40 * 50, eeAfter.begin() + 39 * 50);
            check(loadedBank && slot40Updated,
                  "Full-bank loadSysexFile under turboMidi=true writes slot 40 before returning");

            // SysEx export writes one 139-byte program dump per User slot, and loading it back changes nothing
            const auto dumpFile = juce::File::createTempFile(".syx");
            juce::MemoryBlock dumpMb;
            const bool dumped = seedProc.exportCurrentSysex(dumpFile) && dumpFile.loadFileAsData(dumpMb);
            bool framesOk = dumped && dumpMb.getSize() == 40 * 139;
            for (size_t s = 0; framesOk && s < 40; ++s) {
                const auto* f = static_cast<const uint8_t*>(dumpMb.getData()) + s * 139;
                framesOk = f[0] == 0xF0 && f[1] == 0x33 && f[3] == 0x04 && f[4] == 0x01 && f[5] == s && f[138] == 0xF7;
            }
            std::printf("  SysEx export: %zu bytes\n", dumpMb.getSize());
            check(framesOk, "SysEx export writes 40 program dumps (F0 33 ch 04 01 slot ... F7)");
            const bool reloaded = framesOk && seedProc.loadSysexFile(dumpFile);
            dumpFile.deleteFile();
            const auto eeReloaded = readEeprom(seedProc);
            check(reloaded && !eeAfter.empty() && eeReloaded.size() == eeAfter.size()
                      && std::equal(eeAfter.begin(), eeAfter.begin() + 2000, eeReloaded.begin()),
                  "Loading the exported program dumps leaves User EEPROM 01-40 unchanged");

            // setStateInformation() with a blank formatted EEPROM (0..1999 == 0xFF, real v2.70 globals at 2000..2047) auto-seeds
            juce::MemoryBlock blankState;
            seedProc.getStateInformation(blankState);
            if (auto xml = juce::AudioProcessor::getXmlFromBinary(blankState.getData(), int(blankState.getSize()))) {
                if (auto* hw = xml->getChildByName("HardwareState");
                    hw != nullptr && eeBefore.size() == nl1::I2cEeprom24C16::kSize) {
                    std::array<uint8_t, nl1::I2cEeprom24C16::kSize> eeBlank{};
                    eeBlank.fill(0xFFu);
                    std::copy(eeBefore.begin() + 2000, eeBefore.end(), eeBlank.begin() + 2000);
                    hw->setAttribute("eeprom24c16", juce::Base64::toBase64(eeBlank.data(), eeBlank.size()));
                    hw->setAttribute("program", 0);
                }
                juce::MemoryBlock patchedState;
                juce::AudioProcessor::copyXmlToBinary(*xml, patchedState);
                seedProc.setStateInformation(patchedState.getData(), int(patchedState.getSize()));
                check(checkAllUserSlotsPopulated(seedProc),
                      "setStateInformation() auto-seeds blank formatted User EEPROM 01-40");
                check(playPeak(seedProc, 32) > 0.02f,
                      "User 01 plays audibly after restoring a blank formatted EEPROM state");
            }
        }

        // An Output Trim step at a block boundary ramps instead of jumping
        {
            OpenAmNl1Processor trimA, trimB;
            for (auto* p : { &trimA, &trimB }) {
                p->setPlayConfigDetails(0, 2, 48000.0, 512);
                p->prepareToPlay(48000.0, 512);
                check(p->loadRomFile(juce::File(romPath)), "Output Trim check loads real NL1 ROM");
                auto noLimiter = p->getExtendedSettings();
                noLimiter.rt.limiterMode = 0;
                p->applyExtendedSettings(noLimiter, false);
            }
            juce::AudioBuffer<float> bufA(2, 512), bufB(2, 512);
            juce::MidiBuffer midiA, midiB;
            midiA.addEvent(on(60), 0);
            midiB.addEvent(on(60), 0);
            float preStepDiff = 0.0f;
            for (int i = 0; i < 25; ++i) {
                if (i == 24) trimB.apvts().getParameter("output_trim")->setValueNotifyingHost(1.0f);
                bufA.clear();
                bufB.clear();
                trimA.processBlock(bufA, midiA);
                trimB.processBlock(bufB, midiB);
                midiA.clear();
                midiB.clear();
                if (i < 24)
                    for (int n = 0; n < 512; ++n) preStepDiff = std::max(preStepDiff, std::abs(bufA.getSample(0, n) - bufB.getSample(0, n)));
            }
            float stepRatio = 1.0f;
            int loudSamples = 0;
            for (int n = 0; n < 8; ++n) {
                const float a = bufA.getSample(0, n);
                if (std::abs(a) < 1.0e-3f) continue;
                ++loudSamples;
                stepRatio = std::max(stepRatio, std::abs(bufB.getSample(0, n) / a));
            }
            std::printf("  Output Trim 1.85 -> 3.0: pre-step diff %.2e, %d loud samples, first 8 samples change by %.3fx\n",
                        preStepDiff, loudSamples, stepRatio);
            check(preStepDiff == 0.0f && loudSamples >= 4 && stepRatio < 1.1f,
                  "Output Trim step ramps over the first samples after a block boundary");
        }

        // A note-off must still end its note after the channel filter or scale lock changes
        const auto unlocked = sp.getExtendedSettings();
        auto filtered = unlocked;
        filtered.rt.midiChannelFilter = 2;
        auto locked = unlocked;
        locked.rt.scaleLockType = 1;
        auto relocked = locked;
        relocked.rt.scaleLockRoot = 1;
        const std::pair<suite::ExtendedSettings, suite::ExtendedSettings> changes[] = { { unlocked, filtered }, { locked, relocked } };
        worst = 0.0f;
        for (const auto& [before, after] : changes) {
            sp.applyExtendedSettings(before, false);
            midi.addEvent(on(49), 0);
            for (int i = 0; i < 10; ++i) {
                b.clear();
                sp.processBlock(b, midi);
                midi.clear();
            }
            sp.applyExtendedSettings(after, false);
            midi.addEvent(off(49), 0);
            for (int i = 0; i < 60; ++i) {
                b.clear();
                sp.processBlock(b, midi);
                midi.clear();
                if (i >= 50) worst = std::max({ worst, b.getMagnitude(0, 0, 512), b.getMagnitude(1, 0, 512) });
            }
        }
        sp.applyExtendedSettings(unlocked, false);
        std::printf("  stuck notes: channel filter or scale lock changed while a note is held: tail peak %.2e\n", worst);
        check(worst < 1e-4f, "A note-off still ends its note after the channel filter or scale lock changes");

        // Smooth release tail across 10 ms windows with 6-voice AnalogUnisonEnsemble active
        {
            OpenAmNl1Processor relProc;
            relProc.setPlayConfigDetails(0, 2, 48000.0, 480);
            relProc.prepareToPlay(48000.0, 480);
            check(relProc.loadRomFile(juce::File(romPath)), "Smooth-release check loads real NL1 ROM");
            if (auto* uOn = relProc.apvts().getParameter("openam_unison_on"))
                uOn->setValueNotifyingHost(1.0f);
            if (auto* uVoices = relProc.apvts().getParameter("openam_unison_voices"))
                uVoices->setValueNotifyingHost(uVoices->convertTo0to1(6.0f));
            relProc.uiSetKnobAdc(nl1::NordLead1Board::ADC_AMP_REL, 0.50f);

            juce::AudioBuffer<float> win(2, 480);
            auto stepWin = [&](juce::MidiBuffer& m, float* outPeak) {
                win.clear();
                relProc.processBlock(win, m);
                m.clear();
                if (outPeak != nullptr)
                    *outPeak = std::max(*outPeak, win.getMagnitude(0, 480));
                const float rL = win.getRMSLevel(0, 0, 480);
                const float rR = win.getRMSLevel(1, 0, 480);
                return std::sqrt(0.5f * (rL * rL + rR * rR));
            };

            juce::MidiBuffer relMidi;
            std::vector<float> settle(20);
            std::generate(settle.begin(), settle.end(), [&] { return stepWin(relMidi, nullptr); });

            relMidi.addEvent(on(60), 0);
            std::vector<float> holdRms(50);
            std::generate(holdRms.begin(), holdRms.end(), [&] { return stepWin(relMidi, nullptr); });
            const float sustainRms = 0.25f * (holdRms[46] + holdRms[47] + holdRms[48] + holdRms[49]);

            relMidi.addEvent(off(60), 0);
            std::vector<float> relRms(250);
            int winIdx = 0;
            float tailPeak = 0.0f;
            std::generate(relRms.begin(), relRms.end(), [&] {
                float* pkPtr = (winIdx >= 230) ? &tailPeak : nullptr;
                ++winIdx;
                return stepWin(relMidi, pkPtr);
            });

            auto toDb = [sustainRms](float rms) {
                return 20.0f * std::log10(std::max(rms, 1.0e-9f) / std::max(sustainRms, 1.0e-9f));
            };
            const int deepTailWins = static_cast<int>(std::count_if(relRms.begin(), relRms.end(), [&](float rms) {
                const float db = toDb(rms);
                return db >= -80.0f && db <= -55.0f;
            }));
            const bool hasCliff = std::adjacent_find(relRms.begin(), relRms.end(), [&](float prev, float next) {
                const float prevDb = toDb(prev);
                const float dropDb = prevDb - toDb(next);
                if (prevDb > -38.0f && next < 1.0e-4f) return true;
                return prevDb > -75.0f && dropDb > 12.0f;
            }) != relRms.end();
            check(sustainRms > 0.02f && !hasCliff && deepTailWins >= 10 && tailPeak < 1.0e-4f,
                  "ROM 41 + 6v AnalogUnisonEnsemble release fades smoothly through -55..-80 dB to silence");
        }

        // Dual-board 24-voice polyphony: 2x12 detection, idle board 1 gating, 24-note chord & Mono routing
        {
            OpenAmNl1Processor dualProc;
            dualProc.setPlayConfigDetails(0, 2, 48000.0, 512);
            dualProc.prepareToPlay(48000.0, 512);
            check(dualProc.loadRomFile(juce::File(romPath)), "24-voice check loads real NL1 ROM");
            check(dualProc.getUiSnapshot().detectedVoices == 24,
                  "Default 12V expansion mode reports 24 voices across two stacked boards");

            // Default ROM 41 is Poly; shortening Amp Release also verifies panel knob mirroring to board 1
            dualProc.uiSetKnobAdc(nl1::NordLead1Board::ADC_AMP_REL, 0.05f);

            juce::AudioBuffer<float> dbuf(2, 512);
            auto runBlocks = [&](int count, juce::MidiBuffer& m) {
                float peak = 0.0f;
                for (int i = 0; i < count; ++i) {
                    dbuf.clear();
                    dualProc.processBlock(dbuf, m);
                    m.clear();
                    peak = std::max({ peak, dbuf.getMagnitude(0, 0, 512), dbuf.getMagnitude(1, 0, 512) });
                }
                return peak;
            };

            juce::MidiBuffer dm;
            runBlocks(36, dm);
            const uint64_t b1IdleBefore = dualProc.boardDspInstructionsForTesting(1);
            runBlocks(4, dm);
            const uint64_t b1IdleAfter = dualProc.boardDspInstructionsForTesting(1);
            check(b1IdleAfter == b1IdleBefore, "Idle secondary board executes zero DSP instructions");

            // Single note routes to board 0 only, keeping loudness identical to 1 board and board 1 idle
            dm.addEvent(on(60), 0);
            const float singlePk = runBlocks(12, dm);
            dm.addEvent(off(60), 0);
            runBlocks(40, dm);
            check(singlePk > 0.02f && dualProc.boardDspInstructionsForTesting(1) == b1IdleAfter,
                  "Single-voice playback stays on board 0 with board 1 idle");

            // 24-note chord wakes both boards and decays cleanly to silence + idle board 1
            const uint64_t b0BeforeChord = dualProc.boardDspInstructionsForTesting(0);
            const uint64_t b1BeforeChord = dualProc.boardDspInstructionsForTesting(1);
            for (int i = 0; i < 24; ++i)
                dm.addEvent(on(40 + i), 0);
            const float chordPk = runBlocks(20, dm);
            for (int i = 0; i < 24; ++i)
                dm.addEvent(off(40 + i), 0);
            runBlocks(80, dm);
            const float chordTailPk = runBlocks(6, dm);
            const uint64_t b0AfterChord = dualProc.boardDspInstructionsForTesting(0);
            const uint64_t b1AfterChord = dualProc.boardDspInstructionsForTesting(1);
            runBlocks(4, dm);
            const uint64_t b1ReIdle = dualProc.boardDspInstructionsForTesting(1);
            std::printf("  24-voice dual board: chord peak=%.4f tail=%.2e b0Ops=%llu b1Ops=%llu b1IdleDelta=%llu\n",
                        chordPk, chordTailPk,
                        static_cast<unsigned long long>(b0AfterChord - b0BeforeChord),
                        static_cast<unsigned long long>(b1AfterChord - b1BeforeChord),
                        static_cast<unsigned long long>(b1ReIdle - b1AfterChord));
            check(chordPk > 0.05f && chordTailPk < 1.0e-4f
                      && b0AfterChord > b0BeforeChord && b1AfterChord > b1BeforeChord
                      && b1ReIdle == b1AfterChord,
                  "24-note chord drives both boards, releases without stuck notes, and returns board 1 to idle");

            // Mono mode routes all notes to board 0 while board 1 stays asleep
            dualProc.uiTapButton(OpenAmNl1Processor::BTN_VOICE_MODE, 45);
            runBlocks(36, dm);
            const bool monoLit = (dualProc.getUiSnapshot().ledMask & (1ULL << 21)) != 0;
            const uint64_t b1BeforeMono = dualProc.boardDspInstructionsForTesting(1);
            dm.addEvent(on(48), 0);
            dm.addEvent(on(52), 0);
            dm.addEvent(on(55), 0);
            dm.addEvent(on(60), 0);
            runBlocks(12, dm);
            dm.addEvent(off(48), 0);
            dm.addEvent(off(52), 0);
            dm.addEvent(off(55), 0);
            dm.addEvent(off(60), 0);
            runBlocks(12, dm);
            check(monoLit && dualProc.boardDspInstructionsForTesting(1) == b1BeforeMono,
                  "Mono voice mode routes notes exclusively to board 0 with board 1 idle");

            dualProc.uiSetExpansion12Voice(false);
            check(dualProc.getUiSnapshot().detectedVoices == 4,
                  "4-Voice Stock mode reports 4 voices on a single board");
        }

        // A chord with the amp release at maximum, through the Post-FX delay and reverb at their maximums,
        // falls below -60 dBFS within the tail.
        {
            struct SlowTempo : juce::AudioPlayHead {
                juce::Optional<PositionInfo> getPosition() const override {
                    PositionInfo info;
                    info.setBpm(30.0); // A half note at 30 BPM clamps the delay to its 1.9 s maximum.
                    return info;
                }
            } slowTempo;
            OpenAmNl1Processor tailProc;
            tailProc.setPlayConfigDetails(0, 2, 48000.0, 4800);
            tailProc.prepareToPlay(48000.0, 4800);
            check(tailProc.loadRomFile(juce::File(romPath)), "Tail check loads real NL1 ROM");
            tailProc.setPlayHead(&slowTempo);
            tailProc.uiSetExpansion12Voice(false);
            tailProc.uiSetKnobAdc(nl1::NordLead1Board::ADC_AMP_ATK, 0.0f);
            tailProc.uiSetKnobAdc(nl1::NordLead1Board::ADC_AMP_SUS, 1.0f);
            tailProc.uiSetKnobAdc(nl1::NordLead1Board::ADC_AMP_REL, 1.0f);
            auto maxRing = tailProc.getExtendedSettings();
            auto& fx = maxRing.rt.postFx;
            fx.enabled = fx.delayOn = fx.delaySync = fx.reverbOn = true;
            fx.delayDiv = 5;
            fx.delayFeedback = 0.88f;
            fx.delayDamp = fx.reverbDamp = 0.0f;
            fx.delayMix = fx.reverbMix = 1.0f;
            fx.reverbSize = 0.95f;
            tailProc.applyExtendedSettings(maxRing, false);
            juce::AudioBuffer<float> tb(2, 4800);
            juce::MidiBuffer tm;
            auto blockPeak = [&] {
                tb.clear();
                tailProc.processBlock(tb, tm);
                tm.clear();
                return std::max(tb.getMagnitude(0, 0, 4800), tb.getMagnitude(1, 0, 4800));
            };
            const int chord[] = { 36, 43, 48, 52 };
            for (int n : chord) tm.addEvent(juce::MidiMessage::noteOn(1, n, uint8_t(127)), 0);
            float notePeak = 0.0f;
            for (int i = 0; i < 20; ++i) notePeak = std::max(notePeak, blockPeak());
            for (int n : chord) tm.addEvent(off(n), 0);
            const double tail = tailProc.getTailLengthSeconds();
            int lastLoud = -1;
            for (int i = 0; i < int((tail + 10.0) * 10.0); ++i)
                if (blockPeak() >= 1.0e-3f) lastLoud = i;
            const double ring = (lastLoud + 1) * 0.1;
            std::printf("  tail: chord peak %.1f dBFS, output falls below -60 dBFS %.1f s after note-off; tail %.0f s\n",
                        20.0f * std::log10(std::max(notePeak, 1.0e-9f)), ring, tail);
            check(ring < tail, "The longest amp release through the Post-FX rack at maximum ends within the tail");
        }
    }

    // Extended Settings shows only controls that work in NL1
    ed->setSettingsOverlayVisible(true);
    juce::StringArray dialogTexts;
    collectTexts(*ed, dialogTexts);
    check(dialogTexts.contains("Velocity Curve:") && dialogTexts.contains("Scale Lock:"), "Extended Settings lists controls NL1 reads");
    for (const char* dead : { "Load Scala (.scl)...", "Load Keyboard Map (.kbm)...", "Load AnaMark (.tun)...", "Reset to 12-TET" })
        check(!dialogTexts.contains(dead), (juce::String("Extended Settings hides a button with no callback: ") + dead).toRawUTF8());
    for (const char* unread : { "Realtime Quality:", "Offline Render Quality:", "HW Safety Buffer:", "CPU Multicore Processing",
                                "OpenGL UI Acceleration (restart editor)", "Aftertouch Curve:", "Pitch Bend Override:",
                                "Invert Sustain Pedal Polarity (CC 64)", "Enable MPE (Per-Note Bend / Slide CC74 / Pressure)",
                                "Assignable Macros (1-8):", "Master A4 (Hz):", "Fine Tune (cents):", "Polyphony Limit (0=Def):",
                                "Vintage Drift:", "Stereo Voice Spread:", "Voice Steal Priority:", "Mono Note Priority:",
                                "Authentic Hardware DAC Character", "Show On-Screen Keyboard" })
        check(!dialogTexts.contains(unread), (juce::String("Extended Settings hides a control NL1 never reads: ") + unread).toRawUTF8());
    check(!dialogTexts.joinIntoString("\n").contains("MTS-ESP"), "Extended Settings hides the MTS-ESP status NL1 never uses");
    ed->setSettingsOverlayVisible(false);

    // Direct value entry parses formatted text (dB, %, choices) rather than raw normalized/linear numbers
    {
        check(proc.midiCc().applyDirectValueText("output_trim", "0"), "Direct value entry accepts '0' on output_trim");
        const float trimLin = proc.apvts().getRawParameterValue("output_trim")->load();
        check(std::fabs(trimLin - 1.0f) < 0.02f, "Typing '0' on dB output_trim sets +0.0 dB (1.0 linear), not 0.5 (-6 dB)");
        check(proc.midiCc().applyDirectValueText("filt_freq", "50"), "Direct value entry accepts '50' on filt_freq");
        check(std::fabs(proc.apvts().getRawParameterValue("filt_freq")->load() - 0.50f) < 0.01f,
              "Typing '50' on percentage knob sets 50% (0.50)");
        check(proc.midiCc().applyDirectValueText("openam_unison_model", "Analog Full"),
              "Direct value entry accepts choice text on openam_unison_model");
        check(juce::roundToInt(proc.apvts().getRawParameterValue("openam_unison_model")->load()) == 2,
              "Choice text 'Analog Full' selects index 2");
        proc.midiCc().resetParamToDefault("output_trim");
        proc.midiCc().resetParamToDefault("filt_freq");
        proc.midiCc().resetParamToDefault("openam_unison_model");
    }

    // 1:1 knob drag gesture pairing + right/Alt double-click guard + utility button hover info
    {
        struct DragGestureProbe final : juce::AudioProcessorParameter::Listener {
            int begins = 0;
            int ends = 0;
            void parameterValueChanged(int, float) override {}
            void parameterGestureChanged(int, bool starting) override {
                if (starting) ++begins;
                else ++ends;
            }
        } probe;
        auto* semiP = proc.apvts().getParameter("osc2_semi");
        check(semiP != nullptr, "osc2_semi parameter exists");
        if (semiP != nullptr) {
            semiP->addListener(&probe);
            const juce::Point<float> semiPt(334.0f, 65.0f);
            panel.mouseDown(makeSyntheticMouse(&panel, semiPt));
            panel.mouseDrag(makeSyntheticMouse(&panel, { semiPt.x, semiPt.y - 12.0f }));
            panel.mouseDrag(makeSyntheticMouse(&panel, { semiPt.x, semiPt.y - 24.0f }));
            panel.mouseDrag(makeSyntheticMouse(&panel, { semiPt.x, semiPt.y - 36.0f }));
            panel.mouseUp(makeSyntheticMouse(&panel, { semiPt.x, semiPt.y - 36.0f }));
            semiP->removeListener(&probe);
            check(probe.begins == 1 && probe.ends == 1, "Multi-step knob drag emits exact 1:1 begin/endChangeGesture pair");

            const float afterDrag = semiP->getValue();
            panel.mouseDoubleClick(makeSyntheticMouse(&panel, semiPt, juce::ModifierKeys::rightButtonModifier));
            panel.mouseDoubleClick(makeSyntheticMouse(&panel, semiPt, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier));
            check(std::fabs(semiP->getValue() - afterDrag) < 1e-4f, "Right/Alt double-click never resets knob");
            semiP->setValueNotifyingHost(0.5f);
        }

        juce::String utilHoverName;
        const auto savedHover = panel.onHoverInfo;
        panel.onHoverInfo = [&](const juce::String& name, const juce::String&, int, bool, bool, const juce::String&) { utilHoverName = name; };
        panel.mouseMove(makeSyntheticMouse(&panel, panel.utilButtonBounds("load_rom").getCentre()));
        panel.onHoverInfo = savedHover;
        check(utilHoverName.isNotEmpty(), "Utility strip buttons populate HoverInfoBar");

        const auto& edChildren = ed->getChildren();
        const auto hoverIt = std::find_if(edChildren.begin(), edChildren.end(), [](juce::Component* c) {
            return dynamic_cast<suite::HoverInfoBar*>(c) != nullptr;
        });
        suite::HoverInfoBar* hoverBar = nullptr;
        if (hoverIt != edChildren.end())
            hoverBar = dynamic_cast<suite::HoverInfoBar*>(*hoverIt);
        const juce::String expectedVer = "v" JucePlugin_VersionString;
        check(hoverBar != nullptr && hoverBar->versionText() == expectedVer,
              "HoverInfoBar defaults to v<JucePlugin_VersionString>");
        if (hoverBar != nullptr) {
            const int barW = hoverBar->getWidth();
            const int barH = hoverBar->getHeight();
            juce::Image withVer(juce::Image::ARGB, barW, barH, true);
            { juce::Graphics g(withVer); hoverBar->paintEntireComponent(g, false); }
            hoverBar->setVersionText({});
            juce::Image withoutVer(juce::Image::ARGB, barW, barH, true);
            { juce::Graphics g(withoutVer); hoverBar->paintEntireComponent(g, false); }
            hoverBar->setVersionText(expectedVer);

            const juce::Image::BitmapData bmWith(withVer, juce::Image::BitmapData::readOnly);
            const juce::Image::BitmapData bmWithout(withoutVer, juce::Image::BitmapData::readOnly);
            const int midY = barH / 2;
            const int verX = std::max(0, barW - 8 - 18 - 60);
            const int verSpan = std::max(0, barW - 8 - 18 - verX) * bmWith.pixelStride;
            const int gripX = std::max(0, barW - 18);
            const int gripSpan = (barW - gripX) * bmWith.pixelStride;
            const bool drewVersion = verSpan > 0
                && std::memcmp(bmWith.getPixelPointer(verX, midY), bmWithout.getPixelPointer(verX, midY), size_t(verSpan)) != 0;
            const bool gripClear = gripSpan > 0
                && std::memcmp(bmWith.getPixelPointer(gripX, midY), bmWithout.getPixelPointer(gripX, midY), size_t(gripSpan)) == 0;
            check(drewVersion && gripClear, "HoverInfoBar paints version text clear of the 18 px resize grip");
        }
    }

    // WavDragButton ignores right-click / Alt-click drag
    {
        int wavRenders = 0;
        suite::WavDragButton wavBtn;
        wavBtn.setSize(40, 22);
        wavBtn.renderWavFile = [&]() { ++wavRenders; return juce::File{}; };
        const auto t = juce::Time::getCurrentTime();
        const auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::Point<float> p0(10.0f, 10.0f), p1(24.0f, 10.0f);
        const auto rMods = juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier);
        wavBtn.mouseDown(juce::MouseEvent(src, p0, rMods, 1.0f, 0, 0, 0, 0, &wavBtn, &wavBtn, t, p0, t, 1, false));
        wavBtn.mouseDrag(juce::MouseEvent(src, p1, rMods, 1.0f, 0, 0, 0, 0, &wavBtn, &wavBtn, t, p0, t, 1, true));
        wavBtn.mouseUp(juce::MouseEvent(src, p1, rMods, 1.0f, 0, 0, 0, 0, &wavBtn, &wavBtn, t, p0, t, 1, true));
        check(wavRenders == 0, "WavDragButton ignores right-click drag");
    }

    std::printf("OpenAMNL1Shot --verify-ui: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
#if JUCE_LINUX
    juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase* { return nullptr; };
#endif
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String outPath = "docs/screenshots/preview.png";
    bool forceNoRom = false;
    bool mode4v = false;
    bool blackKeyChord = false;
    bool verifyUi = false;
    bool latchShift = false;
    bool latchMorph = false;
    bool settingsHw = false;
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
        if (std::strcmp(argv[i], "--latch-shift") == 0) {
            latchShift = true;
            continue;
        }
        if (std::strcmp(argv[i], "--latch-morph") == 0) {
            latchMorph = true;
            continue;
        }
        if (std::strcmp(argv[i], "--settings-hw") == 0) {
            settingsHw = true;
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
    const int targetH = ed->totalHeightForScale(scale);
    ed->setSize(targetW, targetH);
    if (useDemo || (forceNoRom && mode4v)) {
        ed->panel().setPreviewSnapshot(snap);
    }
    if (!useDemo && !(forceNoRom && mode4v)) {
        ed->panel().refreshSnapshot();
    }
    if (latchShift) {
        const auto r = ed->panel().hwButtonBounds(OpenAmNl1Processor::BTN_SHIFT);
        ed->panel().mouseDown(makeSyntheticMouse(&ed->panel(), r.getCentre()));
        ed->panel().mouseUp(makeSyntheticMouse(&ed->panel(), r.getCentre()));
    }
    if (latchMorph) {
        const auto r = ed->panel().hwButtonBounds(OpenAmNl1Processor::BTN_SPECIAL);
        ed->panel().mouseDown(makeSyntheticMouse(&ed->panel(), r.getCentre()));
        ed->panel().mouseUp(makeSyntheticMouse(&ed->panel(), r.getCentre()));
    }
    if (settingsHw) {
        ed->setSettingsOverlayVisible(true);
        std::function<void(juce::Component&)> selectHwTab = [&](juce::Component& c) {
            if (auto* tabs = dynamic_cast<juce::TabbedComponent*>(&c))
                for (int ti = 0; ti < tabs->getNumTabs(); ++ti)
                    if (tabs->getTabNames()[ti].containsIgnoreCase("Interface"))
                        tabs->setCurrentTabIndex(ti, false);
            for (auto* ch : c.getChildren())
                selectHwTab(*ch);
        };
        selectHwTab(*ed);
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
