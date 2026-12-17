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
#define NL1_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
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
    : a_(other.a_), b_(other.b_), x0_(other.x0_), x1_(other.x1_), y0_(other.y0_), y1_(other.y1_),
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
      unknownOpCount_(other.unknownOpCount_), lastUnknownOp_(other.lastUnknownOp_), lastUnknownPc_(other.lastUnknownPc_) {
    std::memcpy(r_, other.r_, sizeof(r_));
    std::memcpy(n_, other.n_, sizeof(n_));
    std::memcpy(m_, other.m_, sizeof(m_));
    std::memcpy(mMask_, other.mMask_, sizeof(mMask_));
    std::memcpy(mSize_, other.mSize_, sizeof(mSize_));
    std::memcpy(ssh_, other.ssh_, sizeof(ssh_));
    std::memcpy(ssl_, other.ssl_, sizeof(ssl_));
    std::memcpy(dec_, other.dec_, sizeof(dec_));
    pPtr_ = pMem_.data();
    xPtr_ = xMem_.data();
    yPtr_ = yMem_.data();
}

Dsp56002& Dsp56002::operator=(const Dsp56002& other) {
    if (this != &other) {
        a_ = other.a_; b_ = other.b_; x0_ = other.x0_; x1_ = other.x1_; y0_ = other.y0_; y1_ = other.y1_;
        pc_ = other.pc_; sr_ = other.sr_; omr_ = other.omr_; la_ = other.la_; lc_ = other.lc_; sp_ = other.sp_;
        std::memcpy(r_, other.r_, sizeof(r_));
        std::memcpy(n_, other.n_, sizeof(n_));
        std::memcpy(m_, other.m_, sizeof(m_));
        std::memcpy(mMask_, other.mMask_, sizeof(mMask_));
        std::memcpy(mSize_, other.mSize_, sizeof(mSize_));
        std::memcpy(ssh_, other.ssh_, sizeof(ssh_));
        std::memcpy(ssl_, other.ssl_, sizeof(ssl_));
        std::memcpy(dec_, other.dec_, sizeof(dec_));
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
    }
    return *this;
}

void Dsp56002::reset() {
    std::fill(pMem_.begin(), pMem_.end(), 0u);
    std::fill(xMem_.begin(), xMem_.end(), 0u);
    std::fill(yMem_.begin(), yMem_.end(), 0u);
    for (int i = 0; i < 512; ++i) dec_[i] = DecodedOp{};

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
    op &= 0xFFFFFFu;
    DecodedOp d{};
    d.raw = op;
    if (op == 0u) {
        d.kind = OP_NOP;
        dec_[addr] = d;
        return;
    }
    const uint8_t top4 = uint8_t((op >> 20) & 0xFu);
    d.alu = (top4 != 0u) ? uint8_t(op & 0xFFu) : 0u;

    if (top4 >= 0x8u) {
        // Dual X: and Y: Memory Data Move!
        d.kind = OP_DUAL_XY;
        d.f0 = uint8_t((op >> 18) & 3u); // rxReg index: 0=X0,1=X1,2=A,3=B
        d.f1 = uint8_t((op >> 16) & 3u); // ryReg index: 0=Y0,1=Y1,2=A,3=B
        uint8_t rrx = uint8_t((op >> 8) & 7u);
        d.f2 = rrx;
        d.f3 = uint8_t((op >> 11) & 3u); // mmx
        d.f4 = uint8_t(((rrx < 4u) ? 4u : 0u) | ((op >> 13) & 3u)); // rry
        d.f5 = uint8_t((op >> 20) & 3u); // mmy
        d.f6 = uint8_t(((op & 0x008000u) ? 1u : 0u) | ((op & 0x400000u) ? 2u : 0u)); // wx | (wy<<1)
    } else if (top4 >= 0x4u && top4 <= 0x7u && (op & 0xF40000u) != 0x400000u) {
        // Single X: or Y: move (skip if mode 6 extension word -> use OP_GENERIC for imm/abs)
        bool isEA = (op & 0x004000u) != 0;
        uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
        if (!isEA || ((mmrrr >> 3) & 7u) != 6u) {
            bool isY = (op & 0x080000u) != 0;
            d.kind = isY ? OP_SINGLE_Y : OP_SINGLE_X;
            d.f0 = uint8_t((((op >> 20) & 3u) << 3) | ((op >> 16) & 7u)); // reg
            d.f1 = mmrrr;
            d.f2 = uint8_t((isEA ? 1u : 0u) | ((op & 0x008000u) ? 2u : 0u)); // isEA | (isRead<<1)
        } else {
            d.kind = OP_GENERIC;
            d.alu = 0;
        }
    } else if (top4 == 0x2u || top4 == 0x3u) {
        uint8_t top8 = uint8_t((op >> 16) & 0xFFu);
        if ((op & 0xFFFF00u) == 0x200000u) {
            d.kind = OP_ALU_ONLY;
        } else if (top8 >= 0x24u) {
            d.kind = OP_MOVE_IMM8;
            d.f0 = uint8_t(top8 & 0x1Fu); // dst
            d.f1 = uint8_t((op >> 8) & 0xFFu); // ii
        } else if ((op & 0xFFE000u) != 0x204000u) {
            d.kind = OP_MOVE_REG;
            d.f0 = uint8_t((op >> 13) & 0x1Fu); // src
            d.f1 = uint8_t((op >> 8) & 0x1Fu);  // dst
        } else {
            d.kind = OP_R_UPDATE;
            d.f0 = uint8_t((op >> 8) & 0x1Fu);
        }
    } else if (top4 == 0x1u) {
        uint8_t mmrrr = uint8_t((op >> 8) & 0x3Fu);
        if (((mmrrr >> 3) & 7u) != 6u) {
            bool isRY = (op & 0x004000u) != 0;
            d.kind = isRY ? OP_MOVE_RY : OP_MOVE_XR;
            d.f0 = mmrrr;
            d.f1 = uint8_t((op & 0x008000u) ? 1u : 0u); // isRead
            if (!isRY) {
                d.f2 = uint8_t((op >> 18) & 3u); // r1 (0=X0,1=X1,2=A,3=B)
                d.f3 = uint8_t((op >> 17) & 1u); // s2 (0=A,1=B)
                d.f4 = uint8_t((op >> 16) & 1u); // d2 (0=Y0,1=Y1)
            } else {
                d.f2 = uint8_t((op >> 16) & 3u); // r2 (0=Y0,1=Y1,2=A,3=B)
                d.f3 = uint8_t((op >> 19) & 1u); // s1 (0=A,1=B)
                d.f4 = uint8_t((op >> 18) & 1u); // d1 (0=X0,1=X1)
            }
        } else {
            d.kind = OP_GENERIC;
            d.alu = 0;
        }
    } else if ((op & 0xFE0000u) == 0x020000u) {
        d.kind = OP_TCC;
        d.alu = 0;
        d.f0 = uint8_t((op >> 12) & 0xFu); // cc
        d.f1 = uint8_t((op >> 4) & 7u);    // jjj
        d.f2 = uint8_t((op & 0x08u) ? 1u : 0u); // dstIsB
        d.f3 = uint8_t((op & 0x010000u) ? 1u : 0u); // hasRMove (hi8==0x03)
        d.f4 = uint8_t((op >> 8) & 7u);    // ttt
        d.f5 = uint8_t(op & 7u);           // TTT
    } else if ((op & 0xFF0000u) == 0x0C0000u) {
        d.kind = OP_JMP_IMM12;
        d.alu = 0;
    } else if ((op & 0xFF0000u) == 0x0E0000u) {
        d.kind = OP_JCC_IMM12;
        d.alu = 0;
        d.f0 = uint8_t((op >> 12) & 0xFu);
    } else if (op == 0x08CE2Fu || op == 0x08CF2Fu) {
        d.kind = OP_MOVEP_SSI_TX;
        d.alu = 0;
        d.f0 = (op == 0x08CF2Fu) ? 1u : 0u;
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
    if (uint64_t(res >> 47) + 1ULL > 1ULL) f |= SR_E;
    uint64_t u = uint64_t(res) >> 46;
    if (((u ^ (u >> 1)) & 1u) == 0) f |= SR_U;
    sr_ = f;
}

NL1_FORCEINLINE void Dsp56002::updateFlagsBasic(int64_t res) {
    // Branchless CCR update: keeps C unchanged; updates V(0), Z, N, U, E
    uint16_t f = uint16_t(sr_ & ~(SR_V | SR_Z | SR_N | SR_U | SR_E));
    f |= (res == 0) ? SR_Z : 0;
    f |= (res < 0)  ? SR_N : 0;
    f |= (uint64_t(res >> 47) + 1ULL > 1ULL) ? SR_E : 0;
    uint64_t u = uint64_t(res) >> 46;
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

void Dsp56002::stackPush(uint16_t h, uint16_t l) {
    sp_ = uint8_t((sp_ + 1) & 0x0Fu);
    ssh_[sp_] = h;
    ssl_[sp_] = l;
}

void Dsp56002::stackPop(uint16_t& h, uint16_t& l) {
    h = ssh_[sp_];
    l = ssl_[sp_];
    sp_ = uint8_t((sp_ - 1) & 0x0Fu);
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
    } else {
        mMask_[r] = 0;
        mSize_[r] = 0;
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

uint32_t Dsp56002::readPeriphX(uint16_t addr) {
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

void Dsp56002::writePeriphX(uint16_t addr, uint32_t v) {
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
    // Clear HC flag immediately as DSP acknowledges the Host Command
    uint16_t vec = uint16_t((cvr_ & 0x1Fu) * 2u);
    cvr_ &= 0x7Fu;
    hostCmdCount_++;

    uint32_t w0 = pMem_[vec] & 0xFFFFFFu;
    uint32_t w1 = pMem_[vec + 1u] & 0xFFFFFFu;

    // Check if long interrupt (JSR at vector, e.g., $9B -> JSR $01E3, $9D -> JSR $01EA)
    if (w0 == 0x0BF080u || (w0 & 0xFFF000u) == 0x0D0000u) {
        uint16_t target = (w0 == 0x0BF080u) ? uint16_t(w1 & 0xFFFFu) : uint16_t(w0 & 0x0FFFu);
        uint16_t savedPc = pc_;
        uint16_t savedSr = sr_;
        stackPush(savedPc, savedSr);
        pc_ = target;
        // Execute the long interrupt handler to RTI synchronously so host command finishes atomically
        for (int guard = 0; guard < 128; ++guard) {
            uint32_t ins = pMem_[pc_++] & 0xFFFFFFu;
            totalInstructions_++;
            if (ins == 0x000004u) { // RTI
                uint16_t retPc = 0, retSr = 0;
                stackPop(retPc, retSr);
                pc_ = retPc;
                sr_ = retSr;
                break;
            }
            execInstruction(ins, false);
            // Handle REP inside long interrupt (e.g. P:$1F0: rep #6; nop)
            if (repActive_) {
                uint32_t repOp = pMem_[pc_++] & 0xFFFFFFu;
                uint16_t cnt = repCount_;
                repActive_ = false;
                for (uint16_t r = 0; r < cnt; ++r) {
                    totalInstructions_++;
                    execInstruction(repOp, false);
                }
            }
        }
    } else {
        // 2-word Fast Interrupt: execute w0 and w1 without altering main PC/SR/stack!
        uint16_t savedPc = pc_;
        pc_ = vec + 1u;
        totalInstructions_++;
        execInstruction(w0, true);
        if (w1 != 0x000000u) {
            pc_ = vec + 2u;
            totalInstructions_++;
            execInstruction(w1, true);
        }
        pc_ = savedPc;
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
                    int64_t dl = sext56(dstAcc << 1);
                    int64_t res = sext56(dl + srcAcc);
                    bool carry = (((uint64_t(dl) & 0x00FFFFFFFFFFFFFFULL) + (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL)) >> 56) != 0;
                    bool ovf = ((~(dl ^ srcAcc) & (dl ^ res)) & (1LL << 55)) != 0;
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
                    int64_t dl = sext56(dstAcc << 1);
                    int64_t res = sext56(dl - srcAcc);
                    bool carry = ((uint64_t(dl) & 0x00FFFFFFFFFFFFFFULL) < (uint64_t(srcAcc) & 0x00FFFFFFFFFFFFFFULL));
                    bool ovf = (((dl ^ srcAcc) & (dl ^ res)) & (1LL << 55)) != 0;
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
                    updateFlags(res, (sr_ & SR_C) != 0, ovf);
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
            // Data ALU registers (4..15) receive 8-bit signed fractional in MSB (ii << 16)!
            // AGU registers (R0-R7=16..23, N0-N7=24..31) receive zero-extended 8-bit integer!
            uint32_t val = (dd < 16u) ? (ii << 16) : ii;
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
                switch (lll) {
                    case 0: vx = uint32_t((a_ >> 24) & 0xFFFFFFu); vy = uint32_t(a_ & 0xFFFFFFu); break;
                    case 1: vx = uint32_t((b_ >> 24) & 0xFFFFFFu); vy = uint32_t(b_ & 0xFFFFFFu); break;
                    case 2: vx = x1_; vy = x0_; break;
                    case 3: vx = y1_; vy = y0_; break;
                    case 4: vx = readAccum24Limited(a_); vy = uint32_t(a_ & 0xFFFFFFu); break;
                    case 5: vx = readAccum24Limited(b_); vy = uint32_t(b_ & 0xFFFFFFu); break;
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

            // JCLR / JSET (0x0A); register form has bit 6 == 0 (bit 6 == 1 is BCLR/BSET #n, D)
            if (hi8 == 0x0A && ((op & 0x000080u) != 0 || (op & 0x00C0C0u) == 0x00C000u)) {
                bool isJset = (op & 0x000020u) != 0;
                uint16_t target = uint16_t(pMem_[pc_++] & 0xFFFFu);
                uint32_t val = 0;
                if ((op & 0x00C000u) == 0x00C000u && !(op & 0x000080u)) {
                    // Register JCLR/JSET #b, D, xxxx (e.g. 0x0ACF00 = JCLR #0, B, $0050)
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
                if (bitIsSet == isJset) pc_ = target;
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
    if ((cvr_ & 0x80u) && (hcr_ & 0x04u)) {
        serviceHostCommand();
    }

    uint16_t curPc = pc_;
    uint32_t op = pMem_[pc_++] & 0xFFFFFFu;
    totalInstructions_++;

    if (repActive_) {
        uint16_t cnt = repCount_;
        repActive_ = false;
        for (uint16_t i = 0; i < cnt; ++i) {
            if (i > 0) totalInstructions_++;
            execInstruction(op, false);
        }
        // Check DO loop end after REP finishes
        if ((sr_ & SR_LF) && curPc == la_) {
            if (lc_ > 1) {
                lc_--;
                pc_ = ssh_[sp_];
            } else {
                uint16_t d1, d2;
                stackPop(d1, d2);
                sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                stackPop(la_, lc_);
            }
        }
        return int(cnt > 0 ? cnt : 1);
    }

    execInstruction(op, false);

    // Hardware DO loop check: if we just executed the instruction at LA (end of loop)
    if ((sr_ & SR_LF) && curPc == la_) {
        if (lc_ > 1) {
            lc_--;
            pc_ = ssh_[sp_];
        } else {
            uint16_t d1, d2;
            stackPop(d1, d2);
            sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
            stackPop(la_, lc_);
        }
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

void Dsp56002::execAluSlow(uint8_t b, int64_t& outVal, bool& hasDst, bool& dstIsB) {
    execAlu(b, outVal, hasDst, dstIsB);
}

bool Dsp56002::runUntilSsiTx(int maxSteps, int32_t& outSample24) {
    if (!running_) {
        outSample24 = 0;
        return false;
    }
    if ((cvr_ & 0x80u) && (hcr_ & 0x04u)) {
        serviceHostCommand();
    }
    ssiTxWritten_ = false;
    const uint32_t* p = pPtr_;
    uint32_t* xMem = xPtr_;
    uint32_t* yMem = yPtr_;
    int steps = 0;

#if defined(__clang__) || defined(__GNUC__)
    static void* const kDispatch[] = {
        &&L_OP_GENERIC,
        &&L_OP_NOP,
        &&L_OP_ALU_ONLY,
        &&L_OP_MOVE_REG,
        &&L_OP_MOVE_IMM8,
        &&L_OP_SINGLE_X,
        &&L_OP_SINGLE_Y,
        &&L_OP_DUAL_XY,
        &&L_OP_MOVE_XR,
        &&L_OP_MOVE_RY,
        &&L_OP_TCC,
        &&L_OP_R_UPDATE,
        &&L_OP_JMP_IMM12,
        &&L_OP_JCC_IMM12,
        &&L_OP_MOVEP_SSI_TX
    };
    const DecodedOp* const decBase = dec_;
    uint16_t rPc = pc_;
    uint16_t curPc = 0;
    const DecodedOp* dp = nullptr;
    auto calcLaStop = [&]() __attribute__((always_inline)) -> uint32_t {
        return (sr_ & SR_LF) ? uint32_t(la_) : 0x10000u;
    };
    uint32_t laStop = calcLaStop();

#define NL1_DISPATCH_NO_LOOP() do { \
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT; \
    curPc = rPc; \
    rPc = uint16_t(rPc + 1u); \
    if (NL1_UNLIKELY(curPc >= 512u || repActive_)) goto L_SLOW_FETCH; \
    dp = &decBase[curPc]; \
    const void* _tgt = kDispatch[dp->kind]; \
    __asm__ volatile("" : "+r"(_tgt)); \
    goto *_tgt; \
} while (0)

#define NL1_NEXT() do { \
    ++steps; \
    if (NL1_UNLIKELY(uint32_t(curPc) == laStop)) goto L_DO_END; \
    NL1_DISPATCH_NO_LOOP(); \
} while (0)

    NL1_DISPATCH_NO_LOOP();

L_OP_NOP:
    NL1_NEXT();

L_OP_ALU_ONLY: {
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    execAluFast(dp->alu, aluVal, aluHasDst, aluDstIsB);
    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
    NL1_NEXT();
}

L_OP_DUAL_XY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    const uint16_t addrX = evalDualEA(d.f3, d.f2);
    const uint16_t addrY = evalDualEA(d.f5, d.f4);
    const bool wx = (d.f6 & 1u) != 0;
    const bool wy = (d.f6 & 2u) != 0;
    uint32_t vx = 0, vy = 0;
    if (wx) {
        vx = (addrX < 0xFFC0u) ? xMem[addrX] : readPeriphX(addrX);
    } else {
        switch (d.f0) {
            case 0: vx = x0_; break;
            case 1: vx = x1_; break;
            case 2: vx = readAccum24Limited(a_); break;
            default: vx = readAccum24Limited(b_); break;
        }
    }
    if (wy) {
        vy = yMem[addrY];
    } else {
        switch (d.f1) {
            case 0: vy = y0_; break;
            case 1: vy = y1_; break;
            case 2: vy = readAccum24Limited(a_); break;
            default: vy = readAccum24Limited(b_); break;
        }
    }
    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
    if (wx) {
        switch (d.f0) {
            case 0: x0_ = vx; break;
            case 1: x1_ = vx; break;
            case 2: writeAccum24(a_, vx); break;
            default: writeAccum24(b_, vx); break;
        }
    } else {
        if (addrX < 0xFFC0u) xMem[addrX] = vx; else writePeriphX(addrX, vx);
    }
    if (wy) {
        switch (d.f1) {
            case 0: y0_ = vy; break;
            case 1: y1_ = vy; break;
            case 2: writeAccum24(a_, vy); break;
            default: writeAccum24(b_, vy); break;
        }
    } else {
        yMem[addrY] = vy;
    }
    NL1_NEXT();
}

L_OP_SINGLE_X:
L_OP_SINGLE_Y: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    bool usedExt = false; uint32_t immVal = 0;
    const uint16_t addr = (d.f2 & 1u) ? evalEA(d.f1, usedExt, immVal) : uint16_t(d.f1);
    const bool isRead = (d.f2 & 2u) != 0;
    const bool isY = (d.kind == OP_SINGLE_Y);
    if (isRead) {
        uint32_t v = isY ? yMem[addr] : ((addr < 0xFFC0u) ? xMem[addr] : readPeriphX(addr));
        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
        writeReg6(d.f0, v);
    } else {
        uint32_t v = readReg6(d.f0);
        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
        if (isY) yMem[addr] = v;
        else if (addr < 0xFFC0u) xMem[addr] = v;
        else writePeriphX(addr, v);
    }
    laStop = calcLaStop();
    NL1_NEXT();
}

L_OP_MOVE_XR: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    bool usedExt = false; uint32_t immVal = 0;
    const uint16_t addr = evalEA(d.f0, usedExt, immVal);
    const uint32_t v2 = readAccum24Limited(d.f3 ? b_ : a_);
    if (d.f1) {
        const uint32_t v1 = (addr < 0xFFC0u) ? xMem[addr] : readPeriphX(addr);
        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
        switch (d.f2) {
            case 0: x0_ = v1; break;
            case 1: x1_ = v1; break;
            case 2: writeAccum24(a_, v1); break;
            default: writeAccum24(b_, v1); break;
        }
    } else {
        uint32_t v1 = 0;
        switch (d.f2) {
            case 0: v1 = x0_; break;
            case 1: v1 = x1_; break;
            case 2: v1 = readAccum24Limited(a_); break;
            default: v1 = readAccum24Limited(b_); break;
        }
        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
        if (addr < 0xFFC0u) xMem[addr] = v1; else writePeriphX(addr, v1);
    }
    if (d.f4) y1_ = v2; else y0_ = v2;
    NL1_NEXT();
}

L_OP_MOVE_RY: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    bool usedExt = false; uint32_t immVal = 0;
    const uint16_t addr = evalEA(d.f0, usedExt, immVal);
    const uint32_t v1 = readAccum24Limited(d.f3 ? b_ : a_);
    if (d.f1) {
        const uint32_t v2 = yMem[addr];
        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
        switch (d.f2) {
            case 0: y0_ = v2; break;
            case 1: y1_ = v2; break;
            case 2: writeAccum24(a_, v2); break;
            default: writeAccum24(b_, v2); break;
        }
    } else {
        uint32_t v2 = 0;
        switch (d.f2) {
            case 0: v2 = y0_; break;
            case 1: v2 = y1_; break;
            case 2: v2 = readAccum24Limited(a_); break;
            default: v2 = readAccum24Limited(b_); break;
        }
        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
        yMem[addr] = v2;
    }
    if (d.f4) x1_ = v1; else x0_ = v1;
    NL1_NEXT();
}

L_OP_MOVE_REG: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    uint32_t v = readReg6(d.f0);
    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
    writeReg6(d.f1, v);
    laStop = calcLaStop();
    NL1_NEXT();
}

L_OP_MOVE_IMM8: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
    uint32_t val = (d.f0 < 16u) ? (uint32_t(d.f1) << 16) : uint32_t(d.f1);
    writeReg6(d.f0, val);
    laStop = calcLaStop();
    NL1_NEXT();
}

L_OP_TCC: {
    const DecodedOp& d = *dp;
    if (testCond(d.f0)) {
        int64_t srcVal = 0;
        switch (d.f1) {
            case 0: srcVal = d.f2 ? a_ : b_; break;
            case 4: srcVal = int64_t(sext24(x0_)) << 24; break;
            case 5: srcVal = int64_t(sext24(y0_)) << 24; break;
            case 6: srcVal = int64_t(sext24(x1_)) << 24; break;
            case 7: srcVal = int64_t(sext24(y1_)) << 24; break;
            default: break;
        }
        if (d.f2) b_ = srcVal; else a_ = srcVal;
        if (d.f3) r_[d.f5] = r_[d.f4];
    }
    NL1_NEXT();
}

L_OP_R_UPDATE: {
    const DecodedOp& d = *dp;
    int64_t aluVal = 0; bool aluHasDst = false; bool aluDstIsB = false;
    if (d.alu != 0) execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
    bool usedExt = false; uint32_t immVal = 0;
    (void)evalEA(d.f0, usedExt, immVal);
    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
    NL1_NEXT();
}

L_OP_JMP_IMM12:
    rPc = uint16_t(dp->raw & 0x0FFFu);
    NL1_NEXT();

L_OP_JCC_IMM12:
    if (testCond(dp->f0)) rPc = uint16_t(dp->raw & 0x0FFFu);
    NL1_NEXT();

L_OP_MOVEP_SSI_TX: {
    const uint32_t sv = readAccum24Limited(dp->f0 ? b_ : a_);
    ssiTxData_ = sext24(sv);
    ssiTxEmpty_ = false;
    ssiTxWritten_ = false;
    pc_ = rPc;
    if (NL1_UNLIKELY(curPc == la_ && (sr_ & SR_LF))) {
        if (lc_ > 1) { lc_--; pc_ = ssh_[sp_]; }
        else {
            uint16_t d1, d2; stackPop(d1, d2);
            sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
            stackPop(la_, lc_);
        }
    }
    totalInstructions_ += uint64_t(steps + 1);
    outSample24 = ssiTxData_;
    return true;
}

L_OP_GENERIC:
    pc_ = rPc;
    execInstruction(dp->raw, false);
    rPc = pc_;
    laStop = calcLaStop();
    if (NL1_UNLIKELY(ssiTxWritten_)) goto L_SSI_RETURN;
    NL1_NEXT();

L_SLOW_FETCH: {
    pc_ = rPc;
    uint32_t op = p[curPc];
    if (repActive_) {
        uint16_t cnt = repCount_;
        repActive_ = false;
        for (uint16_t k = 0; k < cnt; ++k) {
            if (k > 0) totalInstructions_++;
            execInstruction(op, false);
        }
    } else {
        execInstruction(op, false);
    }
    rPc = pc_;
    laStop = calcLaStop();
    if (NL1_UNLIKELY(ssiTxWritten_)) goto L_SSI_RETURN;
    NL1_NEXT();
}

L_DO_END:
    if ((sr_ & SR_LF) != 0) {
        if (lc_ > 1) {
            lc_--;
            rPc = ssh_[sp_];
        } else {
            uint16_t d1, d2;
            stackPop(d1, d2);
            sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
            stackPop(la_, lc_);
            laStop = calcLaStop();
        }
    }
    NL1_DISPATCH_NO_LOOP();

L_SSI_RETURN:
    pc_ = rPc;
    if (curPc == la_ && (sr_ & SR_LF)) {
        if (lc_ > 1) { lc_--; pc_ = ssh_[sp_]; }
        else {
            uint16_t d1, d2; stackPop(d1, d2);
            sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
            stackPop(la_, lc_);
        }
    }
    totalInstructions_ += uint64_t(steps + 1);
    outSample24 = consumeSsiTx();
    return true;

L_EXIT:
    pc_ = rPc;
    totalInstructions_ += uint64_t(steps);
    outSample24 = 0;
    return false;
#undef NL1_DISPATCH_NO_LOOP
#undef NL1_NEXT
#else
    for (; steps < maxSteps; ++steps) {
        const uint16_t curPc = pc_++;
        if (curPc < 512u && !repActive_) {
            const DecodedOp& d = dec_[curPc];
            int64_t aluVal = 0;
            bool aluHasDst = false;
            bool aluDstIsB = false;
            if (d.alu != 0) {
                execAluFast(d.alu, aluVal, aluHasDst, aluDstIsB);
            }
            switch (d.kind) {
                case OP_NOP:
                    break;
                case OP_ALU_ONLY:
                    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                    break;
                case OP_DUAL_XY: {
                    const uint16_t addrX = evalDualEA(d.f3, d.f2);
                    const uint16_t addrY = evalDualEA(d.f5, d.f4);
                    const bool wx = (d.f6 & 1u) != 0;
                    const bool wy = (d.f6 & 2u) != 0;

                    uint32_t vx = 0, vy = 0;
                    if (wx) {
                        vx = (addrX < 0xFFC0u) ? xMem[addrX] : readPeriphX(addrX);
                    } else {
                        switch (d.f0) {
                            case 0: vx = x0_; break;
                            case 1: vx = x1_; break;
                            case 2: vx = readAccum24Limited(a_); break;
                            default: vx = readAccum24Limited(b_); break;
                        }
                    }
                    if (wy) {
                        vy = yMem[addrY];
                    } else {
                        switch (d.f1) {
                            case 0: vy = y0_; break;
                            case 1: vy = y1_; break;
                            case 2: vy = readAccum24Limited(a_); break;
                            default: vy = readAccum24Limited(b_); break;
                        }
                    }

                    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }

                    if (wx) {
                        switch (d.f0) {
                            case 0: x0_ = vx; break;
                            case 1: x1_ = vx; break;
                            case 2: writeAccum24(a_, vx); break;
                            default: writeAccum24(b_, vx); break;
                        }
                    } else {
                        if (addrX < 0xFFC0u) xMem[addrX] = vx; else writePeriphX(addrX, vx);
                    }
                    if (wy) {
                        switch (d.f1) {
                            case 0: y0_ = vy; break;
                            case 1: y1_ = vy; break;
                            case 2: writeAccum24(a_, vy); break;
                            default: writeAccum24(b_, vy); break;
                        }
                    } else {
                        yMem[addrY] = vy;
                    }
                    break;
                }
                case OP_SINGLE_X:
                case OP_SINGLE_Y: {
                    bool usedExt = false; uint32_t immVal = 0;
                    const uint16_t addr = (d.f2 & 1u) ? evalEA(d.f1, usedExt, immVal) : uint16_t(d.f1);
                    const bool isRead = (d.f2 & 2u) != 0;
                    const bool isY = (d.kind == OP_SINGLE_Y);
                    if (isRead) {
                        uint32_t v = isY ? yMem[addr] : ((addr < 0xFFC0u) ? xMem[addr] : readPeriphX(addr));
                        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                        writeReg6(d.f0, v);
                    } else {
                        uint32_t v = readReg6(d.f0);
                        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                        if (isY) yMem[addr] = v;
                        else if (addr < 0xFFC0u) xMem[addr] = v;
                        else writePeriphX(addr, v);
                    }
                    break;
                }
                case OP_MOVE_XR: {
                    bool usedExt = false; uint32_t immVal = 0;
                    const uint16_t addr = evalEA(d.f0, usedExt, immVal);
                    const uint32_t v2 = readAccum24Limited(d.f3 ? b_ : a_);
                    if (d.f1) { // isRead
                        const uint32_t v1 = (addr < 0xFFC0u) ? xMem[addr] : readPeriphX(addr);
                        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                        switch (d.f2) {
                            case 0: x0_ = v1; break;
                            case 1: x1_ = v1; break;
                            case 2: writeAccum24(a_, v1); break;
                            default: writeAccum24(b_, v1); break;
                        }
                    } else {
                        uint32_t v1 = 0;
                        switch (d.f2) {
                            case 0: v1 = x0_; break;
                            case 1: v1 = x1_; break;
                            case 2: v1 = readAccum24Limited(a_); break;
                            default: v1 = readAccum24Limited(b_); break;
                        }
                        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                        if (addr < 0xFFC0u) xMem[addr] = v1; else writePeriphX(addr, v1);
                    }
                    if (d.f4) y1_ = v2; else y0_ = v2;
                    break;
                }
                case OP_MOVE_RY: {
                    bool usedExt = false; uint32_t immVal = 0;
                    const uint16_t addr = evalEA(d.f0, usedExt, immVal);
                    const uint32_t v1 = readAccum24Limited(d.f3 ? b_ : a_);
                    if (d.f1) { // isRead
                        const uint32_t v2 = yMem[addr];
                        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                        switch (d.f2) {
                            case 0: y0_ = v2; break;
                            case 1: y1_ = v2; break;
                            case 2: writeAccum24(a_, v2); break;
                            default: writeAccum24(b_, v2); break;
                        }
                    } else {
                        uint32_t v2 = 0;
                        switch (d.f2) {
                            case 0: v2 = y0_; break;
                            case 1: v2 = y1_; break;
                            case 2: v2 = readAccum24Limited(a_); break;
                            default: v2 = readAccum24Limited(b_); break;
                        }
                        if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                        yMem[addr] = v2;
                    }
                    if (d.f4) x1_ = v1; else x0_ = v1;
                    break;
                }
                case OP_MOVE_REG: {
                    uint32_t v = readReg6(d.f0);
                    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                    writeReg6(d.f1, v);
                    break;
                }
                case OP_MOVE_IMM8: {
                    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                    uint32_t val = (d.f0 < 16u) ? (uint32_t(d.f1) << 16) : uint32_t(d.f1);
                    writeReg6(d.f0, val);
                    break;
                }
                case OP_TCC: {
                    if (testCond(d.f0)) {
                        int64_t srcVal = 0;
                        switch (d.f1) {
                            case 0: srcVal = d.f2 ? a_ : b_; break;
                            case 4: srcVal = int64_t(sext24(x0_)) << 24; break;
                            case 5: srcVal = int64_t(sext24(y0_)) << 24; break;
                            case 6: srcVal = int64_t(sext24(x1_)) << 24; break;
                            case 7: srcVal = int64_t(sext24(y1_)) << 24; break;
                            default: break;
                        }
                        if (d.f2) b_ = srcVal; else a_ = srcVal;
                        if (d.f3) r_[d.f5] = r_[d.f4];
                    }
                    break;
                }
                case OP_R_UPDATE: {
                    bool usedExt = false; uint32_t immVal = 0;
                    (void)evalEA(d.f0, usedExt, immVal);
                    if (aluHasDst) { if (aluDstIsB) b_ = aluVal; else a_ = aluVal; }
                    break;
                }
                case OP_JMP_IMM12:
                    pc_ = uint16_t(d.raw & 0x0FFFu);
                    break;
                case OP_JCC_IMM12:
                    if (testCond(d.f0)) pc_ = uint16_t(d.raw & 0x0FFFu);
                    break;
                case OP_MOVEP_SSI_TX: {
                    const uint32_t sv = readAccum24Limited(d.f0 ? b_ : a_);
                    ssiTxData_ = sext24(sv);
                    ssiTxEmpty_ = false;
                    ssiTxWritten_ = false;
                    if (NL1_UNLIKELY(curPc == la_ && (sr_ & SR_LF))) {
                        if (lc_ > 1) { lc_--; pc_ = ssh_[sp_]; }
                        else {
                            uint16_t d1, d2; stackPop(d1, d2);
                            sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                            stackPop(la_, lc_);
                        }
                    }
                    totalInstructions_ += uint64_t(steps + 1);
                    outSample24 = ssiTxData_;
                    return true;
                }
                default:
                    execInstruction(d.raw, false);
                    if (ssiTxWritten_) {
                        if (curPc == la_ && (sr_ & SR_LF)) {
                            if (lc_ > 1) { lc_--; pc_ = ssh_[sp_]; }
                            else {
                                uint16_t d1, d2; stackPop(d1, d2);
                                sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                                stackPop(la_, lc_);
                            }
                        }
                        totalInstructions_ += uint64_t(steps + 1);
                        outSample24 = consumeSsiTx();
                        return true;
                    }
                    break;
            }
        } else {
            uint32_t op = p[curPc];
            if (repActive_) {
                uint16_t cnt = repCount_;
                repActive_ = false;
                for (uint16_t k = 0; k < cnt; ++k) {
                    if (k > 0) totalInstructions_++;
                    execInstruction(op, false);
                }
            } else {
                execInstruction(op, false);
            }
            if (ssiTxWritten_) {
                if (curPc == la_ && (sr_ & SR_LF)) {
                    if (lc_ > 1) { lc_--; pc_ = ssh_[sp_]; }
                    else {
                        uint16_t d1, d2; stackPop(d1, d2);
                        sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
                        stackPop(la_, lc_);
                    }
                }
                totalInstructions_ += uint64_t(steps + 1);
                outSample24 = consumeSsiTx();
                return true;
            }
        }

        if (NL1_UNLIKELY(curPc == la_ && (sr_ & SR_LF))) {
            if (lc_ > 1) {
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
