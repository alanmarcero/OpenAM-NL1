#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#if defined(__clang__) && (defined(__x86_64__) || defined(_M_X64) || defined(__aarch64__) || defined(_M_ARM64)) && defined(__has_attribute)
#if __has_attribute(preserve_most)
#define NL1_COLD_ABI __attribute__((noinline, cold, preserve_most))
#endif
#endif
#ifndef NL1_COLD_ABI
#if defined(__GNUC__) || defined(__clang__)
#define NL1_COLD_ABI __attribute__((noinline, cold))
#else
#define NL1_COLD_ABI
#endif
#endif

namespace nl1 {

// Motorola DSP56002 24-bit Fixed-Point Digital Signal Processor Emulator
// Clean-room implementation of the DSP56002 core, 56-bit A/B accumulators with
// exact fractional MAC/MPY/DIV and hardware limiting, modulo AGU (R0-R7/N0-N7/M0-M7),
// hardware DO/REP loop stack, parallel X/Y/L/R moves, MOVEM self-modifying P-RAM,
// HI08 Host Interface (Host Boot Mode 2 + Fast/Long Host Command interrupts),
// SSI audio interface, and SCI transmitter.
class Dsp56002 {
public:
    static constexpr uint32_t kMemSize = 65536; // 64K x 24-bit X, Y, P address space

    // SR (Status Register) bits: [15:8]=MR, [7:0]=CCR
    static constexpr uint16_t SR_C  = 0x0001; // Carry
    static constexpr uint16_t SR_V  = 0x0002; // Overflow
    static constexpr uint16_t SR_Z  = 0x0004; // Zero
    static constexpr uint16_t SR_N  = 0x0008; // Negative
    static constexpr uint16_t SR_U  = 0x0010; // Unnormalized
    static constexpr uint16_t SR_E  = 0x0020; // Extension
    static constexpr uint16_t SR_L  = 0x0040; // Limit (sticky)
    static constexpr uint16_t SR_S  = 0x0080; // Scaling
    static constexpr uint16_t SR_I0 = 0x0100; // Interrupt mask bit 0
    static constexpr uint16_t SR_I1 = 0x0200; // Interrupt mask bit 1
    static constexpr uint16_t SR_S0 = 0x0400; // Scaling mode 0
    static constexpr uint16_t SR_S1 = 0x0800; // Scaling mode 1
    static constexpr uint16_t SR_LF = 0x8000; // Loop flag

    Dsp56002();
    ~Dsp56002();
    Dsp56002(const Dsp56002& other);
    Dsp56002& operator=(const Dsp56002& other);

    // Hardware reset into Host Boot Mode 2 (MODA=0, MODB=1)
    void reset();

    // Host Interface HI08 (MC68331 bus offsets 0..7)
    uint8_t hostRead(uint8_t reg);
    void    hostWrite(uint8_t reg, uint8_t val);

    // Execute a single DSP56002 instruction (including servicing pending Host Command).
    // Returns approximate instruction cycles consumed.
    int step();

    // Run until either SSI TX is written or maxSteps instructions have executed.
    // Returns true if an SSI TX sample was emitted.
    bool runUntilSsiTx(int maxSteps, int32_t& outSample24);
    bool runHalfSampleBatch(int maxHalfSteps, const int32_t* rxIn, int32_t* txOut, int numHalfSamples);
    void setJitDonor(Dsp56002* donor) noexcept;

    // SSI interface (for DSP-to-DSP daisy chain and Stereo DAC)
    void setSsiRx(int32_t sample24);
    void setSsiTxReady(bool ready = true);
    bool hasSsiTx() const { return ssiTxWritten_; }
    int32_t consumeSsiTx();

    // Status & diagnostics
    bool isRunning() const { return running_; }
    bool isBootMode() const { return bootMode_; }
    uint16_t bootWordCount() const { return bootAddr_; }
    uint16_t getPC() const { return pc_; }
    uint32_t getUnknownOpCount() const { return unknownOpCount_; }
    uint32_t getLastUnknownOp() const { return lastUnknownOp_; }
    uint16_t getLastUnknownPc() const { return lastUnknownPc_; }
    uint64_t getTotalInstructions() const { return totalInstructions_; }
    uint64_t getHostCmdCount() const { return hostCmdCount_; }

    // Memory inspection (for tests / PCMCIA / external SRAM backing)
    uint32_t readX(uint16_t addr) const { return xPtr_[addr] & 0xFFFFFFu; }
    uint32_t readY(uint16_t addr) const { return yPtr_[addr] & 0xFFFFFFu; }
    uint32_t readP(uint16_t addr) const { return pMem_[addr] & 0xFFFFFFu; }
    void writeX(uint16_t addr, uint32_t v) { xPtr_[addr] = v & 0xFFFFFFu; }
    void writeY(uint16_t addr, uint32_t v) { yPtr_[addr] = v & 0xFFFFFFu; }
    void writeP(uint16_t addr, uint32_t v) {
        uint32_t w = v & 0xFFFFFFu;
        pMem_[addr] = w;
        idleHoldoff_ = kIdleVerifySamples;
        if (addr < 512u) decodeSlot(addr, w);
    }

    static constexpr uint32_t kIdleVerifySamples = 512u;
    bool hasActiveVoices() const noexcept {
        const uint32_t* x = xPtr_;
        const uint32_t* y = yPtr_;
        return ((x[0x15] | y[0x15] | x[0x2B] | y[0x2B] | x[0x41] | y[0x41] | x[0x57] | y[0x57]) & 0xFFFFFFu) != 0u;
    }
    bool canSkipWhenIdle() const noexcept {
        return running_ && !repActive_ && ((cvr_ & 0x80u) == 0u) && !hasActiveVoices();
    }
    uint32_t idleHoldoffSamples() const noexcept { return idleHoldoff_; }
    void resetIdleHoldoff() noexcept { idleHoldoff_ = kIdleVerifySamples; }
    void decrementIdleHoldoff() noexcept { if (idleHoldoff_ > 0u) --idleHoldoff_; }

    // Public registers for unit testing & inspection
    int64_t a_ = 0; // 56-bit signed accumulator A
    int64_t b_ = 0; // 56-bit signed accumulator B
    union {
        struct { uint32_t x0_, x1_, y0_, y1_; };
        uint32_t xy_[4]{};
    };
    uint16_t r_[8]{};
    uint16_t n_[8]{};
    uint16_t m_[8]{};
    uint16_t mMask_[8]{};
    int32_t  mSize_[8]{};
    uint8_t  linearMask_ = 0xFFu;
    uint16_t pc_ = 0;
    uint16_t sr_ = 0x0300;
    uint8_t  omr_ = 0x02;
    uint16_t la_ = 0;
    uint16_t lc_ = 0;
    uint8_t  sp_ = 0;
    uint16_t ssh_[16]{};
    uint16_t ssl_[16]{};

private:
    std::vector<uint32_t> pMem_;
    std::vector<uint32_t> xyMem_;
    uint32_t* pPtr_ = nullptr;
    uint32_t* xPtr_ = nullptr;
    uint32_t* yPtr_ = nullptr;

    // Pre-decoded 512-word internal P-RAM fast-path cache (invalidated on any P-RAM write)
    enum OpKind : uint8_t {
        OP_GENERIC = 0,
        OP_NOP,
        OP_ALU_ONLY,
        OP_ALU_MPY,
        OP_MOVE_REG,
        OP_MOVE_IMM8,
        OP_SX_RD_NOP,
        OP_SX_RD_MPY,
        OP_SX_RD_ALU,
        OP_SX_WR_NOP,
        OP_SX_WR_ALU,
        OP_SY_RD_NOP,
        OP_SY_RD_MPY,
        OP_SY_RD_ALU,
        OP_SY_WR_NOP,
        OP_SY_WR_ALU,
        OP_L_RD,
        OP_L_WR,
        OP_DUAL_RR_MPY,
        OP_DUAL_RR_NOP,
        OP_DUAL_RR_ALU,
        OP_DUAL_RW_MPY,
        OP_DUAL_WR_MPY,
        OP_DUAL_XY,
        OP_MOVE_XR,
        OP_MOVE_RY,
        OP_R_UPDATE,
        OP_SXY_EXT,
        OP_TCC,
        OP_JMP_IMM12,
        OP_JCC_IMM12,
        OP_JSR_IMM12,
        OP_RTS,
        OP_MOVEP_SSI_TX,
        OP_MOVEP_SSI_RX,
        OP_JBIT_SSI_SR,
        OP_DO_IMM,
        OP_REP_IMM,
        OP_MOVEC_IMM,
        OP_MOVEC_AA_M,
        OP_ANDI_ORI,
        OP_BTST_AA,
        OP_JBIT_REG,
        OP_COUNT
    };
    struct DecodedOp {
        const void* handler = nullptr;
        OpKind   kind = OP_NOP;
        uint8_t  alu = 0;
        uint8_t  needCcr = 1;
        uint8_t  f0 = 0;
        uint8_t  f1 = 0;
        uint8_t  f2 = 0;
        uint8_t  f3 = 0;
        uint8_t  f4 = 0;
    };
    static_assert(sizeof(DecodedOp) == 16, "DecodedOp must be 16 bytes");
    struct JitBatchArgs {
        const int32_t* rxIn;
        int32_t* txOut;
        int32_t maxSteps;
        int32_t count;
        int32_t done;
        int32_t totalSteps;
        int32_t curRemaining;
        int32_t ssiEmitted;
    };
    DecodedOp dec_[512]{};
    bool handlersBound_ = false;
    static constexpr std::size_t kJitCap = 262144;
    void* jitBuf_ = nullptr;
    int (*jitFn_)(Dsp56002*, JitBatchArgs*) = nullptr;
    void* jitSlots_[512]{};
    bool jitLa_[512]{};
    uint8_t jitBlockHead_[512]{};
    uint16_t jitStaticM_[8]{};
    uint16_t jitStaticN_[8]{};
    uint16_t jitStaticBase_[8]{};
    uint8_t jitStaticMMask_ = 0u;
    uint8_t jitStaticNMask_ = 0u;
    uint8_t jitSafeXMask_ = 0u;
    uint8_t jitConstBaseMask_ = 0u;
    uint8_t jitEverMutatedM_ = 0u;
    uint8_t jitEverMutatedN_ = 0u;
    uint8_t jitEverUnsafeX_ = 0u;
    uint8_t jitEverVarBase_ = 0u;
    uint8_t jitMutCountM_[8]{};
    uint8_t jitMutCountN_[8]{};
    bool jitNoScaling_ = false;
    bool jitIsMapJit_ = false;
    Dsp56002* jitDonor_ = nullptr;
    Dsp56002* jitSharedFollower_ = nullptr;
    void invalidateJitBindings() noexcept;
    void decodeSlot(uint16_t addr, uint32_t op);
    void compileJit(const bool canBeLa[512], const uint8_t curLiveIn[512]);
    void freeJit() noexcept;
    void advanceDoEnd() noexcept;
    static uint32_t jitReadPeriphX(Dsp56002* self, uint32_t addr);
    static void jitWritePeriphX(Dsp56002* self, uint32_t addr, uint32_t val);
    static void jitSetM(Dsp56002* self, uint32_t r, uint32_t val);
    static int jitExecCold(Dsp56002* self, uint32_t pc);
    inline void execAluFast(uint8_t aluByte, int64_t& outVal, bool& hasDst, bool& dstIsB);
    NL1_COLD_ABI void execAluSlow(uint8_t aluByte, int64_t& outVal, bool& hasDst, bool& dstIsB);
    NL1_COLD_ABI void execInstructionSlow(uint32_t op);

    // Host Interface HI08 registers
    uint8_t icr_ = 0;
    uint8_t cvr_ = 0x12; // Reset default HV=$12, HC=0
    uint8_t ivr_ = 0x0F;
    uint8_t txH_ = 0, txM_ = 0, txL_ = 0;
    uint32_t hrx_ = 0;
    uint32_t htx_ = 0;
    bool hrdf_ = false; // Host Receive Data Full (host -> DSP)
    bool htde_ = true;  // Host Transmit Data Empty (DSP -> host)
    bool rxdf_ = false; // Receive Data Full (DSP -> host readable by host)
    bool txde_ = true;  // Transmit Data Empty (host -> DSP writable by host)
    uint32_t hcr_ = 0;  // DSP X:$FFE8 Host Control Register

    // Host Boot Mode 2 state
    bool bootMode_ = true;
    bool running_ = false;
    uint16_t bootAddr_ = 0;

    // SSI / SCI / Peripheral registers
    uint32_t pbc_ = 0;
    uint32_t pcc_ = 0;
    uint32_t pcddr_ = 0;
    uint32_t pcd_ = 0;
    uint32_t ssiCra_ = 0;
    uint32_t ssiCrb_ = 0;
    uint32_t sciScr_ = 0;
    uint32_t sciSccr_ = 0;
    uint32_t sciStx_ = 0;
    uint32_t pctl_ = 0;
    uint32_t bcr_ = 0;
    uint32_t ipr_ = 0;

    int32_t ssiRxData_ = 0;
    int32_t ssiTxData_ = 0;
    bool ssiRxFull_ = false;
    bool ssiTxEmpty_ = true;
    bool ssiTxWritten_ = false;

    // REP state
    bool repActive_ = false;
    uint16_t repCount_ = 0;
    uint16_t repPc_ = 0;

    // Diagnostics
    uint64_t totalInstructions_ = 0;
    uint64_t hostCmdCount_ = 0;
    uint32_t unknownOpCount_ = 0;
    uint32_t lastUnknownOp_ = 0;
    uint16_t lastUnknownPc_ = 0;
    uint32_t idleHoldoff_ = kIdleVerifySamples;

    // Helpers
    static inline int64_t sext56(int64_t v) { return (v << 8) >> 8; }
    static inline int32_t sext24(uint32_t v) { return int32_t(v << 8) >> 8; }
    static inline int32_t sext16(uint16_t v) { return int32_t(int16_t(v)); }

    inline uint32_t readAccum24Limited(int64_t acc);
    inline void writeAccum24(int64_t& acc, uint32_t v);
    inline void updateFlags(int64_t res, bool carry, bool ovf);
    inline void updateFlagsBasic(int64_t res);
    inline bool testCond(uint8_t cc) const;

    inline void stackPush(uint16_t h, uint16_t l) {
        sp_ = uint8_t((sp_ + 1) & 0x0Fu);
        ssh_[sp_] = h;
        ssl_[sp_] = l;
    }
    inline void stackPop(uint16_t& h, uint16_t& l) {
        h = ssh_[sp_];
        l = ssl_[sp_];
        sp_ = uint8_t((sp_ - 1) & 0x0Fu);
    }

    // AGU address calculation & modulo update
    void setM(uint8_t r, uint16_t val);
    inline uint16_t evalEA(uint8_t mmrrr, bool& usedExt, uint32_t& immVal);
    inline uint16_t evalDualEA(uint8_t mm, uint8_t r);
    inline void updateR(uint8_t r, int32_t delta);

    // Register & peripheral access
    inline uint32_t readReg6(uint8_t reg);
    inline void     writeReg6(uint8_t reg, uint32_t v);
    NL1_COLD_ABI uint32_t readPeriphX(uint16_t addr);
    NL1_COLD_ABI void     writePeriphX(uint16_t addr, uint32_t v);
    inline uint32_t readMemX(uint16_t addr) {
        if (addr >= 0xFFC0u) return readPeriphX(addr);
        return xPtr_[addr];
    }
    inline void writeMemX(uint16_t addr, uint32_t v) {
        if (addr >= 0xFFC0u) { writePeriphX(addr, v); return; }
        xPtr_[addr] = v & 0xFFFFFFu;
    }
    inline uint32_t readMemY(uint16_t addr) {
        return yPtr_[addr];
    }
    inline void writeMemY(uint16_t addr, uint32_t v) {
        yPtr_[addr] = v & 0xFFFFFFu;
    }

    // Instruction execution
    void serviceHostCommand();
    inline void execInstruction(uint32_t op, bool inFastInt);
    inline void execAlu(uint8_t aluByte, int64_t& outVal, bool& hasDst, bool& dstIsB);
    inline void execParallelMove(uint32_t op, bool& writeA, int64_t& valA, bool& writeB, int64_t& valB);
};

} // namespace nl1
