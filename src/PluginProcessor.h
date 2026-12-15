#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "NordLead1Board.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class OpenAmNl1Processor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener {
public:
    static constexpr int kScopeSize = 256;

    // Exact Nord Lead 1 Hardware Button Bit Indices (verified from v2.70 EPROM)
    enum HardwareButton : int {
        BTN_SLOT_A         = 0,
        BTN_SLOT_B         = 1,
        BTN_SLOT_C         = 2,
        BTN_SLOT_D         = 3,
        BTN_VOICE_MODE     = 4,  // Poly / Legato / Mono (CC 15)
        BTN_UNISON         = 5,  // Unison (CC 16)
        BTN_PORTA_AUTO     = 6,  // Portamento Auto (CC 65)
        BTN_MOD_WHEEL_DEST = 7,  // Mod Wheel Destination (CC 18)
        BTN_PROG_UP        = 8,  // Program +1
        BTN_PROG_DOWN      = 9,  // Program -1
        BTN_STORE          = 10, // Store
        BTN_MOD_ENV_DEST   = 11, // Mod Env Dest (CC 28)
        BTN_LFO1_WAVE      = 12, // LFO 1 Waveform (CC 20)
        BTN_LFO1_DEST      = 13, // LFO 1 Dest (CC 21)
        BTN_LFO2_ARP_MODE  = 14, // LFO 2 / Arp Mode (CC 24)
        BTN_OSC1_WAVE      = 15, // Osc 1 Waveform (CC 30)
        BTN_SHIFT          = 16, // Shift modifier
        BTN_MANUAL         = 17, // Manual mode (WYSIWYG)
        BTN_OSC2_KBD_TRACK = 18, // Osc 2 Kbd Track (CC 34)
        BTN_OSC_SYNC       = 19, // Hard Sync (CC 35)
        BTN_FILTER_MODE    = 20, // Filter Mode (CC 44)
        BTN_FILTER_VEL     = 21, // Filter Velocity (CC 45)
        BTN_FILTER_KBD     = 22, // Filter Kbd Track (CC 46)
        BTN_OSC2_WAVE      = 23, // Osc 2 Waveform (CC 31)
        BTN_SPECIAL        = 24, // Special / Morph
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
    };

    OpenAmNl1Processor();
    ~OpenAmNl1Processor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "OpenAM-NL1"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 99; }
    int getCurrentProgram() override { return currentProgram_; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ROM & SysEx Management (accepts .bin, .rom, or .zip containing the 512 KB EPROM!)
    bool loadRomFile(const juce::File& file);
    bool loadRomMemory(const uint8_t* data, size_t len, const juce::String& label = {});
    bool autoDiscoverAndLoadRom();
    bool loadSysexFile(const juce::File& file);
    bool exportEepromDump(const juce::File& file);
    juce::String getRomPath() const;

    // Live Hardware Front-Panel Interaction (called from UI thread)
    void uiPressButton(int bitIndex, bool pressed);
    void uiTapButton(int bitIndex, int holdMs = 45);
    void uiSetKnobAdc(int adcChannel, float norm01);
    void uiSetPitchStick(float normMinus1ToPlus1);
    void uiSetModWheel(float norm01);
    void uiSetKeybedKey(int key0to48, bool down, uint8_t velocity = 105);
    void uiSendMidiNote(int midiNote, bool down, uint8_t velocity = 105);
    void uiSetExpansion12Voice(bool enable12v);
    void uiHardReset(bool authenticColdBoot = false);
    void uiSelectProgram(int program0to98);

    UiSnapshot getUiSnapshot() const;
    juce::AudioProcessorValueTreeState& apvts() { return apvts_; }

    // Parameter IDs for the 26 front-panel knobs + Output Trim
    static juce::String paramIdForAdc(int adcCh);
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    bool loadRomBytesInternal(const uint8_t* data, size_t len, const juce::String& label, const juce::File& sourceFile);
    void pushAllParametersToBoardLocked();
    void updateUiSnapshotLocked();
    int nextTapExpirySampleLocked(int maxSamples) const;
    bool advanceTapsLocked(int samples);
    void saveLastRomPath(const juce::File& file);
    juce::File readLastRomPath() const;

    mutable juce::CriticalSection boardLock_;
    std::unique_ptr<nl1::NordLead1Board> board_;
    juce::AudioProcessorValueTreeState apvts_;

    juce::String romLabel_{ "NO ROM" };
    juce::String romPath_;
    int currentProgram_ = 0;

    // Pending momentary UI button taps (countdown in audio frames so firmware debouncer sees clean edge)
    struct TapTimer {
        int bit = -1;
        int samplesLeft = 0;
    };
    std::vector<TapTimer> activeTaps_;

    // Live audio metering & oscilloscope
    std::array<float, kScopeSize> scopeRingL_{};
    std::array<float, kScopeSize> scopeRingR_{};
    int scopeWritePos_ = 0;
    float peakHoldL_ = 0.0f;
    float peakHoldR_ = 0.0f;
    float outputGainLinear_ = 1.85f; // +5.3 dB analog output staging with gentle soft limiter
    uint64_t activeNotesLo_ = 0;
    uint64_t activeNotesHi_ = 0;
    float pitchStickUi_ = 0.0f;
    float modWheelUi_ = 0.0f;
    double currentSampleRate_ = 48000.0;

    mutable juce::SpinLock snapLock_;
    UiSnapshot snapshot_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OpenAmNl1Processor)
};
