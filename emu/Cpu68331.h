#pragma once
#include <cstdint>
#include <functional>

namespace nl1 {

// Motorola MC68331 (CPU32 / 68000+68020-subset) 32-bit Microcontroller Core
// Implements the full 68000 user/supervisor ISA plus CPU32 extensions used by
// the Clavia Nord Lead 1 firmware (scaled indexed addressing, 16-bit/32-bit
// displacements, 4-word CPU32 exception stack frames, 7-level interrupt mask).
class Cpu68331 {
public:
    struct Bus {
        void* ctx = nullptr;
        uint8_t  (*read8)(void* ctx, uint32_t addr) = nullptr;
        uint16_t (*read16)(void* ctx, uint32_t addr) = nullptr;
        uint32_t (*read32)(void* ctx, uint32_t addr) = nullptr;
        void (*write8)(void* ctx, uint32_t addr, uint8_t val) = nullptr;
        void (*write16)(void* ctx, uint32_t addr, uint16_t val) = nullptr;
        void (*write32)(void* ctx, uint32_t addr, uint32_t val) = nullptr;
    };

    // Status Register bits
    static constexpr uint16_t SR_C = 0x0001;
    static constexpr uint16_t SR_V = 0x0002;
    static constexpr uint16_t SR_Z = 0x0004;
    static constexpr uint16_t SR_N = 0x0008;
    static constexpr uint16_t SR_X = 0x0010;
    static constexpr uint16_t SR_IPL_MASK = 0x0700;
    static constexpr uint16_t SR_S = 0x2000;
    static constexpr uint16_t SR_T = 0x8000;

    Cpu68331() = default;

    void setBus(const Bus& bus) { bus_ = bus; }

    // Hardware reset: loads initial SSP from vector 0 (0x000000) and PC from vector 1 (0x000004)
    void reset();

    // Execute one instruction, returning approximate MC68331 clock cycles consumed
    int step();

    // Request a vectored interrupt at priority level (1..7) with vector number (0..255).
    // Returns true if taken immediately (level > current IPL mask or NMI level 7).
    bool requestInterrupt(uint8_t level, uint8_t vector);

    // State inspection
    uint32_t d[8]{};
    uint32_t a[8]{};
    uint32_t pc = 0;
    uint16_t sr = 0x2700;
    uint32_t usp = 0;
    uint32_t ssp = 0;
    uint32_t vbr = 0;
    uint64_t totalCycles = 0;
    uint64_t totalInstructions = 0;
    uint32_t illegalCount = 0;
    uint32_t lastIllegalPc = 0;
    uint16_t lastIllegalOp = 0;
    bool stopped = false;

private:
    Bus bus_{};

    // Memory helpers (24-bit external address bus on MC68331)
    inline uint8_t  r8(uint32_t addr) const  { return bus_.read8(bus_.ctx, addr & 0x00FFFFFFu); }
    inline uint16_t r16(uint32_t addr) const { return bus_.read16(bus_.ctx, addr & 0x00FFFFFFu); }
    inline uint32_t r32(uint32_t addr) const { return bus_.read32(bus_.ctx, addr & 0x00FFFFFFu); }
    inline void w8(uint32_t addr, uint8_t v)   { bus_.write8(bus_.ctx, addr & 0x00FFFFFFu, v); }
    inline void w16(uint32_t addr, uint16_t v) { bus_.write16(bus_.ctx, addr & 0x00FFFFFFu, v); }
    inline void w32(uint32_t addr, uint32_t v) { bus_.write32(bus_.ctx, addr & 0x00FFFFFFu, v); }

    inline uint16_t fetch16() {
        uint16_t v = r16(pc);
        pc = (pc + 2) & 0x00FFFFFFu;
        return v;
    }
    inline uint32_t fetch32() {
        uint32_t hi = fetch16();
        uint32_t lo = fetch16();
        return (hi << 16) | lo;
    }

    void setSR(uint16_t newSr);
    inline void setCCR(uint8_t ccr) { sr = uint16_t((sr & 0xFF00u) | (ccr & 0x1Fu)); }
    inline uint8_t iplMask() const { return uint8_t((sr >> 8) & 7); }

    bool testCond(uint8_t cc) const;
    void push16(uint16_t v);
    void push32(uint32_t v);
    uint16_t pop16();
    uint32_t pop32();
    void enterException(uint8_t vector, uint8_t newIpl = 0xFF);

    // Effective address resolution
    enum class Size { Byte = 1, Word = 2, Long = 4 };
    struct EA {
        bool isDataReg = false;
        bool isAddrReg = false;
        bool isImm = false;
        uint8_t reg = 0;
        uint32_t addr = 0;
        uint32_t immVal = 0;
    };

    uint32_t calcIndexedExtension(uint32_t baseAddr);
    EA resolveEA(uint8_t mode, uint8_t reg, Size sz);
    uint32_t readEA(const EA& ea, Size sz);
    void writeEA(const EA& ea, Size sz, uint32_t val);

    // ALU helpers with exact 68000 flag semantics
    void setFlagsLogic(uint32_t val, Size sz);
    uint32_t doAdd(uint32_t src, uint32_t dst, Size sz, bool withX = false, bool setX = true);
    uint32_t doSub(uint32_t src, uint32_t dst, Size sz, bool withX = false, bool setX = true);
    void doCmp(uint32_t src, uint32_t dst, Size sz);
};

} // namespace nl1
