#include "Dsp56002.h"
#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(_MSC_VER)
#define NL1_FORCEINLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define NL1_FORCEINLINE __attribute__((always_inline)) inline
#else
#define NL1_FORCEINLINE inline
#endif

#if defined(__GNUC__) || defined(__clang__)
#define NL1_LIKELY(x)   __builtin_expect(!!(x), 1)
#define NL1_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define NL1_LIKELY(x)   (x)
#define NL1_UNLIKELY(x) (x)
#endif

namespace nl1 {

Dsp56002::Dsp56002()
    : pMem_(kMemSize, 0), xMem_(kMemSize, 0), yMem_(kMemSize, 0) {
    pPtr_ = pMem_.data();
    xPtr_ = xMem_.data();
    yPtr_ = yMem_.data();
    reset();
}

Dsp56002::Dsp56002(const Dsp56002& other)
    : a_(other.a_), b_(other.b_), linearMask_(other.linearMask_),
      pc_(other.pc_), sr_(other.sr_), omr_(other.omr_), la_(other.la_), lc_(other.lc_), sp_(other.sp_),
      pMem_(other.pMem_), xMem_(other.xMem_), yMem_(other.yMem_),
      icr_(other.icr_), cvr_(other.cvr_), ivr_(other.ivr_), txH_(other.txH_), txM_(other.txM_), txL_(other.txL_),
      hrx_(other.hrx_), htx_(other.htx_), hrdf_(other.hrdf_), htde_(other.htde_), rxdf_(other.rxdf_), txde_(other.txde_), hcr_(other.hcr_),
      bootMode_(other.bootMode_), running_(other.running_), bootAddr_(other.bootAddr_),
      pbc_(other.pbc_), pcc_(other.pcc_), pcddr_(other.pcddr_), pcd_(other.pcd_),
      ssiCra_(other.ssiCra_), ssiCrb_(other.ssiCrb_), sciScr_(other.sciScr_), sciSccr_(other.sciSccr_), sciStx_(other.sciStx_),
      pctl_(other.pctl_), bcr_(other.bcr_), ipr_(other.ipr_),
      ssiRxData_(other.ssiRxData_), ssiTxData_(other.ssiTxData_), ssiRxFull_(other.ssiRxFull_), ssiTxEmpty_(other.ssiTxEmpty_), ssiTxWritten_(other.ssiTxWritten_),
      repActive_(other.repActive_), repCount_(other.repCount_), repPc_(other.repPc_),
      totalInstructions_(other.totalInstructions_), hostCmdCount_(other.hostCmdCount_),
      unknownOpCount_(other.unknownOpCount_), lastUnknownOp_(other.lastUnknownOp_), lastUnknownPc_(other.lastUnknownPc_),
      idleHoldoff_(other.idleHoldoff_) {
    std::memcpy(xy_, other.xy_, sizeof(xy_));
    std::memcpy(r_, other.r_, sizeof(r_));
    std::memcpy(n_, other.n_, sizeof(n_));
    std::memcpy(m_, other.m_, sizeof(m_));
    std::memcpy(mMask_, other.mMask_, sizeof(mMask_));
    std::memcpy(mSize_, other.mSize_, sizeof(mSize_));
    std::memcpy(ssh_, other.ssh_, sizeof(ssh_));
    std::memcpy(ssl_, other.ssl_, sizeof(ssl_));
    std::memcpy(dec_, other.dec_, sizeof(dec_));
    handlersBound_ = false;
    pPtr_ = pMem_.data();
    xPtr_ = xMem_.data();
    yPtr_ = yMem_.data();
}

Dsp56002& Dsp56002::operator=(const Dsp56002& other) {
    if (this != &other) {
        a_ = other.a_; b_ = other.b_; linearMask_ = other.linearMask_;
        std::memcpy(xy_, other.xy_, sizeof(xy_));
        pc_ = other.pc_; sr_ = other.sr_; omr_ = other.omr_; la_ = other.la_; lc_ = other.lc_; sp_ = other.sp_;
        std::memcpy(xy_, other.xy_, sizeof(xy_));
    std::memcpy(r_, other.r_, sizeof(r_));
        std::memcpy(n_, other.n_, sizeof(n_));
        std::memcpy(m_, other.m_, sizeof(m_));
        std::memcpy(mMask_, other.mMask_, sizeof(mMask_));
        std::memcpy(mSize_, other.mSize_, sizeof(mSize_));
        std::memcpy(ssh_, other.ssh_, sizeof(ssh_));
        std::memcpy(ssl_, other.ssl_, sizeof(ssl_));
        std::memcpy(dec_, other.dec_, sizeof(dec_));
        handlersBound_ = false;
        pMem_ = other.pMem_; xMem_ = other.xMem_; yMem_ = other.yMem_;
        pPtr_ = pMem_.data(); xPtr_ = xMem_.data(); yPtr_ = yMem_.data();
        icr_ = other.icr_; cvr_ = other.cvr_; ivr_ = other.ivr_;
        txH_ = other.txH_; txM_ = other.txM_; txL_ = other.txL_;
        hrx_ = other.hrx_; htx_ = other.htx_; hrdf_ = other.hrdf_; htde_ = other.htde_;
        rxdf_ = other.rxdf_; txde_ = other.txde_; hcr_ = other.hcr_;
        bootMode_ = other.bootMode_; running_ = other.running_; bootAddr_ = other.bootAddr_;
        pbc_ = other.pbc_; pcc_ = other.pcc_; pcddr_ = other.pcddr_; pcd_ = other.pcd_;
        ssiCra_ = other.ssiCra_; ssiCrb_ = other.ssiCrb_;
        sciScr_ = other.sciScr_; sciSccr_ = other.sciSccr_; sciStx_ = other.sciStx_;
        pctl_ = other.pctl_; bcr_ = other.bcr_; ipr_ = other.ipr_;
        ssiRxData_ = other.ssiRxData_; ssiTxData_ = other.ssiTxData_;
        ssiRxFull_ = other.ssiRxFull_; ssiTxEmpty_ = other.ssiTxEmpty_; ssiTxWritten_ = other.ssiTxWritten_;
        repActive_ = other.repActive_; repCount_ = other.repCount_; repPc_ = other.repPc_;
        totalInstructions_ = other.totalInstructions_; hostCmdCount_ = other.hostCmdCount_;
        unknownOpCount_ = other.unknownOpCount_; lastUnknownOp_ = other.lastUnknownOp_; lastUnknownPc_ = other.lastUnknownPc_;
        idleHoldoff_ = other.idleHoldoff_;
    }
    return *this;
}

void Dsp56002::reset() {
    std::fill(pMem_.begin(), pMem_.end(), 0u);
    std::fill(xMem_.begin(), xMem_.end(), 0u);
    std::fill(yMem_.begin(), yMem_.end(), 0u);
    for (int i = 0; i < 512; ++i) dec_[i] = DecodedOp{};
    handlersBound_ = false;

    // Populate Motorola DSP56002 internal 256-word Sine ROM table at Y:$0100..Y:$01FF
    constexpr double kTwoPi = 6.283185307179586476925286766559;
    for (int i = 0; i < 256; ++i) {
        double s = std::sin(kTwoPi * double(i) / 256.0);
        int32_t v = int32_t(std::llround(s * 8388607.0));
        if (v > 0x7FFFFF) v = 0x7FFFFF;
        if (v < -0x800000) v = -0x800000;
        yMem_[0x0100 + i] = uint32_t(v) & 0xFFFFFFu;
    }

    a_ = 0;
    b_ = 0;
    x0_ = x1_ = y0_ = y1_ = 0;
    for (int i = 0; i < 8; ++i) {
        r_[i] = 0;
        n_[i] = 0;
        setM(uint8_t(i), 0xFFFFu); // Linear addressing on reset
    }
    pc_ = 0;
    sr_ = 0x0300u; // IPL mask = 3 on reset (enabled by ANDI #$FE, MR or MOVEP IPR)
    omr_ = 0x02u;  // Mode 2 (Normal Expanded / Host Boot)
    la_ = 0;
    lc_ = 0;
    sp_ = 0;
    std::memset(ssh_, 0, sizeof(ssh_));
    std::memset(ssl_, 0, sizeof(ssl_));

    icr_ = 0;
    cvr_ = 0x12u;
    ivr_ = 0x0Fu;
    txH_ = txM_ = txL_ = 0;
    hrx_ = 0;
    htx_ = 0;
    hrdf_ = false;
    htde_ = true;
    rxdf_ = false;
    txde_ = true;
    hcr_ = 0;

    bootMode_ = true;
    running_ = false;
    bootAddr_ = 0;

    pbc_ = pcc_ = pcddr_ = pcd_ = 0;
    ssiCra_ = ssiCrb_ = 0;
    sciScr_ = sciSccr_ = sciStx_ = 0;
    pctl_ = bcr_ = ipr_ = 0;

    ssiRxData_ = 0;
    ssiTxData_ = 0;
    ssiRxFull_ = false;
    ssiTxEmpty_ = true;
    ssiTxWritten_ = false;

    repActive_ = false;
    repCount_ = 0;
    repPc_ = 0;

    totalInstructions_ = 0;
    hostCmdCount_ = 0;
    unknownOpCount_ = 0;
    lastUnknownOp_ = 0;
    lastUnknownPc_ = 0;
    idleHoldoff_ = kIdleVerifySamples;
}

uint8_t Dsp56002::hostRead(uint8_t reg) {
    switch (reg & 7u) {
        case 0: return icr_;
        case 1: return cvr_;
        case 2: {
            // ISR: bit 0=RXDF, bit 1=TXDE, bit 2=TRDY, bit 3=HF2, bit 4=HF3, bit 6=DMA, bit 7=HREQ
            uint8_t isr = 0;
            if (rxdf_) isr |= 0x01u;
            if (txde_) isr |= 0x02u;
            if (txde_ && !hrdf_) isr |= 0x04u; // TRDY
            if (bootMode_) isr |= 0x06u;       // Always ready to accept boot words
            isr |= uint8_t((hcr_ & 0x18u));    // HF2, HF3 from HCR bits 3..4
            return isr;
        }
        case 3: return ivr_;
        case 4: return 0x00u;
        case 5: return uint8_t((htx_ >> 16) & 0xFFu); // RXH
        case 6: return uint8_t((htx_ >> 8) & 0xFFu);  // RXM
        case 7: {                                     // RXL (clears RXDF, sets HTDE)
            uint8_t v = uint8_t(htx_ & 0xFFu);
            rxdf_ = false;
            htde_ = true;
            return v;
        }
    }
    return 0;
}

void Dsp56002::hostWrite(uint8_t reg, uint8_t val) {
    switch (reg & 7u) {
        case 0: { // ICR
            uint8_t prev = icr_;
            icr_ = val;
            // In Host Boot Mode 2, setting HF0 (bit 3) terminates boot and starts execution at P:$0000!
            if (bootMode_ && (val & 0x08u) && !(prev & 0x08u)) {
                bootMode_ = false;
                running_ = true;
                pc_ = 0x0000u;
                idleHoldoff_ = kIdleVerifySamples;
            }
            break;
        }
        case 1: // CVR (Host Command Vector Register)
            cvr_ = val;
            if (running_ && (cvr_ & 0x80u)) {
                serviceHostCommand();
            }
            break;
        case 2: // ISR (read-only)
            break;
        case 3: // IVR
            ivr_ = val;
            break;
        case 4: // Unused (top byte of 32-bit 68k write)
            break;
        case 5: // TXH
            txH_ = val;
            break;
        case 6: // TXM
            txM_ = val;
            break;
        case 7: { // TXL: commits 24-bit word
            txL_ = val;
            uint32_t word24 = (uint32_t(txH_) << 16) | (uint32_t(txM_) << 8) | uint32_t(txL_);
            if (bootMode_) {
                if (bootAddr_ < 512) {
                    pMem_[bootAddr_] = word24;
                    decodeSlot(bootAddr_, word24);
                    bootAddr_++;
                }
            } else {
                hrx_ = word24;
                hrdf_ = true;
                txde_ = true; // Instantly transferred to HRX
            }
            break;
        }
    }
}

void Dsp56002::setSsiRx(int32_t sample24) {
    ssiRxData_ = sext24(uint32_t(sample24) & 0xFFFFFFu);
    ssiRxFull_ = true;
}

void Dsp56002::setSsiTxReady(bool ready) {
    ssiTxEmpty_ = ready;
}

int32_t Dsp56002::consumeSsiTx() {
    ssiTxWritten_ = false;
    return ssiTxData_;
}

void Dsp56002::decodeSlot(uint16_t addr, uint32_t op) {
    if (addr >= 512u) return;
    handlersBound_ = false;
    op &= 0xFFFFFFu;
    DecodedOp d{};
    if (op == 0u) {
        d.kind = OP_NOP;
        dec_[addr] = d;
        return;
    }
    auto encodeMpy = [](uint8_t b) -> uint8_t {
        static constexpr uint8_t kS1[8] = { 0, 2, 1, 3, 0, 2, 1, 3 };
        static constexpr uint8_t kS2[8] = { 0, 2, 0, 2, 3, 0, 2, 1 };
        const uint8_t q = uint8_t((b >> 4) & 7u);
        return uint8_t(kS1[q] | (kS2[q] << 2) | ((b & 0x04u) << 2) | ((b & 0x08u) << 2)
                       | ((b & 0x02u) << 5) | ((b & 0x01u) << 7));
    };
    auto hasAccSubConflict = [](uint8_t reg, uint8_t alu) -> bool {
        if (alu == 0u || reg < 0x08u || reg > 0x0Du) return false;
        const uint8_t aluDst = (alu == 0x15u) ? 1u : uint8_t((alu >> 3) & 1u); // MAXM (0x15) writes B
        return (reg & 1u) == aluDst;
    };
    const uint8_t top4 = uint8_t((op >> 20) & 0xFu);
    d.alu = (top4 != 0u) ? uint8_t(op & 0xFFu) : 0u;
    const bool isMpy = (d.alu & 0x80u) != 0;
    if (isMpy) d.f4 = encodeMpy(d.alu);

    if (top4 >= 0x8u) {
        // Dual X: and Y: Memory Data Move
        const uint8_t rx = uint8_t((op >> 18) & 3u);
        const uint8_t ry = uint8_t((op >> 16) & 3u);
        const uint8_t rrx = uint8_t((op >> 8) & 7u);
        const uint8_t mmx = uint8_t((op >> 11) & 3u);
        const uint8_t rry = uint8_t(((rrx < 4u) ? 4u : 0u) | ((op >> 13) & 3u));
        const uint8_t mmy = uint8_t((op >> 20) & 3u);
        const bool wx = (op & 0x008000u) != 0;
        const bool wy = (op & 0x400000u) != 0;
        d.f0 = uint8_t(rx | (ry << 2));
        d.f1 = uint8_t(rrx | (mmx << 3));
        d.f2 = uint8_t(rry | (mmy << 3));
        d.f3 = uint8_t((wx ? 1u : 0u) | (wy ? 2u : 0u));
        if (wx && wy) d.kind = isMpy ? OP_DUAL_RR_MPY : (d.alu == 0 ? OP_DUAL_RR_NOP : OP_DUAL_RR_ALU);
        else if (wx && !wy && isMpy) d.kind = OP_DUAL_RW_MPY;
        else if (!wx && wy && isMpy) d.kind = OP_DUAL_WR_MPY;
        else d.kind = OP_DUAL_XY;
    } else if (top4 >= 0x4u && top4 <= 0x7u && (op & 0xF40000u) == 0x400000u) {
        bool isEA = (op & 0x004000u) != 0;
        uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
        if (!isEA || ((mmrrr >> 3) & 7u) != 6u) {
            bool isRead = (op & 0x008000u) != 0;
            d.kind = isRead ? OP_L_RD : OP_L_WR;
            d.f0 = uint8_t((((op >> 19) & 1u) << 2) | ((op >> 16) & 3u));
            d.f1 = mmrrr;
            d.f2 = isEA ? 1u : 0u;
        } else {
            d.kind = OP_GENERIC;
            d.alu = 0;
        }
    } else if (top4 >= 0x4u && top4 <= 0x7u) {
        bool isEA = (op & 0x004000u) != 0;
        uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
        bool isY = (op & 0x080000u) != 0;
        bool isRead = (op & 0x008000u) != 0;
        uint8_t reg5 = uint8_t((((op >> 20) & 3u) << 3) | ((op >> 16) & 7u));
        if (isRead && hasAccSubConflict(reg5, d.alu)) {
            d.kind = OP_GENERIC;
            d.alu = 0;
        } else if (!isEA || ((mmrrr >> 3) & 7u) != 6u) {
            if (!isY) {
                if (isRead) d.kind = (d.alu == 0) ? OP_SX_RD_NOP : (isMpy ? OP_SX_RD_MPY : OP_SX_RD_ALU);
                else        d.kind = (d.alu == 0) ? OP_SX_WR_NOP : OP_SX_WR_ALU;
            } else {
                if (isRead) d.kind = (d.alu == 0) ? OP_SY_RD_NOP : (isMpy ? OP_SY_RD_MPY : OP_SY_RD_ALU);
                else        d.kind = (d.alu == 0) ? OP_SY_WR_NOP : OP_SY_WR_ALU;
            }
            d.f0 = reg5;
            d.f1 = mmrrr;
            d.f2 = isEA ? 1u : 0u;
        } else if (((mmrrr & 7u) == 0u) || (isRead && (mmrrr & 7u) == 4u)) {
            d.kind = OP_SXY_EXT;
            d.f0 = reg5;
            d.f1 = uint8_t((isRead ? 1u : 0u) | (isY ? 2u : 0u) | (((mmrrr & 7u) == 4u) ? 4u : 0u));
        } else {
            d.kind = OP_GENERIC;
            d.alu = 0;
        }
    } else if (top4 == 0x2u || top4 == 0x3u) {
        uint8_t top8 = uint8_t((op >> 16) & 0xFFu);
        if ((op & 0xFFFF00u) == 0x200000u) {
            d.kind = isMpy ? OP_ALU_MPY : OP_ALU_ONLY;
        } else if (top8 >= 0x24u) {
            uint8_t dst5 = uint8_t(top8 & 0x1Fu);
            if (hasAccSubConflict(dst5, d.alu)) {
                d.kind = OP_GENERIC;
                d.alu = 0;
            } else {
                d.kind = OP_MOVE_IMM8;
                d.f0 = dst5;
                d.f1 = uint8_t((op >> 8) & 0xFFu);
            }
        } else if ((op & 0xFFE000u) != 0x204000u) {
            uint8_t dst5 = uint8_t((op >> 8) & 0x1Fu);
            if (hasAccSubConflict(dst5, d.alu)) {
                d.kind = OP_GENERIC;
                d.alu = 0;
            } else {
                d.kind = OP_MOVE_REG;
                d.f0 = uint8_t((op >> 13) & 0x1Fu);
                d.f1 = dst5;
            }
        } else {
            d.kind = OP_R_UPDATE;
            d.f0 = uint8_t((op >> 8) & 0x1Fu);
        }
    } else if (top4 == 0x1u) {
        uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
        if (((mmrrr >> 3) & 7u) != 6u) {
            bool isRY = (op & 0x004000u) != 0;
            d.kind = isRY ? OP_MOVE_RY : OP_MOVE_XR;
            d.f0 = uint8_t(mmrrr | ((op & 0x008000u) ? 0x40u : 0u));
            if (!isRY) {
                d.f1 = uint8_t(((op >> 18) & 3u) | (((op >> 17) & 1u) << 2) | (((op >> 16) & 1u) << 3));
            } else {
                d.f1 = uint8_t(((op >> 16) & 3u) | (((op >> 19) & 1u) << 2) | (((op >> 18) & 1u) << 3));
            }
        } else {
            d.kind = OP_GENERIC;
            d.alu = 0;
        }
    } else if ((op & 0xFE0000u) == 0x020000u) {
        d.kind = OP_TCC;
        d.alu = 0;
        d.f0 = uint8_t((op >> 12) & 0xFu);
        d.f1 = uint8_t(((op >> 4) & 7u) | ((op & 0x08u) ? 0x08u : 0u) | ((op & 0x010000u) ? 0x10u : 0u));
        d.f2 = uint8_t(((op >> 8) & 7u) | ((op & 7u) << 3));
    } else if ((op & 0xFF0000u) == 0x0C0000u) {
        d.kind = OP_JMP_IMM12;
        d.alu = 0;
        d.f1 = uint8_t(op & 0xFFu);
        d.f2 = uint8_t((op >> 8) & 0x0Fu);
    } else if ((op & 0xFF0000u) == 0x0E0000u) {
        d.kind = OP_JCC_IMM12;
        d.alu = 0;
        d.f0 = uint8_t((op >> 12) & 0xFu);
        d.f1 = uint8_t(op & 0xFFu);
        d.f2 = uint8_t((op >> 8) & 0x0Fu);
    } else if ((op & 0xFF0000u) == 0x0D0000u) {
        d.kind = OP_JSR_IMM12;
        d.alu = 0;
        d.f1 = uint8_t(op & 0xFFu);
        d.f2 = uint8_t((op >> 8) & 0x0Fu);
    } else if (op == 0x00000Cu) {
        d.kind = OP_RTS;
        d.alu = 0;
    } else if (op == 0x08CE2Fu || op == 0x08CF2Fu) {
        d.kind = OP_MOVEP_SSI_TX;
        d.alu = 0;
        d.f0 = (op == 0x08CF2Fu) ? 1u : 0u;
    } else if ((op & 0xFFC0FFu) == 0x08402Fu && (((op >> 8) & 0x3Fu) <= 0x1Fu)) {
        d.kind = OP_MOVEP_SSI_RX;
        d.alu = 0;
        d.f0 = uint8_t((op >> 8) & 0x3Fu);
    } else if ((op & 0xFFFFDEu) == 0x0AAE86u) {
        d.kind = OP_JBIT_SSI_SR;
        d.alu = 0;
        d.f0 = uint8_t(op & 1u);
        d.f1 = (op & 0x20u) ? 1u : 0u;
    } else if ((op & 0xFF00F0u) == 0x060080u) {
        d.kind = OP_DO_IMM;
        d.alu = 0;
        d.f1 = uint8_t((op >> 8) & 0xFFu);
        d.f2 = uint8_t(op & 0x0Fu);
    } else if ((op & 0xFF00F0u) == 0x0600A0u) {
        d.kind = OP_REP_IMM;
        d.alu = 0;
        d.f1 = uint8_t((op >> 8) & 0xFFu);
        d.f2 = uint8_t(op & 0x0Fu);
    } else if ((op & 0xFF00E0u) == 0x0500A0u) {
        d.kind = OP_MOVEC_IMM;
        d.alu = 0;
        d.f0 = uint8_t(0x20u | (op & 0x1Fu));
        d.f1 = uint8_t((op >> 8) & 0xFFu);
    } else if ((op & 0xFF00BCu) == 0x0000B8u && (op & 3u) <= 2u) {
        d.kind = OP_ANDI_ORI;
        d.alu = 0;
        d.f0 = uint8_t(op & 3u);
        d.f1 = uint8_t((op >> 8) & 0xFFu);
        d.f2 = (op & 0x40u) ? 1u : 0u;
    } else if ((op & 0xFFC0A0u) == 0x0B0020u) {
        d.kind = OP_BTST_AA;
        d.alu = 0;
        d.f0 = uint8_t((op >> 8) & 0x3Fu);
        d.f1 = uint8_t(op & 0x1Fu);
        d.f2 = (op & 0x40u) ? 1u : 0u;
    } else if ((op & 0xFFC0C0u) == 0x0AC000u && (((op >> 8) & 0x3Fu) <= 0x1Fu)) {
        d.kind = OP_JBIT_REG;
        d.alu = 0;
        d.f0 = uint8_t((op >> 8) & 0x3Fu);
        d.f1 = uint8_t(op & 0x1Fu);
        d.f2 = (op & 0x20u) ? 1u : 0u;
    } else {
        d.kind = OP_GENERIC;
        d.alu = 0;
    }
    dec_[addr] = d;
}

NL1_FORCEINLINE uint32_t Dsp56002::readAccum24Limited(int64_t acc) {
    // Scaling mode S1:S0 (SR bits 11:10) — fast path when S1:S0 == 0
    int64_t v = acc;
    if (NL1_UNLIKELY((sr_ & (SR_S0 | SR_S1)) != 0)) {
        if (sr_ & SR_S1) v <<= 1;
        else v >>= 1;
    }

    if (NL1_UNLIKELY(uint64_t(v >> 47) + 1ULL > 1ULL)) {
        sr_ |= SR_L;
        return (v >= 0) ? 0x7FFFFFu : 0x800000u;
    }
    return uint32_t((v >> 24) & 0xFFFFFFu);
}

NL1_FORCEINLINE void Dsp56002::writeAccum24(int64_t& acc, uint32_t v) {
    acc = int64_t(sext24(v)) << 24; // Sign-extends into A2, places in A1, zeroes A0
}

NL1_FORCEINLINE void Dsp56002::updateFlags(int64_t res, bool carry, bool ovf) {
    uint16_t f = uint16_t(sr_ & ~(SR_C | SR_V | SR_Z | SR_N | SR_U | SR_E));
    if (carry) f |= SR_C;
    if (ovf)   f |= SR_V | SR_L;
    if (res == 0) f |= SR_Z;
    if (res < 0)  f |= SR_N;
    int64_t v = res;
    if (NL1_UNLIKELY((f & (SR_S0 | SR_S1)) != 0)) v = (f & SR_S1) ? (v << 1) : (v >> 1);
    if (uint64_t(v >> 47) + 1ULL > 1ULL) f |= SR_E;
    uint64_t u = uint64_t(v) >> 46;
    if (((u ^ (u >> 1)) & 1u) == 0) f |= SR_U;
    sr_ = f;
}

NL1_FORCEINLINE void Dsp56002::updateFlagsBasic(int64_t res) {
    // Branchless CCR update: keeps C unchanged; updates V(0), Z, N, U, E
    uint16_t f = uint16_t(sr_ & ~(SR_V | SR_Z | SR_N | SR_U | SR_E));
    f |= (res == 0) ? SR_Z : 0;
    f |= (res < 0)  ? SR_N : 0;
    int64_t v = res;
    if (NL1_UNLIKELY((f & (SR_S0 | SR_S1)) != 0)) v = (f & SR_S1) ? (v << 1) : (v >> 1);
    f |= (uint64_t(v >> 47) + 1ULL > 1ULL) ? SR_E : 0;
    uint64_t u = uint64_t(v) >> 46;
    f |= (((u ^ (u >> 1)) & 1u) == 0) ? SR_U : 0;
    sr_ = f;
}

NL1_FORCEINLINE bool Dsp56002::testCond(uint8_t cc) const {
    const bool c = (sr_ & SR_C) != 0;
    const bool v = (sr_ & SR_V) != 0;
    const bool z = (sr_ & SR_Z) != 0;
    const bool n = (sr_ & SR_N) != 0;
    const bool u = (sr_ & SR_U) != 0;
    const bool e = (sr_ & SR_E) != 0;
    const bool l = (sr_ & SR_L) != 0;
    switch (cc & 0xFu) {
        case 0x0: return !c;                        // CC (HS)
        case 0x1: return (n == v);                  // GE
        case 0x2: return !z;                        // NE
        case 0x3: return !n;                        // PL
        case 0x4: return !(z || (!u && !e));        // NN
        case 0x5: return !e;                        // EC
        case 0x6: return !l;                        // LC
        case 0x7: return !z && (n == v);            // GT
        case 0x8: return c;                         // CS (LO)
        case 0x9: return (n != v);                  // LT
        case 0xA: return z;                         // EQ
        case 0xB: return n;                         // MI
        case 0xC: return z || (!u && !e);           // NR
        case 0xD: return e;                         // ES
        case 0xE: return l;                         // LS
        case 0xF: return z || (n != v);             // LE
    }
    return false;
}

void Dsp56002::setM(uint8_t r, uint16_t val) {
    r &= 7u;
    m_[r] = val;
    if (val >= 1u && val <= 0x7FFFu) {
        int32_t modSize = int32_t(val) + 1;
        uint32_t p2 = 1;
        while (p2 < uint32_t(modSize)) p2 <<= 1;
        mMask_[r] = uint16_t(~(p2 - 1u));
        mSize_[r] = modSize;
        linearMask_ &= uint8_t(~(1u << r));
    } else {
        mMask_[r] = 0;
        mSize_[r] = 0;
        linearMask_ |= uint8_t(1u << r);
    }
}

inline void Dsp56002::updateR(uint8_t r, int32_t delta) {
    r &= 7u;
    const int32_t modSize = mSize_[r];
    if (modSize == 0) {
        // Linear addressing (M == 0xFFFF or 0x0000)
        r_[r] = uint16_t((int32_t(r_[r]) + delta) & 0xFFFF);
        return;
    }
    const uint16_t base = uint16_t(r_[r] & mMask_[r]);
    int32_t offset = int32_t(r_[r] - base) + delta;
    if (offset >= modSize) {
        offset -= modSize;
        if (offset >= modSize) offset %= modSize;
    } else if (offset < 0) {
        offset += modSize;
        if (offset < 0) offset = ((offset % modSize) + modSize) % modSize;
    }
    r_[r] = uint16_t((base + offset) & 0xFFFF);
}

inline uint16_t Dsp56002::evalEA(uint8_t mmrrr, bool& usedExt, uint32_t& immVal) {
    usedExt = false;
    immVal = 0;
    uint8_t mode = uint8_t((mmrrr >> 3) & 7u);
    uint8_t r = uint8_t(mmrrr & 7u);
    uint16_t addr = r_[r];
    switch (mode) {
        case 0: // (Rn)-Nn
            updateR(r, -sext16(n_[r]));
            return addr;
        case 1: // (Rn)+Nn
            updateR(r, sext16(n_[r]));
            return addr;
        case 2: // (Rn)-
            updateR(r, -1);
            return addr;
        case 3: // (Rn)+
            updateR(r, +1);
            return addr;
        case 4: // (Rn)
            return addr;
        case 5: { // (Rn+Nn) — does not modify Rn
            uint16_t saved = r_[r];
            updateR(r, sext16(n_[r]));
            uint16_t res = r_[r];
            r_[r] = saved;
            return res;
        }
        case 6: // Absolute address (r==0) or Immediate (r==4)
            usedExt = true;
            immVal = pMem_[pc_++] & 0xFFFFFFu;
            return uint16_t(immVal & 0xFFFFu);
        case 7: // -(Rn)
            updateR(r, -1);
            return r_[r];
    }
    return addr;
}

NL1_FORCEINLINE uint16_t Dsp56002::evalDualEA(uint8_t mm, uint8_t r) {
    uint16_t addr = r_[r];
    if (mm == 3u) { // (Rn)+ (most frequent!)
        const int32_t modSize = mSize_[r];
        if (modSize == 0) {
            r_[r] = uint16_t(addr + 1u);
        } else {
            const uint16_t base = uint16_t(addr & mMask_[r]);
            int32_t off = int32_t(addr - base) + 1;
            if (off >= modSize) off = 0;
            r_[r] = uint16_t(base + off);
        }
        return addr;
    }
    if (mm == 0u) return addr;
    if (mm == 1u) updateR(r, sext16(n_[r]));
    else updateR(r, -1);
    return addr;
}

inline uint32_t Dsp56002::readReg6(uint8_t reg) {
    switch (reg & 0x3Fu) {
        case 0x04: return x0_;
        case 0x05: return x1_;
        case 0x06: return y0_;
        case 0x07: return y1_;
        case 0x08: return uint32_t(a_ & 0xFFFFFFu);          // A0
        case 0x09: return uint32_t(b_ & 0xFFFFFFu);          // B0
        case 0x0A: return uint32_t(int32_t(int8_t((a_ >> 48) & 0xFFu))) & 0xFFFFFFu; // A2 sign-extended on 24-bit bus
        case 0x0B: return uint32_t(int32_t(int8_t((b_ >> 48) & 0xFFu))) & 0xFFFFFFu; // B2 sign-extended on 24-bit bus
        case 0x0C: return uint32_t((a_ >> 24) & 0xFFFFFFu);  // A1 (unlimited!)
        case 0x0D: return uint32_t((b_ >> 24) & 0xFFFFFFu);  // B1 (unlimited!)
        case 0x0E: return readAccum24Limited(a_);            // A (limited!)
        case 0x0F: return readAccum24Limited(b_);            // B (limited!)
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x14: case 0x15: case 0x16: case 0x17:
            return r_[reg & 7u];
        case 0x18: case 0x19: case 0x1A: case 0x1B:
        case 0x1C: case 0x1D: case 0x1E: case 0x1F:
            return n_[reg & 7u];
        case 0x20: case 0x21: case 0x22: case 0x23:
        case 0x24: case 0x25: case 0x26: case 0x27:
            return m_[reg & 7u];
        case 0x39: return sr_;
        case 0x3A: return omr_;
        case 0x3B: return sp_;
        case 0x3C: { uint16_t h = ssh_[sp_]; sp_ = uint8_t((sp_ - 1) & 0x0Fu); return h; }
        case 0x3D: return ssl_[sp_];
        case 0x3E: return la_;
        case 0x3F: return lc_;
        default: return 0;
    }
}

inline void Dsp56002::writeReg6(uint8_t reg, uint32_t v) {
    v &= 0xFFFFFFu;
    switch (reg & 0x3Fu) {
        case 0x04: x0_ = v; break;
        case 0x05: x1_ = v; break;
        case 0x06: y0_ = v; break;
        case 0x07: y1_ = v; break;
        case 0x08: a_ = (a_ & ~0xFFFFFFLL) | int64_t(v); break; // A0
        case 0x09: b_ = (b_ & ~0xFFFFFFLL) | int64_t(v); break; // B0
        case 0x0A: a_ = sext56((a_ & 0x0000FFFFFFFFFFFFLL) | (int64_t(int8_t(v & 0xFFu)) << 48)); break; // A2
        case 0x0B: b_ = sext56((b_ & 0x0000FFFFFFFFFFFFLL) | (int64_t(int8_t(v & 0xFFu)) << 48)); break; // B2
        case 0x0C: a_ = sext56((a_ & ~0x0000FFFFFF000000LL) | (int64_t(v) << 24)); break; // A1
        case 0x0D: b_ = sext56((b_ & ~0x0000FFFFFF000000LL) | (int64_t(v) << 24)); break; // B1
        case 0x0E: writeAccum24(a_, v); break; // A
        case 0x0F: writeAccum24(b_, v); break; // B
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x14: case 0x15: case 0x16: case 0x17:
            r_[reg & 7u] = uint16_t(v & 0xFFFFu); break;
        case 0x18: case 0x19: case 0x1A: case 0x1B:
        case 0x1C: case 0x1D: case 0x1E: case 0x1F:
            n_[reg & 7u] = uint16_t(v & 0xFFFFu); break;
        case 0x20: case 0x21: case 0x22: case 0x23:
        case 0x24: case 0x25: case 0x26: case 0x27:
            setM(uint8_t(reg & 7u), uint16_t(v & 0xFFFFu)); break;
        case 0x39: sr_ = uint16_t(v & 0xEFFF); break;
        case 0x3A: omr_ = uint8_t(v & 0xFFu); break;
        case 0x3B: sp_ = uint8_t(v & 0x0Fu); break;
        case 0x3C: sp_ = uint8_t((sp_ + 1) & 0x0Fu); ssh_[sp_] = uint16_t(v & 0xFFFFu); break;
        case 0x3D: ssl_[sp_] = uint16_t(v & 0xFFFFu); break;
        case 0x3E: la_ = uint16_t(v & 0xFFFFu); break;
        case 0x3F: lc_ = uint16_t(v & 0xFFFFu); break;
        default: break;
    }
}

NL1_COLD_ABI uint32_t Dsp56002::readPeriphX(uint16_t addr) {
    switch (addr) {
        case 0xFFE0: return pbc_;
        case 0xFFE1: return pcd_;
        case 0xFFE3: return pcddr_;
        case 0xFFE5: return pcc_;
        case 0xFFE8: return hcr_;
        case 0xFFE9: { // HSR (Host Status Register)
            uint32_t hsr = 0;
            if (hrdf_) hsr |= 0x01u;
            if (htde_) hsr |= 0x02u;
            if (cvr_ & 0x80u) hsr |= 0x04u; // HCP
            if (icr_ & 0x08u) hsr |= 0x08u; // HF0
            if (icr_ & 0x10u) hsr |= 0x10u; // HF1
            return hsr;
        }
        case 0xFFEB: { // HRX (Host Receive Data Register)
            hrdf_ = false;
            txde_ = true;
            return hrx_ & 0xFFFFFFu;
        }
        case 0xFFEC: return ssiCra_;
        case 0xFFED: return ssiCrb_;
        case 0xFFEE: { // SSI SR (bit 6 = TDE, bit 7 = RDF)
            uint32_t sr = 0;
            if (ssiTxEmpty_) sr |= 0x40u;
            if (ssiRxFull_)  sr |= 0x80u;
            return sr;
        }
        case 0xFFEF: { // SSI RX
            ssiRxFull_ = false;
            return uint32_t(ssiRxData_) & 0xFFFFFFu;
        }
        case 0xFFF0: return sciScr_;
        case 0xFFF1: return 0x000001u; // SCI SSR: TDRE (bit 0) always ready!
        case 0xFFF2: return sciSccr_;
        case 0xFFFD: return pctl_;
        case 0xFFFE: return bcr_;
        case 0xFFFF: return ipr_;
        default: return xMem_[addr] & 0xFFFFFFu;
    }
}

NL1_COLD_ABI void Dsp56002::writePeriphX(uint16_t addr, uint32_t v) {
    v &= 0xFFFFFFu;
    switch (addr) {
        case 0xFFE0: pbc_ = v; break;
        case 0xFFE1: pcd_ = v; break;
        case 0xFFE3: pcddr_ = v; break;
        case 0xFFE5: pcc_ = v; break;
        case 0xFFE8: hcr_ = v; break;
        case 0xFFEB: // HTX (DSP -> Host)
            htx_ = v;
            rxdf_ = true;
            htde_ = false;
            break;
        case 0xFFEC: ssiCra_ = v; break;
        case 0xFFED: ssiCrb_ = v; break;
        case 0xFFEF: // SSI TX (Audio Out!)
            ssiTxData_ = sext24(v);
            ssiTxEmpty_ = false;
            ssiTxWritten_ = true;
            break;
        case 0xFFF0: sciScr_ = v; break;
        case 0xFFF2: sciSccr_ = v; break;
        case 0xFFF4: sciStx_ = v; break;
        case 0xFFFD: pctl_ = v; break;
        case 0xFFFE: bcr_ = v; break;
        case 0xFFFF: ipr_ = v; break;
        default: xPtr_[addr] = v; break;
    }
}

void Dsp56002::serviceHostCommand() {
    if (!(cvr_ & 0x80u)) return;
    if (!(hcr_ & 0x04u)) return; // HCIE must be enabled
    const uint8_t hostIpl = uint8_t((ipr_ >> 10) & 3u);
    if (hostIpl == 0u || ((sr_ >> 8) & 3u) >= hostIpl) return;
    // Clear HC flag immediately as DSP acknowledges the Host Command
    uint16_t vec = uint16_t((cvr_ & 0x1Fu) * 2u);
    cvr_ &= 0x7Fu;
    hostCmdCount_++;

    uint32_t w0 = pMem_[vec] & 0xFFFFFFu;
    uint32_t w1 = pMem_[vec + 1u] & 0xFFFFFFu;

    // Check if long interrupt (JSR at vector, e.g., $9B -> JSR $01E3, $9D -> JSR $01EA)
    if (w0 == 0x0BF080u || (w0 & 0xFFF000u) == 0x0D0000u) {
        idleHoldoff_ = kIdleVerifySamples;
        uint16_t target = (w0 == 0x0BF080u) ? uint16_t(w1 & 0xFFFFu) : uint16_t(w0 & 0x0FFFu);
        uint16_t savedPc = pc_;
        uint16_t savedSr = sr_;
        uint8_t savedSp = sp_;
        uint16_t savedLa = la_;
        uint16_t savedLc = lc_;
        stackPush(savedPc, savedSr);
        // Mask equal and lower priority interrupts (DSP56002 encodes I1:I0 = IPL + 1 = hostIpl)
        sr_ = uint16_t((sr_ & ~0x0300u) | (uint16_t(hostIpl) << 8));
        pc_ = target;
        // Execute the long interrupt handler to RTI synchronously so host command finishes atomically
        bool hitRti = false;
        for (int guard = 0; guard < 128; ++guard) {
            uint16_t curPc = pc_;
            uint32_t ins = pMem_[pc_++] & 0xFFFFFFu;
            totalInstructions_++;
            if (ins == 0x000004u) { // RTI
                uint16_t retPc = 0, retSr = 0;
                stackPop(retPc, retSr);
                pc_ = retPc;
                sr_ = retSr;
                hitRti = true;
                break;
            }
            execInstruction(ins, false);
            // Handle REP inside long interrupt (e.g. P:$1F0: rep #6; nop)
            if (repActive_) {
                curPc = pc_;
                uint32_t repOp = pMem_[pc_++] & 0xFFFFFFu;
                uint32_t iters = (repCount_ == 0u) ? 65536u : uint32_t(repCount_);
                repActive_ = false;
                for (uint32_t r = 0; r < iters; ++r) {
                    totalInstructions_++;
                    execInstruction(repOp, false);
                }
            }
            if ((sr_ & SR_LF) && curPc == la_) {
                if (lc_ != 1u) {
                    lc_--;
                    pc_ = ssh_[sp_];
                } else {
                    uint16_t d1, d2;
                    stackPop(d1, d2);
                    sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                    stackPop(la_, lc_);
                }
            }
        }
        if (!hitRti) {
            pc_ = savedPc;
            sr_ = savedSr;
            sp_ = savedSp;
            la_ = savedLa;
            lc_ = savedLc;
        }
    } else {
        // 2-word Fast Interrupt: execute w0 and w1 without altering main PC/SR/stack!
        const uint16_t r7Before = r_[7];
        uint16_t savedPc = pc_;
        pc_ = vec + 1u;
        totalInstructions_++;
        execInstruction(w0, true);
        if (pc_ == uint16_t(vec + 1u) && w1 != 0x000000u) {
            pc_ = vec + 2u;
            totalInstructions_++;
            execInstruction(w1, true);
        }
        pc_ = savedPc;

        // Wake idle DSP immediately on any write to envelope/VCA offsets (+$12..+$15) or globals (>=$58).
        if (hasActiveVoices() || vec < 0x26u || vec > 0x34u) {
            idleHoldoff_ = kIdleVerifySamples;
        } else if (vec >= 0x28u && vec <= 0x2Eu) {
            if (r7Before >= 0x58u || (r7Before % 0x16u) >= 0x12u)
                idleHoldoff_ = kIdleVerifySamples;
        }
    }
}

static NL1_FORCEINLINE int64_t roundConv56(int64_t v, uint16_t sr) {
    if (NL1_UNLIKELY((sr & 0x0C00u) != 0u)) {
        const int64_t half = (sr & 0x0800u) ? 0x00400000LL : 0x01000000LL; // S1: bit 22, S0: bit 24
        const int64_t mask = (half << 1) - 1;
        int64_t r = v + half;
        if ((r & mask) == 0) r &= ~(mask + 1);
        return r & ~mask;
    }
    int64_t r = v + 0x000000800000LL;
    if ((r & 0xFFFFFFLL) == 0) r &= ~0x000001000000LL;
    return r & ~0xFFFFFFLL;
}

inline void Dsp56002::execAlu(uint8_t b, int64_t& outVal, bool& hasDst, bool& dstIsB) {
    hasDst = false;
    dstIsB = (b & 0x08u) != 0;
    if (b == 0x00u) return; // NOP

    int64_t& dstAcc = dstIsB ? b_ : a_;
    int64_t& srcAcc = dstIsB ? a_ : b_;

    if ((b & 0x80u) == 0) {
        // Non-multiply ALU operations
        if (b < 0x40u) {
            switch (b & 0x37u) {
                case 0x01: // TFR Y0, D (Wait: 0x01/0x09 is MOVE/TFR B,A / A,B!)
                    // Motorola DSP56000 Table A-15:
                    // 0x01 = TFR B, A; 0x09 = TFR A, B!
                    outVal = srcAcc;
                    hasDst = true;
                    // TFR does NOT affect CCR!
                    return;
                case 0x02: { // ADDR S, D: D = (D >> 1) + S
                    int64_t dr = dstAcc >> 1;
                    int64_t res = sext56(dr + srcAcc);
                    bool carry = (((uint64_t(dr) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = ((~(dr ^ srcAcc) & (dr ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x03: // TST D (preserves C)
                    updateFlagsBasic(dstAcc);
                    return;
                case 0x05: { // CMP S, D (D - S)
                    int64_t raw = dstAcc - srcAcc;
                    int64_t res = sext56(raw);
                    bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(srcAcc & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dstAcc ^ srcAcc) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x06: { // SUBR S, D: D = (D >> 1) - S
                    int64_t dr = dstAcc >> 1;
                    int64_t res = sext56(dr - srcAcc);
                    bool carry = ((uint64_t(dr) & 0x00FFFFFFFFFFFFFFULL) < (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dr ^ srcAcc) & (dr ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x07: { // CMPM S, D: |D| - |S|
                    int64_t ad = dstAcc < 0 ? -dstAcc : dstAcc;
                    int64_t as = srcAcc < 0 ? -srcAcc : srcAcc;
                    int64_t diff = ad - as;
                    int64_t res = sext56(diff);
                    updateFlags(res, ad < as, diff != res);
                    return;
                }
                case 0x10: { // ADD S, D
                    int64_t res = sext56(dstAcc + srcAcc);
                    bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = ((~(dstAcc ^ srcAcc) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x11: { // RND D (convergent rounding respecting SR S0/S1 scaling mode)
                    int64_t raw = roundConv56(dstAcc, sr_);
                    int64_t res = sext56(raw);
                    outVal = res; hasDst = true;
                    updateFlagsBasic(res);
                    if (raw != res) sr_ |= SR_V | SR_L;
                    return;
                }
                case 0x12: { // ADDL S, D: D = (D << 1) + S
                    int64_t rawDl = static_cast<int64_t>(static_cast<uint64_t>(dstAcc) << 1);
                    int64_t dl = sext56(rawDl);
                    int64_t res = sext56(dl + srcAcc);
                    bool carry = (((uint64_t(dl) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = (dl != rawDl) || (((~(dl ^ srcAcc) & (dl ^ res)) & (1LL << 55)) != 0);
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x13: // CLR D
                    outVal = 0; hasDst = true;
                    updateFlagsBasic(0);
                    return;
                case 0x14: { // SUB S, D
                    int64_t res = sext56(dstAcc - srcAcc);
                    bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(srcAcc & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dstAcc ^ srcAcc) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x15: { // MAXM A, B (0x15, !dstIsB) / MAX A, B (0x1D, dstIsB)
                    if (dstIsB) {
                        // MAX A, B (0x1D): if (B - A) <= 0 then B = A, C = 1 else C = 0
                        if (a_ >= b_) { outVal = a_; hasDst = true; dstIsB = true; sr_ |= SR_C; }
                        else { sr_ &= uint16_t(~SR_C); }
                    } else {
                        // MAXM A, B (0x15): if (|B| - |A|) <= 0 then B = A, C = 1 else C = 0
                        int64_t aa = a_ < 0 ? -a_ : a_;
                        int64_t ab = b_ < 0 ? -b_ : b_;
                        if (aa >= ab) { outVal = a_; hasDst = true; dstIsB = true; sr_ |= SR_C; }
                        else { sr_ &= uint16_t(~SR_C); }
                    }
                    return;
                }
                case 0x16: { // SUBL S, D: D = (D << 1) - S
                    int64_t rawDl = static_cast<int64_t>(static_cast<uint64_t>(dstAcc) << 1);
                    int64_t dl = sext56(rawDl);
                    int64_t res = sext56(dl - srcAcc);
                    bool carry = ((uint64_t(dl) & 0x00FFFFFFFFFFFFFFULL) < (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (dl != rawDl) || (((dl ^ srcAcc) & (dl ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x17: { // NOT D (complements D1 only!)
                    uint32_t d1 = uint32_t((~(dstAcc >> 24)) & 0xFFFFFFu);
                    int64_t res = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    outVal = res; hasDst = true;
                    sr_ &= uint16_t(~(SR_V | SR_Z | SR_N));
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                case 0x20: { // ADD X, D (X = X1:X0 -> 48-bit signed)
                    int64_t s = (int64_t(sext24(x1_)) << 24) | int64_t(x0_ & 0xFFFFFFu);
                    int64_t res = sext56(dstAcc + s);
                    bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = ((~(dstAcc ^ s) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x21: { // ADC X, D
                    int64_t s = (int64_t(sext24(x1_)) << 24) | int64_t(x0_ & 0xFFFFFFu);
                    uint64_t c = (sr_ & SR_C) ? 1ULL : 0ULL;
                    int64_t full = dstAcc + s + int64_t(c);
                    int64_t res = sext56(full);
                    bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s) & 0x00FFFFFFFFFFFFFFULL) + c) >> 56) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, full != res);
                    return;
                }
                case 0x22: { // ASR D
                    bool c = (dstAcc & 1LL) != 0;
                    int64_t res = dstAcc >> 1;
                    outVal = res; hasDst = true;
                    updateFlags(res, c, false);
                    return;
                }
                case 0x23: { // LSR D (D1 only!)
                    uint32_t d1 = uint32_t((dstAcc >> 24) & 0xFFFFFFu);
                    bool c = (d1 & 1u) != 0;
                    d1 >>= 1;
                    int64_t res = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    outVal = res; hasDst = true;
                    sr_ &= uint16_t(~(SR_C | SR_V | SR_Z | SR_N));
                    if (c) sr_ |= SR_C;
                    if (d1 == 0) sr_ |= SR_Z;
                    return;
                }
                case 0x24: { // SUB X, D
                    int64_t s = (int64_t(sext24(x1_)) << 24) | int64_t(x0_ & 0xFFFFFFu);
                    int64_t res = sext56(dstAcc - s);
                    bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dstAcc ^ s) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x25: { // SBC X, D
                    int64_t s = (int64_t(sext24(x1_)) << 24) | int64_t(x0_ & 0xFFFFFFu);
                    uint64_t c = (sr_ & SR_C) ? 1ULL : 0ULL;
                    int64_t full = dstAcc - s - int64_t(c);
                    int64_t res = sext56(full);
                    bool carry = (uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) < ((uint64_t(s) & 0x00FFFFFFFFFFFFFFULL) + c);
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, full != res);
                    return;
                }
                case 0x26: { // ABS D
                    int64_t res = dstAcc < 0 ? sext56(-dstAcc) : dstAcc;
                    bool ovf = (dstAcc == (-1LL << 55));
                    outVal = res; hasDst = true;
                    updateFlagsBasic(res);
                    if (ovf) sr_ |= SR_V | SR_L;
                    return;
                }
                case 0x27: { // ROR D (D1 through C)
                    uint32_t d1 = uint32_t((dstAcc >> 24) & 0xFFFFFFu);
                    bool newC = (d1 & 1u) != 0;
                    d1 = (d1 >> 1) | ((sr_ & SR_C) ? 0x800000u : 0u);
                    int64_t res = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    outVal = res; hasDst = true;
                    sr_ &= uint16_t(~(SR_C | SR_V | SR_Z | SR_N));
                    if (newC) sr_ |= SR_C;
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                case 0x30: { // ADD Y, D
                    int64_t s = (int64_t(sext24(y1_)) << 24) | int64_t(y0_ & 0xFFFFFFu);
                    int64_t res = sext56(dstAcc + s);
                    bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = ((~(dstAcc ^ s) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x31: { // ADC Y, D
                    int64_t s = (int64_t(sext24(y1_)) << 24) | int64_t(y0_ & 0xFFFFFFu);
                    uint64_t c = (sr_ & SR_C) ? 1ULL : 0ULL;
                    int64_t full = dstAcc + s + int64_t(c);
                    int64_t res = sext56(full);
                    bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s) & 0x00FFFFFFFFFFFFFFULL) + c) >> 56) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, full != res);
                    return;
                }
                case 0x32: { // ASL D
                    bool c = (dstAcc < 0);
                    int64_t res = sext56(dstAcc << 1);
                    bool ovf = ((dstAcc < 0) != (res < 0));
                    outVal = res; hasDst = true;
                    updateFlags(res, c, ovf);
                    return;
                }
                case 0x33: { // LSL D (D1 only!)
                    uint32_t d1 = uint32_t((dstAcc >> 24) & 0xFFFFFFu);
                    bool c = (d1 & 0x800000u) != 0;
                    d1 = (d1 << 1) & 0xFFFFFFu;
                    int64_t res = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    outVal = res; hasDst = true;
                    sr_ &= uint16_t(~(SR_C | SR_V | SR_Z | SR_N));
                    if (c) sr_ |= SR_C;
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                case 0x34: { // SUB Y, D
                    int64_t s = (int64_t(sext24(y1_)) << 24) | int64_t(y0_ & 0xFFFFFFu);
                    int64_t res = sext56(dstAcc - s);
                    bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dstAcc ^ s) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 0x35: { // SBC Y, D
                    int64_t s = (int64_t(sext24(y1_)) << 24) | int64_t(y0_ & 0xFFFFFFu);
                    uint64_t c = (sr_ & SR_C) ? 1ULL : 0ULL;
                    int64_t full = dstAcc - s - int64_t(c);
                    int64_t res = sext56(full);
                    bool carry = (uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) < ((uint64_t(s) & 0x00FFFFFFFFFFFFFFULL) + c);
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, full != res);
                    return;
                }
                case 0x36: { // NEG D
                    int64_t res = sext56(-dstAcc);
                    bool ovf = (dstAcc == (-1LL << 55));
                    outVal = res; hasDst = true;
                    updateFlags(res, dstAcc != 0, ovf);
                    return;
                }
                case 0x37: { // ROL D (D1 through C)
                    uint32_t d1 = uint32_t((dstAcc >> 24) & 0xFFFFFFu);
                    bool newC = (d1 & 0x800000u) != 0;
                    d1 = ((d1 << 1) & 0xFFFFFFu) | ((sr_ & SR_C) ? 1u : 0u);
                    int64_t res = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    outVal = res; hasDst = true;
                    sr_ &= uint16_t(~(SR_C | SR_V | SR_Z | SR_N));
                    if (newC) sr_ |= SR_C;
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                default:
                    unknownOpCount_++;
                    lastUnknownOp_ = b;
                    lastUnknownPc_ = pc_;
                    return;
            }
        } else {
            // 0x40..0x7F: JJ = (b >> 4) & 3 -> {X0, Y0, X1, Y1}
            uint8_t jj = uint8_t((b >> 4) & 3u);
            uint32_t s24 = (jj == 0) ? x0_ : (jj == 1 ? y0_ : (jj == 2 ? x1_ : y1_));
            int64_t s56 = int64_t(sext24(s24)) << 24;
            switch (b & 7u) {
                case 0: { // ADD J, D
                    int64_t res = sext56(dstAcc + s56);
                    bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s56) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = ((~(dstAcc ^ s56) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 1: // TFR J, D (does NOT modify CCR!)
                    outVal = s56; hasDst = true;
                    return;
                case 2: { // OR J, D (D1 only!)
                    uint32_t d1 = uint32_t(((dstAcc >> 24) | s24) & 0xFFFFFFu);
                    outVal = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    hasDst = true;
                    sr_ &= uint16_t(~(SR_V | SR_Z | SR_N));
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                case 3: { // EOR J, D (D1 only!)
                    uint32_t d1 = uint32_t(((dstAcc >> 24) ^ s24) & 0xFFFFFFu);
                    outVal = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    hasDst = true;
                    sr_ &= uint16_t(~(SR_V | SR_Z | SR_N));
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                case 4: { // SUB J, D
                    int64_t res = sext56(dstAcc - s56);
                    bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s56 & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dstAcc ^ s56) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    outVal = res; hasDst = true;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 5: { // CMP J, D (D - J)
                    int64_t res = sext56(dstAcc - s56);
                    bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s56 & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dstAcc ^ s56) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                    updateFlags(res, carry, ovf);
                    return;
                }
                case 6: { // AND J, D (D1 only!)
                    uint32_t d1 = uint32_t(((dstAcc >> 24) & s24) & 0xFFFFFFu);
                    outVal = sext56((dstAcc & ~0x0000FFFFFF000000LL) | (int64_t(d1) << 24));
                    hasDst = true;
                    sr_ &= uint16_t(~(SR_V | SR_Z | SR_N));
                    if (d1 == 0) sr_ |= SR_Z;
                    if (d1 & 0x800000u) sr_ |= SR_N;
                    return;
                }
                case 7: { // CMPM J, D (|D| - |J|)
                    int64_t ad = dstAcc < 0 ? -dstAcc : dstAcc;
                    int64_t as = s56 < 0 ? -s56 : s56;
                    int64_t diff = ad - as;
                    int64_t res = sext56(diff);
                    updateFlags(res, ad < as, diff != res);
                    return;
                }
            }
        }
    } else {
        // Multiply / MAC ALU operations (bit 7 == 1)
        uint8_t qqq = uint8_t((b >> 4) & 7u);
        int32_t s1 = 0, s2 = 0;
        switch (qqq) {
            case 0: s1 = sext24(x0_); s2 = sext24(x0_); break;
            case 1: s1 = sext24(y0_); s2 = sext24(y0_); break;
            case 2: s1 = sext24(x1_); s2 = sext24(x0_); break;
            case 3: s1 = sext24(y1_); s2 = sext24(y0_); break;
            case 4: s1 = sext24(x0_); s2 = sext24(y1_); break;
            case 5: s1 = sext24(y0_); s2 = sext24(x0_); break;
            case 6: s1 = sext24(x1_); s2 = sext24(y0_); break;
            case 7: s1 = sext24(y1_); s2 = sext24(x1_); break;
        }
        int64_t prod = (int64_t(s1) * int64_t(s2)) << 1;
        if (b & 0x04u) prod = -prod; // Negative sign (-)

        int64_t res = 0;
        bool ovf = false;
        uint8_t op2 = uint8_t(b & 3u);
        if (op2 == 0) { // MPY
            res = sext56(prod);
        } else if (op2 == 1) { // MPYR
            int64_t raw = roundConv56(prod, sr_);
            res = sext56(raw);
            ovf = (raw != res);
        } else if (op2 == 2) { // MAC
            res = sext56(dstAcc + prod);
            ovf = ((~(dstAcc ^ prod) & (dstAcc ^ res)) & (1LL << 55)) != 0;
        } else { // MACR
            int64_t raw = roundConv56(dstAcc + prod, sr_);
            res = sext56(raw);
            ovf = (raw != res);
        }
        outVal = res;
        hasDst = true;
        updateFlagsBasic(res);
        if (NL1_UNLIKELY(ovf)) sr_ |= SR_V | SR_L;
    }
}

inline void Dsp56002::execParallelMove(uint32_t op, bool& writeA, int64_t& valA, bool& writeB, int64_t& valB) {
    writeA = false;
    writeB = false;

    auto setRegDeferred = [&](uint8_t reg, uint32_t v) {
        v &= 0xFFFFFFu;
        if (reg == 0x0E) { writeA = true; valA = int64_t(sext24(v)) << 24; }
        else if (reg == 0x0F) { writeB = true; valB = int64_t(sext24(v)) << 24; }
        else if (reg == 0x08) { writeA = true; valA = (a_ & ~0xFFFFFFLL) | int64_t(v); }
        else if (reg == 0x09) { writeB = true; valB = (b_ & ~0xFFFFFFLL) | int64_t(v); }
        else if (reg == 0x0A) { writeA = true; valA = sext56((a_ & 0x00FFFFFFFFFFFFLL) | (int64_t(v & 0xFFu) << 48)); }
        else if (reg == 0x0B) { writeB = true; valB = sext56((b_ & 0x00FFFFFFFFFFFFLL) | (int64_t(v & 0xFFu) << 48)); }
        else if (reg == 0x0C) { writeA = true; valA = sext56((a_ & ~0x0000FFFFFF000000LL) | (int64_t(v) << 24)); }
        else if (reg == 0x0D) { writeB = true; valB = sext56((b_ & ~0x0000FFFFFF000000LL) | (int64_t(v) << 24)); }
        else writeReg6(reg, v);
    };

    const uint8_t top4 = uint8_t((op >> 20) & 0xFu);

    if (top4 == 0x2 || top4 == 0x3) {
        // 0010 00.. = NOP / R-update / Reg-to-Reg; 001d dddd iiii iiii = Move #ii, D
        uint8_t top8 = uint8_t((op >> 16) & 0xFFu);
        if (top8 >= 0x24u) {
            uint8_t dd = uint8_t(top8 & 0x1Fu);
            uint32_t ii = (op >> 8) & 0xFFu;
            // DSP56000FM MOVE #xx, D: only X0..Y1 (4..7) and A/B (14..15) take the 8-bit immediate as a
            // signed fraction in bits 23..16; A0..B2 (8..13) and R0..N7 (16..31) receive an unsigned integer in bits 7..0.
            const bool isFracDst = (dd >= 0x04u && dd <= 0x07u) || dd == 0x0Eu || dd == 0x0Fu;
            uint32_t val = isFracDst ? (ii << 16) : ii;
            setRegDeferred(dd, val);
        } else if ((op & 0xFFFF00u) == 0x200000u) {
            // No parallel move
        } else if ((op & 0xFFE000u) == 0x204000u) {
            // Address register update: MOVE (Rn)+ / (Rn)- / (Rn)+Nn / (Rn)-Nn
            uint8_t mmrrr = uint8_t((op >> 8) & 0x1Fu);
            bool usedExt = false; uint32_t imm = 0;
            (void)evalEA(mmrrr, usedExt, imm);
        } else {
            // Register-to-register move: 0010 00ee eeed dddd
            uint8_t src = uint8_t((op >> 13) & 0x1Fu);
            uint8_t dst = uint8_t((op >> 8) & 0x1Fu);
            uint32_t v = readReg6(src);
            setRegDeferred(dst, v);
        }
        return;
    }

    if (top4 == 0x1) {
        // X:ea + R (bit 14 == 0) or R + Y:ea (bit 14 == 1)
        uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
        bool isRead = (op & 0x008000u) != 0;
        bool isRY = (op & 0x004000u) != 0;
        bool usedExt = false;
        uint32_t immVal = 0;
        uint16_t addr = evalEA(mmrrr, usedExt, immVal);
        bool isImm = usedExt && ((mmrrr & 7u) == 4u);

        if (!isRY) {
            // X:ea <-> D1 (bits 19..18: X0,X1,A,B), S2 (bit 17: A,B) -> D2 (bit 16: Y0,Y1)
            static constexpr uint8_t kXRegs[4] = {0x04, 0x05, 0x0E, 0x0F};
            uint8_t r1 = kXRegs[(op >> 18) & 3u];
            uint8_t s2 = (op & 0x020000u) ? 0x0F : 0x0E;
            uint8_t d2 = (op & 0x010000u) ? 0x07 : 0x06;
            uint32_t v2 = readReg6(s2);
            if (isRead) {
                uint32_t v1 = isImm ? immVal : readMemX(addr);
                setRegDeferred(r1, v1);
            } else {
                uint32_t v1 = readReg6(r1);
                writeMemX(addr, v1);
            }
            setRegDeferred(d2, v2);
        } else {
            // S1 (bit 19: A,B) -> D1 (bit 18: X0,X1), Y:ea <-> D2 (bits 17..16: Y0,Y1,A,B)
            static constexpr uint8_t kYRegs[4] = {0x06, 0x07, 0x0E, 0x0F};
            uint8_t s1 = (op & 0x080000u) ? 0x0F : 0x0E;
            uint8_t d1 = (op & 0x040000u) ? 0x05 : 0x04;
            uint8_t r2 = kYRegs[(op >> 16) & 3u];
            uint32_t v1 = readReg6(s1);
            if (isRead) {
                uint32_t v2 = isImm ? immVal : readMemY(addr);
                setRegDeferred(r2, v2);
            } else {
                uint32_t v2 = readReg6(r2);
                writeMemY(addr, v2);
            }
            setRegDeferred(d1, v1);
        }
        return;
    }

    if (top4 >= 0x4 && top4 <= 0x7) {
        // L: move, X: move, or Y: move
        bool isRead = (op & 0x008000u) != 0;
        bool isEA = (op & 0x004000u) != 0;
        bool usedExt = false;
        uint32_t immVal = 0;
        uint16_t addr = 0;
        bool isImm = false;
        if (isEA) {
            uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
            addr = evalEA(mmrrr, usedExt, immVal);
            isImm = usedExt && ((mmrrr & 7u) == 4u);
        } else {
            addr = uint16_t((op >> 8) & 0x3Fu);
        }

        if ((op & 0xF40000u) == 0x400000u) {
            // L: Long Memory Move
            uint8_t lll = uint8_t((((op >> 19) & 1u) << 2) | ((op >> 16) & 3u));
            if (isRead) {
                uint32_t vx = readMemX(addr);
                uint32_t vy = readMemY(addr);
                switch (lll) {
                    case 0: writeA = true; valA = sext56((a_ & 0xFF000000000000LL) | (int64_t(vx) << 24) | int64_t(vy)); break; // A10
                    case 1: writeB = true; valB = sext56((b_ & 0xFF000000000000LL) | (int64_t(vx) << 24) | int64_t(vy)); break; // B10
                    case 2: x1_ = vx; x0_ = vy; break; // X
                    case 3: y1_ = vx; y0_ = vy; break; // Y
                    case 4: writeA = true; valA = (int64_t(sext24(vx)) << 24) | int64_t(vy); break; // A
                    case 5: writeB = true; valB = (int64_t(sext24(vx)) << 24) | int64_t(vy); break; // B
                    case 6: writeA = true; valA = int64_t(sext24(vx)) << 24; writeB = true; valB = int64_t(sext24(vy)) << 24; break; // AB
                    case 7: writeB = true; valB = int64_t(sext24(vx)) << 24; writeA = true; valA = int64_t(sext24(vy)) << 24; break; // BA
                }
            } else {
                uint32_t vx = 0, vy = 0;
                auto readLim48 = [&](int64_t acc) {
                    int64_t v = acc;
                    if (NL1_UNLIKELY((sr_ & (SR_S0 | SR_S1)) != 0)) v = (sr_ & SR_S1) ? (v << 1) : (v >> 1);
                    if (NL1_UNLIKELY(uint64_t(v >> 47) + 1ULL > 1ULL)) {
                        sr_ |= SR_L;
                        if (v >= 0) { vx = 0x7FFFFFu; vy = 0xFFFFFFu; }
                        else        { vx = 0x800000u; vy = 0x000000u; }
                        return;
                    }
                    vx = uint32_t((v >> 24) & 0xFFFFFFu);
                    vy = uint32_t(v & 0xFFFFFFu);
                };
                switch (lll) {
                    case 0: vx = uint32_t((a_ >> 24) & 0xFFFFFFu); vy = uint32_t(a_ & 0xFFFFFFu); break;
                    case 1: vx = uint32_t((b_ >> 24) & 0xFFFFFFu); vy = uint32_t(b_ & 0xFFFFFFu); break;
                    case 2: vx = x1_; vy = x0_; break;
                    case 3: vx = y1_; vy = y0_; break;
                    case 4: readLim48(a_); break;
                    case 5: readLim48(b_); break;
                    case 6: vx = readAccum24Limited(a_); vy = readAccum24Limited(b_); break;
                    case 7: vx = readAccum24Limited(b_); vy = readAccum24Limited(a_); break;
                }
                writeMemX(addr, vx);
                writeMemY(addr, vy);
            }
        } else {
            // Single X: or Y: move
            bool isY = (op & 0x080000u) != 0;
            uint8_t reg = uint8_t((((op >> 20) & 3u) << 3) | ((op >> 16) & 7u));
            if (isRead) {
                uint32_t v = isImm ? immVal : (isY ? readMemY(addr) : readMemX(addr));
                setRegDeferred(reg, v);
            } else {
                uint32_t v = readReg6(reg);
                if (isY) writeMemY(addr, v); else writeMemX(addr, v);
            }
        }
        return;
    }

    if (top4 >= 0x8) {
        // Dual X: and Y: Memory Data Move (bit 23 == 1)
        // bit 22 = Wy (1=read Y, 0=write Y), bits 21..20 = mm_y
        // bits 19..18 = ee (X reg: X0,X1,A,B), bits 17..16 = ff (Y reg: Y0,Y1,A,B)
        // bit 15 = Wx (1=read X, 0=write X), bits 14..13 = rr_y (opposite bank of Rx)
        // bits 12..11 = MM_x, bits 10..8 = RRR_x
        static constexpr uint8_t kXRegs[4] = {0x04, 0x05, 0x0E, 0x0F};
        static constexpr uint8_t kYRegs[4] = {0x06, 0x07, 0x0E, 0x0F};

        bool wy = (op & 0x400000u) != 0;
        bool wx = (op & 0x008000u) != 0;
        uint8_t mmy = uint8_t((op >> 20) & 3u);
        uint8_t rxReg = kXRegs[(op >> 18) & 3u];
        uint8_t ryReg = kYRegs[(op >> 16) & 3u];
        uint8_t rrx = uint8_t((op >> 8) & 7u);
        uint8_t mmx = uint8_t((op >> 11) & 3u);
        uint8_t rry = uint8_t(((rrx < 4u) ? 4u : 0u) | ((op >> 13) & 3u));

        uint16_t addrX = evalDualEA(mmx, rrx);
        uint16_t addrY = evalDualEA(mmy, rry);

        // Read before write for simultaneous transfer semantics
        uint32_t valX = wx ? readMemX(addrX) : readReg6(rxReg);
        uint32_t valY = wy ? readMemY(addrY) : readReg6(ryReg);

        if (wx) setRegDeferred(rxReg, valX); else writeMemX(addrX, valX);
        if (wy) setRegDeferred(ryReg, valY); else writeMemY(addrY, valY);
    }
}

inline void Dsp56002::execInstruction(uint32_t op, bool inFastInt) {
    if (op == 0x000000u) return; // NOP

    if ((op >> 20) != 0) {
        // Parallel ALU + Parallel Data Move!
        // Both ALU and Parallel Move read old register state before either writes.
        const uint8_t aluByte = uint8_t(op & 0xFFu);
        int64_t aluVal = 0;
        bool aluHasDst = false;
        bool aluDstIsB = false;
        if (aluByte != 0) {
            execAlu(aluByte, aluVal, aluHasDst, aluDstIsB);
        }

        bool pmWriteA = false, pmWriteB = false;
        int64_t pmValA = 0, pmValB = 0;
        execParallelMove(op, pmWriteA, pmValA, pmWriteB, pmValB);

        if (aluHasDst) {
            if (aluDstIsB) b_ = aluVal; else a_ = aluVal;
        }
        // Parallel move takes priority if both target same accumulator
        if (pmWriteA) a_ = pmValA;
        if (pmWriteB) b_ = pmValB;
        return;
    }

    // Non-parallel control / MOVEP / MOVEC / MOVEM / Tcc / DIV / DO / REP / JMP / JSR / Bit ops
    const uint8_t hi8 = uint8_t((op >> 16) & 0xFFu);

    switch (hi8) {
        case 0x00: {
            if (op == 0x00000Cu) { // RTS
                uint16_t retPc = 0, retSr = 0;
                stackPop(retPc, retSr);
                pc_ = retPc;
                return;
            }
            if (op == 0x000004u) { // RTI
                uint16_t retPc = 0, retSr = 0;
                stackPop(retPc, retSr);
                pc_ = retPc;
                sr_ = retSr;
                return;
            }
            if (op == 0x00008Cu) { // ENDDO
                uint16_t d1, d2;
                stackPop(d1, d2);
                sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                stackPop(la_, lc_);
                return;
            }
            if ((op & 0xFF00FCu) == 0x0000B8u) { // ANDI #ii, MR/CCR/OMR
                uint8_t ii = uint8_t((op >> 8) & 0xFFu);
                uint8_t ee = uint8_t(op & 3u);
                if (ee == 0) sr_ = uint16_t((sr_ & 0x00FFu) | ((sr_ & (uint16_t(ii) << 8)) & 0xFF00u));
                else if (ee == 1) sr_ = uint16_t((sr_ & 0xFF00u) | (sr_ & ii));
                else if (ee == 2) omr_ &= ii;
                return;
            }
            if ((op & 0xFF00FCu) == 0x0000F8u) { // ORI #ii, MR/CCR/OMR
                uint8_t ii = uint8_t((op >> 8) & 0xFFu);
                uint8_t ee = uint8_t(op & 3u);
                if (ee == 0) sr_ |= uint16_t(ii) << 8;
                else if (ee == 1) sr_ |= ii;
                else if (ee == 2) omr_ |= ii;
                return;
            }
            break;
        }

        case 0x01: {
            if ((op & 0xFFFFC0u) == 0x018040u) {
                // DIV S, D: 0000 0001 1000 0000 01JJ d000
                uint8_t jj = uint8_t((op >> 4) & 3u);
                bool dstIsB = (op & 0x08u) != 0;
                uint32_t s24 = (jj == 0) ? x0_ : (jj == 1 ? y0_ : (jj == 2 ? x1_ : y1_));
                int64_t s56 = int64_t(sext24(s24)) << 24;
                int64_t& acc = dstIsB ? b_ : a_;

                bool diffSign = ((acc < 0) != (s56 < 0));
                uint64_t shiftedU = (uint64_t(acc) << 1) | ((sr_ & SR_C) ? 1ULL : 0ULL);
                int64_t shifted = sext56(int64_t(shiftedU));
                // Add/sub only affects upper 32 bits (A2:A1); A0 keeps shifted quotient bits!
                int64_t res = diffSign ? sext56(shifted + s56) : sext56(shifted - s56);
                // DSP56000FM DIV: C is set if bit 55 of the result is cleared (independent of divisor sign).
                bool newC = (res >= 0);
                acc = res;
                if (newC) sr_ |= SR_C; else sr_ &= uint16_t(~SR_C);
                return;
            }
            break;
        }

        case 0x02:
        case 0x03: {
            // Tcc S1, D1 [S2, D2]
            // 0x02: 0000 0010 cccc 0000 0JJJ d000
            // 0x03: 0000 0011 cccc 0ttt 0JJJ dTTT
            uint8_t cc = uint8_t((op >> 12) & 0xFu);
            if (testCond(cc)) {
                bool dstIsB = (op & 0x08u) != 0;
                uint8_t jjj = uint8_t((op >> 4) & 7u);
                int64_t srcVal = 0;
                switch (jjj) {
                    case 0: srcVal = dstIsB ? a_ : b_; break;
                    case 4: srcVal = int64_t(sext24(x0_)) << 24; break;
                    case 5: srcVal = int64_t(sext24(y0_)) << 24; break;
                    case 6: srcVal = int64_t(sext24(x1_)) << 24; break;
                    case 7: srcVal = int64_t(sext24(y1_)) << 24; break;
                    default: break;
                }
                if (dstIsB) b_ = srcVal; else a_ = srcVal;
                if (hi8 == 0x03) {
                    uint8_t ttt = uint8_t((op >> 8) & 7u);
                    uint8_t TTT = uint8_t(op & 7u);
                    r_[TTT] = r_[ttt];
                }
            }
            return;
        }

        case 0x04:
        case 0x05: {
            if ((op & 0xFFE0E0u) == 0x044000u) {
                // LUA ea, D
                uint8_t mmrrr = uint8_t((op >> 8) & 0x1Fu);
                uint8_t dst = uint8_t(op & 0x1Fu);
                uint8_t r = uint8_t(mmrrr & 7u);
                uint16_t saved = r_[r];
                bool dummy = false; uint32_t dImm = 0;
                (void)evalEA(mmrrr, dummy, dImm);
                uint16_t res = r_[r];
                r_[r] = saved;
                if (dst < 16) r_[dst & 7u] = res;
                else if (dst < 24) r_[dst & 7u] = res;
                else n_[dst & 7u] = res;
                return;
            }
            if ((op & 0xFF00E0u) == 0x0500A0u) {
                // MOVEC #xx, D_ctrl (0000 0101 iiii iiii 101D DDDD)
                uint8_t dCtrl = uint8_t(0x20u | (op & 0x1Fu));
                uint32_t ii = (op >> 8) & 0xFFu;
                writeReg6(dCtrl, ii);
                return;
            }
            if ((op & 0xFF40E0u) == 0x0440A0u) {
                // MOVEC S, D (reg <-> ctrl: 0000 0100 W1ee eeee 101D DDDD)
                bool toCtrl = (op & 0x008000u) != 0;
                uint8_t regE = uint8_t((op >> 8) & 0x3Fu);
                uint8_t dCtrl = uint8_t(0x20u | (op & 0x1Fu));
                if (toCtrl) writeReg6(dCtrl, readReg6(regE));
                else writeReg6(regE, readReg6(dCtrl));
                return;
            }
            if ((op & 0xFE00A0u) == 0x040020u) {
                // MOVEC X/Y:ea or X/Y:aa or #xxxx <-> D_ctrl
                bool toCtrl = (op & 0x008000u) != 0;
                bool isEA = (op & 0x004000u) != 0;
                bool isY = (op & 0x000040u) != 0;
                uint8_t dCtrl = uint8_t(0x20u | (op & 0x1Fu));
                bool usedExt = false; uint32_t immVal = 0;
                uint16_t addr = 0;
                bool isImm = false;
                if (isEA) {
                    uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
                    addr = evalEA(mmrrr, usedExt, immVal);
                    isImm = usedExt && ((mmrrr & 7u) == 4u);
                } else {
                    addr = uint16_t((op >> 8) & 0x3Fu);
                }
                if (toCtrl) {
                    uint32_t v = isImm ? immVal : (isY ? readMemY(addr) : readMemX(addr));
                    writeReg6(dCtrl, v);
                } else {
                    uint32_t v = readReg6(dCtrl);
                    if (isY) writeMemY(addr, v); else writeMemX(addr, v);
                }
                return;
            }
            break;
        }

        case 0x06: {
            // DO and REP instructions
            if ((op & 0xFF00F0u) == 0x060080u) {
                // DO #xxx, endAddr (0000 0110 iiii iiii 1000 hhhh + endAddr)
                uint16_t cnt = uint16_t(((op >> 8) & 0xFFu) | ((op & 0x0Fu) << 8));
                uint16_t endAddr = uint16_t(pMem_[pc_++] & 0xFFFFu);
                stackPush(la_, lc_);
                la_ = endAddr;
                lc_ = cnt;
                stackPush(pc_, sr_);
                sr_ |= SR_LF;
                return;
            }
            if ((op & 0xFF00F0u) == 0x0600A0u) {
                // REP #xxx (0000 0110 iiii iiii 1010 hhhh)
                uint16_t cnt = uint16_t(((op >> 8) & 0xFFu) | ((op & 0x0Fu) << 8));
                repActive_ = true;
                repCount_ = cnt;
                repPc_ = pc_;
                return;
            }
            if ((op & 0xFFC0FFu) == 0x06C020u) {
                // REP S_reg
                uint32_t cnt = readReg6(uint8_t((op >> 8) & 0x3Fu)) & 0xFFFFu;
                repActive_ = true;
                repCount_ = uint16_t(cnt);
                repPc_ = pc_;
                return;
            }
            break;
        }

        case 0x07: {
            // MOVEM P:ea <-> D_reg (0000 0111 W1mm mrrr 10dd dddd or W0aa aaaa 00dd dddd)
            bool isRead = (op & 0x008000u) != 0; // 1 = P: -> reg, 0 = reg -> P:
            bool isEA = (op & 0x000080u) != 0;
            uint8_t reg = uint8_t(op & 0x3Fu);
            uint16_t addr = 0;
            if (isEA) {
                bool usedExt = false; uint32_t immVal = 0;
                addr = evalEA(uint8_t((op >> 8) & 0x3Fu), usedExt, immVal);
            } else {
                addr = uint16_t((op >> 8) & 0x3Fu);
            }
            if (isRead) writeReg6(reg, pMem_[addr] & 0xFFFFFFu);
            else {
                uint32_t w = readReg6(reg) & 0xFFFFFFu;
                pMem_[addr] = w;
                idleHoldoff_ = kIdleVerifySamples;
                if (addr < 512u) decodeSlot(addr, w);
            }
            return;
        }

        case 0x08:
        case 0x09: {
            // MOVEP:
            // bit 16 = peripheral space (0 = X:pp, 1 = Y:pp)
            // bit 15 = W (0 = pp -> dst, 1 = src -> pp)
            // bit 7  = 1: X/Y:ea <-> pp (bit 6 = EA space 0=X, 1=Y; mmrrr = bits 13..8)
            // bit 7  = 0: reg <-> pp (reg = bits 13..8)
            bool periphY = (op & 0x010000u) != 0;
            bool writeToPeriph = (op & 0x008000u) != 0;
            uint16_t pp = uint16_t(0xFFC0u | (op & 0x3Fu));
            if (op & 0x000080u) {
                bool eaY = (op & 0x000040u) != 0;
                uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
                bool usedExt = false; uint32_t immVal = 0;
                uint16_t addr = evalEA(mmrrr, usedExt, immVal);
                bool isImm = usedExt && ((mmrrr & 7u) == 4u);
                if (writeToPeriph) {
                    uint32_t v = isImm ? immVal : (eaY ? readMemY(addr) : readMemX(addr));
                    if (periphY) writeMemY(pp, v); else writeMemX(pp, v);
                } else {
                    uint32_t v = periphY ? readMemY(pp) : readMemX(pp);
                    if (eaY) writeMemY(addr, v); else writeMemX(addr, v);
                }
            } else {
                uint8_t reg = uint8_t((op >> 8) & 0x3Fu);
                if (writeToPeriph) {
                    uint32_t v = readReg6(reg);
                    if (periphY) writeMemY(pp, v); else writeMemX(pp, v);
                } else {
                    uint32_t v = periphY ? readMemY(pp) : readMemX(pp);
                    writeReg6(reg, v);
                }
            }
            return;
        }

        case 0x0A:
        case 0x0B: {
            // Bit test / manipulation / Jump-on-bit / Long JMP / Long JSR
            if (op == 0x0AF080u) { // JMP xxxx
                pc_ = uint16_t(pMem_[pc_] & 0xFFFFu);
                return;
            }
            if (op == 0x0BF080u) { // JSR xxxx
                uint16_t target = uint16_t(pMem_[pc_++] & 0xFFFFu);
                stackPush(pc_, sr_);
                pc_ = target;
                return;
            }
            if ((op & 0xFFFFF0u) == 0x0AF0A0u) { // Jcc xxxx
                uint16_t target = uint16_t(pMem_[pc_++] & 0xFFFFu);
                if (testCond(uint8_t(op & 0xFu))) pc_ = target;
                return;
            }
            if ((op & 0xFFFFF0u) == 0x0BF0A0u) { // JScc xxxx
                uint16_t target = uint16_t(pMem_[pc_++] & 0xFFFFu);
                if (testCond(uint8_t(op & 0xFu))) { stackPush(pc_, sr_); pc_ = target; }
                return;
            }

            uint8_t bitNum = uint8_t(op & 0x1Fu);
            uint32_t bitMask = 1u << bitNum;

            // JCLR / JSET (0x0A) and JSCLR / JSSET (0x0B); register form has bit 6 == 0 (bit 6 == 1 is BCLR/BSET/BCHG/BTST #n, D)
            if ((hi8 == 0x0A || hi8 == 0x0B) &&
                (((op & 0x00C000u) != 0x00C000u && (op & 0x000080u) != 0) || (op & 0x00C0C0u) == 0x00C000u)) {
                bool isJset = (op & 0x000020u) != 0;
                uint16_t target = uint16_t(pMem_[pc_++] & 0xFFFFu);
                uint32_t val = 0;
                if ((op & 0x00C000u) == 0x00C000u && !(op & 0x000080u)) {
                    // Register JCLR/JSET/JSCLR/JSSET #b, D, xxxx (e.g. 0x0ACF00 = JCLR #0, B, $0050)
                    val = readReg6(uint8_t((op >> 8) & 0x3Fu));
                } else if ((op & 0x00C000u) == 0x008000u) {
                    // Peripheral pp: 0xFFC0 | bits 13..8
                    uint16_t pp = uint16_t(0xFFC0u | ((op >> 8) & 0x3Fu));
                    bool isY = (op & 0x000040u) != 0;
                    val = isY ? readMemY(pp) : readMemX(pp);
                } else if ((op & 0x00C000u) == 0x000000u) {
                    // Short abs aa
                    uint16_t aa = uint16_t((op >> 8) & 0x3Fu);
                    bool isY = (op & 0x000040u) != 0;
                    val = isY ? readMemY(aa) : readMemX(aa);
                } else {
                    bool usedExt = false; uint32_t imm = 0;
                    uint16_t addr = evalEA(uint8_t((op >> 8) & 0x3Fu), usedExt, imm);
                    bool isY = (op & 0x000040u) != 0;
                    val = isY ? readMemY(addr) : readMemX(addr);
                }
                bool bitIsSet = (val & bitMask) != 0;
                if (bitIsSet == isJset) {
                    if (hi8 == 0x0B) stackPush(pc_, sr_);
                    pc_ = target;
                }
                return;
            }

            // BCLR / BSET (0x0A, bit 7==0) and BCHG / BTST (0x0B, bit 7==0)
            if ((op & 0x000080u) == 0) {
                bool isY = (op & 0x000040u) != 0;
                bool opBit5 = (op & 0x000020u) != 0;
                uint8_t mode2 = uint8_t((op >> 14) & 3u);
                uint32_t val = 0;
                uint16_t addr = 0;
                uint8_t reg = uint8_t((op >> 8) & 0x3Fu);

                if (mode2 == 0) { // aa
                    addr = reg;
                    val = isY ? readMemY(addr) : readMemX(addr);
                } else if (mode2 == 2) { // pp
                    addr = uint16_t(0xFFC0u | reg);
                    val = isY ? readMemY(addr) : readMemX(addr);
                } else if (mode2 == 3) { // reg
                    val = readReg6(reg);
                } else { // ea
                    bool usedExt = false; uint32_t imm = 0;
                    addr = evalEA(reg, usedExt, imm);
                    val = isY ? readMemY(addr) : readMemX(addr);
                }

                // Set Carry C to the OLD value of the tested bit!
                if (val & bitMask) sr_ |= SR_C; else sr_ &= uint16_t(~SR_C);

                uint32_t newVal = val;
                bool writeBack = true;
                if (hi8 == 0x0A) {
                    newVal = opBit5 ? (val | bitMask) : (val & ~bitMask); // BSET / BCLR
                } else {
                    if (opBit5) writeBack = false;                        // BTST
                    else newVal = val ^ bitMask;                          // BCHG
                }
                if (writeBack) {
                    if (mode2 == 3) writeReg6(reg, newVal);
                    else if (isY) writeMemY(addr, newVal);
                    else writeMemX(addr, newVal);
                }
                return;
            }
            break;
        }

        case 0x0C: // JMP imm12
            pc_ = uint16_t(op & 0x0FFFu);
            return;

        case 0x0D: // JSR imm12
            stackPush(pc_, sr_);
            pc_ = uint16_t(op & 0x0FFFu);
            return;

        case 0x0E: // Jcc imm12
            if (testCond(uint8_t((op >> 12) & 0xFu))) {
                pc_ = uint16_t(op & 0x0FFFu);
            }
            return;

        case 0x0F: // JScc imm12
            if (testCond(uint8_t((op >> 12) & 0xFu))) {
                stackPush(pc_, sr_);
                pc_ = uint16_t(op & 0x0FFFu);
            }
            return;

        default:
            break;
    }

    (void)inFastInt;
    unknownOpCount_++;
    lastUnknownOp_ = op;
    lastUnknownPc_ = uint16_t(pc_ - 1u);
}

int Dsp56002::step() {
    if (!running_) return 1;

    // Service pending Host Command if enabled
    if (!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u)) {
        serviceHostCommand();
    }

    uint16_t curPc = pc_;
    uint32_t op = pMem_[pc_++] & 0xFFFFFFu;
    totalInstructions_++;

    if (repActive_) {
        uint32_t iters = (repCount_ == 0u) ? 65536u : uint32_t(repCount_);
        repActive_ = false;
        for (uint32_t i = 0; i < iters; ++i) {
            if (i > 0) totalInstructions_++;
            execInstruction(op, false);
        }
        // Check DO loop end after REP finishes
        if ((sr_ & SR_LF) && curPc == la_) {
            if (lc_ != 1u) {
                lc_--;
                pc_ = ssh_[sp_];
            } else {
                uint16_t d1, d2;
                stackPop(d1, d2);
                sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                stackPop(la_, lc_);
            }
        }
        if ((cvr_ & 0x80u) && (hcr_ & 0x04u)) {
            serviceHostCommand();
        }
        return int(iters);
    }

    execInstruction(op, false);

    // Hardware DO loop check: if we just executed the instruction at LA (end of loop)
    if ((sr_ & SR_LF) && curPc == la_) {
        if (lc_ != 1u) {
            lc_--;
            pc_ = ssh_[sp_];
        } else {
            uint16_t d1, d2;
            stackPop(d1, d2);
            sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
            stackPop(la_, lc_);
        }
    }

    if (!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u)) {
        serviceHostCommand();
    }

    return 1;
}

NL1_FORCEINLINE void Dsp56002::execAluFast(uint8_t b, int64_t& outVal, bool& hasDst, bool& dstIsB) {
    dstIsB = (b & 0x08u) != 0;
    if (b & 0x80u) {
        // Fast path for MPY / MPYR / MAC / MACR
        const uint32_t xy[4] = { x0_, x1_, y0_, y1_ };
        static constexpr uint8_t kS1[8] = { 0, 2, 1, 3, 0, 2, 1, 3 };
        static constexpr uint8_t kS2[8] = { 0, 2, 0, 2, 3, 0, 2, 1 };
        const uint8_t q = uint8_t((b >> 4) & 7u);
        const int32_t s1 = sext24(xy[kS1[q]]);
        const int32_t s2 = sext24(xy[kS2[q]]);
        int64_t prod = (int64_t(s1) * int64_t(s2)) << 1;
        if (b & 0x04u) prod = -prod;
        const int64_t acc = dstIsB ? b_ : a_;
        const bool isMac = (b & 2u) != 0;
        const bool isRnd = (b & 1u) != 0;
        int64_t raw = isMac ? (acc + prod) : prod;
        if (isRnd) {
            raw = roundConv56(raw, sr_);
        }
        const int64_t res = sext56(raw);
        const bool ovf = (raw != res);
        outVal = res;
        hasDst = true;
        updateFlagsBasic(res);
        if (NL1_UNLIKELY(ovf)) sr_ |= SR_V | SR_L;
        return;
    }
    const int64_t dstAcc = dstIsB ? b_ : a_;
    if (b & 0x40u) {
        const uint32_t xy[4] = { x0_, y0_, x1_, y1_ };
        const uint32_t s24 = xy[(b >> 4) & 3u];
        const int64_t s56 = int64_t(sext24(s24)) << 24;
        switch (b & 7u) {
            case 0: { // ADD J, D
                const int64_t res = sext56(dstAcc + s56);
                const bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s56) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                const bool ovf = ((~(dstAcc ^ s56) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                outVal = res; hasDst = true; updateFlags(res, carry, ovf); return;
            }
            case 1: outVal = s56; hasDst = true; return; // TFR J, D
            case 4: { // SUB J, D
                const int64_t res = sext56(dstAcc - s56);
                const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s56 & 0x00FFFFFFFFFFFFFFULL));
                const bool ovf = (((dstAcc ^ s56) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                outVal = res; hasDst = true; updateFlags(res, carry, ovf); return;
            }
            case 5: { // CMP J, D
                const int64_t res = sext56(dstAcc - s56);
                const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s56 & 0x00FFFFFFFFFFFFFFULL));
                const bool ovf = (((dstAcc ^ s56) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                updateFlags(res, carry, ovf); return;
            }
            default: break;
        }
    } else {
        const int64_t srcAcc = dstIsB ? a_ : b_;
        switch (b & 0x37u) {
            case 0x01: outVal = srcAcc; hasDst = true; return; // TFR S, D
            case 0x03: updateFlagsBasic(dstAcc); return; // TST D (preserves C)
            case 0x05: { // CMP S, D
                const int64_t res = sext56(dstAcc - srcAcc);
                const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(srcAcc & 0x00FFFFFFFFFFFFFFULL));
                const bool ovf = (((dstAcc ^ srcAcc) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                updateFlags(res, carry, ovf); return;
            }
            case 0x10: { // ADD S, D
                const int64_t res = sext56(dstAcc + srcAcc);
                const bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                const bool ovf = ((~(dstAcc ^ srcAcc) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                outVal = res; hasDst = true; updateFlags(res, carry, ovf); return;
            }
            case 0x13: outVal = 0; hasDst = true; updateFlagsBasic(0); return; // CLR D
            case 0x14: { // SUB S, D
                const int64_t res = sext56(dstAcc - srcAcc);
                const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(srcAcc & 0x00FFFFFFFFFFFFFFULL));
                const bool ovf = (((dstAcc ^ srcAcc) & (dstAcc ^ res)) & (1LL << 55)) != 0;
                outVal = res; hasDst = true; updateFlags(res, carry, ovf); return;
            }
            case 0x22: { const int64_t res = dstAcc >> 1; outVal = res; hasDst = true; updateFlags(res, (dstAcc & 1LL) != 0, false); return; }
            case 0x32: { const int64_t res = sext56(dstAcc << 1); outVal = res; hasDst = true; updateFlags(res, dstAcc < 0, (dstAcc < 0) != (res < 0)); return; }
            default: break;
        }
    }
    execAluSlow(b, outVal, hasDst, dstIsB);
}

NL1_COLD_ABI void Dsp56002::execAluSlow(uint8_t b, int64_t& outVal, bool& hasDst, bool& dstIsB) {
    execAlu(b, outVal, hasDst, dstIsB);
}

NL1_COLD_ABI void Dsp56002::execInstructionSlow(uint32_t op) {
    execInstruction(op, false);
}

bool Dsp56002::runUntilSsiTx(int maxSteps, int32_t& outSample24) {
    if (!running_) {
        outSample24 = 0;
        return false;
    }
    if (!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u)) {
        serviceHostCommand();
    }
    ssiTxWritten_ = false;
    const uint32_t* __restrict const p = pPtr_;
    uint32_t* __restrict const xMem = xPtr_;
    uint32_t* __restrict const yMem = yPtr_;
    int steps = 0;

#if defined(__clang__) || defined(__GNUC__)
    static void* const kDispatch[] = {
        &&L_OP_GENERIC,
        &&L_OP_NOP,
        &&L_OP_ALU_ONLY,
        &&L_OP_ALU_MPY,
        &&L_OP_MOVE_REG,
        &&L_OP_MOVE_IMM8,
        &&L_OP_SX_RD_NOP,
        &&L_OP_SX_RD_MPY,
        &&L_OP_SX_RD_ALU,
        &&L_OP_SX_WR_NOP,
        &&L_OP_SX_WR_ALU,
        &&L_OP_SY_RD_NOP,
        &&L_OP_SY_RD_MPY,
        &&L_OP_SY_RD_ALU,
        &&L_OP_SY_WR_NOP,
        &&L_OP_SY_WR_ALU,
        &&L_OP_L_RD,
        &&L_OP_L_WR,
        &&L_OP_DUAL_RR_MPY,
        &&L_OP_DUAL_RR_NOP,
        &&L_OP_DUAL_RR_ALU,
        &&L_OP_DUAL_RW_MPY,
        &&L_OP_DUAL_WR_MPY,
        &&L_OP_DUAL_XY,
        &&L_OP_MOVE_XR,
        &&L_OP_MOVE_RY,
        &&L_OP_R_UPDATE,
        &&L_OP_SXY_EXT,
        &&L_OP_TCC,
        &&L_OP_JMP_IMM12,
        &&L_OP_JCC_IMM12,
        &&L_OP_JSR_IMM12,
        &&L_OP_RTS,
        &&L_OP_MOVEP_SSI_TX,
        &&L_OP_MOVEP_SSI_RX,
        &&L_OP_JBIT_SSI_SR,
        &&L_OP_DO_IMM,
        &&L_OP_REP_IMM,
        &&L_OP_MOVEC_IMM,
        &&L_OP_ANDI_ORI,
        &&L_OP_BTST_AA,
        &&L_OP_JBIT_REG
    };
    static_assert(sizeof(kDispatch) / sizeof(kDispatch[0]) == OP_COUNT, "kDispatch must match OpKind");
    auto bindHandlers = [&]() __attribute__((noinline, cold)) {
        auto aluCcrClass = [](uint8_t b) -> int {
            if (b == 0) return 0;
            if (b & 0x80u) return 1; // MPY/MPYR/MAC/MACR -> N/Z/E/U/V
            if (b & 0x40u) {
                uint8_t op = b & 7u;
                return (op == 0 || op == 4 || op == 5 || op == 7) ? 2 : 0; // ADD/SUB/CMP/CMPM J,D -> +C
            }
            uint8_t op = b & 0x37u;
            if (op == 0x03 || op == 0x11 || op == 0x13 || op == 0x26) return 1; // TST/RND/CLR/ABS -> N/Z/E/U/V
            if (op == 0x02 || op == 0x05 || op == 0x06 || op == 0x07 || op == 0x10 || op == 0x12
                || op == 0x14 || op == 0x16 || op == 0x20 || op == 0x22 || op == 0x24
                || op == 0x30 || op == 0x32 || op == 0x34 || op == 0x36) return 2; // +C
            return 0;
        };
        auto isSimplePar = [](OpKind k) -> bool {
            return k >= OP_ALU_ONLY && k <= OP_R_UPDATE;
        };
        for (int i = 0; i < 512; ++i) {
            dec_[i].handler = kDispatch[dec_[i].kind];
            dec_[i].needCcr = 1;
        }
        for (int i = 0; i < 511; ++i) {
            if (!isSimplePar(dec_[i].kind) || !isSimplePar(dec_[i + 1].kind)) continue;
            int myC = aluCcrClass(dec_[i].alu);
            if (myC > 0 && aluCcrClass(dec_[i + 1].alu) >= myC)
                dec_[i].needCcr = 0;
        }
        handlersBound_ = true;
    };
    if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();

    const DecodedOp* __restrict const decBase = dec_;
    uint16_t* __restrict const rP = r_;
    uint16_t* __restrict const nP = n_;
    uint32_t* __restrict const xyP = xy_;
    uint32_t rPc = pc_;
    int64_t rA = a_;
    int64_t rB = b_;
    uint16_t rSr = sr_;
    uint8_t linMask = linearMask_;
    uint32_t laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    uint32_t segStartPc = rPc;
    uint32_t stopPc = rPc;
    const DecodedOp* dp = nullptr;

    auto flushRegs = [&]() __attribute__((always_inline)) {
        pc_ = uint16_t(rPc); a_ = rA; b_ = rB; sr_ = rSr;
    };
    auto reloadRegs = [&]() __attribute__((always_inline)) {
        rPc = pc_; rA = a_; rB = b_; rSr = sr_;
        linMask = linearMask_;
    };

    auto syncSeg = [&]() __attribute__((always_inline)) {
        segStartPc = rPc;
        if (NL1_UNLIKELY(rPc >= 512u || repActive_)) { stopPc = rPc; return; }
        const int left = maxSteps - steps;
        if (NL1_UNLIKELY(left <= 0)) { stopPc = rPc; return; }
        uint32_t end = rPc + uint32_t(left);
        if (end > 512u) end = 512u;
        if (laStop >= rPc && (laStop + 1u) < end) end = laStop + 1u;
        stopPc = end;
    };
    auto limAcc = [&](int64_t acc) __attribute__((always_inline)) -> uint32_t {
        int64_t v = acc;
        if (NL1_UNLIKELY((rSr & (SR_S0 | SR_S1)) != 0)) {
            v = (rSr & SR_S1) ? (v << 1) : (v >> 1);
        }
        if (NL1_UNLIKELY(uint64_t(v >> 47) + 1ULL > 1ULL)) {
            rSr |= SR_L;
            return (v >= 0) ? 0x7FFFFFu : 0x800000u;
        }
        return uint32_t((v >> 24) & 0xFFFFFFu);
    };
    auto ccrBasic = [&](int64_t res) __attribute__((always_inline)) {
        uint16_t f = uint16_t(rSr & ~(SR_V | SR_Z | SR_N | SR_U | SR_E));
        f |= (res == 0) ? SR_Z : 0;
        f |= (res < 0)  ? SR_N : 0;
        int64_t v = res;
        if (NL1_UNLIKELY((f & (SR_S0 | SR_S1)) != 0)) v = (f & SR_S1) ? (v << 1) : (v >> 1);
        f |= (uint64_t(v >> 47) + 1ULL > 1ULL) ? SR_E : 0;
        uint64_t u = uint64_t(v) >> 46;
        f |= (((u ^ (u >> 1)) & 1u) == 0) ? SR_U : 0;
        rSr = f;
    };
    auto ccrFull = [&](int64_t res, bool carry, bool ovf) __attribute__((always_inline)) {
        uint16_t f = uint16_t(rSr & ~(SR_C | SR_V | SR_Z | SR_N | SR_U | SR_E));
        if (carry) f |= SR_C;
        if (ovf)   f |= SR_V | SR_L;
        f |= (res == 0) ? SR_Z : 0;
        f |= (res < 0)  ? SR_N : 0;
        int64_t v = res;
        if (NL1_UNLIKELY((f & (SR_S0 | SR_S1)) != 0)) v = (f & SR_S1) ? (v << 1) : (v >> 1);
        f |= (uint64_t(v >> 47) + 1ULL > 1ULL) ? SR_E : 0;
        uint64_t u = uint64_t(v) >> 46;
        f |= (((u ^ (u >> 1)) & 1u) == 0) ? SR_U : 0;
        rSr = f;
    };
    auto condOk = [&](uint8_t cc) __attribute__((always_inline)) -> bool {
        const uint16_t s = rSr;
        switch (cc & 0xFu) {
            case 0x0: return (s & SR_C) == 0;
            case 0x1: return ((s & SR_N) != 0) == ((s & SR_V) != 0);
            case 0x2: return (s & SR_Z) == 0;
            case 0x3: return (s & SR_N) == 0;
            case 0x4: return !((s & SR_Z) || (!(s & SR_U) && !(s & SR_E)));
            case 0x5: return (s & SR_E) == 0;
            case 0x6: return (s & SR_L) == 0;
            case 0x7: return !(s & SR_Z) && (((s & SR_N) != 0) == ((s & SR_V) != 0));
            case 0x8: return (s & SR_C) != 0;
            case 0x9: return ((s & SR_N) != 0) != ((s & SR_V) != 0);
            case 0xA: return (s & SR_Z) != 0;
            case 0xB: return (s & SR_N) != 0;
            case 0xC: return (s & SR_Z) || (!(s & SR_U) && !(s & SR_E));
            case 0xD: return (s & SR_E) != 0;
            case 0xE: return (s & SR_L) != 0;
            default:  return (s & SR_Z) || (((s & SR_N) != 0) != ((s & SR_V) != 0));
        }
    };
    auto eaFast = [&](uint8_t mmrrr) __attribute__((always_inline)) -> uint16_t {
        const uint8_t mode = uint8_t((mmrrr >> 3) & 7u);
        const uint8_t r = uint8_t(mmrrr & 7u);
        const uint16_t addr = rP[r];
        if (mode == 4u) return addr;
        if (NL1_LIKELY((linMask & (1u << r)) != 0)) {
            if (mode == 3u) { rP[r] = uint16_t(addr + 1u); return addr; }
            if (mode == 1u) { rP[r] = uint16_t(addr + nP[r]); return addr; }
            if (mode == 2u) { rP[r] = uint16_t(addr - 1u); return addr; }
            if (mode == 0u) { rP[r] = uint16_t(addr - nP[r]); return addr; }
            if (mode == 5u) return uint16_t(addr + nP[r]);
            if (mode == 7u) { const uint16_t na = uint16_t(addr - 1u); rP[r] = na; return na; }
        }
        bool usedExt = false; uint32_t immVal = 0;
        return evalEA(mmrrr, usedExt, immVal);
    };
    auto dualEaFast = [&](uint8_t mmrrr) __attribute__((always_inline)) -> uint16_t {
        const uint8_t mm = uint8_t(mmrrr >> 3);
        const uint8_t r = uint8_t(mmrrr & 7u);
        const uint16_t addr = rP[r];
        if (mm == 0u) return addr;
        if (NL1_LIKELY((linMask & (1u << r)) != 0)) {
            if (mm == 3u) { rP[r] = uint16_t(addr + 1u); return addr; }
            if (mm == 2u) { rP[r] = uint16_t(addr - 1u); return addr; }
            rP[r] = uint16_t(addr + nP[r]);
            return addr;
        }
        return evalDualEA(mm, r);
    };
    auto rdReg5 = [&](uint8_t reg) __attribute__((always_inline)) -> uint32_t {
        if ((reg - 0x04u) < 4u) return xyP[reg - 0x04u];
        switch (reg) {
            case 0x08: return uint32_t(rA & 0xFFFFFFu);
            case 0x09: return uint32_t(rB & 0xFFFFFFu);
            case 0x0A: return uint32_t(int32_t(int8_t((rA >> 48) & 0xFFu))) & 0xFFFFFFu;
            case 0x0B: return uint32_t(int32_t(int8_t((rB >> 48) & 0xFFu))) & 0xFFFFFFu;
            case 0x0C: return uint32_t((rA >> 24) & 0xFFFFFFu);
            case 0x0D: return uint32_t((rB >> 24) & 0xFFFFFFu);
            case 0x0E: return limAcc(rA);
            case 0x0F: return limAcc(rB);
            default:
                if (reg >= 0x10 && reg <= 0x17) return rP[reg & 7u];
                if (reg >= 0x18 && reg <= 0x1F) return nP[reg & 7u];
                return 0;
        }
    };
    auto wrReg5 = [&](uint8_t reg, uint32_t v) __attribute__((always_inline)) {
        v &= 0xFFFFFFu;
        if ((reg - 0x04u) < 4u) { xyP[reg - 0x04u] = v; return; }
        switch (reg) {
            case 0x08: rA = (rA & ~0xFFFFFFLL) | int64_t(v); return;
            case 0x09: rB = (rB & ~0xFFFFFFLL) | int64_t(v); return;
            case 0x0A: rA = sext56((rA & 0x0000FFFFFFFFFFFFLL) | (int64_t(int8_t(v & 0xFFu)) << 48)); return;
            case 0x0B: rB = sext56((rB & 0x0000FFFFFFFFFFFFLL) | (int64_t(int8_t(v & 0xFFu)) << 48)); return;
            case 0x0C: rA = sext56((rA & ~0x0000FFFFFF000000LL) | (int64_t(v) << 24)); return;
            case 0x0D: rB = sext56((rB & ~0x0000FFFFFF000000LL) | (int64_t(v) << 24)); return;
            case 0x0E: rA = int64_t(sext24(v)) << 24; return;
            case 0x0F: rB = int64_t(sext24(v)) << 24; return;
            default:
                if (reg >= 0x10 && reg <= 0x17) { rP[reg & 7u] = uint16_t(v); return; }
                if (reg >= 0x18 && reg <= 0x1F) { nP[reg & 7u] = uint16_t(v); return; }
                return;
        }
    };
    auto mpyRun = [&](const DecodedOp& d, int64_t& outVal, bool& dstIsB) __attribute__((always_inline)) {
        const uint8_t m = d.f4;
        int64_t prod = (int64_t(sext24(xyP[m & 3u])) * int64_t(sext24(xyP[(m >> 2) & 3u]))) << 1;
        if (m & 0x10u) prod = -prod;
        dstIsB = (m & 0x20u) != 0;
        int64_t raw = (m & 0x40u) ? ((dstIsB ? rB : rA) + prod) : prod;
        if (m & 0x80u) raw = roundConv56(raw, rSr);
        const int64_t res = sext56(raw);
        outVal = res;
        if (d.needCcr != 0 || NL1_UNLIKELY(rPc == laStop + 1u)) {
            ccrBasic(res);
            if (NL1_UNLIKELY(raw != res)) rSr |= SR_V | SR_L;
        } else if (NL1_UNLIKELY(raw != res)) {
            rSr |= SR_L;
        }
    };
    auto aluRun = [&](const DecodedOp& d, int64_t& outVal, bool& hasDst, bool& dstIsB) __attribute__((always_inline)) {
        const uint8_t b = d.alu;
        if (b & 0x80u) { hasDst = true; mpyRun(d, outVal, dstIsB); return; }
        const bool doCcr = (d.needCcr != 0) || NL1_UNLIKELY(rPc == laStop + 1u);
        dstIsB = (b & 0x08u) != 0;
        const int64_t dstAcc = dstIsB ? rB : rA;
        if (b & 0x40u) {
            const uint8_t j = uint8_t((b >> 4) & 3u);
            const int64_t s56 = int64_t(sext24(xyP[((j & 1u) << 1) | (j >> 1)])) << 24;
            switch (b & 7u) {
                case 0: {
                    const int64_t raw = dstAcc + s56;
                    const int64_t res = sext56(raw);
                    outVal = res; hasDst = true;
                    if (doCcr) {
                        const bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(s56) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                        ccrFull(res, carry, raw != res);
                    } else if (NL1_UNLIKELY(raw != res)) rSr |= SR_L;
                    return;
                }
                case 1: outVal = s56; hasDst = true; return;
                case 4: {
                    const int64_t raw = dstAcc - s56;
                    const int64_t res = sext56(raw);
                    outVal = res; hasDst = true;
                    if (doCcr) {
                        const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s56 & 0x00FFFFFFFFFFFFFFULL));
                        ccrFull(res, carry, raw != res);
                    } else if (NL1_UNLIKELY(raw != res)) rSr |= SR_L;
                    return;
                }
                case 5: {
                    const int64_t raw = dstAcc - s56;
                    const int64_t res = sext56(raw);
                    if (doCcr) {
                        const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(s56 & 0x00FFFFFFFFFFFFFFULL));
                        ccrFull(res, carry, raw != res);
                    } else if (NL1_UNLIKELY(raw != res)) rSr |= SR_L;
                    return;
                }
                default: break;
            }
        } else {
            const int64_t srcAcc = dstIsB ? rA : rB;
            switch (b & 0x37u) {
                case 0x01: outVal = srcAcc; hasDst = true; return;
                case 0x03: if (doCcr) ccrBasic(dstAcc); return;
                case 0x05: {
                    const int64_t raw = dstAcc - srcAcc;
                    const int64_t res = sext56(raw);
                    if (doCcr) {
                        const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(srcAcc & 0x00FFFFFFFFFFFFFFULL));
                        ccrFull(res, carry, raw != res);
                    } else if (NL1_UNLIKELY(raw != res)) rSr |= SR_L;
                    return;
                }
                case 0x10: {
                    const int64_t raw = dstAcc + srcAcc;
                    const int64_t res = sext56(raw);
                    outVal = res; hasDst = true;
                    if (doCcr) {
                        const bool carry = (((uint64_t(dstAcc) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                        ccrFull(res, carry, raw != res);
                    } else if (NL1_UNLIKELY(raw != res)) rSr |= SR_L;
                    return;
                }
                case 0x13:
                    outVal = 0; hasDst = true;
                    if (doCcr) rSr = uint16_t((rSr & ~(SR_V | SR_N | SR_E)) | SR_Z | SR_U);
                    return;
                case 0x14: {
                    const int64_t raw = dstAcc - srcAcc;
                    const int64_t res = sext56(raw);
                    outVal = res; hasDst = true;
                    if (doCcr) {
                        const bool carry = (uint64_t(dstAcc & 0x00FFFFFFFFFFFFFFULL) < uint64_t(srcAcc & 0x00FFFFFFFFFFFFFFULL));
                        ccrFull(res, carry, raw != res);
                    } else if (NL1_UNLIKELY(raw != res)) rSr |= SR_L;
                    return;
                }
                case 0x22: {
                    const int64_t res = dstAcc >> 1;
                    outVal = res; hasDst = true;
                    if (doCcr) ccrFull(res, (dstAcc & 1LL) != 0, false);
                    return;
                }
                case 0x32: {
                    const int64_t res = sext56(dstAcc << 1);
                    const bool ovf = (dstAcc < 0) != (res < 0);
                    outVal = res; hasDst = true;
                    if (doCcr) ccrFull(res, dstAcc < 0, ovf);
                    else if (NL1_UNLIKELY(ovf)) rSr |= SR_L;
                    return;
                }
                case 0x36: {
                    const bool ovf = (dstAcc == (-1LL << 55));
                    const int64_t res = sext56(-dstAcc);
                    outVal = res; hasDst = true;
                    if (doCcr) ccrFull(res, dstAcc != 0, ovf);
                    else if (NL1_UNLIKELY(ovf)) rSr |= SR_L;
                    return;
                }
                default: break;
            }
        }
        flushRegs();
        execAluSlow(b, outVal, hasDst, dstIsB);
        rSr = sr_;
    };

#define NL1_NEXT() do { \
    if (NL1_UNLIKELY(rPc >= stopPc)) goto L_BOUNDARY; \
    dp = &decBase[rPc++]; \
    const void* _tgt = dp->handler; \
    __asm__ volatile("" : "+r"(_tgt)); \
    goto *_tgt; \
} while (0)

    syncSeg();
    NL1_NEXT();

L_OP_NOP:
    NL1_NEXT();

L_OP_ALU_ONLY: {
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    aluRun(*dp, aluVal, aluHasDst, aluDstIsB);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    NL1_NEXT();
}

L_OP_ALU_MPY: {
    int64_t aluVal = 0; bool aluDstIsB = false;
    mpyRun(*dp, aluVal, aluDstIsB);
    if (aluDstIsB) rB = aluVal; else rA = aluVal;
    NL1_NEXT();
}

#define NL1_WR_XREG(idx, val) do { \
    const uint8_t _i = (idx); \
    switch (_i) { \
        case 0u: case 1u: xyP[_i] = (val); break; \
        case 2u: writeAccum24(rA, (val)); break; \
        default: writeAccum24(rB, (val)); break; \
    } \
} while (0)
#define NL1_WR_YREG(idx, val) do { \
    const uint8_t _i = (idx); \
    switch (_i) { \
        case 0u: case 1u: xyP[2u + _i] = (val); break; \
        case 2u: writeAccum24(rA, (val)); break; \
        default: writeAccum24(rB, (val)); break; \
    } \
} while (0)
#define NL1_RD_XREG(idx, out) do { \
    const uint8_t _i = (idx); \
    switch (_i) { \
        case 0u: case 1u: (out) = xyP[_i]; break; \
        case 2u: (out) = limAcc(rA); break; \
        default: (out) = limAcc(rB); break; \
    } \
} while (0)
#define NL1_RD_YREG(idx, out) do { \
    const uint8_t _i = (idx); \
    switch (_i) { \
        case 0u: case 1u: (out) = xyP[2u + _i]; break; \
        case 2u: (out) = limAcc(rA); break; \
        default: (out) = limAcc(rB); break; \
    } \
} while (0)

L_OP_DUAL_RR_MPY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluDstIsB = false;
    mpyRun(d, aluVal, aluDstIsB);
    const uint16_t addrX = dualEaFast(d.f1);
    const uint16_t addrY = dualEaFast(d.f2);
    const uint32_t vx = NL1_UNLIKELY(addrX >= 0xFFC0u) ? readPeriphX(addrX) : xMem[addrX];
    const uint32_t vy = yMem[addrY];
    if (aluDstIsB) rB = aluVal; else rA = aluVal;
    NL1_WR_XREG(d.f0 & 3u, vx);
    NL1_WR_YREG(d.f0 >> 2, vy);
    NL1_NEXT();
}

L_OP_DUAL_RR_NOP: {
    const DecodedOp& d = *dp;
    const uint16_t addrX = dualEaFast(d.f1);
    const uint16_t addrY = dualEaFast(d.f2);
    const uint32_t vx = NL1_UNLIKELY(addrX >= 0xFFC0u) ? readPeriphX(addrX) : xMem[addrX];
    const uint32_t vy = yMem[addrY];
    NL1_WR_XREG(d.f0 & 3u, vx);
    NL1_WR_YREG(d.f0 >> 2, vy);
    NL1_NEXT();
}

L_OP_DUAL_RR_ALU: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addrX = dualEaFast(d.f1);
    const uint16_t addrY = dualEaFast(d.f2);
    const uint32_t vx = NL1_UNLIKELY(addrX >= 0xFFC0u) ? readPeriphX(addrX) : xMem[addrX];
    const uint32_t vy = yMem[addrY];
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    NL1_WR_XREG(d.f0 & 3u, vx);
    NL1_WR_YREG(d.f0 >> 2, vy);
    NL1_NEXT();
}

L_OP_DUAL_RW_MPY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluDstIsB = false;
    mpyRun(d, aluVal, aluDstIsB);
    const uint16_t addrX = dualEaFast(d.f1);
    const uint16_t addrY = dualEaFast(d.f2);
    const uint32_t vx = NL1_UNLIKELY(addrX >= 0xFFC0u) ? readPeriphX(addrX) : xMem[addrX];
    uint32_t vy = 0; NL1_RD_YREG(d.f0 >> 2, vy);
    if (aluDstIsB) rB = aluVal; else rA = aluVal;
    NL1_WR_XREG(d.f0 & 3u, vx);
    yMem[addrY] = vy;
    NL1_NEXT();
}

L_OP_DUAL_WR_MPY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluDstIsB = false;
    mpyRun(d, aluVal, aluDstIsB);
    const uint16_t addrX = dualEaFast(d.f1);
    const uint16_t addrY = dualEaFast(d.f2);
    uint32_t vx = 0; NL1_RD_XREG(d.f0 & 3u, vx);
    const uint32_t vy = yMem[addrY];
    if (aluDstIsB) rB = aluVal; else rA = aluVal;
    if (NL1_UNLIKELY(addrX >= 0xFFC0u)) writePeriphX(addrX, vx); else xMem[addrX] = vx;
    NL1_WR_YREG(d.f0 >> 2, vy);
    NL1_NEXT();
}

L_OP_DUAL_XY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addrX = dualEaFast(d.f1);
    const uint16_t addrY = dualEaFast(d.f2);
    const bool wx = (d.f3 & 1u) != 0;
    const bool wy = (d.f3 & 2u) != 0;
    uint32_t vx = 0, vy = 0;
    if (wx) vx = NL1_UNLIKELY(addrX >= 0xFFC0u) ? readPeriphX(addrX) : xMem[addrX];
    else NL1_RD_XREG(d.f0 & 3u, vx);
    if (wy) vy = yMem[addrY];
    else NL1_RD_YREG(d.f0 >> 2, vy);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    if (wx) NL1_WR_XREG(d.f0 & 3u, vx);
    else if (NL1_UNLIKELY(addrX >= 0xFFC0u)) writePeriphX(addrX, vx); else xMem[addrX] = vx;
    if (wy) NL1_WR_YREG(d.f0 >> 2, vy);
    else yMem[addrY] = vy;
    NL1_NEXT();
}

#undef NL1_WR_XREG
#undef NL1_WR_YREG
#undef NL1_RD_XREG
#undef NL1_RD_YREG

L_OP_SX_RD_NOP: {
    const DecodedOp& d = *dp;
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    wrReg5(d.f0, NL1_UNLIKELY(addr >= 0xFFC0u) ? readPeriphX(addr) : xMem[addr]);
    NL1_NEXT();
}

L_OP_SX_RD_MPY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluDstIsB = false;
    mpyRun(d, aluVal, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = NL1_UNLIKELY(addr >= 0xFFC0u) ? readPeriphX(addr) : xMem[addr];
    if (aluDstIsB) rB = aluVal; else rA = aluVal;
    wrReg5(d.f0, v);
    NL1_NEXT();
}

L_OP_SX_RD_ALU: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = NL1_UNLIKELY(addr >= 0xFFC0u) ? readPeriphX(addr) : xMem[addr];
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    wrReg5(d.f0, v);
    NL1_NEXT();
}

L_OP_SX_WR_NOP: {
    const DecodedOp& d = *dp;
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = rdReg5(d.f0);
    if (NL1_UNLIKELY(addr >= 0xFFC0u)) writePeriphX(addr, v); else xMem[addr] = v;
    NL1_NEXT();
}

L_OP_SX_WR_ALU: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = rdReg5(d.f0);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    if (NL1_UNLIKELY(addr >= 0xFFC0u)) writePeriphX(addr, v); else xMem[addr] = v;
    NL1_NEXT();
}

L_OP_SY_RD_NOP: {
    const DecodedOp& d = *dp;
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    wrReg5(d.f0, yMem[addr]);
    NL1_NEXT();
}

L_OP_SY_RD_MPY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluDstIsB = false;
    mpyRun(d, aluVal, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = yMem[addr];
    if (aluDstIsB) rB = aluVal; else rA = aluVal;
    wrReg5(d.f0, v);
    NL1_NEXT();
}

L_OP_SY_RD_ALU: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = yMem[addr];
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    wrReg5(d.f0, v);
    NL1_NEXT();
}

L_OP_SY_WR_NOP: {
    const DecodedOp& d = *dp;
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    yMem[addr] = rdReg5(d.f0);
    NL1_NEXT();
}

L_OP_SY_WR_ALU: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t v = rdReg5(d.f0);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    yMem[addr] = v;
    NL1_NEXT();
}

L_OP_L_RD: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    const uint32_t vx = NL1_UNLIKELY(addr >= 0xFFC0u) ? readPeriphX(addr) : xMem[addr];
    const uint32_t vy = yMem[addr];
    const int64_t oldA2 = rA & 0xFF000000000000LL;
    const int64_t oldB2 = rB & 0xFF000000000000LL;
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    switch (d.f0) {
        case 0: rA = sext56(oldA2 | (int64_t(vx) << 24) | int64_t(vy)); break;
        case 1: rB = sext56(oldB2 | (int64_t(vx) << 24) | int64_t(vy)); break;
        case 2: xyP[1] = vx; xyP[0] = vy; break;
        case 3: xyP[3] = vx; xyP[2] = vy; break;
        case 4: rA = (int64_t(sext24(vx)) << 24) | int64_t(vy); break;
        case 5: rB = (int64_t(sext24(vx)) << 24) | int64_t(vy); break;
        case 6: rA = int64_t(sext24(vx)) << 24; rB = int64_t(sext24(vy)) << 24; break;
        default: rB = int64_t(sext24(vx)) << 24; rA = int64_t(sext24(vy)) << 24; break;
    }
    NL1_NEXT();
}

L_OP_L_WR: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = d.f2 ? eaFast(d.f1) : uint16_t(d.f1);
    uint32_t vx = 0, vy = 0;
    auto lim48 = [&](int64_t acc) {
        int64_t v = acc;
        if (NL1_UNLIKELY((rSr & (SR_S0 | SR_S1)) != 0)) {
            v = (rSr & SR_S1) ? (v << 1) : (v >> 1);
        }
        if (NL1_UNLIKELY(uint64_t(v >> 47) + 1ULL > 1ULL)) {
            rSr |= SR_L;
            vx = (v >= 0) ? 0x7FFFFFu : 0x800000u;
            vy = (v >= 0) ? 0xFFFFFFu : 0x000000u;
            return;
        }
        vx = uint32_t((v >> 24) & 0xFFFFFFu);
        vy = uint32_t(v & 0xFFFFFFu);
    };
    switch (d.f0) {
        case 0: vx = uint32_t((rA >> 24) & 0xFFFFFFu); vy = uint32_t(rA & 0xFFFFFFu); break;
        case 1: vx = uint32_t((rB >> 24) & 0xFFFFFFu); vy = uint32_t(rB & 0xFFFFFFu); break;
        case 2: vx = xyP[1]; vy = xyP[0]; break;
        case 3: vx = xyP[3]; vy = xyP[2]; break;
        case 4: lim48(rA); break;
        case 5: lim48(rB); break;
        case 6: vx = limAcc(rA); vy = limAcc(rB); break;
        default: vx = limAcc(rB); vy = limAcc(rA); break;
    }
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    if (NL1_UNLIKELY(addr >= 0xFFC0u)) writePeriphX(addr, vx); else xMem[addr] = vx;
    yMem[addr] = vy;
    NL1_NEXT();
}

L_OP_SXY_EXT: {
    const DecodedOp& d = *dp;
    const uint32_t ext = p[rPc++] & 0xFFFFFFu;
    segStartPc++;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    if (d.f1 & 1u) {
        uint32_t v = ext;
        if ((d.f1 & 4u) == 0u) {
            const uint16_t addr = uint16_t(ext);
            if (d.f1 & 2u) v = yMem[addr];
            else v = NL1_UNLIKELY(addr >= 0xFFC0u) ? readPeriphX(addr) : xMem[addr];
        }
        if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
        wrReg5(d.f0, v);
    } else {
        const uint16_t addr = uint16_t(ext);
        const uint32_t v = rdReg5(d.f0);
        if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
        if (d.f1 & 2u) yMem[addr] = v;
        else if (NL1_UNLIKELY(addr >= 0xFFC0u)) writePeriphX(addr, v);
        else xMem[addr] = v;
    }
    if (NL1_UNLIKELY(rPc - 2u == laStop)) { steps += int(rPc - segStartPc); goto L_DO_END; }
    NL1_NEXT();
}

L_OP_MOVE_XR: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = eaFast(d.f0 & 0x3Fu);
    const uint32_t v2 = limAcc((d.f1 & 4u) ? rB : rA);
    const uint8_t r1 = d.f1 & 3u;
    if (d.f0 & 0x40u) {
        const uint32_t v1 = NL1_UNLIKELY(addr >= 0xFFC0u) ? readPeriphX(addr) : xMem[addr];
        if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
        switch (r1) {
            case 0: xyP[0] = v1; break;
            case 1: xyP[1] = v1; break;
            case 2: writeAccum24(rA, v1); break;
            default: writeAccum24(rB, v1); break;
        }
    } else {
        uint32_t v1 = 0;
        switch (r1) {
            case 0: v1 = xyP[0]; break;
            case 1: v1 = xyP[1]; break;
            case 2: v1 = limAcc(rA); break;
            default: v1 = limAcc(rB); break;
        }
        if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
        if (NL1_UNLIKELY(addr >= 0xFFC0u)) writePeriphX(addr, v1); else xMem[addr] = v1;
    }
    xyP[2u + ((d.f1 >> 3) & 1u)] = v2;
    NL1_NEXT();
}

L_OP_MOVE_RY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addr = eaFast(d.f0 & 0x3Fu);
    const uint32_t v1 = limAcc((d.f1 & 4u) ? rB : rA);
    const uint8_t r2 = d.f1 & 3u;
    if (d.f0 & 0x40u) {
        const uint32_t v2 = yMem[addr];
        if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
        switch (r2) {
            case 0: xyP[2] = v2; break;
            case 1: xyP[3] = v2; break;
            case 2: writeAccum24(rA, v2); break;
            default: writeAccum24(rB, v2); break;
        }
    } else {
        uint32_t v2 = 0;
        switch (r2) {
            case 0: v2 = xyP[2]; break;
            case 1: v2 = xyP[3]; break;
            case 2: v2 = limAcc(rA); break;
            default: v2 = limAcc(rB); break;
        }
        if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
        yMem[addr] = v2;
    }
    xyP[(d.f1 >> 3) & 1u] = v1;
    NL1_NEXT();
}

L_OP_MOVE_REG: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    uint32_t v = rdReg5(d.f0);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    wrReg5(d.f1, v);
    NL1_NEXT();
}

L_OP_MOVE_IMM8: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    const bool isFracDst = (d.f0 >= 0x04u && d.f0 <= 0x07u) || d.f0 == 0x0Eu || d.f0 == 0x0Fu;
    uint32_t val = isFracDst ? (uint32_t(d.f1) << 16) : uint32_t(d.f1);
    wrReg5(d.f0, val);
    NL1_NEXT();
}

L_OP_TCC: {
    const DecodedOp& d = *dp;
    if (condOk(d.f0)) {
        const bool dstIsB = (d.f1 & 0x08u) != 0;
        int64_t srcVal = 0;
        switch (d.f1 & 7u) {
            case 0: srcVal = dstIsB ? rA : rB; break;
            case 4: srcVal = int64_t(sext24(xyP[0])) << 24; break;
            case 5: srcVal = int64_t(sext24(xyP[2])) << 24; break;
            case 6: srcVal = int64_t(sext24(xyP[1])) << 24; break;
            case 7: srcVal = int64_t(sext24(xyP[3])) << 24; break;
            default: break;
        }
        if (dstIsB) rB = srcVal; else rA = srcVal;
        if (d.f1 & 0x10u) rP[d.f2 >> 3] = rP[d.f2 & 7u];
    }
    NL1_NEXT();
}

L_OP_R_UPDATE: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) aluRun(d, aluVal, aluHasDst, aluDstIsB);
    (void)eaFast(d.f0);
    if (aluHasDst) { if (aluDstIsB) rB = aluVal; else rA = aluVal; }
    NL1_NEXT();
}

L_OP_JMP_IMM12: {
    const uint32_t cur = rPc - 1u;
    steps += int(rPc - segStartPc);
    rPc = uint32_t(dp->f1) | (uint32_t(dp->f2) << 8);
    if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_OP_JCC_IMM12: {
    if (condOk(dp->f0)) {
        const uint32_t cur = rPc - 1u;
        steps += int(rPc - segStartPc);
        rPc = uint32_t(dp->f1) | (uint32_t(dp->f2) << 8);
        if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
        if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
        syncSeg();
    }
    NL1_NEXT();
}

L_OP_JSR_IMM12: {
    const uint32_t cur = rPc - 1u;
    steps += int(rPc - segStartPc);
    stackPush(uint16_t(rPc), rSr);
    rPc = uint32_t(dp->f1) | (uint32_t(dp->f2) << 8);
    if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_OP_RTS: {
    const uint32_t cur = rPc - 1u;
    steps += int(rPc - segStartPc);
    uint16_t retPc = 0, dummySr = 0;
    stackPop(retPc, dummySr);
    rPc = retPc;
    if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_OP_MOVEP_SSI_RX: {
    ssiRxFull_ = false;
    wrReg5(dp->f0, uint32_t(ssiRxData_) & 0xFFFFFFu);
    NL1_NEXT();
}

L_OP_JBIT_SSI_SR: {
    const uint32_t cur = rPc - 1u;
    const uint16_t target = uint16_t(p[rPc++]);
    segStartPc++;
    const bool bitSet = dp->f0 ? ssiRxFull_ : ssiTxEmpty_;
    if (bitSet == (dp->f1 != 0)) {
        steps += int(rPc - segStartPc);
        rPc = target;
        if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
        if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
        syncSeg();
        NL1_NEXT();
    }
    if (NL1_UNLIKELY(cur == laStop)) { steps += int(rPc - segStartPc); goto L_DO_END; }
    NL1_NEXT();
}

L_OP_DO_IMM: {
    const uint16_t endAddr = uint16_t(p[rPc++]);
    segStartPc++;
    steps += int(rPc - segStartPc);
    stackPush(la_, lc_);
    la_ = endAddr;
    lc_ = uint16_t(dp->f1) | (uint16_t(dp->f2) << 8);
    stackPush(uint16_t(rPc), rSr);
    rSr |= SR_LF;
    laStop = uint32_t(la_);
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_OP_REP_IMM: {
    const uint16_t cnt = uint16_t(dp->f1) | (uint16_t(dp->f2) << 8);
    const uint32_t nextOp = p[rPc] & 0xFFFFFFu;
    if ((nextOp & 0xFFFFC0u) == 0x018040u) {
        const uint32_t divPc = rPc++;
        const uint32_t iters = (cnt == 0u) ? 65536u : uint32_t(cnt);
        steps += int(rPc - segStartPc) + int(iters) - 1;
        const uint8_t dj = uint8_t((nextOp >> 4) & 3u);
        const int64_t s56 = int64_t(sext24(xyP[((dj & 1u) << 1) | (dj >> 1)])) << 24;
        const bool sNeg = (s56 < 0);
        const bool dstIsB = (nextOp & 0x08u) != 0;
        int64_t acc = dstIsB ? rB : rA;
        uint64_t cBit = (rSr & SR_C) ? 1ULL : 0ULL;
        for (uint32_t k = 0; k < iters; ++k) {
            const bool diffSign = ((acc < 0) != sNeg);
            const int64_t shifted = sext56(int64_t((uint64_t(acc) << 1) | cBit));
            acc = diffSign ? sext56(shifted + s56) : sext56(shifted - s56);
            cBit = (acc >= 0) ? 1ULL : 0ULL;
        }
        if (dstIsB) rB = acc; else rA = acc;
        rSr = cBit ? uint16_t(rSr | SR_C) : uint16_t(rSr & ~SR_C);
        if (NL1_UNLIKELY((cvr_ & 0x80u) && (hcr_ & 0x04u))) {
            flushRegs();
            serviceHostCommand();
            reloadRegs();
            laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
            if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();
        }
        if (NL1_UNLIKELY(divPc == laStop)) goto L_DO_END;
        if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
        syncSeg();
        NL1_NEXT();
    }
    steps += int(rPc - segStartPc);
    repActive_ = true;
    repCount_ = cnt;
    repPc_ = uint16_t(rPc);
    goto L_SLOW_FETCH;
}

L_OP_MOVEC_IMM: {
    const DecodedOp& d = *dp;
    if (d.f0 <= 0x27u) {
        setM(uint8_t(d.f0 & 7u), d.f1);
        linMask = linearMask_;
        NL1_NEXT();
    }
    steps += int(rPc - segStartPc);
    flushRegs();
    writeReg6(d.f0, d.f1);
    reloadRegs();
    laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    if (NL1_UNLIKELY(rPc - 1u == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_OP_ANDI_ORI: {
    const DecodedOp& d = *dp;
    if (d.f2 == 0u) {
        if (d.f0 == 0u) rSr = uint16_t((rSr & 0x00FFu) | ((rSr & (uint16_t(d.f1) << 8)) & 0xFF00u));
        else if (d.f0 == 1u) rSr = uint16_t((rSr & 0xFF00u) | (rSr & d.f1));
        else omr_ &= d.f1;
    } else {
        if (d.f0 == 0u) rSr |= uint16_t(d.f1) << 8;
        else if (d.f0 == 1u) rSr |= d.f1;
        else omr_ |= d.f1;
    }
    if (NL1_UNLIKELY(d.f0 == 0u)) {
        const uint32_t cur = rPc - 1u;
        steps += int(rPc - segStartPc);
        laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
        if (NL1_UNLIKELY((cvr_ & 0x80u) && (hcr_ & 0x04u))) {
            flushRegs();
            serviceHostCommand();
            reloadRegs();
            laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
            if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();
        }
        if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
        if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
        syncSeg();
    }
    NL1_NEXT();
}

L_OP_BTST_AA: {
    const uint32_t v = dp->f2 ? yMem[dp->f0] : xMem[dp->f0];
    if (v & (1u << dp->f1)) rSr |= SR_C;
    else rSr &= uint16_t(~SR_C);
    NL1_NEXT();
}

L_OP_JBIT_REG: {
    const uint32_t cur = rPc - 1u;
    const uint16_t target = uint16_t(p[rPc++]);
    segStartPc++;
    const uint32_t val = rdReg5(dp->f0);
    const bool bitSet = (val & (1u << dp->f1)) != 0;
    if (bitSet == (dp->f2 != 0)) {
        steps += int(rPc - segStartPc);
        rPc = target;
        if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
        if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
        syncSeg();
        NL1_NEXT();
    }
    if (NL1_UNLIKELY(cur == laStop)) { steps += int(rPc - segStartPc); goto L_DO_END; }
    NL1_NEXT();
}

L_OP_MOVEP_SSI_TX: {
    const uint32_t cur = rPc - 1u;
    steps += int(rPc - segStartPc);
    const uint32_t sv = limAcc(dp->f0 ? rB : rA);
    ssiTxData_ = sext24(sv);
    ssiTxEmpty_ = false;
    ssiTxWritten_ = false;
    if (NL1_UNLIKELY(cur == laStop)) {
        if (lc_ != 1u) { lc_--; rPc = ssh_[sp_]; }
        else {
            uint16_t d1, d2; stackPop(d1, d2);
            rSr = uint16_t((rSr & ~SR_LF) | (d2 & SR_LF));
            stackPop(la_, lc_);
        }
    }
    flushRegs();
    totalInstructions_ += uint64_t(steps);
    outSample24 = ssiTxData_;
    return true;
}

L_OP_GENERIC: {
    const uint32_t cur = rPc - 1u;
    steps += int(rPc - segStartPc);
    flushRegs();
    execInstructionSlow(p[cur]);
    if (NL1_UNLIKELY(!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u))) {
        serviceHostCommand();
    }
    reloadRegs();
    laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();
    if (NL1_UNLIKELY(ssiTxWritten_)) {
        if (cur == laStop) {
            if (lc_ != 1u) { lc_--; rPc = ssh_[sp_]; }
            else {
                uint16_t d1, d2; stackPop(d1, d2);
                rSr = uint16_t((rSr & ~SR_LF) | (d2 & SR_LF));
                stackPop(la_, lc_);
            }
        }
        goto L_SSI_RETURN;
    }
    if (NL1_UNLIKELY(cur == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_BOUNDARY: {
    const uint32_t ran = rPc - segStartPc;
    steps += int(ran);
    if (NL1_UNLIKELY(ran > 0 && (rPc - 1u) == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    if (NL1_UNLIKELY(rPc >= 512u || repActive_)) goto L_SLOW_FETCH;
    syncSeg();
    NL1_NEXT();
}

L_SLOW_FETCH: {
    const uint16_t cur = uint16_t(rPc);
    rPc = uint16_t(cur + 1u);
    flushRegs();
    uint32_t op = p[cur];
    uint32_t iters = 1u;
    if (repActive_) {
        iters = (repCount_ == 0u) ? 65536u : uint32_t(repCount_);
        repActive_ = false;
        for (uint32_t k = 0; k < iters; ++k) {
            execInstructionSlow(op);
        }
    } else {
        execInstructionSlow(op);
    }
    if (NL1_UNLIKELY(!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u))) {
        serviceHostCommand();
    }
    steps += int(iters);
    reloadRegs();
    laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();
    if (NL1_UNLIKELY(ssiTxWritten_)) {
        if (uint32_t(cur) == laStop) {
            if (lc_ != 1u) { lc_--; rPc = ssh_[sp_]; }
            else {
                uint16_t d1, d2; stackPop(d1, d2);
                rSr = uint16_t((rSr & ~SR_LF) | (d2 & SR_LF));
                stackPop(la_, lc_);
            }
        }
        goto L_SSI_RETURN;
    }
    if (NL1_UNLIKELY(uint32_t(cur) == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_DO_END:
    if (lc_ != 1u) {
        lc_--;
        rPc = ssh_[sp_];
    } else {
        uint16_t d1, d2;
        stackPop(d1, d2);
        rSr = uint16_t((rSr & ~SR_LF) | (d2 & SR_LF));
        stackPop(la_, lc_);
        laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    }
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();

L_SSI_RETURN:
    flushRegs();
    totalInstructions_ += uint64_t(steps);
    outSample24 = consumeSsiTx();
    return true;

L_EXIT:
    flushRegs();
    totalInstructions_ += uint64_t(steps);
    outSample24 = 0;
    return false;
#undef NL1_NEXT
#else
    for (; steps < maxSteps; ) {
        const uint16_t curPc = pc_++;
        uint32_t op = p[curPc];
        uint32_t iters = 1u;
        if (repActive_) {
            iters = (repCount_ == 0u) ? 65536u : uint32_t(repCount_);
            repActive_ = false;
            for (uint32_t k = 0; k < iters; ++k) {
                execInstruction(op, false);
            }
        } else {
            execInstruction(op, false);
        }
        if (NL1_UNLIKELY(!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u))) {
            serviceHostCommand();
        }
        steps += int(iters);
        if (ssiTxWritten_) {
            if (curPc == la_ && (sr_ & SR_LF)) {
                if (lc_ != 1u) { lc_--; pc_ = ssh_[sp_]; }
                else {
                    uint16_t d1, d2; stackPop(d1, d2);
                    sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                    stackPop(la_, lc_);
                }
            }
            totalInstructions_ += uint64_t(steps);
            outSample24 = consumeSsiTx();
            return true;
        }
        if (NL1_UNLIKELY(curPc == la_ && (sr_ & SR_LF))) {
            if (lc_ != 1u) {
                lc_--;
                pc_ = ssh_[sp_];
            } else {
                uint16_t d1, d2;
                stackPop(d1, d2);
                sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                stackPop(la_, lc_);
            }
        }
    }
    totalInstructions_ += uint64_t(steps);
    outSample24 = 0;
    return false;
#endif
}

} // namespace nl1
