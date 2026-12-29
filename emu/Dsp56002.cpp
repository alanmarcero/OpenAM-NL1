#include "Dsp56002.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#if defined(__x86_64__) || defined(_M_X64)
#define NL1_DSP_JIT_X64 1
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#if defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#endif
#endif
#endif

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
    : pMem_(kMemSize, 0), xyMem_(kMemSize * 2u, 0) {
    pPtr_ = pMem_.data();
    xPtr_ = xyMem_.data();
    yPtr_ = xyMem_.data() + kMemSize;
    reset();
}

Dsp56002::~Dsp56002() {
    if (jitDonor_ != nullptr && jitDonor_->jitSharedFollower_ == this) {
        jitDonor_->jitSharedFollower_ = nullptr;
    }
    invalidateJitBindings();
    if (jitSharedFollower_ != nullptr) {
        jitSharedFollower_->jitDonor_ = nullptr;
        jitSharedFollower_ = nullptr;
    }
    freeJit();
}

void Dsp56002::setJitDonor(Dsp56002* donor) noexcept {
    if (jitDonor_ == donor) return;
    if (jitDonor_ != nullptr && jitDonor_->jitSharedFollower_ == this) {
        jitDonor_->jitSharedFollower_ = nullptr;
    }
    jitDonor_ = (donor != this) ? donor : nullptr;
    if (jitDonor_ != nullptr) {
        jitDonor_->jitSharedFollower_ = this;
    }
    handlersBound_ = false;
    jitFn_ = nullptr;
}

void Dsp56002::invalidateJitBindings() noexcept {
    handlersBound_ = false;
    if (jitSharedFollower_ != nullptr) {
        jitSharedFollower_->handlersBound_ = false;
        jitSharedFollower_->jitFn_ = nullptr;
    }
}

Dsp56002::Dsp56002(const Dsp56002& other)
    : a_(other.a_), b_(other.b_), linearMask_(other.linearMask_),
      pc_(other.pc_), sr_(other.sr_), omr_(other.omr_), la_(other.la_), lc_(other.lc_), sp_(other.sp_),
      pMem_(other.pMem_), xyMem_(other.xyMem_),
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
    jitBuf_ = nullptr;
    jitFn_ = nullptr;
    jitStaticMMask_ = 0u;
    jitStaticNMask_ = 0u;
    jitSafeXMask_ = 0u;
    jitConstBaseMask_ = 0u;
    jitEverMutatedM_ = 0u;
    jitEverMutatedN_ = 0u;
    jitEverUnsafeX_ = 0u;
    jitEverVarBase_ = 0u;
    jitNoScaling_ = false;
    std::memset(jitMutCountM_, 0, sizeof(jitMutCountM_));
    std::memset(jitMutCountN_, 0, sizeof(jitMutCountN_));
    jitIsMapJit_ = false;
    jitDonor_ = nullptr;
    jitSharedFollower_ = nullptr;
    std::memset(jitSlots_, 0, sizeof(jitSlots_));
    std::memset(jitBlockHead_, 0, sizeof(jitBlockHead_));
    std::memset(jitStaticM_, 0, sizeof(jitStaticM_));
    std::memset(jitStaticN_, 0, sizeof(jitStaticN_));
    std::memset(jitStaticBase_, 0, sizeof(jitStaticBase_));
    pPtr_ = pMem_.data();
    xPtr_ = xyMem_.data();
    yPtr_ = xyMem_.data() + kMemSize;
}

Dsp56002& Dsp56002::operator=(const Dsp56002& other) {
    if (this != &other) {
        a_ = other.a_; b_ = other.b_; linearMask_ = other.linearMask_;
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
        invalidateJitBindings();
        freeJit();
        jitStaticMMask_ = 0u;
        jitStaticNMask_ = 0u;
        jitSafeXMask_ = 0u;
        jitConstBaseMask_ = 0u;
        jitEverMutatedM_ = 0u;
        jitEverMutatedN_ = 0u;
        jitEverUnsafeX_ = 0u;
        jitEverVarBase_ = 0u;
        jitNoScaling_ = false;
        std::memset(jitMutCountM_, 0, sizeof(jitMutCountM_));
        std::memset(jitMutCountN_, 0, sizeof(jitMutCountN_));
        std::memset(jitSlots_, 0, sizeof(jitSlots_));
        std::memset(jitBlockHead_, 0, sizeof(jitBlockHead_));
        std::memset(jitStaticM_, 0, sizeof(jitStaticM_));
        std::memset(jitStaticN_, 0, sizeof(jitStaticN_));
        pMem_ = other.pMem_; xyMem_ = other.xyMem_;
        pPtr_ = pMem_.data(); xPtr_ = xyMem_.data(); yPtr_ = xyMem_.data() + kMemSize;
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
    std::fill(xyMem_.begin(), xyMem_.end(), 0u);
    for (int i = 0; i < 512; ++i) dec_[i] = DecodedOp{};
    invalidateJitBindings();
    jitFn_ = nullptr;
    jitStaticMMask_ = 0u;
    jitStaticNMask_ = 0u;
    jitSafeXMask_ = 0u;
    jitConstBaseMask_ = 0u;
    jitEverMutatedM_ = 0u;
    jitEverMutatedN_ = 0u;
    jitEverUnsafeX_ = 0u;
    jitEverVarBase_ = 0u;
    jitNoScaling_ = false;
    std::memset(jitMutCountM_, 0, sizeof(jitMutCountM_));
    std::memset(jitMutCountN_, 0, sizeof(jitMutCountN_));
    std::memset(jitBlockHead_, 0, sizeof(jitBlockHead_));
    std::memset(jitStaticN_, 0, sizeof(jitStaticN_));
    std::memset(jitStaticBase_, 0, sizeof(jitStaticBase_));

    // Populate Motorola DSP56002 internal 256-word Sine ROM table at Y:$0100..Y:$01FF
    constexpr double kTwoPi = 6.283185307179586476925286766559;
    for (int i = 0; i < 256; ++i) {
        double s = std::sin(kTwoPi * double(i) / 256.0);
        int32_t v = int32_t(std::llround(s * 8388607.0));
        if (v > 0x7FFFFF) v = 0x7FFFFF;
        if (v < -0x800000) v = -0x800000;
        yPtr_[0x0100 + i] = uint32_t(v) & 0xFFFFFFu;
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
    invalidateJitBindings();
    op &= 0xFFFFFFu;
    DecodedOp d{};
    if (op == 0u) {
        d.kind = OP_NOP;
        dec_[addr] = d;
        return;
    }
    if ((op & 0xFE40A0u) == 0x040020u && (op & 0x1Fu) <= 7u) {
        d.kind = OP_MOVEC_AA_M;
        d.alu = 0;
        d.f0 = uint8_t(op & 7u);
        d.f1 = uint8_t((op >> 8) & 0x3Fu);
        d.f2 = uint8_t(((op & 0x008000u) ? 1u : 0u) | ((op & 0x000040u) ? 2u : 0u));
        dec_[addr] = d;
        return;
    }
    if ((op & 0xFEC080u) == 0x0A0000u) {
        d.kind = OP_BTST_AA;
        d.alu = 0;
        d.f0 = uint8_t((op >> 8) & 0x3Fu);
        d.f1 = uint8_t(op & 0x1Fu);
        d.f2 = (op & 0x40u) ? 1u : 0u;
        d.f3 = uint8_t((((op >> 16) & 1u) << 1) | ((op >> 5) & 1u));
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
    if ((jitStaticMMask_ & uint8_t(1u << r)) != 0u && val != jitStaticM_[r]) {
        if (++jitMutCountM_[r] >= 4u) {
            jitEverMutatedM_ |= uint8_t(1u << r);
        }
        invalidateJitBindings();
    }
    m_[r] = val;
    if (val >= 1u && val <= 0x7FFFu) {
        int32_t modSize = int32_t(val) + 1;
        uint32_t p2 = 1;
        while (p2 < uint32_t(modSize)) p2 <<= 1;
        mMask_[r] = uint16_t(~(p2 - 1u));
        mSize_[r] = modSize;
        linearMask_ &= uint8_t(~(1u << r));
        return;
    }
    mMask_[r] = 0;
    mSize_[r] = 65536;
    linearMask_ |= uint8_t(1u << r);
}

NL1_FORCEINLINE void Dsp56002::updateR(uint8_t r, int32_t delta) {
    r &= 7u;
    const int32_t modSize = mSize_[r];
    if (modSize == 65536) {
        r_[r] = uint16_t((int32_t(r_[r]) + delta) & 0xFFFF);
        return;
    }
    const uint16_t base = uint16_t(r_[r] & mMask_[r]);
    int32_t offset = int32_t(r_[r] - base) + delta;
    if (offset >= modSize) {
        offset -= modSize;
        if (NL1_UNLIKELY(offset >= modSize)) offset %= modSize;
    } else if (offset < 0) {
        offset += modSize;
        if (NL1_UNLIKELY(offset < 0)) offset = ((offset % modSize) + modSize) % modSize;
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
    const uint16_t addr = r_[r];
    if (mm == 0u) return addr;
    const uint16_t base = uint16_t(addr & mMask_[r]);
    const int32_t modSize = mSize_[r];
    int32_t off = int32_t(addr - base);
    if (mm == 3u) {
        off += 1;
        if (off >= modSize) off -= modSize;
        r_[r] = uint16_t(base + off);
        return addr;
    }
    if (mm == 2u) {
        off -= 1;
        if (off < 0) off += modSize;
        if (NL1_UNLIKELY(off >= modSize)) off -= modSize;
        r_[r] = uint16_t(base + off);
        return addr;
    }
    updateR(r, sext16(n_[r]));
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
        case 0x14: case 0x15: case 0x16: case 0x17: {
            const uint8_t rr = uint8_t(reg & 7u);
            const uint16_t rv = uint16_t(v & 0xFFFFu);
            if ((jitSafeXMask_ & uint8_t(1u << rr)) != 0u && rv >= 0x8000u) {
                jitEverUnsafeX_ |= uint8_t(1u << rr);
                invalidateJitBindings();
            }
            if ((jitConstBaseMask_ & uint8_t(1u << rr)) != 0u) {
                const uint16_t base = jitStaticBase_[rr];
                if ((rv & mMask_[rr]) != base || uint32_t(rv - base) >= uint32_t(mSize_[rr])) {
                    jitEverVarBase_ |= uint8_t(1u << rr);
                    invalidateJitBindings();
                }
            }
            r_[rr] = rv;
            break;
        }
        case 0x18: case 0x19: case 0x1A: case 0x1B:
        case 0x1C: case 0x1D: case 0x1E: case 0x1F: {
            const uint8_t nr = uint8_t(reg & 7u);
            const uint16_t nv = uint16_t(v & 0xFFFFu);
            if ((jitStaticNMask_ & uint8_t(1u << nr)) != 0u && nv != jitStaticN_[nr]) {
                if (++jitMutCountN_[nr] >= 4u) {
                    jitEverMutatedN_ |= uint8_t(1u << nr);
                }
                invalidateJitBindings();
            }
            n_[nr] = nv;
            break;
        }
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
        default: return xPtr_[addr] & 0xFFFFFFu;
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
                if (dst < 24u) writeReg6(uint8_t(0x10u | (dst & 7u)), res);
                if (dst >= 24u) writeReg6(uint8_t(0x18u | (dst & 7u)), res);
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

void Dsp56002::advanceDoEnd() noexcept {
    if (lc_ != 1u) {
        lc_--;
        pc_ = ssh_[sp_];
        return;
    }
    uint16_t d1 = 0;
    uint16_t d2 = 0;
    stackPop(d1, d2);
    sr_ = uint16_t((sr_ & ~SR_LF) | (d2 & SR_LF));
    stackPop(la_, lc_);
}

uint32_t Dsp56002::jitReadPeriphX(Dsp56002* self, uint32_t addr) {
    return self->readPeriphX(uint16_t(addr));
}

void Dsp56002::jitWritePeriphX(Dsp56002* self, uint32_t addr, uint32_t val) {
    self->writePeriphX(uint16_t(addr), val);
}

void Dsp56002::jitSetM(Dsp56002* self, uint32_t r, uint32_t val) {
    self->setM(uint8_t(r), uint16_t(val));
}

int Dsp56002::jitExecCold(Dsp56002* self, uint32_t cur) {
    self->pc_ = uint16_t(cur + 1u);
    const uint32_t op = self->pPtr_[cur] & 0xFFFFFFu;
    if (self->repActive_) {
        const uint32_t iters = (self->repCount_ == 0u) ? 65536u : uint32_t(self->repCount_);
        self->repActive_ = false;
        uint32_t k = 0;
        while (k < iters) {
            self->execInstructionSlow(op);
            ++k;
        }
        if (NL1_UNLIKELY(!self->repActive_ && (self->cvr_ & 0x80u) && (self->hcr_ & 0x04u)))
            self->serviceHostCommand();
        if (NL1_UNLIKELY((self->sr_ & SR_LF) != 0u && cur == self->la_))
            self->advanceDoEnd();
        return int(iters - 1u);
    }
    if ((op & 0xFF00F0u) == 0x0600A0u) {
        const uint16_t cnt = uint16_t(((op >> 8) & 0xFFu) | ((op & 0x0Fu) << 8));
        const uint32_t nextOp = self->pPtr_[self->pc_] & 0xFFFFFFu;
        if ((nextOp & 0xFFFFC0u) == 0x018040u) {
            const uint32_t divPc = self->pc_++;
            const uint32_t iters = (cnt == 0u) ? 65536u : uint32_t(cnt);
            const uint8_t dj = uint8_t((nextOp >> 4) & 3u);
            const int64_t s56 = int64_t(sext24(self->xy_[((dj & 1u) << 1) | (dj >> 1)])) << 24;
            const bool sNeg = (s56 < 0);
            const bool dstIsB = (nextOp & 0x08u) != 0;
            int64_t acc = dstIsB ? self->b_ : self->a_;
            uint64_t cBit = (self->sr_ & SR_C) ? 1ULL : 0ULL;
            uint32_t k = 0;
            while (k < iters) {
                const bool diffSign = ((acc < 0) != sNeg);
                const int64_t shifted = sext56(int64_t((uint64_t(acc) << 1) | cBit));
                acc = diffSign ? sext56(shifted + s56) : sext56(shifted - s56);
                cBit = (acc >= 0) ? 1ULL : 0ULL;
                ++k;
            }
            if (dstIsB) self->b_ = acc;
            if (!dstIsB) self->a_ = acc;
            self->sr_ = cBit ? uint16_t(self->sr_ | SR_C) : uint16_t(self->sr_ & ~SR_C);
            if (NL1_UNLIKELY((self->cvr_ & 0x80u) && (self->hcr_ & 0x04u)))
                self->serviceHostCommand();
            if (NL1_UNLIKELY((self->sr_ & SR_LF) != 0u && divPc == self->la_))
                self->advanceDoEnd();
            return int(iters);
        }
    }
    self->execInstructionSlow(op);
    if (NL1_UNLIKELY(!self->repActive_ && (self->cvr_ & 0x80u) && (self->hcr_ & 0x04u)))
        self->serviceHostCommand();
    if (NL1_UNLIKELY((self->sr_ & SR_LF) != 0u && cur == self->la_))
        self->advanceDoEnd();
    return 0;
}

void Dsp56002::freeJit() noexcept {
    if (jitSharedFollower_ != nullptr) {
        jitSharedFollower_->handlersBound_ = false;
        jitSharedFollower_->jitFn_ = nullptr;
    }
#if defined(NL1_DSP_JIT_X64)
    if (jitBuf_ != nullptr) {
#if defined(_WIN32)
        VirtualFree(jitBuf_, 0, MEM_RELEASE);
#else
        munmap(jitBuf_, kJitCap);
#endif
        jitBuf_ = nullptr;
    }
#endif
    jitFn_ = nullptr;
    jitIsMapJit_ = false;
}

void Dsp56002::compileJit(const bool canBeLa[512], const uint8_t curLiveIn[512]) {
#if !defined(NL1_DSP_JIT_X64)
    (void)canBeLa;
    (void)curLiveIn;
    jitFn_ = nullptr;
#else
    if (jitSharedFollower_ != nullptr) {
        jitSharedFollower_->handlersBound_ = false;
        jitSharedFollower_->jitFn_ = nullptr;
    }
    const bool noScaling = ((sr_ & (SR_S0 | SR_S1)) == 0u);
    jitNoScaling_ = noScaling;
    std::memcpy(jitLa_, canBeLa, sizeof(jitLa_));

    bool skipExt[512]{};
    uint16_t knownLoopStart[512];
    int initIdx = 0;
    while (initIdx < 512) {
        knownLoopStart[initIdx] = 0xFFFFu;
        ++initIdx;
    }
    int scanIdx = 0;
    while (scanIdx < 511) {
        if (!skipExt[scanIdx]) {
            const OpKind sk = dec_[scanIdx].kind;
            if (sk == OP_DO_IMM && scanIdx < 510) {
                const uint16_t endA = uint16_t(pPtr_[scanIdx + 1] & 0xFFFFu);
                if (endA < 512u) knownLoopStart[endA] = uint16_t(scanIdx + 2);
            }
            if (sk == OP_SXY_EXT || sk == OP_JBIT_SSI_SR || sk == OP_DO_IMM || sk == OP_JBIT_REG) {
                skipExt[scanIdx + 1] = true;
            }
        }
        ++scanIdx;
    }

    auto canJitAlu = [](uint8_t b) -> bool {
        if (b == 0u || (b & 0x80u) != 0u) return true;
        if (b & 0x40u) {
            const uint8_t op3 = uint8_t(b & 7u);
            return op3 == 0u || op3 == 1u || op3 == 4u || op3 == 5u;
        }
        const uint8_t op6 = uint8_t(b & 0x37u);
        return op6 == 0x01u || op6 == 0x03u || op6 == 0x05u
            || op6 == 0x10u || op6 == 0x13u || op6 == 0x14u
            || op6 == 0x20u || op6 == 0x22u || op6 == 0x30u
            || op6 == 0x32u || op6 == 0x36u;
    };

    std::memset(jitBlockHead_, 0, sizeof(jitBlockHead_));
    jitBlockHead_[0] = 1u;
    bool blockTerm[512]{};
    uint8_t dynamicM = jitEverMutatedM_;
    uint8_t dynamicN = jitEverMutatedN_;
    int bScan = 0;
    while (bScan < 512) {
        if (skipExt[bScan]) {
            blockTerm[bScan] = true;
            ++bScan;
            continue;
        }
        const DecodedOp& d = dec_[bScan];
        const OpKind k = d.kind;
        if (k == OP_MOVEC_AA_M && (d.f2 & 1u) != 0u) dynamicM |= uint8_t(1u << (d.f0 & 7u));
        if (k == OP_MOVE_REG && d.f1 >= 0x18u && d.f1 <= 0x1Fu) {
            dynamicN |= uint8_t(1u << (d.f1 & 7u));
        }
        const bool isRdN = (k == OP_SX_RD_NOP || k == OP_SX_RD_MPY || k == OP_SX_RD_ALU
                         || k == OP_SY_RD_NOP || k == OP_SY_RD_MPY || k == OP_SY_RD_ALU
                         || k == OP_MOVEP_SSI_RX);
        if (isRdN && d.f0 >= 0x18u && d.f0 <= 0x1Fu) {
            dynamicN |= uint8_t(1u << (d.f0 & 7u));
        }
        if (k == OP_SXY_EXT && (d.f1 & 1u) != 0u && d.f0 >= 0x18u && d.f0 <= 0x1Fu) {
            const bool sameImm = ((d.f1 & 4u) != 0u) && (bScan + 1 < 512)
                && (uint16_t(pPtr_[bScan + 1] & 0xFFFFu) == n_[d.f0 & 7u]);
            if (!sameImm) dynamicN |= uint8_t(1u << (d.f0 & 7u));
        }
        bool immDeopt = false;
        if (k == OP_MOVE_IMM8 && d.f0 >= 0x18u && d.f0 <= 0x1Fu && uint16_t(d.f1) != n_[d.f0 & 7u]) {
            immDeopt = true;
        }
        if (k == OP_MOVE_IMM8 && d.f0 >= 0x10u && d.f0 <= 0x17u) {
            const uint8_t rr = uint8_t(d.f0 & 7u);
            const uint16_t base = uint16_t(r_[rr] & mMask_[rr]);
            if (m_[rr] >= 1u && m_[rr] <= 0x1FFFu
                && ((uint16_t(d.f1) & mMask_[rr]) != base || uint32_t(uint16_t(d.f1) - base) >= uint32_t(mSize_[rr]))) {
                immDeopt = true;
            }
        }
        const bool isPar = (k == OP_NOP)
            || (k >= OP_ALU_ONLY && k <= OP_L_RD)
            || (k >= OP_DUAL_RR_MPY && k <= OP_SXY_EXT);
        const bool pureSingle = !canBeLa[bScan] && !immDeopt
            && ((isPar && k != OP_SXY_EXT && canJitAlu(d.alu))
                || k == OP_TCC
                || k == OP_MOVEP_SSI_RX
                || (k == OP_MOVEC_IMM && d.f0 <= 0x27u && d.f1 == m_[d.f0 & 7u])
                || k == OP_MOVEC_AA_M
                || k == OP_BTST_AA
                || (k == OP_ANDI_ORI && d.f0 != 0u));
        if (!pureSingle) {
            blockTerm[bScan] = true;
            if (bScan + 1 < 512) jitBlockHead_[bScan + 1] = 1u;
            const bool twoWord = (k == OP_SXY_EXT || k == OP_JBIT_SSI_SR || k == OP_DO_IMM
                               || k == OP_REP_IMM || k == OP_JBIT_REG);
            if (twoWord && bScan + 2 < 512) jitBlockHead_[bScan + 2] = 1u;
        }
        if (knownLoopStart[bScan] < 512u) jitBlockHead_[knownLoopStart[bScan]] = 1u;
        if (k == OP_JMP_IMM12 || k == OP_JCC_IMM12 || k == OP_JSR_IMM12) {
            const uint16_t tgt = uint16_t(d.f1) | (uint16_t(d.f2) << 8);
            if (tgt < 512u) jitBlockHead_[tgt] = 1u;
        }
        if ((k == OP_JBIT_SSI_SR || k == OP_JBIT_REG) && bScan + 1 < 512) {
            const uint16_t tgt = uint16_t(pPtr_[bScan + 1] & 0xFFFFu);
            if (tgt < 512u) jitBlockHead_[tgt] = 1u;
        }
        ++bScan;
    }

    uint8_t blockLen[512]{};
    uint16_t blockEnd[512]{};
    int hScan = 0;
    while (hScan < 512) {
        if (jitBlockHead_[hScan] != 0u) {
            uint8_t len = 1u;
            while (len < 64u && (hScan + int(len)) < 512 && !blockTerm[hScan + int(len) - 1]
                   && jitBlockHead_[hScan + int(len)] == 0u) {
                ++len;
            }
            if ((hScan + int(len)) < 512 && jitBlockHead_[hScan + int(len)] == 0u) {
                jitBlockHead_[hScan + int(len)] = 1u;
            }
            blockLen[hScan] = len;
            const uint16_t endSlot = uint16_t(hScan + int(len) - 1);
            uint8_t fill = 0u;
            while (fill < len) {
                blockEnd[hScan + int(fill)] = endSlot;
                ++fill;
            }
        }
        ++hScan;
    }

    jitStaticMMask_ = uint8_t(~dynamicM);
    jitStaticNMask_ = uint8_t(~dynamicN);
    int mIdx = 0;
    while (mIdx < 8) {
        jitStaticM_[mIdx] = m_[mIdx];
        jitStaticN_[mIdx] = n_[mIdx];
        jitStaticBase_[mIdx] = uint16_t(r_[mIdx] & mMask_[mIdx]);
        ++mIdx;
    }

    uint8_t safeX = 0u;
    uint8_t constBase = 0u;
    int sxIdx = 0;
    while (sxIdx < 8) {
        const uint8_t bit = uint8_t(1u << sxIdx);
        if ((jitStaticMMask_ & bit) != 0u && m_[sxIdx] >= 1u && m_[sxIdx] <= 0x1FFFu) {
            if ((jitEverUnsafeX_ & bit) == 0u && r_[sxIdx] < 0x8000u) {
                safeX |= bit;
            }
            if ((jitEverVarBase_ & bit) == 0u
                && uint32_t(r_[sxIdx] - jitStaticBase_[sxIdx]) < uint32_t(mSize_[sxIdx])) {
                constBase |= bit;
            }
        }
        ++sxIdx;
    }
    int propPass = 0;
    while (propPass < 8) {
        const uint8_t prevSafe = safeX;
        const uint8_t prevBase = constBase;
        int ps = 0;
        while (ps < 512) {
            if (!skipExt[ps]) {
                const DecodedOp& d = dec_[ps];
                const OpKind k = d.kind;
                const bool isMemRd = (k == OP_SX_RD_NOP || k == OP_SX_RD_MPY || k == OP_SX_RD_ALU
                                   || k == OP_SY_RD_NOP || k == OP_SY_RD_MPY || k == OP_SY_RD_ALU
                                   || k == OP_MOVEP_SSI_RX);
                if (isMemRd && d.f0 >= 0x10u && d.f0 <= 0x17u) {
                    const uint8_t clr = uint8_t(~(1u << (d.f0 & 7u)));
                    safeX &= clr;
                    constBase &= clr;
                }
                if (k == OP_SXY_EXT && (d.f1 & 5u) == 1u && d.f0 >= 0x10u && d.f0 <= 0x17u) {
                    const uint8_t clr = uint8_t(~(1u << (d.f0 & 7u)));
                    safeX &= clr;
                    constBase &= clr;
                }
                if (k == OP_MOVE_REG && d.f1 >= 0x10u && d.f1 <= 0x17u) {
                    const uint8_t dstR = uint8_t(d.f1 & 7u);
                    const bool srcIsR = (d.f0 >= 0x10u && d.f0 <= 0x17u);
                    const uint8_t srcR = uint8_t(d.f0 & 7u);
                    if (!srcIsR || (safeX & uint8_t(1u << srcR)) == 0u) {
                        safeX &= uint8_t(~(1u << dstR));
                    }
                    if (!srcIsR || (constBase & uint8_t(1u << srcR)) == 0u
                        || jitStaticBase_[srcR] != jitStaticBase_[dstR]
                        || mSize_[srcR] > mSize_[dstR]) {
                        constBase &= uint8_t(~(1u << dstR));
                    }
                }
                if (k == OP_TCC && (d.f1 & 0x10u) != 0u) {
                    const uint8_t srcR = uint8_t(d.f2 & 7u);
                    const uint8_t dstR = uint8_t((d.f2 >> 3) & 7u);
                    if ((safeX & uint8_t(1u << srcR)) == 0u) safeX &= uint8_t(~(1u << dstR));
                    if ((constBase & uint8_t(1u << srcR)) == 0u
                        || jitStaticBase_[srcR] != jitStaticBase_[dstR]
                        || mSize_[srcR] > mSize_[dstR]) {
                        constBase &= uint8_t(~(1u << dstR));
                    }
                }
            }
            ++ps;
        }
        if (safeX == prevSafe && constBase == prevBase) break;
        ++propPass;
    }
    jitSafeXMask_ = safeX;
    jitConstBaseMask_ = constBase;

    if (jitDonor_ != nullptr && jitDonor_->handlersBound_ && jitDonor_->jitFn_ != nullptr
        && (pc_ >= 512u || jitDonor_->jitBlockHead_[pc_] != 0u)
        && jitDonor_->jitNoScaling_ == noScaling
        && jitDonor_->jitStaticMMask_ == jitStaticMMask_
        && jitDonor_->jitStaticNMask_ == jitStaticNMask_
        && jitDonor_->jitSafeXMask_ == jitSafeXMask_
        && jitDonor_->jitConstBaseMask_ == jitConstBaseMask_
        && std::memcmp(jitDonor_->jitStaticBase_, jitStaticBase_, sizeof(jitStaticBase_)) == 0
        && std::memcmp(jitDonor_->jitStaticM_, jitStaticM_, sizeof(jitStaticM_)) == 0
        && std::memcmp(jitDonor_->jitStaticN_, jitStaticN_, sizeof(jitStaticN_)) == 0
        && std::memcmp(jitDonor_->jitLa_, jitLa_, sizeof(jitLa_)) == 0
        && std::memcmp(jitDonor_->pPtr_, pPtr_, 512 * sizeof(uint32_t)) == 0) {
        std::memcpy(jitBlockHead_, jitDonor_->jitBlockHead_, sizeof(jitBlockHead_));
        std::memcpy(jitSlots_, jitDonor_->jitSlots_, sizeof(jitSlots_));
        jitFn_ = jitDonor_->jitFn_;
        return;
    }
    if (pc_ < 512u && jitBlockHead_[pc_] == 0u) {
        jitBlockHead_[pc_] = 1u;
        std::memset(blockLen, 0, sizeof(blockLen));
        std::memset(blockEnd, 0, sizeof(blockEnd));
        int hs2 = 0;
        while (hs2 < 512) {
            if (jitBlockHead_[hs2] != 0u) {
                uint8_t len = 1u;
                while (len < 64u && (hs2 + int(len)) < 512 && !blockTerm[hs2 + int(len) - 1]
                       && jitBlockHead_[hs2 + int(len)] == 0u) {
                    ++len;
                }
                if ((hs2 + int(len)) < 512 && jitBlockHead_[hs2 + int(len)] == 0u) {
                    jitBlockHead_[hs2 + int(len)] = 1u;
                }
                blockLen[hs2] = len;
                const uint16_t endSlot = uint16_t(hs2 + int(len) - 1);
                uint8_t fill = 0u;
                while (fill < len) {
                    blockEnd[hs2 + int(fill)] = endSlot;
                    ++fill;
                }
            }
            ++hs2;
        }
    }

    if (jitBuf_ == nullptr) {
#if defined(_WIN32)
        jitBuf_ = VirtualAlloc(nullptr, kJitCap, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
#else
        void* m = mmap(nullptr, kJitCap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (m != MAP_FAILED) {
            if (mprotect(m, kJitCap, PROT_READ | PROT_EXEC) == 0) {
                jitBuf_ = m;
                jitIsMapJit_ = false;
            }
            if (jitBuf_ == nullptr) munmap(m, kJitCap);
        }
#if defined(__APPLE__) && defined(MAP_JIT)
        if (jitBuf_ == nullptr) {
            void* mj = mmap(nullptr, kJitCap, PROT_READ | PROT_WRITE | PROT_EXEC,
                            MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
            if (mj != MAP_FAILED) {
                jitBuf_ = mj;
                jitIsMapJit_ = true;
            }
        }
#endif
#endif
    }
    if (jitBuf_ == nullptr) {
        jitFn_ = nullptr;
        return;
    }
#if !defined(_WIN32)
#if defined(__APPLE__)
    if (jitIsMapJit_) pthread_jit_write_protect_np(0);
#endif
    if (!jitIsMapJit_ && mprotect(jitBuf_, kJitCap, PROT_READ | PROT_WRITE) != 0) {
        jitFn_ = nullptr;
        return;
    }
#endif

    enum Reg : uint8_t {
        RAX = 0, RCX = 1, RDX = 2, RBX = 3, RSP = 4, RBP = 5, RSI = 6, RDI = 7,
        R8 = 8, R9 = 9, R10 = 10, R11 = 11, R12 = 12, R13 = 13, R14 = 14, R15 = 15
    };
    enum Cc : uint8_t {
        CC_O = 0x0, CC_B = 0x2, CC_AE = 0x3, CC_E = 0x4, CC_NE = 0x5,
        CC_BE = 0x6, CC_A = 0x7, CC_S = 0x8, CC_NS = 0x9, CC_L = 0xC,
        CC_GE = 0xD, CC_LE = 0xE, CC_G = 0xF
    };

    struct X64 {
        uint8_t* buf;
        size_t pos = 0;
        size_t cap;
        bool overflow = false;

        void u8(uint8_t v) {
            if (pos >= cap) { overflow = true; return; }
            buf[pos++] = v;
        }
        void u16(uint16_t v) { u8(uint8_t(v)); u8(uint8_t(v >> 8)); }
        void u32(uint32_t v) { u16(uint16_t(v)); u16(uint16_t(v >> 16)); }
        void i32(int32_t v) { u32(uint32_t(v)); }
        void u64(uint64_t v) { u32(uint32_t(v)); u32(uint32_t(v >> 32)); }

        void patchRel32(size_t patchPos, size_t targetPos) {
            const int32_t rel = int32_t(int64_t(targetPos) - int64_t(patchPos + 4));
            std::memcpy(buf + patchPos, &rel, 4);
        }
        void patchRel8(size_t patchPos, size_t targetPos) {
            buf[patchPos] = uint8_t(int8_t(int64_t(targetPos) - int64_t(patchPos + 1)));
        }

        static uint8_t rex(bool w, uint8_t r, uint8_t rm, uint8_t x = 0) {
            return uint8_t(0x40u | (w ? 8u : 0u) | (((r >> 3) & 1u) << 2)
                           | (((x >> 3) & 1u) << 1) | ((rm >> 3) & 1u));
        }
        static uint8_t modrm(uint8_t mod, uint8_t r, uint8_t rm) {
            return uint8_t(((mod & 3u) << 6) | ((r & 7u) << 3) | (rm & 7u));
        }

        void emitMem(uint8_t rField, Reg base, int32_t disp) {
            const uint8_t b = uint8_t(base & 7u);
            if (disp == 0 && b != 5u) {
                u8(modrm(0, rField, b));
                if (b == 4u) u8(0x24u);
                return;
            }
            if (disp >= -128 && disp <= 127) {
                u8(modrm(1, rField, b));
                if (b == 4u) u8(0x24u);
                u8(uint8_t(int8_t(disp)));
                return;
            }
            u8(modrm(2, rField, b));
            if (b == 4u) u8(0x24u);
            i32(disp);
        }
        void emitMemIdx(uint8_t rField, Reg base, Reg idx, uint8_t scaleShift, int32_t disp) {
            const uint8_t b = uint8_t(base & 7u);
            const uint8_t sib = uint8_t(((scaleShift & 3u) << 6) | ((idx & 7u) << 3) | b);
            if (disp == 0 && b != 5u) {
                u8(modrm(0, rField, 4u));
                u8(sib);
                return;
            }
            if (disp >= -128 && disp <= 127) {
                u8(modrm(1, rField, 4u));
                u8(sib);
                u8(uint8_t(int8_t(disp)));
                return;
            }
            u8(modrm(2, rField, 4u));
            u8(sib);
            i32(disp);
        }

        void push(Reg r) { if (r >= 8) u8(0x41u); u8(uint8_t(0x50u + (r & 7u))); }
        void pop(Reg r)  { if (r >= 8) u8(0x41u); u8(uint8_t(0x58u + (r & 7u))); }
        void ret()       { u8(0xC3u); }

        void mov64(Reg dst, Reg src) { u8(rex(true, src, dst)); u8(0x89u); u8(modrm(3, src, dst)); }
        void mov32(Reg dst, Reg src) {
            if (dst >= 8 || src >= 8) u8(rex(false, src, dst));
            u8(0x89u); u8(modrm(3, src, dst));
        }
        void movImm32(Reg dst, uint32_t imm) {
            if (dst >= 8) u8(0x41u);
            u8(uint8_t(0xB8u + (dst & 7u)));
            u32(imm);
        }
        void movImm64(Reg dst, uint64_t imm) {
            u8(rex(true, 0, dst));
            u8(uint8_t(0xB8u + (dst & 7u)));
            u64(imm);
        }
        void movsxd(Reg dst, Reg src) { u8(rex(true, dst, src)); u8(0x63u); u8(modrm(3, dst, src)); }
        void movzx8(Reg dst, Reg src) {
            if (dst >= 8 || src >= 4) u8(rex(false, dst, src));
            u8(0x0Fu); u8(0xB6u); u8(modrm(3, dst, src));
        }

        void load64(Reg dst, Reg base, int32_t disp) { u8(rex(true, dst, base)); u8(0x8Bu); emitMem(dst, base, disp); }
        void load32(Reg dst, Reg base, int32_t disp) {
            if (dst >= 8 || base >= 8) u8(rex(false, dst, base));
            u8(0x8Bu); emitMem(dst, base, disp);
        }
        void load16z(Reg dst, Reg base, int32_t disp) {
            if (dst >= 8 || base >= 8) u8(rex(false, dst, base));
            u8(0x0Fu); u8(0xB7u); emitMem(dst, base, disp);
        }
        void load16s(Reg dst, Reg base, int32_t disp) {
            if (dst >= 8 || base >= 8) u8(rex(false, dst, base));
            u8(0x0Fu); u8(0xBFu); emitMem(dst, base, disp);
        }
        void load8z(Reg dst, Reg base, int32_t disp) {
            if (dst >= 8 || base >= 8) u8(rex(false, dst, base));
            u8(0x0Fu); u8(0xB6u); emitMem(dst, base, disp);
        }

        void store64(Reg base, int32_t disp, Reg src) { u8(rex(true, src, base)); u8(0x89u); emitMem(src, base, disp); }
        void store32(Reg base, int32_t disp, Reg src) {
            if (src >= 8 || base >= 8) u8(rex(false, src, base));
            u8(0x89u); emitMem(src, base, disp);
        }
        void store16(Reg base, int32_t disp, Reg src) {
            u8(0x66u);
            if (src >= 8 || base >= 8) u8(rex(false, src, base));
            u8(0x89u); emitMem(src, base, disp);
        }
        void store8(Reg base, int32_t disp, Reg src) {
            if (src >= 4 || base >= 8) u8(rex(false, src, base));
            u8(0x88u); emitMem(src, base, disp);
        }
        void storeImm8(Reg base, int32_t disp, uint8_t imm) {
            if (base >= 8) u8(rex(false, 0, base));
            u8(0xC6u); emitMem(0, base, disp); u8(imm);
        }
        void storeImm16(Reg base, int32_t disp, uint16_t imm) {
            u8(0x66u);
            if (base >= 8) u8(rex(false, 0, base));
            u8(0xC7u); emitMem(0, base, disp); u16(imm);
        }
        void storeImm32(Reg base, int32_t disp, uint32_t imm) {
            if (base >= 8) u8(rex(false, 0, base));
            u8(0xC7u); emitMem(0, base, disp); u32(imm);
        }

        void loadIdx32(Reg dst, Reg base, Reg idx, uint8_t sc, int32_t disp = 0) {
            if (dst >= 8 || base >= 8 || idx >= 8) u8(rex(false, dst, base, idx));
            u8(0x8Bu); emitMemIdx(dst, base, idx, sc, disp);
        }
        void storeIdx32(Reg base, Reg idx, uint8_t sc, Reg src, int32_t disp = 0) {
            if (src >= 8 || base >= 8 || idx >= 8) u8(rex(false, src, base, idx));
            u8(0x89u); emitMemIdx(src, base, idx, sc, disp);
        }
        void loadIdx16z(Reg dst, Reg base, Reg idx, uint8_t sc, int32_t disp) {
            if (dst >= 8 || base >= 8 || idx >= 8) u8(rex(false, dst, base, idx));
            u8(0x0Fu); u8(0xB7u); emitMemIdx(dst, base, idx, sc, disp);
        }
        void storeIdx16(Reg base, Reg idx, uint8_t sc, Reg src, int32_t disp) {
            u8(0x66u);
            if (src >= 8 || base >= 8 || idx >= 8) u8(rex(false, src, base, idx));
            u8(0x89u); emitMemIdx(src, base, idx, sc, disp);
        }

        void add64(Reg d, Reg s)  { u8(rex(true, s, d)); u8(0x01u); u8(modrm(3, s, d)); }
        void sub64(Reg d, Reg s)  { u8(rex(true, s, d)); u8(0x29u); u8(modrm(3, s, d)); }
        void or64(Reg d, Reg s)   { u8(rex(true, s, d)); u8(0x09u); u8(modrm(3, s, d)); }
        void xor64(Reg d, Reg s)  { u8(rex(true, s, d)); u8(0x31u); u8(modrm(3, s, d)); }
        void imul64(Reg d, Reg s) { u8(rex(true, d, s)); u8(0x0Fu); u8(0xAFu); u8(modrm(3, d, s)); }
        void neg64(Reg d)         { u8(rex(true, 0, d)); u8(0xF7u); u8(modrm(3, 3, d)); }
        void cmp64(Reg a, Reg b)  { u8(rex(true, b, a)); u8(0x39u); u8(modrm(3, b, a)); }
        void test64(Reg a, Reg b) { u8(rex(true, b, a)); u8(0x85u); u8(modrm(3, b, a)); }
        void shl64(Reg d, uint8_t n) { u8(rex(true, 0, d)); u8(0xC1u); u8(modrm(3, 4, d)); u8(n); }
        void shr64(Reg d, uint8_t n) { u8(rex(true, 0, d)); u8(0xC1u); u8(modrm(3, 5, d)); u8(n); }
        void sar64(Reg d, uint8_t n) { u8(rex(true, 0, d)); u8(0xC1u); u8(modrm(3, 7, d)); u8(n); }
        void add64Imm32(Reg d, int32_t imm) { u8(rex(true, 0, d)); u8(0x81u); u8(modrm(3, 0, d)); i32(imm); }
        void sub64Imm8(Reg d, int8_t imm)   { u8(rex(true, 0, d)); u8(0x83u); u8(modrm(3, 5, d)); u8(uint8_t(imm)); }
        void add64Imm8(Reg d, int8_t imm)   { u8(rex(true, 0, d)); u8(0x83u); u8(modrm(3, 0, d)); u8(uint8_t(imm)); }
        void and64Imm32(Reg d, int32_t imm) { u8(rex(true, 0, d)); u8(0x81u); u8(modrm(3, 4, d)); i32(imm); }
        void btr64Imm8(Reg d, uint8_t bit)  { u8(rex(true, 0, d)); u8(0x0Fu); u8(0xBAu); u8(modrm(3, 6, d)); u8(bit); }

        void add32(Reg d, Reg s)  { if (d >= 8 || s >= 8) u8(rex(false, s, d)); u8(0x01u); u8(modrm(3, s, d)); }
        void sub32(Reg d, Reg s)  { if (d >= 8 || s >= 8) u8(rex(false, s, d)); u8(0x29u); u8(modrm(3, s, d)); }
        void and32(Reg d, Reg s)  { if (d >= 8 || s >= 8) u8(rex(false, s, d)); u8(0x21u); u8(modrm(3, s, d)); }
        void or32(Reg d, Reg s)   { if (d >= 8 || s >= 8) u8(rex(false, s, d)); u8(0x09u); u8(modrm(3, s, d)); }
        void xor32(Reg d, Reg s)  { if (d >= 8 || s >= 8) u8(rex(false, s, d)); u8(0x31u); u8(modrm(3, s, d)); }
        void cmp32(Reg a, Reg b)  { if (a >= 8 || b >= 8) u8(rex(false, b, a)); u8(0x39u); u8(modrm(3, b, a)); }
        void test32(Reg a, Reg b) { if (a >= 8 || b >= 8) u8(rex(false, b, a)); u8(0x85u); u8(modrm(3, b, a)); }
        void inc32(Reg d)         { if (d >= 8) u8(rex(false, 0, d)); u8(0xFFu); u8(modrm(3, 0, d)); }
        void dec32(Reg d)         { if (d >= 8) u8(rex(false, 0, d)); u8(0xFFu); u8(modrm(3, 1, d)); }
        void neg32(Reg d)         { if (d >= 8) u8(rex(false, 0, d)); u8(0xF7u); u8(modrm(3, 3, d)); }
        void shl32(Reg d, uint8_t n) { if (d >= 8) u8(rex(false, 0, d)); u8(0xC1u); u8(modrm(3, 4, d)); u8(n); }
        void shr32(Reg d, uint8_t n) { if (d >= 8) u8(rex(false, 0, d)); u8(0xC1u); u8(modrm(3, 5, d)); u8(n); }
        void sar32(Reg d, uint8_t n) { if (d >= 8) u8(rex(false, 0, d)); u8(0xC1u); u8(modrm(3, 7, d)); u8(n); }
        void add32Imm(Reg d, uint32_t imm) { if (d >= 8) u8(rex(false, 0, d)); u8(0x81u); u8(modrm(3, 0, d)); u32(imm); }
        void sub32Imm(Reg d, uint32_t imm) { if (d >= 8) u8(rex(false, 0, d)); u8(0x81u); u8(modrm(3, 5, d)); u32(imm); }
        void and32Imm(Reg d, uint32_t imm) { if (d >= 8) u8(rex(false, 0, d)); u8(0x81u); u8(modrm(3, 4, d)); u32(imm); }
        void or32Imm(Reg d, uint32_t imm)  { if (d >= 8) u8(rex(false, 0, d)); u8(0x81u); u8(modrm(3, 1, d)); u32(imm); }
        void xor32Imm(Reg d, uint32_t imm) { if (d >= 8) u8(rex(false, 0, d)); u8(0x81u); u8(modrm(3, 6, d)); u32(imm); }
        void sub32Mem(Reg dst, Reg base, int32_t disp) {
            if (dst >= 8 || base >= 8) u8(rex(false, dst, base));
            u8(0x2Bu); emitMem(dst, base, disp);
        }
        void cmp32Imm(Reg d, uint32_t imm) { if (d >= 8) u8(rex(false, 0, d)); u8(0x81u); u8(modrm(3, 7, d)); u32(imm); }
        void test32Imm(Reg d, uint32_t imm){ if (d >= 8) u8(rex(false, 0, d)); u8(0xF7u); u8(modrm(3, 0, d)); u32(imm); }

        void cmp8MemImm(Reg base, int32_t disp, uint8_t imm) {
            if (base >= 8) u8(rex(false, 0, base));
            u8(0x80u); emitMem(7, base, disp); u8(imm);
        }
        void cmp8IdxImm(Reg base, Reg idx, int32_t disp, uint8_t imm) {
            if (base >= 8 || idx >= 8) u8(rex(false, 0, base, idx));
            u8(0x80u); emitMemIdx(7, base, idx, 0, disp); u8(imm);
        }
        void cmp16MemImm(Reg base, int32_t disp, uint16_t imm) {
            u8(0x66u);
            if (base >= 8) u8(rex(false, 0, base));
            u8(0x81u); emitMem(7, base, disp); u16(imm);
        }
        void dec16Mem(Reg base, int32_t disp) {
            u8(0x66u);
            if (base >= 8) u8(rex(false, 0, base));
            u8(0xFFu); emitMem(1, base, disp);
        }
        void and8MemImm(Reg base, int32_t disp, uint8_t imm) {
            if (base >= 8) u8(rex(false, 0, base));
            u8(0x80u); emitMem(4, base, disp); u8(imm);
        }
        void or8MemImm(Reg base, int32_t disp, uint8_t imm) {
            if (base >= 8) u8(rex(false, 0, base));
            u8(0x80u); emitMem(1, base, disp); u8(imm);
        }
        void cdq() { u8(0x99u); }
        void idivMem32(Reg base, int32_t disp) {
            if (base >= 8) u8(rex(false, 0, base));
            u8(0xF7u); emitMem(7, base, disp);
        }

        void cmov64(Cc cc, Reg dst, Reg src) {
            u8(rex(true, dst, src));
            u8(0x0Fu); u8(uint8_t(0x40u + cc)); u8(modrm(3, dst, src));
        }
        void cmov32(Cc cc, Reg dst, Reg src) {
            if (dst >= 8 || src >= 8) u8(rex(false, dst, src));
            u8(0x0Fu); u8(uint8_t(0x40u + cc)); u8(modrm(3, dst, src));
        }
        void setcc(Cc cc, Reg dst8) {
            if (dst8 >= 4) u8(rex(false, 0, dst8));
            u8(0x0Fu); u8(uint8_t(0x90u + cc)); u8(modrm(3, 0, dst8));
        }
        void callReg(Reg r) { if (r >= 8) u8(rex(false, 0, r)); u8(0xFFu); u8(modrm(3, 2, r)); }
        void jmpMemIdx64(Reg base, Reg idx, int32_t disp) {
            if (base >= 8 || idx >= 8) u8(rex(false, 0, base, idx));
            u8(0xFFu); emitMemIdx(4, base, idx, 3, disp);
        }
        size_t jcc32(Cc cc) { u8(0x0Fu); u8(uint8_t(0x80u + cc)); const size_t p = pos; i32(0); return p; }
        size_t jmp32()      { u8(0xE9u); const size_t p = pos; i32(0); return p; }
        size_t jcc8(Cc cc)  { u8(uint8_t(0x70u + cc)); const size_t p = pos; u8(0); return p; }
        size_t jmp8()       { u8(0xEBu); const size_t p = pos; u8(0); return p; }
    };

    const auto offOf = [this](const void* member) -> int32_t {
        return int32_t(reinterpret_cast<const uint8_t*>(member) - reinterpret_cast<const uint8_t*>(this));
    };
    const int32_t offA = offOf(&a_);
    const int32_t offB = offOf(&b_);
    const int32_t offXy = offOf(xy_);
    const int32_t offR = offOf(r_);
    const int32_t offN = offOf(n_);
    const int32_t offMMask = offOf(mMask_);
    const int32_t offMSize = offOf(mSize_);
    const int32_t offPc = offOf(&pc_);
    const int32_t offSr = offOf(&sr_);
    const int32_t offOmr = offOf(&omr_);
    const int32_t offLa = offOf(&la_);
    const int32_t offLc = offOf(&lc_);
    const int32_t offSp = offOf(&sp_);
    const int32_t offSsh = offOf(ssh_);
    const int32_t offSsl = offOf(ssl_);
    const int32_t offXPtr = offOf(&xPtr_);
    constexpr int32_t kYDisp = int32_t(kMemSize * sizeof(uint32_t));
    const int32_t offSsiRxData = offOf(&ssiRxData_);
    const int32_t offSsiTxData = offOf(&ssiTxData_);
    const int32_t offSsiRxFull = offOf(&ssiRxFull_);
    const int32_t offSsiTxEmpty = offOf(&ssiTxEmpty_);
    const int32_t offSsiTxWritten = offOf(&ssiTxWritten_);
    const int32_t offHandlersBound = offOf(&handlersBound_);
    const int32_t offRepActive = offOf(&repActive_);
    const int32_t offJitSlots = offOf(jitSlots_);
    const int32_t offJitBlockHead = offOf(jitBlockHead_);

    X64 x{ static_cast<uint8_t*>(jitBuf_), 0, kJitCap, false };

    struct SlotFixup { size_t patchPos; uint16_t targetSlot; };
    struct PosFixup  { size_t patchPos; };
    struct PeriphRdStub { size_t jaePatch; size_t resumePos; Reg addrReg; Reg dstReg; };
    struct PeriphWrStub { size_t jaePatch; size_t resumePos; Reg addrReg; Reg valReg; uint16_t nextPc; bool checkSsi; uint8_t tailUnused; };
    struct StepExitStub { size_t jlPatch; uint16_t slotPc; uint8_t blkLen; };

    std::vector<SlotFixup> slotFixups;
    std::vector<PosFixup> exitFlushFixups;
    std::vector<PosFixup> coldSsiFixups;
    std::vector<PosFixup> sharedColdFixups;
    std::vector<PosFixup> dispatchPcFixups;
    std::vector<PeriphRdStub> periphRdStubs;
    std::vector<PeriphWrStub> periphWrStubs;
    std::vector<StepExitStub> stepExitStubs;
    slotFixups.reserve(256);
    stepExitStubs.reserve(256);

    // Prologue: save Win64 + SysV callee-saved regs and align stack to 16 bytes
    // [RSP + 32] = stepsRemaining; [RSP + 36] = startRemaining; [RSP + 40] = JitBatchArgs*
    // [RSP + 48] = R11 spill; [RSP + 56] = deferred aluRes or R10 spill; [RSP + 64] = eaX / coldAddr scratch
    // [RSP + 72] = SysV RSI spill; [RSP + 80] = fusedTcc flag; [RSP + 88] = Y1 (64-bit sext)
    // R15 = X0, RSI = X1, R11 = Y0 (64-bit sext); R10d = R3, EBP = R6
    const Reg xyRegs3[3] = { R15, RSI, R11 };
    auto emitFlushState = [&]() {
        x.store64(RBX, offA, R12);
        x.store64(RBX, offB, R13);
        x.store16(RBX, offSr, R14);
        x.store16(RBX, offR + 3 * 2, R10);
        x.store16(RBX, offR + 6 * 2, RBP);
        int xi = 0;
        while (xi < 3) {
            x.mov32(RAX, xyRegs3[xi]);
            x.and32Imm(RAX, 0x00FFFFFFu);
            x.store32(RBX, offXy + xi * 4, RAX);
            ++xi;
        }
        x.load32(RAX, RSP, 88);
        x.and32Imm(RAX, 0x00FFFFFFu);
        x.store32(RBX, offXy + 12, RAX);
    };

    auto emitLoadState = [&]() {
        x.load64(RDI, RBX, offXPtr);
        x.load64(R12, RBX, offA);
        x.load64(R13, RBX, offB);
        x.load16z(R14, RBX, offSr);
        x.load16z(R10, RBX, offR + 3 * 2);
        x.load16z(RBP, RBX, offR + 6 * 2);
        int xi = 0;
        while (xi < 3) {
            const Reg xr = xyRegs3[xi];
            x.load32(xr, RBX, offXy + xi * 4);
            x.shl32(xr, 8);
            x.sar32(xr, 8);
            x.movsxd(xr, xr);
            ++xi;
        }
        x.load32(RAX, RBX, offXy + 12);
        x.shl32(RAX, 8);
        x.sar32(RAX, 8);
        x.movsxd(RAX, RAX);
        x.store64(RSP, 88, RAX);
    };

    auto emitReadXySext64 = [&](uint8_t xyIdx, Reg dst64) {
        const uint8_t idx = uint8_t(xyIdx & 3u);
        if (idx < 3u) {
            const Reg src = xyRegs3[idx];
            if (dst64 != src) x.mov64(dst64, src);
            return;
        }
        x.load64(dst64, RSP, 88);
    };

    x.push(RBX); x.push(RBP); x.push(RDI); x.push(RSI);
    x.push(R12); x.push(R13); x.push(R14); x.push(R15);
    x.sub64Imm8(RSP, 104);
#if defined(_WIN32)
    x.mov64(RBX, RCX);
    x.store64(RSP, 40, RDX);
    x.load32(RAX, RDX, 32);
#else
    x.mov64(RBX, RDI);
    x.store64(RSP, 40, RSI);
    x.load32(RAX, RSI, 32);
#endif
    x.store32(RSP, 32, RAX);
    x.store32(RSP, 36, RAX);
    emitLoadState();

    const size_t posDispatchPc = x.pos;
    x.load16z(RAX, RBX, offPc);
    x.cmp32Imm(RAX, 512u);
    exitFlushFixups.push_back({ x.jcc32(CC_AE) });
    x.cmp8IdxImm(RBX, RAX, offJitBlockHead, 0u);
    exitFlushFixups.push_back({ x.jcc32(CC_E) });
    x.jmpMemIdx64(RBX, RAX, offJitSlots);

    const size_t posExitFlush = x.pos;
    emitFlushState();
    x.load64(RCX, RSP, 40);
    x.load32(RAX, RSP, 36);
    x.load32(R8, RSP, 32);
    x.sub32(RAX, R8);
    x.load32(RDX, RCX, 28);
    x.add32(RDX, RAX);
    x.store32(RCX, 28, RDX);
    x.store32(RCX, 32, R8);
    x.storeImm32(RCX, 36, 0u);
    x.xor32(RAX, RAX);
    x.add64Imm8(RSP, 104);
    x.pop(R15); x.pop(R14); x.pop(R13); x.pop(R12);
    x.pop(RSI); x.pop(RDI); x.pop(RBP); x.pop(RBX);
    x.ret();

    const size_t posColdSsiExit = x.pos;
    x.storeImm8(RBX, offSsiTxWritten, 0);
    x.load32(RAX, RBX, offSsiTxData);
    x.load64(RCX, RSP, 40);
    x.load32(RDX, RCX, 24);
    x.load64(R8, RCX, 8);
    x.storeIdx32(R8, RDX, 2, RAX);
    x.inc32(RDX);
    x.store32(RCX, 24, RDX);
    x.load32(RAX, RSP, 36);
    x.sub32Mem(RAX, RSP, 32);
    x.load32(R9, RCX, 28);
    x.add32(R9, RAX);
    x.store32(RCX, 28, R9);
    x.storeImm32(RCX, 32, 0u);
    x.storeImm32(RCX, 36, 1u);
    emitFlushState();
    x.movImm32(RAX, 1u);
    x.add64Imm8(RSP, 104);
    x.pop(R15); x.pop(R14); x.pop(R13); x.pop(R12);
    x.pop(RSI); x.pop(RDI); x.pop(RBP); x.pop(RBX);
    x.ret();

    const size_t posSharedCold = x.pos;
    x.store32(RSP, 64, RAX);
    emitFlushState();
#if defined(_WIN32)
    x.mov64(RCX, RBX);
    x.load32(RDX, RSP, 64);
#else
    x.mov64(RDI, RBX);
    x.load32(RSI, RSP, 64);
#endif
    x.movImm64(RAX, reinterpret_cast<uint64_t>(&Dsp56002::jitExecCold));
    x.callReg(RAX);
    x.u8(0x29u); x.emitMem(RAX, RSP, 32);
    emitLoadState();
    x.cmp8MemImm(RBX, offSsiTxWritten, 0u);
    coldSsiFixups.push_back({ x.jcc32(CC_NE) });
    if (noScaling) {
        x.test32Imm(R14, SR_S0 | SR_S1);
        exitFlushFixups.push_back({ x.jcc32(CC_NE) });
    }
    x.cmp8MemImm(RBX, offHandlersBound, 0u);
    exitFlushFixups.push_back({ x.jcc32(CC_E) });
    x.cmp8MemImm(RBX, offRepActive, 0u);
    exitFlushFixups.push_back({ x.jcc32(CC_NE) });
    dispatchPcFixups.push_back({ x.jmp32() });

    // Emit accumulator 24-bit limit into dstReg (clobbers RAX, RCX, RDX; updates SR_L in R14)
    auto emitLimAcc = [&](Reg accReg, Reg dstReg) {
        x.mov64(RAX, accReg);
        if (!noScaling) {
            x.test32Imm(R14, SR_S0 | SR_S1);
            const size_t jNoScale = x.jcc8(CC_E);
            x.test32Imm(R14, SR_S1);
            const size_t jS0 = x.jcc8(CC_E);
            x.add64(RAX, RAX);
            const size_t jDoneScale = x.jmp8();
            x.patchRel8(jS0, x.pos);
            x.sar64(RAX, 1);
            x.patchRel8(jNoScale, x.pos);
            x.patchRel8(jDoneScale, x.pos);
        }

        x.mov64(RDX, RAX);
        x.shr64(RDX, 63);
        x.add32Imm(RDX, 0x007FFFFFu);
        x.mov64(RCX, RAX);
        x.sar64(RCX, 47);
        x.add64Imm8(RCX, 1);
        x.shr64(RAX, 24);
        x.and32Imm(RAX, 0x00FFFFFFu);
        x.cmp32Imm(RCX, 1u);
        x.cmov32(CC_A, RAX, RDX);
        x.mov32(RDX, R14);
        x.or32Imm(RDX, SR_L);
        x.cmp32Imm(RCX, 1u);
        x.cmov32(CC_A, R14, RDX);
        if (dstReg != RAX) x.mov32(dstReg, RAX);
    };

    // Emit CCR basic/full from res in R8, optional carry in CL, ovf in DL (clobbers RAX, RCX, RDX)
    auto emitCcr = [&](bool fullWithCarryInCl, bool hasOvfInDl, bool needUe) {
        const uint32_t clrMask = needUe
            ? (fullWithCarryInCl ? 0xFFC0u : 0xFFC1u)
            : (fullWithCarryInCl ? 0xFFF0u : 0xFFF1u);
        x.and32Imm(R14, clrMask);
        if (fullWithCarryInCl) {
            x.movzx8(RCX, RCX);
            x.or32(R14, RCX);
        }
        if (hasOvfInDl) {
            x.mov32(RAX, R14);
            x.or32Imm(RAX, SR_V | SR_L);
            x.movzx8(RDX, RDX);
            x.test32(RDX, RDX);
            x.cmov32(CC_NE, R14, RAX);
        }
        x.mov32(RAX, R14);
        x.or32Imm(RAX, SR_Z);
        x.test64(R8, R8);
        x.cmov32(CC_E, R14, RAX);
        x.mov32(RAX, R14);
        x.or32Imm(RAX, SR_N);
        x.test64(R8, R8);
        x.cmov32(CC_S, R14, RAX);
        if (!needUe) return;

        x.mov64(RAX, R8);
        if (!noScaling) {
            x.test32Imm(R14, SR_S0 | SR_S1);
            const size_t jNoScale = x.jcc8(CC_E);
            x.test32Imm(R14, SR_S1);
            const size_t jS0 = x.jcc8(CC_E);
            x.add64(RAX, RAX);
            const size_t jDoneScale = x.jmp8();
            x.patchRel8(jS0, x.pos);
            x.sar64(RAX, 1);
            x.patchRel8(jNoScale, x.pos);
            x.patchRel8(jDoneScale, x.pos);
        }

        x.mov32(RDX, R14);
        x.or32Imm(RDX, SR_E);
        x.mov64(RCX, RAX);
        x.sar64(RCX, 47);
        x.add64Imm8(RCX, 1);
        x.cmp32Imm(RCX, 1u);
        x.cmov32(CC_A, R14, RDX);

        x.mov32(RDX, R14);
        x.or32Imm(RDX, SR_U);
        x.shr64(RAX, 46);
        x.mov32(RCX, RAX);
        x.shr32(RCX, 1);
        x.xor32(RAX, RCX);
        x.test32Imm(RAX, 1u);
        x.cmov32(CC_E, R14, RDX);
    };

    // Emit ALU; writes destination accumulator immediately unless deferWrite is true (stored at [RSP + 56])
    auto emitAlu = [&](const DecodedOp& d, bool& dstIsBOut, bool deferWrite, int fusedX64Cc = -1) -> bool {
        const uint8_t b = d.alu;
        dstIsBOut = (b & 0x08u) != 0u;
        if (b == 0u) return false;
        const bool doCcr = (d.needCcr != 0u);
        const bool needUe = (d.needCcr & 2u) != 0u;

        auto emitCommitAcc = [&](bool dstB) -> bool {
            if (!deferWrite) {
                x.mov64(dstB ? R13 : R12, R8);
                return false;
            }
            x.store64(RSP, 56, R8);
            return true;
        };

        if (b & 0x80u) {
            const uint8_t m = d.f4;
            dstIsBOut = (m & 0x20u) != 0u;
            const uint8_t s1Idx = uint8_t(m & 3u);
            const uint8_t s2Idx = uint8_t((m >> 2) & 3u);
            emitReadXySext64(s1Idx, RAX);
            if (s2Idx < 3u) x.imul64(RAX, xyRegs3[s2Idx]);
            if (s2Idx == 3u) {
                x.load64(RCX, RSP, 88);
                x.imul64(RAX, RCX);
            }
            x.add64(RAX, RAX);
            if (m & 0x10u) x.neg64(RAX);
            if (m & 0x40u) x.add64(RAX, dstIsBOut ? R13 : R12);
            if (m & 0x80u) {
                if (noScaling) {
                    x.add64Imm32(RAX, 0x00800000);
                    x.test32Imm(RAX, 0x00FFFFFFu);
                    const size_t jNoTie = x.jcc8(CC_NE);
                    x.btr64Imm8(RAX, 24);
                    x.patchRel8(jNoTie, x.pos);
                    x.and64Imm32(RAX, -0x01000000);
                }
                if (!noScaling) {
                    x.test32Imm(R14, SR_S0 | SR_S1);
                    const size_t jScale = x.jcc8(CC_NE);
                    x.add64Imm32(RAX, 0x00800000);
                    x.test32Imm(RAX, 0x00FFFFFFu);
                    const size_t jNoTie = x.jcc8(CC_NE);
                    x.btr64Imm8(RAX, 24);
                    x.patchRel8(jNoTie, x.pos);
                    x.and64Imm32(RAX, -0x01000000);
                    const size_t jRndDone = x.jmp8();
                    x.patchRel8(jScale, x.pos);
                    x.test32Imm(R14, SR_S1);
                    const size_t jS0 = x.jcc8(CC_E);
                    x.add64Imm32(RAX, 0x00400000);
                    x.test32Imm(RAX, 0x007FFFFFu);
                    const size_t jNt1 = x.jcc8(CC_NE);
                    x.btr64Imm8(RAX, 23);
                    x.patchRel8(jNt1, x.pos);
                    x.and64Imm32(RAX, -0x00800000);
                    const size_t jDone1 = x.jmp8();
                    x.patchRel8(jS0, x.pos);
                    x.add64Imm32(RAX, 0x01000000);
                    x.test32Imm(RAX, 0x01FFFFFFu);
                    const size_t jNt0 = x.jcc8(CC_NE);
                    x.btr64Imm8(RAX, 25);
                    x.patchRel8(jNt0, x.pos);
                    x.and64Imm32(RAX, -0x02000000);
                    x.patchRel8(jDone1, x.pos);
                    x.patchRel8(jRndDone, x.pos);
                }
            }
            x.mov64(R8, RAX);
            x.shl64(R8, 8);
            x.sar64(R8, 8);
            if (fusedX64Cc <= -2) {
                x.mov32(RDX, R14);
                x.or32Imm(RDX, SR_L);
                x.cmp64(R8, RAX);
                x.cmov32(CC_NE, R14, RDX);
                x.mov64(RCX, R8);
                x.sar64(RCX, 47);
                x.add64Imm8(RCX, 1);
                x.cmp32Imm(RCX, 1u);
                x.setcc((fusedX64Cc == -2) ? CC_BE : CC_A, RCX);
                x.store8(RSP, 80, RCX);
                return emitCommitAcc(dstIsBOut);
            }
            if (!doCcr) {
                x.mov32(RDX, R14);
                x.or32Imm(RDX, SR_L);
                x.cmp64(R8, RAX);
                x.cmov32(CC_NE, R14, RDX);
                return emitCommitAcc(dstIsBOut);
            }
            x.cmp64(R8, RAX);
            x.setcc(CC_NE, RDX);
            emitCcr(false, true, needUe);
            return emitCommitAcc(dstIsBOut);
        }

        const Reg dstAcc = dstIsBOut ? R13 : R12;
        const Reg srcAcc = dstIsBOut ? R12 : R13;
        auto emitAddSub56 = [&](bool isSub, bool writeDst) -> bool {
            x.shl64(RAX, 8);
            x.shl64(RCX, 8);
            if (fusedX64Cc >= 0) {
                x.mov32(RDX, R14);
                x.or32Imm(RDX, SR_L);
                if (isSub) x.sub64(RAX, RCX);
                if (!isSub) x.add64(RAX, RCX);
                x.cmov32(CC_O, R14, RDX);
                x.setcc(Cc(fusedX64Cc), RCX);
                x.store8(RSP, 80, RCX);
                if (!writeDst) return false;
                x.sar64(RAX, 8);
                x.mov64(R8, RAX);
                return emitCommitAcc(dstIsBOut);
            }
            if (!doCcr) {
                x.mov32(RDX, R14);
                x.or32Imm(RDX, SR_L);
                if (isSub) x.sub64(RAX, RCX);
                if (!isSub) x.add64(RAX, RCX);
                x.cmov32(CC_O, R14, RDX);
                if (!writeDst) return false;
                x.sar64(RAX, 8);
                x.mov64(R8, RAX);
                return emitCommitAcc(dstIsBOut);
            }
            if (isSub) x.sub64(RAX, RCX);
            if (!isSub) x.add64(RAX, RCX);
            if (!needUe) {
                x.setcc(CC_B, RCX);
                x.setcc(CC_O, RDX);
                if (writeDst) x.mov64(R8, RAX);
                x.setcc(CC_E, RAX);
                x.setcc(CC_S, R9);
                x.movzx8(RCX, RCX);
                x.movzx8(RDX, RDX);
                x.movzx8(RAX, RAX);
                x.movzx8(R9, R9);
                x.shl32(RAX, 2);
                x.shl32(R9, 3);
                x.or32(RCX, RAX);
                x.or32(RCX, R9);
                x.mov32(RAX, RDX);
                x.shl32(RDX, 6);
                x.add32(RAX, RAX);
                x.or32(RCX, RDX);
                x.or32(RCX, RAX);
                x.and32Imm(R14, 0xFFF0u);
                x.or32(R14, RCX);
                if (!writeDst) return false;
                x.sar64(R8, 8);
                return emitCommitAcc(dstIsBOut);
            }
            x.setcc(CC_B, RCX);
            x.setcc(CC_O, RDX);
            x.sar64(RAX, 8);
            x.mov64(R8, RAX);
            emitCcr(true, true, true);
            if (!writeDst) return false;
            return emitCommitAcc(dstIsBOut);
        };

        if (b & 0x40u) {
            const uint8_t j = uint8_t((b >> 4) & 3u);
            const uint8_t xyIdx = uint8_t(((j & 1u) << 1) | (j >> 1));
            const uint8_t op3 = uint8_t(b & 7u);
            emitReadXySext64(xyIdx, RCX);
            x.shl64(RCX, 24);
            if (op3 == 1u) {
                x.mov64(R8, RCX);
                return emitCommitAcc(dstIsBOut);
            }
            x.mov64(RAX, dstAcc);
            return emitAddSub56(op3 != 0u, op3 != 5u);
        }

        const uint8_t op6 = uint8_t(b & 0x37u);
        if (op6 == 0x01u) {
            x.mov64(R8, srcAcc);
            return emitCommitAcc(dstIsBOut);
        }
        if (op6 == 0x03u) {
            if (doCcr) {
                x.mov64(R8, dstAcc);
                emitCcr(false, false, needUe);
            }
            return false;
        }
        if (op6 == 0x13u) {
            x.xor32(R8, R8);
            if (doCcr) {
                x.and32Imm(R14, uint32_t(~(SR_V | SR_N | SR_E)) & 0xFFFFu);
                x.or32Imm(R14, SR_Z | SR_U);
            }
            return emitCommitAcc(dstIsBOut);
        }
        if (op6 == 0x05u || op6 == 0x10u || op6 == 0x14u) {
            x.mov64(RAX, dstAcc);
            x.mov64(RCX, srcAcc);
            return emitAddSub56(op6 != 0x10u, op6 != 0x05u);
        }
        if (op6 == 0x20u || op6 == 0x30u) {
            if (op6 == 0x20u) x.mov64(RCX, RSI);
            if (op6 == 0x30u) x.load64(RCX, RSP, 88);
            x.shl64(RCX, 24);
            x.mov32(RDX, (op6 == 0x20u) ? R15 : R11);
            x.and32Imm(RDX, 0x00FFFFFFu);
            x.or64(RCX, RDX);
            x.mov64(RAX, dstAcc);
            return emitAddSub56(false, true);
        }
        if (op6 == 0x22u) {
            x.mov64(R8, dstAcc);
            x.sar64(R8, 1);
            if (doCcr) {
                x.setcc(CC_B, RCX);
                emitCcr(true, false, needUe);
            }
            return emitCommitAcc(dstIsBOut);
        }
        if (op6 == 0x32u) {
            x.mov64(RAX, dstAcc);
            x.mov64(RCX, dstAcc);
            return emitAddSub56(false, true);
        }
        // op6 == 0x36 (NEG D: 0 - dstAcc)
        x.xor32(RAX, RAX);
        x.mov64(RCX, dstAcc);
        return emitAddSub56(true, true);
    };

    // Emit AGU for eaFast (modes 0..5, 7) -> address in dstAddr; clobbers ONLY RAX, RCX, RDX (R3 in R10d, R6 in EBP)
    auto emitEa = [&](uint8_t mmrrr, Reg dstAddr) {
        const uint8_t mode = uint8_t((mmrrr >> 3) & 7u);
        const uint8_t r = uint8_t(mmrrr & 7u);
        const bool inReg = (r == 3u || r == 6u);
        const Reg rReg = (r == 3u) ? R10 : RBP;
        if (mode == 4u) {
            if (inReg) {
                if (dstAddr != rReg) x.mov32(dstAddr, rReg);
                return;
            }
            x.load16z(dstAddr, RBX, offR + int32_t(r) * 2);
            return;
        }
        const bool hasStaticN = (jitStaticNMask_ & uint8_t(1u << r)) != 0u;
        const int32_t staticN = int32_t(int16_t(jitStaticN_[r]));
        const bool hasConstBase = (jitConstBaseMask_ & uint8_t(1u << r)) != 0u;
        const uint32_t constBase = uint32_t(jitStaticBase_[r]);
        if ((jitStaticMMask_ & uint8_t(1u << r)) != 0u) {
            const uint16_t mv = jitStaticM_[r];
            if (mv == 0u || mv > 0x7FFFu) {
                if (inReg) x.mov32(RAX, rReg);
                if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
                if (mode != 5u && mode != 7u) x.mov32(dstAddr, RAX);
                if (mode == 3u) x.inc32(RAX);
                if (mode == 2u || mode == 7u) x.dec32(RAX);
                if ((mode == 0u || mode == 1u || mode == 5u) && hasStaticN) {
                    const int32_t dlt = (mode == 0u) ? -staticN : staticN;
                    if (dlt != 0) x.add32Imm(RAX, uint32_t(dlt));
                }
                if ((mode == 0u || mode == 1u || mode == 5u) && !hasStaticN) {
                    x.load16s(RDX, RBX, offN + int32_t(r) * 2);
                    if (mode == 0u) x.sub32(RAX, RDX);
                    if (mode != 0u) x.add32(RAX, RDX);
                }
                x.and32Imm(RAX, 0xFFFFu);
                if (mode != 5u && inReg) x.mov32(rReg, RAX);
                if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RAX);
                if (mode == 5u || mode == 7u) x.mov32(dstAddr, RAX);
                return;
            }
            if ((mv & uint16_t(mv + 1u)) == 0u) {
                const uint32_t lowMask = uint32_t(mv);
                const uint32_t hiMask = (~lowMask) & 0xFFFFu;
                if (inReg) x.mov32(RAX, rReg);
                if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
                if (mode != 5u && mode != 7u) x.mov32(dstAddr, RAX);
                if (!hasConstBase) {
                    x.mov32(RCX, RAX);
                    x.and32Imm(RCX, hiMask);
                }
                if (mode == 3u) x.inc32(RAX);
                if (mode == 2u || mode == 7u) x.dec32(RAX);
                if ((mode == 0u || mode == 1u || mode == 5u) && hasStaticN) {
                    const int32_t dlt = (mode == 0u) ? -staticN : staticN;
                    if (dlt != 0) x.add32Imm(RAX, uint32_t(dlt));
                }
                if ((mode == 0u || mode == 1u || mode == 5u) && !hasStaticN) {
                    x.load16s(RDX, RBX, offN + int32_t(r) * 2);
                    if (mode == 0u) x.sub32(RAX, RDX);
                    if (mode != 0u) x.add32(RAX, RDX);
                }
                x.and32Imm(RAX, lowMask);
                if (hasConstBase) {
                    if (constBase != 0u) x.or32Imm(RAX, constBase);
                    if (mode != 5u && inReg) x.mov32(rReg, RAX);
                    if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RAX);
                    if (mode == 5u || mode == 7u) x.mov32(dstAddr, RAX);
                    return;
                }
                x.or32(RCX, RAX);
                if (mode != 5u && inReg) x.mov32(rReg, RCX);
                if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RCX);
                if (mode == 5u || mode == 7u) x.mov32(dstAddr, RCX);
                return;
            }
            const uint32_t immMask = uint32_t(mMask_[r]);
            const uint32_t lowMask = (~immMask) & 0xFFFFu;
            const uint32_t immSize = uint32_t(mSize_[r]);
            const bool hasConstDelta = (mode == 3u || mode == 2u || mode == 7u || hasStaticN);
            int32_t constDelta = 0;
            if (mode == 3u) constDelta = 1;
            if (mode == 2u || mode == 7u) constDelta = -1;
            if ((mode == 0u || mode == 1u || mode == 5u) && hasStaticN) {
                constDelta = (mode == 0u) ? -staticN : staticN;
            }
            const uint32_t absDelta = uint32_t(constDelta < 0 ? -constDelta : constDelta);
            if (hasConstBase && hasConstDelta && absDelta < immSize) {
                if (inReg) x.mov32(RAX, rReg);
                if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
                if (mode != 5u && mode != 7u) x.mov32(dstAddr, RAX);
                if (constDelta > 0) {
                    x.mov32(RCX, RAX);
                    x.add32Imm(RAX, absDelta);
                    x.sub32Imm(RCX, immSize - absDelta);
                    x.cmp32Imm(RAX, constBase + immSize);
                    x.cmov32(CC_AE, RAX, RCX);
                }
                if (constDelta < 0) {
                    x.mov32(RCX, RAX);
                    x.add32Imm(RCX, immSize - absDelta);
                    x.sub32Imm(RAX, absDelta);
                    if (constBase == 0u) x.cmov32(CC_S, RAX, RCX);
                    if (constBase != 0u) {
                        x.cmp32Imm(RAX, constBase);
                        x.cmov32(CC_L, RAX, RCX);
                    }
                }
                if (mode != 5u && inReg) x.mov32(rReg, RAX);
                if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RAX);
                if (mode == 5u || mode == 7u) x.mov32(dstAddr, RAX);
                return;
            }
            if (hasConstDelta && constDelta >= 0 && absDelta < immSize && (lowMask + absDelta) < 2u * immSize) {
                if (inReg) x.mov32(RAX, rReg);
                if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
                if (mode != 5u && mode != 7u) x.mov32(dstAddr, RAX);
                if (absDelta > 0u) {
                    x.mov32(RDX, RAX);
                    x.and32Imm(RDX, lowMask);
                    x.mov32(RCX, RAX);
                    x.add32Imm(RAX, absDelta);
                    x.sub32Imm(RCX, immSize - absDelta);
                    x.cmp32Imm(RDX, immSize - absDelta);
                    x.cmov32(CC_AE, RAX, RCX);
                    x.and32Imm(RAX, 0xFFFFu);
                }
                if (mode != 5u && inReg) x.mov32(rReg, RAX);
                if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RAX);
                if (mode == 5u) x.mov32(dstAddr, RAX);
                return;
            }
            if (hasConstDelta && constDelta < 0 && absDelta < immSize) {
                if (inReg) x.mov32(RAX, rReg);
                if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
                if (mode != 5u && mode != 7u) x.mov32(dstAddr, RAX);
                x.mov32(RCX, RAX);
                x.and32Imm(RCX, immMask);
                x.sub32(RAX, RCX);
                x.sub32Imm(RAX, absDelta);
                x.mov32(RDX, RAX);
                x.add32Imm(RDX, immSize);
                x.test32(RAX, RAX);
                x.cmov32(CC_S, RAX, RDX);
                x.mov32(RDX, RAX);
                x.sub32Imm(RDX, immSize);
                x.cmov32(CC_GE, RAX, RDX);
                x.add32(RCX, RAX);
                x.and32Imm(RCX, 0xFFFFu);
                if (mode != 5u && inReg) x.mov32(rReg, RCX);
                if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RCX);
                if (mode == 5u || mode == 7u) x.mov32(dstAddr, RCX);
                return;
            }
            if (inReg) x.mov32(RAX, rReg);
            if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
            if (mode != 5u && mode != 7u) x.mov32(dstAddr, RAX);
            x.mov32(RCX, RAX);
            x.and32Imm(RCX, immMask);
            x.sub32(RAX, RCX);
            x.load16s(RDX, RBX, offN + int32_t(r) * 2);
            if (mode == 0u) x.neg32(RDX);
            x.add32(RAX, RDX);
            x.mov32(RDX, RAX);
            x.add32Imm(RDX, immSize);
            x.test32(RAX, RAX);
            x.cmov32(CC_S, RAX, RDX);
            x.mov32(RDX, RAX);
            x.sub32Imm(RDX, immSize);
            x.cmov32(CC_GE, RAX, RDX);
            x.cmp32Imm(RAX, immSize);
            const size_t jFastImm = x.jcc8(CC_B);
            x.cdq();
            x.idivMem32(RBX, offMSize + int32_t(r) * 4);
            x.mov32(RAX, RDX);
            x.add32Imm(RDX, immSize);
            x.test32(RAX, RAX);
            x.cmov32(CC_S, RAX, RDX);
            x.patchRel8(jFastImm, x.pos);
            x.add32(RCX, RAX);
            x.and32Imm(RCX, 0xFFFFu);
            if (mode != 5u && inReg) x.mov32(rReg, RCX);
            if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RCX);
            if (mode == 5u) x.mov32(dstAddr, RCX);
            return;
        }
        if (inReg) x.mov32(RAX, rReg);
        if (!inReg) x.load16z(RAX, RBX, offR + int32_t(r) * 2);
        x.mov32(dstAddr, RAX);
        x.load16z(RCX, RBX, offMMask + int32_t(r) * 2);
        x.and32(RCX, RAX);
        x.sub32(RAX, RCX);
        if (mode == 3u) {
            x.inc32(RAX);
            x.mov32(RDX, RAX);
            x.sub32Mem(RDX, RBX, offMSize + int32_t(r) * 4);
            x.cmov32(CC_GE, RAX, RDX);
            x.add32(RCX, RAX);
            x.and32Imm(RCX, 0xFFFFu);
            if (inReg) x.mov32(rReg, RCX);
            if (!inReg) x.store16(RBX, offR + int32_t(r) * 2, RCX);
            return;
        }
        if (mode == 2u || mode == 7u) {
            x.load32(RDX, RBX, offMSize + int32_t(r) * 4);
            x.dec32(RAX);
            x.add32(RDX, RAX);
            x.test32(RAX, RAX);
            x.cmov32(CC_S, RAX, RDX);
            x.mov32(RDX, RAX);
            x.sub32Mem(RDX, RBX, offMSize + int32_t(r) * 4);
            x.cmov32(CC_GE, RAX, RDX);
            x.add32(RCX, RAX);
            x.and32Imm(RCX, 0xFFFFu);
            if (inReg) x.mov32(rReg, RCX);
            if (!inReg) x.store16(RBX, offR + int32_t(r) * 2, RCX);
            if (mode == 7u) x.mov32(dstAddr, RCX);
            return;
        }
        x.load16s(RDX, RBX, offN + int32_t(r) * 2);
        if (mode == 0u) x.neg32(RDX);
        x.add32(RAX, RDX);
        x.mov32(RDX, RAX);
        x.u8(0x03u); x.emitMem(RDX, RBX, offMSize + int32_t(r) * 4);
        x.test32(RAX, RAX);
        x.cmov32(CC_S, RAX, RDX);
        x.mov32(RDX, RAX);
        x.sub32Mem(RDX, RBX, offMSize + int32_t(r) * 4);
        x.cmov32(CC_GE, RAX, RDX);
        x.u8(0x3Bu); x.emitMem(RAX, RBX, offMSize + int32_t(r) * 4);
        const size_t jFastOk = x.jcc8(CC_B);
        x.cdq();
        x.idivMem32(RBX, offMSize + int32_t(r) * 4);
        x.mov32(RAX, RDX);
        x.u8(0x03u); x.emitMem(RDX, RBX, offMSize + int32_t(r) * 4);
        x.test32(RAX, RAX);
        x.cmov32(CC_S, RAX, RDX);
        x.patchRel8(jFastOk, x.pos);
        x.add32(RCX, RAX);
        x.and32Imm(RCX, 0xFFFFu);
        if (mode != 5u && inReg) x.mov32(rReg, RCX);
        if (mode != 5u && !inReg) x.store16(RBX, offR + int32_t(r) * 2, RCX);
        if (mode == 5u) x.mov32(dstAddr, RCX);
    };

    auto emitDualEa = [&](uint8_t mmrrr, Reg dstAddr) {
        const uint8_t mm = uint8_t(mmrrr >> 3);
        const uint8_t r = uint8_t(mmrrr & 7u);
        if (mm == 0u) { emitEa(uint8_t((4u << 3) | r), dstAddr); return; }
        if (mm == 3u) { emitEa(uint8_t((3u << 3) | r), dstAddr); return; }
        if (mm == 2u) { emitEa(uint8_t((2u << 3) | r), dstAddr); return; }
        emitEa(uint8_t((1u << 3) | r), dstAddr);
    };

    auto emitRdReg5 = [&](uint8_t reg, Reg dst32) {
        if (reg >= 0x04u && reg <= 0x06u) {
            const Reg src = xyRegs3[reg - 0x04u];
            if (dst32 != src) x.mov32(dst32, src);
            x.and32Imm(dst32, 0x00FFFFFFu);
            return;
        }
        if (reg == 0x07u) {
            x.load32(dst32, RSP, 88);
            x.and32Imm(dst32, 0x00FFFFFFu);
            return;
        }
        if (reg == 0x08u || reg == 0x09u) {
            x.mov32(dst32, (reg == 0x08u) ? R12 : R13);
            x.and32Imm(dst32, 0x00FFFFFFu);
            return;
        }
        if (reg == 0x0Au || reg == 0x0Bu) {
            x.mov64(RAX, (reg == 0x0Au) ? R12 : R13);
            x.sar64(RAX, 48);
            x.and32Imm(RAX, 0x00FFFFFFu);
            if (dst32 != RAX) x.mov32(dst32, RAX);
            return;
        }
        if (reg == 0x0Cu || reg == 0x0Du) {
            x.mov64(RAX, (reg == 0x0Cu) ? R12 : R13);
            x.shr64(RAX, 24);
            x.and32Imm(RAX, 0x00FFFFFFu);
            if (dst32 != RAX) x.mov32(dst32, RAX);
            return;
        }
        if (reg == 0x0Eu || reg == 0x0Fu) {
            emitLimAcc((reg == 0x0Eu) ? R12 : R13, dst32);
            return;
        }
        if (reg >= 0x10u && reg <= 0x17u) {
            const uint8_t rr = uint8_t(reg & 7u);
            if (rr == 3u) {
                if (dst32 != R10) x.mov32(dst32, R10);
                return;
            }
            if (rr == 6u) {
                if (dst32 != RBP) x.mov32(dst32, RBP);
                return;
            }
            x.load16z(dst32, RBX, offR + int32_t(rr) * 2);
            return;
        }
        if (reg >= 0x18u && reg <= 0x1Fu) {
            const uint8_t nr = uint8_t(reg & 7u);
            if ((jitStaticNMask_ & uint8_t(1u << nr)) != 0u) {
                x.movImm32(dst32, jitStaticN_[nr]);
                return;
            }
            x.load16z(dst32, RBX, offN + int32_t(nr) * 2);
            return;
        }
        x.xor32(dst32, dst32);
    };

    auto emitWrReg5 = [&](uint8_t reg, Reg src32) {
        if (reg >= 0x04u && reg <= 0x06u) {
            const Reg dst = xyRegs3[reg - 0x04u];
            if (src32 != dst) x.mov32(dst, src32);
            x.shl32(dst, 8);
            x.sar32(dst, 8);
            x.movsxd(dst, dst);
            return;
        }
        if (reg == 0x07u) {
            if (src32 != RAX) x.mov32(RAX, src32);
            x.shl32(RAX, 8);
            x.sar32(RAX, 8);
            x.movsxd(RAX, RAX);
            x.store64(RSP, 88, RAX);
            return;
        }
        if (reg == 0x08u || reg == 0x09u) {
            const Reg acc = (reg == 0x08u) ? R12 : R13;
            x.mov32(RAX, src32);
            x.and32Imm(RAX, 0x00FFFFFFu);
            x.and64Imm32(acc, -0x01000000);
            x.or64(acc, RAX);
            return;
        }
        if (reg == 0x0Au || reg == 0x0Bu) {
            const Reg acc = (reg == 0x0Au) ? R12 : R13;
            x.mov32(RAX, src32);
            x.shl64(RAX, 56);
            x.sar64(RAX, 8);
            x.shl64(acc, 16);
            x.shr64(acc, 16);
            x.or64(acc, RAX);
            return;
        }
        if (reg == 0x0Cu || reg == 0x0Du) {
            const Reg acc = (reg == 0x0Cu) ? R12 : R13;
            x.mov32(RAX, src32);
            x.and32Imm(RAX, 0x00FFFFFFu);
            x.shl64(RAX, 24);
            x.movImm64(RCX, ~0x0000FFFFFF000000ULL);
            x.mov64(RDX, acc);
            x.u8(X64::rex(true, RCX, RDX)); x.u8(0x21u); x.u8(X64::modrm(3, RCX, RDX)); // and rdx, rcx
            x.or64(RDX, RAX);
            x.shl64(RDX, 8);
            x.sar64(RDX, 8);
            x.mov64(acc, RDX);
            return;
        }
        if (reg == 0x0Eu || reg == 0x0Fu) {
            const Reg acc = (reg == 0x0Eu) ? R12 : R13;
            x.mov32(RAX, src32);
            x.shl64(RAX, 40);
            x.sar64(RAX, 16);
            x.mov64(acc, RAX);
            return;
        }
        if (reg >= 0x10u && reg <= 0x17u) {
            const uint8_t rr = uint8_t(reg & 7u);
            if (rr == 3u) {
                if (src32 != R10) x.mov32(R10, src32);
                x.and32Imm(R10, 0xFFFFu);
                return;
            }
            if (rr == 6u) {
                if (src32 != RBP) x.mov32(RBP, src32);
                x.and32Imm(RBP, 0xFFFFu);
                return;
            }
            x.store16(RBX, offR + int32_t(rr) * 2, src32);
            return;
        }
        if (reg >= 0x18u && reg <= 0x1Fu) {
            x.store16(RBX, offN + int32_t(reg & 7u) * 2, src32);
        }
    };

    auto emitReadMemX = [&](Reg dst32, Reg addr32, bool safeAddr = false) {
        if (safeAddr) {
            x.loadIdx32(dst32, RDI, addr32, 2);
            return;
        }
        x.cmp32Imm(addr32, 0xFFC0u);
        const size_t jPeriph = x.jcc32(CC_AE);
        x.loadIdx32(dst32, RDI, addr32, 2);
        periphRdStubs.push_back({ jPeriph, x.pos, addr32, dst32 });
    };

    auto emitWriteMemX = [&](Reg addr32, Reg val32, uint16_t nextPc, bool checkSsi, uint8_t tailUnused, bool safeAddr = false) {
        if (safeAddr) {
            x.mov32(RAX, val32);
            x.and32Imm(RAX, 0x00FFFFFFu);
            x.storeIdx32(RDI, addr32, 2, RAX);
            return;
        }
        x.cmp32Imm(addr32, 0xFFC0u);
        const size_t jPeriph = x.jcc32(CC_AE);
        x.mov32(RAX, val32);
        x.and32Imm(RAX, 0x00FFFFFFu);
        x.storeIdx32(RDI, addr32, 2, RAX);
        periphWrStubs.push_back({ jPeriph, x.pos, addr32, val32, nextPc, checkSsi, tailUnused });
    };

    auto emitWriteMemY = [&](Reg addr32, Reg val32) {
        x.mov32(RAX, val32);
        x.and32Imm(RAX, 0x00FFFFFFu);
        x.storeIdx32(RDI, addr32, 2, RAX, kYDisp);
    };

    // Evaluate DSP56002 condition code cc (0..15); returns X64 Cc that is TRUE when DSP condOk(cc) is TRUE!
    auto emitTestCond = [&](uint8_t cc) -> Cc {
        const uint8_t c = uint8_t(cc & 0xFu);
        if (c == 0x0u) { x.test32Imm(R14, SR_C); return CC_E; }
        if (c == 0x8u) { x.test32Imm(R14, SR_C); return CC_NE; }
        if (c == 0x2u) { x.test32Imm(R14, SR_Z); return CC_E; }
        if (c == 0xAu) { x.test32Imm(R14, SR_Z); return CC_NE; }
        if (c == 0x3u) { x.test32Imm(R14, SR_N); return CC_E; }
        if (c == 0xBu) { x.test32Imm(R14, SR_N); return CC_NE; }
        if (c == 0x5u) { x.test32Imm(R14, SR_E); return CC_E; }
        if (c == 0xDu) { x.test32Imm(R14, SR_E); return CC_NE; }
        if (c == 0x6u) { x.test32Imm(R14, SR_L); return CC_E; }
        if (c == 0xEu) { x.test32Imm(R14, SR_L); return CC_NE; }
        if (c == 0x1u || c == 0x9u) {
            x.mov32(RAX, R14);
            x.shr32(RAX, 2);
            x.xor32(RAX, R14);
            x.test32Imm(RAX, 0x02u);
            return (c == 0x1u) ? CC_E : CC_NE;
        }
        if (c == 0x7u || c == 0xFu) {
            x.mov32(RAX, R14);
            x.shl32(RAX, 2);
            x.xor32(RAX, R14);
            x.and32Imm(RAX, 0x08u);
            x.mov32(RCX, R14);
            x.and32Imm(RCX, 0x04u);
            x.or32(RAX, RCX);
            return (c == 0x7u) ? CC_E : CC_NE;
        }
        // 0x4 (NN) and 0xC (NR): NR = Z || (!U && !E)
        x.test32Imm(R14, SR_Z);
        x.setcc(CC_NE, RAX);
        x.test32Imm(R14, SR_U | SR_E);
        x.setcc(CC_E, RCX);
        x.or32(RAX, RCX);
        x.test32Imm(RAX, 0xFFu);
        return (c == 0xCu) ? CC_NE : CC_E;
    };

    auto emitDoCheckIfLa = [&](uint16_t addr) {
        if (!canBeLa[addr]) return;
        x.test32Imm(R14, SR_LF);
        const size_t jNoLf = x.jcc8(CC_E);
        x.cmp16MemImm(RBX, offLa, addr);
        const size_t jNotLa = x.jcc8(CC_NE);
        x.cmp16MemImm(RBX, offLc, 1u);
        const size_t jPop = x.jcc8(CC_E);
        x.dec16Mem(RBX, offLc);
        x.load8z(RAX, RBX, offSp);
        x.loadIdx16z(RAX, RBX, RAX, 1, offSsh);
        if (knownLoopStart[addr] < 512u) {
            x.cmp32Imm(RAX, knownLoopStart[addr]);
            slotFixups.push_back({ x.jcc32(CC_E), knownLoopStart[addr] });
        }
        x.store16(RBX, offPc, RAX);
        dispatchPcFixups.push_back({ x.jmp32() });

        x.patchRel8(jPop, x.pos);
        x.load8z(RAX, RBX, offSp);
        x.loadIdx16z(RCX, RBX, RAX, 1, offSsl);
        x.and32Imm(RCX, SR_LF);
        x.and32Imm(R14, 0x7FFFu);
        x.or32(R14, RCX);
        x.dec32(RAX);
        x.and32Imm(RAX, 0x0Fu);
        x.loadIdx16z(RCX, RBX, RAX, 1, offSsh);
        x.loadIdx16z(RDX, RBX, RAX, 1, offSsl);
        x.store16(RBX, offLa, RCX);
        x.store16(RBX, offLc, RDX);
        x.dec32(RAX);
        x.and32Imm(RAX, 0x0Fu);
        x.store8(RBX, offSp, RAX);

        x.patchRel8(jNoLf, x.pos);
        x.patchRel8(jNotLa, x.pos);
    };

    auto rdXY2 = [&](uint8_t idx2, bool isY, Reg dst32) {
        const uint8_t reg5 = (idx2 < 2u) ? uint8_t((isY ? 0x06u : 0x04u) + idx2) : uint8_t(0x0Cu + idx2);
        emitRdReg5(reg5, dst32);
    };
    auto wrXY2 = [&](uint8_t idx2, bool isY, Reg src32) {
        const uint8_t reg5 = (idx2 < 2u) ? uint8_t((isY ? 0x06u : 0x04u) + idx2) : uint8_t(0x0Cu + idx2);
        emitWrReg5(reg5, src32);
    };

    auto mapFusedAddSubCond = [](uint8_t dspCc) -> int {
        const uint8_t c = uint8_t(dspCc & 0xFu);
        if (c == 0x0u) return CC_AE;
        if (c == 0x8u) return CC_B;
        if (c == 0x1u) return CC_GE;
        if (c == 0x9u) return CC_L;
        if (c == 0x2u) return CC_NE;
        if (c == 0xAu) return CC_E;
        if (c == 0x3u) return CC_NS;
        if (c == 0xBu) return CC_S;
        if (c == 0x7u) return CC_G;
        if (c == 0xFu) return CC_LE;
        return -1;
    };
    auto isAddSubAlu = [](uint8_t b) -> bool {
        if (b == 0u || (b & 0x80u) != 0u) return false;
        if (b & 0x40u) {
            const uint8_t op3 = uint8_t(b & 7u);
            return op3 == 0u || op3 == 4u || op3 == 5u;
        }
        const uint8_t op6 = uint8_t(b & 0x37u);
        return op6 == 0x05u || op6 == 0x10u || op6 == 0x14u
            || op6 == 0x20u || op6 == 0x30u || op6 == 0x32u || op6 == 0x36u;
    };

    bool fusedTccPending = false;
    uint16_t addr = 0;
    while (addr < 512u) {
        const bool useFusedTcc = fusedTccPending;
        fusedTccPending = false;
        jitSlots_[addr] = x.buf + x.pos;
        if (jitBlockHead_[addr] != 0u) {
            const uint8_t bLen = blockLen[addr];
            x.u8(0x81u); x.emitMem(5, RSP, 32); x.u32(bLen);
            stepExitStubs.push_back({ x.jcc32(CC_L), addr, bLen });
        }
        const uint8_t tailUnused = uint8_t(blockEnd[addr] - addr);

        const DecodedOp& d = dec_[addr];
        const OpKind k = d.kind;
        const bool isPar = (k == OP_NOP)
            || (k >= OP_ALU_ONLY && k <= OP_L_RD)
            || (k >= OP_DUAL_RR_MPY && k <= OP_SXY_EXT);

        if (isPar && !canJitAlu(d.alu)) {
            x.movImm32(RAX, addr);
            sharedColdFixups.push_back({ x.jmp32() });
            ++addr;
            continue;
        }

        int fusedCc = -1;
        const bool canTryFuseTcc = isPar && k != OP_SXY_EXT && !canBeLa[addr]
            && addr + 1u < 512u && !canBeLa[addr + 1u] && jitBlockHead_[addr + 1u] == 0u
            && dec_[addr + 1u].kind == OP_TCC && curLiveIn != nullptr && addr + 2u < 512u
            && curLiveIn[addr + 2u] == 0u;
        if (canTryFuseTcc) {
            bool noUnsafeXWr = true;
            if (k >= OP_DUAL_RR_MPY && k <= OP_DUAL_XY && (d.f3 & 1u) == 0u
                && (jitSafeXMask_ & uint8_t(1u << (d.f1 & 7u))) == 0u) {
                noUnsafeXWr = false;
            }
            if ((k == OP_SX_WR_NOP || k == OP_SX_WR_ALU) && d.f2 != 0u
                && (jitSafeXMask_ & uint8_t(1u << (d.f1 & 7u))) == 0u) {
                noUnsafeXWr = false;
            }
            if (k == OP_MOVE_XR && (d.f0 & 0x40u) == 0u
                && (jitSafeXMask_ & uint8_t(1u << (d.f0 & 7u))) == 0u) {
                noUnsafeXWr = false;
            }
            if (noUnsafeXWr && isAddSubAlu(d.alu)) {
                fusedCc = mapFusedAddSubCond(dec_[addr + 1u].f0);
                if (fusedCc >= 0) fusedTccPending = true;
            }
            if (noUnsafeXWr && noScaling && (d.alu & 0x80u) != 0u) {
                const uint8_t tc = uint8_t(dec_[addr + 1u].f0 & 0xFu);
                if (tc == 0x5u) { fusedCc = -2; fusedTccPending = true; }
                if (tc == 0xDu) { fusedCc = -3; fusedTccPending = true; }
            }
        }

        if (k == OP_NOP) {
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_ALU_ONLY || k == OP_ALU_MPY) {
            bool dstB = false;
            emitAlu(d, dstB, false, fusedCc);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k >= OP_DUAL_RR_MPY && k <= OP_DUAL_XY) {
            const bool wx = (d.f3 & 1u) != 0u;
            const bool wy = (d.f3 & 2u) != 0u;
            const bool defer = (!wx && (d.f0 & 3u) >= 2u) || (!wy && (d.f0 >> 2) >= 2u);
            bool dstB = false;
            const bool hasAlu = emitAlu(d, dstB, defer, fusedCc);
            const bool safeRx = (jitSafeXMask_ & uint8_t(1u << (d.f1 & 7u))) != 0u;
            emitDualEa(d.f1, R8);
            emitDualEa(d.f2, R9);
            if (wx) emitReadMemX(R8, R8, safeRx);
            if (!wx) {
                x.store32(RSP, 64, R8);
                rdXY2(uint8_t(d.f0 & 3u), false, R8);
            }
            if (wy) x.loadIdx32(R9, RDI, R9, 2, kYDisp);
            if (!wy) rdXY2(uint8_t(d.f0 >> 2), true, RCX);
            if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
            if (!wy) emitWriteMemY(R9, RCX);
            if (wx) wrXY2(uint8_t(d.f0 & 3u), false, R8);
            if (wy) wrXY2(uint8_t(d.f0 >> 2), true, R9);
            if (!wx) {
                x.load32(R9, RSP, 64);
                emitWriteMemX(R9, R8, uint16_t(addr + 1u), !canBeLa[addr], tailUnused, safeRx);
            }
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k >= OP_SX_RD_NOP && k <= OP_SY_WR_ALU) {
            const bool isY = (k >= OP_SY_RD_NOP);
            const bool isRd = (k == OP_SX_RD_NOP || k == OP_SX_RD_MPY || k == OP_SX_RD_ALU
                            || k == OP_SY_RD_NOP || k == OP_SY_RD_MPY || k == OP_SY_RD_ALU);
            const bool defer = !isRd && (d.f0 >= 0x08u && d.f0 <= 0x0Fu);
            bool dstB = false;
            const bool hasAlu = emitAlu(d, dstB, defer, fusedCc);
            if (d.f2 == 0u) {
                const int32_t disp = (isY ? kYDisp : 0) + int32_t(d.f1) * 4;
                if (isRd) x.load32(R8, RDI, disp);
                if (!isRd) emitRdReg5(d.f0, R8);
                if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
                if (isRd) emitWrReg5(d.f0, R8);
                if (!isRd) {
                    x.mov32(RAX, R8);
                    x.and32Imm(RAX, 0x00FFFFFFu);
                    x.store32(RDI, disp, RAX);
                }
                emitDoCheckIfLa(addr);
                ++addr;
                continue;
            }
            const bool safeRx = (jitSafeXMask_ & uint8_t(1u << (d.f1 & 7u))) != 0u;
            emitEa(d.f1, R9);
            if (isRd && !isY) emitReadMemX(R8, R9, safeRx);
            if (isRd && isY)  x.loadIdx32(R8, RDI, R9, 2, kYDisp);
            if (!isRd) emitRdReg5(d.f0, R8);
            if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
            if (isRd) emitWrReg5(d.f0, R8);
            if (!isRd && isY)  emitWriteMemY(R9, R8);
            if (!isRd && !isY) emitWriteMemX(R9, R8, uint16_t(addr + 1u), !canBeLa[addr], tailUnused, safeRx);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_L_RD) {
            bool dstB = false;
            const bool hasAlu = emitAlu(d, dstB, d.f0 <= 1u, fusedCc);
            if (d.f2 != 0u) {
                const bool safeRx = (jitSafeXMask_ & uint8_t(1u << (d.f1 & 7u))) != 0u;
                emitEa(d.f1, R9);
                emitReadMemX(R8, R9, safeRx);
                x.loadIdx32(R9, RDI, R9, 2, kYDisp);
            }
            if (d.f2 == 0u) {
                x.load32(R8, RDI, int32_t(d.f1) * 4);
                x.load32(R9, RDI, kYDisp + int32_t(d.f1) * 4);
            }
            x.and32Imm(R8, 0x00FFFFFFu);
            x.and32Imm(R9, 0x00FFFFFFu);
            if (d.f0 <= 1u) {
                const Reg acc = (d.f0 == 0u) ? R12 : R13;
                x.mov64(RAX, acc);
                x.sar64(RAX, 48);
                x.shl64(RAX, 48);
                if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
                x.shl64(R8, 24);
                x.or64(RAX, R8);
                x.or64(RAX, R9);
                x.mov64(acc, RAX);
            }
            if (d.f0 == 2u) {
                x.mov32(RSI, R8);
                x.shl32(RSI, 8); x.sar32(RSI, 8); x.movsxd(RSI, RSI);
                x.mov32(R15, R9);
                x.shl32(R15, 8); x.sar32(R15, 8); x.movsxd(R15, R15);
            }
            if (d.f0 == 3u) {
                x.mov32(RAX, R8);
                x.shl32(RAX, 8); x.sar32(RAX, 8); x.movsxd(RAX, RAX);
                x.store64(RSP, 88, RAX);
                x.mov32(R11, R9);
                x.shl32(R11, 8); x.sar32(R11, 8); x.movsxd(R11, R11);
            }
            if (d.f0 == 4u || d.f0 == 5u) {
                x.shl64(R8, 40);
                x.sar64(R8, 16);
                x.or64(R8, R9);
                x.mov64((d.f0 == 4u) ? R12 : R13, R8);
            }
            if (d.f0 >= 6u) {
                x.shl64(R8, 40);
                x.sar64(R8, 16);
                x.shl64(R9, 40);
                x.sar64(R9, 16);
                x.mov64((d.f0 == 6u) ? R12 : R13, R8);
                x.mov64((d.f0 == 6u) ? R13 : R12, R9);
            }
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_SXY_EXT && !canBeLa[addr] && addr + 1u < 512u) {
            const uint32_t ext = pPtr_[addr + 1u] & 0xFFFFFFu;
            const uint32_t extAddr = ext & 0xFFFFu;
            const bool isRd = (d.f1 & 1u) != 0u;
            const bool isY  = (d.f1 & 2u) != 0u;
            const bool isIm = (d.f1 & 4u) != 0u;
            if (isRd && isIm && d.f0 >= 0x10u && d.f0 <= 0x17u) {
                const uint8_t rr = uint8_t(d.f0 & 7u);
                const bool badSafe = ((jitSafeXMask_ & uint8_t(1u << rr)) != 0u) && (extAddr >= 0x8000u);
                const bool badBase = ((jitConstBaseMask_ & uint8_t(1u << rr)) != 0u)
                    && ((uint16_t(extAddr) & mMask_[rr]) != jitStaticBase_[rr]
                        || uint32_t(uint16_t(extAddr) - jitStaticBase_[rr]) >= uint32_t(mSize_[rr]));
                if (badSafe || badBase) {
                    x.movImm32(RAX, addr);
                    sharedColdFixups.push_back({ x.jmp32() });
                    ++addr;
                    continue;
                }
            }
            const bool defer = !isRd && (d.f0 >= 0x08u && d.f0 <= 0x0Fu);
            bool dstB = false;
            const bool hasAlu = emitAlu(d, dstB, defer, fusedCc);
            if (isRd && isIm) x.movImm32(R8, ext);
            if (isRd && !isIm) {
                if (isY) x.load32(R8, RDI, kYDisp + int32_t(extAddr) * 4);
                if (!isY && extAddr < 0xFFC0u) x.load32(R8, RDI, int32_t(extAddr) * 4);
                if (!isY && extAddr >= 0xFFC0u) {
                    x.movImm32(R9, extAddr);
                    emitReadMemX(R8, R9);
                }
            }
            if (!isRd) emitRdReg5(d.f0, R8);
            if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
            if (isRd) emitWrReg5(d.f0, R8);
            if (!isRd && isY) {
                x.mov32(RAX, R8);
                x.and32Imm(RAX, 0x00FFFFFFu);
                x.store32(RDI, kYDisp + int32_t(extAddr) * 4, RAX);
            }
            if (!isRd && !isY && extAddr < 0xFFC0u) {
                x.mov32(RAX, R8);
                x.and32Imm(RAX, 0x00FFFFFFu);
                x.store32(RDI, int32_t(extAddr) * 4, RAX);
            }
            if (!isRd && !isY && extAddr >= 0xFFC0u) {
                x.movImm32(R9, extAddr);
                emitWriteMemX(R9, R8, uint16_t(addr + 2u), true, tailUnused);
            }
            if (addr + 2u < 512u) slotFixups.push_back({ x.jmp32(), uint16_t(addr + 2u) });
            if (addr + 2u >= 512u) {
                x.storeImm16(RBX, offPc, uint16_t(addr + 2u));
                exitFlushFixups.push_back({ x.jmp32() });
            }
            ++addr;
            continue;
        }
        if (k == OP_MOVE_XR || k == OP_MOVE_RY) {
            const bool isRY = (k == OP_MOVE_RY);
            const bool safeRx = (jitSafeXMask_ & uint8_t(1u << (d.f0 & 7u))) != 0u;
            bool dstB = false;
            const bool hasAlu = emitAlu(d, dstB, true, fusedCc);
            emitEa(uint8_t(d.f0 & 0x3Fu), R9);
            const bool isRd = (d.f0 & 0x40u) != 0u;
            if (isRd && !isRY) emitReadMemX(R8, R9, safeRx);
            if (isRd && isRY)  x.loadIdx32(R8, RDI, R9, 2, kYDisp);
            if (!isRd) rdXY2(uint8_t(d.f1 & 3u), isRY, R8);
            emitLimAcc((d.f1 & 4u) ? R13 : R12, RCX);
            if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
            const int32_t sideIdx = (isRY ? 0 : 2) + int32_t((d.f1 >> 3) & 1u);
            emitWrReg5(uint8_t(0x04 + sideIdx), RCX);
            if (isRd) wrXY2(uint8_t(d.f1 & 3u), isRY, R8);
            if (!isRd && isRY) emitWriteMemY(R9, R8);
            if (!isRd && !isRY) emitWriteMemX(R9, R8, uint16_t(addr + 1u), !canBeLa[addr], tailUnused, safeRx);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_MOVE_REG) {
            const bool defer = (d.f0 >= 0x08u && d.f0 <= 0x0Fu);
            bool dstB = false;
            const bool hasAlu = emitAlu(d, dstB, defer, fusedCc);
            emitRdReg5(d.f0, R8);
            if (hasAlu) x.load64(dstB ? R13 : R12, RSP, 56);
            emitWrReg5(d.f1, R8);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_MOVE_IMM8) {
            bool immDeopt = false;
            if (d.f0 >= 0x18u && d.f0 <= 0x1Fu
                && (jitStaticNMask_ & uint8_t(1u << (d.f0 & 7u))) != 0u
                && uint16_t(d.f1) != jitStaticN_[d.f0 & 7u]) {
                immDeopt = true;
            }
            if (d.f0 >= 0x10u && d.f0 <= 0x17u) {
                const uint8_t rr = uint8_t(d.f0 & 7u);
                if ((jitConstBaseMask_ & uint8_t(1u << rr)) != 0u
                    && ((uint16_t(d.f1) & mMask_[rr]) != jitStaticBase_[rr]
                        || uint32_t(uint16_t(d.f1) - jitStaticBase_[rr]) >= uint32_t(mSize_[rr]))) {
                    immDeopt = true;
                }
            }
            if (immDeopt) {
                x.movImm32(RAX, addr);
                sharedColdFixups.push_back({ x.jmp32() });
                ++addr;
                continue;
            }
            bool dstB = false;
            emitAlu(d, dstB, false, fusedCc);
            const bool isFrac = (d.f0 >= 0x04u && d.f0 <= 0x07u) || d.f0 == 0x0Eu || d.f0 == 0x0Fu;
            const uint32_t imm = isFrac ? (uint32_t(d.f1) << 16) : uint32_t(d.f1);
            x.movImm32(R8, imm);
            emitWrReg5(d.f0, R8);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_R_UPDATE) {
            bool dstB = false;
            emitAlu(d, dstB, false, fusedCc);
            emitEa(d.f0, R9);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_TCC) {
            const bool dstB = (d.f1 & 0x08u) != 0u;
            const Reg accDst = dstB ? R13 : R12;
            const uint8_t jjj = uint8_t(d.f1 & 7u);
            if (jjj >= 4u) {
                static constexpr uint8_t kTccXy[4] = { 0u, 2u, 1u, 3u };
                emitReadXySext64(kTccXy[jjj - 4u], R8);
                x.shl64(R8, 24);
            }
            if (d.f1 & 0x10u) {
                emitRdReg5(uint8_t(0x10u + (d.f2 & 7u)), R9);
                emitRdReg5(uint8_t(0x10u + (d.f2 >> 3)), RDX);
            }
            Cc trueCc = CC_NE;
            if (useFusedTcc) x.cmp8MemImm(RSP, 80, 0u);
            if (!useFusedTcc) trueCc = emitTestCond(d.f0);
            if (jjj == 0u) x.cmov64(trueCc, accDst, dstB ? R12 : R13);
            if (jjj >= 4u) x.cmov64(trueCc, accDst, R8);
            if (d.f1 & 0x10u) {
                x.cmov32(trueCc, RDX, R9);
                emitWrReg5(uint8_t(0x10u + (d.f2 >> 3)), RDX);
            }
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_JMP_IMM12 && !canBeLa[addr]) {
            const uint16_t tgt = uint16_t(d.f1) | (uint16_t(d.f2) << 8);
            if (tgt < 512u) slotFixups.push_back({ x.jmp32(), tgt });
            if (tgt >= 512u) {
                x.storeImm16(RBX, offPc, tgt);
                exitFlushFixups.push_back({ x.jmp32() });
            }
            ++addr;
            continue;
        }
        if (k == OP_JCC_IMM12 && !canBeLa[addr]) {
            const uint16_t tgt = uint16_t(d.f1) | (uint16_t(d.f2) << 8);
            const Cc trueCc = emitTestCond(d.f0);
            if (tgt < 512u) slotFixups.push_back({ x.jcc32(trueCc), tgt });
            if (tgt >= 512u) {
                const size_t jNo = x.jcc8(Cc(uint8_t(trueCc) ^ 1u));
                x.storeImm16(RBX, offPc, tgt);
                exitFlushFixups.push_back({ x.jmp32() });
                x.patchRel8(jNo, x.pos);
            }
            ++addr;
            continue;
        }
        if (k == OP_JSR_IMM12 && !canBeLa[addr]) {
            const uint16_t tgt = uint16_t(d.f1) | (uint16_t(d.f2) << 8);
            x.load8z(RAX, RBX, offSp);
            x.inc32(RAX);
            x.and32Imm(RAX, 0x0Fu);
            x.store8(RBX, offSp, RAX);
            x.movImm32(RCX, uint32_t(addr + 1u));
            x.storeIdx16(RBX, RAX, 1, RCX, offSsh);
            x.storeIdx16(RBX, RAX, 1, R14, offSsl);
            if (tgt < 512u) slotFixups.push_back({ x.jmp32(), tgt });
            if (tgt >= 512u) {
                x.storeImm16(RBX, offPc, tgt);
                exitFlushFixups.push_back({ x.jmp32() });
            }
            ++addr;
            continue;
        }
        if (k == OP_RTS && !canBeLa[addr]) {
            x.load8z(RAX, RBX, offSp);
            x.loadIdx16z(RCX, RBX, RAX, 1, offSsh);
            x.dec32(RAX);
            x.and32Imm(RAX, 0x0Fu);
            x.store8(RBX, offSp, RAX);
            x.store16(RBX, offPc, RCX);
            x.cmp32Imm(RCX, 512u);
            exitFlushFixups.push_back({ x.jcc32(CC_AE) });
            x.cmp8IdxImm(RBX, RCX, offJitBlockHead, 0u);
            exitFlushFixups.push_back({ x.jcc32(CC_E) });
            x.jmpMemIdx64(RBX, RCX, offJitSlots);
            ++addr;
            continue;
        }
        if (k == OP_MOVEP_SSI_RX) {
            x.storeImm8(RBX, offSsiRxFull, 0);
            x.load32(R8, RBX, offSsiRxData);
            x.and32Imm(R8, 0x00FFFFFFu);
            emitWrReg5(d.f0, R8);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_MOVEP_SSI_TX && !canBeLa[addr]) {
            emitLimAcc(d.f0 ? R13 : R12, RAX);
            x.shl32(RAX, 8);
            x.sar32(RAX, 8);
            x.store32(RBX, offSsiTxData, RAX);
            x.storeImm8(RBX, offSsiTxEmpty, 0);
            x.storeImm8(RBX, offSsiTxWritten, 0);
            x.load64(RCX, RSP, 40);
            x.load32(RDX, RCX, 24);
            x.load64(R8, RCX, 8);
            x.storeIdx32(R8, RDX, 2, RAX);
            x.load32(RAX, RSP, 36);
            x.sub32Mem(RAX, RSP, 32);
            x.load32(R9, RCX, 28);
            x.add32(R9, RAX);
            x.store32(RCX, 28, R9);
            x.inc32(RDX);
            x.store32(RCX, 24, RDX);
            x.load32(R9, RCX, 20);
            x.cmp32(RDX, R9);
            const size_t jDoneAll = x.jcc8(CC_GE);
            x.load64(R8, RCX, 0);
            x.test64(R8, R8);
            const size_t jNoRx = x.jcc8(CC_E);
            x.loadIdx32(RAX, R8, RDX, 2);
            x.shl32(RAX, 8);
            x.sar32(RAX, 8);
            x.store32(RBX, offSsiRxData, RAX);
            x.storeImm8(RBX, offSsiRxFull, 1);
            x.patchRel8(jNoRx, x.pos);
            x.storeImm8(RBX, offSsiTxEmpty, 1);
            x.load32(RAX, RCX, 16);
            x.store32(RSP, 32, RAX);
            x.store32(RSP, 36, RAX);
            x.store32(RCX, 32, RAX);
            if (addr + 1u < 512u) slotFixups.push_back({ x.jmp32(), uint16_t(addr + 1u) });
            if (addr + 1u >= 512u) {
                x.storeImm16(RBX, offPc, uint16_t(addr + 1u));
                exitFlushFixups.push_back({ x.jmp32() });
            }
            x.patchRel8(jDoneAll, x.pos);
            x.storeImm16(RBX, offPc, uint16_t(addr + 1u));
            x.storeImm32(RCX, 32, 0u);
            x.storeImm32(RCX, 36, 1u);
            emitFlushState();
            x.movImm32(RAX, 1u);
            x.add64Imm8(RSP, 104);
            x.pop(R15); x.pop(R14); x.pop(R13); x.pop(R12);
            x.pop(RSI); x.pop(RDI); x.pop(RBP); x.pop(RBX);
            x.ret();
            ++addr;
            continue;
        }
        if (k == OP_JBIT_SSI_SR && !canBeLa[addr] && addr + 1u < 512u) {
            const uint16_t tgt = uint16_t(pPtr_[addr + 1u] & 0xFFFFu);
            x.cmp8MemImm(RBX, d.f0 ? offSsiRxFull : offSsiTxEmpty, 0u);
            const Cc takeCc = (d.f1 != 0u) ? CC_NE : CC_E;
            if (tgt < 512u) slotFixups.push_back({ x.jcc32(takeCc), tgt });
            if (tgt >= 512u) {
                const size_t jNo = x.jcc8(Cc(uint8_t(takeCc) ^ 1u));
                x.storeImm16(RBX, offPc, tgt);
                exitFlushFixups.push_back({ x.jmp32() });
                x.patchRel8(jNo, x.pos);
            }
            if (addr + 2u < 512u) slotFixups.push_back({ x.jmp32(), uint16_t(addr + 2u) });
            if (addr + 2u >= 512u) {
                x.storeImm16(RBX, offPc, uint16_t(addr + 2u));
                exitFlushFixups.push_back({ x.jmp32() });
            }
            ++addr;
            continue;
        }
        if (k == OP_DO_IMM && !canBeLa[addr] && addr + 1u < 512u) {
            const uint16_t endAddr = uint16_t(pPtr_[addr + 1u] & 0xFFFFu);
            const uint16_t cnt = uint16_t(d.f1) | (uint16_t(d.f2) << 8);
            x.load8z(RAX, RBX, offSp);
            x.inc32(RAX);
            x.and32Imm(RAX, 0x0Fu);
            x.load16z(RCX, RBX, offLa);
            x.load16z(RDX, RBX, offLc);
            x.storeIdx16(RBX, RAX, 1, RCX, offSsh);
            x.storeIdx16(RBX, RAX, 1, RDX, offSsl);
            x.storeImm16(RBX, offLa, endAddr);
            x.storeImm16(RBX, offLc, cnt);
            x.inc32(RAX);
            x.and32Imm(RAX, 0x0Fu);
            x.store8(RBX, offSp, RAX);
            x.movImm32(RCX, uint32_t(addr + 2u));
            x.storeIdx16(RBX, RAX, 1, RCX, offSsh);
            x.storeIdx16(RBX, RAX, 1, R14, offSsl);
            x.or32Imm(R14, SR_LF);
            if (addr + 2u < 512u) slotFixups.push_back({ x.jmp32(), uint16_t(addr + 2u) });
            if (addr + 2u >= 512u) {
                x.storeImm16(RBX, offPc, uint16_t(addr + 2u));
                exitFlushFixups.push_back({ x.jmp32() });
            }
            ++addr;
            continue;
        }
        if (k == OP_MOVEC_IMM && d.f0 <= 0x27u) {
            const uint8_t r = uint8_t(d.f0 & 7u);
            const uint16_t val = d.f1;
            if ((jitStaticMMask_ & uint8_t(1u << r)) != 0u) {
                if (val != jitStaticM_[r]) {
                    x.movImm32(RAX, addr);
                    sharedColdFixups.push_back({ x.jmp32() });
                    ++addr;
                    continue;
                }
                emitDoCheckIfLa(addr);
                ++addr;
                continue;
            }
            x.storeImm16(RBX, offOf(&m_[r]), val);
            if (val >= 1u && val <= 0x7FFFu) {
                const int32_t modSize = int32_t(val) + 1;
                uint32_t p2 = 1u;
                while (p2 < uint32_t(modSize)) p2 <<= 1;
                x.storeImm16(RBX, offMMask + int32_t(r) * 2, uint16_t(~(p2 - 1u)));
                x.storeImm32(RBX, offMSize + int32_t(r) * 4, uint32_t(modSize));
                x.and8MemImm(RBX, offOf(&linearMask_), uint8_t(~(1u << r)));
            }
            if (val == 0u || val > 0x7FFFu) {
                x.storeImm16(RBX, offMMask + int32_t(r) * 2, 0u);
                x.storeImm32(RBX, offMSize + int32_t(r) * 4, 65536u);
                x.or8MemImm(RBX, offOf(&linearMask_), uint8_t(1u << r));
            }
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_MOVEC_AA_M) {
            const int32_t aaDisp = ((d.f2 & 2u) ? kYDisp : 0) + int32_t(d.f1) * 4;
            if ((d.f2 & 1u) == 0u) {
                x.load16z(RAX, RBX, offOf(&m_[d.f0]));
                x.store32(RDI, aaDisp, RAX);
            }
            if ((d.f2 & 1u) != 0u) {
                x.store64(RSP, 48, R11);
                x.store32(RSP, 56, R10);
                x.load32(RAX, RDI, aaDisp);
#if defined(_WIN32)
                x.mov64(RCX, RBX);
                x.movImm32(RDX, d.f0);
                x.mov32(R8, RAX);
#else
                x.store64(RSP, 72, RSI);
                x.mov64(RDI, RBX);
                x.movImm32(RSI, d.f0);
                x.mov32(RDX, RAX);
#endif
                x.movImm64(RAX, reinterpret_cast<uint64_t>(&Dsp56002::jitSetM));
                x.callReg(RAX);
                x.load64(R11, RSP, 48);
                x.load32(R10, RSP, 56);
#if !defined(_WIN32)
                x.load64(RDI, RBX, offXPtr);
                x.load64(RSI, RSP, 72);
#endif
            }
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_REP_IMM && !canBeLa[addr] && addr + 2u < 512u && !canBeLa[addr + 1u]
            && (pPtr_[addr + 1u] & 0xFFFFC0u) == 0x018040u) {
            const uint16_t cnt = uint16_t(d.f1) | (uint16_t(d.f2) << 8);
            const uint32_t iters = (cnt == 0u) ? 65536u : uint32_t(cnt);
            const uint32_t nextOp = pPtr_[addr + 1u] & 0xFFFFFFu;
            const uint8_t dj = uint8_t((nextOp >> 4) & 3u);
            const uint8_t xyIdx = uint8_t(((dj & 1u) << 1) | (dj >> 1));
            const Reg acc = (nextOp & 0x08u) ? R13 : R12;
            emitReadXySext64(xyIdx, RCX);
            x.shl64(RCX, 24);
            x.mov32(RDX, R14);
            x.and32Imm(RDX, 1u);
            x.movImm32(R8, iters);
            const size_t loopTop = x.pos;
            x.mov64(RAX, acc);
            x.xor64(RAX, RCX);
            x.add64(acc, acc);
            x.or64(acc, RDX);
            x.shl64(acc, 8);
            x.sar64(acc, 8);
            x.test64(RAX, RAX);
            const size_t jDiff = x.jcc8(CC_S);
            x.sub64(acc, RCX);
            const size_t jJoined = x.jmp8();
            x.patchRel8(jDiff, x.pos);
            x.add64(acc, RCX);
            x.patchRel8(jJoined, x.pos);
            x.shl64(acc, 8);
            x.sar64(acc, 8);
            x.setcc(CC_NS, RDX);
            x.dec32(R8);
            const size_t jMore = x.jcc8(CC_NE);
            x.patchRel8(jMore, loopTop);
            x.and32Imm(R14, uint32_t(~SR_C) & 0xFFFFu);
            x.or32(R14, RDX);
            x.u8(0x81u); x.emitMem(5, RSP, 32); x.u32(iters);
            slotFixups.push_back({ x.jmp32(), uint16_t(addr + 2u) });
            ++addr;
            continue;
        }
        if (k == OP_BTST_AA) {
            const int32_t aaDisp = (d.f2 ? kYDisp : 0) + int32_t(d.f0) * 4;
            const uint32_t mask = 1u << d.f1;
            x.load32(RCX, RDI, aaDisp);
            x.and32Imm(R14, uint32_t(~SR_C) & 0xFFFFu);
            x.mov32(RAX, R14);
            x.or32Imm(RAX, SR_C);
            x.test32Imm(RCX, mask);
            x.cmov32(CC_NE, R14, RAX);
            if (d.f3 != 3u) {
                if (d.f3 == 0u) x.and32Imm(RCX, (~mask) & 0x00FFFFFFu);
                if (d.f3 == 1u) x.or32Imm(RCX, mask & 0x00FFFFFFu);
                if (d.f3 == 2u) x.xor32Imm(RCX, mask & 0x00FFFFFFu);
                x.store32(RDI, aaDisp, RCX);
            }
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }
        if (k == OP_JBIT_REG && !canBeLa[addr] && addr + 1u < 512u) {
            const uint16_t tgt = uint16_t(pPtr_[addr + 1u] & 0xFFFFu);
            emitRdReg5(d.f0, R8);
            x.test32Imm(R8, 1u << d.f1);
            const Cc takeCc = (d.f2 != 0u) ? CC_NE : CC_E;
            if (tgt < 512u) slotFixups.push_back({ x.jcc32(takeCc), tgt });
            if (tgt >= 512u) {
                const size_t jNo = x.jcc8(Cc(uint8_t(takeCc) ^ 1u));
                x.storeImm16(RBX, offPc, tgt);
                exitFlushFixups.push_back({ x.jmp32() });
                x.patchRel8(jNo, x.pos);
            }
            if (addr + 2u < 512u) slotFixups.push_back({ x.jmp32(), uint16_t(addr + 2u) });
            if (addr + 2u >= 512u) {
                x.storeImm16(RBX, offPc, uint16_t(addr + 2u));
                exitFlushFixups.push_back({ x.jmp32() });
            }
            ++addr;
            continue;
        }
        if (k == OP_ANDI_ORI && d.f0 != 0u) {
            if (d.f2 == 0u && d.f0 == 1u) x.and32Imm(R14, 0xFF00u | uint32_t(d.f1));
            if (d.f2 == 0u && d.f0 == 2u) x.and8MemImm(RBX, offOmr, d.f1);
            if (d.f2 != 0u && d.f0 == 1u) x.or32Imm(R14, uint32_t(d.f1));
            if (d.f2 != 0u && d.f0 == 2u) x.or8MemImm(RBX, offOmr, d.f1);
            emitDoCheckIfLa(addr);
            ++addr;
            continue;
        }

        x.movImm32(RAX, addr);
        sharedColdFixups.push_back({ x.jmp32() });
        ++addr;
    }

    // Fallthrough past slot 511 -> PC = 512
    x.storeImm16(RBX, offPc, 512u);
    exitFlushFixups.push_back({ x.jmp32() });

    // Cold step-limit exit stubs (keep hot L1 I-cache completely free of exit stores)
    size_t si = 0;
    while (si < stepExitStubs.size()) {
        x.patchRel32(stepExitStubs[si].jlPatch, x.pos);
        x.u8(0x81u); x.emitMem(0, RSP, 32); x.u32(stepExitStubs[si].blkLen);
        x.storeImm16(RBX, offPc, stepExitStubs[si].slotPc);
        exitFlushFixups.push_back({ x.jmp32() });
        ++si;
    }

    // Cold peripheral X-memory read stubs
    size_t pri = 0;
    while (pri < periphRdStubs.size()) {
        const auto& st = periphRdStubs[pri];
        x.patchRel32(st.jaePatch, x.pos);
        x.push(R8); x.push(R9); x.push(R10); x.push(R11);
        x.sub64Imm8(RSP, 32);
#if defined(_WIN32)
        x.mov64(RCX, RBX);
        x.mov32(RDX, st.addrReg);
#else
        x.store64(RSP, 0, RSI);
        x.mov64(RDI, RBX);
        x.mov32(RSI, st.addrReg);
#endif
        x.movImm64(RAX, reinterpret_cast<uint64_t>(&Dsp56002::jitReadPeriphX));
        x.callReg(RAX);
#if !defined(_WIN32)
        x.load64(RDI, RBX, offXPtr);
        x.load64(RSI, RSP, 0);
#endif
        x.add64Imm8(RSP, 32);
        x.pop(R11); x.pop(R10); x.pop(R9); x.pop(R8);
        x.mov32(st.dstReg, RAX);
        const size_t jBack = x.jmp32();
        x.patchRel32(jBack, st.resumePos);
        ++pri;
    }

    // Cold peripheral X-memory write stubs
    size_t pwi = 0;
    while (pwi < periphWrStubs.size()) {
        const auto& st = periphWrStubs[pwi];
        x.patchRel32(st.jaePatch, x.pos);
        x.push(R8); x.push(R9); x.push(R10); x.push(R11);
        x.sub64Imm8(RSP, 32);
#if defined(_WIN32)
        if (st.valReg != R8) x.mov32(R8, st.valReg);
        x.mov32(RDX, st.addrReg);
        x.mov64(RCX, RBX);
#else
        x.store64(RSP, 0, RSI);
        x.mov32(RDX, st.valReg);
        x.mov32(RSI, st.addrReg);
        x.mov64(RDI, RBX);
#endif
        x.movImm64(RAX, reinterpret_cast<uint64_t>(&Dsp56002::jitWritePeriphX));
        x.callReg(RAX);
#if !defined(_WIN32)
        x.load64(RDI, RBX, offXPtr);
        x.load64(RSI, RSP, 0);
#endif
        x.add64Imm8(RSP, 32);
        x.pop(R11); x.pop(R10); x.pop(R9); x.pop(R8);
        if (st.checkSsi) {
            x.cmp8MemImm(RBX, offSsiTxWritten, 0u);
            const size_t jNoSsi = x.jcc8(CC_E);
            if (st.tailUnused > 0u) {
                x.u8(0x81u); x.emitMem(0, RSP, 32); x.u32(st.tailUnused);
            }
            x.storeImm16(RBX, offPc, st.nextPc);
            coldSsiFixups.push_back({ x.jmp32() });
            x.patchRel8(jNoSsi, x.pos);
        }
        const size_t jBack = x.jmp32();
        x.patchRel32(jBack, st.resumePos);
        ++pwi;
    }

    if (x.overflow) {
#if !defined(_WIN32)
#if defined(__APPLE__)
        if (jitIsMapJit_) pthread_jit_write_protect_np(1);
#endif
        if (!jitIsMapJit_) mprotect(jitBuf_, kJitCap, PROT_READ | PROT_EXEC);
#endif
        jitFn_ = nullptr;
        return;
    }

    size_t fi = 0;
    while (fi < slotFixups.size()) {
        const size_t tgtOff = size_t(static_cast<uint8_t*>(jitSlots_[slotFixups[fi].targetSlot]) - x.buf);
        x.patchRel32(slotFixups[fi].patchPos, tgtOff);
        ++fi;
    }
    size_t ei = 0;
    while (ei < exitFlushFixups.size()) {
        x.patchRel32(exitFlushFixups[ei].patchPos, posExitFlush);
        ++ei;
    }
    size_t ci = 0;
    while (ci < coldSsiFixups.size()) {
        x.patchRel32(coldSsiFixups[ci].patchPos, posColdSsiExit);
        ++ci;
    }
    size_t sci = 0;
    while (sci < sharedColdFixups.size()) {
        x.patchRel32(sharedColdFixups[sci].patchPos, posSharedCold);
        ++sci;
    }
    size_t di = 0;
    while (di < dispatchPcFixups.size()) {
        x.patchRel32(dispatchPcFixups[di].patchPos, posDispatchPc);
        ++di;
    }

#if defined(_WIN32)
    FlushInstructionCache(GetCurrentProcess(), jitBuf_, x.pos);
#else
#if defined(__APPLE__)
    if (jitIsMapJit_) {
        pthread_jit_write_protect_np(1);
        sys_icache_invalidate(jitBuf_, x.pos);
    }
#endif
    if (!jitIsMapJit_ && mprotect(jitBuf_, kJitCap, PROT_READ | PROT_EXEC) != 0) {
        jitFn_ = nullptr;
        return;
    }
#endif
    jitFn_ = reinterpret_cast<int (*)(Dsp56002*, JitBatchArgs*)>(jitBuf_);
#endif
}

bool Dsp56002::runHalfSampleBatch(int maxHalfSteps, const int32_t* rxIn, int32_t* txOut, int numHalfSamples) {
    if (txOut == nullptr || numHalfSamples <= 0) return false;
    if (!running_) {
        std::memset(txOut, 0, sizeof(int32_t) * size_t(numHalfSamples));
        return false;
    }
    if (!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u)) {
        serviceHostCommand();
    }
    if (rxIn != nullptr) setSsiRx(rxIn[0]);
    setSsiTxReady(true);
    ssiTxWritten_ = false;

#if defined(NL1_DSP_JIT_X64)
    JitBatchArgs args{ rxIn, txOut, maxHalfSteps, numHalfSamples, 0, 0, maxHalfSteps, 0 };
    while (args.done < args.count) {
        if (!repActive_ && (cvr_ & 0x80u) && (hcr_ & 0x04u)) {
            serviceHostCommand();
        }
        const bool jitReady = handlersBound_ && jitFn_ != nullptr
            && args.curRemaining >= 32 && !repActive_ && pc_ < 512u && jitBlockHead_[pc_] != 0u
            && !((sr_ & SR_LF) != 0u && la_ < 512u && !jitLa_[la_])
            && !(((sr_ & (SR_S0 | SR_S1)) != 0u) && jitNoScaling_);
        if (jitReady) {
            args.ssiEmitted = 0;
            jitFn_(this, &args);
            if (args.done >= args.count) {
                totalInstructions_ += uint64_t(args.totalSteps);
                return true;
            }
            if (args.ssiEmitted != 0) {
                if (rxIn != nullptr) setSsiRx(rxIn[args.done]);
                setSsiTxReady(true);
                ssiTxWritten_ = false;
                args.curRemaining = maxHalfSteps;
                continue;
            }
        }
        totalInstructions_ += uint64_t(args.totalSteps);
        args.totalSteps = 0;
        txOut[args.done] = 0;
        runUntilSsiTx(args.curRemaining, txOut[args.done]);
        ++args.done;
        if (args.done < args.count) {
            if (rxIn != nullptr) setSsiRx(rxIn[args.done]);
            setSsiTxReady(true);
            ssiTxWritten_ = false;
            args.curRemaining = maxHalfSteps;
        }
    }
    return true;
#else
    int i = 0;
    while (i < numHalfSamples) {
        if (i > 0) {
            if (rxIn != nullptr) setSsiRx(rxIn[i]);
            setSsiTxReady(true);
            ssiTxWritten_ = false;
        }
        txOut[i] = 0;
        runUntilSsiTx(maxHalfSteps, txOut[i]);
        ++i;
    }
    return true;
#endif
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
        &&L_OP_MOVEC_AA_M,
        &&L_OP_ANDI_ORI,
        &&L_OP_BTST_AA,
        &&L_OP_JBIT_REG
    };
    static_assert(sizeof(kDispatch) / sizeof(kDispatch[0]) == OP_COUNT, "kDispatch must match OpKind");
    auto bindHandlers = [&]() __attribute__((noinline, cold)) {
        constexpr uint8_t kLiveC   = 0x01u;
        constexpr uint8_t kLiveNzv = 0x02u;
        constexpr uint8_t kLiveUe  = 0x04u;
        constexpr uint8_t kLiveAll = kLiveC | kLiveNzv | kLiveUe;
        static constexpr uint8_t kCondLive[8] = {
            kLiveC, kLiveNzv, kLiveNzv, kLiveNzv,
            uint8_t(kLiveNzv | kLiveUe), kLiveUe, 0u, kLiveNzv
        };

        bool canBeLa[512]{};
        bool skipExt[512]{};
        uint16_t loopStart[512];
        int li = 0;
        while (li < 512) {
            loopStart[li] = 0xFFFFu;
            ++li;
        }
        int scan = 0;
        while (scan < 511) {
            if (!skipExt[scan]) {
                const uint32_t raw = p[scan] & 0xFFFFFFu;
                const OpKind k = dec_[scan].kind;
                if ((raw & 0xFF0000u) == 0x060000u
                    && (raw & 0xFF00F0u) != 0x0600A0u
                    && (raw & 0xFFC0FFu) != 0x06C020u
                    && (raw & 0xFE00E0u) != 0x060020u) {
                    const uint16_t endAddr = uint16_t(p[scan + 1] & 0xFFFFu);
                    if (endAddr < 512u) {
                        canBeLa[endAddr] = true;
                        const bool uniqueDo = (k == OP_DO_IMM) && (scan + 2 < 512) && (loopStart[endAddr] == 0xFFFFu);
                        loopStart[endAddr] = uniqueDo ? uint16_t(scan + 2) : 0xFFFEu;
                    }
                }
                if (k == OP_SXY_EXT || k == OP_JBIT_SSI_SR || k == OP_DO_IMM || k == OP_JBIT_REG) {
                    skipExt[scan + 1] = true;
                }
            }
            ++scan;
        }
        if ((sr_ & SR_LF) != 0u && la_ < 512u) {
            canBeLa[la_] = true;
            if (loopStart[la_] != ssh_[sp_]) loopStart[la_] = 0xFFFEu;
        }

        int initSlot = 0;
        while (initSlot < 512) {
            dec_[initSlot].handler = kDispatch[dec_[initSlot].kind];
            dec_[initSlot].needCcr = 3u;
            ++initSlot;
        }

        uint8_t curLiveIn[512]{};
        bool changed = true;
        int pass = 0;
        while (changed && pass < 24) {
            changed = false;
            ++pass;
            int i = 512;
            while (i > 0) {
                --i;
                if (skipExt[i]) {
                    if (curLiveIn[i] != kLiveAll) {
                        curLiveIn[i] = kLiveAll;
                        changed = true;
                    }
                    continue;
                }
                uint8_t liveOut = (i + 1 < 512) ? curLiveIn[i + 1] : kLiveAll;
                if (canBeLa[i]) {
                    const uint16_t ls = loopStart[i];
                    liveOut = uint8_t(liveOut | ((ls < 512u) ? curLiveIn[ls] : kLiveAll));
                }
                const OpKind k = dec_[i].kind;
                uint8_t newIn = kLiveAll;
                bool handled = false;
                if (!handled && k == OP_JMP_IMM12 && !canBeLa[i]) {
                    const uint16_t tgt = uint16_t(dec_[i].f1) | (uint16_t(dec_[i].f2) << 8);
                    newIn = (tgt < 512u) ? curLiveIn[tgt] : kLiveAll;
                    handled = true;
                }
                if (!handled && k == OP_JCC_IMM12 && !canBeLa[i]) {
                    const uint16_t tgt = uint16_t(dec_[i].f1) | (uint16_t(dec_[i].f2) << 8);
                    const uint8_t tLive = (tgt < 512u) ? curLiveIn[tgt] : kLiveAll;
                    newIn = uint8_t(liveOut | tLive | kCondLive[dec_[i].f0 & 7u]);
                    handled = true;
                }
                if (!handled && (k == OP_JBIT_SSI_SR || k == OP_JBIT_REG) && !canBeLa[i] && i + 1 < 512) {
                    const uint16_t tgt = uint16_t(p[i + 1] & 0xFFFFu);
                    const uint8_t tLive = (tgt < 512u) ? curLiveIn[tgt] : kLiveAll;
                    const uint8_t fLive = (i + 2 < 512) ? curLiveIn[i + 2] : kLiveAll;
                    newIn = uint8_t(fLive | tLive);
                    handled = true;
                }
                if (!handled && k == OP_DO_IMM && !canBeLa[i] && i + 2 < 512) {
                    newIn = curLiveIn[i + 2];
                    handled = true;
                }
                if (!handled && (k == OP_MOVEP_SSI_TX || k == OP_MOVEP_SSI_RX
                              || k == OP_MOVEC_AA_M || (k == OP_MOVEC_IMM && dec_[i].f0 <= 0x27u)
                              || (k == OP_ANDI_ORI && dec_[i].f0 == 2u))) {
                    newIn = liveOut;
                    handled = true;
                }
                if (!handled && k == OP_BTST_AA) {
                    newIn = uint8_t(liveOut & ~kLiveC);
                    handled = true;
                }
                if (!handled && k == OP_TCC) {
                    newIn = uint8_t(liveOut | kCondLive[dec_[i].f0 & 7u]);
                    handled = true;
                }
                const bool isParallel = (k == OP_NOP) || (k >= OP_ALU_ONLY && k <= OP_SXY_EXT);
                if (!handled && isParallel) {
                    if (k == OP_SXY_EXT) {
                        liveOut = (!canBeLa[i] && i + 2 < 512) ? curLiveIn[i + 2] : kLiveAll;
                    }
                    const uint8_t b = dec_[i].alu;
                    if (b == 0u) {
                        newIn = liveOut;
                        handled = true;
                    }
                    const uint8_t needBasic = uint8_t(((liveOut & kLiveNzv) ? 1u : 0u) | ((liveOut & kLiveUe) ? 2u : 0u));
                    const uint8_t needFull = uint8_t(((liveOut & (kLiveC | kLiveNzv)) ? 1u : 0u) | ((liveOut & kLiveUe) ? 2u : 0u));
                    if (!handled && (b & 0x80u) != 0u) {
                        dec_[i].needCcr = needBasic;
                        newIn = uint8_t(liveOut & ~(kLiveNzv | kLiveUe));
                        handled = true;
                    }
                    if (!handled && (b & 0x40u) != 0u) {
                        const uint8_t op3 = uint8_t(b & 7u);
                        if (op3 == 1u) {
                            newIn = liveOut;
                            handled = true;
                        }
                        if (op3 == 0u || op3 == 4u || op3 == 5u || op3 == 7u) {
                            dec_[i].needCcr = needFull;
                            newIn = 0u;
                            handled = true;
                        }
                    }
                    if (!handled && (b & 0xC0u) == 0u) {
                        const uint8_t op6 = uint8_t(b & 0x37u);
                        if (op6 == 0x01u) {
                            newIn = liveOut;
                            handled = true;
                        }
                        if (op6 == 0x03u || op6 == 0x11u || op6 == 0x13u || op6 == 0x26u) {
                            dec_[i].needCcr = needBasic;
                            newIn = uint8_t(liveOut & ~(kLiveNzv | kLiveUe));
                            handled = true;
                        }
                        if (op6 == 0x02u || op6 == 0x05u || op6 == 0x06u || op6 == 0x07u
                            || op6 == 0x10u || op6 == 0x12u || op6 == 0x14u || op6 == 0x16u
                            || op6 == 0x20u || op6 == 0x22u || op6 == 0x24u
                            || op6 == 0x30u || op6 == 0x32u || op6 == 0x34u || op6 == 0x36u) {
                            dec_[i].needCcr = needFull;
                            newIn = 0u;
                            handled = true;
                        }
                        if (op6 == 0x21u || op6 == 0x25u || op6 == 0x31u || op6 == 0x35u) {
                            dec_[i].needCcr = needFull;
                            newIn = kLiveC;
                            handled = true;
                        }
                    }
                }
                if (newIn != curLiveIn[i]) {
                    curLiveIn[i] = newIn;
                    changed = true;
                }
            }
        }
        if (changed) {
            int k = 0;
            while (k < 512) {
                dec_[k].needCcr = 3u;
                curLiveIn[k] = kLiveAll;
                ++k;
            }
        }
        compileJit(canBeLa, curLiveIn);
        handlersBound_ = true;
    };
    if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();

    const bool forceCcr = NL1_UNLIKELY(maxSteps < 32);
#if defined(NL1_DSP_JIT_X64)
    if (!forceCcr) {
        JitBatchArgs args{ nullptr, &outSample24, maxSteps, 1, 0, 0, maxSteps, 0 };
        while (jitFn_ != nullptr && args.curRemaining >= 32 && !repActive_ && pc_ < 512u && jitBlockHead_[pc_] != 0u) {
            if (NL1_UNLIKELY(((sr_ & SR_LF) != 0u && la_ < 512u && !jitLa_[la_])
                             || (((sr_ & (SR_S0 | SR_S1)) != 0u) && jitNoScaling_))) {
                bindHandlers();
                if (jitFn_ == nullptr || jitBlockHead_[pc_] == 0u) break;
            }
            args.ssiEmitted = 0;
            jitFn_(this, &args);
            steps = args.totalSteps;
            if (args.ssiEmitted != 0) {
                totalInstructions_ += uint64_t(steps);
                return true;
            }
            if (steps >= maxSteps) {
                totalInstructions_ += uint64_t(steps);
                outSample24 = 0;
                return false;
            }
            if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();
        }
    }
#endif
    const DecodedOp* __restrict const decBase = dec_;
    uint16_t* __restrict const rP = r_;
    uint16_t* __restrict const nP = n_;
    const uint16_t* __restrict const mMaskP = mMask_;
    const int32_t* __restrict const mSizeP = mSize_;
    uint32_t* __restrict const xyP = xy_;
    uint32_t rPc = pc_;
    int64_t rA = a_;
    int64_t rB = b_;
    uint16_t rSr = sr_;
    uint32_t laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    uint32_t segStartPc = rPc;
    uint32_t stopPc = rPc;
    const DecodedOp* dp = nullptr;

    auto flushRegs = [&]() __attribute__((always_inline)) {
        pc_ = uint16_t(rPc); a_ = rA; b_ = rB; sr_ = rSr;
    };
    auto reloadRegs = [&]() __attribute__((always_inline)) {
        rPc = pc_; rA = a_; rB = b_; rSr = sr_;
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
        const uint16_t base = uint16_t(addr & mMaskP[r]);
        const int32_t modSize = mSizeP[r];
        int32_t off = int32_t(addr - base);
        if (mode == 3u) {
            off += 1;
            if (off >= modSize) off -= modSize;
            rP[r] = uint16_t(base + off);
            return addr;
        }
        if (mode == 2u) {
            off -= 1;
            if (off < 0) off += modSize;
            if (NL1_UNLIKELY(off >= modSize)) off -= modSize;
            rP[r] = uint16_t(base + off);
            return addr;
        }
        if (mode == 7u) {
            off -= 1;
            if (off < 0) off += modSize;
            if (NL1_UNLIKELY(off >= modSize)) off -= modSize;
            const uint16_t na = uint16_t(base + off);
            rP[r] = na;
            return na;
        }
        const int32_t delta = (mode == 0u) ? -int32_t(int16_t(nP[r])) : int32_t(int16_t(nP[r]));
        off += delta;
        if (off >= modSize) {
            off -= modSize;
            if (NL1_UNLIKELY(off >= modSize)) off %= modSize;
        }
        if (off < 0) {
            off += modSize;
            if (NL1_UNLIKELY(off < 0)) off = ((off % modSize) + modSize) % modSize;
        }
        const uint16_t res = uint16_t(base + off);
        if (mode != 5u) rP[r] = res;
        return (mode == 5u) ? res : addr;
    };
    auto dualEaFast = [&](uint8_t mmrrr) __attribute__((always_inline)) -> uint16_t {
        const uint8_t mm = uint8_t(mmrrr >> 3);
        const uint8_t r = uint8_t(mmrrr & 7u);
        const uint16_t addr = rP[r];
        if (mm == 0u) return addr;
        const uint16_t base = uint16_t(addr & mMaskP[r]);
        const int32_t modSize = mSizeP[r];
        int32_t off = int32_t(addr - base);
        if (mm == 3u) {
            off += 1;
            if (off >= modSize) off -= modSize;
            rP[r] = uint16_t(base + off);
            return addr;
        }
        if (mm == 2u) {
            off -= 1;
            if (off < 0) off += modSize;
            if (NL1_UNLIKELY(off >= modSize)) off -= modSize;
            rP[r] = uint16_t(base + off);
            return addr;
        }
        off += int32_t(int16_t(nP[r]));
        if (off >= modSize) {
            off -= modSize;
            if (NL1_UNLIKELY(off >= modSize)) off %= modSize;
        }
        if (off < 0) {
            off += modSize;
            if (NL1_UNLIKELY(off < 0)) off = ((off % modSize) + modSize) % modSize;
        }
        rP[r] = uint16_t(base + off);
        return addr;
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
        if (d.needCcr != 0 || forceCcr) {
            ccrBasic(res);
            if (NL1_UNLIKELY(raw != res)) rSr |= SR_V | SR_L;
        } else if (NL1_UNLIKELY(raw != res)) {
            rSr |= SR_L;
        }
    };
    auto aluRun = [&](const DecodedOp& d, int64_t& outVal, bool& hasDst, bool& dstIsB) __attribute__((always_inline)) {
        const uint8_t b = d.alu;
        if (b & 0x80u) { hasDst = true; mpyRun(d, outVal, dstIsB); return; }
        const bool doCcr = (d.needCcr != 0) || forceCcr;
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
        NL1_NEXT();
    }
    steps += int(rPc - segStartPc);
    flushRegs();
    writeReg6(d.f0, d.f1);
    reloadRegs();
    laStop = (rSr & SR_LF) ? uint32_t(la_) : 0x10000u;
    if (d.f0 == 0x3Eu) invalidateJitBindings();
    if (NL1_UNLIKELY(!handlersBound_)) bindHandlers();
    if (NL1_UNLIKELY(rPc - 1u == laStop)) goto L_DO_END;
    if (NL1_UNLIKELY(steps >= maxSteps)) goto L_EXIT;
    syncSeg();
    NL1_NEXT();
}

L_OP_MOVEC_AA_M: {
    const DecodedOp& d = *dp;
    uint32_t& cell = (d.f2 & 2u) ? yMem[d.f1] : xMem[d.f1];
    if ((d.f2 & 1u) == 0u) cell = m_[d.f0];
    if ((d.f2 & 1u) != 0u) setM(d.f0, uint16_t(cell));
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
    uint32_t& cell = dp->f2 ? yMem[dp->f0] : xMem[dp->f0];
    const uint32_t mask = 1u << dp->f1;
    const uint32_t v = cell;
    rSr = uint16_t(rSr & ~SR_C);
    if (v & mask) rSr |= SR_C;
    if (dp->f3 != 3u) {
        uint32_t nv = v ^ mask;
        if (dp->f3 == 0u) nv = v & ~mask;
        if (dp->f3 == 1u) nv = v | mask;
        cell = nv & 0xFFFFFFu;
    }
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
