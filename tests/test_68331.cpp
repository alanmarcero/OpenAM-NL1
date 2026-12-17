#include "Cpu68331.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

struct FlatBus {
    std::vector<uint8_t> mem;
    explicit FlatBus(size_t sz) : mem(sz, 0) {}
    void w16(uint32_t a, uint16_t v) { mem[a] = uint8_t(v >> 8); mem[a + 1] = uint8_t(v & 0xFF); }
    void w32(uint32_t a, uint32_t v) { w16(a, uint16_t(v >> 16)); w16(a + 2, uint16_t(v & 0xFFFF)); }

    static uint8_t r8(void* c, uint32_t a) { auto* b = static_cast<FlatBus*>(c); return a < b->mem.size() ? b->mem[a] : 0; }
    static uint16_t r16(void* c, uint32_t a) { return uint16_t((uint16_t(r8(c, a)) << 8) | r8(c, a + 1)); }
    static uint32_t r32(void* c, uint32_t a) { return (uint32_t(r16(c, a)) << 16) | r16(c, a + 2); }
    static void wr8(void* c, uint32_t a, uint8_t v) { auto* b = static_cast<FlatBus*>(c); if (a < b->mem.size()) b->mem[a] = v; }
    static void wr16(void* c, uint32_t a, uint16_t v) { wr8(c, a, uint8_t(v >> 8)); wr8(c, a + 1, uint8_t(v & 0xFF)); }
    static void wr32(void* c, uint32_t a, uint32_t v) { wr16(c, a, uint16_t(v >> 16)); wr16(c, a + 2, uint16_t(v & 0xFFFF)); }
};

int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::fprintf(stderr, "FAIL: %s\n", msg); failures++; } } while(0)

} // namespace

int main() {
    FlatBus ram(65536);
    // Reset vector: SSP=0x008000, PC=0x000100
    ram.w32(0x0000, 0x00008000u);
    ram.w32(0x0004, 0x00000100u);
    // Vector 25 (Autovector 1 / custom vector 12 @ 0x30): handler at 0x000200
    ram.w32(0x0030, 0x00000200u);

    // Program @ 0x0100:
    //   MOVEQ #10, D0        (700A)
    //   MOVEQ #3, D1         (7203)
    //   ADD.L D1, D0         (D081) -> D0 = 13
    //   MULS.L D1, D0        (4C01 0800) -> D0 = 39
    //   EXTB.L D2            (49C2) after MOVEQ #-5, D2 (74FB) -> 0xFFFFFFFB
    //   MOVE.W #$2000, SR    (46FC 2000) -> enable IPL 0
    //   NOP                  (4E71)
    uint32_t p = 0x0100;
    ram.w16(p, 0x700A); p += 2;
    ram.w16(p, 0x7203); p += 2;
    ram.w16(p, 0xD081); p += 2;
    ram.w16(p, 0x4C01); p += 2; ram.w16(p, 0x0800); p += 2; // MULS.L D1, D0
    ram.w16(p, 0x74FB); p += 2;
    ram.w16(p, 0x49C2); p += 2; // EXTB.L D2
    ram.w16(p, 0x46FC); p += 2; ram.w16(p, 0x2000); p += 2; // MOVE #$2000, SR
    ram.w16(p, 0x4E71); p += 2; // NOP

    // ISR @ 0x0200:
    //   ADDQ.L #1, D5        (5285)
    //   RTE                  (4E73)
    ram.w16(0x0200, 0x5285);
    ram.w16(0x0202, 0x4E73);

    nl1::Cpu68331 cpu;
    nl1::Cpu68331::Bus bus{&ram, FlatBus::r8, FlatBus::r16, FlatBus::r32, FlatBus::wr8, FlatBus::wr16, FlatBus::wr32};
    cpu.setBus(bus);
    cpu.reset();

    CHECK(cpu.pc == 0x0100u && cpu.a[7] == 0x8000u, "Reset SSP/PC");
    for (int i = 0; i < 7; ++i) cpu.step();
    CHECK(cpu.d[0] == 39u, "ADD.L + CPU32 MULS.L (13 * 3 == 39)");
    CHECK(cpu.d[2] == 0xFFFFFFFBu, "CPU32 EXTB.L sign extension");
    CHECK((cpu.sr & 0x0700u) == 0u, "MOVE #$2000, SR lowers IPL");

    // Trigger CPU32 Format-0 vectored interrupt (Level 1, Vector 12)
    cpu.requestInterrupt(1, 12);
    CHECK(cpu.pc == 0x0200u && cpu.a[7] == 0x7FF8u, "CPU32 4-word Format-0 exception frame");
    cpu.step(); // ADDQ.L #1, D5
    cpu.step(); // RTE restores PC and SP
    CHECK(cpu.d[5] == 1u && cpu.a[7] == 0x8000u, "ISR execution & CPU32 RTE frame unwind");
    CHECK(cpu.illegalCount == 0, "Zero illegal opcodes");

    // Wave 2C regressions: EXTB.L with dirty upper bits, MULS.L/MULU.L 32-bit N/Z, DIVS INT_MIN/-1
    ram.w16(0x0300, 0x49C0); // EXTB.L D0
    ram.w16(0x0302, 0x4C01); ram.w16(0x0304, 0x0800); // MULS.L D1, D0
    ram.w16(0x0306, 0x4C01); ram.w16(0x0308, 0x0000); // MULU.L D1, D0
    ram.w16(0x030A, 0x81C1); // DIVS.W D1, D0
    ram.w16(0x030C, 0x4C41); ram.w16(0x030E, 0x0C02); // DIVS.L D1, D2:D0
    cpu.pc = 0x0300; cpu.d[0] = 0x80000000u; cpu.sr = 0x2700u; cpu.step();
    CHECK(cpu.d[0] == 0u && (cpu.sr & nl1::Cpu68331::SR_Z) != 0u, "EXTB.L clears dirty upper bits and sets Z");
    cpu.d[0] = 0x000000FFu; cpu.d[1] = 0xD829830Bu; cpu.sr = 0x2700u; cpu.step();
    CHECK((cpu.sr & 0x0Fu) == nl1::Cpu68331::SR_V, "MULS.L 32-bit sets N from 32-bit Dl, not 64-bit product");
    cpu.d[0] = 0x80000000u; cpu.d[1] = 0xC13FAF0Eu; cpu.sr = 0x2700u; cpu.step();
    CHECK((cpu.sr & 0x0Fu) == (nl1::Cpu68331::SR_V | nl1::Cpu68331::SR_Z), "MULU.L 32-bit sets Z from 32-bit Dl");
    cpu.d[0] = 0x80000000u; cpu.d[1] = 0xFFFFu; cpu.sr = 0x2700u; cpu.step();
    CHECK((cpu.sr & nl1::Cpu68331::SR_V) != 0u && cpu.d[0] == 0x80000000u, "DIVS.W INT32_MIN/-1 sets V without crash");
    cpu.d[2] = 0x80000000u; cpu.d[0] = 0u; cpu.d[1] = 0xFFFFFFFFu; cpu.sr = 0x2700u; cpu.step();
    CHECK((cpu.sr & nl1::Cpu68331::SR_V) != 0u, "DIVS.L INT64_MIN/-1 sets V without crash");

    // Wave 5D regressions: ABCD/SBCD -(A7) word-aligned step-2, LINK.L, CHK.L
    ram.mem[0x0FFE] = 0x12u; ram.mem[0x0FFC] = 0x34u;
    ram.w16(0x0320, 0xCF0Fu); // ABCD -(A7), -(A7)
    ram.w16(0x0322, 0x8F0Fu); // SBCD -(A7), -(A7)
    ram.w16(0x0324, 0x480Au); ram.w32(0x0326, 0xFFFFFFF0u); // LINK.L A2, #-16
    ram.w16(0x032A, 0x4300u); // CHK.L D0, D1
    ram.w32(6u * 4u, 0x0400u);
    cpu.pc = 0x0320u; cpu.a[7] = 0x1000u; cpu.sr = 0x2700u; cpu.step();
    CHECK(cpu.a[7] == 0x0FFCu && ram.mem[0x0FFC] == 0x46u, "ABCD -(A7),-(A7) steps A7 by 2 each");
    ram.mem[0x0FFA] = 0x15u; ram.mem[0x0FF8] = 0x40u;
    cpu.sr = 0x2700u; cpu.step();
    CHECK(cpu.a[7] == 0x0FF8u && ram.mem[0x0FF8] == 0x25u, "SBCD -(A7),-(A7) steps A7 by 2 each");
    cpu.a[2] = 0x12345678u; cpu.a[7] = 0x2000u; cpu.step();
    CHECK(cpu.a[2] == 0x1FFCu && cpu.a[7] == 0x1FECu && cpu.pc == 0x032Au, "LINK.L A2, #-16");
    cpu.d[0] = 100u; cpu.d[1] = 200u; cpu.sr = 0x2700u; cpu.step();
    CHECK(cpu.pc == 0x0400u && (cpu.sr & nl1::Cpu68331::SR_N) == 0u, "CHK.L traps when Dn > bound");

    std::printf("test_68331: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
