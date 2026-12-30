#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

OpenAmNl1Look::OpenAmNl1Look() {
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF17191E));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFF5F6F8));
    setColour(juce::PopupMenu::headerTextColourId, juce::Colour(0xFFFF8E94));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFFC41E26));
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
    setTitle("OpenAM-NL1 Hardware Synthesizer");
    setDescription("Hardware-level Lead 1 synthesizer emulator with MC68331 CPU and Motorola DSP56002 voices");

    const auto initExt = proc_.getExtendedSettings();
    hoverBarEnabled_ = initExt.hoverBarEnabled;
    qwertyEnabled_ = initExt.qwertyCaptureEnabled;
    uiTheme_ = initExt.theme;
    setWantsKeyboardFocus(qwertyEnabled_);
    panel_.setQwertyEnabled(qwertyEnabled_);
    panel_.setScrollWheelEnabled(initExt.scrollWheelEnabled);
    if (initExt.tooltipsEnabled)
        tooltipWindow_ = std::make_unique<juce::TooltipWindow>(this, 450);

    addAndMakeVisible(panel_);
    panel_.onHoverInfo = [this](const juce::String& name, const juce::String& val,
                                int cc, bool locked, bool learning, const juce::String& desc) {
        if (proc_.midiCc().isLearning())
            return;
        if (name.isEmpty() && desc.isEmpty()) {
            hoverInfoBar_.clearInfo();
            return;
        }
        hoverInfoBar_.setInfo(name, val, cc, locked, learning, desc);
    };

    suite::SuiteToolbar::Callbacks tbCb;
    tbCb.onOpenBrowser = [this]() { openPatchBrowserOverlay(); };
    tbCb.onPrevPatch = [this]() { proc_.stepPatch(-1); };
    tbCb.onNextPatch = [this]() { proc_.stepPatch(1); };
    tbCb.onUndo = [this]() { proc_.performUndo(); panel_.refreshSnapshot(); };
    tbCb.onRedo = [this]() { proc_.performRedo(); panel_.refreshSnapshot(); };
    tbCb.onSelectAb = [this](int slot) { proc_.selectAbSlot(slot); panel_.refreshSnapshot(); };
    tbCb.onCopyAb = [this]() { proc_.copyActiveAbSlot(); };
    tbCb.onPanic = [this]() { proc_.sendPanic(); panel_.refreshSnapshot(); };
    tbCb.onMasterVolumeChanged = [this](float db) {
        auto s = proc_.getExtendedSettings();
        s.rt.masterVolumeDb = db;
        proc_.applyExtendedSettings(s);
    };
    tbCb.onLimiterModeChanged = [this](int mode) {
        auto s = proc_.getExtendedSettings();
        s.rt.limiterMode = mode;
        proc_.applyExtendedSettings(s);
    };
    tbCb.onMasterLockToggled = [this](bool locked) {
        auto s = proc_.getExtendedSettings();
        s.rt.lockMasterSection = locked;
        proc_.applyExtendedSettings(s);
    };
    tbCb.onTogglePostFx = [this]() {
        auto s = proc_.getExtendedSettings();
        s.rt.postFx.enabled = !s.rt.postFx.enabled;
        proc_.applyExtendedSettings(s);
        if (suiteToolbar_ != nullptr)
            suiteToolbar_->setPostFxActive(s.rt.postFx.enabled);
    };
    tbCb.onZoomSelected = [this](float sc) { applyScalePreset(sc); };
    tbCb.onOpenSettings = [this]() { openExtendedSettingsOverlay(); };
    tbCb.onRenderWav = [this]() { return proc_.renderPreviewWav(); };

    suiteToolbar_ = std::make_unique<suite::SuiteToolbar>(std::move(tbCb), false, true, false);
    addAndMakeVisible(*suiteToolbar_);
    addAndMakeVisible(hoverInfoBar_);
    hoverInfoBar_.setVisible(hoverBarEnabled_);

    const auto th = suite::ToolbarTheme::forTheme(uiTheme_, juce::Colour(0xFFC41E26));
    suiteToolbar_->setTheme(th);
    hoverInfoBar_.setTheme(th);
    suiteToolbar_->setMasterState(initExt.rt.masterVolumeDb, initExt.rt.limiterMode, initExt.rt.lockMasterSection);
    suiteToolbar_->setPostFxActive(initExt.rt.postFx.enabled);
    suiteToolbar_->setPatchDisplay(proc_.currentPatchName(), proc_.isPatchDirty());

    const int initW = nl1ui::NordLead1Panel::kLogicalW;
    const int initH = totalHeightForScale(1.0f);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(double(initW) / double(std::max(1, initH)));
    setResizeLimits(int(initW * 0.50), totalHeightForScale(0.50f),
                    int(initW * 2.00), totalHeightForScale(2.00f));
    setSize(initW, initH);

    panel_.onScaleRequest = [this](float scale) { applyScalePreset(scale); };
    timerCallback();
    startTimerHz(20);
}

OpenAmNl1Editor::~OpenAmNl1Editor() {
    stopBrowserAudition();
    panel_.releaseAllHeldInputs();
    stopTimer();
    setLookAndFeel(nullptr);
}

void OpenAmNl1Editor::stopBrowserAudition() {
    ++auditionGen_;
    if (auditionActive_) {
        auditionActive_ = false;
        proc_.uiSendMidiNote(60, false, 0);
    }
}

void OpenAmNl1Editor::updateOverlayQwertyBlock() {
    const bool overlayOpen = (patchBrowser_ != nullptr && patchBrowser_->isVisible())
        || (settingsDialog_ != nullptr && settingsDialog_->isVisible());
    panel_.setOverlayBlockingQwerty(overlayOpen);
}

int OpenAmNl1Editor::totalHeightForScale(float scale) const noexcept {
    const int topH = suite::SuiteToolbar::kBarHeight;
    const int botH = hoverBarEnabled_ ? suite::HoverInfoBar::kBarHeight : 0;
    return topH + botH + int(std::lround(float(nl1ui::NordLead1Panel::kLogicalH) * scale));
}

void OpenAmNl1Editor::applyScalePreset(float scaleOrFit) {
    float sc = scaleOrFit;
    if (sc <= 0.0f) {
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        const float maxW = float(area.getWidth() - 60) / float(nl1ui::NordLead1Panel::kLogicalW);
        const float maxH = float(area.getHeight() - 120) / float(nl1ui::NordLead1Panel::kLogicalH);
        sc = std::clamp(std::min(maxW, maxH), 0.50f, 1.50f);
    } else {
        sc = std::clamp(sc, 0.50f, 2.00f);
    }
    const int w = int(std::lround(float(nl1ui::NordLead1Panel::kLogicalW) * sc));
    const int h = totalHeightForScale(sc);
    getConstrainer()->setFixedAspectRatio(double(w) / double(std::max(1, h)));
    setSize(w, h);
}

void OpenAmNl1Editor::applyUiPreferences(const suite::ExtendedSettings& s) {
    const bool hoverChanged = (hoverBarEnabled_ != s.hoverBarEnabled);
    hoverBarEnabled_ = s.hoverBarEnabled;
    qwertyEnabled_ = s.qwertyCaptureEnabled;
    uiTheme_ = s.theme;

    setWantsKeyboardFocus(qwertyEnabled_);
    panel_.setQwertyEnabled(qwertyEnabled_);
    panel_.setScrollWheelEnabled(s.scrollWheelEnabled);
    if (s.tooltipsEnabled && tooltipWindow_ == nullptr)
        tooltipWindow_ = std::make_unique<juce::TooltipWindow>(this, 450);
    if (!s.tooltipsEnabled)
        tooltipWindow_.reset();

    const auto th = suite::ToolbarTheme::forTheme(uiTheme_, juce::Colour(0xFFC41E26));
    if (suiteToolbar_ != nullptr) {
        suiteToolbar_->setTheme(th);
        suiteToolbar_->setMasterState(s.rt.masterVolumeDb, s.rt.limiterMode, s.rt.lockMasterSection);
        suiteToolbar_->setPostFxActive(s.rt.postFx.enabled);
    }
    hoverInfoBar_.setTheme(th);
    hoverInfoBar_.setVisible(hoverBarEnabled_);
    if (patchBrowser_ != nullptr)
        patchBrowser_->setTheme(th);
    if (settingsDialog_ != nullptr)
        settingsDialog_->setTheme(th);

    if (hoverChanged) {
        const float curScale = float(getWidth()) / float(nl1ui::NordLead1Panel::kLogicalW);
        applyScalePreset(curScale);
    }
    repaint();
}

void OpenAmNl1Editor::timerCallback() {
    if (suiteToolbar_ == nullptr) return;
    const auto snap = proc_.getUiSnapshot();
    suiteToolbar_->setPatchDisplay(proc_.currentPatchName(), proc_.isPatchDirty());
    suiteToolbar_->setUndoState(proc_.canUndo(), proc_.canRedo());
    suiteToolbar_->setAbState(proc_.abActiveSlot());
    suiteToolbar_->updateTelemetry(snap.peakL, snap.peakR, snap.limiterGrDb, snap.clipped,
                                   snap.detectedVoices, snap.cpuLoadPct);
    if (hoverBarEnabled_ && proc_.midiCc().isLearning()) {
        hoverInfoBar_.setInfo(proc_.midiCc().learningDisplayName(), "", -1, false, true,
                              "Listening for incoming MIDI CC (Esc or click banner to cancel)");
        wasLearningHover_ = true;
    }
    if (hoverBarEnabled_ && !proc_.midiCc().isLearning() && wasLearningHover_) {
        hoverInfoBar_.clearInfo();
        wasLearningHover_ = false;
    }
}

void OpenAmNl1Editor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xFF141213));
}

void OpenAmNl1Editor::resized() {
    const int topH = suite::SuiteToolbar::kBarHeight;
    const int botH = hoverBarEnabled_ ? suite::HoverInfoBar::kBarHeight : 0;
    const int panelAreaH = std::max(1, getHeight() - topH - botH);

    if (suiteToolbar_ != nullptr)
        suiteToolbar_->setBounds(0, 0, getWidth(), topH);
    hoverInfoBar_.setBounds(0, getHeight() - botH, getWidth(), botH);
    hoverInfoBar_.setVisible(hoverBarEnabled_);

    const float sx = float(getWidth()) / float(nl1ui::NordLead1Panel::kLogicalW);
    const float sy = float(panelAreaH) / float(nl1ui::NordLead1Panel::kLogicalH);
    const float s = std::min(sx, sy);
    panel_.setBounds(0, 0, nl1ui::NordLead1Panel::kLogicalW, nl1ui::NordLead1Panel::kLogicalH);
    panel_.setTransform(juce::AffineTransform::scale(s).translated(0.0f, float(topH)));
    panel_.setDisplayedScale(s);
    if (suiteToolbar_ != nullptr)
        suiteToolbar_->setZoomPercent(int(std::lround(s * 100.0f)));

    const auto overlay = juce::Rectangle<int>(0, topH, getWidth(), panelAreaH).reduced(14, 10);
    // Keep the fixed-height browser and settings rows accessible at reduced zoom.
    const float overlayScale = std::min(1.0f, float(std::max(1, overlay.getHeight())) / 470.0f);
    juce::Component* dialogs[] = { patchBrowser_.get(), settingsDialog_.get() };
    for (auto* dialog : dialogs) {
        if (dialog == nullptr) continue;
        dialog->setBounds(0, 0, juce::roundToInt(float(overlay.getWidth()) / overlayScale),
                          juce::roundToInt(float(overlay.getHeight()) / overlayScale));
        dialog->setTransform(juce::AffineTransform::scale(overlayScale).translated(float(overlay.getX()), float(overlay.getY())));
    }
}

bool OpenAmNl1Editor::keyPressed(const juce::KeyPress& key) {
    if (key.isKeyCode(juce::KeyPress::escapeKey)) {
        if (proc_.midiCc().isLearning()) {
            proc_.midiCc().cancelLearn();
            return true;
        }
        if (patchBrowser_ != nullptr && patchBrowser_->isVisible()) {
            stopBrowserAudition();
            patchBrowser_->setVisible(false);
            updateOverlayQwertyBlock();
            return true;
        }
        if (settingsDialog_ != nullptr && settingsDialog_->isVisible()) {
            settingsDialog_->setVisible(false);
            updateOverlayQwertyBlock();
            return true;
        }
        stopBrowserAudition();
        panel_.releaseAllHeldInputs();
        proc_.sendPanic();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z')) {
        if ((patchBrowser_ != nullptr && patchBrowser_->isVisible())
            || (settingsDialog_ != nullptr && settingsDialog_->isVisible())
            || dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr
            || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
            return false;
        if (key.getModifiers().isShiftDown())
            proc_.performRedo();
        else
            proc_.performUndo();
        panel_.refreshSnapshot();
        return true;
    }
    return false;
}

bool OpenAmNl1Editor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".bin" || ext == ".rom" || ext == ".zip" || ext == ".syx" || ext == ".mid" || ext == ".fxp")
            return true;
    }
    return false;
}

void OpenAmNl1Editor::filesDropped(const juce::StringArray& files, int, int) {
    for (const auto& f : files) {
        juce::File file(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".syx") {
            proc_.loadSysexFile(file);
        } else if (ext == ".fxp") {
            juce::String name;
            juce::MemoryBlock chunk;
            if (suite::PatchBankManager::readFxpChunk(file, name, chunk))
                proc_.setStateInformation(chunk.getData(), int(chunk.getSize()));
        } else if (ext == ".bin" || ext == ".rom" || ext == ".zip") {
            proc_.loadRomFile(file);
        }
    }
    panel_.refreshSnapshot();
}

void OpenAmNl1Editor::openPatchBrowserOverlay() {
    if (settingsDialog_ != nullptr)
        settingsDialog_->setVisible(false);

    if (patchBrowser_ == nullptr) {
        proc_.syncPatchBankManager();
        suite::PatchBrowserComponent::Callbacks cb;
        cb.onLoadPatch = [this](const suite::PatchRecord& rec) {
            if (proc_.loadPatch(rec) && patchBrowser_ != nullptr)
                patchBrowser_->setCurrentPatchUri(rec.uri, false);
        };
        cb.onAutoAudition = [this]() {
            const uint64_t gen = ++auditionGen_;
            if (auditionActive_)
                proc_.uiSendMidiNote(60, false, 0);
            proc_.uiSendMidiNote(60, true, 105);
            auditionActive_ = true;
            juce::Timer::callAfterDelay(260, [safe = juce::Component::SafePointer<OpenAmNl1Editor>(this), gen]() {
                if (safe == nullptr || safe->auditionGen_ != gen)
                    return;
                safe->auditionActive_ = false;
                safe->proc_.uiSendMidiNote(60, false, 0);
            });
        };
        cb.onStopAudition = [this]() { stopBrowserAudition(); };
        cb.onClose = [this]() { stopBrowserAudition(); updateOverlayQwertyBlock(); resized(); };
        cb.onRevertPatch = [this]() { proc_.revertCurrentPatch(); };
        cb.onMutatePatch = [this](float amt) { proc_.mutateCurrentPatch(amt); };
        cb.onCopyPatch = [this]() { proc_.copyPatchToClipboard(); };
        cb.onPastePatch = [this]() { proc_.pastePatchFromClipboard(); };
        cb.onImportFiles = [this]() {
            fileChooser_ = std::make_unique<juce::FileChooser>("Import NL1 SysEx / PCMCIA Bank (.syx)",
                juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.syx");
            juce::Component::SafePointer<OpenAmNl1Editor> safe(this);
            fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe](const juce::FileChooser& fc) {
                    if (safe == nullptr) return;
                    const auto f = fc.getResult();
                    if (f.existsAsFile())
                        safe->proc_.loadSysexFile(f);
                });
        };
        cb.onExportSyx = [this]() {
            fileChooser_ = std::make_unique<juce::FileChooser>("Export NL1 Program Dumps (.syx)",
                juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("OpenAM-NL1_Bank.syx"), "*.syx");
            juce::Component::SafePointer<OpenAmNl1Editor> safe(this);
            fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [safe](const juce::FileChooser& fc) {
                    if (safe == nullptr) return;
                    const auto f = fc.getResult();
                    if (f != juce::File())
                        safe->proc_.exportCurrentSysex(f);
                });
        };
        cb.onLoadCartridge = [this](const juce::String&) {
            fileChooser_ = std::make_unique<juce::FileChooser>("Load Virtual PCMCIA Card (.syx)",
                juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.syx");
            juce::Component::SafePointer<OpenAmNl1Editor> safe(this);
            fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe](const juce::FileChooser& fc) {
                    if (safe == nullptr) return;
                    const auto f = fc.getResult();
                    if (f.existsAsFile() && safe->proc_.importPcmciaCard(f) && safe->patchBrowser_ != nullptr)
                        safe->patchBrowser_->reload();
                });
        };
        cb.onRescan = [this]() { proc_.syncPatchBankManager(); };

        patchBrowser_ = std::make_unique<suite::PatchBrowserComponent>(proc_.patchBankManager(), std::move(cb));
        patchBrowser_->setTheme(suite::ToolbarTheme::forTheme(uiTheme_, juce::Colour(0xFFC41E26)));
        addChildComponent(*patchBrowser_);
    }

    const bool nextVis = !patchBrowser_->isVisible();
    if (!nextVis)
        stopBrowserAudition();
    if (nextVis) {
        proc_.syncPatchBankManager();
        patchBrowser_->reload();
        patchBrowser_->setCurrentPatchUri(proc_.currentPatchUri(), proc_.isPatchDirty());
    }
    patchBrowser_->setVisible(nextVis);
    updateOverlayQwertyBlock();
    resized();
    if (nextVis)
        patchBrowser_->toFront(true);
}

void OpenAmNl1Editor::openExtendedSettingsOverlay() {
    stopBrowserAudition();
    if (patchBrowser_ != nullptr)
        patchBrowser_->setVisible(false);
    if (settingsDialog_ != nullptr && settingsDialog_->isVisible()) {
        settingsDialog_->setVisible(false);
        updateOverlayQwertyBlock();
        return;
    }

    const auto snap = proc_.getUiSnapshot();
    suite::HardwareRomInfo hwInfo;
    hwInfo.isHardwareEmulator = true;
    hwInfo.expectedFiles = "Lead 1 v2.70 512 KB EPROM (.bin / .rom / .zip)";
    hwInfo.loadedPath = proc_.getRomPath();
    hwInfo.firmwareRevision = snap.romLoaded ? snap.romLabel : "No ROM loaded";
    hwInfo.crc32Hex = snap.romCrc32.isEmpty() ? "(n/a)" : snap.romCrc32;
    hwInfo.sha256 = snap.romSha256.isEmpty() ? "(n/a)" : snap.romSha256;
    hwInfo.dspTelemetry = juce::String(snap.detectedVoices) + " voices | DSP ops: " + juce::String(snap.dspInstructions);
    hwInfo.onBrowseRom = [this]() {
        fileChooser_ = std::make_unique<juce::FileChooser>("Select Lead 1 EPROM",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.bin;*.rom;*.zip");
        juce::Component::SafePointer<OpenAmNl1Editor> safe(this);
        fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& fc) {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile()) safe->proc_.loadRomFile(f);
            });
    };
    hwInfo.onBackupNvram = [this]() {
        fileChooser_ = std::make_unique<juce::FileChooser>("Backup 24C16 EEPROM (.bin)",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("nl1_eeprom_backup.bin"), "*.bin");
        juce::Component::SafePointer<OpenAmNl1Editor> safe(this);
        fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& fc) {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (f != juce::File()) safe->proc_.exportEepromDump(f);
            });
    };
    hwInfo.onRestoreNvram = [this]() {
        fileChooser_ = std::make_unique<juce::FileChooser>("Restore NL1 SysEx / Bank",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.syx");
        juce::Component::SafePointer<OpenAmNl1Editor> safe(this);
        fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& fc) {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile()) safe->proc_.loadSysexFile(f);
            });
    };

    suite::ExtendedSettingsDialog::Callbacks cb;
    cb.onSettingsChanged = [this](const suite::ExtendedSettings& s) {
        proc_.applyExtendedSettings(s);
        applyUiPreferences(s);
    };
    cb.onSaveDefaults = [this]() { proc_.saveDefaultPreferences(); };
    cb.onSaveCcProfile = [this](const juce::File& f) { proc_.midiCc().saveProfile(f); };
    cb.onLoadCcProfile = [this](const juce::File& f) { proc_.midiCc().loadProfile(f); };
    cb.onClose = [this]() { updateOverlayQwertyBlock(); resized(); };
    suite::ExtendedSettingsCapabilities caps;
    caps.showQuality = false;
    caps.showSafetyBuffer = false;
    caps.showMulticore = false;
    caps.showOpenGl = false;
    caps.showAftertouchCurve = false;
    caps.showPitchBendOverride = false;
    caps.showSustainInvert = false;
    caps.showMpe = false;
    caps.showMacros = false;
    caps.showTuningControls = false;
    caps.showVoiceControls = false;
    caps.showVintageDrift = false;
    caps.showVoiceSpread = false;
    caps.showAuthenticDac = false;
    caps.showKeyboardToggle = false;

    settingsDialog_ = std::make_unique<suite::ExtendedSettingsDialog>(
        proc_.getExtendedSettings(), &proc_.midiCc(), &proc_.mtsClient(), hwInfo, std::move(cb), "OpenAM-NL1", caps);
    settingsDialog_->setTheme(suite::ToolbarTheme::forTheme(uiTheme_, juce::Colour(0xFFC41E26)));
    addAndMakeVisible(*settingsDialog_);
    updateOverlayQwertyBlock();
    resized();
    settingsDialog_->toFront(true);
}

void OpenAmNl1Editor::setBrowserOverlayVisible(bool visible) {
    if (visible) {
        if (patchBrowser_ == nullptr || !patchBrowser_->isVisible())
            openPatchBrowserOverlay();
        return;
    }
    stopBrowserAudition();
    if (patchBrowser_ != nullptr)
        patchBrowser_->setVisible(false);
    updateOverlayQwertyBlock();
}

void OpenAmNl1Editor::setSettingsOverlayVisible(bool visible) {
    if (visible) {
        if (settingsDialog_ == nullptr || !settingsDialog_->isVisible())
            openExtendedSettingsOverlay();
        return;
    }
    if (settingsDialog_ != nullptr)
        settingsDialog_->setVisible(false);
    updateOverlayQwertyBlock();
}
