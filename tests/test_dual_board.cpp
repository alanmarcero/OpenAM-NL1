#include "NordLead1Board.h"
#include <array>
#include <cstdio>
#include <vector>

namespace {

int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::fprintf(stderr, "FAIL: %s\n", msg); ++failures; } } while (0)

} // namespace

int main() {
    constexpr int kTailArm = 7200;
    constexpr int kTailRefresh = 4800;
    constexpr int kSyncWindow = 3840;

    // 1. 24-voice polyphonic chord splits evenly (12 + 12) and releases each note from its owning board
    {
        nl1::DualBoardRouter router;
        std::array<int, 24> assigned{};
        int b0Count = 0;
        int b1Count = 0;
        for (int i = 0; i < 24; ++i) {
            const int b = router.routeNoteOn(0, 48 + i, true, false, kTailArm);
            assigned[size_t(i)] = b;
            if (b == 0) ++b0Count;
            if (b == 1) ++b1Count;
        }
        CHECK(b0Count == 12 && b1Count == 12, "24-note chord splits 12 notes to board 0 and 12 notes to board 1");
        CHECK(router.boardHeldCount(0) == 12 && router.boardHeldCount(1) == 12,
              "Held counts reflect 12 voices per board");
        CHECK(router.shouldStepBoard1(true, false, false, false),
              "Board 1 is active while holding polyphonic notes");

        bool allMatchedOwner = true;
        for (int i = 0; i < 24; ++i) {
            if (router.routeNoteOff(0, 48 + i, kTailArm) != assigned[size_t(i)])
                allMatchedOwner = false;
        }
        CHECK(allMatchedOwner, "Every Note Off routes to the exact board holding that note");
        CHECK(router.boardHeldCount(0) == 0 && router.boardHeldCount(1) == 0,
              "All 24 notes release cleanly with zero held leftovers");
    }

    // 2. Per-channel ownership, same-note retrigger safety, and least-busy rebalancing
    {
        nl1::DualBoardRouter router;
        const int ch0Board = router.routeNoteOn(0, 60, true, false, kTailArm);
        const int ch1Board = router.routeNoteOn(1, 60, true, false, kTailArm);
        CHECK(ch0Board == 0 && ch1Board == 1, "Same MIDI note on channels 0 and 1 balances across boards");
        CHECK(router.routeNoteOn(0, 60, true, false, kTailArm) == ch0Board,
              "Retriggering a held note stays on the same board to prevent stuck notes");
        CHECK(router.boardHeldCount(0) == 1 && router.boardHeldCount(1) == 1,
              "Retriggering a held note does not double-count held voices");
        CHECK(router.routeNoteOff(1, 60, kTailArm) == 1 && router.routeNoteOff(0, 60, kTailArm) == 0,
              "Per-channel Note Off releases each channel's exact board");

        // Release 4 notes from board 0 while board 1 keeps 6 -> next 4 notes fill board 0 first
        std::vector<int> b0Notes;
        for (int i = 0; i < 12; ++i) {
            const int b = router.routeNoteOn(0, 36 + i, true, false, kTailArm);
            if (b == 0) b0Notes.push_back(36 + i);
        }
        for (int i = 0; i < 4; ++i)
            router.routeNoteOff(0, b0Notes[size_t(i)], kTailArm);
        CHECK(router.boardHeldCount(0) == 2 && router.boardHeldCount(1) == 6,
              "Asymmetric release leaves board 0 less busy than board 1");
        bool refilledBoard0 = true;
        for (int i = 0; i < 4; ++i) {
            if (router.routeNoteOn(0, 80 + i, true, false, kTailArm) != 0)
                refilledBoard0 = false;
        }
        CHECK(refilledBoard0 && router.boardHeldCount(0) == 6 && router.boardHeldCount(1) == 6,
              "Least-busy routing refills board 0 before allocating onto busier board 1");
    }

    // 3. Mono/Legato/Unison mono mode routes exclusively to board 0 while releasing prior board 1 notes
    {
        nl1::DualBoardRouter router;
        CHECK(router.routeNoteOn(0, 60, true, false, kTailArm) == 0, "Poly note 1 -> board 0");
        CHECK(router.routeNoteOn(0, 64, true, false, kTailArm) == 1, "Poly note 2 -> board 1");
        CHECK(router.routeNoteOn(0, 67, true, true, kTailArm) == 0, "Mono/Legato note 3 -> board 0");
        CHECK(router.routeNoteOn(0, 71, true, true, kTailArm) == 0, "Mono/Legato note 4 -> board 0");
        CHECK(router.routeNoteOff(0, 64, kTailArm) == 1,
              "Note held on board 1 before entering Mono mode still releases on board 1");
    }

    // 4. Idle CPU gating: sustain hold, audio energy tail decay, sync window, and 4V single-board mode
    {
        nl1::DualBoardRouter router;
        CHECK(!router.shouldStepBoard1(true, false, false, false), "Fresh router starts with board 1 idle");

        router.markBoard1Sync(kSyncWindow);
        CHECK(router.shouldStepBoard1(true, false, false, false), "Sync window wakes board 1");
        router.advanceBoard1Counters(kSyncWindow, 0.0f, false, kTailRefresh);
        CHECK(!router.shouldStepBoard1(true, false, false, false), "Board 1 sleeps immediately after sync window");

        router.setSustain(0, true, kTailArm);
        CHECK(router.routeNoteOn(0, 60, true, false, kTailArm) == 0, "Sustained note 1 -> board 0");
        CHECK(router.routeNoteOn(0, 64, true, false, kTailArm) == 1, "Sustained note 2 -> board 1");
        CHECK(router.routeNoteOff(0, 64, kTailArm) == 1, "Sustained note 2 key-up -> board 1");
        router.advanceBoard1Counters(kTailArm * 2, 0.0f, false, kTailRefresh);
        CHECK(router.shouldStepBoard1(true, false, false, false),
              "Board 1 stays awake while sustain pedal holds a released note");

        router.setSustain(0, false, kTailArm);
        router.advanceBoard1Counters(512, 0.05f, true, kTailRefresh);
        CHECK(router.shouldStepBoard1(true, true, false, false),
              "Board 1 stays awake during active audio tail");
        router.advanceBoard1Counters(kTailArm, 0.0f, false, kTailRefresh);
        CHECK(!router.shouldStepBoard1(true, false, false, false),
              "Board 1 sleeps once audio tail decays below threshold and voices finish");

        CHECK(router.routeNoteOn(0, 72, false, false, kTailArm) == 0
                  && router.routeNoteOn(0, 76, false, false, kTailArm) == 0
                  && !router.shouldStepBoard1(false, true, true, true),
              "4-voice stock mode routes all notes to board 0 and never steps board 1");
    }

    // 5. Keybed 49-key routing and bulk release
    {
        nl1::DualBoardRouter router;
        CHECK(router.routeKeybedDown(12, true, false, kTailArm) == 0, "Keybed key 12 -> board 0");
        CHECK(router.routeKeybedDown(16, true, false, kTailArm) == 1, "Keybed key 16 -> board 1");
        int releasedB0 = 0;
        int releasedB1 = 0;
        router.releaseAllKeybed(kTailArm, [&](int b, int) {
            if (b == 0) ++releasedB0;
            if (b == 1) ++releasedB1;
        });
        CHECK(releasedB0 == 1 && releasedB1 == 1 && router.boardHeldCount(0) == 0 && router.boardHeldCount(1) == 0,
              "Bulk keybed release frees every key on its owning board");
    }

    std::printf("test_dual_board: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
