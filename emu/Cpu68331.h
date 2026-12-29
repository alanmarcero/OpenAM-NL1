#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#if defined(_MSC_VER) && !defined(__clang__)
#include <cstdlib>
#endif

#if defined(__clang__) || defined(__GNUC__)
#define NL1_CPU_INLINE __attribute__((always_inline)) inline
#elif defined(_MSC_VER)
#define NL1_CPU_INLINE __forceinline
#else
#define NL1_CPU_INLINE inline
#endif

namespace nl1 {

// Motorola MC68331 (CPU32 / 68000+68020-subset) 32-bit Microcontroller Core
// Implements the full 68000 user/supervisor ISA plus CPU32 extensions used by
// the Lead 1 firmware (scaled indexed addressing, 16-bit/32-bit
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
        const uint8_t* __restrict fastRom = nullptr;
        uint32_t fastRomSize = 0;
        uint8_t* __restrict fastRam = nullptr;
        uint32_t fastRamBase = 0;
        uint32_t fastRamSize = 0;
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
    int stepBatch(int maxCycles, const bool* abortFlag = nullptr);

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
    struct IdleStep {
        uint32_t pc;
        uint16_t a4RelA3;
        int8_t spOff;
        int8_t d7Val;
        uint8_t loadsD0;
        uint8_t clearsX;
        uint8_t ccr4;
        uint8_t cyc;
        uint8_t pre3Cyc;
        uint8_t atomicCyc;
    };
    Bus bus_{};
    int idleCalibCycles_[16]{};
    int idleCalibIns_[16]{};
    IdleStep idleSteps_[16][64]{};
    bool idleSigVerified_ = false;
    uint8_t idleLastMask_ = 0xFFu;
    uint8_t idleLastStep_ = 0u;

    static inline uint16_t loadBe16(const uint8_t* p) noexcept {
#if defined(__clang__) || defined(__GNUC__)
        uint16_t v = 0;
        std::memcpy(&v, p, sizeof(v));
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
        return v;
#else
        return __builtin_bswap16(v);
#endif
#elif defined(_MSC_VER)
        uint16_t v = 0;
        std::memcpy(&v, p, sizeof(v));
        return _byteswap_ushort(v);
#else
        return uint16_t((uint16_t(p[0]) << 8) | p[1]);
#endif
    }
    static inline uint32_t loadBe32(const uint8_t* p) noexcept {
#if defined(__clang__) || defined(__GNUC__)
        uint32_t v = 0;
        std::memcpy(&v, p, sizeof(v));
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
        return v;
#else
        return __builtin_bswap32(v);
#endif
#elif defined(_MSC_VER)
        uint32_t v = 0;
        std::memcpy(&v, p, sizeof(v));
        return _byteswap_ulong(v);
#else
        return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
#endif
    }
    static inline void storeBe16(uint8_t* p, uint16_t v) noexcept {
#if defined(__clang__) || defined(__GNUC__)
#if !defined(__BYTE_ORDER__) || (__BYTE_ORDER__ != __ORDER_BIG_ENDIAN__)
        v = __builtin_bswap16(v);
#endif
        std::memcpy(p, &v, sizeof(v));
#elif defined(_MSC_VER)
        const uint16_t be = _byteswap_ushort(v);
        std::memcpy(p, &be, sizeof(be));
#else
        p[0] = uint8_t(v >> 8);
        p[1] = uint8_t(v);
#endif
    }
    static inline void storeBe32(uint8_t* p, uint32_t v) noexcept {
#if defined(__clang__) || defined(__GNUC__)
#if !defined(__BYTE_ORDER__) || (__BYTE_ORDER__ != __ORDER_BIG_ENDIAN__)
        v = __builtin_bswap32(v);
#endif
        std::memcpy(p, &v, sizeof(v));
#elif defined(_MSC_VER)
        const uint32_t be = _byteswap_ulong(v);
        std::memcpy(p, &be, sizeof(be));
#else
        p[0] = uint8_t(v >> 24);
        p[1] = uint8_t(v >> 16);
        p[2] = uint8_t(v >> 8);
        p[3] = uint8_t(v);
#endif
    }

    // Check SRAM before ROM because firmware v2.70 runs its hot OS loop and state out of 0x100000 SRAM.
    inline uint8_t r8(uint32_t addr) const {
        const uint32_t a = addr & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro < bus_.fastRamSize) return bus_.fastRam[ro];
        if (a < bus_.fastRomSize) return bus_.fastRom[a];
        return bus_.read8(bus_.ctx, a);
    }
    inline uint16_t r16(uint32_t addr) const {
        const uint32_t a = addr & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro + 1u < bus_.fastRamSize) return loadBe16(bus_.fastRam + ro);
        if (a + 1u < bus_.fastRomSize) return loadBe16(bus_.fastRom + a);
        return bus_.read16(bus_.ctx, a);
    }
    inline uint32_t r32(uint32_t addr) const {
        const uint32_t a = addr & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro + 3u < bus_.fastRamSize) return loadBe32(bus_.fastRam + ro);
        if (a + 3u < bus_.fastRomSize) return loadBe32(bus_.fastRom + a);
        return bus_.read32(bus_.ctx, a);
    }
    inline void w8(uint32_t addr, uint8_t v) {
        const uint32_t a = addr & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro < bus_.fastRamSize) {
            if ((ro - 0x0520u) <= 0xE8u) idleSigVerified_ = false;
            bus_.fastRam[ro] = v;
            return;
        }
        bus_.write8(bus_.ctx, a, v);
    }
    inline void w16(uint32_t addr, uint16_t v) {
        const uint32_t a = addr & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro + 1u < bus_.fastRamSize) {
            if ((ro - 0x0520u) <= 0xE8u) idleSigVerified_ = false;
            storeBe16(bus_.fastRam + ro, v);
            return;
        }
        bus_.write16(bus_.ctx, a, v);
    }
    inline void w32(uint32_t addr, uint32_t v) {
        const uint32_t a = addr & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro + 3u < bus_.fastRamSize) {
            if ((ro - 0x0520u) <= 0xE8u) idleSigVerified_ = false;
            storeBe32(bus_.fastRam + ro, v);
            return;
        }
        bus_.write32(bus_.ctx, a, v);
    }

    inline uint16_t fetch16() {
        const uint16_t v = r16(pc);
        pc = (pc + 2u) & 0x00FFFFFFu;
        return v;
    }
    inline uint32_t fetch32() {
        const uint32_t a = pc & 0x00FFFFFFu;
        const uint32_t ro = a - bus_.fastRamBase;
        if (ro + 3u < bus_.fastRamSize) {
            pc = (a + 4u) & 0x00FFFFFFu;
            return loadBe32(bus_.fastRam + ro);
        }
        if (a + 3u < bus_.fastRomSize) {
            pc = (a + 4u) & 0x00FFFFFFu;
            return loadBe32(bus_.fastRom + a);
        }
        const uint32_t hi = fetch16();
        const uint32_t lo = fetch16();
        return (hi << 16) | lo;
    }

    void setSR(uint16_t newSr);
    inline void setCCR(uint8_t ccr) { sr = uint16_t((sr & 0xFF00u) | (ccr & 0x1Fu)); }
    inline uint8_t iplMask() const { return uint8_t((sr >> 8) & 7); }

    NL1_CPU_INLINE bool testCond(uint8_t cc) const;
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
    NL1_CPU_INLINE EA resolveEA(uint8_t mode, uint8_t reg, Size sz);
    NL1_CPU_INLINE uint32_t readEA(const EA& ea, Size sz);
    NL1_CPU_INLINE void writeEA(const EA& ea, Size sz, uint32_t val);

    // ALU helpers with exact 68000 flag semantics
    NL1_CPU_INLINE void setFlagsLogic(uint32_t val, Size sz);
    NL1_CPU_INLINE uint32_t doAdd(uint32_t src, uint32_t dst, Size sz, bool withX = false, bool setX = true);
    NL1_CPU_INLINE uint32_t doSub(uint32_t src, uint32_t dst, Size sz, bool withX = false, bool setX = true);
    NL1_CPU_INLINE void doCmp(uint32_t src, uint32_t dst, Size sz);
};

} // namespace nl1
