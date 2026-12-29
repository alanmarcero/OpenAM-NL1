#pragma once
#include "Cpu68331.h"
#include "Dsp56002.h"
#include "I2cEeprom24C16.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace nl1 {

// Complete Lead 1 Hardware Motherboard Emulator
// - Motorola MC68331 (CPU32) @ 16.777216 MHz (32.768 kHz XTAL x 512)
// - 512 KB EPROM (27C4001 / 27C040), 256 KB Fast SRAM, 2 KB 24C16 I2C EEPROM
// - 1x (4-voice stock) or 3x (12-voice expansion) Motorola DSP56002 in SSI daisy chain
// - 4096 Hz PIT timer, 31,250 bps SCI MIDI UART, GPT PWMB Pitch Stick feedback loop
// - 29-channel pipelined 8-bit ADC (26 knobs + Pitch Stick + Mod Wheel + Pedal)
// - 32-bit Front Panel button matrix, 48 multiplexed panel LEDs + 2-digit 7-segment display
// - 49-key dual-contact velocity keybed scanner
class NordLead1Board {
public:
    static constexpr size_t kRomSize = 512 * 1024;
    static constexpr size_t kRamSize = 256 * 1024;
    static constexpr double kCpuClockHz = 16777216.0;
    static constexpr double kPitRateHz = 4096.0;
    // Exact hardware DSP56002 SSI sample rate derived from 32.768 kHz XTAL:
    // Verify empirically via A440 test and adjust if 49152 vs 98304!
    static constexpr double kDefaultDspRateHz = 98304.0;

    // 29 hardware ADC channels (verified from firmware switch table @ 0x1094C4)
    enum AdcChannel : int {
        ADC_FM_AMT       = 0,  // CC 70 (0x46) -> patch+$07
        ADC_PORTAMENTO   = 1,  // CC 05 (0x05) -> patch+$10
        ADC_LFO2_RATE    = 2,  // CC 23 (0x17) -> patch+$17 (LFO2 / Arp Rate)
        ADC_MASTER_LEVEL = 3,  // Digital Master Level (quadratic taper)
        ADC_LFO1_RATE    = 4,  // CC 19 (0x13) -> patch+$15
        ADC_MOD_ENV_AMT  = 5,  // CC 29 (0x1D) -> patch+$14
        ADC_MOD_ENV_DEC  = 6,  // CC 27 (0x1B) -> patch+$13
        ADC_MOD_ENV_ATK  = 7,  // CC 26 (0x1A) -> patch+$12
        ADC_AMP_DEC      = 8,  // CC 36 (0x24) -> patch+$0D
        ADC_FILT_FREQ    = 9,  // CC 74 (0x4A) -> patch+$03
        ADC_FILT_ATK     = 10, // CC 38 (0x26) -> patch+$08
        ADC_AMP_ATK      = 11, // CC 73 (0x49) -> patch+$0C
        ADC_OSC_MIX      = 12, // CC 08 (0x08) -> patch+$02
        ADC_OSC2_FINE    = 13, // CC 33 (0x21) -> patch+$01
        ADC_LFO1_AMT     = 14, // CC 22 (0x16) -> patch+$16
        ADC_OSC_PW       = 15, // CC 79 (0x4F) -> patch+$06
        ADC_GAIN         = 16, // CC 07 (0x07) -> patch+$11 (Patch Gain)
        ADC_FILT_REL     = 17, // CC 41 (0x29) -> patch+$0B
        ADC_AMP_REL      = 18, // CC 72 (0x48) -> patch+$0F
        ADC_FILT_ENV_AMT = 19, // CC 43 (0x2B) -> patch+$05
        ADC_FILT_SUS     = 20, // CC 40 (0x28) -> patch+$0A
        ADC_AMP_SUS      = 21, // CC 37 (0x25) -> patch+$0E
        ADC_FILT_RES     = 22, // CC 42 (0x2A) -> patch+$04
        ADC_FILT_DEC     = 23, // CC 39 (0x27) -> patch+$09
        ADC_PITCH_STICK  = 24, // Wooden Pitch Stick (strain gauge + PWMB auto-zero)
        ADC_MOD_WHEEL    = 25, // Stone Mod Wheel (CC 1)
        ADC_PEDAL        = 26, // Control / Sustain Pedal
        ADC_LFO2_AMT     = 27, // CC 25 (0x19) -> patch+$18 (LFO2 / Arp Range)
        ADC_OSC2_SEMI    = 28, // CC 78 (0x4E) -> patch+$00
        ADC_COUNT        = 29
    };

    NordLead1Board();
    NordLead1Board(const NordLead1Board& other);
    NordLead1Board& operator=(const NordLead1Board&) = delete;

    // Load 512 KB EPROM image and hard-reset the board
    bool loadRom(const uint8_t* data, size_t size);
    bool loadRomFromFile(const std::string& path);
    bool hasRom() const { return romLoaded_; }

    // Configure 4-voice stock vs 12-voice expansion board (takes effect on reset)
    void setExpansion12Voice(bool enable);
    bool isExpansion12Voice() const { return expansion12Voice_; }

    // Hard reset CPU, DSPs, peripherals (keeps ROM and 24C16 EEPROM contents)
    void reset();

    // Configure host output sample rate (e.g. 44100, 48000, 96000 Hz)
    void setHostSampleRate(double hostRateHz);
    void setNativeDspRate(double dspRateHz);
    double getNativeDspRate() const { return nativeDspRateHz_; }

    // Step the entire hardware board to produce `numFrames` stereo audio samples at hostRateHz
    void renderAudio(float* outLeft, float* outRight, int numFrames);

    // Step one native DSP stereo sample pair (for headless hardware verification tests)
    void stepNativeSample(int32_t& outLeft24, int32_t& outRight24);

    // Advance board without resampling for N milliseconds (for boot/test helpers)
    void advanceMs(double ms);

    // Fast-boot the real v2.70 EPROM through MC68331 init, DSP56002 HI08 boot,
    // 24C16 EEPROM check, and Pitch Stick calibration until ready on Program 1 (~0.2s real time).
    void fastBoot();

    // Hardware MIDI Input (feeds MC68331 QSM SCI RX @ 31,250 bps)
    void sendMidiByte(uint8_t byte);
    void sendMidiMessage(const uint8_t* bytes, size_t len);
    void sendMidiNoteOn(uint8_t channel, uint8_t note, uint8_t velocity);
    void sendMidiNoteOff(uint8_t channel, uint8_t note, uint8_t velocity = 0);
    void sendMidiCC(uint8_t channel, uint8_t cc, uint8_t value);
    void sendMidiProgramChange(uint8_t channel, uint8_t program);
    void sendMidiPitchBend(uint8_t channel, int16_t bend14); // -8192..+8191

    // Drain MIDI Output bytes transmitted by MC68331 SCI TX
    bool popMidiOutByte(uint8_t& outByte);

    // Front Panel Hardware Inputs
    void setButton(int bitIndex, bool pressed);
    bool getButton(int bitIndex) const;
    void setButtonMask(uint32_t mask) { buttonMask_ = mask; }
    uint32_t getButtonMask() const { return buttonMask_; }

    // Set raw 8-bit ADC value (0..255) for knob/controller channel 0..28
    void setAdcChannel(int ch, uint8_t val8);
    uint8_t getAdcChannel(int ch) const;
    // Normalized helpers
    void setKnobNorm(int ch, float norm01);
    void setPitchStick(float normMinus1ToPlus1); // -1.0 .. +1.0 (0.0 = center)
    void setModWheel(float norm01);              // 0.0 .. 1.0

    // 49-Key Dual-Contact Velocity Keybed (key 0..48 = C2..C6)
    void setKeybedKey(int keyIndex, bool down, uint8_t velocity = 100);

    // Front Panel Hardware Outputs (driven LIVE by MC68331 0x202008 / 0x20200C latches!)
    // Returns active-high 7-segment bitmask: bit7=A, 6=B, 5=C, 4=D, 3=E, 2=F, 1=G, 0=DP
    uint8_t getDisplayDigitRaw(int digit0or1) const { return displayDigits_[digit0or1 & 1]; }
    void formatDisplayText(char out[8]) const noexcept;
    std::string getDisplayText() const;

    // Raw 6 column bytes of panel LEDs (active-high: 1 = LED lit)
    uint8_t getLedColumn(int col0to5) const { return ledCols_[col0to5 % 6]; }
    // Logical LED 0..48 read directly from MC68331 hardware latch unpacking!
    bool getLogicalLed(int logicalIdx) const;

    // 24C16 I2C EEPROM access (for DAW plugin state persistence)
    I2cEeprom24C16& eeprom() { return eeprom_; }
    const I2cEeprom24C16& eeprom() const { return eeprom_; }

    // Direct hardware inspection (for tests & hardware inspector UI)
    const Cpu68331& cpu() const { return cpu_; }
    const Dsp56002& dsp(int idx) const { return dsp_[idx % 3]; }
    Dsp56002& dsp(int idx) { return dsp_[idx % 3]; }
    uint8_t readRam8(uint32_t addr) const;
    uint16_t readRam16(uint32_t addr) const;
    uint32_t readRam32(uint32_t addr) const;
    uint8_t getPwmbTrim() const { return gptPwmb_; }
    int getDetectedVoices() const { return int(readRam16(0x110A3A + 0x3A3E)); }
    bool isDspAudioActive() const { return dsp_[0].isRunning(); }
    bool hasPendingMidiIn() const noexcept { return sciRxFull_ || (midiInHead_ != midiInTail_); }
    bool hasActiveVoices() const noexcept {
        if (dsp_[0].hasActiveVoices())
            return true;
        if (!expansion12Voice_)
            return false;
        return dsp_[1].hasActiveVoices() || dsp_[2].hasActiveVoices();
    }

private:
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> ram_;
    bool romLoaded_ = false;
    bool expansion12Voice_ = true;

    Cpu68331 cpu_;
    Dsp56002 dsp_[3]; // [0]=0x2010E0 (v0-3), [1]=0x2008E0 (v4-7), [2]=0x2000E0 (v8-11)
    I2cEeprom24C16 eeprom_;

    // MC68331 On-Chip Peripheral Registers
    // SIM (0xFFFA00)
    uint16_t simSyncr_ = 0x7F08;
    uint8_t  simSypcr_ = 0;
    uint16_t simPicr_ = 0;   // PIT interrupt level (bits 10..8) & vector (bits 7..0)
    uint16_t simPitr_ = 0;   // PIT modulus
    uint16_t simCspar0_ = 0;
    uint16_t simCspar1_ = 0;
    uint16_t simCsRegs_[24]{};

    // QSM / SCI MIDI UART (0xFFFC00)
    uint16_t qsmQmcr_ = 0;
    uint16_t qsmQilrQivr_ = 0;
    uint16_t sciSccr0_ = 0;
    uint16_t sciSccr1_ = 0;
    uint16_t sciScsr_ = 0x0180; // TDRE (bit 8) + TC (bit 7) set initially
    uint8_t  sciRxByte_ = 0;
    bool     sciRxFull_ = false;
    static constexpr size_t kMidiInRingCap = 16384;
    static constexpr size_t kMidiOutRingCap = 4096;
    std::array<uint8_t, kMidiInRingCap> midiInRing_{};
    size_t   midiInHead_ = 0;
    size_t   midiInTail_ = 0;
    std::array<uint8_t, kMidiOutRingCap> midiOutRing_{};
    size_t   midiOutHead_ = 0;
    size_t   midiOutTail_ = 0;
    double   midiRxCyclesAccum_ = 0.0;
    bool     cpuTimingDirty_ = false;

    // GPT (0xFFF900)
    uint8_t  gptDdrGp_ = 0;
    uint8_t  gptPortGp_ = 0x08; // Bit 3 = DSP /RESET high
    uint8_t  gptPwmb_ = 0x80;   // Pitch Stick auto-zero PWM DAC

    // Front panel state
    uint32_t buttonMask_ = 0; // Active-high 32-bit mask
    uint8_t  panelDataLatch_ = 0xFF;
    uint8_t  ledCols_[6]{};        // Active-high bits (bit 1 = ON)
    uint8_t  displayDigits_[2]{};  // Active-high 7-seg (bit7=A..bit0=DP)

    // 29-channel pipelined ADC
    std::array<uint8_t, ADC_COUNT> adcRaw_{};
    float    pitchStickNorm_ = 0.0f;
    int      adcSelectedCh_ = 0;
    int      adcLatchedCh_ = 0;

    // 49-key dual-contact keybed matrix
    uint16_t keybedStrobe_ = 0xFFFF;
    struct KeyState {
        bool down = false;
        bool upperClosed = false;
        bool lowerClosed = false;
        int  delayTicks = 0;
    };
    std::array<KeyState, 56> keys_{};
    int pendingKeyTravelCount_ = 0;

    // Timing & resampling
    double hostSampleRate_ = 48000.0;
    double nativeDspRateHz_ = kDefaultDspRateHz;
    double cpuCycleAccum_ = 0.0;
    double pitCycleAccum_ = 0.0;
    double pitIrqCycleAccum_ = 0.0;
    double resamplePhase_ = 0.0;
    uint32_t cpuSubCounter_ = 0;
    bool dspRunBlock_[3]{ true, true, true };
    int32_t dspIdleL_[3]{};
    int32_t dspIdleR_[3]{};
    int32_t nativeBatchL_[4]{};
    int32_t nativeBatchR_[4]{};
    // 12th-order Chebyshev Type II anti-aliasing reconstruction filter (native DSP rate -> host rate)
    static constexpr int kReconSections = 6;
    struct ReconSection {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1[2]{ 0.0, 0.0 };
        double z2[2]{ 0.0, 0.0 };
        void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }
        inline double processMono(double x) noexcept {
            const double y = b0 * x + z1[0];
            z1[0] = b1 * x - a1 * y + z2[0];
            z2[0] = b2 * x - a2 * y;
            return y;
        }
        inline void flushDenormals(bool stereo) noexcept {
            if (z1[0] > -1e-24 && z1[0] < 1e-24) z1[0] = 0.0;
            if (z2[0] > -1e-24 && z2[0] < 1e-24) z2[0] = 0.0;
            if (!stereo) return;
            if (z1[1] > -1e-24 && z1[1] < 1e-24) z1[1] = 0.0;
            if (z2[1] > -1e-24 && z2[1] < 1e-24) z2[1] = 0.0;
        }
    };
    ReconSection recon_[kReconSections]{};
    bool reconActive_ = false;
    bool reconMonoSynced_ = true;
    int32_t reconPrevL24_ = 0x7FFFFFFF;
    int32_t reconPrevR24_ = 0x7FFFFFFF;
    uint32_t reconConstRun_ = 0;
    bool reconSettled_ = false;
    float reconSettledL_ = 0.0f;
    float reconSettledR_ = 0.0f;
    void updateReconFilter();
    // 4-point Hermite resampler history (stereo)
    float histL_[4]{};
    float histR_[4]{};
    // DC blocker to strip the 0x000555 DAC anti-mute DC bias cleanly
    float dcX1L_ = 0.0f, dcY1L_ = 0.0f;
    float dcX1R_ = 0.0f, dcY1R_ = 0.0f;

    // Bus callbacks
    static uint8_t  busRead8(void* ctx, uint32_t addr);
    static uint16_t busRead16(void* ctx, uint32_t addr);
    static uint32_t busRead32(void* ctx, uint32_t addr);
    static void     busWrite8(void* ctx, uint32_t addr, uint8_t val);
    static void     busWrite16(void* ctx, uint32_t addr, uint16_t val);
    static void     busWrite32(void* ctx, uint32_t addr, uint32_t val);

    uint8_t  memRead8(uint32_t addr);
    uint16_t memRead16(uint32_t addr);
    uint32_t memRead32(uint32_t addr);
    void     memWrite8(uint32_t addr, uint8_t val);
    void     memWrite16(uint32_t addr, uint16_t val);
    void     memWrite32(uint32_t addr, uint32_t val);

    int mapMuxByteToChannel(uint8_t muxByte) const;
    uint8_t readAdcValueForChannel(int ch) const;
    uint8_t readKeybedPortF() const;
    void stepCpuCycles(double cyclesToRun);
    void tickPit4096();
    void tickMidiUart(int cpuCycles);
    void stepDspChainHalfSample(int32_t& outSample24);
};

// Routes notes across two stacked 12-voice boards (24 voices) and gates secondary-board stepping.
class DualBoardRouter {
public:
    static constexpr int kNumBoards = 2;
    static constexpr int kChannels = 16;
    static constexpr int kNotes = 128;
    static constexpr int kKeybedKeys = 49;
    static constexpr float kIdleEnergyThreshold = 1.0e-5f;

    DualBoardRouter() noexcept { reset(); }

    void reset() noexcept {
        for (auto& ch : noteOwner_) ch.fill(-1);
        for (auto& ch : lastNoteOwner_) ch.fill(0);
        keybedOwner_.fill(-1);
        sustainDown_.fill(false);
        board1Sustained_.fill(false);
        heldCount_.fill(0);
        nextBoard_ = 0;
        board1TailSamples_ = 0;
        board1SyncSamples_ = 0;
    }

    int routeNoteOn(int channel, int note, bool dualEnabled, bool monoToBoard0, int tailArmSamples) noexcept {
        if (channel < 0 || channel >= kChannels || note < 0 || note >= kNotes)
            return 0;
        const size_t ch = size_t(channel);
        const size_t n = size_t(note);
        const int existing = noteOwner_[ch][n];
        if (existing >= 0) {
            if (existing == 1)
                armBoard1(ch, tailArmSamples);
            return existing;
        }

        const int chosen = pickBoard(dualEnabled, monoToBoard0);
        noteOwner_[ch][n] = int8_t(chosen);
        lastNoteOwner_[ch][n] = uint8_t(chosen);
        ++heldCount_[size_t(chosen)];
        if (chosen == 1)
            armBoard1(ch, tailArmSamples);
        return chosen;
    }

    int routeNoteOff(int channel, int note, int tailArmSamples) noexcept {
        if (channel < 0 || channel >= kChannels || note < 0 || note >= kNotes)
            return 0;
        const size_t ch = size_t(channel);
        const size_t n = size_t(note);
        const int existing = noteOwner_[ch][n];
        if (existing >= 0) {
            noteOwner_[ch][n] = -1;
            if (heldCount_[size_t(existing)] > 0)
                --heldCount_[size_t(existing)];
            if (existing == 1)
                armBoard1(ch, tailArmSamples);
            return existing;
        }

        const int fallback = int(lastNoteOwner_[ch][n]);
        if (fallback == 1 && (board1Sustained_[ch] || board1TailSamples_ > 0))
            board1TailSamples_ = std::max(board1TailSamples_, tailArmSamples);
        return fallback;
    }

    int routeKeybedDown(int key0to48, bool dualEnabled, bool monoToBoard0, int tailArmSamples) noexcept {
        if (key0to48 < 0 || key0to48 >= kKeybedKeys)
            return 0;
        const size_t k = size_t(key0to48);
        const int existing = keybedOwner_[k];
        if (existing >= 0) {
            if (existing == 1)
                armBoard1(0, tailArmSamples);
            return existing;
        }

        const int chosen = pickBoard(dualEnabled, monoToBoard0);
        keybedOwner_[k] = int8_t(chosen);
        ++heldCount_[size_t(chosen)];
        if (chosen == 1)
            armBoard1(0, tailArmSamples);
        return chosen;
    }

    int routeKeybedUp(int key0to48, int tailArmSamples) noexcept {
        if (key0to48 < 0 || key0to48 >= kKeybedKeys)
            return 0;
        const size_t k = size_t(key0to48);
        const int existing = keybedOwner_[k];
        if (existing < 0)
            return 0;
        keybedOwner_[k] = -1;
        if (heldCount_[size_t(existing)] > 0)
            --heldCount_[size_t(existing)];
        if (existing == 1)
            armBoard1(0, tailArmSamples);
        return existing;
    }

    void setSustain(int channel, bool down, int tailArmSamples) noexcept {
        if (channel < 0 || channel >= kChannels)
            return;
        const size_t ch = size_t(channel);
        if (down) {
            sustainDown_[ch] = true;
            const bool keybedOnB1 = (ch == 0)
                && std::any_of(keybedOwner_.begin(), keybedOwner_.end(), [](int8_t o) { return o == 1; });
            const bool noteOnB1 = std::any_of(noteOwner_[ch].begin(), noteOwner_[ch].end(),
                                              [](int8_t o) { return o == 1; });
            if (keybedOnB1 || noteOnB1)
                board1Sustained_[ch] = true;
            return;
        }
        sustainDown_[ch] = false;
        if (board1Sustained_[ch]) {
            board1Sustained_[ch] = false;
            board1TailSamples_ = std::max(board1TailSamples_, tailArmSamples);
        }
    }

    template <typename Fn>
    void releaseChannelNotes(int channelOrNegAll, int tailArmSamples, Fn&& onRelease) noexcept {
        const int chStart = (channelOrNegAll >= 0 && channelOrNegAll < kChannels) ? channelOrNegAll : 0;
        const int chEnd = (channelOrNegAll >= 0 && channelOrNegAll < kChannels) ? (channelOrNegAll + 1) : kChannels;
        bool touchedBoard1 = false;
        for (int ch = chStart; ch < chEnd; ++ch) {
            const size_t c = size_t(ch);
            if (board1Sustained_[c]) {
                board1Sustained_[c] = false;
                touchedBoard1 = true;
            }
            sustainDown_[c] = false;
            for (int n = 0; n < kNotes; ++n) {
                const int owner = noteOwner_[c][size_t(n)];
                if (owner < 0) continue;
                noteOwner_[c][size_t(n)] = -1;
                if (heldCount_[size_t(owner)] > 0)
                    --heldCount_[size_t(owner)];
                if (owner == 1)
                    touchedBoard1 = true;
                onRelease(owner, ch, n);
            }
        }
        if (touchedBoard1)
            board1TailSamples_ = std::max(board1TailSamples_, tailArmSamples);
    }

    template <typename Fn>
    void releaseAllKeybed(int tailArmSamples, Fn&& onRelease) noexcept {
        bool touchedBoard1 = false;
        for (int k = 0; k < kKeybedKeys; ++k) {
            const int owner = keybedOwner_[size_t(k)];
            if (owner < 0) continue;
            keybedOwner_[size_t(k)] = -1;
            if (heldCount_[size_t(owner)] > 0)
                --heldCount_[size_t(owner)];
            if (owner == 1)
                touchedBoard1 = true;
            onRelease(owner, k);
        }
        if (touchedBoard1)
            board1TailSamples_ = std::max(board1TailSamples_, tailArmSamples);
    }

    void markBoard1Sync(int syncSamples) noexcept {
        board1SyncSamples_ = std::max(board1SyncSamples_, std::max(0, syncSamples));
    }

    bool shouldStepBoard1(bool dualEnabled, bool board1HasVoices, bool board1PendingMidi,
                          bool panelButtonHeld) const noexcept {
        if (!dualEnabled)
            return false;
        if (heldCount_[1] > 0 || board1TailSamples_ > 0 || board1SyncSamples_ > 0)
            return true;
        if (board1HasVoices || board1PendingMidi || panelButtonHeld)
            return true;
        return std::any_of(board1Sustained_.begin(), board1Sustained_.end(), [](bool s) { return s; });
    }

    void advanceBoard1Counters(int numSamples, float blockPeak, bool board1HasVoices,
                               int activeTailRefreshSamples) noexcept {
        if (numSamples <= 0)
            return;
        board1SyncSamples_ = std::max(0, board1SyncSamples_ - numSamples);
        if (heldCount_[1] > 0 || board1HasVoices || blockPeak > kIdleEnergyThreshold) {
            board1TailSamples_ = std::max(board1TailSamples_, activeTailRefreshSamples);
            return;
        }
        board1TailSamples_ = std::max(0, board1TailSamples_ - numSamples);
    }

    int boardHeldCount(int boardIdx) const noexcept {
        if (boardIdx < 0 || boardIdx >= kNumBoards)
            return 0;
        return heldCount_[size_t(boardIdx)];
    }

private:
    int pickBoard(bool dualEnabled, bool monoToBoard0) noexcept {
        if (!dualEnabled || monoToBoard0)
            return 0;
        if (heldCount_[0] < heldCount_[1]) {
            nextBoard_ = 1;
            return 0;
        }
        if (heldCount_[1] < heldCount_[0]) {
            nextBoard_ = 0;
            return 1;
        }
        const int chosen = nextBoard_;
        nextBoard_ = 1 - chosen;
        return chosen;
    }

    void armBoard1(size_t ch, int tailArmSamples) noexcept {
        board1TailSamples_ = std::max(board1TailSamples_, tailArmSamples);
        if (sustainDown_[ch])
            board1Sustained_[ch] = true;
    }

    std::array<std::array<int8_t, kNotes>, kChannels> noteOwner_{};
    std::array<std::array<uint8_t, kNotes>, kChannels> lastNoteOwner_{};
    std::array<int8_t, kKeybedKeys> keybedOwner_{};
    std::array<bool, kChannels> sustainDown_{};
    std::array<bool, kChannels> board1Sustained_{};
    std::array<int, kNumBoards> heldCount_{};
    int nextBoard_ = 0;
    int board1TailSamples_ = 0;
    int board1SyncSamples_ = 0;
};

} // namespace nl1
