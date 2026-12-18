#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr size_t kPatchCount = 40;
constexpr size_t kFrameBytes = 139;
constexpr size_t kBankBytes = kPatchCount * kFrameBytes;
constexpr size_t kPayloadOffset = 6;
constexpr uint8_t kClaviaManufacturer = 0x33u;
constexpr uint8_t kDefaultDeviceId = 0x0Fu;
constexpr uint8_t kNl1ModelId = 0x04u;
constexpr uint8_t kBank1ProgramDump = 0x01u;

int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::fprintf(stderr, "FAIL: %s\n", msg); ++failures; } } while (0)

std::vector<uint8_t> readBytes(const std::string& path, bool& opened) {
    std::ifstream in(path, std::ios::binary);
    opened = in.is_open();
    if (!opened) return {};
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

std::vector<std::string> readLines(const std::string& path, bool& opened) {
    std::ifstream in(path, std::ios::binary);
    opened = in.is_open();
    if (!opened) return {};
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

bool isValidProgramFrame(const uint8_t* frame, size_t slot) {
    if (frame[0] != 0xF0u || frame[kFrameBytes - 1] != 0xF7u) return false;
    if (frame[1] != kClaviaManufacturer || frame[2] != kDefaultDeviceId) return false;
    if (frame[3] != kNl1ModelId || frame[4] != kBank1ProgramDump || frame[5] != uint8_t(slot)) return false;
    const bool interior7Bit = std::all_of(frame + 1, frame + kFrameBytes - 1,
                                          [](uint8_t b) { return b < 0x80u; });
    if (!interior7Bit) return false;
    return std::all_of(frame + kPayloadOffset, frame + kFrameBytes - 1,
                       [](uint8_t b) { return b <= 0x0Fu; });
}

bool isCleanName(const std::string& name) {
    if (name.empty() || name.front() == ' ' || name.back() == ' ') return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return c >= 0x20u && c <= 0x7Eu;
    });
}

} // namespace

int main(int argc, char** argv) {
    const std::string presetDir = (argc > 1) ? argv[1] : "presets";

    bool syxOpened = false;
    const auto syx = readBytes(presetDir + "/Alan_M_NL1_Bank_A.syx", syxOpened);
    CHECK(syxOpened, "Open presets/Alan_M_NL1_Bank_A.syx");
    CHECK(syx.size() == kBankBytes, "Alan_M_NL1_Bank_A.syx is 5,560 bytes (40 x 139 B)");

    if (syx.size() == kBankBytes) {
        bool allFramesValid = true;
        for (size_t i = 0; i < kPatchCount; ++i) {
            if (!isValidProgramFrame(syx.data() + i * kFrameBytes, i)) {
                allFramesValid = false;
                break;
            }
        }
        CHECK(allFramesValid, "All 40 frames are valid 139-byte Clavia NL1 dumps (dev=0x0F, 7-bit interior, lo-first nibbles)");
    }

    bool namesOpened = false;
    const auto names = readLines(presetDir + "/Alan_M_NL1_Bank_A_names.txt", namesOpened);
    CHECK(namesOpened, "Open presets/Alan_M_NL1_Bank_A_names.txt");
    CHECK(names.size() == kPatchCount, "Alan_M_NL1_Bank_A_names.txt has exactly 40 names");

    if (names.size() == kPatchCount) {
        const bool allClean = std::all_of(names.begin(), names.end(), isCleanName);
        const std::set<std::string> uniqueNames(names.begin(), names.end());
        CHECK(allClean, "All 40 patch names are non-empty, trimmed printable ASCII");
        CHECK(uniqueNames.size() == kPatchCount, "All 40 patch names are unique");
        CHECK(names.front() == "BA Bass 2" && names.back() == "PLK Pluck 9",
              "First and last bundled patch names match Alan M Bank A");
    }

    std::printf("test_presets: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
