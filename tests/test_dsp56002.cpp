#include "Dsp56002.h"
#include <cmath>
#include <cstdio>

namespace {
int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::fprintf(stderr, "FAIL: %s\n", msg); failures++; } } while(0)
} // namespace

int main() {
    nl1::Dsp56002 dsp;

    // 1. Verify internal 256-word Sine ROM @ Y:$0100..$01FF
    CHECK(dsp.readY(0x0100) == 0x000000u, "Sine ROM Y:$0100 == 0");
    CHECK(dsp.readY(0x0140) == 0x7FFFFFu, "Sine ROM Y:$0140 == +1.0 (0x7FFFFF)");
    CHECK(dsp.readY(0x01C0) == 0x800001u || dsp.readY(0x01C0) == 0x800000u, "Sine ROM Y:$01C0 == -1.0");

    // 2. Boot a tiny DSP56002 program via HI08 Host Boot Mode 2:
    //    P:$000: MOVE #$400000, X0   -> test fractional 0.5 * 0.5 = 0.25 (0x200000)
    //    P:$000: MPY X0, X0, A       (0x200080) with X0=0x400000 -> A1 = 0x200000
    //    P:$001: MAC X0, Y0, A       (0x2000D2) with Y0=0x400000 -> A1 = 0x400000
    //    P:$002: MOVEP A, X:$FFEF    (0x08CE2F) -> SSI TX = 0x400000
    auto sendBootWord = [&](uint32_t w) {
        dsp.hostWrite(5, uint8_t((w >> 16) & 0xFFu));
        dsp.hostWrite(6, uint8_t((w >> 8) & 0xFFu));
        dsp.hostWrite(7, uint8_t(w & 0xFFu));
    };
    sendBootWord(0x200080u); // MPY +X0, X0, A
    sendBootWord(0x2000D2u); // MAC +Y0, X0, A
    sendBootWord(0x08CE2Fu); // MOVEP A, X:$FFEF (SSI TX)
    dsp.hostWrite(0, 0x08u); // Set ICR HF0 -> terminate Host Boot Mode 2, start running at P:$000

    CHECK(dsp.isRunning() && !dsp.isBootMode() && dsp.bootWordCount() == 3, "HI08 Host Boot Mode 2");

    dsp.x0_ = 0x400000u; // +0.5
    dsp.y0_ = 0x400000u; // +0.5
    dsp.setSsiTxReady(true);
    int32_t ssiOut = 0;
    bool gotTx = dsp.runUntilSsiTx(16, ssiOut);
    CHECK(gotTx && ssiOut == 0x400000, "Fractional MPY + MAC + SSI TX (0.5*0.5 + 0.5*0.5 == 0.5)");

    // 3. Test Dual XY parallel move (Wy=bit 22, Wx=bit 15) + Modulo addressing (M0=3 -> mod 4)
    dsp.reset();
    dsp.writeX(0x0010, 0x112233u);
    dsp.writeY(0x0020, 0x445566u);
    // Dual XY: Wy=1 (read Y -> Y0), Wx=1 (read X -> X0), R0+, R4+, NOP ALU:
    // bit23=1, bit22(Wy)=1, mmy=3(21..20=11), ee=0(X0), ff=0(Y0), bit15(Wx)=1, rry=0(R4), mmx=3(12..11=11), rrx=0(R0)
    // = 1111 0000 1001 1000 0000 0000 = 0xF09800
    sendBootWord(0xF09800u);
    sendBootWord(0x08CE2Fu);
    dsp.hostWrite(0, 0x08u);
    dsp.r_[0] = 0x0013; // End of mod-4 buffer 0x0010..0x0013
    dsp.r_[4] = 0x0020;
    dsp.writeP(0x0010, 0); // dummy
    // Set M0 = 3 (modulo 4) via MOVEC / direct register? Use writeP + MOVEC #3, M0 (0x0503A0 + reg 0x20 -> 0x0503A0)
    dsp.reset();
    dsp.writeX(0x0013, 0x112233u);
    dsp.writeY(0x0020, 0x445566u);
    sendBootWord(0x0503A0u); // MOVEC #$03, M0 (buffer size = 4)
    sendBootWord(0xF09800u); // MOVE X:(R0)+, X0  Y:(R4)+, Y0
    dsp.hostWrite(0, 0x08u);
    dsp.r_[0] = 0x0013;
    dsp.r_[4] = 0x0020;
    dsp.step(); // MOVEC #$03, M0
    dsp.step(); // Dual XY move
    CHECK(dsp.x0_ == 0x112233u && dsp.y0_ == 0x445566u, "Dual XY simultaneous X:(R0)+ & Y:(R4)+ read");
    CHECK(dsp.r_[0] == 0x0010u && dsp.r_[4] == 0x0021u, "Modulo AGU wraparound (R0: 0x0013 -> 0x0010 with M0=3)");
    CHECK(dsp.getUnknownOpCount() == 0, "Zero unknown DSP56002 opcodes");

    // 4. Regression checks: A2 sign extension, BCLR #n, D (bit 6 = 1), MAC overflow V|L, fast-path Jcc/JMP/R-update
    {
        dsp.reset();
        // A2 = 0xFF -> read A2 into X0 (0x214400: MOVE A2, X0; src=0x0A, dst=0x04)
        sendBootWord(0x214400u);
        // BCLR #1, X0 (0x0AC441: 0000 1010 1100 0100 0100 0001)
        sendBootWord(0x0AC441u);
        // JMP $004 (0x0C0004)
        sendBootWord(0x0C0004u);
        sendBootWord(0x000000u); // skipped
        // MOVEP A, X:$FFEF (0x08CE2F)
        sendBootWord(0x08CE2Fu);
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = -1LL; // A2 = 0xFF
        dsp.setSsiTxReady(true);
        int32_t out = 0;
        CHECK(dsp.runUntilSsiTx(16, out), "Fast-path A2/BCLR/JMP/MOVEP executed");
        CHECK(dsp.x0_ == 0xFFFFFDu, "A2 sign-extended to 0xFFFFFF and BCLR #1 cleared bit 1");

        // MAC 56-bit positive overflow sets SR_V | SR_L
        dsp.reset();
        sendBootWord(0x200082u); // MAC +X0, X0, A
        sendBootWord(0x08CE2Fu);
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = (1LL << 55) - 1;
        dsp.x0_ = 0x400000u; // +0.5 -> prod = +0.25 -> overflows 56-bit signed!
        dsp.sr_ = 0x0300u;
        dsp.setSsiTxReady(true);
        CHECK(dsp.runUntilSsiTx(8, out), "MAC overflow SSI TX");
        CHECK((dsp.sr_ & (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L)) == (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L),
              "MAC 56-bit overflow sets SR_V and SR_L");

        // TST preserves C; RND and ABS set V|L on overflow; S1 scales up / S0 scales down; L:$10->A10 sign-extends 56-bit
        dsp.reset();
        sendBootWord(0x200003u); // TST A
        sendBootWord(0x200011u); // RND A
        sendBootWord(0x08CE2Fu);
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = 0x007FFFFFFFFFFFFELL;
        dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_C;
        dsp.step();
        CHECK((dsp.sr_ & nl1::Dsp56002::SR_C) != 0, "TST A preserves SR_C");
        dsp.step();
        CHECK(dsp.a_ == -0x0080000000000000LL &&
              (dsp.sr_ & (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L)) == (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L),
              "RND A sets V|L on 56-bit overflow");

        dsp.reset();
        sendBootWord(0x200026u); // ABS A
        sendBootWord(0x409000u); // MOVE L:$10, A10
        sendBootWord(0x200000u);
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = -0x0080000000000000LL;
        dsp.sr_ = 0x0300u;
        dsp.step();
        CHECK((dsp.sr_ & (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L)) == (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L),
              "ABS -2^55 sets V|L");
        dsp.a_ = -1LL << 48; // A2 = 0xFF (negative)
        dsp.writeX(0x10, 0x123456u);
        dsp.writeY(0x10, 0x789ABCu);
        dsp.step();
        CHECK(dsp.a_ < 0 && ((dsp.a_ >> 48) & 0xFFLL) == 0xFFLL &&
              ((dsp.a_ >> 24) & 0xFFFFFFLL) == 0x123456LL &&
              (dsp.a_ & 0xFFFFFFLL) == 0x789ABCLL,
              "MOVE L:$10, A10 preserves negative 56-bit sign extension");

        // SR_S1 scales UP (<<1), SR_S0 scales DOWN (>>1)
        dsp.reset();
        sendBootWord(0x21C400u); // MOVE A, X0
        sendBootWord(0x21C400u); // MOVE A, X0
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = int64_t(0x200000) << 24;
        dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_S1;
        dsp.step();
        CHECK(dsp.x0_ == 0x400000u, "SR_S1 scales accumulator UP (<<1)");
        dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_S0;
        dsp.step();
        CHECK(dsp.x0_ == 0x100000u, "SR_S0 scales accumulator DOWN (>>1)");

        // Wave 2C regressions: SBC X / ADC Y / SBC Y, DIV negative divisor C=!res[55], S0/S1 RND
        dsp.reset();
        sendBootWord(0x200025u); // SBC X, A
        sendBootWord(0x200031u); // ADC Y, A
        sendBootWord(0x200035u); // SBC Y, A
        sendBootWord(0x018040u); // DIV X0, A
        sendBootWord(0x200011u); // RND A
        sendBootWord(0x200011u); // RND A
        sendBootWord(0x20001Du); // MAX A, B
        sendBootWord(0x200015u); // MAXM A, B
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = 0x1000000LL; dsp.x1_ = 0; dsp.x0_ = 1; dsp.sr_ = 0x0301u; // C=1
        dsp.step();
        CHECK(dsp.a_ == 0x0FFFFFELL, "SBC X, A subtracts X and borrow");
        dsp.a_ = 0x1000000LL; dsp.y1_ = 0xFFFFFFu; dsp.y0_ = 0xFFFFFFu; dsp.sr_ = 0x0301u; // Y=-1, C=1
        dsp.step();
        CHECK(dsp.a_ == 0x1000000LL && (dsp.sr_ & 1u) != 0u, "ADC Y, A sets carry when Y=-1 and C=1");
        dsp.a_ = 0x1000000LL; dsp.y1_ = 0xFFFFFFu; dsp.y0_ = 0xFFFFFFu; dsp.sr_ = 0x0301u;
        dsp.step();
        CHECK(dsp.a_ == 0x1000000LL && (dsp.sr_ & 1u) != 0u, "SBC Y, A sets borrow when Y=-1 and C=1");
        dsp.a_ = 0x00100000000000LL; dsp.x0_ = 0xA00000u; dsp.sr_ = 0x0300u; // +0.125 / -0.75 -> rem=-0.5 < 0 -> C=0
        dsp.step();
        CHECK((dsp.sr_ & 1u) == 0u, "DIV S, A clears C when bit 55 of result is set (negative divisor)");
        dsp.a_ = 0x00000001000000LL; dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_S0;
        dsp.step();
        CHECK(dsp.a_ == 0, "RND A respects SR_S0 scaling mode (tie-to-even at bit 24)");
        dsp.a_ = 0x00000000500000LL; dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_S1;
        dsp.step();
        CHECK(dsp.a_ == 0x00000000800000LL, "RND A respects SR_S1 scaling mode (bit 22)");
        dsp.a_ = -0x00100000000000LL; dsp.b_ = 0x00040000000000LL; dsp.sr_ = 0x0300u;
        dsp.step();
        CHECK(dsp.b_ == 0x00040000000000LL && (dsp.sr_ & 1u) == 0u, "MAX A, B (0x1D) keeps larger signed B when A < B");
        dsp.a_ = -0x00100000000000LL; dsp.b_ = 0x00040000000000LL; dsp.sr_ = 0x0300u;
        dsp.step();
        CHECK(dsp.b_ == -0x00100000000000LL && (dsp.sr_ & 1u) != 0u, "MAXM A, B (0x15) picks larger-magnitude negative A");

        // Wave 3A regressions: MOVE #xx, D shifts <<16 only for X0..Y1 and A/B (not A0..B2);
        // parallel move to A2/B2 takes precedence over ALU write in execParallelMove.
        dsp.reset();
        sendBootWord(0x283400u); // MOVE #$34, A0 -> LSBs (0x000034)
        sendBootWord(0x2C5600u); // MOVE #$56, A1 -> LSBs (0x000056)
        sendBootWord(0x2A7810u); // ADD B, A  #$78, A2 -> A2=0x78 (LSBs, not overwritten by ADD)
        sendBootWord(0x241200u); // MOVE #$12, X0 -> MSBs (0x120000)
        sendBootWord(0x2E8000u); // MOVE #$80, A  -> MSBs sign-extended (-0.5)
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = 0; dsp.b_ = int64_t(0x111111) << 24;
        dsp.step();
        CHECK((dsp.a_ & 0xFFFFFFLL) == 0x000034LL, "MOVE #$34, A0 loads 8 LSBs");
        dsp.step();
        CHECK(((dsp.a_ >> 24) & 0xFFFFFFLL) == 0x000056LL, "MOVE #$56, A1 loads 8 LSBs");
        dsp.step();
        CHECK(((dsp.a_ >> 48) & 0xFFLL) == 0x78LL && ((dsp.a_ >> 24) & 0xFFFFFFLL) == 0x000056LL,
              "ADD B, A  #$78, A2 loads A2 LSBs and suppresses ALU overwrite");
        dsp.step();
        CHECK(dsp.x0_ == 0x120000u, "MOVE #$12, X0 loads 8 MSBs");
        dsp.step();
        CHECK(dsp.a_ == (int64_t(-0x800000) << 24), "MOVE #$80, A loads 8 MSBs sign-extended");

        // Wave 3B regressions: MOVE A, L:$10 48-bit saturation; E/U under SR_S0/SR_S1
        dsp.reset();
        sendBootWord(0x481000u); // MOVE A, L:$10
        sendBootWord(0x481000u); // MOVE A, L:$10
        sendBootWord(0x200003u); // TST A
        sendBootWord(0x200003u); // TST A
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = 0x0123456789ABCDELL; dsp.sr_ = 0x0300u; dsp.step();
        CHECK(dsp.readX(0x10) == 0x7FFFFFu && dsp.readY(0x10) == 0xFFFFFFu && (dsp.sr_ & nl1::Dsp56002::SR_L) != 0u,
              "MOVE A, L:$10 saturates positive overflow to $7FFFFF:$FFFFFF");
        dsp.a_ = -0x0123456789ABCDELL; dsp.sr_ = 0x0300u; dsp.step();
        CHECK(dsp.readX(0x10) == 0x800000u && dsp.readY(0x10) == 0x000000u && (dsp.sr_ & nl1::Dsp56002::SR_L) != 0u,
              "MOVE A, L:$10 saturates negative overflow to $800000:$000000");
        dsp.a_ = 1LL << 46; dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_S0; dsp.step();
        CHECK((dsp.sr_ & (nl1::Dsp56002::SR_E | nl1::Dsp56002::SR_U)) == nl1::Dsp56002::SR_U,
              "TST A E/U shifts with SR_S0");
        dsp.a_ = 1LL << 46; dsp.sr_ = 0x0300u | nl1::Dsp56002::SR_S1; dsp.step();
        CHECK((dsp.sr_ & (nl1::Dsp56002::SR_E | nl1::Dsp56002::SR_U)) == nl1::Dsp56002::SR_E,
              "TST A E/U shifts with SR_S1");

        // Wave 4A regressions: ADDL/SUBL shift overflow sets V|L; JSCLR/JSSET (0x0B) jumps/pushes without mutating reg
        dsp.reset();
        sendBootWord(0x200012u); // ADDL B, A (A = 2*A + B)
        sendBootWord(0x200016u); // SUBL B, A (A = 2*A - B)
        sendBootWord(0x0BC420u); // JSSET #0, X0, $0020 (taken -> pushes PC=4, SR)
        sendBootWord(0x000020u);
        sendBootWord(0x0BC400u); // JSCLR #0, X0, $0030 (not taken -> consumes target, PC=6)
        sendBootWord(0x000030u);
        sendBootWord(0x0B1080u); // JSCLR #0, X:$10, $0040 (taken when X:$10 bit0=0)
        sendBootWord(0x000040u);
        sendBootWord(0x0B10A0u); // JSSET #0, X:$10, $0050 (not taken when X:$10 bit0=0)
        sendBootWord(0x000050u);
        dsp.writeP(0x0020u, 0x00000Cu); // RTS
        dsp.writeP(0x0040u, 0x00000Cu); // RTS
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = 0x0040000000000000LL; dsp.b_ = 0; dsp.sr_ = 0x0300u; dsp.step();
        CHECK(dsp.a_ == -0x0080000000000000LL &&
              (dsp.sr_ & (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L)) == (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L),
              "ADDL B, A sets V|L on intermediate left-shift overflow (+2^54)");
        dsp.a_ = -0x0040000000000001LL; dsp.b_ = 0; dsp.sr_ = 0x0300u; dsp.step();
        CHECK((dsp.sr_ & (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L)) == (nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L),
              "SUBL B, A sets V|L on intermediate left-shift overflow (-2^54-1)");
        dsp.x0_ = 0x000001u; dsp.sr_ = 0x0300u;
        dsp.step(); // JSSET #0, X0, $0020 (taken)
        CHECK(dsp.pc_ == 0x0020u && dsp.x0_ == 0x000001u && (dsp.sr_ & nl1::Dsp56002::SR_C) == 0u,
              "JSSET #0, X0 taken jumps without mutating X0 or SR_C");
        dsp.step(); // RTS -> 0x0004
        CHECK(dsp.pc_ == 0x0004u, "JSSET #0, X0 pushed return address after target word");
        dsp.step(); // JSCLR #0, X0, $0030 (not taken)
        CHECK(dsp.pc_ == 0x0006u && dsp.x0_ == 0x000001u && (dsp.sr_ & nl1::Dsp56002::SR_C) == 0u,
              "JSCLR #0, X0 not taken consumes target word without toggling X0 or SR_C");
        dsp.writeX(0x0010u, 0x000002u);
        dsp.step(); // JSCLR #0, X:$10, $0040 (taken)
        CHECK(dsp.pc_ == 0x0040u, "JSCLR #0, X:$10 taken jumps to target");
        dsp.step(); // RTS -> 0x0008
        CHECK(dsp.pc_ == 0x0008u, "JSCLR #0, X:$10 pushed return address");
        dsp.step(); // JSSET #0, X:$10, $0050 (not taken)
        CHECK(dsp.pc_ == 0x000Au, "JSSET #0, X:$10 not taken consumes target word");

        // Wave 5D regression: runUntilSsiTx matches step on parallel move writing A0..B1 conflicting with ALU dst (incl. MAXM 0x15)
        const uint32_t ops[] = {
            0x54C010u, // ADD B, A  X:(R0), A1
            0x5CB080u, // MPY +X0, X0, A  Y:(R0)-, A1
            0x2C1280u, // MPY +X0, X0, A  #$12, A1
            0x208C10u, // ADD B, A  X0, A1
            0x55C015u, // MAXM A, B  X:(R0), B1 (MAXM 0x15 writes B)
        };
        nl1::Dsp56002 ds, df;
        for (uint32_t op : ops) {
            ds.reset(); df.reset();
            ds.hostWrite(0, 0x08u); df.hostWrite(0, 0x08u);
            ds.writeP(0x10u, op); df.writeP(0x10u, op);
            ds.writeX(0x40u, 0x123456u); df.writeX(0x40u, 0x123456u);
            ds.writeY(0x40u, 0x654321u); df.writeY(0x40u, 0x654321u);
            ds.pc_ = df.pc_ = 0x10u; ds.r_[0] = df.r_[0] = 0x40u;
            ds.x0_ = df.x0_ = 0x400000u; ds.y0_ = df.y0_ = 0x200000u;
            ds.a_ = df.a_ = 0x0002334455667788LL;
            ds.b_ = df.b_ = -0x0001112233445566LL;
            ds.step();
            int32_t dummy = 0; df.runUntilSsiTx(1, dummy);
            CHECK(ds.a_ == df.a_ && ds.b_ == df.b_ && ds.sr_ == df.sr_,
                  "runUntilSsiTx matches step on accumulator sub-register write conflict");
        }
    }

    // 5. Pass 1 regressions: NL1-P1-01 (NEG borrow), NL1-P1-02 (Host Command IPR/SR/unwind/fast-2word),
    //    NL1-P1-04 (DO #0 / REP #0 == 65,536 iterations and REP step accounting)
    {
        // NL1-P1-01: NEG A (0x200036) and NEG B (0x20003E) borrow flag via step() and runUntilSsiTx()
        constexpr int64_t kMin56 = static_cast<int64_t>(0xFF80000000000000ULL);
        struct NegCase {
            int64_t in;
            uint16_t initSr;
            int64_t expVal;
            bool expC;
            bool expZ;
            bool expN;
            bool expVL;
            const char* label;
        };
        const NegCase negCases[] = {
            { 0,      uint16_t(0x0300u | nl1::Dsp56002::SR_C), 0,      false, true,  false, false, "NEG 0 clears C and sets Z" },
            { 1,      0x0300u,                                 -1,     true,  false, true,  false, "NEG +1 sets C and N" },
            { kMin56, 0x0300u,                                 kMin56, true,  false, true,  true,  "NEG -2^55 sets C, V, L" },
        };
        for (int isB = 0; isB < 2; ++isB) {
            const uint32_t negOp = isB ? 0x20003Eu : 0x200036u;
            const uint32_t txOp  = isB ? 0x08CF2Fu : 0x08CE2Fu;
            for (const auto& tc : negCases) {
                for (int fast = 0; fast < 2; ++fast) {
                    dsp.reset();
                    dsp.writeP(0x0000u, negOp);
                    dsp.writeP(0x0001u, txOp);
                    dsp.hostWrite(0, 0x08u);
                    if (isB) dsp.b_ = tc.in; else dsp.a_ = tc.in;
                    dsp.sr_ = tc.initSr;
                    if (fast) {
                        int32_t dummy = 0;
                        dsp.setSsiTxReady(true);
                        CHECK(dsp.runUntilSsiTx(4, dummy), "NEG runUntilSsiTx emitted SSI TX");
                    } else {
                        dsp.step();
                    }
                    const int64_t got = isB ? dsp.b_ : dsp.a_;
                    CHECK(got == tc.expVal, tc.label);
                    CHECK(((dsp.sr_ & nl1::Dsp56002::SR_C) != 0) == tc.expC, tc.label);
                    CHECK(((dsp.sr_ & nl1::Dsp56002::SR_Z) != 0) == tc.expZ, tc.label);
                    CHECK(((dsp.sr_ & nl1::Dsp56002::SR_N) != 0) == tc.expN, tc.label);
                    const uint16_t vlMask = nl1::Dsp56002::SR_V | nl1::Dsp56002::SR_L;
                    CHECK(((dsp.sr_ & vlMask) == vlMask) == tc.expVL, tc.label);
                }
            }
        }

        auto configureHostIrq = [&](nl1::Dsp56002& d, uint32_t hcr, uint32_t ipr) {
            d.writeP(0x0100u, 0x08B4A8u); // MOVEP #hcr, X:$FFE8 (HCR)
            d.writeP(0x0101u, hcr);
            d.writeP(0x0102u, 0x08B4BFu); // MOVEP #ipr, X:$FFFF (IPR)
            d.writeP(0x0103u, ipr);
            uint16_t savedPc = d.pc_;
            d.pc_ = 0x0100u;
            d.step();
            d.step();
            d.pc_ = savedPc;
        };

        // NL1-P1-02 (1): Host Command stays pending while masked (IPR=0x000C00, SR=0x0300),
        //                 fires immediately when ANDI #$FE, MR lowers I1:I0 to 2 (step & runUntilSsiTx)
        for (int fast = 0; fast < 2; ++fast) {
            dsp.reset();
            dsp.writeP(0x0000u, 0x080429u); // MOVEP X:$FFE9, X0 (read HSR while Host Command is masked)
            dsp.writeP(0x0001u, 0x00FEB8u); // ANDI #$FE, MR (0x0300 -> 0x0200)
            dsp.writeP(0x0002u, 0x08CE2Fu); // MOVEP A, X:$FFEF
            dsp.writeP(0x0024u, 0x0D0040u); // Vector $12*2=$24: JSR $0040 (long host cmd)
            dsp.writeP(0x0040u, 0x041039u); // MOVEC SR, X:$10 (capture raised I1:I0)
            dsp.writeP(0x0041u, 0x000004u); // RTI
            dsp.hostWrite(0, 0x08u);
            configureHostIrq(dsp, 0x000004u, 0x000C00u); // HCR: HCIE=1, IPR: Host IPL=2 (encoded 3)
            dsp.sr_ = 0x0300u;              // I1:I0 = 3 (masks Host IPL = 2)
            dsp.hostWrite(1, 0x92u);        // CVR: HC=1, HV=$12
            CHECK((dsp.hostRead(1) & 0x80u) != 0u, "Masked Host Command keeps CVR HC latched");
            CHECK((dsp.getHostCmdCount() == 0u), "Masked Host Command does not fire prematurely");
            dsp.writeX(0x0010u, 0x000000u);
            if (fast) {
                int32_t dummy = 0;
                dsp.setSsiTxReady(true);
                CHECK(dsp.runUntilSsiTx(8, dummy), "ANDI + Host Command runUntilSsiTx emitted TX");
            } else {
                dsp.step(); // MOVEP X:$FFE9, X0
                CHECK((dsp.x0_ & 0x04u) != 0u && dsp.getHostCmdCount() == 0u,
                      "HSR HCP (bit 2) stays set while Host Command is masked");
                dsp.step(); // ANDI #$FE, MR
            }
            CHECK((dsp.x0_ & 0x04u) != 0u, "HSR HCP (bit 2) reflects pending Host Command");
            CHECK(dsp.getHostCmdCount() == 1u && (dsp.hostRead(1) & 0x80u) == 0u,
                  "Host Command fires immediately after ANDI #$FE, MR unmasks I1:I0");
            CHECK(dsp.readX(0x0010u) == 0x0300u && dsp.sr_ == 0x0200u && dsp.pc_ == 0x0002u + (fast ? 1u : 0u) && dsp.sp_ == 0u,
                  "Long Host Command raises I1:I0 to 3 during ISR and restores SR/PC/SP on RTI");
        }

        // NL1-P1-02 (2): IPR=0 keeps Host Command pending even when SR=0x0000
        dsp.reset();
        dsp.writeP(0x0000u, 0x000000u);
        dsp.writeP(0x0024u, 0x200013u); // CLR A
        dsp.hostWrite(0, 0x08u);
        configureHostIrq(dsp, 0x000004u, 0x000000u); // HCIE=1, Host IPL disabled
        dsp.sr_ = 0x0000u;
        dsp.hostWrite(1, 0x92u);
        dsp.step();
        CHECK(dsp.getHostCmdCount() == 0u && (dsp.hostRead(1) & 0x80u) != 0u,
              "IPR=0 keeps Host Command pending even when SR=0x0000");

        // NL1-P1-02 (3): Long Host Command guard timeout unwinds PC, SR, SP, LA, LC cleanly
        dsp.reset();
        dsp.writeP(0x0000u, 0x000000u);
        dsp.writeP(0x0024u, 0x0D0040u); // JSR $0040
        dsp.writeP(0x0040u, 0x060480u); // DO #4, $0042 (mutates SP/LA/LC/SR_LF before hanging)
        dsp.writeP(0x0041u, 0x000042u);
        dsp.writeP(0x0042u, 0x0C0042u); // JMP $0042 (never hits RTI)
        dsp.hostWrite(0, 0x08u);
        configureHostIrq(dsp, 0x000004u, 0x000C00u);
        dsp.sr_ = 0x0200u;
        dsp.pc_ = 0x0005u;
        dsp.sp_ = 2u;
        dsp.la_ = 0x0033u;
        dsp.lc_ = 0x0007u;
        dsp.hostWrite(1, 0x92u);
        CHECK(dsp.getHostCmdCount() == 1u && dsp.pc_ == 0x0005u && dsp.sr_ == 0x0200u &&
              dsp.sp_ == 2u && dsp.la_ == 0x0033u && dsp.lc_ == 0x0007u,
              "Long Host Command timeout unwinds PC/SR/SP/LA/LC cleanly");

        // NL1-P1-02 (4): Fast Host Command where w0 consumes w1 as an extension word does not execute w1
        dsp.reset();
        dsp.writeP(0x0024u, 0x44F400u); // MOVE #$xxxxxx, X0 (consumes w1)
        dsp.writeP(0x0025u, 0x200013u); // w1 immediate value (would be CLR A if re-executed!)
        dsp.hostWrite(0, 0x08u);
        dsp.a_ = int64_t(0x123456) << 24;
        dsp.x0_ = 0u;
        configureHostIrq(dsp, 0x000004u, 0x000C00u);
        dsp.sr_ = 0x0200u;
        dsp.pc_ = 0x0010u;
        dsp.hostWrite(1, 0x92u);
        CHECK(dsp.x0_ == 0x200013u && dsp.a_ == (int64_t(0x123456) << 24) && dsp.pc_ == 0x0010u,
              "Fast Host Command skips w1 when w0 consumed it as an extension word");

        // NL1-P1-04 (1): DO #0, end executes exactly 65,536 iterations (step & runUntilSsiTx)
        for (int fast = 0; fast < 2; ++fast) {
            dsp.reset();
            dsp.writeP(0x0000u, 0x060080u); // DO #0, $0002 (65,536 iterations)
            dsp.writeP(0x0001u, 0x000002u);
            dsp.writeP(0x0002u, 0x200020u); // ADD X, A
            dsp.writeP(0x0003u, 0x08CE2Fu); // MOVEP A, X:$FFEF
            dsp.hostWrite(0, 0x08u);
            dsp.a_ = 0;
            dsp.x1_ = 0;
            dsp.x0_ = 1;
            if (fast) {
                int32_t dummy = 0;
                dsp.setSsiTxReady(true);
                CHECK(dsp.runUntilSsiTx(70000, dummy), "DO #0 runUntilSsiTx reached SSI TX");
            } else {
                for (int i = 0; i < 65537; ++i) dsp.step();
            }
            CHECK(dsp.a_ == 65536LL && dsp.pc_ == 0x0003u + (fast ? 1u : 0u) && (dsp.sr_ & nl1::Dsp56002::SR_LF) == 0u,
                  "DO #0 executes exactly 65,536 iterations");
        }

        // NL1-P1-04 (2): REP #0 executes exactly 65,536 iterations without double-counting totalInstructions_
        for (int fast = 0; fast < 2; ++fast) {
            dsp.reset();
            dsp.writeP(0x0000u, 0x0600A0u); // REP #0 (65,536 iterations)
            dsp.writeP(0x0001u, 0x200020u); // ADD X, A
            dsp.writeP(0x0002u, 0x08CE2Fu); // MOVEP A, X:$FFEF
            dsp.hostWrite(0, 0x08u);
            dsp.a_ = 0;
            dsp.x1_ = 0;
            dsp.x0_ = 1;
            const uint64_t before = dsp.getTotalInstructions();
            if (fast) {
                int32_t dummy = 0;
                dsp.setSsiTxReady(true);
                CHECK(dsp.runUntilSsiTx(70000, dummy), "REP #0 runUntilSsiTx reached SSI TX");
            } else {
                dsp.step(); // REP #0
                dsp.step(); // ADD X, A x 65,536
                dsp.step(); // MOVEP
            }
            CHECK(dsp.a_ == 65536LL && (dsp.getTotalInstructions() - before) == 65538u,
                  "REP #0 executes 65,536 iterations with exact instruction count");
        }

        // NL1-P1-04 (3): runUntilSsiTx(10, out) stops after REP #24; NOP instead of miscounting as 1 step
        dsp.reset();
        dsp.writeP(0x0000u, 0x0618A0u); // REP #24
        dsp.writeP(0x0001u, 0x000000u); // NOP
        dsp.writeP(0x0002u, 0x08CE2Fu); // MOVEP A, X:$FFEF
        dsp.hostWrite(0, 0x08u);
        int32_t repOut = 123;
        dsp.setSsiTxReady(true);
        const uint64_t beforeRep = dsp.getTotalInstructions();
        CHECK(!dsp.runUntilSsiTx(10, repOut) && repOut == 0 && (dsp.getTotalInstructions() - beforeRep) == 25u,
              "runUntilSsiTx(10) stops after REP #24; NOP and counts 25 steps");

        // JIT (maxSteps >= 32) lockstep parity with step() across L: read, MOVEC aa<->Mn, BCHG/BSET/BCLR aa,
        // REP #24 + DIV, modulo AGU (Rn)+/(Rn)-/(Rn)+Nn wrap, DO #4 + CMP + TGT + MACR + SSI TX
        auto initJitParity = [&](nl1::Dsp56002& d) {
            d.reset();
            d.writeP(0x0000u, 0x0503A2u); // MOVEC #$03, M2 (mod 4)
            d.writeP(0x0001u, 0x053822u); // MOVEC M2, X:$38
            d.writeP(0x0002u, 0x05B823u); // MOVEC X:$38, M3 (mod 4 via memory)
            d.writeP(0x0003u, 0x0B2200u); // BCHG #0, X:$22
            d.writeP(0x0004u, 0x0A2221u); // BSET #1, X:$22
            d.writeP(0x0005u, 0x0A2202u); // BCLR #2, X:$22
            d.writeP(0x0006u, 0x060480u); // DO #4, $000C
            d.writeP(0x0007u, 0x00000Cu);
            d.writeP(0x0008u, 0x42E200u); // MOVE L:(R2)+, X
            d.writeP(0x0009u, 0xD0CB55u); // CMP Y0, A  X:(R3)+N3, X0  Y:(R4)+N4, Y0
            d.writeP(0x000Au, 0x03734Au); // TGT Y0, A  R3, R1
            d.writeP(0x000Bu, 0xE4D3DAu); // MAC -Y0, X0, B  X:(R3)-, Y0  Y:(R4)-, X0
            d.writeP(0x000Cu, 0x2000EAu); // MAC +X1, Y0, A
            d.writeP(0x000Du, 0x00FEB9u); // ANDI #$FE, CCR
            d.writeP(0x000Eu, 0x0618A0u); // REP #24
            d.writeP(0x000Fu, 0x018040u); // DIV X0, A
            d.writeP(0x0010u, 0x08CE2Fu); // MOVEP A, X:$FFEF
            d.hostWrite(0, 0x08u);
            d.r_[2] = 0x0012u;
            d.r_[3] = 0x0011u;
            d.n_[3] = 0x0003u;
            d.r_[4] = 0x0020u;
            d.n_[4] = 0xFFFEu;
            d.writeX(0x0022u, 0x000005u);
            d.writeX(0x0010u, 0x120000u); d.writeY(0x0010u, 0x080000u);
            d.writeX(0x0011u, 0x240000u); d.writeY(0x0011u, 0x100000u);
            d.writeX(0x0012u, 0x360000u); d.writeY(0x0012u, 0x180000u);
            d.writeX(0x0013u, 0x480000u); d.writeY(0x0013u, 0x200000u);
            d.writeY(0x001Eu, 0x150000u); d.writeY(0x001Fu, 0x250000u);
            d.writeY(0x0020u, 0x350000u); d.writeY(0x0021u, 0x450000u);
            d.a_ = int64_t(0x110000) << 24;
            d.b_ = int64_t(0x050000) << 24;
            d.y0_ = 0x090000u;
            d.setSsiTxReady(true);
        };
        nl1::Dsp56002 dStep;
        nl1::Dsp56002 dJit;
        initJitParity(dStep);
        initJitParity(dJit);
        int32_t jitTx = 0;
        int32_t stepTx = 0;
        const bool jitDone = dJit.runUntilSsiTx(128, jitTx);
        (void)dStep.runUntilSsiTx(20, stepTx);
        (void)dStep.runUntilSsiTx(20, stepTx);
        const bool stepDone = dStep.runUntilSsiTx(20, stepTx);
        CHECK(jitDone && stepDone && jitTx == stepTx, "JIT SSI TX matches interpreter bit-exactly");
        CHECK(dJit.a_ == dStep.a_ && dJit.b_ == dStep.b_ && dJit.sr_ == dStep.sr_,
              "JIT accumulators A/B and SR match step() bit-exactly");
        CHECK(dJit.r_[1] == dStep.r_[1] && dJit.r_[2] == dStep.r_[2]
              && dJit.r_[3] == dStep.r_[3] && dJit.r_[4] == dStep.r_[4]
              && dJit.m_[2] == 3u && dJit.m_[3] == 3u
              && dJit.readX(0x0022u) == 0x000002u && dJit.readX(0x0038u) == 0x000003u,
              "JIT modulo AGU, MOVEC aa<->Mn, and BCHG/BSET/BCLR match step()");
    }

    std::printf("test_dsp56002: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
