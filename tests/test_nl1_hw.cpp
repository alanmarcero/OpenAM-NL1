#include "NordLead1Board.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

static double estimatePitchHz(const std::vector<float>& buf, double sr) {
    int n = int(buf.size());
    int minLag = std::max(4, int(sr / 2000.0));
    int maxLag = std::min(n / 2, int(sr / 60.0));
    double mean = 0.0;
    for (float x : buf) mean += x;
    mean /= double(n);
    std::vector<double> z(n);
    for (int i = 0; i < n; ++i) z[i] = buf[i] - mean;

    double bestScore = -1e30;
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        double num = 0.0, d1 = 0.0, d2 = 0.0;
        for (int i = 0; i < n - lag; ++i) {
            num += z[i] * z[i + lag];
            d1 += z[i] * z[i];
            d2 += z[i + lag] * z[i + lag];
        }
        double denom = std::sqrt(d1 * d2) + 1e-18;
        double score = num / denom;
        if (score > bestScore) {
            bestScore = score;
            bestLag = lag;
        }
    }
    auto corrAt = [&](int lag) {
        double num = 0.0, d1 = 0.0, d2 = 0.0;
        for (int i = 0; i < n - lag; ++i) {
            num += z[i] * z[i + lag];
            d1 += z[i] * z[i];
            d2 += z[i + lag] * z[i + lag];
        }
        return num / (std::sqrt(d1 * d2) + 1e-18);
    };
    double c0 = corrAt(bestLag - 1);
    double c1 = bestScore;
    double c2 = corrAt(bestLag + 1);
    double delta = 0.5 * (c0 - c2) / (c0 - 2.0 * c1 + c2 + 1e-18);
    double refinedLag = double(bestLag) + std::clamp(delta, -0.5, 0.5);
    return sr / refinedLag;
}

static void writeBe16(std::vector<uint8_t>& buf, size_t off, uint16_t v) {
    buf[off] = uint8_t(v >> 8);
    buf[off + 1] = uint8_t(v & 0xFFu);
}

static void writeBe32(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
    buf[off] = uint8_t((v >> 24) & 0xFFu);
    buf[off + 1] = uint8_t((v >> 16) & 0xFFu);
    buf[off + 2] = uint8_t((v >> 8) & 0xFFu);
    buf[off + 3] = uint8_t(v & 0xFFu);
}

static bool testPitAndSciTiming() {
    // Minimal MC68331 ROM exercising PIT (vec $40 -> $001000) and SCI RX (vec $42 -> $001020)
    // Main code sets PICR/PITR/QILR/SCCR0/SCCR1, lowers SR IPL to 0, then loops on BRA.S -2.
    auto makeRom = [](uint16_t pitr, uint16_t sccr0) {
        std::vector<uint8_t> rom(nl1::NordLead1Board::kRomSize, 0xFF);
        writeBe32(rom, 0x000, 0x00104000u); // SSP
        writeBe32(rom, 0x004, 0x00000400u); // PC
        writeBe32(rom, 0x100, 0x00001000u); // Vector $40: PIT ISR
        writeBe32(rom, 0x108, 0x00001020u); // Vector $42: SCI ISR

        size_t p = 0x0400;
        auto emit16 = [&](uint16_t w) { writeBe16(rom, p, w); p += 2; };
        auto emit32 = [&](uint32_t w) { writeBe32(rom, p, w); p += 4; };
        // MOVE.W #$0540, ($FFFA22).L  (PICR: level 5, vec $40)
        emit16(0x33FC); emit16(0x0540); emit32(0x00FFFA22u);
        // MOVE.W #pitr, ($FFFA24).L   (PITR)
        emit16(0x33FC); emit16(pitr); emit32(0x00FFFA24u);
        // MOVE.W #$0642, ($FFFC04).L  (QILR/QIVR: SCI level 6, vec $42)
        emit16(0x33FC); emit16(0x0642); emit32(0x00FFFC04u);
        // MOVE.W #sccr0, ($FFFC08).L  (SCCR0: SCBR)
        emit16(0x33FC); emit16(sccr0); emit32(0x00FFFC08u);
        // MOVE.W #$0024, ($FFFC0A).L  (SCCR1: RIE | RE)
        emit16(0x33FC); emit16(0x0024); emit32(0x00FFFC0Au);
        // MOVE.W #$2000, SR           (enable interrupts)
        emit16(0x46FC); emit16(0x2000);
        // loop: NOP; BRA.S -4 (0x60FC)
        emit16(0x4E71); emit16(0x60FC);

        // PIT ISR @ $1000: ADDQ.L #1, ($100000).L; RTE
        p = 0x1000;
        emit16(0x52B9); emit32(0x00100000u);
        emit16(0x4E73);

        // SCI ISR @ $1020: MOVE.B ($FFFC0F).L, D0; ADDQ.L #1, ($100004).L; RTE
        p = 0x1020;
        emit16(0x1039); emit32(0x00FFFC0Fu);
        emit16(0x52B9); emit32(0x00100004u);
        emit16(0x4E73);
        return rom;
    };

    auto runCase = [&](uint16_t pitr, uint16_t sccr0, double ms, int midiBytes,
                       uint32_t& outPit, uint32_t& outSci) {
        nl1::NordLead1Board b;
        b.setExpansion12Voice(false);
        auto rom = makeRom(pitr, sccr0);
        if (!b.loadRom(rom.data(), rom.size())) return false;
        for (int i = 0; i < midiBytes; ++i) b.sendMidiByte(uint8_t(0x90 + (i & 7)));
        b.advanceMs(ms);
        outPit = b.readRam32(0x100000u);
        outSci = b.readRam32(0x100004u);
        return b.cpu().illegalCount == 0;
    };

    // In 1000 ms @ 16,777,216 Hz: PITR=2 -> 4096 IRQs, PITR=4 -> 2048 IRQs, PITR=0 -> 0 IRQs
    uint32_t pit2 = 0, pit4 = 0, pit0 = 0, pit512 = 0, sci17 = 0, sci9 = 0, sci0 = 0, dummy = 0;
    bool ok = true;
    ok &= runCase(0x0002u, 0x0011u, 100.0, 0, pit2, dummy);    // ~409
    ok &= runCase(0x0004u, 0x0011u, 100.0, 0, pit4, dummy);    // ~204
    ok &= runCase(0x0000u, 0x0011u, 100.0, 0, pit0, dummy);    // 0
    ok &= runCase(0x0102u, 0x0011u, 500.0, 0, pit512, dummy);  // 8 Hz -> 4
    // In 10 ms (167,772.16 cycles): SCCR0=17 (5440 cyc/byte) -> 30 bytes; SCCR0=9 (2880 cyc/byte) -> 58 bytes; SCCR0=0 -> 0
    ok &= runCase(0x0000u, 0x0011u, 10.0, 80, dummy, sci17);
    ok &= runCase(0x0000u, 0x0009u, 10.0, 80, dummy, sci9);
    ok &= runCase(0x0000u, 0x0000u, 10.0, 80, dummy, sci0);

    bool pass = ok
        && (pit2 >= 405u && pit2 <= 412u)
        && (pit4 >= 201u && pit4 <= 207u)
        && (pit0 == 0u)
        && (pit512 >= 3u && pit512 <= 5u)
        && (sci17 >= 29u && sci17 <= 32u)
        && (sci9 >= 56u && sci9 <= 60u)
        && (sci0 == 0u);
    std::printf("PIT/SCI timing checks: %s | PIT(2/4/0/102)=%u/%u/%u/%u SCI(17/9/0)=%u/%u/%u\n",
        pass ? "PASS" : "FAIL", pit2, pit4, pit0, pit512, sci17, sci9, sci0);
    return pass;
}

int main(int argc, char** argv) {
    std::string romPath = "roms/lead_1_v270.bin";
    if (argc > 1) {
        romPath = argv[1];
    } else if (!std::filesystem::exists(romPath) && std::filesystem::is_directory("roms")) {
        for (const auto& entry : std::filesystem::directory_iterator("roms")) {
            if (!entry.is_regular_file()) continue;
            const auto ext = entry.path().extension().string();
            if (ext == ".bin" || ext == ".rom") {
                romPath = entry.path().string();
                break;
            }
        }
    }

    nl1::NordLead1Board board;
    if (!board.loadRomFromFile(romPath)) {
        std::fprintf(stderr, "ERROR: Failed to load ROM from %s\n", romPath.c_str());
        return 1;
    }

    std::printf("=== OpenAM-NL1 Hardware Verification (Real Lead 1 v2.70 EPROM) ===\n");
    auto t0 = std::chrono::steady_clock::now();
    board.fastBoot();
    auto t1 = std::chrono::steady_clock::now();
    double fastBootSec = std::chrono::duration<double>(t1 - t0).count();
    std::printf("12-Voice fastBoot() completed in %.3f s | Display=[%s] | Voices=%d | PWMB=0x%02X | CalibErr=%u\n",
        fastBootSec, board.getDisplayText().c_str(), board.getDetectedVoices(),
        board.getPwmbTrim(), board.readRam8(0x110A3A + 0x1784));
    std::printf("MC68331: illegal=%u | DSP0=%u/%u DSP1=%u/%u DSP2=%u/%u (bootWords/unknownOps)\n",
        board.cpu().illegalCount,
        board.dsp(0).bootWordCount(), board.dsp(0).getUnknownOpCount(),
        board.dsp(1).bootWordCount(), board.dsp(1).getUnknownOpCount(),
        board.dsp(2).bootWordCount(), board.dsp(2).getUnknownOpCount());

    // Benchmark 1.0s real-time 48 kHz rendering (12-voice mode, 4-note chord!)
    board.setHostSampleRate(48000.0);
    board.sendMidiProgramChange(0, 40); // Program 41
    board.advanceMs(50.0);

    // First test clean A440 tuning on Osc1 solo
    {
        nl1::NordLead1Board tuneBoard(board);
        tuneBoard.sendMidiCC(0, 8, 0);    // Osc Mix = 0 (Osc 1 solo)
        tuneBoard.sendMidiCC(0, 22, 0);   // LFO1 Amt = 0
        tuneBoard.sendMidiCC(0, 29, 64);  // Mod Env Amt = 0
        tuneBoard.sendMidiCC(0, 16, 0);   // Unison OFF!
        tuneBoard.sendMidiCC(0, 74, 127); // Filter fully open
        tuneBoard.advanceMs(30.0);
        tuneBoard.sendMidiNoteOn(0, 69, 110);
        tuneBoard.advanceMs(40.0);

        std::vector<float> bufL(8192), bufR(8192);
        float pk = 0.0f;
        for (int i = 0; i < 8192; ++i) {
            int32_t l24 = 0, r24 = 0;
            tuneBoard.stepNativeSample(l24, r24);
            bufL[i] = float(l24) / 8388608.0f;
            bufR[i] = float(r24) / 8388608.0f;
            pk = std::max(pk, std::fabs(bufL[i]));
        }
        double fA4 = estimatePitchHz(bufL, 98304.0);
        std::printf("Osc1 Solo A4 (Unison OFF): X[$00]=0x%06X (%u) | Peak=%.5f | Measured=%.2f Hz\n",
            tuneBoard.dsp(0).readX(0x00), tuneBoard.dsp(0).readX(0x00), pk, fA4);
    }

    // Real-time 12-voice benchmark (1.0 second @ 48 kHz, 4-note chord)
    board.sendMidiNoteOn(0, 60, 100);
    board.sendMidiNoteOn(0, 64, 100);
    board.sendMidiNoteOn(0, 67, 100);
    board.sendMidiNoteOn(0, 72, 100);
    std::vector<float> outL(48000), outR(48000);
    auto b0 = std::chrono::steady_clock::now();
    board.renderAudio(outL.data(), outR.data(), 48000);
    auto b1 = std::chrono::steady_clock::now();
    double rt12 = std::chrono::duration<double>(b1 - b0).count();
    float peak12 = 0.0f;
    for (float x : outL) peak12 = std::max(peak12, std::fabs(x));
    std::printf("12-Voice 1.0s @ 48kHz render: %.3f s (%.1f%% single-core CPU, %.2fx RT) | Chord Peak=%.4f\n",
        rt12, rt12 * 100.0, 1.0 / rt12, peak12);

    // Clean isolated 32-button matrix probe!
    if (argc > 2 && std::string(argv[2]) == "--probe-buttons") {
        std::printf("\n--- Isolated 32-Button Matrix Probe (from clean Program 41 / Slot A) ---\n");
        nl1::NordLead1Board base(board);
        base.sendMidiNoteOff(0, 60, 0);
        base.sendMidiNoteOff(0, 64, 0);
        base.sendMidiNoteOff(0, 67, 0);
        base.sendMidiNoteOff(0, 72, 0);
        base.advanceMs(30.0);
        uint8_t mb;
        while (base.popMidiOutByte(mb)) {}

        std::string dBase = base.getDisplayText();
        uint64_t ledsBase = 0;
        for (int l = 0; l < 49; ++l) if (base.getLogicalLed(l)) ledsBase |= (1ULL << l);
        std::printf("Base Display=[%s] | Lit LEDs:", dBase.c_str());
        for (int l = 0; l < 49; ++l) if (ledsBase & (1ULL << l)) std::printf(" %d", l);
        std::printf("\n");

        for (int bit = 0; bit < 32; ++bit) {
            nl1::NordLead1Board tmp(base);
            tmp.setButton(bit, true);
            tmp.advanceMs(40.0);
            std::string dDuring = tmp.getDisplayText();
            uint64_t ledsDuring = 0;
            for (int l = 0; l < 49; ++l) if (tmp.getLogicalLed(l)) ledsDuring |= (1ULL << l);
            tmp.setButton(bit, false);
            tmp.advanceMs(40.0);
            std::string dAfter = tmp.getDisplayText();
            uint64_t ledsAfter = 0;
            for (int l = 0; l < 49; ++l) if (tmp.getLogicalLed(l)) ledsAfter |= (1ULL << l);

            std::vector<uint8_t> midiOut;
            while (tmp.popMidiOutByte(mb)) midiOut.push_back(mb);

            uint64_t u = (ledsBase ^ ledsDuring) | (ledsBase ^ ledsAfter);
            std::printf("Bit %2d: Disp [%s]->[%s]->[%s]", bit, dBase.c_str(), dDuring.c_str(), dAfter.c_str());
            if (u) {
                std::printf(" | LEDs:");
                for (int l = 0; l < 49; ++l) {
                    if (u & (1ULL << l)) {
                        bool d = (ledsDuring & (1ULL << l)) != 0;
                        bool a = (ledsAfter & (1ULL << l)) != 0;
                        std::printf(" %d(%c%c)", l, d ? '+' : '-', a ? '+' : '-');
                    }
                }
            }
            if (!midiOut.empty()) {
                std::printf(" | MIDI:");
                for (auto x : midiOut) std::printf(" %02X", x);
            }
            std::printf("\n");
        }
    }

    // Benchmark 4-Voice Stock Mode
    board.setExpansion12Voice(false);
    auto f4_0 = std::chrono::steady_clock::now();
    board.fastBoot();
    auto f4_1 = std::chrono::steady_clock::now();
    board.sendMidiProgramChange(0, 40);
    board.advanceMs(50.0);
    board.sendMidiNoteOn(0, 69, 110);
    auto b4_0 = std::chrono::steady_clock::now();
    board.renderAudio(outL.data(), outR.data(), 48000);
    auto b4_1 = std::chrono::steady_clock::now();
    double rt4 = std::chrono::duration<double>(b4_1 - b4_0).count();
    float peak4 = 0.0f;
    for (float x : outL) peak4 = std::max(peak4, std::fabs(x));
    std::printf("4-Voice Stock: fastBoot=%.3f s | Voices=%d | 1.0s @ 48kHz render=%.3f s (%.1f%% CPU, %.2fx RT) | Peak=%.4f\n",
        std::chrono::duration<double>(f4_1 - f4_0).count(),
        board.getDetectedVoices(), rt4, rt4 * 100.0, 1.0 / rt4, peak4);

    // Verify Mono-mode half-sample step budget (no dropped SSI TX timeouts @ kMaxHalfSteps=420)
    bool monoOk = true;
    {
        nl1::NordLead1Board monoBoard(board);
        monoBoard.sendMidiProgramChange(0, 40);
        monoBoard.advanceMs(40.0);
        monoBoard.sendMidiCC(0, 74, 127);
        monoBoard.sendMidiCC(0, 42, 100);
        monoBoard.sendMidiCC(0, 70, 127);
        monoBoard.sendMidiNoteOn(0, 60, 127);
        monoBoard.sendMidiNoteOn(0, 64, 127);
        monoBoard.sendMidiNoteOn(0, 67, 127);
        monoBoard.sendMidiNoteOn(0, 72, 127);
        monoBoard.advanceMs(30.0);
        uint64_t maxMonoSteps = 0;
        for (int i = 0; i < 1024; ++i) {
            monoBoard.dsp(0).writeP(0x0057u, 0x000000u);
            monoBoard.dsp(0).writeP(0x00BEu, 0x000000u);
            monoBoard.dsp(0).setSsiTxReady(true);
            const uint64_t before = monoBoard.dsp(0).getTotalInstructions();
            int32_t s0 = 0;
            const bool ok = monoBoard.dsp(0).runUntilSsiTx(420, s0);
            const uint64_t delta = monoBoard.dsp(0).getTotalInstructions() - before;
            maxMonoSteps = std::max(maxMonoSteps, delta);
            if (!ok) monoOk = false;
        }
        std::printf("4-Voice Mono SSI TX budget check: %s | maxSteps=%llu / 420\n",
            monoOk ? "PASS" : "FAIL", static_cast<unsigned long long>(maxMonoSteps));
    }

    const bool pitSciOk = testPitAndSciTiming();

    bool pass = (board.cpu().illegalCount == 0)
             && (board.dsp(0).getUnknownOpCount() == 0)
             && (peak12 > 0.05f)
             && (peak4 > 0.02f)
             && monoOk
             && pitSciOk;
    // Regression: negative/zero numFrames and null output guards
    {
        float sentinel = 1.25f;
        board.renderAudio(&sentinel, &sentinel, -16);
        board.renderAudio(&sentinel, &sentinel, 0);
        board.renderAudio(nullptr, nullptr, 16);
        if (sentinel != 1.25f) {
            std::fprintf(stderr, "FAIL: renderAudio mutated output buffer on non-positive numFrames\n");
            return 1;
        }
    }

    std::printf("\nOVERALL HARDWARE TEST: %s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
