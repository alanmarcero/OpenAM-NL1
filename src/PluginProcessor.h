#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "NordLead1Board.h"
#include "suite/AbSlots.h"
#include "suite/AnalogUnisonEnsemble.h"
#include "suite/ExtendedSettings.h"
#include "suite/LastSessionState.h"
#include "suite/LockFreeQueue.h"
#include "suite/MidiCcMapping.h"
#include "suite/MidiOutFramer.h"
#include "suite/ParameterUndo.h"
#include "suite/PatchBankManager.h"
#include "suite/PostFxRack.h"
#include "suite/SafetyLimiter.h"
#include "suite/StandaloneAudioBridge.h"
#include "suite/WavDragButton.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class OpenAmNl1Processor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener,
                           private juce::Timer {
public:
    static constexpr int kScopeSize = 256;

    // Exact Lead 1 Hardware Button Bit Indices (verified from v2.70 EPROM)
    enum HardwareButton : int {
        BTN_SLOT_A         = 0,
        BTN_SLOT_B         = 1,
        BTN_SLOT_C         = 2,
        BTN_SLOT_D         = 3,
        BTN_VOICE_MODE     = 4,  // Poly / Legato / Mono (CC 15)
        BTN_UNISON         = 5,  // Unison (CC 16)
        BTN_PORTA_AUTO     = 6,  // Portamento Auto (CC 65)
        BTN_SHIFT          = 7,  // Shift modifier & Mod Wheel Dest tap (v2.70 0x1087DA / 0x10A88C)
        BTN_MOD_WHEEL_DEST = 7,  // Shared physical switch with Shift (CC 18)
        BTN_PROG_UP        = 8,  // Program +1
        BTN_PROG_DOWN      = 9,  // Program -1
        BTN_STORE          = 10, // Store
        BTN_MOD_ENV_DEST   = 11, // Mod Env Dest (CC 28)
        BTN_LFO1_WAVE      = 12, // LFO 1 Waveform (CC 20)
        BTN_LFO1_DEST      = 13, // LFO 1 Dest (CC 21)
        BTN_LFO2_ARP_MODE  = 14, // LFO 2 / Arp Mode (CC 24)
        BTN_OSC1_WAVE      = 15, // Osc 1 Waveform (CC 30)
        BTN_MORPH_SET      = 16, // Velocity / Morph Set (v2.70 0x109DAE)
        BTN_SPECIAL        = 16, // Legacy alias for BTN_MORPH_SET
        BTN_MANUAL         = 17, // Manual mode (WYSIWYG)
        BTN_OSC2_KBD_TRACK = 18, // Osc 2 Kbd Track (CC 34)
        BTN_OSC_SYNC       = 19, // Hard Sync (CC 35)
        BTN_FILTER_MODE    = 20, // Filter Mode (CC 44)
        BTN_FILTER_VEL     = 21, // Filter Velocity (CC 45)
        BTN_FILTER_KBD     = 22, // Filter Kbd Track (CC 46)
        BTN_OSC2_WAVE      = 23, // Osc 2 Waveform (CC 31)
        BTN_MORPH_CLEAR    = 24, // Velocity / Morph Clear (v2.70 0x109AD0)
        BTN_OCT_UP         = 25, // Octave Shift Up (CC 17)
        BTN_OCT_DOWN       = 26, // Octave Shift Down (CC 17)
        BTN_VALUE_UP       = 28, // Secondary Up
        BTN_VALUE_DOWN     = 29  // Secondary Down
    };

    struct UiSnapshot {
        bool romLoaded = false;
        bool expansion12Voice = true;
        int  detectedVoices = 0;
        juce::String romLabel;
        uint8_t displayRaw[2] = { 0, 0 };
        std::string displayText = "  ";
        uint64_t ledMask = 0;          // Bits 0..48 = live firmware logical LEDs
        uint32_t buttonMask = 0;
        uint64_t activeNotesLo = 0;    // MIDI notes 0..63
        uint64_t activeNotesHi = 0;    // MIDI notes 64..127
        float peakL = 0.0f;
        float peakR = 0.0f;
        float pitchStick = 0.0f;
        float modWheel = 0.0f;
        std::array<float, kScopeSize> scopeL{};
        std::array<float, kScopeSize> scopeR{};
        uint64_t dspInstructions = 0;
        std::array<uint64_t, nl1::DualBoardRouter::kNumBoards> boardDspInstructions{};
        float limiterGrDb = 0.0f;
        bool clipped = false;
        float cpuLoadPct = 0.0f;
        juce::String romSha256;
        juce::String romCrc32;
    };

    OpenAmNl1Processor();
    ~OpenAmNl1Processor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "OpenAM-NL1"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    // Amp release at maximum to -60 dB (418.5 s) + Post-FX delay at 1.9 s and 0.88 feedback to -60 dB (91.7 s).
    double getTailLengthSeconds() const override { return 511.0; }

    int getNumPrograms() override { return 99; }
    int getCurrentProgram() override { return currentProgram_; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ROM & SysEx Management (accepts .bin, .rom, or .zip containing the 512 KB EPROM!)
    bool loadRomFile(const juce::File& file, bool loadDefaultPatch = true, bool bootNow = true);
    bool loadRomMemory(const uint8_t* data, size_t len, const juce::String& label = {});
    bool autoDiscoverAndLoadRom(bool loadDefaultPatch = true, bool bootNow = true);
    bool loadSysexFile(const juce::File& file);
    bool exportEepromDump(const juce::File& file);
    bool exportCurrentSysex(const juce::File& file);
    bool importPcmciaCard(const juce::File& file);
    juce::String getRomPath() const;
    juce::String getRomSha256() const;
    juce::String getRomCrc32Hex() const;

    // Live Hardware Front-Panel Interaction (lock-free UI -> Audio SPSC queue!)
    void uiPressButton(int bitIndex, bool pressed);
    void uiTapButton(int bitIndex, int holdMs = 45);
    void uiSetKnobAdc(int adcChannel, float norm01, bool wrapGesture = true);
    void uiSetPitchStick(float normMinus1ToPlus1);
    void uiSetModWheel(float norm01);
    void uiSetKeybedKey(int key0to48, bool down, uint8_t velocity = 105);
    void uiSendMidiNote(int midiNote, bool down, uint8_t velocity = 105);
    void uiSetExpansion12Voice(bool enable12v);
    void uiHardReset(bool authenticColdBoot = false);
    void uiSelectProgram(int program0to98);
    void stepPatch(int delta);
    void sendPanic();

    // Commercial Suite API
    MidiCcMapping& midiCc() noexcept { return midiCc_; }
    const MidiCcMapping& midiCc() const noexcept { return midiCc_; }
    suite::PatchBankManager& patchBankManager() noexcept { return patchManager_; }
    void syncPatchBankManager();
    bool loadPatch(const suite::PatchRecord& rec);
    juce::String currentPatchName();
    juce::String currentPatchUri() const;
    bool isPatchDirty() noexcept;
    void revertCurrentPatch();
    void mutateCurrentPatch(float amount01, uint32_t seed = 0);
    void copyPatchToClipboard();
    bool pastePatchFromClipboard();

    void recordUndoSnapshot(const juce::String& groupTag = {});
    bool canUndo() const noexcept { return undoManager_.canUndo(); }
    bool canRedo() const noexcept { return undoManager_.canRedo(); }
    bool performUndo();
    bool performRedo();

    int abActiveSlot() const noexcept { return abSlots_.activeSlot(); }
    void selectAbSlot(int slot);
    void copyActiveAbSlot();

    suite::ExtendedSettings getExtendedSettings() const;
    void applyExtendedSettings(const suite::ExtendedSettings& settings, bool markDirty = true);
    bool saveDefaultPreferences() const;
    const suite::MtsEspClient& mtsClient() const noexcept { return mtsClient_; }
    juce::File renderPreviewWav();
    suite::LastSessionState& lastSessionForTesting() noexcept { return lastSession_; }
    uint64_t boardDspInstructionsForTesting(int boardIdx) const noexcept;
    void markSessionStateDirty() noexcept { lastSession_.markDirty(); }

    UiSnapshot getUiSnapshot() const;
    juce::AudioProcessorValueTreeState& apvts() { return apvts_; }

    // Parameter IDs for the 26 front-panel knobs + Output Trim
    static juce::String paramIdForAdc(int adcCh);
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    enum class HwCmdKind : uint8_t {
        PressButton = 0,
        TapButton,
        SetKnobAdc,
        SetPitchStick,
        SetModWheel,
        SetKeybedKey,
        SendMidiNote,
        SelectProgram,
        Panic
    };

    struct HwCommand {
        HwCmdKind kind = HwCmdKind::Panic;
        int arg1 = 0;
        int arg2 = 0;
        float fval = 0.0f;
    };

    struct UiSnapshotPod {
        bool romLoaded = false;
        bool expansion12Voice = true;
        int detectedVoices = 0;
        char romLabel[64]{};
        uint8_t displayRaw[2]{ 0, 0 };
        char displayText[8]{ ' ', ' ', '\0' };
        uint64_t ledMask = 0;
        uint32_t buttonMask = 0;
        uint64_t activeNotesLo = 0;
        uint64_t activeNotesHi = 0;
        float peakL = 0.0f;
        float peakR = 0.0f;
        float pitchStick = 0.0f;
        float modWheel = 0.0f;
        std::array<float, kScopeSize> scopeL{};
        std::array<float, kScopeSize> scopeR{};
        uint64_t dspInstructions = 0;
        std::array<uint64_t, nl1::DualBoardRouter::kNumBoards> boardDspInstructions{};
        float limiterGrDb = 0.0f;
        bool clipped = false;
        float cpuLoadPct = 0.0f;
    };

    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void timerCallback() override;
    void drainUiCommandsOnAudio() noexcept;
    void syncHostMidiClock(int numSamples) noexcept;
    bool loadRomBytesInternal(const uint8_t* data, size_t len, const juce::String& label, const juce::File& sourceFile, bool loadDefaultPatch = true, bool bootNow = true);
    bool sendSysexBytes(const uint8_t* bytes, size_t len, bool markDirty = true);
    bool loadBundledPatch(int slot, bool markDirty = true);
    void pushAllParametersToBoardLocked();
    void clonePrimaryToSecondaryLocked(int syncSamples = 0);
    void sendControlMidiToBoards(const uint8_t* bytes, size_t len, int syncSamples) noexcept;
    bool isMonoVoiceModeLocked() const noexcept;
    void publishUiSnapshot() noexcept;
    int nextTapExpirySampleLocked(int maxSamples) const noexcept;
    bool advanceTapsLocked(int samples) noexcept;
    void saveLastRomPath(const juce::File& file);
    juce::File readLastRomPath() const;
    juce::MemoryBlock captureKnobStateBlob();
    void captureSavedKnobSnapshot();
    void applyKnobStateBlob(const juce::MemoryBlock& blob, bool preserveLocked = false);
    void releaseTrackedNotes(int channelOrNegAll) noexcept;
    void refreshAudioThreadSettings();

    static constexpr int kNumBoards = nl1::DualBoardRouter::kNumBoards;
    mutable juce::CriticalSection boardLock_; // Offline lifecycle ops ONLY (ROM load, state load, hard reset)
    std::atomic<bool> boardSwapBusy_{ false };
    std::unique_ptr<nl1::NordLead1Board> board_;
    std::unique_ptr<nl1::NordLead1Board> secondaryBoard_;
    nl1::DualBoardRouter noteRouter_;
    int syncWindowSamples_ = 3840;
    int programSyncSamples_ = 7680;
    int tailArmSamples_ = 7200;
    int tailRefreshSamples_ = 4800;
    int patchSysexSyncSamples_ = 7200;
    int bankSysexSyncSamples_ = 48000;
    juce::AudioProcessorValueTreeState apvts_;
    MidiCcMapping midiCc_;
    static constexpr size_t kNumKnobParams = 26;
    std::array<const std::atomic<float>*, kNumKnobParams> knobRawPtrs_{};
    std::array<const MidiCcMapping::Entry*, kNumKnobParams> knobCcEntries_{};
    std::array<float, kNumKnobParams> savedKnobVals_{};
    const std::atomic<float>* outputTrimRaw_ = nullptr;
    const std::atomic<float>* expansion12vRaw_ = nullptr;
    const std::atomic<float>* unisonOnRaw_ = nullptr;
    const std::atomic<float>* unisonModelRaw_ = nullptr;
    const std::atomic<float>* unisonVoicesRaw_ = nullptr;
    const std::atomic<float>* unisonDetuneRaw_ = nullptr;
    const std::atomic<float>* unisonSpreadRaw_ = nullptr;
    const std::atomic<float>* unisonBodyRaw_ = nullptr;
    const std::atomic<float>* unisonVintageRaw_ = nullptr;
    const MidiCcMapping::Entry* outputTrimCc_ = nullptr;
    const MidiCcMapping::Entry* unisonOnCc_ = nullptr;
    const MidiCcMapping::Entry* unisonModelCc_ = nullptr;
    const MidiCcMapping::Entry* unisonVoicesCc_ = nullptr;
    const MidiCcMapping::Entry* unisonDetuneCc_ = nullptr;
    const MidiCcMapping::Entry* unisonSpreadCc_ = nullptr;
    const MidiCcMapping::Entry* unisonBodyCc_ = nullptr;
    const MidiCcMapping::Entry* unisonVintageCc_ = nullptr;
    float savedOutputTrim_ = 1.85f;
    float savedExpansion12v_ = 1.0f;
    bool savedKnobSnapshotValid_ = false;

    mutable std::mutex metaMutex_;
    juce::String romLabel_{ "NO ROM" };
    juce::String romPath_;
    juce::String romSha256_;
    juce::String romCrc32Hex_;
    std::atomic<int> currentProgram_{ 0 };
    std::atomic<int> activeBundledSlot_{ -1 };

    // Lock-free UI -> Audio command FIFO & Audio -> UI triple-buffered POD snapshot
    suite::SpscRing<HwCommand, 256> uiCmdQueue_;
    mutable suite::TripleBuffer<UiSnapshotPod> snapTripleBuf_;
    std::atomic<uint32_t> uiButtonMaskShadow_{ 0 };
    std::atomic<uint64_t> uiActiveNotesLoShadow_{ 0 };
    std::atomic<uint64_t> uiActiveNotesHiShadow_{ 0 };
    std::atomic<float> uiPitchStickShadow_{ 0.0f };
    std::atomic<float> uiModWheelShadow_{ 0.0f };
    std::atomic<bool> uiShadowDirty_{ false };

    // Fixed-capacity RT tap timers (zero heap allocation in processBlock!)
    struct TapTimer {
        int bit = -1;
        int samplesLeft = 0;
    };
    static constexpr int kMaxActiveTaps = 32;
    std::array<TapTimer, kMaxActiveTaps> activeTaps_{};
    int activeTapCount_ = 0;

    // Zero-allocation streaming MIDI Out / SysEx framer
    suite::MidiOutFramer<8192> midiOutFramer_;
    juce::MidiBuffer heldMidi_; // host MIDI that arrived while a load held the board

    // DAW Tempo / Transport -> MC68331 MIDI Clock bridge (0xF8 / 0xFA / 0xFC)
    bool hostWasPlaying_ = false;
    double midiClockAccumSamples_ = 0.0;

    // Live audio metering & oscilloscope
    std::array<float, kScopeSize> scopeRingL_{};
    std::array<float, kScopeSize> scopeRingR_{};
    std::array<float, kScopeSize> cachedScopeL_{};
    std::array<float, kScopeSize> cachedScopeR_{};
    int scopeWritePos_ = 0;
    int scopePublishAccum_ = 512;
    uint64_t cachedRawLedCols_ = ~0ULL;
    uint64_t cachedLedMask_ = 0;
    uint8_t cachedDisplayRaw_[2]{ 0xFFu, 0xFFu };
    char cachedDisplayText_[8]{ ' ', ' ', '\0' };
    float peakHoldL_ = 0.0f;
    float peakHoldR_ = 0.0f;
    std::atomic<float> outputGainLinear_{ 1.85f };
    juce::SmoothedValue<float> outputGainSmoothed_;
    uint64_t activeNotesLo_ = 0;
    uint64_t activeNotesHi_ = 0;
    std::array<uint64_t, 16> activeNotesChLo_{};
    std::array<uint64_t, 16> activeNotesChHi_{};
    bool bypassReleased_ = false;
    float pitchStickUi_ = 0.0f;
    float modWheelUi_ = 0.0f;
    double currentSampleRate_ = 48000.0;
    std::atomic<float> cpuLoadPct_{ 0.0f };
    std::atomic<int> desiredLatencySamples_{ 0 };

    // Commercial Suite modules
    mutable std::mutex settingsMutex_;
    suite::ExtendedSettings extSettings_;
    suite::TripleBuffer<suite::RtSettings> rtSettingsBuf_;
    suite::RtSettings rtSettingsAudio_{};
    suite::MtsEspClient mtsClient_;
    suite::AnalogUnisonEnsemble analogUnison_;
    suite::SafetyLimiter safetyLimiter_;
    suite::PostFxRack postFx_;
    suite::PatchBankManager patchManager_{ "OpenAM-NL1" };
    suite::StateUndoManager undoManager_;
    suite::AbCompareSlots abSlots_;
    juce::MemoryBlock savedEditBlob_;
    juce::MemoryBlock clipboardBlob_;
    bool suppressUndo_ = false;
    bool stateRestored_ = false;
    suite::LastSessionState lastSession_{ *this, "OpenAM-NL1" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OpenAmNl1Processor)
};
