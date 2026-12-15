#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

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
    // MC68331 reset vector SSP = 0x00140000 and bootloader PC in 0x000000..0x000FFF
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
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& spec : kKnobParams) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ spec.id, 1 }, spec.name,
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), spec.defaultVal));
    }
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "output_trim", 1 }, "Output Trim",
        juce::NormalisableRange<float>(0.5f, 3.0f, 0.01f), 1.85f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "expansion_12v", 1 }, "12-Voice Expansion", true));
    return layout;
}

OpenAmNl1Processor::OpenAmNl1Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      board_(std::make_unique<nl1::NordLead1Board>()),
      apvts_(*this, nullptr, "PARAMS", createParameterLayout()) {
    for (const auto& spec : kKnobParams) {
        apvts_.addParameterListener(spec.id, this);
    }
    apvts_.addParameterListener("output_trim", this);
    apvts_.addParameterListener("expansion_12v", this);

    if (!autoDiscoverAndLoadRom()) {
        const juce::ScopedLock sl(boardLock_);
        updateUiSnapshotLocked();
    }
}

OpenAmNl1Processor::~OpenAmNl1Processor() {
    for (const auto& spec : kKnobParams) {
        apvts_.removeParameterListener(spec.id, this);
    }
    apvts_.removeParameterListener("output_trim", this);
    apvts_.removeParameterListener("expansion_12v", this);
}

void OpenAmNl1Processor::parameterChanged(const juce::String& parameterID, float newValue) {
    if (parameterID == "output_trim") {
        outputGainLinear_ = std::clamp(newValue, 0.25f, 4.0f);
        return;
    }
    if (parameterID == "expansion_12v") {
        uiSetExpansion12Voice(newValue >= 0.5f);
        return;
    }
    for (const auto& spec : kKnobParams) {
        if (parameterID == spec.id) {
            const juce::ScopedLock sl(boardLock_);
            if (board_) board_->setKnobNorm(spec.adcCh, newValue);
            return;
        }
    }
}

void OpenAmNl1Processor::pushAllParametersToBoardLocked() {
    if (!board_) return;
    for (const auto& spec : kKnobParams) {
        if (auto* p = apvts_.getRawParameterValue(spec.id)) {
            board_->setKnobNorm(spec.adcCh, p->load());
        }
    }
    if (auto* p = apvts_.getRawParameterValue("output_trim")) {
        outputGainLinear_ = std::clamp(p->load(), 0.25f, 4.0f);
    }
    board_->setPitchStick(pitchStickUi_);
    board_->setModWheel(modWheelUi_);
}

bool OpenAmNl1Processor::loadRomBytesInternal(const uint8_t* data, size_t len,
                                              const juce::String& label, const juce::File& sourceFile) {
    if (!looksLikeNordLead1Rom(data, len)) return false;
    {
        const juce::ScopedLock sl(boardLock_);
        board_->setHostSampleRate(currentSampleRate_);
        bool exp12 = true;
        if (auto* p = apvts_.getRawParameterValue("expansion_12v")) {
            exp12 = (p->load() >= 0.5f);
        }
        board_->setExpansion12Voice(exp12);
        if (!board_->loadRom(data, len)) return false;
        activeTaps_.clear();
        board_->setButtonMask(0);
        pushAllParametersToBoardLocked();
        board_->fastBoot();
        romLabel_ = label.isNotEmpty() ? label : "NL1 v2.70";
        romPath_ = sourceFile.getFullPathName();
        updateUiSnapshotLocked();
    }
    if (sourceFile.existsAsFile()) saveLastRomPath(sourceFile);
    return true;
}

bool OpenAmNl1Processor::loadRomFile(const juce::File& file) {
    std::vector<uint8_t> bytes;
    juce::String label;
    if (!extractRomFromFile(file, bytes, label)) return false;
    return loadRomBytesInternal(bytes.data(), bytes.size(), label, file);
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

bool OpenAmNl1Processor::autoDiscoverAndLoadRom() {
    std::vector<juce::File> searchDirs;
    auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    auto cwdDir = juce::File::getCurrentWorkingDirectory();
    auto docDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("OpenAM-NL1/roms");
    auto dlDir  = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");

    // 1. Saved user ROM path
    auto saved = readLastRomPath();
    if (saved.existsAsFile() && loadRomFile(saved)) return true;

    // 2. Local roms/ directories & executable siblings
    searchDirs.push_back(cwdDir.getChildFile("roms"));
    searchDirs.push_back(exeDir.getChildFile("roms"));
    searchDirs.push_back(exeDir.getParentDirectory().getChildFile("roms"));
    searchDirs.push_back(exeDir.getParentDirectory().getParentDirectory().getChildFile("roms"));
    searchDirs.push_back(docDir);

    for (const auto& dir : searchDirs) {
        if (!dir.isDirectory()) continue;
        for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.bin;*.rom;*.zip")) {
            if (loadRomFile(f)) return true;
        }
    }

    // 3. Downloads folder (matches Clavia Nord Lead 1 EPROM .bin/.rom/.zip cleanly!)
    if (dlDir.isDirectory()) {
        for (const auto& f : dlDir.findChildFiles(juce::File::findFiles, false, "*Nord*Lead*1*.*")) {
            if (loadRomFile(f)) return true;
        }
    }
    return false;
}

bool OpenAmNl1Processor::loadSysexFile(const juce::File& file) {
    juce::MemoryBlock mb;
    if (!file.loadFileAsData(mb) || mb.getSize() < 4) return false;
    const auto* bytes = static_cast<const uint8_t*>(mb.getData());
    const juce::ScopedLock sl(boardLock_);
    if (!board_ || !board_->hasRom()) return false;
    // Feed SysEx cleanly through the MC68331 hardware SCI MIDI UART
    size_t pos = 0;
    while (pos < mb.getSize()) {
        size_t chunk = std::min<size_t>(64, mb.getSize() - pos);
        board_->sendMidiMessage(bytes + pos, chunk);
        board_->advanceMs(double(chunk) * 0.45 + 4.0); // Authentic 31.25 kbps UART pace
        pos += chunk;
    }
    board_->advanceMs(30.0);
    updateUiSnapshotLocked();
    return true;
}

bool OpenAmNl1Processor::exportEepromDump(const juce::File& file) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_) return false;
    const auto& data = board_->eeprom().data();
    return file.replaceWithData(data.data(), data.size());
}

juce::String OpenAmNl1Processor::getRomPath() const {
    const juce::ScopedLock sl(boardLock_);
    return romPath_;
}

void OpenAmNl1Processor::prepareToPlay(double sampleRate, int) {
    const juce::ScopedLock sl(boardLock_);
    currentSampleRate_ = (sampleRate >= 8000.0) ? sampleRate : 48000.0;
    if (board_) {
        board_->setHostSampleRate(currentSampleRate_);
    }
}

void OpenAmNl1Processor::releaseResources() {}

bool OpenAmNl1Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void OpenAmNl1Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    auto* outL = buffer.getWritePointer(0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;

    const juce::ScopedTryLock tl(boardLock_);
    if (!tl.isLocked() || !board_) {
        buffer.clear();
        return;
    }

    if (!board_->hasRom()) {
        if (advanceTapsLocked(numSamples)) updateUiSnapshotLocked();
        buffer.clear();
        return;
    }

    // Deliver incoming host MIDI events and button tap releases at sample-accurate sub-block boundaries
    int cursor = 0;
    auto renderSegment = [&](int targetPos) {
        while (cursor < targetPos) {
            const int remaining = targetPos - cursor;
            const int step = nextTapExpirySampleLocked(remaining);
            board_->renderAudio(outL + cursor, outR ? (outR + cursor) : nullptr, step);
            cursor += step;
            advanceTapsLocked(step);
        }
    };
    for (const auto metadata : midiMessages) {
        const int evPos = std::clamp(metadata.samplePosition, cursor, numSamples);
        if (evPos > cursor) {
            renderSegment(evPos);
        }
        const auto msg = metadata.getMessage();
        const uint8_t* raw = msg.getRawData();
        const int sz = msg.getRawDataSize();
        if (sz > 0) {
            board_->sendMidiMessage(raw, size_t(sz));
            // Track active MIDI keys for live keyboard highlighting
            if (msg.isNoteOn()) {
                int n = msg.getNoteNumber();
                if (n >= 0 && n < 64) activeNotesLo_ |= (1ULL << n);
                else if (n >= 64 && n < 128) activeNotesHi_ |= (1ULL << (n - 64));
            } else if (msg.isNoteOff()) {
                int n = msg.getNoteNumber();
                if (n >= 0 && n < 64) activeNotesLo_ &= ~(1ULL << n);
                else if (n >= 64 && n < 128) activeNotesHi_ &= ~(1ULL << (n - 64));
            } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
                activeNotesLo_ = 0;
                activeNotesHi_ = 0;
            } else if (msg.isController() && msg.getControllerNumber() == 1) {
                modWheelUi_ = float(msg.getControllerValue()) / 127.0f;
            } else if (msg.isPitchWheel()) {
                pitchStickUi_ = float(msg.getPitchWheelValue() - 8192) / 8192.0f;
            } else if (msg.isProgramChange()) {
                currentProgram_ = std::clamp(msg.getProgramChangeNumber(), 0, 98);
            }
        }
    }
    if (cursor < numSamples) {
        renderSegment(numSamples);
    }

    // Apply clean analog output staging & gentle soft-clip safety limiter + update meters & scope
    const float gain = outputGainLinear_;
    float blkPeakL = 0.0f, blkPeakR = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        float l = outL[i] * gain;
        float r = outR ? (outR[i] * gain) : l;
        // Soft analog saturation above +/- 0.90 so 12-voice chords stay punchy and never harsh-clip
        auto softLimit = [](float x) -> float {
            const float ax = std::fabs(x);
            if (ax <= 0.90f) return x;
            const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
            return sign * (0.90f + 0.10f * std::tanh((ax - 0.90f) * 10.0f));
        };
        l = softLimit(l);
        r = softLimit(r);
        outL[i] = l;
        if (outR) outR[i] = r;

        blkPeakL = std::max(blkPeakL, std::fabs(l));
        blkPeakR = std::max(blkPeakR, std::fabs(r));

        // Decimate slightly into 256-sample oscilloscope ring (every 2nd sample -> ~10.6 ms window @ 48k)
        if ((i & 1) == 0) {
            scopeRingL_[size_t(scopeWritePos_)] = l;
            scopeRingR_[size_t(scopeWritePos_)] = r;
            scopeWritePos_ = (scopeWritePos_ + 1) & (kScopeSize - 1);
        }
    }

    peakHoldL_ = std::max(blkPeakL, peakHoldL_ * 0.86f);
    peakHoldR_ = std::max(blkPeakR, peakHoldR_ * 0.86f);

    // Emit hardware MIDI Out from MC68331 QSM SCI TX (knob CCs, program changes, SysEx)
    midiMessages.clear();
    uint8_t txByte = 0;
    std::vector<uint8_t> outMsg;
    while (board_->popMidiOutByte(txByte)) {
        outMsg.push_back(txByte);
    }
    // Parse complete 2/3-byte channel messages back to host DAW if needed
    size_t idx = 0;
    while (idx < outMsg.size()) {
        uint8_t st = outMsg[idx];
        if ((st & 0x80u) == 0) { idx++; continue; }
        uint8_t hi = st & 0xF0u;
        if ((hi == 0xC0u || hi == 0xD0u) && idx + 1 < outMsg.size()) {
            midiMessages.addEvent(juce::MidiMessage(st, outMsg[idx + 1]), 0);
            idx += 2;
        } else if ((hi == 0x80u || hi == 0x90u || hi == 0xA0u || hi == 0xB0u || hi == 0xE0u) && idx + 2 < outMsg.size()) {
            midiMessages.addEvent(juce::MidiMessage(st, outMsg[idx + 1], outMsg[idx + 2]), 0);
            idx += 3;
        } else {
            idx++;
        }
    }

    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::updateUiSnapshotLocked() {
    UiSnapshot s;
    s.romLoaded = board_ && board_->hasRom();
    s.expansion12Voice = board_ ? board_->isExpansion12Voice() : true;
    s.detectedVoices = s.romLoaded ? board_->getDetectedVoices() : 0;
    s.romLabel = romLabel_;
    if (s.romLoaded) {
        s.displayRaw[0] = board_->getDisplayDigitRaw(0);
        s.displayRaw[1] = board_->getDisplayDigitRaw(1);
        s.displayText = board_->getDisplayText();
        uint64_t lm = 0;
        for (int i = 0; i < 49; ++i) {
            if (board_->getLogicalLed(i)) lm |= (1ULL << i);
        }
        s.ledMask = lm;
        s.dspInstructions = board_->dsp(0).getTotalInstructions()
                          + board_->dsp(1).getTotalInstructions()
                          + board_->dsp(2).getTotalInstructions();
    }
    s.buttonMask = board_ ? board_->getButtonMask() : 0u;
    s.activeNotesLo = activeNotesLo_;
    s.activeNotesHi = activeNotesHi_;
    s.peakL = peakHoldL_;
    s.peakR = peakHoldR_;
    s.pitchStick = pitchStickUi_;
    s.modWheel = modWheelUi_;

    // Unwrap oscilloscope ring buffer with zero-crossing trigger for rock-steady waveform display!
    int trig = scopeWritePos_;
    for (int k = 1; k < kScopeSize / 2; ++k) {
        int i0 = (scopeWritePos_ + k - 1) & (kScopeSize - 1);
        int i1 = (scopeWritePos_ + k) & (kScopeSize - 1);
        if (scopeRingL_[size_t(i0)] <= 0.0f && scopeRingL_[size_t(i1)] > 0.0f) {
            trig = i1;
            break;
        }
    }
    for (int k = 0; k < kScopeSize; ++k) {
        int pos = (trig + k) & (kScopeSize - 1);
        s.scopeL[size_t(k)] = scopeRingL_[size_t(pos)];
        s.scopeR[size_t(k)] = scopeRingR_[size_t(pos)];
    }

    const juce::SpinLock::ScopedLockType sl(snapLock_);
    snapshot_ = s;
}

OpenAmNl1Processor::UiSnapshot OpenAmNl1Processor::getUiSnapshot() const {
    const juce::SpinLock::ScopedLockType sl(snapLock_);
    return snapshot_;
}

void OpenAmNl1Processor::uiPressButton(int bitIndex, bool pressed) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_) return;
    // Cancel any pending tap release for this bit so manual press/latch wins cleanly
    activeTaps_.erase(
        std::remove_if(activeTaps_.begin(), activeTaps_.end(),
                       [bitIndex](const TapTimer& t) { return t.bit == bitIndex; }),
        activeTaps_.end());
    board_->setButton(bitIndex, pressed);
    updateUiSnapshotLocked();
}

int OpenAmNl1Processor::nextTapExpirySampleLocked(int maxSamples) const {
    int step = maxSamples;
    for (const auto& t : activeTaps_) {
        step = std::min(step, std::max(1, t.samplesLeft));
    }
    return step;
}

bool OpenAmNl1Processor::advanceTapsLocked(int samples) {
    if (samples <= 0 || activeTaps_.empty()) return false;
    bool expired = false;
    for (auto it = activeTaps_.begin(); it != activeTaps_.end();) {
        it->samplesLeft -= samples;
        if (it->samplesLeft <= 0) {
            if (board_) board_->setButton(it->bit, false);
            it = activeTaps_.erase(it);
            expired = true;
            continue;
        }
        ++it;
    }
    return expired;
}

void OpenAmNl1Processor::uiTapButton(int bitIndex, int holdMs) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_) return;
    board_->setButton(bitIndex, true);
    const double holdSec = double(std::clamp(holdMs, 10, 500)) * 0.001;
    const int holdSamples = std::max(1, int(std::lround(currentSampleRate_ * holdSec)));
    for (auto& t : activeTaps_) {
        if (t.bit == bitIndex) {
            t.samplesLeft = holdSamples;
            updateUiSnapshotLocked();
            return;
        }
    }
    activeTaps_.push_back({ bitIndex, holdSamples });
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiSetKnobAdc(int adcChannel, float norm01) {
    auto id = paramIdForAdc(adcChannel);
    if (id.isNotEmpty()) {
        if (auto* p = apvts_.getParameter(id)) {
            p->setValueNotifyingHost(std::clamp(norm01, 0.0f, 1.0f));
            return;
        }
    }
    const juce::ScopedLock sl(boardLock_);
    if (board_) board_->setKnobNorm(adcChannel, norm01);
}

void OpenAmNl1Processor::uiSetPitchStick(float normMinus1ToPlus1) {
    float c = std::clamp(normMinus1ToPlus1, -1.0f, 1.0f);
    const juce::ScopedLock sl(boardLock_);
    pitchStickUi_ = c;
    if (board_) board_->setPitchStick(c);
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiSetModWheel(float norm01) {
    float c = std::clamp(norm01, 0.0f, 1.0f);
    const juce::ScopedLock sl(boardLock_);
    modWheelUi_ = c;
    if (board_) board_->setModWheel(c);
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiSetKeybedKey(int key0to48, bool down, uint8_t velocity) {
    if (key0to48 < 0 || key0to48 >= 49) return;
    const juce::ScopedLock sl(boardLock_);
    if (board_ && board_->hasRom()) {
        board_->setKeybedKey(key0to48, down, velocity);
    }
    const int midiNote = 36 + key0to48; // C2 = MIDI 36 .. C6 = MIDI 84
    if (down) {
        if (midiNote < 64) activeNotesLo_ |= (1ULL << midiNote);
        else if (midiNote < 128) activeNotesHi_ |= (1ULL << (midiNote - 64));
    } else {
        if (midiNote < 64) activeNotesLo_ &= ~(1ULL << midiNote);
        else if (midiNote < 128) activeNotesHi_ &= ~(1ULL << (midiNote - 64));
    }
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiSendMidiNote(int midiNote, bool down, uint8_t velocity) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_ || !board_->hasRom()) return;
    if (down) {
        board_->sendMidiNoteOn(0, uint8_t(midiNote & 0x7F), velocity);
        if (midiNote >= 0 && midiNote < 64) activeNotesLo_ |= (1ULL << midiNote);
        else if (midiNote >= 64 && midiNote < 128) activeNotesHi_ |= (1ULL << (midiNote - 64));
    } else {
        board_->sendMidiNoteOff(0, uint8_t(midiNote & 0x7F), 0);
        if (midiNote >= 0 && midiNote < 64) activeNotesLo_ &= ~(1ULL << midiNote);
        else if (midiNote >= 64 && midiNote < 128) activeNotesHi_ &= ~(1ULL << (midiNote - 64));
    }
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiSetExpansion12Voice(bool enable12v) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_) return;
    if (board_->isExpansion12Voice() == enable12v) return;
    board_->setExpansion12Voice(enable12v);
    if (board_->hasRom()) {
        activeTaps_.clear();
        board_->setButtonMask(0);
        pushAllParametersToBoardLocked();
        board_->fastBoot();
    }
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiHardReset(bool authenticColdBoot) {
    const juce::ScopedLock sl(boardLock_);
    if (!board_) return;
    activeTaps_.clear();
    board_->setButtonMask(0);
    if (!board_->hasRom()) {
        updateUiSnapshotLocked();
        return;
    }
    board_->reset();
    pushAllParametersToBoardLocked();
    if (!authenticColdBoot) {
        board_->fastBoot();
    }
    updateUiSnapshotLocked();
}

void OpenAmNl1Processor::uiSelectProgram(int program0to98) {
    int p = std::clamp(program0to98, 0, 98);
    currentProgram_ = p;
    const juce::ScopedLock sl(boardLock_);
    if (!board_ || !board_->hasRom()) return;
    board_->sendMidiProgramChange(0, uint8_t(p));
}

void OpenAmNl1Processor::setCurrentProgram(int index) {
    uiSelectProgram(index);
}

const juce::String OpenAmNl1Processor::getProgramName(int index) {
    int p = std::clamp(index, 0, 98) + 1;
    if (p <= 40) return "User " + juce::String(p).paddedLeft('0', 2);
    return "ROM " + juce::String(p).paddedLeft('0', 2);
}

void OpenAmNl1Processor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    {
        const juce::ScopedLock sl(boardLock_);
        if (board_) {
            const auto& ee = board_->eeprom().data();
            state.setProperty("eeprom24c16", juce::Base64::toBase64(ee.data(), ee.size()), nullptr);
            state.setProperty("expansion12v_hw", board_->isExpansion12Voice(), nullptr);
            state.setProperty("romPath", romPath_, nullptr);
            state.setProperty("program", currentProgram_, nullptr);
        }
    }
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void OpenAmNl1Processor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts_.state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    if (!tree.isValid()) return;

    apvts_.replaceState(tree);

    juce::String savedRom = tree.getProperty("romPath", "").toString();
    bool exp12 = bool(tree.getProperty("expansion12v_hw", true));
    juce::String eeB64 = tree.getProperty("eeprom24c16", "").toString();
    int prog = int(tree.getProperty("program", 0));

    {
        const juce::ScopedLock sl(boardLock_);
        if (board_) {
            activeTaps_.clear();
            board_->setButtonMask(0);
            if (eeB64.isNotEmpty()) {
                juce::MemoryOutputStream mos;
                if (juce::Base64::convertFromBase64(mos, eeB64) && mos.getDataSize() == nl1::I2cEeprom24C16::kSize) {
                    board_->eeprom().loadData(static_cast<const uint8_t*>(mos.getData()), mos.getDataSize());
                }
            }
            board_->setExpansion12Voice(exp12);
        }
    }

    if (savedRom.isNotEmpty() && (!board_ || !board_->hasRom())) {
        if (loadRomFile(juce::File(savedRom))) return;
    }

    const juce::ScopedLock sl(boardLock_);
    if (!board_) return;
    if (board_->hasRom()) {
        activeTaps_.clear();
        board_->setButtonMask(0);
        pushAllParametersToBoardLocked();
        board_->reset();
        board_->fastBoot();
        board_->sendMidiProgramChange(0, uint8_t(std::clamp(prog, 0, 98)));
    }
    updateUiSnapshotLocked();
}

juce::AudioProcessorEditor* OpenAmNl1Processor::createEditor() {
    return new OpenAmNl1Editor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new OpenAmNl1Processor();
}
