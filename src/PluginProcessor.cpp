#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "NL1Presets.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#endif

namespace {

inline void rtSpinPause() noexcept {
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
    _mm_pause();
#elif defined(__aarch64__) || defined(_M_ARM64)
    __asm__ volatile("yield" ::: "memory");
#else
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
}

// Refcounted work-stealing helper pool so dual-board renders run concurrently without
// blocking DLL unload or stalling the host audio thread if the OS delays waking a worker.
class DualBoardPool {
public:
    static DualBoardPool& instance() {
        static DualBoardPool pool;
        return pool;
    }

    void acquire() {
        std::lock_guard<std::mutex> lk(lifecycleMutex_);
        if (refCount_++ > 0)
            return;
        stop_.store(false, std::memory_order_release);
        const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
        numWorkers_ = (hw >= 4u) ? 2 : ((hw >= 2u) ? 1 : 0);
        for (int i = 0; i < numWorkers_; ++i) {
            slots_[i].state.store(Slot::kIdle, std::memory_order_relaxed);
            slots_[i].awake.store(true, std::memory_order_relaxed);
            workers_[i] = std::make_unique<Worker>(*this, i);
            if (!workers_[i]->startRealtimeThread(juce::Thread::RealtimeOptions{}.withPriority(10)))
                workers_[i]->startThread(juce::Thread::Priority::highest);
        }
    }

    void release() {
        std::unique_ptr<Worker> toStop[kMaxWorkers];
        int count = 0;
        {
            std::lock_guard<std::mutex> lk(lifecycleMutex_);
            if (refCount_ <= 0 || --refCount_ > 0)
                return;
            stop_.store(true, std::memory_order_release);
            count = numWorkers_;
            numWorkers_ = 0;
            for (int i = 0; i < count; ++i) {
                if (workers_[i])
                    workers_[i]->signalThreadShouldExit();
                slots_[i].wake.signal();
                toStop[i] = std::move(workers_[i]);
            }
        }
        for (int i = 0; i < count; ++i) {
            if (toStop[i])
                toStop[i]->stopThread(-1);
        }
    }

    int tryDispatch(void (*fn)(void*), void* ctx) noexcept {
        for (int i = 0; i < numWorkers_; ++i) {
            auto& slot = slots_[i];
            int expected = Slot::kIdle;
            if (!slot.state.compare_exchange_strong(expected, Slot::kPreparing,
                                                    std::memory_order_acquire,
                                                    std::memory_order_relaxed))
                continue;
            slot.fn = fn;
            slot.ctx = ctx;
            slot.state.store(Slot::kQueued, std::memory_order_release);
            if (!slot.awake.load(std::memory_order_acquire))
                slot.wake.signal();
            return i;
        }
        return -1;
    }

    void completeOrSteal(int slotIdx, void (*fn)(void*), void* ctx) noexcept {
        if (slotIdx < 0) {
            fn(ctx);
            return;
        }
        auto& slot = slots_[slotIdx];
        int expected = Slot::kQueued;
        if (slot.state.compare_exchange_strong(expected, Slot::kPreparing,
                                               std::memory_order_acq_rel,
                                               std::memory_order_acquire)) {
            slot.state.store(Slot::kIdle, std::memory_order_release);
            fn(ctx);
            return;
        }
        while (slot.state.load(std::memory_order_acquire) != Slot::kDone)
            rtSpinPause();
        slot.state.store(Slot::kIdle, std::memory_order_release);
    }

private:
    static constexpr int kMaxWorkers = 2;
    struct alignas(64) Slot {
        enum State : int { kIdle = 0, kPreparing = 1, kQueued = 2, kRunning = 3, kDone = 4 };
        std::atomic<int> state{ kIdle };
        std::atomic<bool> awake{ false };
        void (*fn)(void*) = nullptr;
        void* ctx = nullptr;
        juce::WaitableEvent wake{ false };
    };

    class Worker final : public juce::Thread {
    public:
        Worker(DualBoardPool& owner, int idx)
            : juce::Thread("OpenAM-NL1-DSP"), owner_(owner), idx_(idx) {}
        void run() override { owner_.workerLoop(idx_, *this); }

    private:
        DualBoardPool& owner_;
        int idx_ = 0;
    };

    void workerLoop(int idx, juce::Thread& self) {
        auto& slot = slots_[idx];
        while (!stop_.load(std::memory_order_acquire) && !self.threadShouldExit()) {
            if (slot.state.load(std::memory_order_acquire) == Slot::kQueued) {
                int expected = Slot::kQueued;
                if (slot.state.compare_exchange_strong(expected, Slot::kRunning,
                                                       std::memory_order_acq_rel,
                                                       std::memory_order_relaxed)) {
                    slot.fn(slot.ctx);
                    slot.state.store(Slot::kDone, std::memory_order_release);
                    continue;
                }
            }
            int spin = 0;
            while (spin < 64) {
                if (slot.state.load(std::memory_order_relaxed) == Slot::kQueued
                    || stop_.load(std::memory_order_relaxed))
                    break;
                rtSpinPause();
                ++spin;
            }
            if (slot.state.load(std::memory_order_acquire) == Slot::kQueued
                || stop_.load(std::memory_order_acquire)
                || self.threadShouldExit())
                continue;
            slot.awake.store(false, std::memory_order_seq_cst);
            if (slot.state.load(std::memory_order_acquire) != Slot::kQueued
                && !stop_.load(std::memory_order_acquire)
                && !self.threadShouldExit()) {
                slot.wake.wait(-1);
            }
            slot.awake.store(true, std::memory_order_release);
        }
    }

    std::mutex lifecycleMutex_;
    int refCount_ = 0;
    int numWorkers_ = 0;
    std::atomic<bool> stop_{ false };
    Slot slots_[kMaxWorkers];
    std::unique_ptr<Worker> workers_[kMaxWorkers];
};

constexpr const char* kBundledBankAId = "nl1_alan_m_bank_a";
constexpr const char* kBundledBankAName = "Alan M Bank A";
constexpr int kBundledBankACount = 40;
constexpr int kDefaultFactoryProgram = 40; // ROM 41
constexpr size_t kNl1ProgFrameBytes = 139;
constexpr size_t kNl1ProgPayloadOffset = 6;
constexpr size_t kNl1ProgPayloadBytes = 132;
constexpr size_t kNl1UserEepromBytes = 2000; // 40 slots x 50 bytes; globals start at 2000

void streamSysexLocked(nl1::NordLead1Board& board, const uint8_t* bytes, size_t len, bool turbo) {
    // MC68331 QSM SCI RX at SCCR0=17 drains 1 byte per 0.324 ms; pace slightly slower so queues never lag or drop bytes.
    const double msPerByte = turbo ? 0.34 : 0.45;
    const double chunkPadMs = turbo ? 2.0 : 4.0;
    size_t pos = 0;
    while (pos < len) {
        const size_t chunk = std::min<size_t>(64, len - pos);
        board.sendMidiMessage(bytes + pos, chunk);
        board.advanceMs(double(chunk) * msPerByte + chunkPadMs);
        pos += chunk;
    }
    board.advanceMs(120.0);
}

void seedBlankUserEepromLocked(nl1::NordLead1Board& board, bool turbo) {
    const auto& ee = board.eeprom().data();
    // Wait for v2.70's formatted-EEPROM signature (0xCB/0xCA at 0x7FD..0x7FE) so minimal test ROMs skip seeding.
    if (ee[0x7FD] != 0xCBu || ee[0x7FE] != 0xCAu) return;
    if (std::any_of(ee.begin(), ee.begin() + kNl1UserEepromBytes, [](uint8_t b) { return b != 0xFFu; }))
        return;

    const auto* raw = reinterpret_cast<const uint8_t*>(nl1presets::Alan_M_NL1_Bank_A_syx);
    const size_t totalBytes = size_t(std::max(0, nl1presets::Alan_M_NL1_Bank_A_syxSize));
    const size_t count = totalBytes / kNl1ProgFrameBytes;
    if (raw == nullptr || count == 0) return;

    const uint8_t globalCh = uint8_t(ee[2006] & 0x0Fu);
    static std::mutex sSeedCacheMutex;
    static std::array<bool, 16> sSeedCached{};
    static std::array<std::array<uint8_t, kNl1UserEepromBytes>, 16> sSeedUserBytes{};
    {
        std::lock_guard<std::mutex> lk(sSeedCacheMutex);
        if (sSeedCached[globalCh]) {
            auto merged = ee;
            std::copy(sSeedUserBytes[globalCh].begin(), sSeedUserBytes[globalCh].end(), merged.begin());
            board.eeprom().loadData(merged.data(), merged.size());
            return;
        }
    }

    std::vector<uint8_t> bank(raw, raw + count * kNl1ProgFrameBytes);
    for (size_t i = 0; i < count; ++i)
        bank[i * kNl1ProgFrameBytes + 2] = globalCh;
    streamSysexLocked(board, bank.data(), bank.size(), turbo);

    const auto& seeded = board.eeprom().data();
    const bool allPopulated = std::any_of(seeded.begin(), seeded.begin() + 50, [](uint8_t b) { return b != 0xFFu; })
                           && std::any_of(seeded.begin() + 39 * 50, seeded.begin() + kNl1UserEepromBytes, [](uint8_t b) { return b != 0xFFu; });
    if (allPopulated) {
        std::lock_guard<std::mutex> lk(sSeedCacheMutex);
        std::copy(seeded.begin(), seeded.begin() + kNl1UserEepromBytes, sSeedUserBytes[globalCh].begin());
        sSeedCached[globalCh] = true;
    }
}

// After a streamed bank, v2.70 takes a Program Change about 1.1 s late.
void waitForProgramDisplayLocked(nl1::NordLead1Board& board, int program) {
    const auto shown = juce::String(program + 1).paddedLeft(' ', 2).toStdString();
    for (int ms = 0; ms < 2000 && board.getDisplayText() != shown; ms += 10)
        board.advanceMs(10.0);
}

const juce::StringArray& bundledBankANames() {
    static const juce::StringArray names = []() {
        auto lines = juce::StringArray::fromLines(
            juce::String::fromUTF8(nl1presets::Alan_M_NL1_Bank_A_names_txt,
                                   nl1presets::Alan_M_NL1_Bank_A_names_txtSize));
        lines.trim();
        lines.removeEmptyStrings();
        return lines;
    }();
    return names;
}

juce::String bundledBankAName(int slot) {
    const auto& names = bundledBankANames();
    if (slot >= 0 && slot < names.size() && names[slot].isNotEmpty())
        return names[slot];
    return juce::String::formatted("Patch %02d", slot + 1);
}

suite::BankRecord buildBundledBankA() {
    suite::BankRecord bank;
    bank.id = kBundledBankAId;
    bank.name = kBundledBankAName;
    bank.kind = suite::BankKind::Factory;
    bank.readOnly = true;
    bank.originalIndex = 0;

    const auto* raw = reinterpret_cast<const uint8_t*>(nl1presets::Alan_M_NL1_Bank_A_syx);
    const int available = nl1presets::Alan_M_NL1_Bank_A_syxSize / int(kNl1ProgFrameBytes);
    const int count = (raw != nullptr && available > 0) ? std::min(kBundledBankACount, available) : 0;
    bank.patches.reserve(size_t(count));
    for (int i = 0; i < count; ++i) {
        const uint8_t* frame = raw + size_t(i) * kNl1ProgFrameBytes;
        const juce::String name = bundledBankAName(i);
        suite::PatchRecord pr;
        pr.uri = juce::String(kBundledBankAId) + "::" + juce::String(i);
        pr.bankId = bank.id;
        pr.bankIndex = 0;
        pr.slotIndex = i;
        pr.name = name;
        pr.nativeCategory = name.upToFirstOccurrenceOf(" ", false, false);
        pr.stdCategory = suite::mapNativeCategoryToStandard(pr.nativeCategory, pr.name);
        pr.contentHash = suite::fnv1a64(frame + kNl1ProgPayloadOffset, kNl1ProgPayloadBytes);
        pr.readOnly = true;
        bank.patches.push_back(std::move(pr));
    }
    return bank;
}

struct KnobParamSpec {
    int adcCh;
    const char* id;
    const char* name;
    float defaultVal;
};

static constexpr KnobParamSpec kKnobParams[] = {
    { nl1::NordLead1Board::ADC_MASTER_LEVEL, "master_level", "Master Level",     0.92f },
    { nl1::NordLead1Board::ADC_PORTAMENTO,   "portamento",   "Portamento",       0.00f },
    { nl1::NordLead1Board::ADC_LFO1_RATE,    "lfo1_rate",    "LFO 1 Rate",       0.38f },
    { nl1::NordLead1Board::ADC_LFO1_AMT,     "lfo1_amt",     "LFO 1 Amount",     0.00f },
    { nl1::NordLead1Board::ADC_LFO2_RATE,    "lfo2_rate",    "LFO 2 / Arp Rate", 0.45f },
    { nl1::NordLead1Board::ADC_LFO2_AMT,     "lfo2_amt",     "LFO 2 / Arp Amt",  0.00f },
    { nl1::NordLead1Board::ADC_MOD_ENV_ATK,  "mod_env_atk",  "Mod Env Attack",   0.05f },
    { nl1::NordLead1Board::ADC_MOD_ENV_DEC,  "mod_env_dec",  "Mod Env Decay",    0.35f },
    { nl1::NordLead1Board::ADC_MOD_ENV_AMT,  "mod_env_amt",  "Mod Env Amount",   0.50f },
    { nl1::NordLead1Board::ADC_OSC2_SEMI,    "osc2_semi",    "Osc 2 Semitones",  0.50f },
    { nl1::NordLead1Board::ADC_OSC2_FINE,    "osc2_fine",    "Osc 2 Fine Tune",  0.50f },
    { nl1::NordLead1Board::ADC_FM_AMT,       "fm_amt",       "FM Amount",        0.00f },
    { nl1::NordLead1Board::ADC_OSC_PW,       "osc_pw",       "Pulse Width",      0.50f },
    { nl1::NordLead1Board::ADC_OSC_MIX,      "osc_mix",      "Osc Mix",          0.50f },
    { nl1::NordLead1Board::ADC_FILT_FREQ,    "filt_freq",    "Filter Frequency", 0.78f },
    { nl1::NordLead1Board::ADC_FILT_RES,     "filt_res",     "Filter Resonance", 0.12f },
    { nl1::NordLead1Board::ADC_FILT_ENV_AMT, "filt_env_amt", "Filter Env Amt",   0.45f },
    { nl1::NordLead1Board::ADC_FILT_ATK,     "filt_atk",     "Filter Attack",    0.04f },
    { nl1::NordLead1Board::ADC_FILT_DEC,     "filt_dec",     "Filter Decay",     0.42f },
    { nl1::NordLead1Board::ADC_FILT_SUS,     "filt_sus",     "Filter Sustain",   0.55f },
    { nl1::NordLead1Board::ADC_FILT_REL,     "filt_rel",     "Filter Release",   0.35f },
    { nl1::NordLead1Board::ADC_AMP_ATK,      "amp_atk",      "Amp Attack",       0.02f },
    { nl1::NordLead1Board::ADC_AMP_DEC,      "amp_dec",      "Amp Decay",        0.48f },
    { nl1::NordLead1Board::ADC_AMP_SUS,      "amp_sus",      "Amp Sustain",      0.82f },
    { nl1::NordLead1Board::ADC_AMP_REL,      "amp_rel",      "Amp Release",      0.32f },
    { nl1::NordLead1Board::ADC_GAIN,         "patch_gain",   "Patch Gain",       0.86f },
};

static bool looksLikeNordLead1Rom(const uint8_t* data, size_t size) {
    if (!data || size != nl1::NordLead1Board::kRomSize) return false;
    uint32_t ssp = (uint32_t(data[0]) << 24) | (uint32_t(data[1]) << 16)
                 | (uint32_t(data[2]) << 8)  | uint32_t(data[3]);
    uint32_t pc  = (uint32_t(data[4]) << 24) | (uint32_t(data[5]) << 16)
                 | (uint32_t(data[6]) << 8)  | uint32_t(data[7]);
    return (ssp >= 0x100000u && ssp <= 0x180000u && pc >= 0x000008u && pc < 0x001000u);
}

static bool extractRomFromFile(const juce::File& file, std::vector<uint8_t>& outBytes, juce::String& outLabel) {
    if (!file.existsAsFile()) return false;
    auto ext = file.getFileExtension().toLowerCase();

    if (ext == ".zip") {
        juce::ZipFile zip(file);
        for (int i = 0; i < zip.getNumEntries(); ++i) {
            const auto* entry = zip.getEntry(i);
            if (!entry || entry->uncompressedSize != int64_t(nl1::NordLead1Board::kRomSize)) continue;
            std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(i));
            if (!stream) continue;
            std::vector<uint8_t> buf(nl1::NordLead1Board::kRomSize);
            if (stream->read(buf.data(), int(buf.size())) == int(buf.size())
                && looksLikeNordLead1Rom(buf.data(), buf.size())) {
                outBytes = std::move(buf);
                outLabel = juce::File(entry->filename).getFileNameWithoutExtension();
                return true;
            }
        }
        return false;
    }

    juce::MemoryBlock mb;
    if (!file.loadFileAsData(mb)) return false;
    if (looksLikeNordLead1Rom(static_cast<const uint8_t*>(mb.getData()), mb.getSize())) {
        outBytes.assign(static_cast<const uint8_t*>(mb.getData()),
                        static_cast<const uint8_t*>(mb.getData()) + mb.getSize());
        outLabel = file.getFileNameWithoutExtension();
        return true;
    }
    return false;
}

} // namespace

juce::String OpenAmNl1Processor::paramIdForAdc(int adcCh) {
    for (const auto& spec : kKnobParams) {
        if (spec.adcCh == adcCh) return spec.id;
    }
    return {};
}

juce::AudioProcessorValueTreeState::ParameterLayout OpenAmNl1Processor::createParameterLayout() {
    auto grpPerf = std::make_unique<juce::AudioProcessorParameterGroup>("perf", "Performance", "|");
    auto grpLfo  = std::make_unique<juce::AudioProcessorParameterGroup>("lfo",  "LFO & Mod Env", "|");
    auto grpOsc  = std::make_unique<juce::AudioProcessorParameterGroup>("osc",  "Oscillators", "|");
    auto grpFilt = std::make_unique<juce::AudioProcessorParameterGroup>("filt", "Filter", "|");
    auto grpAmp  = std::make_unique<juce::AudioProcessorParameterGroup>("amp",  "Amplifier", "|");
    auto grpUni  = std::make_unique<juce::AudioProcessorParameterGroup>("unison", "Analog Unison", "|");
    auto grpHw   = std::make_unique<juce::AudioProcessorParameterGroup>("hw",   "Hardware", "|");

    for (const auto& spec : kKnobParams) {
        auto attrs = juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) {
                return juce::String(juce::roundToInt(v * 100.0f)) + "%";
            })
            .withValueFromStringFunction([](const juce::String& s) {
                return s.trim().trimCharactersAtEnd("%").trim().getFloatValue() * 0.01f;
            });
        auto p = std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ spec.id, 1 }, spec.name,
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), spec.defaultVal, attrs);

        const juce::String sid(spec.id);
        if (sid.startsWith("lfo") || sid.startsWith("mod_"))
            grpLfo->addChild(std::move(p));
        else if (sid.startsWith("osc") || sid == "fm_amt")
            grpOsc->addChild(std::move(p));
        else if (sid.startsWith("filt"))
            grpFilt->addChild(std::move(p));
        else if (sid.startsWith("amp") || sid == "patch_gain")
            grpAmp->addChild(std::move(p));
        else
            grpPerf->addChild(std::move(p));
    }

    auto trimAttrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) {
            const float db = 20.0f * std::log10(std::max(0.01f, v));
            return juce::String::formatted("%+.1f dB", db);
        })
        .withValueFromStringFunction([](const juce::String& s) {
            const float db = s.trim().upToFirstOccurrenceOf("d", false, true).trim().getFloatValue();
            return std::pow(10.0f, db / 20.0f);
        });
    grpHw->addChild(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "output_trim", 1 }, "Output Trim",
        juce::NormalisableRange<float>(0.5f, 3.0f, 0.01f), 1.85f, trimAttrs));
    grpHw->addChild(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "expansion_12v", 1 }, "12-Voice Expansion", true));

    auto detAttrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) { return juce::String(v, 1) + " ct"; })
        .withValueFromStringFunction([](const juce::String& s) { return s.trim().getFloatValue(); });
    auto sprAttrs = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + "%"; })
        .withValueFromStringFunction([](const juce::String& s) { return s.trim().trimCharactersAtEnd("%").trim().getFloatValue(); });
    grpUni->addChild(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "openam_unison_on", 1 }, "Analog Unison", false));
    grpUni->addChild(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "openam_unison_model", 1 }, "Analog Unison Model",
        juce::StringArray{ "Classic", "Analog 60%", "Analog Full" }, 1));
    grpUni->addChild(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{ "openam_unison_voices", 1 }, "Analog Unison Voices", 2, 12, 4));
    grpUni->addChild(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "openam_unison_detune", 1 }, "Analog Unison Detune",
        juce::NormalisableRange<float>(0.0f, 50.0f, 0.1f), 14.0f, detAttrs));
    grpUni->addChild(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "openam_unison_spread", 1 }, "Analog Unison Spread",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 75.0f, sprAttrs));
    grpUni->addChild(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "openam_unison_body", 1 }, "Analog Unison Body", true));
    grpUni->addChild(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "openam_unison_vintage", 1 }, "Analog Unison Vintage", true));

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::move(grpPerf));
    layout.add(std::move(grpLfo));
    layout.add(std::move(grpOsc));
    layout.add(std::move(grpFilt));
    layout.add(std::move(grpAmp));
    layout.add(std::move(grpUni));
    layout.add(std::move(grpHw));
    return layout;
}

OpenAmNl1Processor::OpenAmNl1Processor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      board_(std::make_unique<nl1::NordLead1Board>()),
      secondaryBoard_(std::make_unique<nl1::NordLead1Board>()),
      apvts_(*this, nullptr, "PARAMS", createParameterLayout()),
      midiCc_(apvts_) {
    DualBoardPool::instance().acquire();
    for (size_t i = 0; i < kNumKnobParams; ++i) {
        const auto& spec = kKnobParams[i];
        apvts_.addParameterListener(spec.id, this);
        knobRawPtrs_[i] = apvts_.getRawParameterValue(spec.id);
        knobCcEntries_[i] = midiCc_.findEntry(knobRawPtrs_[i]);
    }
    outputTrimRaw_ = apvts_.getRawParameterValue("output_trim");
    expansion12vRaw_ = apvts_.getRawParameterValue("expansion_12v");
    unisonOnRaw_ = apvts_.getRawParameterValue("openam_unison_on");
    unisonModelRaw_ = apvts_.getRawParameterValue("openam_unison_model");
    unisonVoicesRaw_ = apvts_.getRawParameterValue("openam_unison_voices");
    unisonDetuneRaw_ = apvts_.getRawParameterValue("openam_unison_detune");
    unisonSpreadRaw_ = apvts_.getRawParameterValue("openam_unison_spread");
    unisonBodyRaw_ = apvts_.getRawParameterValue("openam_unison_body");
    unisonVintageRaw_ = apvts_.getRawParameterValue("openam_unison_vintage");
    outputTrimCc_ = midiCc_.findEntry(outputTrimRaw_);
    unisonOnCc_ = midiCc_.findEntry(unisonOnRaw_);
    unisonModelCc_ = midiCc_.findEntry(unisonModelRaw_);
    unisonVoicesCc_ = midiCc_.findEntry(unisonVoicesRaw_);
    unisonDetuneCc_ = midiCc_.findEntry(unisonDetuneRaw_);
    unisonSpreadCc_ = midiCc_.findEntry(unisonSpreadRaw_);
    unisonBodyCc_ = midiCc_.findEntry(unisonBodyRaw_);
    unisonVintageCc_ = midiCc_.findEntry(unisonVintageRaw_);
    apvts_.addParameterListener("output_trim", this);
    apvts_.addParameterListener("expansion_12v", this);

    extSettings_.qwertyCaptureEnabled = (wrapperType == wrapperType_Standalone);
    extSettings_.rt.limiterMode = static_cast<int>(suite::SafetyLimiter::Mode::SoftClip);
    if (wrapperType != wrapperType_Undefined)
        extSettings_.loadDefaults("OpenAM-NL1");
    if (wrapperType != wrapperType_Standalone)
        extSettings_.qwertyCaptureEnabled = false;

    analogUnison_.prepare(currentSampleRate_);
    safetyLimiter_.prepare(currentSampleRate_);
    postFx_.prepare(currentSampleRate_);
    refreshAudioThreadSettings();

    const bool hasSavedSession = (wrapperType != wrapperType_Undefined)
        && lastSession_.storageFile().existsAsFile();
    if (!autoDiscoverAndLoadRom(false, !hasSavedSession)) {
        publishUiSnapshot();
    }

    patchManager_.setCartridgeSlots({
        { "pcmcia_slot", "PCMCIA Card", {} }
    });
    if (wrapperType != wrapperType_Undefined)
        patchManager_.loadDatabase();
    syncPatchBankManager();

    captureSavedKnobSnapshot();
    undoManager_.reset(savedEditBlob_);
    abSlots_.captureCurrentIntoActive(savedEditBlob_);

    lastSession_.initialize();
    if (!stateRestored_ && board_ && board_->hasRom()) {
        const bool turbo = getExtendedSettings().rt.turboMidi;
        const juce::ScopedLock sl(boardLock_);
        if (!board_->isDspAudioActive())
            board_->fastBoot();
        seedBlankUserEepromLocked(*board_, turbo);
        currentProgram_.store(kDefaultFactoryProgram, std::memory_order_relaxed);
        activeBundledSlot_.store(-1, std::memory_order_relaxed);
        board_->advanceMs(15.0);
        board_->sendMidiProgramChange(0, uint8_t(kDefaultFactoryProgram));
        board_->advanceMs(35.0);
        waitForProgramDisplayLocked(*board_, kDefaultFactoryProgram);
        clonePrimaryToSecondaryLocked();
        publishUiSnapshot();
    }
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz(30);
}

OpenAmNl1Processor::~OpenAmNl1Processor() {
    stopTimer();
    lastSession_.shutdown();
    for (const auto& spec : kKnobParams) {
        apvts_.removeParameterListener(spec.id, this);
    }
    apvts_.removeParameterListener("output_trim", this);
    apvts_.removeParameterListener("expansion_12v", this);
    DualBoardPool::instance().release();
}

void OpenAmNl1Processor::timerCallback() {
    const int wanted = desiredLatencySamples_.load(std::memory_order_acquire);
    if (wanted != getLatencySamples())
        setLatencySamples(wanted);
}

void OpenAmNl1Processor::parameterChanged(const juce::String& parameterID, float newValue) {
    if (parameterID == "output_trim") {
        outputGainLinear_.store(std::clamp(newValue, 0.25f, 4.0f), std::memory_order_relaxed);
        return;
    }
    if (parameterID == "expansion_12v") {
        uiSetExpansion12Voice(newValue >= 0.5f);
        return;
    }
    for (const auto& spec : kKnobParams) {
        if (parameterID == spec.id) {
            uiCmdQueue_.push({ HwCmdKind::SetKnobAdc, spec.adcCh, 0, std::clamp(newValue, 0.0f, 1.0f) });
            return;
        }
    }
}

void OpenAmNl1Processor::pushAllParametersToBoardLocked() {
    if (!board_) return;
    for (size_t i = 0; i < kNumKnobParams; ++i) {
        const float eff = MidiCcMapping::valueForEntry(knobCcEntries_[i], knobRawPtrs_[i]);
        board_->setKnobNorm(kKnobParams[i].adcCh, eff);
    }
    if (outputTrimRaw_ != nullptr) {
        outputGainLinear_.store(std::clamp(outputTrimRaw_->load(std::memory_order_relaxed), 0.25f, 4.0f),
                                std::memory_order_relaxed);
    }
    board_->setPitchStick(pitchStickUi_);
    board_->setModWheel(modWheelUi_);
}

void OpenAmNl1Processor::clonePrimaryToSecondaryLocked(int syncSamples) {
    if (!board_) return;
    secondaryBoard_ = std::make_unique<nl1::NordLead1Board>(*board_);
    noteRouter_.reset();
    if (syncSamples > 0)
        noteRouter_.markBoard1Sync(syncSamples);
}

void OpenAmNl1Processor::sendControlMidiToBoards(const uint8_t* bytes, size_t len, int syncSamples) noexcept {
    if (bytes == nullptr || len == 0 || !board_ || !board_->hasRom()) return;
    board_->sendMidiMessage(bytes, len);
    if (secondaryBoard_ && secondaryBoard_->hasRom()) {
        secondaryBoard_->sendMidiMessage(bytes, len);
        noteRouter_.markBoard1Sync(syncSamples);
    }
}

bool OpenAmNl1Processor::isMonoVoiceModeLocked() const noexcept {
    if (!board_) return false;
    const bool monoOrLegato = board_->getLogicalLed(21) || board_->getLogicalLed(22);
    const bool monoUnison = board_->getLogicalLed(20) && !board_->getLogicalLed(23);
    return monoOrLegato || monoUnison;
}

uint64_t OpenAmNl1Processor::boardDspInstructionsForTesting(int boardIdx) const noexcept {
    if (boardIdx < 0 || boardIdx >= kNumBoards) return 0;
    return snapTripleBuf_.copyLatest().boardDspInstructions[size_t(boardIdx)];
}

bool OpenAmNl1Processor::loadRomBytesInternal(const uint8_t* data, size_t len,
                                              const juce::String& label, const juce::File& sourceFile,
                                              bool loadDefaultPatch, bool bootNow) {
    if (!looksLikeNordLead1Rom(data, len)) return false;

    const juce::String sha = suite::sha256Hex(data, len);
    const juce::String crc = juce::String::formatted("%08X", suite::crc32(data, len));

    boardSwapBusy_.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(boardLock_);
        board_->setHostSampleRate(currentSampleRate_);
        bool exp12 = true;
        if (auto* p = apvts_.getRawParameterValue("expansion_12v")) {
            exp12 = (p->load() >= 0.5f);
        }
        board_->setExpansion12Voice(exp12);
        if (!board_->loadRom(data, len)) {
            boardSwapBusy_.store(false, std::memory_order_release);
            return false;
        }
        uiCmdQueue_.clear();
        activeBundledSlot_.store(-1, std::memory_order_relaxed);
        activeTapCount_ = 0;
        uiButtonMaskShadow_.store(0u, std::memory_order_release);
        board_->setButtonMask(0);
        if (bootNow) {
            board_->fastBoot();
            if (loadDefaultPatch) {
                seedBlankUserEepromLocked(*board_, getExtendedSettings().rt.turboMidi);
            }
            pushAllParametersToBoardLocked();
            if (loadDefaultPatch) {
                currentProgram_.store(kDefaultFactoryProgram, std::memory_order_relaxed);
                board_->advanceMs(15.0);
                board_->sendMidiProgramChange(0, uint8_t(kDefaultFactoryProgram));
                board_->advanceMs(35.0);
                waitForProgramDisplayLocked(*board_, kDefaultFactoryProgram);
            }
        } else {
            pushAllParametersToBoardLocked();
        }
        clonePrimaryToSecondaryLocked();
        midiOutFramer_.reset();
        {
            std::lock_guard<std::mutex> ml(metaMutex_);
            romLabel_ = label.isNotEmpty() ? label : "NL1 v2.70";
            romPath_ = sourceFile.getFullPathName();
            romSha256_ = sha;
            romCrc32Hex_ = crc;
        }
        publishUiSnapshot();
    }
    boardSwapBusy_.store(false, std::memory_order_release);

    if (sourceFile.existsAsFile()) saveLastRomPath(sourceFile);
    lastSession_.markDirty();
    return true;
}

bool OpenAmNl1Processor::loadRomFile(const juce::File& file, bool loadDefaultPatch, bool bootNow) {
    std::vector<uint8_t> bytes;
    juce::String label;
    if (!extractRomFromFile(file, bytes, label)) return false;
    return loadRomBytesInternal(bytes.data(), bytes.size(), label, file, loadDefaultPatch, bootNow);
}

bool OpenAmNl1Processor::loadRomMemory(const uint8_t* data, size_t len, const juce::String& label) {
    return loadRomBytesInternal(data, len, label, juce::File());
}

void OpenAmNl1Processor::saveLastRomPath(const juce::File& file) {
    juce::PropertiesFile::Options opts;
    opts.applicationName = "OpenAM-NL1";
    opts.filenameSuffix = ".settings";
    opts.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile props(opts);
    props.setValue("lastRomPath", file.getFullPathName());
    props.saveIfNeeded();
}

juce::File OpenAmNl1Processor::readLastRomPath() const {
    juce::PropertiesFile::Options opts;
    opts.applicationName = "OpenAM-NL1";
    opts.filenameSuffix = ".settings";
    opts.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile props(opts);
    auto s = props.getValue("lastRomPath");
    return s.isNotEmpty() ? juce::File(s) : juce::File();
}

bool OpenAmNl1Processor::autoDiscoverAndLoadRom(bool loadDefaultPatch, bool bootNow) {
    std::vector<juce::File> searchDirs;
    auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    auto cwdDir = juce::File::getCurrentWorkingDirectory();
    auto docDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("OpenAM-NL1/roms");
    auto dlDir  = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");

    auto saved = readLastRomPath();
    if (saved.existsAsFile() && loadRomFile(saved, loadDefaultPatch, bootNow)) return true;

    searchDirs.push_back(cwdDir.getChildFile("roms"));
    searchDirs.push_back(exeDir.getChildFile("roms"));
    searchDirs.push_back(exeDir.getParentDirectory().getChildFile("roms"));
    searchDirs.push_back(exeDir.getParentDirectory().getParentDirectory().getChildFile("roms"));
    searchDirs.push_back(docDir);

    for (const auto& dir : searchDirs) {
        if (!dir.isDirectory()) continue;
        for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.bin;*.rom;*.zip")) {
            if (loadRomFile(f, loadDefaultPatch, bootNow)) return true;
        }
    }

    if (dlDir.isDirectory()) {
        for (const auto& f : dlDir.findChildFiles(juce::File::findFiles, false, "*Lead*1*.*")) {
            if (loadRomFile(f, loadDefaultPatch, bootNow)) return true;
        }
    }
    return false;
}

bool OpenAmNl1Processor::sendSysexBytes(const uint8_t* bytes, size_t len, bool markDirty) {
    if (bytes == nullptr || len < 4) return false;
    const bool turbo = getExtendedSettings().rt.turboMidi;

    boardSwapBusy_.store(true, std::memory_order_release);
    bool ok = false;
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_ && board_->hasRom()) {
            streamSysexLocked(*board_, bytes, len, turbo);
            if (secondaryBoard_ && secondaryBoard_->hasRom()) {
                streamSysexLocked(*secondaryBoard_, bytes, len, turbo);
                const int syncSamples = (len > kNl1ProgFrameBytes) ? bankSysexSyncSamples_ : patchSysexSyncSamples_;
                noteRouter_.markBoard1Sync(syncSamples);
            }
            publishUiSnapshot();
            ok = true;
        }
    }
    boardSwapBusy_.store(false, std::memory_order_release);
    if (ok && markDirty) lastSession_.markDirty();
    return ok;
}

bool OpenAmNl1Processor::loadSysexFile(const juce::File& file) {
    juce::MemoryBlock mb;
    if (!file.loadFileAsData(mb)) return false;
    if (file.hasFileExtension(".mid")) {
        juce::MidiFile mf;
        juce::MemoryInputStream mis(mb, false);
        if (!mf.readFrom(mis)) return false;
        std::vector<uint8_t> syx;
        for (int t = 0; t < mf.getNumTracks(); ++t) {
            if (const auto* trk = mf.getTrack(t)) {
                for (int i = 0; i < trk->getNumEvents(); ++i) {
                    const auto& msg = trk->getEventPointer(i)->message;
                    if (msg.isSysEx())
                        syx.insert(syx.end(), msg.getRawData(), msg.getRawData() + msg.getRawDataSize());
                }
            }
        }
        if (syx.empty() || !sendSysexBytes(syx.data(), syx.size())) return false;
    } else if (!sendSysexBytes(static_cast<const uint8_t*>(mb.getData()), mb.getSize())) {
        return false;
    }
    activeBundledSlot_.store(-1, std::memory_order_relaxed);
    return true;
}

bool OpenAmNl1Processor::exportEepromDump(const juce::File& file) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_) return false;
    const auto& data = board_->eeprom().data();
    return file.replaceWithData(data.data(), data.size());
}

bool OpenAmNl1Processor::exportCurrentSysex(const juce::File& file) {
    // Ask the firmware for a program dump of each User slot (Bank 1, programs 1-40).
    std::vector<uint8_t> syx;
    boardSwapBusy_.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_ && board_->hasRom()) {
            const uint8_t globalCh = uint8_t(board_->eeprom().data()[2006] & 0x0Fu);
            for (uint8_t slot = 0; slot < 40; ++slot) {
                const uint8_t request[] = { 0xF0, 0x33, globalCh, 0x04, 0x0B, slot, 0xF7 };
                board_->sendMidiMessage(request, sizeof(request));
                // Keep F0..F7 only. Messages after the dump stay queued for the host MIDI output.
                std::vector<uint8_t> frame;
                uint8_t b = 0;
                for (int ms = 0; ms < 200 && (frame.empty() || frame.back() != 0xF7); ms += 5) {
                    board_->advanceMs(5.0);
                    while ((frame.empty() || frame.back() != 0xF7) && board_->popMidiOutByte(b))
                        if (b == 0xF0 || !frame.empty()) frame.push_back(b);
                }
                if (frame.size() != kNl1ProgFrameBytes || frame[4] != 0x01 || frame[5] != slot) break;
                syx.insert(syx.end(), frame.begin(), frame.end());
            }
        }
    }
    boardSwapBusy_.store(false, std::memory_order_release);
    return syx.size() == 40 * kNl1ProgFrameBytes && file.replaceWithData(syx.data(), syx.size());
}

bool OpenAmNl1Processor::importPcmciaCard(const juce::File& file) {
    if (!file.existsAsFile()) return false;
    const bool ok = file.hasFileExtension("syx") ? loadSysexFile(file) : false;
    if (ok) {
        patchManager_.setCartridgePath("pcmcia_slot", file.getFullPathName());
        syncPatchBankManager();
    }
    return ok;
}

juce::String OpenAmNl1Processor::getRomPath() const {
    std::lock_guard<std::mutex> ml(metaMutex_);
    return romPath_;
}

juce::String OpenAmNl1Processor::getRomSha256() const {
    std::lock_guard<std::mutex> ml(metaMutex_);
    return romSha256_;
}

juce::String OpenAmNl1Processor::getRomCrc32Hex() const {
    std::lock_guard<std::mutex> ml(metaMutex_);
    return romCrc32Hex_;
}

void OpenAmNl1Processor::prepareToPlay(double sampleRate, int) {
    currentSampleRate_ = (sampleRate >= 8000.0) ? sampleRate : 48000.0;
    syncWindowSamples_ = std::max(1, int(std::lround(currentSampleRate_ * 0.08)));
    programSyncSamples_ = std::max(1, int(std::lround(currentSampleRate_ * 0.16)));
    tailArmSamples_ = std::max(1, int(std::lround(currentSampleRate_ * 0.15)));
    tailRefreshSamples_ = std::max(1, int(std::lround(currentSampleRate_ * 0.10)));
    patchSysexSyncSamples_ = std::max(1, int(std::lround(currentSampleRate_ * 0.15)));
    bankSysexSyncSamples_ = std::max(1, int(std::lround(currentSampleRate_ * 1.00)));
    analogUnison_.prepare(currentSampleRate_);
    safetyLimiter_.prepare(currentSampleRate_);
    postFx_.prepare(currentSampleRate_);
    outputGainSmoothed_.reset(currentSampleRate_, 0.02);
    outputGainSmoothed_.setCurrentAndTargetValue(outputGainLinear_.load(std::memory_order_relaxed));
    refreshAudioThreadSettings();
    setLatencySamples(safetyLimiter_.latencySamples());
    midiOutFramer_.reset();
    hostWasPlaying_ = false;
    midiClockAccumSamples_ = 0.0;

    boardSwapBusy_.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_)
            board_->setHostSampleRate(currentSampleRate_);
        if (secondaryBoard_)
            secondaryBoard_->setHostSampleRate(currentSampleRate_);
    }
    boardSwapBusy_.store(false, std::memory_order_release);
}

void OpenAmNl1Processor::releaseResources() {
    analogUnison_.reset();
    safetyLimiter_.reset();
    postFx_.reset();
}

void OpenAmNl1Processor::releaseTrackedNotes(int channelOrNegAll) noexcept {
    // Real Lead 1 OS v2.70 ignores CC 123 (All Notes Off) and CC 120 (All Sound Off)
    // alone, so explicitly emit Note Off + Sustain Off for every tracked active note.
    const int chStart = (channelOrNegAll >= 0 && channelOrNegAll < 16) ? channelOrNegAll : 0;
    const int chEnd   = (channelOrNegAll >= 0 && channelOrNegAll < 16) ? (channelOrNegAll + 1) : 16;
    const bool secondaryReady = secondaryBoard_ && secondaryBoard_->hasRom();
    for (int ch = chStart; ch < chEnd; ++ch) {
        if (board_ && board_->hasRom())
            board_->sendMidiCC(uint8_t(ch), 64, 0);
        if (secondaryReady)
            secondaryBoard_->sendMidiCC(uint8_t(ch), 64, 0);
        activeNotesChLo_[size_t(ch)] = 0;
        activeNotesChHi_[size_t(ch)] = 0;
    }
    noteRouter_.releaseChannelNotes(channelOrNegAll, tailArmSamples_, [this](int bIdx, int ch, int note) {
        auto* target = board_.get();
        if (bIdx == 1) target = secondaryBoard_.get();
        if (target != nullptr && target->hasRom())
            target->sendMidiNoteOff(uint8_t(ch), uint8_t(note), 0);
    });
    if (channelOrNegAll < 0) {
        noteRouter_.releaseAllKeybed(tailArmSamples_, [this](int bIdx, int key) {
            auto* target = board_.get();
            if (bIdx == 1) target = secondaryBoard_.get();
            if (target != nullptr && target->hasRom())
                target->setKeybedKey(key, false, 0);
        });
    }
    if (chStart == 0 && chEnd == 16) {
        activeNotesLo_ = 0;
        activeNotesHi_ = 0;
    } else {
        uint64_t anyLo = 0, anyHi = 0;
        for (int ch = 0; ch < 16; ++ch) {
            anyLo |= activeNotesChLo_[size_t(ch)];
            anyHi |= activeNotesChHi_[size_t(ch)];
        }
        activeNotesLo_ = anyLo;
        activeNotesHi_ = anyHi;
    }
}

void OpenAmNl1Processor::reset() {
    boardSwapBusy_.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(boardLock_);
        releaseTrackedNotes(-1);
        uiActiveNotesLoShadow_.store(0, std::memory_order_relaxed);
        uiActiveNotesHiShadow_.store(0, std::memory_order_relaxed);
        const uint8_t cc120[3] = { 0xB0, 120, 0 };
        const uint8_t cc123[3] = { 0xB0, 123, 0 };
        sendControlMidiToBoards(cc120, 3, syncWindowSamples_);
        sendControlMidiToBoards(cc123, 3, syncWindowSamples_);
        midiOutFramer_.reset();
    }
    boardSwapBusy_.store(false, std::memory_order_release);
    analogUnison_.reset();
    safetyLimiter_.reset();
    postFx_.reset();
}

bool OpenAmNl1Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int b = 1; b < layouts.outputBuses.size(); ++b) {
        const auto& cs = layouts.outputBuses[b];
        if (!cs.isDisabled() && cs != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void OpenAmNl1Processor::drainUiCommandsOnAudio() noexcept {
    HwCommand cmd;
    while (uiCmdQueue_.pop(cmd)) {
        if (!board_) continue;
        const bool dualEnabled = board_->isExpansion12Voice()
                              && secondaryBoard_ != nullptr
                              && secondaryBoard_->hasRom();
        switch (cmd.kind) {
        case HwCmdKind::PressButton: {
            const int bit = cmd.arg1;
            const bool pressed = (cmd.arg2 != 0);
            for (int i = 0; i < activeTapCount_; ) {
                if (activeTaps_[size_t(i)].bit == bit) {
                    activeTaps_[size_t(i)] = activeTaps_[size_t(--activeTapCount_)];
                    continue;
                }
                ++i;
            }
            board_->setButton(bit, pressed);
            if (secondaryBoard_) {
                secondaryBoard_->setButton(bit, pressed);
                noteRouter_.markBoard1Sync(syncWindowSamples_);
            }
            break;
        }
        case HwCmdKind::TapButton: {
            const int bit = cmd.arg1;
            const int holdMs = std::clamp(cmd.arg2, 10, 500);
            const int holdSamples = std::max(1, int(std::lround(currentSampleRate_ * double(holdMs) * 0.001)));
            board_->setButton(bit, true);
            if (secondaryBoard_) {
                secondaryBoard_->setButton(bit, true);
                noteRouter_.markBoard1Sync(syncWindowSamples_);
            }
            bool updated = false;
            for (int i = 0; i < activeTapCount_; ++i) {
                if (activeTaps_[size_t(i)].bit == bit) {
                    activeTaps_[size_t(i)].samplesLeft = holdSamples;
                    updated = true;
                    break;
                }
            }
            if (!updated && activeTapCount_ < kMaxActiveTaps)
                activeTaps_[size_t(activeTapCount_++)] = { bit, holdSamples };
            break;
        }
        case HwCmdKind::SetKnobAdc: {
            const float val = std::clamp(cmd.fval, 0.0f, 1.0f);
            board_->setKnobNorm(cmd.arg1, val);
            if (secondaryBoard_) {
                secondaryBoard_->setKnobNorm(cmd.arg1, val);
                noteRouter_.markBoard1Sync(syncWindowSamples_);
            }
            break;
        }
        case HwCmdKind::SetPitchStick:
            pitchStickUi_ = std::clamp(cmd.fval, -1.0f, 1.0f);
            board_->setPitchStick(pitchStickUi_);
            if (secondaryBoard_) {
                secondaryBoard_->setPitchStick(pitchStickUi_);
                noteRouter_.markBoard1Sync(syncWindowSamples_);
            }
            break;
        case HwCmdKind::SetModWheel:
            modWheelUi_ = std::clamp(cmd.fval, 0.0f, 1.0f);
            board_->setModWheel(modWheelUi_);
            if (secondaryBoard_) {
                secondaryBoard_->setModWheel(modWheelUi_);
                noteRouter_.markBoard1Sync(syncWindowSamples_);
            }
            break;
        case HwCmdKind::SetKeybedKey: {
            const int k = std::clamp(cmd.arg1, 0, 48);
            const bool down = (cmd.arg2 > 0);
            const uint8_t vel = uint8_t(std::clamp(cmd.arg2, 1, 127));
            if (board_->hasRom()) {
                int targetIdx = 0;
                if (down)
                    targetIdx = noteRouter_.routeKeybedDown(k, dualEnabled, isMonoVoiceModeLocked(), tailArmSamples_);
                if (!down)
                    targetIdx = noteRouter_.routeKeybedUp(k, tailArmSamples_);
                auto* target = board_.get();
                if (targetIdx == 1 && secondaryBoard_) target = secondaryBoard_.get();
                target->setKeybedKey(k, down, vel);
            }
            const int midiNote = 36 + k;
            if (down) {
                if (midiNote < 64) activeNotesLo_ |= (1ULL << midiNote);
                else if (midiNote < 128) activeNotesHi_ |= (1ULL << (midiNote - 64));
            } else {
                if (midiNote < 64) activeNotesLo_ &= ~(1ULL << midiNote);
                else if (midiNote < 128) activeNotesHi_ &= ~(1ULL << (midiNote - 64));
            }
            break;
        }
        case HwCmdKind::SendMidiNote: {
            const int n = std::clamp(cmd.arg1, 0, 127);
            const bool down = (cmd.arg2 > 0);
            const uint8_t vel = uint8_t(std::clamp(cmd.arg2, 1, 127));
            if (board_->hasRom()) {
                if (down) {
                    const int targetIdx = noteRouter_.routeNoteOn(0, n, dualEnabled, isMonoVoiceModeLocked(), tailArmSamples_);
                    auto* target = board_.get();
                    if (targetIdx == 1 && secondaryBoard_) target = secondaryBoard_.get();
                    target->sendMidiNoteOn(0, uint8_t(n), vel);
                }
                if (!down) {
                    const int targetIdx = noteRouter_.routeNoteOff(0, n, tailArmSamples_);
                    auto* target = board_.get();
                    if (targetIdx == 1 && secondaryBoard_) target = secondaryBoard_.get();
                    target->sendMidiNoteOff(0, uint8_t(n), 0);
                }
            }
            if (down) {
                if (n < 64) { activeNotesLo_ |= (1ULL << n); activeNotesChLo_[0] |= (1ULL << n); }
                else { activeNotesHi_ |= (1ULL << (n - 64)); activeNotesChHi_[0] |= (1ULL << (n - 64)); }
            } else {
                if (n < 64) { activeNotesLo_ &= ~(1ULL << n); activeNotesChLo_[0] &= ~(1ULL << n); }
                else { activeNotesHi_ &= ~(1ULL << (n - 64)); activeNotesChHi_[0] &= ~(1ULL << (n - 64)); }
            }
            break;
        }
        case HwCmdKind::SelectProgram: {
            const int p = std::clamp(cmd.arg1, 0, 98);
            currentProgram_.store(p, std::memory_order_relaxed);
            if (board_->hasRom())
                board_->sendMidiProgramChange(0, uint8_t(p));
            if (secondaryBoard_ && secondaryBoard_->hasRom()) {
                secondaryBoard_->sendMidiProgramChange(0, uint8_t(p));
                noteRouter_.markBoard1Sync(programSyncSamples_);
            }
            break;
        }
        case HwCmdKind::Panic: {
            releaseTrackedNotes(-1);
            uiActiveNotesLoShadow_.store(0, std::memory_order_relaxed);
            uiActiveNotesHiShadow_.store(0, std::memory_order_relaxed);
            const uint8_t cc120[3] = { 0xB0, 120, 0 };
            const uint8_t cc123[3] = { 0xB0, 123, 0 };
            sendControlMidiToBoards(cc120, 3, syncWindowSamples_);
            sendControlMidiToBoards(cc123, 3, syncWindowSamples_);
            break;
        }
        }
    }
    uiShadowDirty_.store(false, std::memory_order_release);
}

void OpenAmNl1Processor::syncHostMidiClock(int numSamples) noexcept {
    if (!board_ || !board_->hasRom()) return;
    double bpm = 120.0;
    bool playing = false;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            if (pos->getBpm().hasValue() && *pos->getBpm() > 20.0)
                bpm = std::clamp(*pos->getBpm(), 30.0, 300.0);
            playing = pos->getIsPlaying();
        }
    }
    const bool dualEnabled = board_->isExpansion12Voice()
                          && secondaryBoard_ != nullptr
                          && secondaryBoard_->hasRom();
    const bool panelHeld = activeTapCount_ > 0 || board_->getButtonMask() != 0;
    const bool mirrorClockToBoard1 = noteRouter_.shouldStepBoard1(
        dualEnabled,
        dualEnabled && secondaryBoard_->hasActiveVoices(),
        dualEnabled && secondaryBoard_->hasPendingMidiIn(),
        panelHeld);
    if (playing && !hostWasPlaying_) {
        board_->sendMidiByte(0xFA); // MIDI Start
        if (mirrorClockToBoard1) secondaryBoard_->sendMidiByte(0xFA);
        midiClockAccumSamples_ = 0.0;
    } else if (!playing && hostWasPlaying_) {
        board_->sendMidiByte(0xFC); // MIDI Stop
        if (mirrorClockToBoard1) secondaryBoard_->sendMidiByte(0xFC);
    }
    hostWasPlaying_ = playing;

    if (playing) {
        const double samplesPerClock = (currentSampleRate_ * 60.0) / (bpm * 24.0);
        midiClockAccumSamples_ += double(numSamples);
        while (midiClockAccumSamples_ >= samplesPerClock) {
            midiClockAccumSamples_ -= samplesPerClock;
            board_->sendMidiByte(0xF8); // 24 PPQ MIDI Timing Clock
            if (mirrorClockToBoard1) secondaryBoard_->sendMidiByte(0xF8);
        }
    }
}

void OpenAmNl1Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    bypassReleased_ = false;
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    const double blockStartMs = juce::Time::getMillisecondCounterHiRes();

    // Only skip if an offline ROM swap / full state reload is actively replacing board memory.
    // Normal UI interaction (knobs, buttons, taps, pitch/mod, keybed, snapshots) NEVER blocks audio!
    if (boardSwapBusy_.load(std::memory_order_acquire) || !board_) {
        // Keep the MIDI for the next block, so a note-off sent during a SysEx or ROM load still arrives.
        for (const auto metadata : midiMessages)
            heldMidi_.addEvent(metadata.data, metadata.numBytes, 0);
        buffer.clear();
        return;
    }
    if (!heldMidi_.isEmpty()) {
        heldMidi_.addEvents(midiMessages, 0, -1, 0);
        midiMessages.swapWith(heldMidi_);
        heldMidi_.clear();
    }

    const auto prevRt = rtSettingsAudio_;
    const bool hadIncomingMidi = !midiMessages.isEmpty();
    rtSettingsAudio_ = rtSettingsBuf_.read();
    // A note-off after a channel filter or scale lock change would miss its note
    if (rtSettingsAudio_.midiChannelFilter != prevRt.midiChannelFilter
        || rtSettingsAudio_.scaleLockRoot != prevRt.scaleLockRoot
        || rtSettingsAudio_.scaleLockType != prevRt.scaleLockType)
        releaseTrackedNotes(-1);
    drainUiCommandsOnAudio();

    auto* outL = buffer.getWritePointer(0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : outL;

    if (!board_->hasRom()) {
        for (const auto metadata : midiMessages) {
            const auto msg = metadata.getMessage();
            const int chFilter = rtSettingsAudio_.midiChannelFilter;
            if (!msg.isSysEx() && chFilter > 0 && msg.getChannel() > 0 && msg.getChannel() != chFilter)
                continue;
            if (msg.isControllerOfType(121)) {
                midiCc_.clearPerformance();
                continue;
            }
            if (msg.isController()) {
                const int cc = msg.getControllerNumber();
                if (cc != 120 && cc != 123 && midiCc_.applyCc(cc, msg.getControllerValue()))
                    lastSession_.markDirty();
            }
        }
        if (advanceTapsLocked(numSamples))
            publishUiSnapshot();
        buffer.clear();
        return;
    }

    // Bridge DAW tempo & transport into MC68331 MIDI Clock (0xF8 / 0xFA / 0xFC)
    syncHostMidiClock(numSamples);

    double bpmForFx = 120.0;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            if (pos->getBpm().hasValue())
                bpmForFx = std::clamp(*pos->getBpm(), 30.0, 300.0);
        }
    }

    const bool dualEnabled = board_->isExpansion12Voice()
                          && secondaryBoard_ != nullptr
                          && secondaryBoard_->hasRom();

    // Deliver incoming host MIDI events and button tap releases at sample-accurate sub-block boundaries
    int cursor = 0;
    auto renderSegment = [&](int targetPos) {
        constexpr int kMixChunk = 512;
        float board1L[kMixChunk];
        float board1R[kMixChunk];
        while (cursor < targetPos) {
            const int remaining = targetPos - cursor;
            const int step = std::min(kMixChunk, nextTapExpirySampleLocked(remaining));
            float* segL = outL + cursor;
            float* segR = (outR != outL) ? (outR + cursor) : nullptr;
            const bool panelHeld = activeTapCount_ > 0 || board_->getButtonMask() != 0;
            const bool stepBoard1 = noteRouter_.shouldStepBoard1(
                dualEnabled,
                dualEnabled && secondaryBoard_->hasActiveVoices(),
                dualEnabled && secondaryBoard_->hasPendingMidiIn(),
                panelHeld);
            if (!stepBoard1) {
                board_->renderAudio(segL, segR, step);
            }
            if (stepBoard1) {
                struct Board1Job {
                    nl1::NordLead1Board* board;
                    float* dstL;
                    float* dstR;
                    int frames;
                } job{ secondaryBoard_.get(), board1L, (segR != nullptr) ? board1R : nullptr, step };
                const auto runB1 = [](void* p) noexcept {
                    auto* j = static_cast<Board1Job*>(p);
                    j->board->renderAudio(j->dstL, j->dstR, j->frames);
                };
                int workerSlot = -1;
                if (step >= 256) {
                    workerSlot = DualBoardPool::instance().tryDispatch(runB1, &job);
                }
                board_->renderAudio(segL, segR, step);
                DualBoardPool::instance().completeOrSteal(workerSlot, runB1, &job);

                float b1Peak = 0.0f;
                for (int i = 0; i < step; ++i) {
                    segL[i] += board1L[i];
                    b1Peak = std::max(b1Peak, std::fabs(board1L[i]));
                    if (segR != nullptr) {
                        segR[i] += board1R[i];
                        b1Peak = std::max(b1Peak, std::fabs(board1R[i]));
                    }
                }
                noteRouter_.advanceBoard1Counters(step, b1Peak, secondaryBoard_->hasActiveVoices(), tailRefreshSamples_);
            }
            cursor += step;
            advanceTapsLocked(step);
        }
    };

    for (const auto metadata : midiMessages) {
        const int evPos = std::clamp(metadata.samplePosition, cursor, numSamples);
        if (evPos > cursor)
            renderSegment(evPos);

        const auto msg = metadata.getMessage();
        const int chFilter = rtSettingsAudio_.midiChannelFilter;
        if (!msg.isSysEx() && chFilter > 0 && msg.getChannel() > 0 && msg.getChannel() != chFilter)
            continue;

        if (msg.isProgramChange()) {
            if (rtSettingsAudio_.ignoreProgramChange)
                continue;
            // The firmware selects Percussion Kits P0-P9 on Program Change 99-108.
            const int pc = msg.getProgramChangeNumber();
            currentProgram_.store(std::min(pc, 98), std::memory_order_relaxed);
            activeBundledSlot_.store(-1, std::memory_order_relaxed);
            midiCc_.clearPerformance();
            board_->sendMidiProgramChange(0, uint8_t(pc));
            if (secondaryBoard_ && secondaryBoard_->hasRom()) {
                secondaryBoard_->sendMidiProgramChange(0, uint8_t(pc));
                noteRouter_.markBoard1Sync(programSyncSamples_);
            }
            continue;
        }

        if (msg.isControllerOfType(121)) {
            midiCc_.clearPerformance();
            const int ch = std::clamp(msg.getChannel() - 1, 0, 15);
            noteRouter_.setSustain(ch, false, tailArmSamples_);
            const uint8_t raw121[3] = { 0xB0, 121, 0 };
            sendControlMidiToBoards(raw121, 3, syncWindowSamples_);
            continue;
        }

        if (msg.isController()) {
            const int cc = msg.getControllerNumber();
            if (cc != 120 && cc != 123 && midiCc_.applyCc(cc, msg.getControllerValue())) {
                for (size_t i = 0; i < kNumKnobParams; ++i) {
                    const float eff = MidiCcMapping::valueForEntry(knobCcEntries_[i], knobRawPtrs_[i]);
                    board_->setKnobNorm(kKnobParams[i].adcCh, eff);
                    if (secondaryBoard_)
                        secondaryBoard_->setKnobNorm(kKnobParams[i].adcCh, eff);
                }
                if (secondaryBoard_)
                    noteRouter_.markBoard1Sync(syncWindowSamples_);
                lastSession_.markDirty();
                continue;
            }
        }

        if (msg.isNoteOn()) {
            const int lockedNote = suite::applyScaleLock(
                msg.getNoteNumber(),
                rtSettingsAudio_.scaleLockRoot,
                static_cast<suite::ScaleLockType>(rtSettingsAudio_.scaleLockType));
            const int vel = suite::shapeVelocity127(msg.getVelocity(), rtSettingsAudio_.velocityCurve);
            const uint8_t ch = uint8_t(std::clamp(msg.getChannel() - 1, 0, 15));
            const int targetIdx = noteRouter_.routeNoteOn(ch, lockedNote, dualEnabled, isMonoVoiceModeLocked(), tailArmSamples_);
            auto* target = board_.get();
            if (targetIdx == 1 && secondaryBoard_) target = secondaryBoard_.get();
            target->sendMidiNoteOn(ch, uint8_t(lockedNote), uint8_t(vel));
            if (lockedNote >= 0 && lockedNote < 64) { activeNotesLo_ |= (1ULL << lockedNote); activeNotesChLo_[ch] |= (1ULL << lockedNote); }
            else if (lockedNote >= 64 && lockedNote < 128) { activeNotesHi_ |= (1ULL << (lockedNote - 64)); activeNotesChHi_[ch] |= (1ULL << (lockedNote - 64)); }
            continue;
        }
        if (msg.isNoteOff()) {
            const int lockedNote = suite::applyScaleLock(
                msg.getNoteNumber(),
                rtSettingsAudio_.scaleLockRoot,
                static_cast<suite::ScaleLockType>(rtSettingsAudio_.scaleLockType));
            const uint8_t ch = uint8_t(std::clamp(msg.getChannel() - 1, 0, 15));
            const int targetIdx = noteRouter_.routeNoteOff(ch, lockedNote, tailArmSamples_);
            auto* target = board_.get();
            if (targetIdx == 1 && secondaryBoard_) target = secondaryBoard_.get();
            target->sendMidiNoteOff(ch, uint8_t(lockedNote), 0);
            if (lockedNote >= 0 && lockedNote < 64) { activeNotesLo_ &= ~(1ULL << lockedNote); activeNotesChLo_[ch] &= ~(1ULL << lockedNote); }
            else if (lockedNote >= 64 && lockedNote < 128) { activeNotesHi_ &= ~(1ULL << (lockedNote - 64)); activeNotesChHi_[ch] &= ~(1ULL << (lockedNote - 64)); }
            continue;
        }

        const uint8_t* raw = msg.getRawData();
        const int sz = msg.getRawDataSize();
        if (sz > 0) {
            const int ch = std::clamp(msg.getChannel() - 1, 0, 15);
            if (msg.isController() && msg.getControllerNumber() == 64)
                noteRouter_.setSustain(ch, msg.getControllerValue() >= 64, tailArmSamples_);
            const bool isSysEx = msg.isSysEx();
            const int syncSamples = isSysEx ? patchSysexSyncSamples_ : syncWindowSamples_;
            sendControlMidiToBoards(raw, size_t(sz), syncSamples);
            if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
                releaseTrackedNotes(ch);
                if (msg.isAllSoundOff()) {
                    analogUnison_.reset();
                    safetyLimiter_.reset();
                    postFx_.reset();
                }
            } else if (msg.isController() && msg.getControllerNumber() == 1) {
                modWheelUi_ = float(msg.getControllerValue()) / 127.0f;
            } else if (msg.isPitchWheel()) {
                pitchStickUi_ = float(msg.getPitchWheelValue() - 8192) / 8192.0f;
            }
        }
    }
    if (cursor < numSamples)
        renderSegment(numSamples);

    // Output gain staging + Analog Unison Ensemble + Optional Post-FX Rack + Safety Limiter
    const float targetOutGain = outputTrimCc_ != nullptr
        ? std::clamp(MidiCcMapping::valueForEntry(outputTrimCc_, outputTrimRaw_), 0.25f, 4.0f)
        : outputGainLinear_.load(std::memory_order_relaxed);
    outputGainSmoothed_.setTargetValue(targetOutGain);
    for (int i = 0; i < numSamples; ++i) {
        const float gain = outputGainSmoothed_.getNextValue();
        outL[i] *= gain;
        if (outR != outL) outR[i] *= gain;
    }

    suite::AnalogUnisonEnsemble::Params uniP;
    uniP.enabled = MidiCcMapping::valueForEntry(unisonOnCc_, unisonOnRaw_) >= 0.5f;
    uniP.model = unisonModelRaw_ != nullptr
        ? std::clamp(int(std::lround(MidiCcMapping::valueForEntry(unisonModelCc_, unisonModelRaw_))), 0, 2)
        : 1;
    uniP.voices = std::clamp(int(std::lround(MidiCcMapping::valueForEntry(unisonVoicesCc_, unisonVoicesRaw_))), 2, 12);
    uniP.detuneCents = std::clamp(MidiCcMapping::valueForEntry(unisonDetuneCc_, unisonDetuneRaw_), 0.0f, 50.0f);
    uniP.spread = std::clamp(MidiCcMapping::valueForEntry(unisonSpreadCc_, unisonSpreadRaw_) * 0.01f, 0.0f, 1.0f);
    uniP.body = (unisonBodyRaw_ == nullptr || MidiCcMapping::valueForEntry(unisonBodyCc_, unisonBodyRaw_) >= 0.5f) ? 1.0f : 0.0f;
    uniP.vintage = (unisonVintageRaw_ == nullptr || MidiCcMapping::valueForEntry(unisonVintageCc_, unisonVintageRaw_) >= 0.5f) ? 1.0f : 0.0f;
    analogUnison_.process(outL, outR, numSamples, uniP);

    postFx_.process(outL, outR, numSamples, rtSettingsAudio_.postFx, bpmForFx);
    safetyLimiter_.process(outL, outR, numSamples);

    auto& standaloneBridge = suite::StandaloneAudioBridge::instance();
    standaloneBridge.mixMetronomeIfEnabled(outL, outR, numSamples, currentSampleRate_);
    if (standaloneBridge.isRecordingWav()) {
        const float* chPtrs[2] = { outL, outR };
        standaloneBridge.tapAudioBlock(chPtrs, (buffer.getNumChannels() > 1) ? 2 : 1, numSamples);
    }

    float blkPeakL = 0.0f, blkPeakR = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        const float l = outL[i];
        const float r = outR[i];
        blkPeakL = std::max(blkPeakL, std::fabs(l));
        blkPeakR = std::max(blkPeakR, std::fabs(r));
        if ((i & 1) == 0) {
            scopeRingL_[size_t(scopeWritePos_)] = l;
            scopeRingR_[size_t(scopeWritePos_)] = r;
            scopeWritePos_ = (scopeWritePos_ + 1) & (kScopeSize - 1);
        }
    }

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear(ch, 0, numSamples);

    peakHoldL_ = std::max(blkPeakL, peakHoldL_ * 0.86f);
    peakHoldR_ = std::max(blkPeakR, peakHoldR_ * 0.86f);

    // Emit hardware MIDI Out (including multi-block SysEx & realtime!) via zero-allocation MidiOutFramer
    midiMessages.clear();
    uint8_t txByte = 0;
    while (board_->popMidiOutByte(txByte)) {
        midiOutFramer_.pushByteToMidiBuffer(txByte, 0, midiMessages);
    }

    const double elapsedMs = std::max(0.0, juce::Time::getMillisecondCounterHiRes() - blockStartMs);
    const double budgetMs = (double(numSamples) * 1000.0) / std::max(8000.0, currentSampleRate_);
    const float cpuNow = float(std::clamp((elapsedMs / std::max(0.05, budgetMs)) * 100.0, 0.0, 100.0));
    cpuLoadPct_.store(cpuLoadPct_.load(std::memory_order_relaxed) * 0.85f + cpuNow * 0.15f, std::memory_order_relaxed);
    scopePublishAccum_ += numSamples;
    if (scopePublishAccum_ >= 512 || hadIncomingMidi || uiShadowDirty_.load(std::memory_order_relaxed)) {
        publishUiSnapshot();
    }
}

void OpenAmNl1Processor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    // The host drops MIDI while bypassed, so a note-off sent then would be lost.
    if (!bypassReleased_ && !boardSwapBusy_.load(std::memory_order_acquire) && board_) {
        heldMidi_.clear();
        releaseTrackedNotes(-1);
        bypassReleased_ = true;
    }
    buffer.clear();
}

void OpenAmNl1Processor::publishUiSnapshot() noexcept {
    auto& s = snapTripleBuf_.writeSlot();
    s.romLoaded = board_ && board_->hasRom();
    s.expansion12Voice = true;
    if (board_)
        s.expansion12Voice = board_->isExpansion12Voice();
    int board0Voices = 0;
    if (s.romLoaded)
        board0Voices = board_->getDetectedVoices();
    const bool dualActive = s.romLoaded && s.expansion12Voice && secondaryBoard_ && secondaryBoard_->hasRom();
    s.detectedVoices = dualActive ? (board0Voices * kNumBoards) : board0Voices;
    s.boardDspInstructions.fill(0);

    if (s.romLoaded) {
        s.displayRaw[0] = board_->getDisplayDigitRaw(0);
        s.displayRaw[1] = board_->getDisplayDigitRaw(1);
        if (s.displayRaw[0] != cachedDisplayRaw_[0] || s.displayRaw[1] != cachedDisplayRaw_[1]) {
            cachedDisplayRaw_[0] = s.displayRaw[0];
            cachedDisplayRaw_[1] = s.displayRaw[1];
            std::memset(cachedDisplayText_, 0, sizeof(cachedDisplayText_));
            board_->formatDisplayText(cachedDisplayText_);
        }
        std::memcpy(s.displayText, cachedDisplayText_, sizeof(s.displayText));
        uint64_t rawCols = 0;
        for (int col = 0; col < 6; ++col)
            rawCols |= (uint64_t(board_->getLedColumn(col)) << (col * 8));
        if (rawCols != cachedRawLedCols_) {
            cachedRawLedCols_ = rawCols;
            uint64_t lm = 0;
            for (int i = 0; i < 49; ++i) {
                if (board_->getLogicalLed(i)) lm |= (1ULL << i);
            }
            cachedLedMask_ = lm;
        }
        s.ledMask = cachedLedMask_;
        s.boardDspInstructions[0] = board_->dsp(0).getTotalInstructions()
                                  + board_->dsp(1).getTotalInstructions()
                                  + board_->dsp(2).getTotalInstructions();
        if (secondaryBoard_ && secondaryBoard_->hasRom()) {
            s.boardDspInstructions[1] = secondaryBoard_->dsp(0).getTotalInstructions()
                                      + secondaryBoard_->dsp(1).getTotalInstructions()
                                      + secondaryBoard_->dsp(2).getTotalInstructions();
        }
        s.dspInstructions = s.boardDspInstructions[0] + s.boardDspInstructions[1];
    } else {
        s.displayRaw[0] = 0;
        s.displayRaw[1] = 0;
        std::memcpy(s.displayText, "  ", 3);
        s.ledMask = 0;
        s.dspInstructions = 0;
    }

    s.buttonMask = board_ ? board_->getButtonMask() : 0u;
    uiButtonMaskShadow_.store(s.buttonMask, std::memory_order_relaxed);
    s.activeNotesLo = activeNotesLo_;
    s.activeNotesHi = activeNotesHi_;
    s.peakL = peakHoldL_;
    s.peakR = peakHoldR_;
    s.pitchStick = pitchStickUi_;
    s.modWheel = modWheelUi_;
    s.limiterGrDb = safetyLimiter_.gainReductionDb();
    s.clipped = safetyLimiter_.clipped();
    s.cpuLoadPct = cpuLoadPct_.load(std::memory_order_relaxed);

    if (scopePublishAccum_ >= 512) {
        scopePublishAccum_ = 0;
        int trig = scopeWritePos_;
        for (int k = 1; k < kScopeSize / 2; ++k) {
            const int i0 = (scopeWritePos_ + k - 1) & (kScopeSize - 1);
            const int i1 = (scopeWritePos_ + k) & (kScopeSize - 1);
            if (scopeRingL_[size_t(i0)] <= 0.0f && scopeRingL_[size_t(i1)] > 0.0f) {
                trig = i1;
                break;
            }
        }
        for (int k = 0; k < kScopeSize; ++k) {
            const int pos = (trig + k) & (kScopeSize - 1);
            cachedScopeL_[size_t(k)] = scopeRingL_[size_t(pos)];
            cachedScopeR_[size_t(k)] = scopeRingR_[size_t(pos)];
        }
    }
    s.scopeL = cachedScopeL_;
    s.scopeR = cachedScopeR_;

    snapTripleBuf_.publish();
}

OpenAmNl1Processor::UiSnapshot OpenAmNl1Processor::getUiSnapshot() const {
    const auto pod = snapTripleBuf_.copyLatest();
    UiSnapshot out;
    out.romLoaded = pod.romLoaded;
    out.expansion12Voice = pod.expansion12Voice;
    out.detectedVoices = pod.detectedVoices;
    out.displayRaw[0] = pod.displayRaw[0];
    out.displayRaw[1] = pod.displayRaw[1];
    out.displayText = std::string(pod.displayText);
    out.ledMask = pod.ledMask;
    out.buttonMask = uiShadowDirty_.load(std::memory_order_acquire)
                         ? uiButtonMaskShadow_.load(std::memory_order_relaxed)
                         : pod.buttonMask;
    out.activeNotesLo = uiShadowDirty_.load(std::memory_order_acquire)
                            ? uiActiveNotesLoShadow_.load(std::memory_order_relaxed)
                            : pod.activeNotesLo;
    out.activeNotesHi = uiShadowDirty_.load(std::memory_order_acquire)
                            ? uiActiveNotesHiShadow_.load(std::memory_order_relaxed)
                            : pod.activeNotesHi;
    out.peakL = pod.peakL;
    out.peakR = pod.peakR;
    out.pitchStick = uiShadowDirty_.load(std::memory_order_acquire)
                         ? uiPitchStickShadow_.load(std::memory_order_relaxed)
                         : pod.pitchStick;
    out.modWheel = uiShadowDirty_.load(std::memory_order_acquire)
                       ? uiModWheelShadow_.load(std::memory_order_relaxed)
                       : pod.modWheel;
    out.scopeL = pod.scopeL;
    out.scopeR = pod.scopeR;
    out.dspInstructions = pod.dspInstructions;
    out.limiterGrDb = pod.limiterGrDb;
    out.clipped = pod.clipped;
    out.cpuLoadPct = pod.cpuLoadPct;
    {
        std::lock_guard<std::mutex> ml(metaMutex_);
        out.romLabel = romLabel_;
        out.romSha256 = romSha256_;
        out.romCrc32 = romCrc32Hex_;
    }
    return out;
}

void OpenAmNl1Processor::uiPressButton(int bitIndex, bool pressed) {
    if (bitIndex < 0 || bitIndex >= 32) return;
    if (pressed)
        uiButtonMaskShadow_.fetch_or(1u << bitIndex, std::memory_order_relaxed);
    else
        uiButtonMaskShadow_.fetch_and(~(1u << bitIndex), std::memory_order_relaxed);
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::PressButton, bitIndex, pressed ? 1 : 0, 0.0f });
}

int OpenAmNl1Processor::nextTapExpirySampleLocked(int maxSamples) const noexcept {
    int step = maxSamples;
    for (int i = 0; i < activeTapCount_; ++i)
        step = std::min(step, std::max(1, activeTaps_[size_t(i)].samplesLeft));
    return step;
}

bool OpenAmNl1Processor::advanceTapsLocked(int samples) noexcept {
    if (samples <= 0 || activeTapCount_ <= 0) return false;
    bool expired = false;
    for (int i = 0; i < activeTapCount_; ) {
        activeTaps_[size_t(i)].samplesLeft -= samples;
        if (activeTaps_[size_t(i)].samplesLeft <= 0) {
            const int bit = activeTaps_[size_t(i)].bit;
            if (board_) board_->setButton(bit, false);
            if (secondaryBoard_) {
                secondaryBoard_->setButton(bit, false);
                noteRouter_.markBoard1Sync(syncWindowSamples_);
            }
            uiButtonMaskShadow_.fetch_and(~(1u << bit), std::memory_order_relaxed);
            activeTaps_[size_t(i)] = activeTaps_[size_t(--activeTapCount_)];
            expired = true;
            continue;
        }
        ++i;
    }
    return expired;
}

void OpenAmNl1Processor::uiTapButton(int bitIndex, int holdMs) {
    if (bitIndex < 0 || bitIndex >= 32) return;
    uiButtonMaskShadow_.fetch_or(1u << bitIndex, std::memory_order_relaxed);
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::TapButton, bitIndex, std::clamp(holdMs, 10, 500), 0.0f });
}

void OpenAmNl1Processor::uiSetKnobAdc(int adcChannel, float norm01, bool wrapGesture) {
    auto id = paramIdForAdc(adcChannel);
    if (id.isNotEmpty()) {
        if (auto* p = apvts_.getParameter(id)) {
            if (wrapGesture) p->beginChangeGesture();
            p->setValueNotifyingHost(std::clamp(norm01, 0.0f, 1.0f));
            if (wrapGesture) p->endChangeGesture();
            return;
        }
    }
    uiCmdQueue_.push({ HwCmdKind::SetKnobAdc, adcChannel, 0, std::clamp(norm01, 0.0f, 1.0f) });
}

void OpenAmNl1Processor::uiSetPitchStick(float normMinus1ToPlus1) {
    const float c = std::clamp(normMinus1ToPlus1, -1.0f, 1.0f);
    uiPitchStickShadow_.store(c, std::memory_order_relaxed);
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::SetPitchStick, 0, 0, c });
}

void OpenAmNl1Processor::uiSetModWheel(float norm01) {
    const float c = std::clamp(norm01, 0.0f, 1.0f);
    uiModWheelShadow_.store(c, std::memory_order_relaxed);
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::SetModWheel, 0, 0, c });
}

void OpenAmNl1Processor::uiSetKeybedKey(int key0to48, bool down, uint8_t velocity) {
    if (key0to48 < 0 || key0to48 >= 49) return;
    const int midiNote = 36 + key0to48;
    if (down) {
        if (midiNote < 64) uiActiveNotesLoShadow_.fetch_or(1ULL << midiNote, std::memory_order_relaxed);
        else if (midiNote < 128) uiActiveNotesHiShadow_.fetch_or(1ULL << (midiNote - 64), std::memory_order_relaxed);
    } else {
        if (midiNote < 64) uiActiveNotesLoShadow_.fetch_and(~(1ULL << midiNote), std::memory_order_relaxed);
        else if (midiNote < 128) uiActiveNotesHiShadow_.fetch_and(~(1ULL << (midiNote - 64)), std::memory_order_relaxed);
    }
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::SetKeybedKey, key0to48, down ? std::max<int>(1, velocity) : 0, 0.0f });
}

void OpenAmNl1Processor::uiSendMidiNote(int midiNote, bool down, uint8_t velocity) {
    const int n = std::clamp(midiNote, 0, 127);
    if (down) {
        if (n < 64) uiActiveNotesLoShadow_.fetch_or(1ULL << n, std::memory_order_relaxed);
        else uiActiveNotesHiShadow_.fetch_or(1ULL << (n - 64), std::memory_order_relaxed);
    } else {
        if (n < 64) uiActiveNotesLoShadow_.fetch_and(~(1ULL << n), std::memory_order_relaxed);
        else uiActiveNotesHiShadow_.fetch_and(~(1ULL << (n - 64)), std::memory_order_relaxed);
    }
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::SendMidiNote, n, down ? std::max<int>(1, velocity) : 0, 0.0f });
}

void OpenAmNl1Processor::uiSetExpansion12Voice(bool enable12v) {
    const int prevProg = std::clamp(currentProgram_.load(std::memory_order_relaxed), 0, 98);
    const int prevBundled = activeBundledSlot_.load(std::memory_order_relaxed);
    bool changedWithRom = false;
    boardSwapBusy_.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_ && board_->isExpansion12Voice() != enable12v) {
            board_->setExpansion12Voice(enable12v);
            if (board_->hasRom()) {
                changedWithRom = true;
                uiCmdQueue_.clear();
                activeBundledSlot_.store(-1, std::memory_order_relaxed);
                activeTapCount_ = 0;
                uiButtonMaskShadow_.store(0u, std::memory_order_release);
                board_->setButtonMask(0);
                board_->fastBoot();
                board_->advanceMs(15.0);
                board_->sendMidiProgramChange(0, uint8_t(prevProg));
                board_->advanceMs(35.0);
                pushAllParametersToBoardLocked();
            }
            clonePrimaryToSecondaryLocked();
            publishUiSnapshot();
        }
    }
    boardSwapBusy_.store(false, std::memory_order_release);
    if (changedWithRom && prevBundled >= 0)
        loadBundledPatch(prevBundled, false);
    lastSession_.markDirty();
}

void OpenAmNl1Processor::uiHardReset(bool authenticColdBoot) {
    boardSwapBusy_.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_) {
            uiCmdQueue_.clear();
            activeBundledSlot_.store(-1, std::memory_order_relaxed);
            activeTapCount_ = 0;
            uiButtonMaskShadow_.store(0u, std::memory_order_release);
            board_->setButtonMask(0);
            if (board_->hasRom()) {
                board_->reset();
                if (!authenticColdBoot) {
                    board_->fastBoot();
                    currentProgram_.store(kDefaultFactoryProgram, std::memory_order_relaxed);
                    board_->advanceMs(15.0);
                    board_->sendMidiProgramChange(0, uint8_t(kDefaultFactoryProgram));
                    board_->advanceMs(35.0);
                } else {
                    currentProgram_.store(0, std::memory_order_relaxed);
                }
                pushAllParametersToBoardLocked();
            }
            int coldBootSync = 0;
            if (authenticColdBoot)
                coldBootSync = int(std::lround(currentSampleRate_ * 6.5));
            clonePrimaryToSecondaryLocked(coldBootSync);
            publishUiSnapshot();
        }
    }
    boardSwapBusy_.store(false, std::memory_order_release);
}

void OpenAmNl1Processor::uiSelectProgram(int program0to98) {
    const int p = std::clamp(program0to98, 0, 98);
    currentProgram_.store(p, std::memory_order_relaxed);
    activeBundledSlot_.store(-1, std::memory_order_relaxed);
    midiCc_.clearPerformance();
    uiCmdQueue_.push({ HwCmdKind::SelectProgram, p, 0, 0.0f });
    captureSavedKnobSnapshot();
    updateHostDisplay(ChangeDetails().withProgramChanged(true).withNonParameterStateChanged(true));
    lastSession_.markDirty();
}

void OpenAmNl1Processor::stepPatch(int delta) {
    const int bundled = activeBundledSlot_.load(std::memory_order_relaxed);
    if (bundled >= 0) {
        loadBundledPatch(((bundled + delta) % kBundledBankACount + kBundledBankACount) % kBundledBankACount);
        return;
    }
    const int cur = currentProgram_.load(std::memory_order_relaxed);
    uiSelectProgram(((cur + delta) % 99 + 99) % 99);
}

void OpenAmNl1Processor::sendPanic() {
    uiActiveNotesLoShadow_.store(0, std::memory_order_relaxed);
    uiActiveNotesHiShadow_.store(0, std::memory_order_relaxed);
    uiShadowDirty_.store(true, std::memory_order_release);
    uiCmdQueue_.push({ HwCmdKind::Panic, 0, 0, 0.0f });
}

void OpenAmNl1Processor::setCurrentProgram(int index) {
    uiSelectProgram(index);
}

const juce::String OpenAmNl1Processor::getProgramName(int index) {
    const int p = std::clamp(index, 0, 98) + 1;
    if (p <= 40) return "User " + juce::String(p).paddedLeft('0', 2);
    return "ROM " + juce::String(p).paddedLeft('0', 2);
}

// Phase 0 FIXED: Clean parent ValueTree separating non-parameter hardware metadata from APVTS,
// persisting live unsaved edit-buffer ADC values, and preserving backward-compatible loading of legacy blobs.
void OpenAmNl1Processor::getStateInformation(juce::MemoryBlock& destData) {
    juce::ValueTree root("OpenAMNL1State");
    root.setProperty("version", 2, nullptr);

    auto apvtsState = apvts_.copyState();
    midiCc_.writeState(apvtsState);
    root.appendChild(apvtsState, nullptr);

    juce::ValueTree hwNode("HardwareState");
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_) {
            const auto& ee = board_->eeprom().data();
            hwNode.setProperty("eeprom24c16", juce::Base64::toBase64(ee.data(), ee.size()), nullptr);
            hwNode.setProperty("expansion12v_hw", board_->isExpansion12Voice(), nullptr);
            hwNode.setProperty("program", currentProgram_.load(std::memory_order_relaxed), nullptr);
            const int bundled = activeBundledSlot_.load(std::memory_order_relaxed);
            if (bundled >= 0 && bundled < kBundledBankACount)
                hwNode.setProperty("bundledSlot", bundled, nullptr);
            // Persist exact live unsaved hardware ADC edit-buffer values (all 29 channels)
            std::array<uint8_t, nl1::NordLead1Board::ADC_COUNT> adcSnap{};
            for (int ch = 0; ch < nl1::NordLead1Board::ADC_COUNT; ++ch)
                adcSnap[size_t(ch)] = board_->getAdcChannel(ch);
            hwNode.setProperty("liveAdcB64", juce::Base64::toBase64(adcSnap.data(), adcSnap.size()), nullptr);
        }
    }
    {
        std::lock_guard<std::mutex> ml(metaMutex_);
        hwNode.setProperty("romPath", romPath_, nullptr);
    }
    root.appendChild(hwNode, nullptr);

    if (auto xml = root.createXml()) {
        {
            std::lock_guard<std::mutex> sl(settingsMutex_);
            if (auto extXml = extSettings_.toXml())
                xml->addChildElement(extXml.release());
        }
        if (auto abXml = abSlots_.toXml())
            xml->addChildElement(abXml.release());
        copyXmlToBinary(*xml, destData);
    }
}

void OpenAmNl1Processor::setStateInformation(const void* data, int sizeInBytes) {
    if (lastSession_.shouldIgnoreIncomingState())
        return;

    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml) return;

    {
        auto suppressDirty = lastSession_.suppressMarkingDirty();

        const auto prevExt = getExtendedSettings();
        const bool prevLock = prevExt.rt.lockMasterSection;
        auto* masterLevelParam = apvts_.getParameter("master_level");
        const float prevMasterLevelNorm = masterLevelParam != nullptr ? masterLevelParam->getValue() : 0.92f;
        auto* outputTrimParam = apvts_.getParameter("output_trim");
        const float prevOutputTrimNorm = outputTrimParam != nullptr ? outputTrimParam->getValue() : 0.25f;

        if (auto* extXml = xml->getChildByName("OpenAMExtendedSettings")) {
            auto ext = prevExt;
            ext.fromXml(extXml);
            if (prevLock) {
                ext.rt.lockMasterSection = true;
                ext.rt.masterVolumeDb = prevExt.rt.masterVolumeDb;
                ext.rt.limiterMode = prevExt.rt.limiterMode;
                ext.rt.limiterCeilingDb = prevExt.rt.limiterCeilingDb;
            }
            applyExtendedSettings(ext, false);
            xml->removeChildElement(extXml, true);
        }
        if (auto* abXml = xml->getChildByName("OpenAMAbCompare")) {
            abSlots_.fromXml(abXml);
            xml->removeChildElement(abXml, true);
        }

        juce::ValueTree apvtsTree;
        juce::String savedRom;
        bool exp12 = true;
        juce::String eeB64;
        juce::String liveAdcB64;
        int prog = 0;
        int bundledSlot = -1;

        if (xml->hasTagName("OpenAMNL1State")) {
            auto root = juce::ValueTree::fromXml(*xml);
            if (!root.isValid()) return;
            apvtsTree = root.getChildWithName(apvts_.state.getType());
            if (auto hwNode = root.getChildWithName("HardwareState"); hwNode.isValid()) {
                savedRom = hwNode.getProperty("romPath", "").toString();
                exp12 = bool(hwNode.getProperty("expansion12v_hw", true));
                eeB64 = hwNode.getProperty("eeprom24c16", "").toString();
                liveAdcB64 = hwNode.getProperty("liveAdcB64", "").toString();
                prog = std::clamp(int(hwNode.getProperty("program", 0)), 0, 98);
                const int rawBundled = int(hwNode.getProperty("bundledSlot", -1));
                if (rawBundled >= 0 && rawBundled < kBundledBankACount)
                    bundledSlot = rawBundled;
            }
        } else if (xml->hasTagName(apvts_.state.getType())) {
            // Legacy v1 state blob backward compatibility
            apvtsTree = juce::ValueTree::fromXml(*xml);
            savedRom = apvtsTree.getProperty("romPath", "").toString();
            exp12 = bool(apvtsTree.getProperty("expansion12v_hw", true));
            eeB64 = apvtsTree.getProperty("eeprom24c16", "").toString();
            prog = std::clamp(int(apvtsTree.getProperty("program", 0)), 0, 98);
            apvtsTree.removeProperty("romPath", nullptr);
            apvtsTree.removeProperty("expansion12v_hw", nullptr);
            apvtsTree.removeProperty("eeprom24c16", nullptr);
            apvtsTree.removeProperty("program", nullptr);
        } else {
            return;
        }
        stateRestored_ = true;

        if (apvtsTree.isValid()) {
            midiCc_.restoreState(apvtsTree);
            if (auto ccNode = apvtsTree.getChildWithName("MidiCcMappings"); ccNode.isValid())
                apvtsTree.removeChild(ccNode, nullptr);
            if (auto lockNode = apvtsTree.getChildWithName("LockedParams"); lockNode.isValid())
                apvtsTree.removeChild(lockNode, nullptr);
            apvts_.replaceState(apvtsTree);
            // replaceState keeps a raw bool value that snaps to the saved value. Snap it here.
            for (auto* param : getParameters())
                if (auto* boolParam = dynamic_cast<juce::AudioParameterBool*>(param))
                    param->setValue(boolParam->get() ? 1.0f : 0.0f);
            if (prevLock) {
                if (masterLevelParam != nullptr)
                    masterLevelParam->setValueNotifyingHost(prevMasterLevelNorm);
                if (outputTrimParam != nullptr)
                    outputTrimParam->setValueNotifyingHost(prevOutputTrimNorm);
            }
        }

        // Load ROM bytes on cold project load without booting twice before restoring EEPROM & program.
        if (savedRom.isNotEmpty() && (!board_ || !board_->hasRom())) {
            loadRomFile(juce::File(savedRom), false, false);
        }

        bool hasRom = false;
        boardSwapBusy_.store(true, std::memory_order_release);
        {
            const juce::ScopedLock sl(boardLock_);
            if (board_) {
                uiCmdQueue_.clear();
                activeBundledSlot_.store(-1, std::memory_order_relaxed);
                activeTapCount_ = 0;
                uiButtonMaskShadow_.store(0u, std::memory_order_release);
                uiShadowDirty_.store(false, std::memory_order_release);
                board_->setButtonMask(0);

                if (eeB64.isNotEmpty()) {
                    juce::MemoryOutputStream mos;
                    if (juce::Base64::convertFromBase64(mos, eeB64) && mos.getDataSize() == nl1::I2cEeprom24C16::kSize) {
                        board_->eeprom().loadData(static_cast<const uint8_t*>(mos.getData()), mos.getDataSize());
                    }
                }
                board_->setExpansion12Voice(exp12);
                currentProgram_.store(prog, std::memory_order_relaxed);
                hasRom = board_->hasRom();

                if (hasRom) {
                    // Phase 0 FIXED ORDER: reset() -> fastBoot() -> seed blank User EEPROM -> Program Change -> settle -> restore live knob/edit overrides!
                    board_->reset();
                    board_->fastBoot();
                    seedBlankUserEepromLocked(*board_, getExtendedSettings().rt.turboMidi);
                    board_->sendMidiProgramChange(0, uint8_t(prog));
                    board_->advanceMs(35.0);
                    pushAllParametersToBoardLocked();
                    if (liveAdcB64.isNotEmpty()) {
                        juce::MemoryOutputStream amos;
                        if (juce::Base64::convertFromBase64(amos, liveAdcB64)
                            && amos.getDataSize() == nl1::NordLead1Board::ADC_COUNT) {
                            const auto* adc = static_cast<const uint8_t*>(amos.getData());
                            for (const auto& spec : kKnobParams) {
                                if (prevLock && spec.adcCh == nl1::NordLead1Board::ADC_MASTER_LEVEL)
                                    continue;
                                board_->setAdcChannel(spec.adcCh, adc[spec.adcCh]);
                            }
                        }
                    }
                    board_->advanceMs(15.0);
                }
                clonePrimaryToSecondaryLocked();
                publishUiSnapshot();
            }
        }
        boardSwapBusy_.store(false, std::memory_order_release);

        // Apply bundled SysEx after APVTS/liveAdcB64 settle so pot ADC deltas cannot overwrite Slot A.
        if (hasRom && bundledSlot >= 0)
            loadBundledPatch(bundledSlot, false);

        captureSavedKnobSnapshot();
    }
    lastSession_.onExternalStateRestored();
}

void OpenAmNl1Processor::syncPatchBankManager() {
    std::vector<suite::BankRecord> banks;
    banks.push_back(buildBundledBankA());

    suite::BankRecord userBank;
    userBank.id = "nl1_user_eeprom";
    userBank.name = "User EEPROM (01-40)";
    userBank.kind = suite::BankKind::HardwareRom;
    userBank.readOnly = false;
    userBank.originalIndex = 1;
    for (int i = 0; i < 40; ++i) {
        suite::PatchRecord pr;
        pr.uri = "nl1_hw::" + juce::String(i);
        pr.bankId = userBank.id;
        pr.bankIndex = 1;
        pr.slotIndex = i;
        pr.name = getProgramName(i);
        pr.nativeCategory = "User";
        pr.stdCategory = "Init/Other";
        pr.contentHash = uint64_t(i + 1);
        pr.readOnly = false;
        userBank.patches.push_back(std::move(pr));
    }
    banks.push_back(std::move(userBank));

    suite::BankRecord romBank;
    romBank.id = "nl1_factory_rom";
    romBank.name = "Factory ROM (41-99)";
    romBank.kind = suite::BankKind::HardwareRom;
    romBank.readOnly = true;
    romBank.originalIndex = 2;
    for (int i = 40; i < 99; ++i) {
        suite::PatchRecord pr;
        pr.uri = "nl1_hw::" + juce::String(i);
        pr.bankId = romBank.id;
        pr.bankIndex = 2;
        pr.slotIndex = i;
        pr.name = getProgramName(i);
        pr.nativeCategory = "ROM";
        pr.stdCategory = "Init/Other";
        pr.contentHash = uint64_t(i + 1);
        pr.readOnly = true;
        romBank.patches.push_back(std::move(pr));
    }
    banks.push_back(std::move(romBank));

    const auto zipCache = patchManager_.zipCacheDirectory();
    const auto userBanksRoot = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                                   .getChildFile("OpenAM-NL1")
                                   .getChildFile("UserBanks");
    int nextIdx = 3;
    auto scanFolder = [&](const juce::String& bankId, const juce::String& bankName,
                          const juce::File& folder, bool recursive) {
        suite::BankRecord b;
        b.id = bankId;
        b.name = bankName;
        b.kind = suite::BankKind::User;
        b.readOnly = true;
        b.originalIndex = nextIdx;
        b.folderPath = folder;
        const auto files = suite::PatchBankManager::collectPatchFiles(folder, ".syx;.mid", zipCache, recursive);
        int slot = 0;
        for (const auto& f : files) {
            suite::PatchRecord pr;
            pr.uri = bankId + "::" + juce::String(slot) + "::" + f.getFileNameWithoutExtension();
            pr.bankId = bankId;
            pr.bankIndex = nextIdx;
            pr.slotIndex = slot++;
            pr.name = f.getFileNameWithoutExtension();
            pr.stdCategory = suite::mapNativeCategoryToStandard({}, pr.name);
            pr.readOnly = true;
            pr.sourceFile = f;
            juce::MemoryBlock bytes;
            if (f.loadFileAsData(bytes) && bytes.getSize() > 0)
                pr.contentHash = suite::fnv1a64(bytes.getData(), bytes.getSize());
            b.patches.push_back(std::move(pr));
        }
        ++nextIdx;
        banks.push_back(std::move(b));
    };

    scanFolder("user_banks", "User Banks", userBanksRoot, false);
    if (userBanksRoot.isDirectory()) {
        for (const auto& sub : userBanksRoot.findChildFiles(juce::File::findDirectories, false))
            scanFolder("user_" + sub.getFileName(), sub.getFileName(), sub, true);
    }
    for (const auto& src : patchManager_.externalSources()) {
        if (!src.enabled) continue;
        const juce::File target(src.path);
        if (!target.exists()) continue;
        scanFolder("ext_" + src.id, target.getFileNameWithoutExtension(), target, true);
    }
    patchManager_.setBanks(std::move(banks));
}

bool OpenAmNl1Processor::loadBundledPatch(int slot, bool markDirty) {
    if (slot < 0 || slot >= kBundledBankACount) return false;
    const auto* raw = reinterpret_cast<const uint8_t*>(nl1presets::Alan_M_NL1_Bank_A_syx);
    const size_t totalBytes = size_t(std::max(0, nl1presets::Alan_M_NL1_Bank_A_syxSize));
    if (raw == nullptr || size_t(slot + 1) * kNl1ProgFrameBytes > totalBytes) return false;

    // Rewrite Bank 1 RAM dump (type=0x01) to Slot A edit-buffer dump (type=0x00, spec=0x00)
    // so clicking a bundled patch never overwrites a user EEPROM slot (NL1 SysEx has no checksum).
    std::array<uint8_t, kNl1ProgFrameBytes> frame{};
    std::memcpy(frame.data(), raw + size_t(slot) * kNl1ProgFrameBytes, kNl1ProgFrameBytes);
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_)
            frame[2] = uint8_t(board_->eeprom().data()[2006] & 0x0Fu);
    }
    frame[4] = 0x00u;
    frame[5] = 0x00u;
    if (!sendSysexBytes(frame.data(), frame.size(), markDirty)) return false;

    activeBundledSlot_.store(slot, std::memory_order_relaxed);
    midiCc_.clearPerformance();
    captureSavedKnobSnapshot();
    if (!markDirty) return true;
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

bool OpenAmNl1Processor::loadPatch(const suite::PatchRecord& rec) {
    if (rec.bankId == kBundledBankAId)
        return loadBundledPatch(rec.slotIndex);
    if (rec.sourceFile.existsAsFile()) {
        const bool ok = loadSysexFile(rec.sourceFile);
        if (ok)
            patchManager_.recordRecent(rec.uri);
        return ok;
    }
    uiSelectProgram(rec.slotIndex);
    return true;
}

juce::String OpenAmNl1Processor::currentPatchName() {
    const int bundled = activeBundledSlot_.load(std::memory_order_relaxed);
    if (bundled >= 0 && bundled < kBundledBankACount)
        return bundledBankAName(bundled);
    return getProgramName(currentProgram_.load(std::memory_order_relaxed));
}

juce::String OpenAmNl1Processor::currentPatchUri() const {
    const int bundled = activeBundledSlot_.load(std::memory_order_relaxed);
    if (bundled >= 0)
        return juce::String(kBundledBankAId) + "::" + juce::String(bundled);
    return "nl1_hw::" + juce::String(currentProgram_.load(std::memory_order_relaxed));
}

void OpenAmNl1Processor::captureSavedKnobSnapshot() {
    savedEditBlob_ = captureKnobStateBlob();
    for (size_t i = 0; i < kNumKnobParams; ++i) {
        savedKnobVals_[i] = knobRawPtrs_[i] != nullptr
            ? knobRawPtrs_[i]->load(std::memory_order_relaxed)
            : kKnobParams[i].defaultVal;
    }
    savedOutputTrim_ = outputTrimRaw_ != nullptr ? outputTrimRaw_->load(std::memory_order_relaxed) : 1.85f;
    savedExpansion12v_ = expansion12vRaw_ != nullptr ? expansion12vRaw_->load(std::memory_order_relaxed) : 1.0f;
    savedKnobSnapshotValid_ = true;
}

bool OpenAmNl1Processor::isPatchDirty() noexcept {
    if (!savedKnobSnapshotValid_) return false;
    for (size_t i = 0; i < kNumKnobParams; ++i) {
        if (knobRawPtrs_[i] == nullptr) continue;
        if (std::fabs(knobRawPtrs_[i]->load(std::memory_order_relaxed) - savedKnobVals_[i]) > 1e-5f)
            return true;
    }
    if (outputTrimRaw_ != nullptr
        && std::fabs(outputTrimRaw_->load(std::memory_order_relaxed) - savedOutputTrim_) > 1e-5f)
        return true;
    if (expansion12vRaw_ != nullptr
        && std::fabs(expansion12vRaw_->load(std::memory_order_relaxed) - savedExpansion12v_) > 1e-5f)
        return true;
    return false;
}

void OpenAmNl1Processor::revertCurrentPatch() {
    if (savedEditBlob_.getSize() > 0)
        applyKnobStateBlob(savedEditBlob_);
    const int bundled = activeBundledSlot_.load(std::memory_order_relaxed);
    if (bundled >= 0) {
        loadBundledPatch(bundled);
        return;
    }
    uiSelectProgram(currentProgram_.load(std::memory_order_relaxed));
}

void OpenAmNl1Processor::mutateCurrentPatch(float amount01, uint32_t seed) {
    recordUndoSnapshot();
    suite::PatchBankManager::mutateApvtsParameters(
        apvts_, amount01,
        [this](const juce::String& pid) { return midiCc_.isLocked(pid); },
        [](const juce::String& pid) {
            return pid == "master_level" || pid == "output_trim" || pid == "expansion_12v"
                || pid.startsWith("openam_unison_");
        },
        seed);
    recordUndoSnapshot("mutate");
    lastSession_.markDirty();
}

void OpenAmNl1Processor::copyPatchToClipboard() {
    clipboardBlob_ = captureKnobStateBlob();
}

bool OpenAmNl1Processor::pastePatchFromClipboard() {
    if (clipboardBlob_.getSize() == 0) return false;
    recordUndoSnapshot();
    applyKnobStateBlob(clipboardBlob_, true);
    recordUndoSnapshot("paste");
    lastSession_.markDirty();
    return true;
}

juce::MemoryBlock OpenAmNl1Processor::captureKnobStateBlob() {
    auto state = apvts_.copyState();
    juce::MemoryBlock mb;
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, mb);
    return mb;
}

void OpenAmNl1Processor::applyKnobStateBlob(const juce::MemoryBlock& blob, bool preserveLocked) {
    auto xml = getXmlFromBinary(blob.getData(), int(blob.getSize()));
    if (!xml || !xml->hasTagName(apvts_.state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    if (!tree.isValid()) return;
    std::vector<std::pair<juce::RangedAudioParameter*, float>> preserved;
    if (preserveLocked) {
        const bool lockMaster = getExtendedSettings().rt.lockMasterSection;
        for (auto* p : getParameters()) {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p)) {
                const auto id = ranged->getParameterID();
                if (midiCc_.isLocked(id) || (lockMaster && (id == "master_level" || id == "output_trim")))
                    preserved.emplace_back(ranged, ranged->getValue());
            }
        }
    }
    apvts_.replaceState(tree);
    for (const auto& [ranged, val] : preserved)
        ranged->setValueNotifyingHost(val);
    for (const auto& spec : kKnobParams) {
        if (auto* p = apvts_.getRawParameterValue(spec.id))
            uiCmdQueue_.push({ HwCmdKind::SetKnobAdc, spec.adcCh, 0, p->load() });
    }
}

void OpenAmNl1Processor::recordUndoSnapshot(const juce::String& groupTag) {
    if (suppressUndo_) return;
    undoManager_.pushSnapshot(captureKnobStateBlob(), groupTag);
}

bool OpenAmNl1Processor::performUndo() {
    juce::MemoryBlock state;
    if (!undoManager_.undo(state)) return false;
    suppressUndo_ = true;
    applyKnobStateBlob(state);
    suppressUndo_ = false;
    lastSession_.markDirty();
    return true;
}

bool OpenAmNl1Processor::performRedo() {
    juce::MemoryBlock state;
    if (!undoManager_.redo(state)) return false;
    suppressUndo_ = true;
    applyKnobStateBlob(state);
    suppressUndo_ = false;
    lastSession_.markDirty();
    return true;
}

void OpenAmNl1Processor::selectAbSlot(int slot) {
    abSlots_.selectSlot(
        slot,
        [this]() { return captureKnobStateBlob(); },
        [this](const juce::MemoryBlock& b) {
            suppressUndo_ = true;
            applyKnobStateBlob(b);
            suppressUndo_ = false;
        });
    lastSession_.markDirty();
}

void OpenAmNl1Processor::copyActiveAbSlot() {
    abSlots_.copyActiveToOther([this]() { return captureKnobStateBlob(); });
    lastSession_.markDirty();
}

suite::ExtendedSettings OpenAmNl1Processor::getExtendedSettings() const {
    std::lock_guard<std::mutex> lock(settingsMutex_);
    return extSettings_;
}

void OpenAmNl1Processor::applyExtendedSettings(const suite::ExtendedSettings& settings, bool markDirty) {
    {
        std::lock_guard<std::mutex> lock(settingsMutex_);
        extSettings_ = settings;
    }
    refreshAudioThreadSettings();
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr
        && juce::MessageManager::getInstance()->isThisTheMessageThread()) {
        const int wanted = desiredLatencySamples_.load(std::memory_order_acquire);
        if (wanted != getLatencySamples())
            setLatencySamples(wanted);
    }
    if (markDirty) {
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
        lastSession_.markDirty();
    }
}

void OpenAmNl1Processor::refreshAudioThreadSettings() {
    suite::ExtendedSettings copy;
    {
        std::lock_guard<std::mutex> lock(settingsMutex_);
        copy = extSettings_;
    }
    const auto mode = suite::SafetyLimiter::effectiveMode(copy.rt.limiterMode, copy.rt.zeroLatencyMode);
    safetyLimiter_.setMode(mode);
    safetyLimiter_.setCeilingDb(copy.rt.limiterCeilingDb);
    safetyLimiter_.setMasterVolumeDb(copy.rt.masterVolumeDb);
    desiredLatencySamples_.store(suite::SafetyLimiter::latencyForMode(mode), std::memory_order_release);
    rtSettingsBuf_.publish(copy.rt);
}

bool OpenAmNl1Processor::saveDefaultPreferences() const {
    return getExtendedSettings().saveDefaults("OpenAM-NL1");
}

juce::File OpenAmNl1Processor::renderPreviewWav() {
    constexpr double sr = 44100.0;
    constexpr int totalSamples = int(sr * 1.5);
    juce::AudioBuffer<float> buf(2, totalSamples);
    buf.clear();
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_ && board_->hasRom()) {
            nl1::NordLead1Board clone(*board_);
            clone.setHostSampleRate(sr);
            clone.sendMidiNoteOn(0, 60, 108);
            const int hold = int(sr * 0.9);
            clone.renderAudio(buf.getWritePointer(0), buf.getWritePointer(1), hold);
            clone.sendMidiNoteOff(0, 60, 0);
            clone.renderAudio(buf.getWritePointer(0) + hold, buf.getWritePointer(1) + hold, totalSamples - hold);
        }
    }
    return suite::WavDragButton::writeTempWav("OpenAM-NL1_" + currentPatchName(), buf, sr);
}

juce::AudioProcessorEditor* OpenAmNl1Processor::createEditor() {
    return new OpenAmNl1Editor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new OpenAmNl1Processor();
}
