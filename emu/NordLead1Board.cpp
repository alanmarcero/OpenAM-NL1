#include "NordLead1Board.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define NL1_HAS_SSE2 1
#endif

namespace nl1 {

NordLead1Board::NordLead1Board()
    : rom_(kRomSize, 0xFF), ram_(kRamSize, 0) {
    Cpu68331::Bus bus{};
    bus.ctx = this;
    bus.fastRom = rom_.data();
    bus.fastRomSize = uint32_t(kRomSize);
    bus.fastRam = ram_.data();
    bus.fastRamBase = 0x100000u;
    bus.fastRamSize = uint32_t(kRamSize);
    bus.read8   = &NordLead1Board::busRead8;
    bus.read16  = &NordLead1Board::busRead16;
    bus.read32  = &NordLead1Board::busRead32;
    bus.write8  = &NordLead1Board::busWrite8;
    bus.write16 = &NordLead1Board::busWrite16;
    bus.write32 = &NordLead1Board::busWrite32;
    cpu_.setBus(bus);

    // Default physical potentiometer positions
    adcRaw_.fill(128);
    adcRaw_[ADC_MASTER_LEVEL] = 230; // ~90% Master Level
    adcRaw_[ADC_PITCH_STICK]  = 0x84;
    adcRaw_[ADC_MOD_WHEEL]    = 0;
    adcRaw_[ADC_PEDAL]        = 0;
    adcRaw_[ADC_PORTAMENTO]   = 0;
    adcRaw_[ADC_OSC2_FINE]    = 128;
    adcRaw_[ADC_OSC2_SEMI]    = 128;
    adcRaw_[ADC_GAIN]         = 220;
    adcRaw_[ADC_FILT_FREQ]    = 200;
    adcRaw_[ADC_FILT_RES]     = 0;
    dsp_[0].setJitDonor(&dsp_[1]);
    updateReconFilter();
}

NordLead1Board::NordLead1Board(const NordLead1Board& other)
    : rom_(other.rom_), ram_(other.ram_), romLoaded_(other.romLoaded_), expansion12Voice_(other.expansion12Voice_),
      cpu_(other.cpu_), dsp_{other.dsp_[0], other.dsp_[1], other.dsp_[2]}, eeprom_(other.eeprom_),
      simSyncr_(other.simSyncr_), simSypcr_(other.simSypcr_), simPicr_(other.simPicr_), simPitr_(other.simPitr_),
      simCspar0_(other.simCspar0_), simCspar1_(other.simCspar1_),
      qsmQmcr_(other.qsmQmcr_), qsmQilrQivr_(other.qsmQilrQivr_), sciSccr0_(other.sciSccr0_), sciSccr1_(other.sciSccr1_),
      sciScsr_(other.sciScsr_), sciRxByte_(other.sciRxByte_), sciRxFull_(other.sciRxFull_),
      midiInRing_(other.midiInRing_), midiInHead_(other.midiInHead_), midiInTail_(other.midiInTail_),
      midiOutRing_(other.midiOutRing_), midiOutHead_(other.midiOutHead_), midiOutTail_(other.midiOutTail_),
      midiRxCyclesAccum_(other.midiRxCyclesAccum_), cpuTimingDirty_(other.cpuTimingDirty_),
      gptDdrGp_(other.gptDdrGp_), gptPortGp_(other.gptPortGp_), gptPwmb_(other.gptPwmb_),
      buttonMask_(other.buttonMask_), panelDataLatch_(other.panelDataLatch_),
      adcRaw_(other.adcRaw_), pitchStickNorm_(other.pitchStickNorm_), adcSelectedCh_(other.adcSelectedCh_), adcLatchedCh_(other.adcLatchedCh_),
      keybedStrobe_(other.keybedStrobe_), keys_(other.keys_), pendingKeyTravelCount_(other.pendingKeyTravelCount_),
      hostSampleRate_(other.hostSampleRate_), nativeDspRateHz_(other.nativeDspRateHz_),
      cpuCycleAccum_(other.cpuCycleAccum_), pitCycleAccum_(other.pitCycleAccum_),
      pitIrqCycleAccum_(other.pitIrqCycleAccum_), resamplePhase_(other.resamplePhase_),
      cpuSubCounter_(other.cpuSubCounter_),
      dcX1L_(other.dcX1L_), dcY1L_(other.dcY1L_), dcX1R_(other.dcX1R_), dcY1R_(other.dcY1R_) {
    std::memcpy(simCsRegs_, other.simCsRegs_, sizeof(simCsRegs_));
    std::memcpy(ledCols_, other.ledCols_, sizeof(ledCols_));
    std::memcpy(displayDigits_, other.displayDigits_, sizeof(displayDigits_));
    std::memcpy(histL_, other.histL_, sizeof(histL_));
    std::memcpy(histR_, other.histR_, sizeof(histR_));
    std::memcpy(recon_, other.recon_, sizeof(recon_));
    std::memcpy(dspRunBlock_, other.dspRunBlock_, sizeof(dspRunBlock_));
    std::memcpy(dspIdleL_, other.dspIdleL_, sizeof(dspIdleL_));
    std::memcpy(dspIdleR_, other.dspIdleR_, sizeof(dspIdleR_));
    std::memcpy(nativeBatchL_, other.nativeBatchL_, sizeof(nativeBatchL_));
    std::memcpy(nativeBatchR_, other.nativeBatchR_, sizeof(nativeBatchR_));
    reconActive_ = other.reconActive_;
    reconMonoSynced_ = other.reconMonoSynced_;
    reconPrevL24_ = other.reconPrevL24_;
    reconPrevR24_ = other.reconPrevR24_;
    reconConstRun_ = other.reconConstRun_;
    reconSettled_ = other.reconSettled_;
    reconSettledL_ = other.reconSettledL_;
    reconSettledR_ = other.reconSettledR_;
    Cpu68331::Bus bus{};
    bus.ctx = this;
    bus.fastRom = rom_.data();
    bus.fastRomSize = uint32_t(kRomSize);
    bus.fastRam = ram_.data();
    bus.fastRamBase = 0x100000u;
    bus.fastRamSize = uint32_t(kRamSize);
    bus.read8   = &NordLead1Board::busRead8;
    bus.read16  = &NordLead1Board::busRead16;
    bus.read32  = &NordLead1Board::busRead32;
    bus.write8  = &NordLead1Board::busWrite8;
    bus.write16 = &NordLead1Board::busWrite16;
    bus.write32 = &NordLead1Board::busWrite32;
    cpu_.setBus(bus);
    dsp_[0].setJitDonor(&dsp_[1]);
}

bool NordLead1Board::loadRom(const uint8_t* data, size_t size) {
    if (!data || size < 65536) return false;
    std::fill(rom_.begin(), rom_.end(), uint8_t(0xFF));
    size_t copyLen = (size < kRomSize) ? size : kRomSize;
    std::memcpy(rom_.data(), data, copyLen);
    romLoaded_ = true;
    reset();
    return true;
}

bool NordLead1Board::loadRomFromFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return false;
    auto sz = f.tellg();
    if (sz < 65536 || sz > int64_t(kRomSize) * 2) return false;
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (!f.read(reinterpret_cast<char*>(buf.data()), sz)) return false;
    return loadRom(buf.data(), buf.size());
}

void NordLead1Board::setExpansion12Voice(bool enable) {
    if (expansion12Voice_ != enable) {
        expansion12Voice_ = enable;
        if (romLoaded_) reset();
    }
}

void NordLead1Board::reset() {
    std::fill(ram_.begin(), ram_.end(), uint8_t(0));
    for (int i = 0; i < 3; ++i) dsp_[i].reset();
    eeprom_.resetBus();

    simSyncr_ = 0x7F08;
    simSypcr_ = 0;
    simPicr_ = 0;
    simPitr_ = 0;
    simCspar0_ = 0;
    simCspar1_ = 0;
    std::memset(simCsRegs_, 0, sizeof(simCsRegs_));

    qsmQmcr_ = 0;
    qsmQilrQivr_ = 0;
    sciSccr0_ = 0;
    sciSccr1_ = 0;
    sciScsr_ = 0x0180;
    sciRxByte_ = 0;
    sciRxFull_ = false;
    midiInHead_ = midiInTail_ = 0;
    midiOutHead_ = midiOutTail_ = 0;
    midiRxCyclesAccum_ = 0.0;
    cpuTimingDirty_ = false;

    gptDdrGp_ = 0;
    gptPortGp_ = 0x08;
    gptPwmb_ = 0x80;

    panelDataLatch_ = 0xFF;
    std::memset(ledCols_, 0, sizeof(ledCols_));
    std::memset(displayDigits_, 0, sizeof(displayDigits_));

    adcSelectedCh_ = 0;
    adcLatchedCh_ = 0;
    keybedStrobe_ = 0xFFFF;
    for (auto& k : keys_) k = KeyState{};
    pendingKeyTravelCount_ = 0;

    cpuCycleAccum_ = 0.0;
    pitCycleAccum_ = 0.0;
    pitIrqCycleAccum_ = 0.0;
    resamplePhase_ = 0.0;
    cpuSubCounter_ = 0;
    for (int i = 0; i < 3; ++i) {
        dspRunBlock_[i] = true;
        dspIdleL_[i] = 0;
        dspIdleR_[i] = 0;
    }
    std::memset(histL_, 0, sizeof(histL_));
    std::memset(histR_, 0, sizeof(histR_));
    std::memset(nativeBatchL_, 0, sizeof(nativeBatchL_));
    std::memset(nativeBatchR_, 0, sizeof(nativeBatchR_));
    for (int i = 0; i < kReconSections; ++i) recon_[i].reset();
    reconMonoSynced_ = true;
    reconPrevL24_ = 0x7FFFFFFF;
    reconPrevR24_ = 0x7FFFFFFF;
    reconConstRun_ = 0;
    reconSettled_ = false;
    reconSettledL_ = reconSettledR_ = 0.0f;
    dcX1L_ = dcY1L_ = 0.0f;
    dcX1R_ = dcY1R_ = 0.0f;

    if (romLoaded_) {
        cpu_.reset();
    }
}

void NordLead1Board::updateReconFilter() {
    reconActive_ = (hostSampleRate_ < nativeDspRateHz_ - 1.0);
    if (reconActive_) {
        constexpr double kPi = 3.14159265358979323846;
        constexpr int kOrder = kReconSections * 2;
        constexpr double kStopAttenDb = 60.0;
        const double fStop = std::clamp(hostSampleRate_ * 0.54, 100.0, nativeDspRateHz_ * 0.46);
        const double wa = std::tan(kPi * fStop / nativeDspRateHz_);
        const double eps = 1.0 / std::sqrt(std::pow(10.0, kStopAttenDb / 10.0) - 1.0);
        const double mu = std::asinh(1.0 / eps) / static_cast<double>(kOrder);
        for (int i = 0; i < kReconSections; ++i) {
            const double theta = kPi * static_cast<double>(2 * i + 1) / static_cast<double>(2 * kOrder);
            const double pRe = -std::sinh(mu) * std::sin(theta);
            const double pIm = std::cosh(mu) * std::cos(theta);
            const double denom = pRe * pRe + pIm * pIm;
            const double sRe = wa * (pRe / denom);
            const double sIm = wa * (-pIm / denom);
            const double zIm = wa / std::cos(theta);
            const double sMag2 = sRe * sRe + sIm * sIm;
            const double a0 = 1.0 - 2.0 * sRe + sMag2;
            const double a1 = (2.0 * sMag2 - 2.0) / a0;
            const double a2 = (1.0 + 2.0 * sRe + sMag2) / a0;
            const double zMag2 = zIm * zIm;
            const double rawB0 = 1.0 + zMag2;
            const double rawB1 = 2.0 * zMag2 - 2.0;
            const double dc = (rawB0 + rawB1 + rawB0) / (1.0 + a1 + a2);
            recon_[i].b0 = rawB0 / dc;
            recon_[i].b1 = rawB1 / dc;
            recon_[i].b2 = rawB0 / dc;
            recon_[i].a1 = a1;
            recon_[i].a2 = a2;
        }
    }
    for (int i = 0; i < kReconSections; ++i) recon_[i].reset();
    reconMonoSynced_ = true;
    reconPrevL24_ = 0x7FFFFFFF;
    reconPrevR24_ = 0x7FFFFFFF;
    reconConstRun_ = 0;
    reconSettled_ = false;
}

void NordLead1Board::setHostSampleRate(double hostRateHz) {
    if (hostRateHz >= 8000.0 && hostRateHz <= 384000.0) {
        hostSampleRate_ = hostRateHz;
        updateReconFilter();
    }
}

void NordLead1Board::setNativeDspRate(double dspRateHz) {
    if (dspRateHz >= 1000.0 && dspRateHz <= 1000000.0) {
        nativeDspRateHz_ = dspRateHz;
        updateReconFilter();
    }
}

int NordLead1Board::mapMuxByteToChannel(uint8_t muxByte) const {
    // Verified from firmware table @ A4+0x1764:
    // 0..7   = 0xB8..0xBF
    // 8..15  = 0xD8..0xDF
    // 16..23 = 0xE8..0xEF
    // 24..28 = 0xF0..0xF4
    if (muxByte >= 0xB8 && muxByte <= 0xBF) return int(muxByte - 0xB8);
    if (muxByte >= 0xD8 && muxByte <= 0xDF) return 8 + int(muxByte - 0xD8);
    if (muxByte >= 0xE8 && muxByte <= 0xEF) return 16 + int(muxByte - 0xE8);
    if (muxByte >= 0xF0 && muxByte <= 0xF4) return 24 + int(muxByte - 0xF0);
    return 0;
}

uint8_t NordLead1Board::readAdcValueForChannel(int ch) const {
    if (ch < 0 || ch >= ADC_COUNT) return 0;
    if (ch == ADC_PITCH_STICK) {
        // Authentic strain-gauge feedback loop with MC68331 GPT PWMB (0xFFF927)!
        // Firmware calibrates PWMB so center reads 0x84 (132).
        // When PWMB decreases, ADC increases (negative feedback to 0x105410).
        int trimOffset = int(gptPwmb_) - 0x80;
        int stickOffset = int(std::lround(pitchStickNorm_ * 110.0f));
        int val = 0x84 - trimOffset + stickOffset;
        return uint8_t(std::clamp(val, 0, 255));
    }
    return adcRaw_[size_t(ch)];
}

uint8_t NordLead1Board::readKeybedPortF() const {
    // Verified from 49-key keybed scanner @ 0x1000E2..0x10019A:
    // Active-low strobe on 0x203000:
    //   Upper contacts (first switch): bits 3,5,7,9,11,13,15 low (groups 0..6, 8 keys each)
    //   Lower contacts (second switch): bits 2,4,6,8,10,12,14 low (groups 0..6, 8 keys each)
    // Port F (0xFFFA19) returns active-low (0 = switch closed, 1 = open) — wait: let's verify polarity!
    // In 0x1001F2: ror.b #1, d0; cmp.b d1(new), d2(old); bcc $100240 (new >= old -> 0->1 or 1->0!):
    //   Wait: in 68k `cmp.b src(d1), dst(d2)` computes `dst - src = old - new`!
    //   If old=1 (open) and new=0 (closed): `1 - 0 = 1`, C=0 -> `bcc` TAKEN -> records press timestamp (`0x100240`)!
    //   If old=0 (closed) and new=1 (open): `0 - 1 = -1`, C=1 -> `bcc` NOT taken -> fires Note Off (`0x10020E`)!
    //   And in 0x1002AC (lower contact): old=1, new=0 -> `1 - 0`, C=0 -> `bcc` TAKEN -> fires Note On (`0x1002CA`)!
    //   AND look at initial state `$a60(a4)` = 0x00 or 0xFF! Wait: let's check what `$a60(a4)` starts as:
    //   0x00 initially, then after 1st scan when keys are open (0xFF), it transitions 0->1 (no Note On because `$848` is 0).
    //   YES!! Port F is ACTIVE-LOW (1 = open, 0 = closed), and bit 0 is key 7 (because of `ror.b #1`!!):
    //   Wait: `ror.b #1` puts bit 0 into bit 7, bit 1 into bit 0, bit 2 into bit 1, ...
    //   Loop starts with d4=0x01 (`add.b d4, d4` -> tests bit 0, 1, 2, 3, 4, 5, 6, 7 for d3 = 1, 2, 3, 4, 5, 6, 7, 8)!
    //   So bit `(k + 1) & 7` of Port F maps to key `group*8 + k` (k = 0..7)!
    uint8_t portF = 0xFF;
    static constexpr uint16_t kUpperMasks[7] = {
        0xFFF7, 0xFFDF, 0xFF7F, 0xFDFF, 0xF7FF, 0xDFFF, 0x7FFF
    };
    static constexpr uint16_t kLowerMasks[7] = {
        0xFFFB, 0xFFEF, 0xFFBF, 0xFEFF, 0xFBFF, 0xEFFF, 0xBFFF
    };
    for (int g = 0; g < 7; ++g) {
        if ((keybedStrobe_ & ~kUpperMasks[g]) == 0) {
            for (int k = 0; k < 8; ++k) {
                int idx = g * 8 + k;
                if (idx < int(keys_.size()) && keys_[size_t(idx)].upperClosed) {
                    portF &= uint8_t(~(1u << ((k + 1) & 7)));
                }
            }
        }
        if ((keybedStrobe_ & ~kLowerMasks[g]) == 0) {
            for (int k = 0; k < 8; ++k) {
                int idx = g * 8 + k;
                if (idx < int(keys_.size()) && keys_[size_t(idx)].lowerClosed) {
                    portF &= uint8_t(~(1u << ((k + 1) & 7)));
                }
            }
        }
    }
    return portF;
}

uint8_t NordLead1Board::memRead8(uint32_t addr) {
    addr &= 0x00FFFFFFu;

    // 512 KB Boot/OS/Table EPROM (0x000000..0x07FFFF)
    if (addr < kRomSize) {
        return rom_[addr];
    }

    // 256 KB Fast System SRAM (0x100000..0x13FFFF)
    if (addr >= 0x100000u && addr < 0x100000u + kRamSize) {
        return ram_[addr - 0x100000u];
    }

    // DSP56002 Host Interfaces (HI08)
    // DSP0 (voices 0..3): 0x201000..0x2017FF (CS0, regs at +0xE0..0xE7)
    if (addr >= 0x201000u && addr < 0x201800u) {
        return dsp_[0].hostRead(uint8_t(addr & 7u));
    }
    // DSP1 (voices 4..7): 0x200800..0x200FFF (CS1) — present only in 12-voice expansion mode
    if (addr >= 0x200800u && addr < 0x201000u) {
        return expansion12Voice_ ? dsp_[1].hostRead(uint8_t(addr & 7u)) : 0xFFu;
    }
    // DSP2 (voices 8..11): 0x200000..0x2007FF (CS2) — present only in 12-voice expansion mode
    if (addr >= 0x200000u && addr < 0x200800u) {
        return expansion12Voice_ ? dsp_[2].hostRead(uint8_t(addr & 7u)) : 0xFFu;
    }

    // Front Panel Buttons (0x202000, 0x202002, 0x202004, 0x202006 — active-low!)
    if (addr >= 0x202000u && addr < 0x202800u) {
        uint32_t inv = ~buttonMask_;
        switch (addr & 0x0Fu) {
            case 0x0: return uint8_t((inv >> 24) & 0xFFu);
            case 0x2: return uint8_t((inv >> 16) & 0xFFu);
            case 0x4: return uint8_t((inv >> 8) & 0xFFu);
            case 0x6: return uint8_t(inv & 0xFFu);
            default:  return 0xFFu;
        }
    }

    // 8-bit ADC Read (0x202800..0x202FFF)
    if (addr >= 0x202800u && addr < 0x203000u) {
        return readAdcValueForChannel(adcLatchedCh_);
    }

    // MC68331 GPT (0xFFF900..0xFFF93F)
    if (addr >= 0xFFF900u && addr < 0xFFF940u) {
        uint8_t reg = uint8_t(addr & 0x3Fu);
        if (reg == 0x06) return gptDdrGp_;
        if (reg == 0x07) {
            bool sdaOutEn = (gptDdrGp_ & 0x10u) != 0;
            bool sdaOut = (gptPortGp_ & 0x10u) != 0;
            bool sdaLine = eeprom_.readSda(sdaOutEn, sdaOut);
            uint8_t val = uint8_t(gptPortGp_ & ~0x10u);
            if (sdaLine) val |= 0x10u;
            return val;
        }
        if (reg == 0x27) return gptPwmb_;
        return 0;
    }

    // MC68331 SIM (0xFFFA00..0xFFFA7F)
    if (addr >= 0xFFFA00u && addr < 0xFFFA80u) {
        uint8_t reg = uint8_t(addr & 0x7Fu);
        if (reg == 0x04) return uint8_t(simSyncr_ >> 8);
        if (reg == 0x05) return uint8_t(simSyncr_ & 0xFFu);
        if (reg == 0x19) return readKeybedPortF(); // Port F: 49-key keybed return bus!
        if (reg == 0x21) return simSypcr_;
        if (reg == 0x22) return uint8_t(simPicr_ >> 8);
        if (reg == 0x23) return uint8_t(simPicr_ & 0xFFu);
        if (reg == 0x24) return uint8_t(simPitr_ >> 8);
        if (reg == 0x25) return uint8_t(simPitr_ & 0xFFu);
        if (reg == 0x44) return uint8_t(simCspar0_ >> 8);
        if (reg == 0x45) return uint8_t(simCspar0_ & 0xFFu);
        if (reg == 0x46) return uint8_t(simCspar1_ >> 8);
        if (reg == 0x47) return uint8_t(simCspar1_ & 0xFFu);
        if (reg >= 0x48 && reg < 0x78) {
            int idx = (reg - 0x48) >> 1;
            return (reg & 1) ? uint8_t(simCsRegs_[idx] & 0xFFu) : uint8_t(simCsRegs_[idx] >> 8);
        }
        return 0;
    }

    // MC68331 QSM / SCI MIDI UART (0xFFFC00..0xFFFC3F)
    if (addr >= 0xFFFC00u && addr < 0xFFFC40u) {
        uint8_t reg = uint8_t(addr & 0x3Fu);
        switch (reg) {
            case 0x00: return uint8_t(qsmQmcr_ >> 8);
            case 0x01: return uint8_t(qsmQmcr_ & 0xFFu);
            case 0x04: return uint8_t(qsmQilrQivr_ >> 8);
            case 0x05: return uint8_t(qsmQilrQivr_ & 0xFFu);
            case 0x08: return uint8_t(sciSccr0_ >> 8);
            case 0x09: return uint8_t(sciSccr0_ & 0xFFu);
            case 0x0A: return uint8_t(sciSccr1_ >> 8);
            case 0x0B: return uint8_t(sciSccr1_ & 0xFFu);
            case 0x0C: return uint8_t(sciScsr_ >> 8);
            case 0x0D: return uint8_t(sciScsr_ & 0xFFu);
            case 0x0E: return 0;
            case 0x0F: {
                uint8_t v = sciRxByte_;
                sciRxFull_ = false;
                sciScsr_ &= uint16_t(~0x0040u); // Clear RDRF (bit 6)
                cpuTimingDirty_ = true;
                return v;
            }
            default: return 0;
        }
    }

    return 0xFFu;
}

uint16_t NordLead1Board::memRead16(uint32_t addr) {
    addr &= 0x00FFFFFFu;
    if (addr + 1 < kRomSize) {
        return uint16_t((uint16_t(rom_[addr]) << 8) | rom_[addr + 1]);
    }
    if (addr >= 0x100000u && addr + 1 < 0x100000u + kRamSize) {
        uint32_t off = addr - 0x100000u;
        return uint16_t((uint16_t(ram_[off]) << 8) | ram_[off + 1]);
    }
    uint16_t hi = memRead8(addr);
    uint16_t lo = memRead8(addr + 1);
    return uint16_t((hi << 8) | lo);
}

uint32_t NordLead1Board::memRead32(uint32_t addr) {
    addr &= 0x00FFFFFFu;
    if (addr + 3 < kRomSize) {
        return (uint32_t(rom_[addr]) << 24) | (uint32_t(rom_[addr + 1]) << 16)
             | (uint32_t(rom_[addr + 2]) << 8) | uint32_t(rom_[addr + 3]);
    }
    if (addr >= 0x100000u && addr + 3 < 0x100000u + kRamSize) {
        uint32_t off = addr - 0x100000u;
        return (uint32_t(ram_[off]) << 24) | (uint32_t(ram_[off + 1]) << 16)
             | (uint32_t(ram_[off + 2]) << 8) | uint32_t(ram_[off + 3]);
    }
    uint32_t hi = memRead16(addr);
    uint32_t lo = memRead16(addr + 2);
    return (hi << 16) | lo;
}

void NordLead1Board::memWrite8(uint32_t addr, uint8_t val) {
    addr &= 0x00FFFFFFu;

    // 256 KB Fast System SRAM
    if (addr >= 0x100000u && addr < 0x100000u + kRamSize) {
        ram_[addr - 0x100000u] = val;
        return;
    }

    // DSP56002 Host Interfaces (HI08)
    if (addr >= 0x201000u && addr < 0x201800u) {
        dsp_[0].hostWrite(uint8_t(addr & 7u), val);
        return;
    }
    if (addr >= 0x200800u && addr < 0x201000u) {
        if (expansion12Voice_) dsp_[1].hostWrite(uint8_t(addr & 7u), val);
        return;
    }
    if (addr >= 0x200000u && addr < 0x200800u) {
        if (expansion12Voice_) dsp_[2].hostWrite(uint8_t(addr & 7u), val);
        return;
    }

    // Front Panel LED / 7-Segment Latches + ADC MUX (0x202000..0x2027FF)
    if (addr >= 0x202000u && addr < 0x202800u) {
        switch (addr & 0x0Fu) {
            case 0x8: // LED / 7-seg cathode data (active-low!)
                panelDataLatch_ = val;
                break;
            case 0xA: // ADC MUX select (1-conversion S&H pipeline)
                adcLatchedCh_ = adcSelectedCh_;
                adcSelectedCh_ = mapMuxByteToChannel(val);
                break;
            case 0xC: { // LED / 7-seg column strobe (active-low, 0x3F = blank)
                // Verified from firmware @ 0x100B2C..0x100CA6 & 0x100824:
                //   LED columns 0..5 ($AAA..$AAF) are active-HIGH (1 = LED lit)
                //   7-segment digits ($AB0..$AB1) are active-LOW (~panelDataLatch_ = segment lit)
                uint8_t segActiveHigh = uint8_t(~panelDataLatch_);
                switch (val) {
                    case 0x3E: ledCols_[0] = panelDataLatch_; break;
                    case 0x3D: ledCols_[1] = panelDataLatch_; break;
                    case 0x3B: ledCols_[2] = panelDataLatch_; break;
                    case 0x37: ledCols_[3] = panelDataLatch_; break;
                    case 0x2F: ledCols_[4] = panelDataLatch_; break;
                    case 0x1F: ledCols_[5] = panelDataLatch_; break;
                    case 0x7F: displayDigits_[0] = segActiveHigh; break; // Left digit
                    case 0xBF: displayDigits_[1] = segActiveHigh; break; // Right digit
                    case 0xFF: // Bootloader diagnostic write (0x000208)
                        displayDigits_[0] = segActiveHigh;
                        break;
                    default: // 0x3F blanking
                        break;
                }
                break;
            }
            default:
                break;
        }
        return;
    }

    // 49-key Keybed Strobe Latch (0x203000)
    if (addr >= 0x203000u && addr < 0x203800u) {
        if ((addr & 1u) == 0) keybedStrobe_ = uint16_t((uint16_t(val) << 8) | (keybedStrobe_ & 0xFFu));
        else keybedStrobe_ = uint16_t((keybedStrobe_ & 0xFF00u) | val);
        return;
    }

    // MC68331 GPT (0xFFF900..0xFFF93F)
    if (addr >= 0xFFF900u && addr < 0xFFF940u) {
        uint8_t reg = uint8_t(addr & 0x3Fu);
        if (reg == 0x06) {
            gptDdrGp_ = val;
            eeprom_.updateLines((gptDdrGp_ & 0x10u) != 0, (gptPortGp_ & 0x10u) != 0, (gptPortGp_ & 0x20u) != 0);
        } else if (reg == 0x07) {
            uint8_t prev = gptPortGp_;
            gptPortGp_ = val;
            // Bit 3 (0x08) = active-low DSP /RESET (0x10F468 clears it, waits, then writes 0x08!)
            if (!(val & 0x08u) && (prev & 0x08u)) {
                for (int i = 0; i < 3; ++i) dsp_[i].reset();
            }
            eeprom_.updateLines((gptDdrGp_ & 0x10u) != 0, (gptPortGp_ & 0x10u) != 0, (gptPortGp_ & 0x20u) != 0);
        } else if (reg == 0x27) {
            gptPwmb_ = val;
        }
        return;
    }

    // MC68331 SIM (0xFFFA00..0xFFFA7F)
    if (addr >= 0xFFFA00u && addr < 0xFFFA80u) {
        uint8_t reg = uint8_t(addr & 0x7Fu);
        if (reg == 0x04) simSyncr_ = uint16_t((uint16_t(val) << 8) | (simSyncr_ & 0xFFu));
        else if (reg == 0x05) simSyncr_ = uint16_t((simSyncr_ & 0xFF00u) | val);
        else if (reg == 0x21) simSypcr_ = val;
        if (reg == 0x22) { simPicr_ = uint16_t((uint16_t(val) << 8) | (simPicr_ & 0xFFu)); cpuTimingDirty_ = true; return; }
        if (reg == 0x23) { simPicr_ = uint16_t((simPicr_ & 0xFF00u) | val); cpuTimingDirty_ = true; return; }
        if (reg == 0x24) { simPitr_ = uint16_t((uint16_t(val) << 8) | (simPitr_ & 0xFFu)); cpuTimingDirty_ = true; return; }
        if (reg == 0x25) { simPitr_ = uint16_t((simPitr_ & 0xFF00u) | val); cpuTimingDirty_ = true; return; }
        if (reg == 0x44) simCspar0_ = uint16_t((uint16_t(val) << 8) | (simCspar0_ & 0xFFu));
        else if (reg == 0x45) simCspar0_ = uint16_t((simCspar0_ & 0xFF00u) | val);
        else if (reg == 0x46) simCspar1_ = uint16_t((uint16_t(val) << 8) | (simCspar1_ & 0xFFu));
        else if (reg == 0x47) simCspar1_ = uint16_t((simCspar1_ & 0xFF00u) | val);
        else if (reg >= 0x48 && reg < 0x78) {
            int idx = (reg - 0x48) >> 1;
            if (reg & 1) simCsRegs_[idx] = uint16_t((simCsRegs_[idx] & 0xFF00u) | val);
            else simCsRegs_[idx] = uint16_t((uint16_t(val) << 8) | (simCsRegs_[idx] & 0xFFu));
        }
        return;
    }

    // MC68331 QSM / SCI MIDI UART (0xFFFC00..0xFFFC3F)
    if (addr >= 0xFFFC00u && addr < 0xFFFC40u) {
        uint8_t reg = uint8_t(addr & 0x3Fu);
        switch (reg) {
            case 0x00: qsmQmcr_ = uint16_t((uint16_t(val) << 8) | (qsmQmcr_ & 0xFFu)); break;
            case 0x01: qsmQmcr_ = uint16_t((qsmQmcr_ & 0xFF00u) | val); break;
            case 0x04: qsmQilrQivr_ = uint16_t((uint16_t(val) << 8) | (qsmQilrQivr_ & 0xFFu)); cpuTimingDirty_ = true; break;
            case 0x05: qsmQilrQivr_ = uint16_t((qsmQilrQivr_ & 0xFF00u) | val); cpuTimingDirty_ = true; break;
            case 0x08: sciSccr0_ = uint16_t((uint16_t(val) << 8) | (sciSccr0_ & 0xFFu)); cpuTimingDirty_ = true; break;
            case 0x09: sciSccr0_ = uint16_t((sciSccr0_ & 0xFF00u) | val); cpuTimingDirty_ = true; break;
            case 0x0A: sciSccr1_ = uint16_t((uint16_t(val) << 8) | (sciSccr1_ & 0xFFu)); cpuTimingDirty_ = true; break;
            case 0x0B: sciSccr1_ = uint16_t((sciSccr1_ & 0xFF00u) | val); cpuTimingDirty_ = true; break;
            case 0x0F: { // SCDR TX byte -> MIDI Out!
                const size_t next = (midiOutHead_ + 1u) & (kMidiOutRingCap - 1u);
                if (next != midiOutTail_) {
                    midiOutRing_[midiOutHead_] = val;
                    midiOutHead_ = next;
                }
                sciScsr_ |= 0x0180u; // TDRE + TC remain ready
                break;
            }
            default: break;
        }
        return;
    }
}

void NordLead1Board::memWrite16(uint32_t addr, uint16_t val) {
    addr &= 0x00FFFFFFu;
    if (addr >= 0x100000u && addr + 1 < 0x100000u + kRamSize) {
        uint32_t off = addr - 0x100000u;
        ram_[off]     = uint8_t(val >> 8);
        ram_[off + 1] = uint8_t(val & 0xFFu);
        return;
    }
    if (addr == 0x203000u) {
        keybedStrobe_ = val;
        return;
    }
    memWrite8(addr, uint8_t(val >> 8));
    memWrite8(addr + 1, uint8_t(val & 0xFFu));
}

void NordLead1Board::memWrite32(uint32_t addr, uint32_t val) {
    addr &= 0x00FFFFFFu;
    if (addr >= 0x100000u && addr + 3 < 0x100000u + kRamSize) {
        uint32_t off = addr - 0x100000u;
        ram_[off]     = uint8_t((val >> 24) & 0xFFu);
        ram_[off + 1] = uint8_t((val >> 16) & 0xFFu);
        ram_[off + 2] = uint8_t((val >> 8) & 0xFFu);
        ram_[off + 3] = uint8_t(val & 0xFFu);
        return;
    }
    memWrite8(addr,     uint8_t((val >> 24) & 0xFFu));
    memWrite8(addr + 1, uint8_t((val >> 16) & 0xFFu));
    memWrite8(addr + 2, uint8_t((val >> 8) & 0xFFu));
    memWrite8(addr + 3, uint8_t(val & 0xFFu));
}

uint8_t  NordLead1Board::busRead8(void* ctx, uint32_t addr) { return static_cast<NordLead1Board*>(ctx)->memRead8(addr); }
uint16_t NordLead1Board::busRead16(void* ctx, uint32_t addr) { return static_cast<NordLead1Board*>(ctx)->memRead16(addr); }
uint32_t NordLead1Board::busRead32(void* ctx, uint32_t addr) { return static_cast<NordLead1Board*>(ctx)->memRead32(addr); }
void     NordLead1Board::busWrite8(void* ctx, uint32_t addr, uint8_t val) { static_cast<NordLead1Board*>(ctx)->memWrite8(addr, val); }
void     NordLead1Board::busWrite16(void* ctx, uint32_t addr, uint16_t val) { static_cast<NordLead1Board*>(ctx)->memWrite16(addr, val); }
void     NordLead1Board::busWrite32(void* ctx, uint32_t addr, uint32_t val) { static_cast<NordLead1Board*>(ctx)->memWrite32(addr, val); }

void NordLead1Board::tickPit4096() {
    if (pendingKeyTravelCount_ <= 0)
        return;
    for (auto& k : keys_) {
        if (!k.down || !k.upperClosed || k.lowerClosed)
            continue;
        if (k.delayTicks > 0) {
            --k.delayTicks;
            continue;
        }
        k.lowerClosed = true;
        --pendingKeyTravelCount_;
    }
}

void NordLead1Board::tickMidiUart(int cpuCycles) {
    // Deliver bytes smoothly whenever SCI receiver is enabled (SCCR1 bit 2 = RE)
    if (!(sciSccr1_ & 0x0004u)) return;
    const uint32_t scbr = sciSccr0_ & 0x1FFFu;
    if (scbr == 0u) return;

    const double cyclesPerMidiByte = 320.0 * double(scbr);
    midiRxCyclesAccum_ = std::min(midiRxCyclesAccum_ + double(cpuCycles), cyclesPerMidiByte * 2.0);

    if (!sciRxFull_ && midiInHead_ != midiInTail_ && midiRxCyclesAccum_ >= cyclesPerMidiByte) {
        midiRxCyclesAccum_ -= cyclesPerMidiByte;
        if (midiRxCyclesAccum_ > cyclesPerMidiByte) midiRxCyclesAccum_ = 0.0;
        sciRxByte_ = midiInRing_[midiInTail_];
        midiInTail_ = (midiInTail_ + 1u) & (kMidiInRingCap - 1u);
        sciRxFull_ = true;
        sciScsr_ |= 0x0040u; // RDRF (bit 6)
    }

    if (sciRxFull_ && (sciSccr1_ & 0x0020u)) {
        uint8_t sciLevel = uint8_t((qsmQilrQivr_ >> 8) & 7u);
        uint8_t sciVec = uint8_t(qsmQilrQivr_ & 0xFEu);
        if (sciLevel > 0)
            cpu_.requestInterrupt(sciLevel, sciVec);
    }
}

void NordLead1Board::stepCpuCycles(double cyclesToRun) {
    cpuCycleAccum_ += cyclesToRun;
    constexpr double cyclesPerKeybed = kCpuClockHz / kPitRateHz; // 4096.0 cycles @ 16.777216 MHz

    while (cpuCycleAccum_ >= 1.0) {
        cpuTimingDirty_ = false;
        int eventLimit = 0x3FFFFFFF;
        if (pendingKeyTravelCount_ > 0) {
            const int remKey = int(std::ceil(cyclesPerKeybed - pitCycleAccum_));
            const int distKey = (remKey > 1) ? remKey : 1;
            eventLimit = std::min(eventLimit, distKey);
        }
        const uint32_t pitm0 = simPitr_ & 0xFFu;
        if (pitm0 != 0u) {
            const double cpp0 = double(pitm0) * ((simPitr_ & 0x0100u) ? 512.0 : 1.0) * 2048.0;
            const int remPit = int(std::ceil(cpp0 - pitIrqCycleAccum_));
            const int distPit = (remPit > 1) ? remPit : 1;
            eventLimit = std::min(eventLimit, distPit);
        }
        const bool sciRxOn = ((sciSccr1_ & 0x0004u) != 0u) && ((sciSccr0_ & 0x1FFFu) != 0u);
        if (sciRxOn && sciRxFull_ && (sciSccr1_ & 0x0020u) != 0u)
            eventLimit = 1;
        if (sciRxOn && !sciRxFull_ && midiInHead_ != midiInTail_) {
            const double cpmb = 320.0 * double(sciSccr0_ & 0x1FFFu);
            int distMidi = 1;
            if (midiRxCyclesAccum_ < cpmb) {
                const int remMidi = int(std::ceil(cpmb - midiRxCyclesAccum_));
                distMidi = (remMidi > 1) ? remMidi : 1;
            }
            eventLimit = std::min(eventLimit, distMidi);
        }
        const int burst = std::min(int(cpuCycleAccum_), eventLimit);
        int c = 0;
        if (burst > 1) c = cpu_.stepBatch(burst, &cpuTimingDirty_);
        if (burst <= 1) c = cpu_.step();
        cpuCycleAccum_ -= double(c);
        pitCycleAccum_ += double(c);
        if ((sciSccr1_ & 0x0004u) != 0u)
            tickMidiUart(c);
        while (pitCycleAccum_ >= cyclesPerKeybed) {
            pitCycleAccum_ -= cyclesPerKeybed;
            tickPit4096();
        }
        const uint32_t pitm = simPitr_ & 0xFFu;
        if (pitm == 0u) {
            pitIrqCycleAccum_ = 0.0;
            continue;
        }
        const double cyclesPerPit = double(pitm) * ((simPitr_ & 0x0100u) ? 512.0 : 1.0) * 2048.0;
        pitIrqCycleAccum_ += double(c);
        while (pitIrqCycleAccum_ >= cyclesPerPit) {
            pitIrqCycleAccum_ -= cyclesPerPit;
            const uint8_t pitLevel = uint8_t((simPicr_ >> 8) & 7u);
            const uint8_t pitVec = uint8_t(simPicr_ & 0xFFu);
            if (pitLevel > 0)
                cpu_.requestInterrupt(pitLevel, pitVec);
        }
    }
}

void NordLead1Board::stepDspChainHalfSample(int32_t& outSample24) {
    // Max DSP steps per half-sample (actual Lead 1 loop is ~250 instructions per full stereo pair)
    constexpr int kMaxHalfSteps = 420;

    if (expansion12Voice_) {
        // 12-Voice SSI Daisy-Chain: DSP2 (Master FINAL) -> DSP1 (CHAIN) -> DSP0 (CHAIN) -> DAC!
        int32_t s2 = 0, s1 = 0, s0 = 0;
        if (dsp_[2].isRunning()) {
            dsp_[2].setSsiTxReady(true);
            dsp_[2].runUntilSsiTx(kMaxHalfSteps, s2);
        }
        if (dsp_[1].isRunning()) {
            dsp_[1].setSsiRx(s2);
            dsp_[1].setSsiTxReady(true);
            dsp_[1].runUntilSsiTx(kMaxHalfSteps, s1);
        } else {
            s1 = s2;
        }
        if (dsp_[0].isRunning()) {
            dsp_[0].setSsiRx(s1);
            dsp_[0].setSsiTxReady(true);
            dsp_[0].runUntilSsiTx(kMaxHalfSteps, s0);
        } else {
            s0 = s1;
        }
        outSample24 = s0;
    } else {
        // 4-Voice Stock Mode: DSP0 runs FINAL image directly into Stereo DAC
        int32_t s0 = 0;
        if (dsp_[0].isRunning()) {
            dsp_[0].setSsiTxReady(true);
            dsp_[0].runUntilSsiTx(kMaxHalfSteps, s0);
        }
        outSample24 = s0;
    }
}

void NordLead1Board::stepNativeSample(int32_t& outLeft24, int32_t& outRight24) {
    if (!romLoaded_) {
        outLeft24 = outRight24 = 0;
        return;
    }

    const uint32_t frameIdx = cpuSubCounter_++;
    if ((frameIdx & 3u) != 0u) {
        outLeft24 = nativeBatchL_[frameIdx & 3u];
        outRight24 = nativeBatchR_[frameIdx & 3u];
        return;
    }

    // Advance MC68331 in batches of 4 native DSP samples (24,576 Hz = 6x finer than 4096 Hz PIT)
    const double cpuCyclesPerBatch = (kCpuClockHz / nativeDspRateHz_) * 4.0;
    stepCpuCycles(cpuCyclesPerBatch);

    static constexpr uint32_t kHeartbeatSlot[3] = { 0u, 10u, 21u };
    const uint32_t block32 = (frameIdx >> 2) & 31u;
    int chip = 0;
    while (chip < 3) {
        dspRunBlock_[chip] = !dsp_[chip].canSkipWhenIdle()
                          || (dsp_[chip].idleHoldoffSamples() > 0u)
                          || (block32 == kHeartbeatSlot[chip]);
        ++chip;
    }

    constexpr int kMaxHalfSteps = 420;
    const int masterIdx = expansion12Voice_ ? 2 : 0;
    const bool stereoMode = (dsp_[masterIdx].readP(0x0057) == 0x08CE2Fu);
    const int halfCount = stereoMode ? 8 : 4;

    auto runMasterBatch4 = [&](int idx, int32_t outHalf[8]) {
        auto& d = dsp_[idx];
        if (!d.isRunning()) {
            std::memset(outHalf, 0, sizeof(int32_t) * 8);
            return;
        }
        if (!dspRunBlock_[idx]) {
            int s = 0;
            while (s < 4) {
                outHalf[s * 2] = dspIdleL_[idx];
                outHalf[s * 2 + 1] = dspIdleR_[idx];
                ++s;
            }
            return;
        }
        int32_t rawOut[8]{};
        d.runHalfSampleBatch(kMaxHalfSteps, nullptr, rawOut, halfCount);
        const bool active = d.hasActiveVoices();
        int s = 0;
        while (s < 4) {
            const int32_t outL = stereoMode ? rawOut[s * 2] : rawOut[s];
            const int32_t outR = stereoMode ? rawOut[s * 2 + 1] : outL;
            outHalf[s * 2] = outL;
            outHalf[s * 2 + 1] = outR;
            const bool changed = active || outL != dspIdleL_[idx] || outR != dspIdleR_[idx];
            if (changed) {
                dspIdleL_[idx] = outL;
                dspIdleR_[idx] = outR;
                d.resetIdleHoldoff();
            }
            if (!changed)
                d.decrementIdleHoldoff();
            ++s;
        }
    };

    auto runChainBatch4 = [&](int idx, const int32_t inHalf[8], int32_t outHalf[8]) {
        auto& d = dsp_[idx];
        if (!d.isRunning() || !dspRunBlock_[idx]) {
            std::memcpy(outHalf, inHalf, sizeof(int32_t) * 8);
            return;
        }
        int32_t rxBuf[8]{};
        if (stereoMode) std::memcpy(rxBuf, inHalf, sizeof(int32_t) * 8);
        if (!stereoMode) {
            int s = 0;
            while (s < 4) {
                rxBuf[s] = inHalf[s * 2];
                ++s;
            }
        }
        int32_t rawOut[8]{};
        d.runHalfSampleBatch(kMaxHalfSteps, rxBuf, rawOut, halfCount);
        const bool active = d.hasActiveVoices();
        int s = 0;
        while (s < 4) {
            const int32_t inL = inHalf[s * 2];
            const int32_t inR = inHalf[s * 2 + 1];
            const int32_t outL = stereoMode ? rawOut[s * 2] : rawOut[s];
            const int32_t outR = stereoMode ? rawOut[s * 2 + 1] : outL;
            outHalf[s * 2] = outL;
            outHalf[s * 2 + 1] = outR;
            const bool changed = active || outL != inL || outR != inR;
            if (changed)
                d.resetIdleHoldoff();
            if (!changed)
                d.decrementIdleHoldoff();
            ++s;
        }
    };

    int32_t finalHalf[8]{};
    if (!expansion12Voice_) {
        runMasterBatch4(0, finalHalf);
    }
    if (expansion12Voice_) {
        int32_t s2Half[8]{};
        int32_t s1Half[8]{};
        runMasterBatch4(2, s2Half);
        runChainBatch4(1, s2Half, s1Half);
        runChainBatch4(0, s1Half, finalHalf);
    }
    int s = 0;
    while (s < 4) {
        nativeBatchL_[s] = finalHalf[s * 2];
        nativeBatchR_[s] = finalHalf[s * 2 + 1];
        ++s;
    }
    outLeft24 = nativeBatchL_[0];
    outRight24 = nativeBatchR_[0];
}

void NordLead1Board::advanceMs(double ms) {
    if (!romLoaded_ || ms <= 0.0) return;
    int nativeSamples = int(std::llround(ms * 0.001 * nativeDspRateHz_));
    int32_t l = 0, r = 0;
    for (int i = 0; i < nativeSamples; ++i) {
        stepNativeSample(l, r);
    }
}

void NordLead1Board::fastBoot() {
    if (!romLoaded_) return;
    // Phase 1: Run full cycle-accurate CPU + DSP boot for 250 ms so all DSP56002 chips
    // finish HI08 boot mode (or probe timeout in 4V mode) and initialize HCR/HCIE, SSI, R0-R7, and M0-M7.
    advanceMs(250.0);

    // Phase 2: Advance MC68331 + 4096 Hz PIT through the ~5.3s Pitch Stick auto-zero
    // calibration & power-on splash ("[2.7]" -> "[ E]" -> "[ 1]"), stepping DSPs at 1/16 rate
    // (all HI08 Host Commands from the CPU still execute immediately on CVR write).
    const double cpuCyclesPerNativeSample = kCpuClockHz / nativeDspRateHz_;
    const int maxSamples = int(std::llround(6.0 * nativeDspRateHz_));
    int readyCount = 0;
    for (int i = 0; i < maxSamples; ++i) {
        stepCpuCycles(cpuCyclesPerNativeSample);
        if ((i & 15) == 0) {
            int32_t dummy = 0;
            stepDspChainHalfSample(dummy);
        }
        // Check every ~20 ms if display has settled to a valid program number (not blank, "2.7", or " E")
        if ((i & 2047) == 2047) {
            std::string d = getDisplayText();
            bool stillBooting = (d == "  " || d == "2.7" || d == " E" || d == "E " || d.find('?') != std::string::npos);
            if (!stillBooting) {
                readyCount++;
                if (readyCount >= 4) break;
            } else {
                readyCount = 0;
            }
        }
    }

    // Phase 3: Run 40 ms of full-rate cycle-accurate DSP + CPU to settle audio & filter state
    advanceMs(40.0);
}

void NordLead1Board::renderAudio(float* outLeft, float* outRight, int numFrames) {
    if (numFrames <= 0) return;
    if (!romLoaded_) {
        if (outLeft) std::memset(outLeft, 0, sizeof(float) * size_t(numFrames));
        if (outRight) std::memset(outRight, 0, sizeof(float) * size_t(numFrames));
        return;
    }

    // Scale 24-bit signed DAC output [-8388608, +8388607] -> float [-1, +1]
    constexpr float kInv24 = 1.0f / 8388608.0f;
    // Gentle SR-invariant 5 Hz DC blocker to remove the 0x000555 DAC anti-mute bias (~0.00016)
    const float dcR = float(std::exp(-31.4159265358979323846 / hostSampleRate_));

    const double stepRatio = nativeDspRateHz_ / hostSampleRate_;
    const bool useRecon = reconActive_;
    ReconSection localRecon[kReconSections];
    if (useRecon) std::memcpy(localRecon, recon_, sizeof(localRecon));

    for (int i = 0; i < numFrames; ++i) {
        resamplePhase_ += stepRatio;
        while (resamplePhase_ >= 1.0) {
            resamplePhase_ -= 1.0;
            int32_t l24 = 0, r24 = 0;
            stepNativeSample(l24, r24);
            float nl = float(l24) * kInv24;
            float nr = float(r24) * kInv24;
            if (useRecon) {
                const bool sameConst = (l24 == reconPrevL24_ && r24 == reconPrevR24_);
                if (!sameConst) {
                    reconPrevL24_ = l24;
                    reconPrevR24_ = r24;
                    reconConstRun_ = 0;
                    reconSettled_ = false;
                }
                if (sameConst && reconSettled_) {
                    nl = reconSettledL_;
                    nr = reconSettledR_;
                }
                if (!sameConst || !reconSettled_) {
                    if (l24 == r24 && reconMonoSynced_) {
                        double dm = double(nl);
                        int s = 0;
                        while (s < kReconSections) {
                            dm = localRecon[s].processMono(dm);
                            ++s;
                        }
                        nl = nr = float(dm);
                    }
                    if (!(l24 == r24 && reconMonoSynced_)) {
                        if (reconMonoSynced_) {
                            int s = 0;
                            while (s < kReconSections) {
                                localRecon[s].z1[1] = localRecon[s].z1[0];
                                localRecon[s].z2[1] = localRecon[s].z2[0];
                                ++s;
                            }
                            reconMonoSynced_ = false;
                        }
#if defined(NL1_HAS_SSE2)
                        __m128d xy = _mm_set_pd(double(nr), double(nl));
                        int s = 0;
                        while (s < kReconSections) {
                            auto& sec = localRecon[s];
                            const __m128d b0 = _mm_set1_pd(sec.b0);
                            const __m128d b1 = _mm_set1_pd(sec.b1);
                            const __m128d b2 = _mm_set1_pd(sec.b2);
                            const __m128d a1 = _mm_set1_pd(sec.a1);
                            const __m128d a2 = _mm_set1_pd(sec.a2);
                            const __m128d z1 = _mm_loadu_pd(sec.z1);
                            const __m128d z2 = _mm_loadu_pd(sec.z2);
                            const __m128d y = _mm_add_pd(_mm_mul_pd(b0, xy), z1);
                            const __m128d nz1 = _mm_add_pd(_mm_sub_pd(_mm_mul_pd(b1, xy), _mm_mul_pd(a1, y)), z2);
                            const __m128d nz2 = _mm_sub_pd(_mm_mul_pd(b2, xy), _mm_mul_pd(a2, y));
                            _mm_storeu_pd(sec.z1, nz1);
                            _mm_storeu_pd(sec.z2, nz2);
                            xy = y;
                            ++s;
                        }
                        alignas(16) double outPair[2];
                        _mm_store_pd(outPair, xy);
                        nl = float(outPair[0]);
                        nr = float(outPair[1]);
#else
                        double dl = double(nl), dr = double(nr);
                        int s = 0;
                        while (s < kReconSections) {
                            auto& sec = localRecon[s];
                            const double yl = sec.b0 * dl + sec.z1[0];
                            sec.z1[0] = sec.b1 * dl - sec.a1 * yl + sec.z2[0];
                            sec.z2[0] = sec.b2 * dl - sec.a2 * yl;
                            dl = yl;
                            const double yr = sec.b0 * dr + sec.z1[1];
                            sec.z1[1] = sec.b1 * dr - sec.a1 * yr + sec.z2[1];
                            sec.z2[1] = sec.b2 * dr - sec.a2 * yr;
                            dr = yr;
                            ++s;
                        }
                        nl = float(dl);
                        nr = float(dr);
#endif
                    }
                    if (sameConst) {
                        ++reconConstRun_;
                        if (reconConstRun_ >= 256u
                            && std::fabs(nl - reconSettledL_) <= 1e-12f
                            && std::fabs(nr - reconSettledR_) <= 1e-12f) {
                            reconSettled_ = true;
                            if (l24 == r24)
                                reconMonoSynced_ = true;
                        }
                    }
                    reconSettledL_ = nl;
                    reconSettledR_ = nr;
                }
            }
            histL_[0] = histL_[1]; histL_[1] = histL_[2]; histL_[2] = histL_[3];
            histL_[3] = nl;
            histR_[0] = histR_[1]; histR_[1] = histR_[2]; histR_[2] = histR_[3];
            histR_[3] = nr;
        }

        // 4-point cubic Hermite interpolation
        const float t = float(resamplePhase_);
        auto hermite = [](const float y[4], float x) -> float {
            float c0 = y[1];
            float c1 = 0.5f * (y[2] - y[0]);
            float c2 = y[0] - 2.5f * y[1] + 2.0f * y[2] - 0.5f * y[3];
            float c3 = 0.5f * (y[3] - y[0]) + 1.5f * (y[1] - y[2]);
            return ((c3 * x + c2) * x + c1) * x + c0;
        };

        float sl = hermite(histL_, t);
        float sr = hermite(histR_, t);

        // Strip DC bias (with denormal flush)
        float yl = sl - dcX1L_ + dcR * dcY1L_;
        if (yl > -1e-20f && yl < 1e-20f) yl = 0.0f;
        dcX1L_ = sl; dcY1L_ = yl;
        float yr = sr - dcX1R_ + dcR * dcY1R_;
        if (yr > -1e-20f && yr < 1e-20f) yr = 0.0f;
        dcX1R_ = sr; dcY1R_ = yr;

        if (outLeft)  outLeft[i]  = yl;
        if (outRight) outRight[i] = yr;
    }

    if (useRecon) {
        if (!reconSettled_) {
            int s = 0;
            while (s < kReconSections) {
                localRecon[s].flushDenormals(!reconMonoSynced_);
                ++s;
            }
        }
        std::memcpy(recon_, localRecon, sizeof(localRecon));
    }
}

void NordLead1Board::sendMidiByte(uint8_t byte) {
    const size_t next = (midiInHead_ + 1u) & (kMidiInRingCap - 1u);
    if (next != midiInTail_) {
        midiInRing_[midiInHead_] = byte;
        midiInHead_ = next;
    }
}

void NordLead1Board::sendMidiMessage(const uint8_t* bytes, size_t len) {
    if (!bytes) return;
    for (size_t i = 0; i < len; ++i) sendMidiByte(bytes[i]);
}

void NordLead1Board::sendMidiNoteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
    uint8_t msg[3] = { uint8_t(0x90u | (channel & 0x0Fu)), uint8_t(note & 0x7Fu), uint8_t(velocity & 0x7Fu) };
    sendMidiMessage(msg, 3);
}

void NordLead1Board::sendMidiNoteOff(uint8_t channel, uint8_t note, uint8_t velocity) {
    uint8_t msg[3] = { uint8_t(0x80u | (channel & 0x0Fu)), uint8_t(note & 0x7Fu), uint8_t(velocity & 0x7Fu) };
    sendMidiMessage(msg, 3);
}

void NordLead1Board::sendMidiCC(uint8_t channel, uint8_t cc, uint8_t value) {
    uint8_t msg[3] = { uint8_t(0xB0u | (channel & 0x0Fu)), uint8_t(cc & 0x7Fu), uint8_t(value & 0x7Fu) };
    sendMidiMessage(msg, 3);
}

void NordLead1Board::sendMidiProgramChange(uint8_t channel, uint8_t program) {
    uint8_t msg[2] = { uint8_t(0xC0u | (channel & 0x0Fu)), uint8_t(program & 0x7Fu) };
    sendMidiMessage(msg, 2);
}

void NordLead1Board::sendMidiPitchBend(uint8_t channel, int16_t bend14) {
    int v = std::clamp(int(bend14) + 8192, 0, 16383);
    uint8_t msg[3] = { uint8_t(0xE0u | (channel & 0x0Fu)), uint8_t(v & 0x7Fu), uint8_t((v >> 7) & 0x7Fu) };
    sendMidiMessage(msg, 3);
}

bool NordLead1Board::popMidiOutByte(uint8_t& outByte) {
    if (midiOutHead_ == midiOutTail_) return false;
    outByte = midiOutRing_[midiOutTail_];
    midiOutTail_ = (midiOutTail_ + 1u) & (kMidiOutRingCap - 1u);
    return true;
}

void NordLead1Board::setButton(int bitIndex, bool pressed) {
    if (bitIndex < 0 || bitIndex >= 32) return;
    if (pressed) buttonMask_ |= (1u << bitIndex);
    else buttonMask_ &= ~(1u << bitIndex);
}

bool NordLead1Board::getButton(int bitIndex) const {
    if (bitIndex < 0 || bitIndex >= 32) return false;
    return (buttonMask_ & (1u << bitIndex)) != 0;
}

void NordLead1Board::setAdcChannel(int ch, uint8_t val8) {
    if (ch < 0 || ch >= ADC_COUNT) return;
    adcRaw_[size_t(ch)] = val8;
}

uint8_t NordLead1Board::getAdcChannel(int ch) const {
    if (ch < 0 || ch >= ADC_COUNT) return 0;
    return adcRaw_[size_t(ch)];
}

void NordLead1Board::setKnobNorm(int ch, float norm01) {
    float c = std::clamp(norm01, 0.0f, 1.0f);
    setAdcChannel(ch, uint8_t(std::lround(c * 255.0f)));
}

void NordLead1Board::setPitchStick(float normMinus1ToPlus1) {
    pitchStickNorm_ = std::clamp(normMinus1ToPlus1, -1.0f, 1.0f);
}

void NordLead1Board::setModWheel(float norm01) {
    setKnobNorm(ADC_MOD_WHEEL, norm01);
}

void NordLead1Board::setKeybedKey(int keyIndex, bool down, uint8_t velocity) {
    if (keyIndex < 0 || keyIndex >= int(keys_.size())) return;
    auto& k = keys_[size_t(keyIndex)];
    if (down && !k.down) {
        k.down = true;
        k.upperClosed = true;
        k.lowerClosed = false;
        // Convert MIDI velocity (1..127) to hardware dual-contact travel ticks @ 4096 Hz
        int vel = std::clamp(int(velocity), 1, 127);
        k.delayTicks = std::max(2, int(std::lround((127 - vel) * 0.9)));
        ++pendingKeyTravelCount_;
        return;
    }
    if (!down) {
        if (k.down && k.upperClosed && !k.lowerClosed && pendingKeyTravelCount_ > 0)
            --pendingKeyTravelCount_;
        k.down = false;
        k.upperClosed = false;
        k.lowerClosed = false;
        k.delayTicks = 0;
    }
}

void NordLead1Board::formatDisplayText(char out[8]) const noexcept {
    auto emitDigit = [](uint8_t raw, char* dst) noexcept -> size_t {
        const bool dp = (raw & 0x01u) != 0;
        char c = '?';
        switch (raw & 0xFEu) {
            case 0x00: c = ' '; break;
            case 0xFC: c = '0'; break;
            case 0x60: c = '1'; break;
            case 0xDA: c = '2'; break;
            case 0xF2: c = '3'; break;
            case 0x66: c = '4'; break;
            case 0xB6: c = '5'; break;
            case 0xBE: c = '6'; break;
            case 0xE0: c = '7'; break;
            case 0xFE: c = '8'; break;
            case 0xE6: c = '9'; break;
            case 0xEE: c = 'A'; break;
            case 0x3E: c = 'b'; break;
            case 0x9C: c = 'C'; break;
            case 0x1A: c = 'c'; break;
            case 0x7A: c = 'd'; break;
            case 0x9E: c = 'E'; break;
            case 0x8E: c = 'F'; break;
            case 0xCE: c = 'P'; break;
            case 0x0A: c = 'r'; break;
            case 0x3A: c = 'o'; break;
            case 0x2A: c = 'n'; break;
            case 0x7C: c = 'U'; break;
            case 0x38: c = 'u'; break;
            case 0x6E: c = 'H'; break;
            case 0x2E: c = 'h'; break;
            case 0x1C: c = 'L'; break;
            case 0x02: c = '-'; break;
            case 0x1E: c = 't'; break;
            case 0xBC: c = 'G'; break;
            default:   c = '?'; break;
        }
        dst[0] = c;
        if (!dp)
            return 1;
        dst[1] = '.';
        return 2;
    };
    size_t len = emitDigit(displayDigits_[0], out);
    len += emitDigit(displayDigits_[1], out + len);
    out[len] = '\0';
}

std::string NordLead1Board::getDisplayText() const {
    char buf[8]{};
    formatDisplayText(buf);
    return std::string(buf);
}

bool NordLead1Board::getLogicalLed(int logicalIdx) const {
    // Exact inverse of firmware LED packer @ 0x100B2C..0x100CA6!
    // Each entry: { col (0..5), bit (0..7) } for logical index 0x00..0x30 (0..48)
    struct LedPos { int8_t col; int8_t bit; };
    static constexpr LedPos kMap[49] = {
        {0, 0}, // 0x00 Osc2 Octave Detent
        {2, 7}, // 0x01 Velocity / Morph Active
        {1, 4}, // 0x02 Manual Mode
        {2, 6}, // 0x03 LFO1 Wave Tri
        {1, 6}, // 0x04 LFO1 Wave Saw
        {0, 6}, // 0x05 LFO1 Wave S&H
        {1, 5}, // 0x06 LFO1 Dest Osc1+2
        {0, 5}, // 0x07 LFO1 Dest Osc2
        {5, 6}, // 0x08 LFO1 Dest Filter
        {4, 6}, // 0x09 LFO1 Dest Pulse Width
        {0, 4}, // 0x0A LFO2/Arp Osc1+2
        {5, 2}, // 0x0B LFO2/Arp Amp
        {4, 2}, // 0x0C LFO2/Arp Up
        {3, 2}, // 0x0D LFO2/Arp Down
        {1, 7}, // 0x0E Mod Env Dest Osc2
        {0, 7}, // 0x0F Mod Env Dest FM Amt
        {3, 7}, // 0x10 Slot A
        {4, 7}, // 0x11 Slot B
        {5, 7}, // 0x12 Slot C
        {5, 5}, // 0x13 Slot D
        {4, 5}, // 0x14 Unison
        {3, 4}, // 0x15 Voice Mode Mono
        {3, 5}, // 0x16 Voice Mode Legato
        {2, 5}, // 0x17 Voice Mode Poly
        {2, 4}, // 0x18 Auto Portamento
        {0, 3}, // 0x19 Octave -2
        {1, 3}, // 0x1A Octave -1
        {2, 3}, // 0x1B Octave 0
        {3, 3}, // 0x1C Octave +1
        {3, 0}, // 0x1D Octave +2
        {5, 3}, // 0x1E Mod Wheel Dest Filter
        {4, 3}, // 0x1F Mod Wheel Dest FM Amt
        {5, 4}, // 0x20 Mod Wheel Dest Osc2
        {4, 4}, // 0x21 Mod Wheel Dest LFO1
        {2, 2}, // 0x22 Osc1 Wave Tri
        {1, 2}, // 0x23 Osc1 Wave Saw
        {0, 2}, // 0x24 Osc1 Wave Pulse
        {-1,-1},// 0x25 (unused)
        {2, 1}, // 0x26 Osc2 Wave Tri
        {1, 1}, // 0x27 Osc2 Wave Saw
        {3, 6}, // 0x28 Osc2 Wave Pulse
        {3, 1}, // 0x29 Osc2 Wave Noise
        {4, 1}, // 0x2A Osc2 Kbd Track
        {5, 1}, // 0x2B Osc Sync
        {2, 0}, // 0x2C Filter LP 12 dB
        {1, 0}, // 0x2D Filter LP 24 dB
        {0, 1}, // 0x2E Filter HP 24 dB
        {5, 0}, // 0x2F Filter Velocity
        {4, 0}, // 0x30 Filter Kbd Track
    };
    if (logicalIdx < 0 || logicalIdx >= 49) return false;
    const auto p = kMap[logicalIdx];
    if (p.col < 0) return false;
    return (ledCols_[p.col] & (1u << p.bit)) != 0;
}

uint8_t NordLead1Board::readRam8(uint32_t addr) const {
    if (addr >= 0x100000u && addr < 0x100000u + kRamSize) {
        return ram_[addr - 0x100000u];
    }
    return 0;
}

uint16_t NordLead1Board::readRam16(uint32_t addr) const {
    return uint16_t((uint16_t(readRam8(addr)) << 8) | readRam8(addr + 1));
}

uint32_t NordLead1Board::readRam32(uint32_t addr) const {
    return (uint32_t(readRam16(addr)) << 16) | uint32_t(readRam16(addr + 2));
}

} // namespace nl1
