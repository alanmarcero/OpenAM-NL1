#include "Cpu68331.h"
#include <cstring>

namespace nl1 {

namespace {

inline uint32_t sizeMask(int bytes) {
    return bytes == 1 ? 0xFFu : (bytes == 2 ? 0xFFFFu : 0xFFFFFFFFu);
}

inline uint32_t msbMask(int bytes) {
    return bytes == 1 ? 0x80u : (bytes == 2 ? 0x8000u : 0x80000000u);
}

} // namespace

void Cpu68331::reset() {
    std::memset(d, 0, sizeof(d));
    std::memset(a, 0, sizeof(a));
    sr = 0x2700; // Supervisor mode, IPL = 7
    usp = 0;
    vbr = 0;
    stopped = false;
    illegalCount = 0;
    lastIllegalPc = 0;
    lastIllegalOp = 0;
    totalCycles = 0;
    totalInstructions = 0;
    std::memset(idleCalibCycles_, 0, sizeof(idleCalibCycles_));
    std::memset(idleCalibIns_, 0, sizeof(idleCalibIns_));
    std::memset(idleSteps_, 0, sizeof(idleSteps_));
    idleSigVerified_ = false;
    idleLastMask_ = 0xFFu;
    idleLastStep_ = 0u;

    ssp = r32(0x000000);
    a[7] = ssp;
    pc = r32(0x000004) & 0x00FFFFFFu;
}

void Cpu68331::setSR(uint16_t newSr) {
    bool wasSup = (sr & SR_S) != 0;
    bool nowSup = (newSr & SR_S) != 0;
    if (wasSup != nowSup) {
        if (wasSup) {
            ssp = a[7];
            a[7] = usp;
        } else {
            usp = a[7];
            a[7] = ssp;
        }
    }
    sr = newSr & 0xA71Fu;
}

NL1_CPU_INLINE bool Cpu68331::testCond(uint8_t cc) const {
    const bool c = (sr & SR_C) != 0;
    const bool v = (sr & SR_V) != 0;
    const bool z = (sr & SR_Z) != 0;
    const bool n = (sr & SR_N) != 0;
    switch (cc & 0xF) {
        case 0x0: return true;              // T
        case 0x1: return false;             // F
        case 0x2: return !c && !z;          // HI
        case 0x3: return c || z;            // LS
        case 0x4: return !c;                // CC / HS
        case 0x5: return c;                 // CS / LO
        case 0x6: return !z;                // NE
        case 0x7: return z;                 // EQ
        case 0x8: return !v;                // VC
        case 0x9: return v;                 // VS
        case 0xA: return !n;                // PL
        case 0xB: return n;                 // MI
        case 0xC: return n == v;            // GE
        case 0xD: return n != v;            // LT
        case 0xE: return !z && (n == v);    // GT
        case 0xF: return z || (n != v);     // LE
    }
    return false;
}

void Cpu68331::push16(uint16_t v) {
    a[7] -= 2;
    w16(a[7], v);
}

void Cpu68331::push32(uint32_t v) {
    a[7] -= 4;
    w32(a[7], v);
}

uint16_t Cpu68331::pop16() {
    uint16_t v = r16(a[7]);
    a[7] += 2;
    return v;
}

uint32_t Cpu68331::pop32() {
    uint32_t v = r32(a[7]);
    a[7] += 4;
    return v;
}

void Cpu68331::enterException(uint8_t vector, uint8_t newIpl) {
    uint16_t oldSr = sr;
    stopped = false;
    uint16_t targetSr = uint16_t((sr | SR_S) & ~SR_T);
    if (newIpl <= 7) {
        targetSr = uint16_t((targetSr & ~SR_IPL_MASK) | ((newIpl & 7) << 8));
    }
    setSR(targetSr);
    // CPU32 (MC68331) Format $0 stack frame: Format/Vector word, PC (long), SR (word)
    push16(uint16_t((vector * 4) & 0x0FFFu));
    push32(pc);
    push16(oldSr);
    pc = r32(vbr + uint32_t(vector) * 4u) & 0x00FFFFFFu;
    totalCycles += 44;
}

bool Cpu68331::requestInterrupt(uint8_t level, uint8_t vector) {
    if (level == 0) return false;
    if (level < 7 && level <= iplMask()) return false;
    enterException(vector, level);
    return true;
}

uint32_t Cpu68331::calcIndexedExtension(uint32_t baseAddr) {
    uint16_t ext = fetch16();
    bool isAddrIdx = (ext & 0x8000u) != 0;
    uint8_t idxReg = uint8_t((ext >> 12) & 7u);
    bool isLongIdx = (ext & 0x0800u) != 0;
    uint8_t scale = uint8_t((ext >> 9) & 3u);

    int32_t idxVal = isAddrIdx ? int32_t(a[idxReg]) : int32_t(d[idxReg]);
    if (!isLongIdx) idxVal = int32_t(int16_t(idxVal & 0xFFFF));
    int32_t scaledIdx = int32_t(uint32_t(idxVal) << scale);

    if ((ext & 0x0100u) == 0) {
        // Brief format extension word
        int32_t disp8 = int32_t(int8_t(ext & 0xFFu));
        return uint32_t(int32_t(baseAddr) + disp8 + scaledIdx);
    } else {
        // Full format extension word (CPU32/68020)
        bool bs = (ext & 0x0080u) != 0; // Base suppress
        bool is = (ext & 0x0040u) != 0; // Index suppress
        uint8_t bdSize = uint8_t((ext >> 4) & 3u);
        int32_t bd = 0;
        if (bdSize == 2) bd = int32_t(int16_t(fetch16()));
        else if (bdSize == 3) bd = int32_t(fetch32());
        uint32_t base = bs ? 0u : baseAddr;
        int32_t idx = is ? 0 : scaledIdx;
        uint8_t iis = uint8_t(ext & 7u);
        if (iis == 0) {
            return uint32_t(int32_t(base) + bd + idx);
        }
        // Memory indirect modes
        int32_t od = 0;
        if ((iis & 3u) == 2u) od = int32_t(int16_t(fetch16()));
        else if ((iis & 3u) == 3u) od = int32_t(fetch32());
        if (iis <= 3u) {
            // Pre-indexed
            uint32_t ptr = r32(uint32_t(int32_t(base) + bd + idx));
            return uint32_t(int32_t(ptr) + od);
        } else {
            // Post-indexed
            uint32_t ptr = r32(uint32_t(int32_t(base) + bd));
            return uint32_t(int32_t(ptr) + idx + od);
        }
    }
}

NL1_CPU_INLINE Cpu68331::EA Cpu68331::resolveEA(uint8_t mode, uint8_t reg, Size sz) {
    EA ea{};
    const int bytes = int(sz);
    switch (mode & 7u) {
        case 0: // Dn
            ea.isDataReg = true;
            ea.reg = reg & 7u;
            break;
        case 1: // An
            ea.isAddrReg = true;
            ea.reg = reg & 7u;
            break;
        case 2: // (An)
            ea.addr = a[reg & 7u];
            break;
        case 3: { // (An)+
            uint8_t r = reg & 7u;
            ea.addr = a[r];
            uint32_t inc = (bytes == 1 && r == 7) ? 2u : uint32_t(bytes);
            a[r] += inc;
            break;
        }
        case 4: { // -(An)
            uint8_t r = reg & 7u;
            uint32_t dec = (bytes == 1 && r == 7) ? 2u : uint32_t(bytes);
            a[r] -= dec;
            ea.addr = a[r];
            break;
        }
        case 5: { // (d16, An)
            int16_t disp = int16_t(fetch16());
            ea.addr = uint32_t(int32_t(a[reg & 7u]) + int32_t(disp));
            break;
        }
        case 6: // (d8, An, Xn)
            ea.addr = calcIndexedExtension(a[reg & 7u]);
            break;
        case 7:
            switch (reg & 7u) {
                case 0: // (xxx).W
                    ea.addr = uint32_t(int32_t(int16_t(fetch16())));
                    break;
                case 1: // (xxx).L
                    ea.addr = fetch32();
                    break;
                case 2: { // (d16, PC)
                    uint32_t basePc = pc;
                    int16_t disp = int16_t(fetch16());
                    ea.addr = uint32_t(int32_t(basePc) + int32_t(disp));
                    break;
                }
                case 3: { // (d8, PC, Xn)
                    uint32_t basePc = pc;
                    ea.addr = calcIndexedExtension(basePc);
                    break;
                }
                case 4: // #<data>
                    ea.isImm = true;
                    if (bytes == 1) ea.immVal = fetch16() & 0xFFu;
                    else if (bytes == 2) ea.immVal = fetch16();
                    else ea.immVal = fetch32();
                    break;
                default:
                    break;
            }
            break;
    }
    return ea;
}

NL1_CPU_INLINE uint32_t Cpu68331::readEA(const EA& ea, Size sz) {
    const int bytes = int(sz);
    if (ea.isImm) return ea.immVal & sizeMask(bytes);
    if (ea.isDataReg) return d[ea.reg] & sizeMask(bytes);
    if (ea.isAddrReg) return a[ea.reg] & sizeMask(bytes);
    if (bytes == 1) return r8(ea.addr);
    if (bytes == 2) return r16(ea.addr);
    return r32(ea.addr);
}

NL1_CPU_INLINE void Cpu68331::writeEA(const EA& ea, Size sz, uint32_t val) {
    const int bytes = int(sz);
    if (ea.isDataReg) {
        if (bytes == 1) d[ea.reg] = (d[ea.reg] & 0xFFFFFF00u) | (val & 0xFFu);
        else if (bytes == 2) d[ea.reg] = (d[ea.reg] & 0xFFFF0000u) | (val & 0xFFFFu);
        else d[ea.reg] = val;
        return;
    }
    if (ea.isAddrReg) {
        a[ea.reg] = (bytes == 2) ? uint32_t(int32_t(int16_t(val & 0xFFFFu))) : val;
        return;
    }
    if (bytes == 1) w8(ea.addr, uint8_t(val & 0xFFu));
    else if (bytes == 2) w16(ea.addr, uint16_t(val & 0xFFFFu));
    else w32(ea.addr, val);
}

NL1_CPU_INLINE void Cpu68331::setFlagsLogic(uint32_t val, Size sz) {
    const int bytes = int(sz);
    const uint32_t m = sizeMask(bytes);
    const uint32_t v = val & m;
    sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
    if (v == 0) sr |= SR_Z;
    if (v & msbMask(bytes)) sr |= SR_N;
}

NL1_CPU_INLINE uint32_t Cpu68331::doAdd(uint32_t src, uint32_t dst, Size sz, bool withX, bool setX) {
    const int bytes = int(sz);
    const uint32_t m = sizeMask(bytes);
    const uint32_t msb = msbMask(bytes);
    const uint64_t s = src & m;
    const uint64_t t = dst & m;
    const uint64_t x = (withX && (sr & SR_X)) ? 1u : 0u;
    const uint64_t sum = s + t + x;
    const uint32_t res = uint32_t(sum & m);

    const bool carry = sum > m;
    const bool ovf = ((~(s ^ t) & (s ^ res)) & msb) != 0;

    if (setX) {
        sr &= uint16_t(~(SR_X | SR_N | SR_Z | SR_V | SR_C));
        if (carry) sr |= SR_X;
    } else {
        sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
    }
    if (carry) sr |= SR_C;
    if (ovf) sr |= SR_V;
    if (res & msb) sr |= SR_N;
    if (withX) {
        if (res != 0) sr &= uint16_t(~SR_Z);
        // Note: ADDX preserves Z if res==0, so we must restore old Z if needed; handled below!
    } else {
        if (res == 0) sr |= SR_Z;
    }
    return res;
}

NL1_CPU_INLINE uint32_t Cpu68331::doSub(uint32_t src, uint32_t dst, Size sz, bool withX, bool setX) {
    const int bytes = int(sz);
    const uint32_t m = sizeMask(bytes);
    const uint32_t msb = msbMask(bytes);
    const uint64_t s = src & m;
    const uint64_t t = dst & m;
    const uint64_t x = (withX && (sr & SR_X)) ? 1u : 0u;
    const uint64_t diff = t - s - x;
    const uint32_t res = uint32_t(diff & m);

    const bool borrow = (s + x) > t;
    const bool ovf = (((t ^ s) & (t ^ res)) & msb) != 0;

    if (setX) {
        sr &= uint16_t(~(SR_X | SR_N | SR_Z | SR_V | SR_C));
        if (borrow) sr |= SR_X;
    } else {
        sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
    }
    if (borrow) sr |= SR_C;
    if (ovf) sr |= SR_V;
    if (res & msb) sr |= SR_N;
    if (!withX && res == 0) sr |= SR_Z;
    return res;
}

NL1_CPU_INLINE void Cpu68331::doCmp(uint32_t src, uint32_t dst, Size sz) {
    (void)doSub(src, dst, sz, false, false);
}

int Cpu68331::step() {
    if (stopped) {
        totalCycles += 4;
        return 4;
    }

    const uint32_t opPc = pc;
    const uint16_t op = fetch16();
    totalInstructions++;
    int cycles = 4;

    const uint8_t top4 = uint8_t(op >> 12);
    const uint8_t eaMode = uint8_t((op >> 3) & 7u);
    const uint8_t eaReg = uint8_t(op & 7u);
    const uint8_t regHi = uint8_t((op >> 9) & 7u);

    auto decodeSize2 = [](uint8_t s) -> Size {
        if (s == 0) return Size::Byte;
        if (s == 1) return Size::Word;
        return Size::Long;
    };

    switch (top4) {
        case 0x0: {
            // Bit manipulation / MOVEP / Immediate ops (ORI, ANDI, SUBI, ADDI, EORI, CMPI)
            if ((op & 0x0100u) != 0) {
                if (eaMode == 1) {
                    // MOVEP
                    int16_t disp = int16_t(fetch16());
                    uint32_t addr = uint32_t(int32_t(a[eaReg]) + disp);
                    uint8_t dir = uint8_t((op >> 6) & 3u);
                    if (dir == 0) { // M -> D word
                        uint16_t v = uint16_t((uint16_t(r8(addr)) << 8) | r8(addr + 2));
                        d[regHi] = (d[regHi] & 0xFFFF0000u) | v;
                    } else if (dir == 1) { // M -> D long
                        uint32_t v = (uint32_t(r8(addr)) << 24) | (uint32_t(r8(addr + 2)) << 16)
                                   | (uint32_t(r8(addr + 4)) << 8) | uint32_t(r8(addr + 6));
                        d[regHi] = v;
                    } else if (dir == 2) { // D -> M word
                        w8(addr, uint8_t((d[regHi] >> 8) & 0xFFu));
                        w8(addr + 2, uint8_t(d[regHi] & 0xFFu));
                    } else { // D -> M long
                        w8(addr, uint8_t((d[regHi] >> 24) & 0xFFu));
                        w8(addr + 2, uint8_t((d[regHi] >> 16) & 0xFFu));
                        w8(addr + 4, uint8_t((d[regHi] >> 8) & 0xFFu));
                        w8(addr + 6, uint8_t(d[regHi] & 0xFFu));
                    }
                    cycles = 16;
                } else {
                    // Dynamic bit ops: BTST/BCHG/BCLR/BSET Dn, <ea>
                    uint8_t bitOp = uint8_t((op >> 6) & 3u);
                    Size sz = (eaMode == 0) ? Size::Long : Size::Byte;
                    uint32_t bit = d[regHi] & ((eaMode == 0) ? 31u : 7u);
                    uint32_t mask = 1u << bit;
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    uint32_t v = readEA(ea, sz);
                    if (v & mask) sr &= uint16_t(~SR_Z); else sr |= SR_Z;
                    if (bitOp == 1) writeEA(ea, sz, v ^ mask);
                    else if (bitOp == 2) writeEA(ea, sz, v & ~mask);
                    else if (bitOp == 3) writeEA(ea, sz, v | mask);
                    cycles = 8;
                }
            } else if ((op & 0x0F00u) == 0x0800u) {
                // Static bit ops: BTST/BCHG/BCLR/BSET #imm, <ea>
                uint8_t bitOp = uint8_t((op >> 6) & 3u);
                uint16_t bitImm = fetch16();
                Size sz = (eaMode == 0) ? Size::Long : Size::Byte;
                uint32_t bit = bitImm & ((eaMode == 0) ? 31u : 7u);
                uint32_t mask = 1u << bit;
                EA ea = resolveEA(eaMode, eaReg, sz);
                uint32_t v = readEA(ea, sz);
                if (v & mask) sr &= uint16_t(~SR_Z); else sr |= SR_Z;
                if (bitOp == 1) writeEA(ea, sz, v ^ mask);
                else if (bitOp == 2) writeEA(ea, sz, v & ~mask);
                else if (bitOp == 3) writeEA(ea, sz, v | mask);
                cycles = 10;
            } else {
                // ORI, ANDI, SUBI, ADDI, EORI, CMPI (plus CCR/SR variants)
                uint8_t subOp = uint8_t((op >> 9) & 7u);
                uint8_t szBits = uint8_t((op >> 6) & 3u);
                if (op == 0x003Cu) { // ORI to CCR
                    setCCR(uint8_t((sr & 0x1Fu) | (fetch16() & 0x1Fu)));
                    cycles = 20;
                } else if (op == 0x007Cu) { // ORI to SR
                    setSR(uint16_t(sr | fetch16()));
                    cycles = 20;
                } else if (op == 0x023Cu) { // ANDI to CCR
                    setCCR(uint8_t((sr & 0x1Fu) & (fetch16() & 0x1Fu)));
                    cycles = 20;
                } else if (op == 0x027Cu) { // ANDI to SR
                    setSR(uint16_t(sr & fetch16()));
                    cycles = 20;
                } else if (op == 0x0A3Cu) { // EORI to CCR
                    setCCR(uint8_t((sr & 0x1Fu) ^ (fetch16() & 0x1Fu)));
                    cycles = 20;
                } else if (op == 0x0A7Cu) { // EORI to SR
                    setSR(uint16_t(sr ^ fetch16()));
                    cycles = 20;
                } else if (szBits <= 2) {
                    Size sz = decodeSize2(szBits);
                    uint32_t imm = (sz == Size::Long) ? fetch32() : (fetch16() & sizeMask(int(sz)));
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    uint32_t dst = readEA(ea, sz);
                    uint32_t res = dst;
                    switch (subOp) {
                        case 0: res = dst | imm; setFlagsLogic(res, sz); writeEA(ea, sz, res); break; // ORI
                        case 1: res = dst & imm; setFlagsLogic(res, sz); writeEA(ea, sz, res); break; // ANDI
                        case 2: res = doSub(imm, dst, sz); writeEA(ea, sz, res); break;               // SUBI
                        case 3: res = doAdd(imm, dst, sz); writeEA(ea, sz, res); break;               // ADDI
                        case 5: res = dst ^ imm; setFlagsLogic(res, sz); writeEA(ea, sz, res); break; // EORI
                        case 6: doCmp(imm, dst, sz); break;                                            // CMPI
                        default:
                            illegalCount++; lastIllegalPc = opPc; lastIllegalOp = op;
                            break;
                    }
                    cycles = (sz == Size::Long) ? 16 : 8;
                } else {
                    illegalCount++; lastIllegalPc = opPc; lastIllegalOp = op;
                }
            }
            break;
        }

        case 0x1: // MOVE.B
        case 0x2: // MOVE.L / MOVEA.L
        case 0x3: { // MOVE.W / MOVEA.W
            Size sz = (top4 == 0x1) ? Size::Byte : (top4 == 0x3 ? Size::Word : Size::Long);
            EA srcEa = resolveEA(eaMode, eaReg, sz);
            uint32_t val = readEA(srcEa, sz);
            uint8_t dstMode = uint8_t((op >> 6) & 7u);
            uint8_t dstReg = regHi;
            if (dstMode == 1) {
                // MOVEA: sign-extend word to 32-bit, no flags modified
                a[dstReg] = (sz == Size::Word) ? uint32_t(int32_t(int16_t(val & 0xFFFFu))) : val;
            } else {
                EA dstEa = resolveEA(dstMode, dstReg, sz);
                writeEA(dstEa, sz, val);
                setFlagsLogic(val, sz);
            }
            cycles = (sz == Size::Long) ? 8 : 4;
            break;
        }

        case 0x4: {
            // Miscellaneous instructions
            if ((op & 0x01C0u) == 0x01C0u && eaMode != 0) {
                // LEA <ea>, An (control modes only; eaMode==0 includes EXTB.L $49C0..$49C7)
                EA ea = resolveEA(eaMode, eaReg, Size::Long);
                a[regHi] = ea.addr;
                cycles = 4;
            } else if ((op & 0x0140u) == 0x0100u && (op & 0x01C0u) != 0x01C0u) {
                // CHK.W / CHK.L <ea>, Dn
                const bool isWord = (op & 0x0080u) != 0;
                const Size sz = isWord ? Size::Word : Size::Long;
                EA ea = resolveEA(eaMode, eaReg, sz);
                const uint32_t rawBound = readEA(ea, sz);
                int32_t bound = isWord ? int32_t(int16_t(rawBound & 0xFFFFu)) : int32_t(rawBound);
                int32_t val = isWord ? int32_t(int16_t(d[regHi] & 0xFFFFu)) : int32_t(d[regHi]);
                if (val < 0) { sr |= SR_N; enterException(6); }
                else if (val > bound) { sr &= uint16_t(~SR_N); enterException(6); }
                cycles = 10;
            } else if ((op & 0xFF00u) == 0x4000u) {
                // NEGX / MOVE from SR
                uint8_t szBits = uint8_t((op >> 6) & 3u);
                if (szBits == 3) {
                    // MOVE SR, <ea>
                    EA ea = resolveEA(eaMode, eaReg, Size::Word);
                    writeEA(ea, Size::Word, sr);
                    cycles = 6;
                } else {
                    Size sz = decodeSize2(szBits);
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    uint32_t dst = readEA(ea, sz);
                    bool oldZ = (sr & SR_Z) != 0;
                    uint32_t res = doSub(dst, 0, sz, true, true);
                    if (res == 0 && oldZ) sr |= SR_Z; else sr &= uint16_t(~SR_Z);
                    writeEA(ea, sz, res);
                    cycles = 6;
                }
            } else if ((op & 0xFF00u) == 0x4200u) {
                // CLR / MOVE from CCR
                uint8_t szBits = uint8_t((op >> 6) & 3u);
                if (szBits == 3) {
                    EA ea = resolveEA(eaMode, eaReg, Size::Word);
                    writeEA(ea, Size::Word, sr & 0x1Fu);
                } else {
                    Size sz = decodeSize2(szBits);
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    writeEA(ea, sz, 0);
                    sr &= uint16_t(~(SR_N | SR_V | SR_C));
                    sr |= SR_Z;
                }
                cycles = 6;
            } else if ((op & 0xFF00u) == 0x4400u) {
                // NEG / MOVE to CCR
                uint8_t szBits = uint8_t((op >> 6) & 3u);
                if (szBits == 3) {
                    EA ea = resolveEA(eaMode, eaReg, Size::Word);
                    setCCR(uint8_t(readEA(ea, Size::Word) & 0x1Fu));
                    cycles = 12;
                } else {
                    Size sz = decodeSize2(szBits);
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    uint32_t dst = readEA(ea, sz);
                    uint32_t res = doSub(dst, 0, sz);
                    writeEA(ea, sz, res);
                    cycles = 6;
                }
            } else if ((op & 0xFF00u) == 0x4600u) {
                // NOT / MOVE to SR
                uint8_t szBits = uint8_t((op >> 6) & 3u);
                if (szBits == 3) {
                    EA ea = resolveEA(eaMode, eaReg, Size::Word);
                    setSR(uint16_t(readEA(ea, Size::Word)));
                    cycles = 12;
                } else {
                    Size sz = decodeSize2(szBits);
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    uint32_t res = (~readEA(ea, sz)) & sizeMask(int(sz));
                    writeEA(ea, sz, res);
                    setFlagsLogic(res, sz);
                    cycles = 6;
                }
            } else if ((op & 0xFFF8u) == 0x4808u) {
                // LINK.L An, #disp32 (CPU32)
                int32_t disp = int32_t(fetch32());
                push32(a[eaReg]);
                a[eaReg] = a[7];
                a[7] += uint32_t(disp);
                cycles = 18;
            } else if ((op & 0xFFC0u) == 0x4800u) {
                // NBCD
                EA ea = resolveEA(eaMode, eaReg, Size::Byte);
                uint8_t v = uint8_t(readEA(ea, Size::Byte));
                uint8_t x = (sr & SR_X) ? 1 : 0;
                int lo = 0 - (v & 0xF) - x;
                int borrow = 0;
                if (lo < 0) { lo += 10; borrow = 1; }
                int hi = 0 - ((v >> 4) & 0xF) - borrow;
                bool c = false;
                if (hi < 0) { hi += 10; c = true; }
                uint8_t res = uint8_t(((hi & 0xF) << 4) | (lo & 0xF));
                writeEA(ea, Size::Byte, res);
                if (c) sr |= (SR_C | SR_X); else sr &= uint16_t(~(SR_C | SR_X));
                if (res != 0) sr &= uint16_t(~SR_Z);
                cycles = 6;
            } else if ((op & 0xFFF8u) == 0x4840u) {
                // SWAP Dn
                uint32_t v = (d[eaReg] >> 16) | (d[eaReg] << 16);
                d[eaReg] = v;
                setFlagsLogic(v, Size::Long);
                cycles = 4;
            } else if ((op & 0xFFC0u) == 0x4840u) {
                // PEA <ea>
                EA ea = resolveEA(eaMode, eaReg, Size::Long);
                push32(ea.addr);
                cycles = 12;
            } else if ((op & 0xFFF8u) == 0x4880u) {
                // EXT.W Dn
                uint16_t v = uint16_t(int16_t(int8_t(d[eaReg] & 0xFFu)));
                d[eaReg] = (d[eaReg] & 0xFFFF0000u) | v;
                setFlagsLogic(v, Size::Word);
                cycles = 4;
            } else if ((op & 0xFFF8u) == 0x48C0u) {
                // EXT.L Dn
                uint32_t v = uint32_t(int32_t(int16_t(d[eaReg] & 0xFFFFu)));
                d[eaReg] = v;
                setFlagsLogic(v, Size::Long);
                cycles = 4;
            } else if ((op & 0xFFF8u) == 0x49C0u) {
                // EXTB.L Dn (CPU32)
                uint32_t v = uint32_t(int32_t(int8_t(d[eaReg] & 0xFFu)));
                d[eaReg] = v;
                setFlagsLogic(v, Size::Long);
                cycles = 4;
            } else if ((op & 0xFB80u) == 0x4880u) {
                // MOVEM
                bool memToReg = (op & 0x0400u) != 0;
                bool isLong = (op & 0x0040u) != 0;
                uint16_t mask = fetch16();
                int stepBytes = isLong ? 4 : 2;
                if (!memToReg) {
                    // Reg -> Mem
                    if (eaMode == 4) {
                        // Predecrement: bit 0 = A7, ..., bit 7 = A0, bit 8 = D7, ..., bit 15 = D0
                        uint32_t addr = a[eaReg];
                        for (int i = 0; i < 16; ++i) {
                            if (mask & (1u << i)) {
                                int rIdx = 15 - i;
                                uint32_t val = (rIdx < 8) ? d[rIdx] : a[rIdx - 8];
                                addr -= uint32_t(stepBytes);
                                if (isLong) w32(addr, val); else w16(addr, uint16_t(val));
                            }
                        }
                        a[eaReg] = addr;
                    } else {
                        EA ea = resolveEA(eaMode, eaReg, isLong ? Size::Long : Size::Word);
                        uint32_t addr = ea.addr;
                        for (int i = 0; i < 16; ++i) {
                            if (mask & (1u << i)) {
                                uint32_t val = (i < 8) ? d[i] : a[i - 8];
                                if (isLong) w32(addr, val); else w16(addr, uint16_t(val));
                                addr += uint32_t(stepBytes);
                            }
                        }
                    }
                } else {
                    // Mem -> Reg
                    uint32_t addr = 0;
                    if (eaMode == 3) {
                        addr = a[eaReg];
                    } else {
                        EA ea = resolveEA(eaMode, eaReg, isLong ? Size::Long : Size::Word);
                        addr = ea.addr;
                    }
                    for (int i = 0; i < 16; ++i) {
                        if (mask & (1u << i)) {
                            uint32_t val = isLong ? r32(addr) : uint32_t(int32_t(int16_t(r16(addr))));
                            if (i < 8) d[i] = val; else a[i - 8] = val;
                            addr += uint32_t(stepBytes);
                        }
                    }
                    if (eaMode == 3) a[eaReg] = addr;
                }
                cycles = 16;
            } else if ((op & 0xFFC0u) == 0x4AC0u) {
                // TAS <ea>
                EA ea = resolveEA(eaMode, eaReg, Size::Byte);
                uint8_t v = uint8_t(readEA(ea, Size::Byte));
                setFlagsLogic(v, Size::Byte);
                writeEA(ea, Size::Byte, v | 0x80u);
                cycles = 14;
            } else if ((op & 0xFF00u) == 0x4A00u) {
                // TST <ea>
                Size sz = decodeSize2(uint8_t((op >> 6) & 3u));
                EA ea = resolveEA(eaMode, eaReg, sz);
                uint32_t v = readEA(ea, sz);
                setFlagsLogic(v, sz);
                cycles = 4;
            } else if ((op & 0xFFC0u) == 0x4C00u) {
                // MULU.L / MULS.L (CPU32)
                uint16_t ext = fetch16();
                EA ea = resolveEA(eaMode, eaReg, Size::Long);
                uint32_t src = readEA(ea, Size::Long);
                uint8_t dl = uint8_t((ext >> 12) & 7u);
                uint8_t dh = uint8_t(ext & 7u);
                bool isSigned = (ext & 0x0800u) != 0;
                bool is64 = (ext & 0x0400u) != 0;
                sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
                    if (isSigned) {
                    int64_t res = int64_t(int32_t(d[dl])) * int64_t(int32_t(src));
                    d[dl] = uint32_t(res & 0xFFFFFFFFu);
                    if (is64) {
                        d[dh] = uint32_t((uint64_t(res) >> 32) & 0xFFFFFFFFu);
                        if (res == 0) sr |= SR_Z;
                        if (res < 0) sr |= SR_N;
                    } else {
                        if (res < -2147483648LL || res > 2147483647LL) sr |= SR_V;
                        if (d[dl] == 0) sr |= SR_Z;
                        if (d[dl] & 0x80000000u) sr |= SR_N;
                    }
                } else {
                    uint64_t res = uint64_t(d[dl]) * uint64_t(src);
                    d[dl] = uint32_t(res & 0xFFFFFFFFu);
                    if (is64) {
                        d[dh] = uint32_t((res >> 32) & 0xFFFFFFFFu);
                        if (res == 0) sr |= SR_Z;
                        if (d[dh] & 0x80000000u) sr |= SR_N;
                    } else {
                        if (res > 0xFFFFFFFFULL) sr |= SR_V;
                        if (d[dl] == 0) sr |= SR_Z;
                        if (d[dl] & 0x80000000u) sr |= SR_N;
                    }
                }
                cycles = 36;
            } else if ((op & 0xFFC0u) == 0x4C40u) {
                // DIVU.L / DIVS.L (CPU32)
                uint16_t ext = fetch16();
                EA ea = resolveEA(eaMode, eaReg, Size::Long);
                uint32_t divisor = readEA(ea, Size::Long);
                uint8_t dq = uint8_t((ext >> 12) & 7u);
                uint8_t dr = uint8_t(ext & 7u);
                bool isSigned = (ext & 0x0800u) != 0;
                bool is64 = (ext & 0x0400u) != 0;
                if (divisor == 0) {
                    enterException(5);
                } else {
                    sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
                    if (isSigned) {
                        int64_t num = is64 ? ((int64_t(int32_t(d[dr])) << 32) | uint64_t(d[dq])) : int64_t(int32_t(d[dq]));
                        int64_t den = int64_t(int32_t(divisor));
                        if (num == (-9223372036854775807LL - 1LL) && den == -1) {
                            sr |= SR_V;
                        } else {
                            int64_t q = num / den;
                            int64_t r = num % den;
                            if (q < -2147483648LL || q > 2147483647LL) {
                                sr |= SR_V;
                            } else {
                                d[dq] = uint32_t(int32_t(q));
                                if (dr != dq) d[dr] = uint32_t(int32_t(r));
                                if (d[dq] == 0) sr |= SR_Z;
                                if (d[dq] & 0x80000000u) sr |= SR_N;
                            }
                        }
                    } else {
                        uint64_t num = is64 ? ((uint64_t(d[dr]) << 32) | uint64_t(d[dq])) : uint64_t(d[dq]);
                        uint64_t q = num / divisor;
                        uint64_t r = num % divisor;
                        if (q > 0xFFFFFFFFULL) {
                            sr |= SR_V;
                        } else {
                            d[dq] = uint32_t(q);
                            if (dr != dq) d[dr] = uint32_t(r);
                            if (d[dq] == 0) sr |= SR_Z;
                            if (d[dq] & 0x80000000u) sr |= SR_N;
                        }
                    }
                }
                cycles = 60;
            } else if ((op & 0xFFF0u) == 0x4E40u) {
                // TRAP #vector
                enterException(uint8_t(32 + (op & 0xFu)));
                cycles = 34;
            } else if ((op & 0xFFF8u) == 0x4E50u) {
                // LINK An, #disp16
                int16_t disp = int16_t(fetch16());
                push32(a[eaReg]);
                a[eaReg] = a[7];
                a[7] += uint32_t(int32_t(disp));
                cycles = 16;
            } else if ((op & 0xFFF8u) == 0x4E58u) {
                // UNLK An
                a[7] = a[eaReg];
                a[eaReg] = pop32();
                cycles = 12;
            } else if ((op & 0xFFF8u) == 0x4E60u) {
                // MOVE An, USP
                usp = a[eaReg];
                cycles = 4;
            } else if ((op & 0xFFF8u) == 0x4E68u) {
                // MOVE USP, An
                a[eaReg] = usp;
                cycles = 4;
            } else if (op == 0x4E70u) {
                // RESET
                cycles = 132;
            } else if (op == 0x4E71u) {
                // NOP
                cycles = 4;
            } else if (op == 0x4E72u) {
                // STOP #imm
                setSR(fetch16());
                stopped = true;
                cycles = 4;
            } else if (op == 0x4E73u) {
                // RTE (CPU32 4-word format-0 frame: SR, PC, Format/Vector)
                uint16_t newSr = pop16();
                uint32_t newPc = pop32();
                uint16_t fmtVec = pop16();
                uint8_t fmt = uint8_t(fmtVec >> 12);
                if (fmt == 2) (void)pop32(); // Format 2 has extra instruction address word
                setSR(newSr);
                pc = newPc & 0x00FFFFFFu;
                cycles = 20;
            } else if (op == 0x4E75u) {
                // RTS
                pc = pop32() & 0x00FFFFFFu;
                cycles = 16;
            } else if (op == 0x4E76u) {
                // TRAPV
                if (sr & SR_V) enterException(7);
                cycles = 4;
            } else if (op == 0x4E77u) {
                // RTR
                setCCR(uint8_t(pop16() & 0x1Fu));
                pc = pop32() & 0x00FFFFFFu;
                cycles = 20;
            } else if (op == 0x4E7Au || op == 0x4E7Bu) {
                // MOVEC (CPU32: VBR/SFC/DFC/USP)
                uint16_t ext = fetch16();
                bool isAddr = (ext & 0x8000u) != 0;
                uint8_t r = uint8_t((ext >> 12) & 7u);
                uint16_t creg = ext & 0x0FFFu;
                uint32_t& gp = isAddr ? a[r] : d[r];
                if (op == 0x4E7Au) { // Rc -> Rn
                    if (creg == 0x801u) gp = vbr;
                    else if (creg == 0x800u) gp = usp;
                    else gp = 0;
                } else { // Rn -> Rc
                    if (creg == 0x801u) vbr = gp;
                    else if (creg == 0x800u) usp = gp;
                }
                cycles = 10;
            } else if ((op & 0xFFC0u) == 0x4E80u) {
                // JSR <ea>
                EA ea = resolveEA(eaMode, eaReg, Size::Long);
                push32(pc);
                pc = ea.addr & 0x00FFFFFFu;
                cycles = 16;
            } else if ((op & 0xFFC0u) == 0x4EC0u) {
                // JMP <ea>
                EA ea = resolveEA(eaMode, eaReg, Size::Long);
                pc = ea.addr & 0x00FFFFFFu;
                cycles = 8;
            } else {
                illegalCount++; lastIllegalPc = opPc; lastIllegalOp = op;
            }
            break;
        }

        case 0x5: {
            // ADDQ / SUBQ / Scc / DBcc
            if ((op & 0x00C0u) == 0x00C0u) {
                uint8_t cc = uint8_t((op >> 8) & 0xFu);
                if (eaMode == 1) {
                    // DBcc Dn, <disp16>
                    uint32_t basePc = pc;
                    int16_t disp = int16_t(fetch16());
                    if (!testCond(cc)) {
                        uint16_t cnt = uint16_t((d[eaReg] & 0xFFFFu) - 1u);
                        d[eaReg] = (d[eaReg] & 0xFFFF0000u) | cnt;
                        if (cnt != 0xFFFFu) {
                            pc = uint32_t(int32_t(basePc) + int32_t(disp)) & 0x00FFFFFFu;
                        }
                    }
                    cycles = 10;
                } else {
                    // Scc <ea>
                    EA ea = resolveEA(eaMode, eaReg, Size::Byte);
                    writeEA(ea, Size::Byte, testCond(cc) ? 0xFFu : 0x00u);
                    cycles = 6;
                }
            } else {
                // ADDQ / SUBQ
                uint32_t q = regHi == 0 ? 8u : uint32_t(regHi);
                bool isSub = (op & 0x0100u) != 0;
                Size sz = decodeSize2(uint8_t((op >> 6) & 3u));
                if (eaMode == 1) {
                    // Address register: always 32-bit, no flags modified
                    a[eaReg] = isSub ? (a[eaReg] - q) : (a[eaReg] + q);
                } else {
                    EA ea = resolveEA(eaMode, eaReg, sz);
                    uint32_t dst = readEA(ea, sz);
                    uint32_t res = isSub ? doSub(q, dst, sz) : doAdd(q, dst, sz);
                    writeEA(ea, sz, res);
                }
                cycles = (sz == Size::Long) ? 8 : 4;
            }
            break;
        }

        case 0x6: {
            // BRA / BSR / Bcc
            uint8_t cc = uint8_t((op >> 8) & 0xFu);
            uint32_t basePc = pc;
            int32_t disp = int32_t(int8_t(op & 0xFFu));
            if (disp == 0) {
                disp = int32_t(int16_t(fetch16()));
            } else if ((op & 0xFFu) == 0xFFu) {
                // CPU32 32-bit displacement
                disp = int32_t(fetch32());
            }
            if (cc == 0x0) { // BRA
                pc = uint32_t(int32_t(basePc) + disp) & 0x00FFFFFFu;
                cycles = 10;
            } else if (cc == 0x1) { // BSR
                push32(pc);
                pc = uint32_t(int32_t(basePc) + disp) & 0x00FFFFFFu;
                cycles = 18;
            } else { // Bcc
                if (testCond(cc)) {
                    pc = uint32_t(int32_t(basePc) + disp) & 0x00FFFFFFu;
                    cycles = 10;
                } else {
                    cycles = 8;
                }
            }
            break;
        }

        case 0x7: {
            // MOVEQ #imm8, Dn
            uint32_t val = uint32_t(int32_t(int8_t(op & 0xFFu)));
            d[regHi] = val;
            setFlagsLogic(val, Size::Long);
            cycles = 4;
            break;
        }

        case 0x8: {
            // OR / DIVU.W / DIVS.W / SBCD
            uint8_t opmode = uint8_t((op >> 6) & 7u);
            if (opmode == 3) {
                // DIVU.W <ea>, Dn
                EA ea = resolveEA(eaMode, eaReg, Size::Word);
                uint16_t div = uint16_t(readEA(ea, Size::Word));
                if (div == 0) {
                    enterException(5);
                } else {
                    uint32_t q = d[regHi] / div;
                    uint32_t r = d[regHi] % div;
                    sr &= uint16_t(~(SR_C));
                    if (q > 0xFFFFu) {
                        sr |= SR_V;
                    } else {
                        d[regHi] = (r << 16) | (q & 0xFFFFu);
                        setFlagsLogic(q, Size::Word);
                    }
                }
                cycles = 70;
            } else if (opmode == 7) {
                // DIVS.W <ea>, Dn
                EA ea = resolveEA(eaMode, eaReg, Size::Word);
                int16_t div = int16_t(readEA(ea, Size::Word));
                if (div == 0) {
                    enterException(5);
                } else {
                    int64_t num = int64_t(int32_t(d[regHi]));
                    int64_t q = num / int64_t(div);
                    int64_t r = num % int64_t(div);
                    sr &= uint16_t(~(SR_C));
                    if (q < -32768 || q > 32767) {
                        sr |= SR_V;
                    } else {
                        d[regHi] = (uint32_t(uint16_t(r)) << 16) | uint32_t(uint16_t(q));
                        setFlagsLogic(uint32_t(uint16_t(q)), Size::Word);
                    }
                }
                cycles = 80;
            } else if (opmode == 4 && (eaMode == 0 || eaMode == 1)) {
                // SBCD
                uint8_t s = 0, t = 0;
                uint32_t dstAddr = 0;
                if (eaMode == 0) { s = uint8_t(d[eaReg]); t = uint8_t(d[regHi]); }
                else {
                    a[eaReg] -= (eaReg == 7) ? 2u : 1u; s = r8(a[eaReg]);
                    a[regHi] -= (regHi == 7) ? 2u : 1u; dstAddr = a[regHi]; t = r8(dstAddr);
                }
                int x = (sr & SR_X) ? 1 : 0;
                int lo = (t & 0xF) - (s & 0xF) - x;
                int b = 0;
                if (lo < 0) { lo += 10; b = 1; }
                int hi = ((t >> 4) & 0xF) - ((s >> 4) & 0xF) - b;
                bool c = false;
                if (hi < 0) { hi += 10; c = true; }
                uint8_t res = uint8_t(((hi & 0xF) << 4) | (lo & 0xF));
                if (eaMode == 0) d[regHi] = (d[regHi] & 0xFFFFFF00u) | res; else w8(dstAddr, res);
                if (c) sr |= (SR_C | SR_X); else sr &= uint16_t(~(SR_C | SR_X));
                if (res != 0) sr &= uint16_t(~SR_Z);
                cycles = 6;
            } else {
                // OR
                Size sz = decodeSize2(opmode & 3u);
                EA ea = resolveEA(eaMode, eaReg, sz);
                if (opmode < 4) {
                    uint32_t res = (d[regHi] & sizeMask(int(sz))) | readEA(ea, sz);
                    writeEA(EA{true, false, false, regHi, 0, 0}, sz, res);
                    setFlagsLogic(res, sz);
                } else {
                    uint32_t res = readEA(ea, sz) | (d[regHi] & sizeMask(int(sz)));
                    writeEA(ea, sz, res);
                    setFlagsLogic(res, sz);
                }
                cycles = (sz == Size::Long) ? 8 : 4;
            }
            break;
        }

        case 0x9: // SUB / SUBA / SUBX
        case 0xD: { // ADD / ADDA / ADDX
            bool isAdd = (top4 == 0xD);
            uint8_t opmode = uint8_t((op >> 6) & 7u);
            if (opmode == 3 || opmode == 7) {
                // ADDA / SUBA
                Size sz = (opmode == 3) ? Size::Word : Size::Long;
                EA ea = resolveEA(eaMode, eaReg, sz);
                uint32_t src = readEA(ea, sz);
                if (sz == Size::Word) src = uint32_t(int32_t(int16_t(src & 0xFFFFu)));
                a[regHi] = isAdd ? (a[regHi] + src) : (a[regHi] - src);
                cycles = 8;
            } else if ((op & 0x0100u) != 0 && (eaMode == 0 || eaMode == 1)) {
                // ADDX / SUBX
                Size sz = decodeSize2(opmode & 3u);
                uint32_t src = 0, dst = 0;
                uint32_t dstAddr = 0;
                if (eaMode == 0) {
                    src = d[eaReg] & sizeMask(int(sz));
                    dst = d[regHi] & sizeMask(int(sz));
                } else {
                    uint32_t dec = (sz == Size::Byte && eaReg == 7) ? 2u : uint32_t(int(sz));
                    a[eaReg] -= dec;
                    src = (sz == Size::Byte) ? r8(a[eaReg]) : (sz == Size::Word ? r16(a[eaReg]) : r32(a[eaReg]));
                    uint32_t dec2 = (sz == Size::Byte && regHi == 7) ? 2u : uint32_t(int(sz));
                    a[regHi] -= dec2;
                    dstAddr = a[regHi];
                    dst = (sz == Size::Byte) ? r8(dstAddr) : (sz == Size::Word ? r16(dstAddr) : r32(dstAddr));
                }
                bool oldZ = (sr & SR_Z) != 0;
                uint32_t res = isAdd ? doAdd(src, dst, sz, true, true) : doSub(src, dst, sz, true, true);
                if (res == 0 && oldZ) sr |= SR_Z; else sr &= uint16_t(~SR_Z);
                if (eaMode == 0) {
                    writeEA(EA{true, false, false, regHi, 0, 0}, sz, res);
                } else {
                    if (sz == Size::Byte) w8(dstAddr, uint8_t(res));
                    else if (sz == Size::Word) w16(dstAddr, uint16_t(res));
                    else w32(dstAddr, res);
                }
                cycles = 8;
            } else {
                // ADD / SUB
                Size sz = decodeSize2(opmode & 3u);
                EA ea = resolveEA(eaMode, eaReg, sz);
                if (opmode < 4) {
                    uint32_t src = readEA(ea, sz);
                    uint32_t dst = d[regHi] & sizeMask(int(sz));
                    uint32_t res = isAdd ? doAdd(src, dst, sz) : doSub(src, dst, sz);
                    writeEA(EA{true, false, false, regHi, 0, 0}, sz, res);
                } else {
                    uint32_t src = d[regHi] & sizeMask(int(sz));
                    uint32_t dst = readEA(ea, sz);
                    uint32_t res = isAdd ? doAdd(src, dst, sz) : doSub(src, dst, sz);
                    writeEA(ea, sz, res);
                }
                cycles = (sz == Size::Long) ? 8 : 4;
            }
            break;
        }

        case 0xB: {
            // CMP / CMPA / EOR / CMPM
            uint8_t opmode = uint8_t((op >> 6) & 7u);
            if (opmode == 3 || opmode == 7) {
                // CMPA
                Size sz = (opmode == 3) ? Size::Word : Size::Long;
                EA ea = resolveEA(eaMode, eaReg, sz);
                uint32_t src = readEA(ea, sz);
                if (sz == Size::Word) src = uint32_t(int32_t(int16_t(src & 0xFFFFu)));
                doCmp(src, a[regHi], Size::Long);
                cycles = 6;
            } else if (opmode < 3) {
                // CMP <ea>, Dn
                Size sz = decodeSize2(opmode);
                EA ea = resolveEA(eaMode, eaReg, sz);
                doCmp(readEA(ea, sz), d[regHi], sz);
                cycles = 4;
            } else if (eaMode == 1) {
                // CMPM (Ay)+, (Ax)+
                Size sz = decodeSize2(opmode & 3u);
                EA srcEa = resolveEA(3, eaReg, sz);
                EA dstEa = resolveEA(3, regHi, sz);
                doCmp(readEA(srcEa, sz), readEA(dstEa, sz), sz);
                cycles = 12;
            } else {
                // EOR Dn, <ea>
                Size sz = decodeSize2(opmode & 3u);
                EA ea = resolveEA(eaMode, eaReg, sz);
                uint32_t res = (readEA(ea, sz) ^ d[regHi]) & sizeMask(int(sz));
                writeEA(ea, sz, res);
                setFlagsLogic(res, sz);
                cycles = 6;
            }
            break;
        }

        case 0xC: {
            // AND / MULU.W / MULS.W / ABCD / EXG
            uint8_t opmode = uint8_t((op >> 6) & 7u);
            if (opmode == 3) {
                // MULU.W <ea>, Dn
                EA ea = resolveEA(eaMode, eaReg, Size::Word);
                uint32_t res = uint32_t(uint16_t(d[regHi])) * uint32_t(uint16_t(readEA(ea, Size::Word)));
                d[regHi] = res;
                setFlagsLogic(res, Size::Long);
                cycles = 40;
            } else if (opmode == 7) {
                // MULS.W <ea>, Dn
                EA ea = resolveEA(eaMode, eaReg, Size::Word);
                int32_t res = int32_t(int16_t(d[regHi])) * int32_t(int16_t(readEA(ea, Size::Word)));
                d[regHi] = uint32_t(res);
                setFlagsLogic(d[regHi], Size::Long);
                cycles = 40;
            } else if (opmode == 4 && (eaMode == 0 || eaMode == 1)) {
                // ABCD
                uint8_t s = 0, t = 0;
                uint32_t dstAddr = 0;
                if (eaMode == 0) { s = uint8_t(d[eaReg]); t = uint8_t(d[regHi]); }
                else {
                    a[eaReg] -= (eaReg == 7) ? 2u : 1u; s = r8(a[eaReg]);
                    a[regHi] -= (regHi == 7) ? 2u : 1u; dstAddr = a[regHi]; t = r8(dstAddr);
                }
                int x = (sr & SR_X) ? 1 : 0;
                int lo = (t & 0xF) + (s & 0xF) + x;
                int carry = 0;
                if (lo >= 10) { lo -= 10; carry = 1; }
                int hi = ((t >> 4) & 0xF) + ((s >> 4) & 0xF) + carry;
                bool c = false;
                if (hi >= 10) { hi -= 10; c = true; }
                uint8_t res = uint8_t(((hi & 0xF) << 4) | (lo & 0xF));
                if (eaMode == 0) d[regHi] = (d[regHi] & 0xFFFFFF00u) | res; else w8(dstAddr, res);
                if (c) sr |= (SR_C | SR_X); else sr &= uint16_t(~(SR_C | SR_X));
                if (res != 0) sr &= uint16_t(~SR_Z);
                cycles = 6;
            } else if ((op & 0x01F8u) == 0x0140u) {
                // EXG Dx, Dy
                uint32_t tmp = d[regHi]; d[regHi] = d[eaReg]; d[eaReg] = tmp;
                cycles = 6;
            } else if ((op & 0x01F8u) == 0x0148u) {
                // EXG Ax, Ay
                uint32_t tmp = a[regHi]; a[regHi] = a[eaReg]; a[eaReg] = tmp;
                cycles = 6;
            } else if ((op & 0x01F8u) == 0x0188u) {
                // EXG Dx, Ay
                uint32_t tmp = d[regHi]; d[regHi] = a[eaReg]; a[eaReg] = tmp;
                cycles = 6;
            } else {
                // AND
                Size sz = decodeSize2(opmode & 3u);
                EA ea = resolveEA(eaMode, eaReg, sz);
                if (opmode < 4) {
                    uint32_t res = (d[regHi] & sizeMask(int(sz))) & readEA(ea, sz);
                    writeEA(EA{true, false, false, regHi, 0, 0}, sz, res);
                    setFlagsLogic(res, sz);
                } else {
                    uint32_t res = readEA(ea, sz) & (d[regHi] & sizeMask(int(sz)));
                    writeEA(ea, sz, res);
                    setFlagsLogic(res, sz);
                }
                cycles = (sz == Size::Long) ? 8 : 4;
            }
            break;
        }

        case 0xE: {
            // Shifts and Rotates (ASL, ASR, LSL, LSR, ROXL, ROXR, ROL, ROR)
            bool isMem = ((op & 0x00C0u) == 0x00C0u);
            bool isLeft = (op & 0x0100u) != 0;
            uint8_t type = isMem ? uint8_t((op >> 9) & 3u) : uint8_t((op >> 3) & 3u);
            Size sz = isMem ? Size::Word : decodeSize2(uint8_t((op >> 6) & 3u));
            uint32_t mask = sizeMask(int(sz));
            uint32_t msb = msbMask(int(sz));

            uint32_t count = 1;
            EA ea{};
            if (isMem) {
                ea = resolveEA(eaMode, eaReg, Size::Word);
            } else {
                ea.isDataReg = true;
                ea.reg = eaReg;
                bool isRegCnt = (op & 0x0020u) != 0;
                count = isRegCnt ? (d[regHi] & 63u) : (regHi == 0 ? 8u : uint32_t(regHi));
            }

            uint32_t val = readEA(ea, sz) & mask;
            bool oldX = (sr & SR_X) != 0;
            bool outC = false;
            bool outV = false;
            bool setXFlag = (type != 3); // ROL/ROR do NOT affect X

            if (count == 0) {
                sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
                if (type == 2 && oldX) sr |= SR_C; // ROXL/ROXR count 0 sets C = X
                if (val == 0) sr |= SR_Z;
                if (val & msb) sr |= SR_N;
            } else {
                bool curX = oldX;
                bool fastShiftDone = false;
                const uint32_t bits = uint32_t(int(sz)) * 8u;
                if (!isMem && type == 1) {
                    if (isLeft && count < bits) {
                        outC = ((val >> (bits - count)) & 1u) != 0u;
                        val = (val << count) & mask;
                    }
                    if (isLeft && count == bits) {
                        outC = (val & 1u) != 0u;
                        val = 0u;
                    }
                    if (isLeft && count > bits) {
                        outC = false;
                        val = 0u;
                    }
                    if (!isLeft && count < bits) {
                        outC = ((val >> (count - 1u)) & 1u) != 0u;
                        val >>= count;
                    }
                    if (!isLeft && count == bits) {
                        outC = (val & msb) != 0u;
                        val = 0u;
                    }
                    if (!isLeft && count > bits) {
                        outC = false;
                        val = 0u;
                    }
                    curX = outC;
                    fastShiftDone = true;
                }
                if (!isMem && type == 0 && !isLeft) {
                    const bool neg = (val & msb) != 0u;
                    if (count < bits) {
                        int32_t sv = int32_t(val);
                        if (sz == Size::Byte) sv = int32_t(int8_t(val));
                        if (sz == Size::Word) sv = int32_t(int16_t(val));
                        outC = ((uint32_t(sv) >> (count - 1u)) & 1u) != 0u;
                        val = uint32_t(sv >> count) & mask;
                    }
                    if (count >= bits) {
                        outC = neg;
                        val = neg ? mask : 0u;
                    }
                    curX = outC;
                    fastShiftDone = true;
                }
                uint32_t i = 0u;
                while (!fastShiftDone && i < count) {
                    ++i;
                    if (type == 0) { // ASx
                        if (isLeft) {
                            bool prevMsb = (val & msb) != 0;
                            outC = prevMsb;
                            val = (val << 1) & mask;
                            if (((val & msb) != 0) != prevMsb) outV = true;
                        } else {
                            bool sign = (val & msb) != 0;
                            outC = (val & 1u) != 0;
                            val = (val >> 1) | (sign ? msb : 0u);
                        }
                        curX = outC;
                    } else if (type == 1) { // LSx
                        if (isLeft) {
                            outC = (val & msb) != 0;
                            val = (val << 1) & mask;
                        } else {
                            outC = (val & 1u) != 0;
                            val >>= 1;
                        }
                        curX = outC;
                    } else if (type == 2) { // ROXx
                        if (isLeft) {
                            bool nextC = (val & msb) != 0;
                            val = ((val << 1) | (curX ? 1u : 0u)) & mask;
                            outC = curX = nextC;
                        } else {
                            bool nextC = (val & 1u) != 0;
                            val = (val >> 1) | (curX ? msb : 0u);
                            outC = curX = nextC;
                        }
                    } else { // ROx
                        if (isLeft) {
                            outC = (val & msb) != 0;
                            val = ((val << 1) | (outC ? 1u : 0u)) & mask;
                        } else {
                            outC = (val & 1u) != 0;
                            val = (val >> 1) | (outC ? msb : 0u);
                        }
                    }
                }
                writeEA(ea, sz, val);
                sr &= uint16_t(~(SR_N | SR_Z | SR_V | SR_C));
                if (setXFlag) {
                    sr &= uint16_t(~SR_X);
                    if (curX) sr |= SR_X;
                }
                if (outC) sr |= SR_C;
                if (outV) sr |= SR_V;
                if (val == 0) sr |= SR_Z;
                if (val & msb) sr |= SR_N;
            }
            cycles = isMem ? 8 : int(6 + 2 * count);
            break;
        }

        default:
            // Line-A (0xA) / Line-F (0xF)
            illegalCount++;
            lastIllegalPc = opPc;
            lastIllegalOp = op;
            enterException(top4 == 0xA ? 10 : 11);
            cycles = 34;
            break;
    }

    totalCycles += uint64_t(cycles);
    return cycles;
}

int Cpu68331::stepBatch(int maxCycles, const bool* abortFlag) {
    if (maxCycles <= 0)
        return 0;
    if (stopped) {
        const int aligned = ((maxCycles + 3) >> 2) << 2;
        totalCycles += uint64_t(aligned);
        return aligned;
    }
    int elapsed = 0;
    while (elapsed < maxCycles && !stopped && (abortFlag == nullptr || !*abortFlag)) {
        if (pc >= 0x100526u && pc <= 0x100604u && (sr & SR_T) == 0u
            && bus_.fastRam != nullptr && bus_.fastRamBase == 0x100000u && bus_.fastRamSize >= 0x40000u
            && a[4] >= 0x100000u && a[4] <= 0x13B000u && a[7] >= 0x100100u && a[7] <= 0x13FFF0u) {
            uint8_t* const ram = bus_.fastRam;
            bool sigMatch = idleSigVerified_;
            if (!sigMatch) {
                sigMatch = loadBe32(ram + 0x05F0u) == 0x4A2C39A0u
                    && loadBe16(ram + 0x05F4u) == 0x6704u
                    && loadBe32(ram + 0x05FAu) == 0x4EBAFF2Au
                    && loadBe32(ram + 0x05FEu) == 0x4A6C033Cu
                    && loadBe16(ram + 0x0602u) == 0x67ECu
                    && loadBe32(ram + 0x0526u) == 0x48E70110u
                    && loadBe32(ram + 0x052Au) == 0x7E0047ECu
                    && loadBe32(ram + 0x052Eu) == 0x07426032u
                    && loadBe32(ram + 0x0532u) == 0x4A2B0013u
                    && loadBe32(ram + 0x0536u) == 0x6726202Cu
                    && loadBe32(ram + 0x053Au) == 0x1A96B0ABu
                    && loadBe32(ram + 0x053Eu) == 0x000C651Cu
                    && loadBe32(ram + 0x055Eu) == 0x524747EBu
                    && loadBe32(ram + 0x0562u) == 0x00140C47u
                    && loadBe32(ram + 0x0566u) == 0x00046DC8u
                    && loadBe32(ram + 0x056Au) == 0x4CDF0880u
                    && loadBe16(ram + 0x056Eu) == 0x4E75u;
                idleSigVerified_ = sigMatch;
            }
            const uint32_t a4Off = a[4] - 0x100000u;
            if (sigMatch && ram[a4Off + 0x39A0u] == 0u && loadBe16(ram + a4Off + 0x033Cu) == 0u) {
                const uint32_t tickNow = loadBe32(ram + a4Off + 0x1A96u);
                uint8_t enabledMask = 0u;
                bool anyDue = false;
                uint32_t k = 0u;
                while (k < 4u) {
                    const uint32_t eOff = a4Off + 0x0742u + k * 0x14u;
                    const uint8_t en = ram[eOff + 0x13u];
                    if (en != 0u) {
                        enabledMask |= uint8_t(1u << k);
                        if ((en & 0x80u) != 0u || tickNow >= loadBe32(ram + eOff + 0x0Cu))
                            anyDue = true;
                    }
                    ++k;
                }
                if (!anyDue && idleCalibCycles_[enabledMask] == 0 && pc == 0x1005F0u && (maxCycles - elapsed) >= 380) {
                    const uint64_t c0 = totalCycles;
                    const uint32_t baseSp = a[7];
                    IdleStep* const steps = idleSteps_[enabledMask];
                    int n = 0;
                    bool ok = true;
                    while (n < 64 && !stopped && (abortFlag == nullptr || !*abortFlag)) {
                        const int32_t spDiff = int32_t(a[7]) - int32_t(baseSp);
                        if (spDiff != 0 && spDiff != -4 && spDiff != -12) {
                            ok = false;
                            break;
                        }
                        IdleStep& st = steps[n];
                        st.pc = pc;
                        st.spOff = int8_t(spDiff);
                        st.a4RelA3 = (spDiff == -12 && pc != 0x10052Au && pc != 0x10052Cu) ? uint16_t(a[3] - a[4]) : 0u;
                        st.d7Val = (spDiff == -12 && pc != 0x10052Au) ? int8_t(d[7]) : int8_t(-1);
                        st.loadsD0 = (pc == 0x100538u) ? 1u : 0u;
                        st.clearsX = (pc == 0x10055Eu) ? 1u : 0u;
                        st.ccr4 = uint8_t(sr & 0x0Fu);
                        st.pre3Cyc = 0u;
                        st.atomicCyc = 0u;
                        const int sc = step();
                        st.cyc = uint8_t(sc);
                        elapsed += sc;
                        ++n;
                        if (pc == 0x1005F0u)
                            break;
                    }
                    if (ok && pc == 0x1005F0u && n > 0 && !stopped && (abortFlag == nullptr || !*abortFlag)) {
                        int si = 0;
                        while (si < n) {
                            if (steps[si].pc == 0x100538u && si + 4 < n) {
                                const uint8_t p3 = uint8_t(steps[si].cyc + steps[si + 1].cyc + steps[si + 2].cyc);
                                steps[si].pre3Cyc = p3;
                                steps[si].atomicCyc = uint8_t(p3 + steps[si + 3].cyc);
                                steps[si + 1].atomicCyc = 0xFFu;
                                steps[si + 2].atomicCyc = 0xFFu;
                                steps[si + 3].atomicCyc = 0xFFu;
                            }
                            ++si;
                        }
                        idleCalibCycles_[enabledMask] = int(totalCycles - c0);
                        idleCalibIns_[enabledMask] = n;
                    }
                }
                if (!anyDue && elapsed < maxCycles && idleCalibCycles_[enabledMask] > 0
                    && !stopped && (abortFlag == nullptr || !*abortFlag)) {
                    const IdleStep* const steps = idleSteps_[enabledMask];
                    const int ins = idleCalibIns_[enabledMask];
                    auto stepMatches = [&](int idx) -> bool {
                        const IdleStep& st = steps[idx];
                        if (st.pc != pc || st.atomicCyc == 0xFFu) return false;
                        if (st.d7Val >= 0 && d[7] != uint32_t(st.d7Val)) return false;
                        if (st.a4RelA3 != 0u && a[3] != a[4] + uint32_t(st.a4RelA3)) return false;
                        const uint32_t bSp = uint32_t(int32_t(a[7]) - int32_t(st.spOff));
                        return bSp >= 0x100100u && bSp <= 0x13FFF0u
                            && (st.spOff == 0 || loadBe32(ram + (bSp - 0x100000u) - 4u) == 0x001005FEu);
                    };
                    int curS = -1;
                    if (idleLastMask_ == enabledMask && int(idleLastStep_) < ins && stepMatches(int(idleLastStep_))) {
                        curS = int(idleLastStep_);
                    }
                    int si = 0;
                    while (curS < 0 && si < ins) {
                        if (stepMatches(si)) {
                            curS = si;
                            break;
                        }
                        ++si;
                    }
                    if (curS >= 0) {
                        const uint32_t baseSp = uint32_t(int32_t(a[7]) - int32_t(steps[curS].spOff));
                        const uint32_t bOff = baseSp - 0x100000u;
                        uint32_t savedA3 = a[3];
                        uint32_t savedD7 = d[7];
                        if (steps[curS].spOff == -12) {
                            savedA3 = loadBe32(ram + bOff - 8u);
                            savedD7 = loadBe32(ram + bOff - 12u);
                        }
                        const int cyc = idleCalibCycles_[enabledMask];
                        const int fullIters = (maxCycles - elapsed) / cyc;
                        bool advanced = false;
                        if (fullIters > 0) {
                            storeBe32(ram + bOff - 4u, 0x001005FEu);
                            storeBe32(ram + bOff - 8u, savedA3);
                            storeBe32(ram + bOff - 12u, savedD7);
                            if (enabledMask != 0u)
                                d[0] = tickNow;
                            sr &= uint16_t(~SR_X);
                            elapsed += fullIters * cyc;
                            totalCycles += uint64_t(fullIters) * uint64_t(cyc);
                            totalInstructions += uint64_t(fullIters) * uint64_t(ins);
                            advanced = true;
                        }
                        while (elapsed < maxCycles) {
                            const IdleStep& st = steps[curS];
                            if (st.atomicCyc > 0u) {
                                if (elapsed + int(st.pre3Cyc) >= maxCycles)
                                    break;
                                d[0] = tickNow;
                                sr &= uint16_t(~SR_X);
                                elapsed += int(st.atomicCyc);
                                totalCycles += uint64_t(st.atomicCyc);
                                totalInstructions += 4u;
                                curS += 4;
                                advanced = true;
                                continue;
                            }
                            const int nextS = (curS + 1 == ins) ? 0 : (curS + 1);
                            const int8_t nextSpOff = steps[nextS].spOff;
                            if (st.spOff == 0 && nextSpOff == -4)
                                storeBe32(ram + bOff - 4u, 0x001005FEu);
                            if (st.spOff == -4 && nextSpOff == -12) {
                                storeBe32(ram + bOff - 8u, savedA3);
                                storeBe32(ram + bOff - 12u, savedD7);
                            }
                            if (st.loadsD0 != 0u)
                                d[0] = tickNow;
                            if (st.clearsX != 0u)
                                sr &= uint16_t(~SR_X);
                            elapsed += int(st.cyc);
                            totalCycles += uint64_t(st.cyc);
                            totalInstructions += 1u;
                            curS = nextS;
                            advanced = true;
                        }
                        if (advanced) {
                            const IdleStep& fin = steps[curS];
                            pc = fin.pc;
                            a[7] = uint32_t(int32_t(baseSp) + int32_t(fin.spOff));
                            a[3] = (fin.a4RelA3 != 0u) ? (a[4] + uint32_t(fin.a4RelA3)) : savedA3;
                            d[7] = (fin.d7Val >= 0) ? uint32_t(fin.d7Val) : savedD7;
                            sr = uint16_t((sr & 0xFFF0u) | fin.ccr4);
                            idleLastMask_ = enabledMask;
                            idleLastStep_ = uint8_t(curS);
                            if (elapsed >= maxCycles)
                                continue;
                        }
                    }
                }
            }
        }
        elapsed += step();
    }
    return elapsed;
}

} // namespace nl1
