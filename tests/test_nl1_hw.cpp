#include "NordLead1Board.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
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

int main(int argc, char** argv) {
    std::string romPath = "roms/nord_lead_1_v270.bin";
    if (argc > 1) romPath = argv[1];

    nl1::NordLead1Board board;
    if (!board.loadRomFromFile(romPath)) {
        std::fprintf(stderr, "ERROR: Failed to load ROM from %s\n", romPath.c_str());
        return 1;
    }

    std::printf("=== OpenAM-NL1 Hardware Verification (Real Nord Lead 1 v2.70 EPROM) ===\n");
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

    bool pass = (board.cpu().illegalCount == 0)
             && (board.dsp(0).getUnknownOpCount() == 0)
             && (peak12 > 0.05f)
             && (peak4 > 0.02f);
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
