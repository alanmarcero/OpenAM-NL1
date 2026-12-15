#include "ui/NordLead1Panel.h"
#include "NL1Fonts.h"
#include <algorithm>
#include <cmath>

namespace nl1ui {

namespace {
constexpr float kPi = 3.14159265358979323846f;
static const int kQwertyKeys[] = {
    'Z','S','X','D','C','V','G','B','H','N','J','M',
    'Q','2','W','3','E','R','5','T','6','Y','7','U'
};

// Deterministic fast hash for procedural powder-coat grain, wood fibers, and granite speckles
inline uint32_t hash2d(int x, int y, uint32_t seed = 0x9E3779B9u) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float hash01(int x, int y, uint32_t seed = 0x9E3779B9u) {
    return float(hash2d(x, y, seed) & 0xFFFFu) / 65535.0f;
}

inline juce::Font makeFont(const juce::Typeface::Ptr& tf, float sizePx) {
    if (tf) return juce::Font(juce::FontOptions(tf).withHeight(sizePx));
    return juce::Font(juce::FontOptions(sizePx, juce::Font::bold));
}
} // namespace

NordLead1Panel::NordLead1Panel(OpenAmNl1Processor& proc) : proc_(proc) {
    setWantsKeyboardFocus(true);
    loadEmbeddedFonts();
    buildTextures();
    buildLayout();
    refreshSnapshot();
    startTimerHz(30);
}

NordLead1Panel::~NordLead1Panel() {
    stopTimer();
}

void NordLead1Panel::loadEmbeddedFonts() {
    tfCondBold_ = juce::Typeface::createSystemTypefaceFor(
        nl1fonts::ArchivoCondensedBold_ttf, nl1fonts::ArchivoCondensedBold_ttfSize);
    tfSemiBold_ = juce::Typeface::createSystemTypefaceFor(
        nl1fonts::ArchivoSemiCondensedBold_ttf, nl1fonts::ArchivoSemiCondensedBold_ttfSize);
    tfJostSemi_ = juce::Typeface::createSystemTypefaceFor(
        nl1fonts::JostSemiBold_ttf, nl1fonts::JostSemiBold_ttfSize);
    tfMono_ = juce::Typeface::createSystemTypefaceFor(
        nl1fonts::JetBrainsMonoMedium_ttf, nl1fonts::JetBrainsMonoMedium_ttfSize);
    tfMichroma_ = juce::Typeface::createSystemTypefaceFor(
        nl1fonts::MichromaRegular_ttf, nl1fonts::MichromaRegular_ttfSize);
}

void NordLead1Panel::buildTextures() {
    // 1. Clavia Crimson Powder-Coated Steel Faceplate (1400 x 442) with studio softbox lighting + micro-grain
    const int cw = kLogicalW - 80;
    const int ch = 442;
    chassisCache_ = juce::Image(juce::Image::ARGB, cw, ch, true);
    {
        juce::Graphics g(chassisCache_);
        juce::ColourGradient grad(
            juce::Colour(0xFFC81F26), float(cw) * 0.45f, 0.0f,
            juce::Colour(0xFF931117), float(cw) * 0.50f, float(ch), false);
        grad.addColour(0.28, juce::Colour(0xFFBD1B22));
        grad.addColour(0.75, juce::Colour(0xFFA2141B));
        g.setGradientFill(grad);
        g.fillAll();

        // Subtle radial studio overhead softbox highlight
        juce::ColourGradient softbox(
            juce::Colour(0x20FF8578), float(cw) * 0.48f, float(ch) * 0.14f,
            juce::Colour(0x00FF8578), float(cw) * 0.48f, float(ch) * 0.92f, true);
        g.setGradientFill(softbox);
        g.fillAll();

        // Subtle side vignette where oiled hardwood cheeks cast ambient occlusion
        juce::ColourGradient aoL(juce::Colour(0x52000000), 0.0f, 0.0f, juce::Colour(0x00000000), 26.0f, 0.0f, false);
        g.setGradientFill(aoL);
        g.fillRect(0, 0, 28, ch);
        juce::ColourGradient aoR(juce::Colour(0x52000000), float(cw), 0.0f, juce::Colour(0x00000000), float(cw - 26), 0.0f, false);
        g.setGradientFill(aoR);
        g.fillRect(cw - 28, 0, 28, ch);
    }
    // Fine metallic powder-coat stipple pass
    {
        juce::Image::BitmapData bd(chassisCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < ch; ++y) {
            auto* row = bd.getLinePointer(y);
            for (int x = 0; x < cw; ++x) {
                int delta = int((hash2d(x, y, 0x51A7u) & 7u)) - 3; // subtle +/-3 powder grain
                auto* px = row + x * bd.pixelStride;
                px[0] = uint8_t(std::clamp(int(px[0]) + delta, 0, 255));
                px[1] = uint8_t(std::clamp(int(px[1]) + delta, 0, 255));
                px[2] = uint8_t(std::clamp(int(px[2]) + delta, 0, 255));
            }
        }
    }

    // 2. Oiled Scandinavian Walnut/Mahogany End Cheeks (40 x 636 each)
    auto makeWoodCheek = [](bool isRight) -> juce::Image {
        const int ww = 40;
        const int wh = kLogicalH - 44;
        juce::Image img(juce::Image::ARGB, ww, wh, true);
        juce::Image::BitmapData bd(img, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < wh; ++y) {
            auto* row = bd.getLinePointer(y);
            for (int x = 0; x < ww; ++x) {
                float u = float(x) / float(ww - 1);
                float v = float(y) / float(wh - 1);
                // Organic wood grain rings & vertical cathedral fibers
                float warp = std::sin(v * 7.5f + (isRight ? 2.1f : 0.4f)) * 2.2f
                           + std::sin(v * 23.0f + u * 4.0f) * 0.55f;
                float ring = std::sin((u * 11.5f + warp) * 3.14159f);
                float fine = std::sin((u * 48.0f + warp * 2.4f) * 3.14159f) * 0.16f;
                float pore = (hash01(x, y >> 2, isRight ? 0x222u : 0x111u) - 0.5f) * 0.12f;
                float gVal = 0.5f + 0.34f * ring + fine + pore;

                // 3D cylindrical cheek bevel shading (rounded outer edge, sharp inner edge)
                float edge = isRight ? (1.0f - u) : u; // 0 = outer edge, 1 = inner metal seam
                float shade = 0.52f + 0.58f * std::sin(std::clamp(edge, 0.0f, 1.0f) * kPi * 0.85f);
                if (edge > 0.88f) shade *= 0.82f; // seam groove
                if (edge > 0.72f && edge < 0.86f) shade += 0.12f; // oiled satin chamfer highlight!
                shade *= (1.05f - 0.22f * v); // gentle studio top-down falloff

                float r = std::clamp((96.0f + 46.0f * gVal) * shade, 14.0f, 225.0f);
                float gr = std::clamp((48.0f + 27.0f * gVal) * shade, 8.0f, 170.0f);
                float b = std::clamp((24.0f + 14.0f * gVal) * shade, 4.0f, 120.0f);

                auto* px = row + x * bd.pixelStride;
                // ARGB on little-endian Windows is BGRA in JUCE BitmapData
                px[0] = uint8_t(b);
                px[1] = uint8_t(gr);
                px[2] = uint8_t(r);
                px[3] = 255;
            }
        }
        // Add subtle recessed dark chassis mounting bolts on the wood cheek
        juce::Graphics g(img);
        for (float by : { 105.0f, 345.0f, 565.0f }) {
            float bx = isRight ? 22.0f : 18.0f;
            g.setColour(juce::Colour(0x90000000));
            g.fillEllipse(bx - 5.0f, by - 5.0f, 10.0f, 10.0f);
            g.setColour(juce::Colour(0xFF282426));
            g.fillEllipse(bx - 4.0f, by - 4.0f, 8.0f, 8.0f);
            g.setColour(juce::Colour(0x40FFFFFF));
            g.drawEllipse(bx - 3.6f, by - 3.6f, 7.2f, 7.2f, 0.7f);
        }
        return img;
    };
    woodLeftCache_ = makeWoodCheek(false);
    woodRightCache_ = makeWoodCheek(true);

    // 3. Speckled Swedish Granite Stone Mod Wheel texture (36 x 96)
    stoneWheelCache_ = juce::Image(juce::Image::ARGB, 36, 96, true);
    {
        juce::Image::BitmapData bd(stoneWheelCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < 96; ++y) {
            auto* row = bd.getLinePointer(y);
            for (int x = 0; x < 36; ++x) {
                float ny = (float(y) - 48.0f) / 48.0f; // cylindrical curve
                float cyl = std::sqrt(std::max(0.08f, 1.0f - ny * ny * 0.82f));
                float nx = (float(x) - 18.0f) / 18.0f;
                float sideBevel = 1.0f - 0.18f * nx * nx;

                float h1 = hash01(x, y, 0x777u);
                float h2 = hash01(x >> 1, y >> 1, 0x888u);
                // Authentic Clavia grey-charcoal mineral granite speckles!
                float base = 86.0f + (h2 - 0.5f) * 34.0f;
                if (h1 > 0.87f) base += 62.0f;      // quartz light fleck
                else if (h1 < 0.14f) base -= 48.0f; // biotite black fleck

                float lum = std::clamp(base * cyl * sideBevel, 12.0f, 225.0f);
                auto* px = row + x * bd.pixelStride;
                px[0] = uint8_t(lum * 1.02f > 255 ? 255 : lum * 1.02f);
                px[1] = uint8_t(lum * 0.99f);
                px[2] = uint8_t(lum * 0.97f);
                px[3] = 255;
            }
        }
    }
}

void NordLead1Panel::buildLayout() {
    knobs_.clear();
    buttons_.clear();
    leds_.clear();
    utilBtns_.clear();

    topBarRect_ = { 0.0f, 0.0f, float(kLogicalW), 44.0f };
    scopeRect_  = { 796.0f, 7.0f, 254.0f, 30.0f };
    meterRect_  = { 1066.0f, 9.0f, 198.0f, 26.0f };

    // Top studio bar pills
    utilBtns_.push_back({ "load_rom", "LOAD ROM",   { 402.0f, 9.0f, 88.0f, 26.0f } });
    utilBtns_.push_back({ "mode_12v", "12V EXP",    { 496.0f, 9.0f, 114.0f, 26.0f } });
    utilBtns_.push_back({ "load_syx", "LOAD .SYX",  { 616.0f, 9.0f, 88.0f, 26.0f } });
    utilBtns_.push_back({ "reset",    "RESET",      { 710.0f, 9.0f, 64.0f, 26.0f } });
    utilBtns_.push_back({ "scale75",  "75%",        { 1286.0f, 9.0f, 48.0f, 26.0f } });
    utilBtns_.push_back({ "scale100", "100%",       { 1338.0f, 9.0f, 54.0f, 26.0f } });
    utilBtns_.push_back({ "scale125", "125%",       { 1396.0f, 9.0f, 56.0f, 26.0f } });

    auto addKnob = [&](int adc, const char* label, float cx, float cy, float dia,
                       bool bipolar = false, float def = 0.5f,
                       const char* lHint = "", const char* rHint = "") {
        knobs_.push_back({ adc, OpenAmNl1Processor::paramIdForAdc(adc), label,
                           { cx - dia * 0.5f, cy - dia * 0.5f, dia, dia }, def, bipolar, lHint, rHint });
    };
    auto addBtn = [&](int bit, const char* label, float x, float y, float w, float h,
                      const char* shiftLbl = "", bool hold = false, bool accent = false) {
        buttons_.push_back({ bit, label, shiftLbl, { x, y, w, h }, hold, accent });
    };
    auto addLed = [&](int id, const char* label, float x, float y,
                      GlyphKind glyph = GlyphKind::None, bool labelAbove = false) {
        leds_.push_back({ id, label, { x, y }, glyph, labelAbove });
    };

    // =========================================================================
    // 1. MASTER • PROGRAM • SLOTS • PERFORMANCE (x = 56 .. 334, y = 88 .. 474)
    // =========================================================================
    addKnob(nl1::NordLead1Board::ADC_MASTER_LEVEL, "MASTER LEVEL", 114.0f, 152.0f, 52.0f, false, 0.92f, "0", "10");
    displayRect_ = { 174.0f, 114.0f, 108.0f, 66.0f };
    addBtn(OpenAmNl1Processor::BTN_PROG_DOWN, "DOWN", 174.0f, 188.0f, 50.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_PROG_UP,   "UP",   232.0f, 188.0f, 50.0f, 22.0f);

    // Slots A, B, C, D + live firmware LEDs 16..19
    const char* slotNames[4] = { "SLOT A", "SLOT B", "SLOT C", "SLOT D" };
    for (int i = 0; i < 4; ++i) {
        float sx = 70.0f + i * 64.0f;
        addLed(16 + i, "", sx + 28.0f, 232.0f);
        addBtn(OpenAmNl1Processor::BTN_SLOT_A + i, slotNames[i], sx, 242.0f, 56.0f, 22.0f);
    }

    // Shift / Manual / Store / Morph
    addLed(2, "", 162.0f, 274.0f); // Manual indicator
    addLed(1, "", 290.0f, 274.0f); // Special/Morph indicator
    addBtn(OpenAmNl1Processor::BTN_SHIFT,   "SHIFT",  70.0f,  282.0f, 56.0f, 22.0f, "", true, true);
    addBtn(OpenAmNl1Processor::BTN_MANUAL,  "MANUAL", 134.0f, 282.0f, 56.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_STORE,   "STORE",  198.0f, 282.0f, 56.0f, 22.0f, "", false, true);
    addBtn(OpenAmNl1Processor::BTN_SPECIAL, "MORPH",  262.0f, 282.0f, 56.0f, 22.0f);

    // Voice Mode / Unison / Portamento / Auto
    addLed(23, "POLY",   76.0f, 330.0f);
    addLed(22, "LEGATO", 76.0f, 345.0f);
    addLed(21, "MONO",   76.0f, 360.0f);
    addBtn(OpenAmNl1Processor::BTN_VOICE_MODE, "MODE", 68.0f, 374.0f, 58.0f, 22.0f);

    addLed(20, "UNISON", 158.0f, 354.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_UNISON, "UNISON", 132.0f, 374.0f, 54.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_PORTAMENTO, "PORTA", 224.0f, 352.0f, 40.0f, false, 0.0f);
    addLed(24, "AUTO", 290.0f, 354.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_PORTA_AUTO, "AUTO", 264.0f, 374.0f, 54.0f, 22.0f);

    // Octave Shift (-2..+2) & Mod Wheel Dest (4 LEDs) — cleanly separated by vertical rule at x=208!
    const char* octLabels[5] = { "-2", "-1", "0", "+1", "+2" };
    for (int i = 0; i < 5; ++i) {
        addLed(25 + i, octLabels[i], 79.0f + i * 26.0f, 432.0f, GlyphKind::None, true);
    }
    addBtn(OpenAmNl1Processor::BTN_OCT_DOWN, "OCT -", 68.0f,  444.0f, 62.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_OCT_UP,   "OCT +", 136.0f, 444.0f, 62.0f, 22.0f);

    const char* mwLabels[4] = { "FLT", "O2", "FM", "L1" };
    for (int i = 0; i < 4; ++i) {
        addLed(30 + i, mwLabels[i], 231.0f + i * 26.0f, 432.0f, GlyphKind::None, true);
    }
    addBtn(OpenAmNl1Processor::BTN_MOD_WHEEL_DEST, "MOD WHEEL", 218.0f, 444.0f, 102.0f, 22.0f);

    // =========================================================================
    // 2. LFO 1 • LFO 2 / ARPEGGIATOR • MOD ENV (x = 346 .. 634, y = 88 .. 474)
    // =========================================================================
    // LFO 1 (y = 88..210)
    addKnob(nl1::NordLead1Board::ADC_LFO1_RATE, "RATE",   390.0f, 154.0f, 46.0f, false, 0.38f);
    addKnob(nl1::NordLead1Board::ADC_LFO1_AMT,  "AMOUNT", 458.0f, 154.0f, 46.0f, false, 0.00f);
    addLed(34, "", 510.0f, 124.0f, GlyphKind::WaveTri);
    addLed(35, "", 510.0f, 142.0f, GlyphKind::WaveSaw);
    addLed(36, "", 510.0f, 160.0f, GlyphKind::WaveSH);
    addBtn(OpenAmNl1Processor::BTN_LFO1_WAVE, "WAVE", 502.0f, 178.0f, 52.0f, 22.0f);

    addLed(38, "1+2",  570.0f, 118.0f);
    addLed(39, "OSC2", 570.0f, 132.0f);
    addLed(40, "FILT", 570.0f, 146.0f);
    addLed(41, "PW",   570.0f, 160.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO1_DEST, "DEST", 564.0f, 178.0f, 58.0f, 22.0f);

    // LFO 2 / Arpeggiator (y = 218..340)
    addKnob(nl1::NordLead1Board::ADC_LFO2_RATE, "RATE",      390.0f, 284.0f, 46.0f, false, 0.45f);
    addKnob(nl1::NordLead1Board::ADC_LFO2_AMT,  "RANGE/AMT", 464.0f, 284.0f, 46.0f, false, 0.00f);
    addLed(10, "UP",    532.0f, 248.0f);
    addLed(11, "DOWN",  532.0f, 262.0f);
    addLed(12, "UP/DN", 532.0f, 276.0f);
    addLed(13, "RAND",  532.0f, 290.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO2_ARP_MODE, "ARP / LFO 2", 522.0f, 308.0f, 100.0f, 22.0f);

    // Modulation Envelope (y = 348..474)
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_ATK, "ATTACK", 386.0f, 416.0f, 44.0f, false, 0.05f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_DEC, "DECAY",  450.0f, 416.0f, 44.0f, false, 0.35f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_AMT, "AMOUNT", 514.0f, 416.0f, 44.0f, true,  0.50f, "-", "+");
    addLed(14, "OSC 2", 568.0f, 394.0f);
    addLed(15, "FM",    568.0f, 414.0f);
    addBtn(OpenAmNl1Processor::BTN_MOD_ENV_DEST, "DEST", 560.0f, 438.0f, 62.0f, 22.0f);

    // =========================================================================
    // 3. OSCILLATORS 1 & 2 (x = 646 .. 952, y = 88 .. 474)
    // =========================================================================
    // OSC 1 tier
    addLed(3, "", 672.0f, 134.0f, GlyphKind::WaveTri);
    addLed(4, "", 672.0f, 156.0f, GlyphKind::WaveSaw);
    addLed(5, "", 672.0f, 178.0f, GlyphKind::WavePulse);
    addBtn(OpenAmNl1Processor::BTN_OSC1_WAVE, "OSC 1", 662.0f, 200.0f, 60.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_FM_AMT,  "FM AMT",  766.0f, 166.0f, 48.0f, false, 0.00f);
    addKnob(nl1::NordLead1Board::ADC_OSC_PW,  "P.WIDTH", 836.0f, 166.0f, 48.0f, false, 0.50f);
    addKnob(nl1::NordLead1Board::ADC_OSC_MIX, "OSC MIX", 906.0f, 166.0f, 48.0f, true,  0.50f, "1", "2");

    // OSC 2 tier
    addLed(6, "", 672.0f, 276.0f, GlyphKind::WaveTri);
    addLed(7, "", 672.0f, 298.0f, GlyphKind::WaveSaw);
    addLed(8, "", 672.0f, 320.0f, GlyphKind::WavePulse);
    addLed(9, "", 672.0f, 342.0f, GlyphKind::WaveNoise);
    addBtn(OpenAmNl1Processor::BTN_OSC2_WAVE, "OSC 2", 662.0f, 366.0f, 60.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_OSC2_SEMI, "SEMITONES", 788.0f, 316.0f, 54.0f, true, 0.50f, "-24", "+24");
    addKnob(nl1::NordLead1Board::ADC_OSC2_FINE, "FINE TUNE", 888.0f, 316.0f, 54.0f, true, 0.50f, "-50", "+50");

    addLed(43, "SYNC",      788.0f, 418.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_OSC_SYNC, "SYNC", 750.0f, 434.0f, 76.0f, 24.0f);
    addLed(42, "KBD TRACK", 888.0f, 418.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_OSC2_KBD_TRACK, "KBD TRK", 850.0f, 434.0f, 76.0f, 24.0f);

    // =========================================================================
    // 4. FILTER (x = 964 .. 1252, y = 88 .. 474)
    // =========================================================================
    addLed(44, "", 984.0f, 134.0f, GlyphKind::FilterLP);
    addLed(45, "", 984.0f, 156.0f, GlyphKind::FilterBP);
    addLed(46, "", 984.0f, 178.0f, GlyphKind::FilterHP);
    addBtn(OpenAmNl1Processor::BTN_FILTER_MODE, "MODE", 978.0f, 200.0f, 54.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_FILT_FREQ,    "FREQUENCY", 1082.0f, 166.0f, 54.0f, false, 0.78f);
    addKnob(nl1::NordLead1Board::ADC_FILT_RES,     "RESONANCE", 1152.0f, 166.0f, 46.0f, false, 0.12f);
    addKnob(nl1::NordLead1Board::ADC_FILT_ENV_AMT, "ENV AMT",   1216.0f, 166.0f, 46.0f, false, 0.45f);

    // Filter ADSR
    addKnob(nl1::NordLead1Board::ADC_FILT_ATK, "ATTACK",  1004.0f, 322.0f, 44.0f, false, 0.04f);
    addKnob(nl1::NordLead1Board::ADC_FILT_DEC, "DECAY",   1072.0f, 322.0f, 44.0f, false, 0.42f);
    addKnob(nl1::NordLead1Board::ADC_FILT_SUS, "SUSTAIN", 1140.0f, 322.0f, 44.0f, false, 0.55f);
    addKnob(nl1::NordLead1Board::ADC_FILT_REL, "RELEASE", 1208.0f, 322.0f, 44.0f, false, 0.35f);

    addLed(48, "KBD TRACK", 1046.0f, 418.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_FILTER_KBD, "KBD TRK",  1002.0f, 434.0f, 88.0f, 24.0f);
    addLed(47, "VELOCITY",  1168.0f, 418.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_FILTER_VEL, "VELOCITY", 1124.0f, 434.0f, 88.0f, 24.0f);

    // =========================================================================
    // 5. AMPLIFIER (x = 1264 .. 1424, y = 88 .. 474)
    // =========================================================================
    addKnob(nl1::NordLead1Board::ADC_AMP_ATK, "ATTACK",  1306.0f, 160.0f, 46.0f, false, 0.02f);
    addKnob(nl1::NordLead1Board::ADC_AMP_DEC, "DECAY",   1382.0f, 160.0f, 46.0f, false, 0.48f);
    addKnob(nl1::NordLead1Board::ADC_AMP_SUS, "SUSTAIN", 1306.0f, 270.0f, 46.0f, false, 0.82f);
    addKnob(nl1::NordLead1Board::ADC_AMP_REL, "RELEASE", 1382.0f, 270.0f, 46.0f, false, 0.32f);
    addKnob(nl1::NordLead1Board::ADC_GAIN,    "GAIN",    1344.0f, 404.0f, 54.0f, false, 0.86f, "0", "10");

    // =========================================================================
    // 6. LOWER PERFORMANCE CONTROLS & 49-KEY VELOCITY KEYBED
    // =========================================================================
    pitchStickRect_ = { 56.0f,  506.0f, 108.0f, 156.0f };
    modWheelRect_   = { 176.0f, 506.0f, 64.0f,  156.0f };
    keybedRect_     = { 256.0f, 502.0f, 1168.0f, 164.0f };
}

void NordLead1Panel::timerCallback() {
    refreshSnapshot();
}

void NordLead1Panel::refreshSnapshot() {
    snap_ = proc_.getUiSnapshot();
    repaint();
}

void NordLead1Panel::drawTopStudioBar(juce::Graphics& g) const {
    // Brushed obsidian anodized aluminum top strip
    juce::ColourGradient barGrad(
        juce::Colour(0xFF1E1B1E), 0.0f, 0.0f,
        juce::Colour(0xFF100E10), 0.0f, topBarRect_.getBottom(), false);
    g.setGradientFill(barGrad);
    g.fillRect(topBarRect_);
    // Signature Clavia crimson hairline under bar
    g.setColour(juce::Colour(0xFFE0282F));
    g.fillRect(0.0f, topBarRect_.getBottom() - 2.0f, float(kLogicalW), 2.0f);

    // Brand badge
    g.setFont(makeFont(tfMichroma_, 15.5f));
    g.setColour(juce::Colour(0xFFF6F2F2));
    g.drawText("OpenAM-NL1", 16, 8, 148, 28, juce::Justification::centredLeft);

    // Silicon status pill
    juce::Rectangle<float> pill(168.0f, 9.0f, 224.0f, 26.0f);
    g.setColour(juce::Colour(0xFF0A090A));
    g.fillRoundedRectangle(pill, 4.0f);
    g.setColour(juce::Colour(0xFF2E2A2E));
    g.drawRoundedRectangle(pill, 4.0f, 1.0f);

    // Status dot
    juce::Colour dotCol = snap_.romLoaded ? juce::Colour(0xFF3AE87C) : juce::Colour(0xFFFF4646);
    g.setColour(dotCol.withAlpha(0.30f));
    g.fillEllipse(pill.getX() + 6.0f, pill.getCentreY() - 6.0f, 12.0f, 12.0f);
    g.setColour(dotCol);
    g.fillEllipse(pill.getX() + 9.0f, pill.getCentreY() - 3.0f, 6.0f, 6.0f);

    g.setFont(makeFont(tfMono_, 11.2f));
    g.setColour(snap_.romLoaded ? juce::Colour(0xFFD8E6DC) : juce::Colour(0xFFFF9696));
    juce::String hwInfo = snap_.romLoaded
        ? (juce::String(snap_.expansion12Voice ? "68331 + 3x56002 | 12V" : "68331 + 1x56002 | 4V") + " | 98k")
        : "NO ROM - CLICK LOAD ROM";
    g.drawText(hwInfo, pill.withTrimmedLeft(22.0f).toNearestInt(), juce::Justification::centredLeft);

    // Utility buttons
    for (int i = 0; i < int(utilBtns_.size()); ++i) {
        const auto& ub = utilBtns_[size_t(i)];
        bool hov = (i == hoverUtil_);
        bool isActiveScale = (ub.id == "scale75" && std::fabs(activeScale_ - 0.75f) < 0.05f)
                          || (ub.id == "scale100" && std::fabs(activeScale_ - 1.00f) < 0.05f)
                          || (ub.id == "scale125" && std::fabs(activeScale_ - 1.25f) < 0.05f);
        bool isMode = (ub.id == "mode_12v");

        juce::Colour topC = isActiveScale ? juce::Colour(0xFFB81E25)
                                          : (hov ? juce::Colour(0xFF3A353B) : juce::Colour(0xFF282529));
        juce::Colour botC = isActiveScale ? juce::Colour(0xFF7D1116)
                                          : (hov ? juce::Colour(0xFF262227) : juce::Colour(0xFF1A181B));
        juce::ColourGradient bg(topC, ub.bounds.getX(), ub.bounds.getY(),
                                botC, ub.bounds.getX(), ub.bounds.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(ub.bounds, 4.0f);
        g.setColour(isActiveScale ? juce::Colour(0xFFFF686E) : (hov ? juce::Colour(0xFF7C747E) : juce::Colour(0xFF443F46)));
        g.drawRoundedRectangle(ub.bounds, 4.0f, 1.0f);

        juce::String lbl = ub.label;
        if (isMode) {
            lbl = snap_.expansion12Voice ? "12V EXPANSION" : "4V STOCK";
            juce::Colour mDot = snap_.expansion12Voice ? juce::Colour(0xFFFF3838) : juce::Colour(0xFFFFB830);
            g.setColour(mDot);
            g.fillEllipse(ub.bounds.getX() + 7.0f, ub.bounds.getCentreY() - 3.0f, 6.0f, 6.0f);
        }
        g.setFont(makeFont(tfSemiBold_, 11.2f));
        g.setColour(juce::Colour(0xFFF4F0F0));
        auto tr = isMode ? ub.bounds.withTrimmedLeft(14.0f) : ub.bounds;
        g.drawText(lbl, tr.toNearestInt(), juce::Justification::centred);
    }

    // Recessed Glass Oscilloscope
    g.setColour(juce::Colour(0xFF070506));
    g.fillRoundedRectangle(scopeRect_, 4.5f);
    // Subtle oscilloscope reticle grid
    g.setColour(juce::Colour(0x1EFFFFFF));
    g.drawHorizontalLine(int(scopeRect_.getCentreY()), scopeRect_.getX() + 2.0f, scopeRect_.getRight() - 2.0f);
    for (int gx = 1; gx < 6; ++gx) {
        float x = scopeRect_.getX() + scopeRect_.getWidth() * float(gx) / 6.0f;
        g.drawVerticalLine(int(x), scopeRect_.getY() + 3.0f, scopeRect_.getBottom() - 3.0f);
    }

    // Dual-layer glowing ruby phosphor waveform
    juce::Path wave;
    const float midY = scopeRect_.getCentreY();
    const float ampY = scopeRect_.getHeight() * 0.43f;
    for (int i = 0; i < OpenAmNl1Processor::kScopeSize; ++i) {
        float x = scopeRect_.getX() + 3.0f + (scopeRect_.getWidth() - 6.0f) * float(i) / float(OpenAmNl1Processor::kScopeSize - 1);
        float y = midY - std::clamp(snap_.scopeL[size_t(i)], -1.0f, 1.0f) * ampY;
        if (i == 0) wave.startNewSubPath(x, y);
        else wave.lineTo(x, y);
    }
    g.setColour(juce::Colour(0x55FF2424));
    g.strokePath(wave, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xFFFF4C4C));
    g.strokePath(wave, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0x90FFD6D6));
    g.strokePath(wave, juce::PathStrokeType(0.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Glass bezel rim & highlight
    g.setColour(juce::Colour(0x18FFFFFF));
    g.fillRoundedRectangle(scopeRect_.withHeight(scopeRect_.getHeight() * 0.36f).reduced(1.5f, 1.0f), 3.0f);
    g.setColour(juce::Colour(0xFF453D41));
    g.drawRoundedRectangle(scopeRect_, 4.5f, 1.0f);

    // Segmented Studio LED Stereo Peak Meters
    auto drawSegMeter = [&](float y, float val, const char* ch) {
        g.setFont(makeFont(tfMono_, 9.5f));
        g.setColour(juce::Colour(0xFF9C949A));
        g.drawText(ch, int(meterRect_.getX()), int(y - 1), 12, 10, juce::Justification::centredLeft);

        const int segs = 26;
        const float sx = meterRect_.getX() + 14.0f;
        const float sw = (meterRect_.getWidth() - 14.0f) / float(segs);
        int litCount = int(std::lround(std::clamp(val, 0.0f, 1.0f) * float(segs)));
        for (int s = 0; s < segs; ++s) {
            bool on = (s < litCount);
            juce::Colour col = (s >= 23) ? juce::Colour(0xFFFF2C2C)
                             : (s >= 18) ? juce::Colour(0xFFFFB627)
                                         : juce::Colour(0xFF2CE278);
            g.setColour(on ? col : col.withAlpha(0.14f));
            g.fillRoundedRectangle(sx + float(s) * sw, y, sw - 2.0f, 8.5f, 1.5f);
        }
    };
    drawSegMeter(meterRect_.getY() + 2.0f,  snap_.peakL, "L");
    drawSegMeter(meterRect_.getY() + 15.0f, snap_.peakR, "R");
}

void NordLead1Panel::drawSectionFrame(juce::Graphics& g, juce::Rectangle<float> r,
                                      const juce::String& title, bool drawAdsrIcon) const {
    // Subtle dark satin panel recess under each module for depth
    g.setColour(juce::Colour(0x16000000));
    g.fillRoundedRectangle(r, 6.0f);

    // Crisp authentic Clavia white silkscreen outline
    g.setColour(juce::Colour(0xE8F7EFEF));
    g.drawRoundedRectangle(r, 6.0f, 1.35f);

    // Inverted crisp white Clavia silkscreen header strip at top of section
    juce::Rectangle<float> hdr(r.getX(), r.getY(), r.getWidth(), 20.0f);
    juce::Path hp;
    hp.addRoundedRectangle(hdr.getX(), hdr.getY(), hdr.getWidth(), hdr.getHeight(), 6.0f, 6.0f, true, true, false, false);
    g.setColour(juce::Colour(0xF0F6EFEF));
    g.fillPath(hp);

    g.setFont(makeFont(tfCondBold_, 13.0f));
    g.setColour(juce::Colour(0xFF9E1218)); // Crimson punch-through lettering!
    g.drawText(title, hdr.reduced(9.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft);

    if (drawAdsrIcon) {
        // Miniature crisp ADSR envelope contour icon on right of header bar
        float ex = hdr.getRight() - 42.0f;
        float ey = hdr.getBottom() - 4.5f;
        juce::Path env;
        env.startNewSubPath(ex, ey);
        env.lineTo(ex + 8.0f, ey - 10.5f);  // A
        env.lineTo(ex + 16.0f, ey - 5.5f);  // D
        env.lineTo(ex + 25.0f, ey - 5.5f);  // S
        env.lineTo(ex + 33.0f, ey);         // R
        g.setColour(juce::Colour(0xFF9E1218));
        g.strokePath(env, juce::PathStrokeType(1.5f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
}

void NordLead1Panel::draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask) const {
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    const float t = std::max(3.6f, w * 0.165f);
    const float skew = 2.4f; // Classic tilted 7-segment italic slant!

    auto makeHSeg = [&](float sy, float sw) {
        float ox = (1.0f - (sy - y) / h) * skew;
        juce::Path p;
        float x0 = x + ox + t * 0.65f;
        float x1 = x + ox + sw - t * 0.65f;
        float ym = sy + t * 0.5f;
        p.startNewSubPath(x0, ym);
        p.lineTo(x0 + t * 0.45f, sy);
        p.lineTo(x1 - t * 0.45f, sy);
        p.lineTo(x1, ym);
        p.lineTo(x1 - t * 0.45f, sy + t);
        p.lineTo(x0 + t * 0.45f, sy + t);
        p.closeSubPath();
        return p;
    };
    auto makeVSeg = [&](float sx, float sy0, float sy1) {
        float ox0 = (1.0f - (sy0 - y) / h) * skew;
        float ox1 = (1.0f - (sy1 - y) / h) * skew;
        juce::Path p;
        float xm0 = sx + ox0 + t * 0.5f;
        float xm1 = sx + ox1 + t * 0.5f;
        p.startNewSubPath(xm0, sy0);
        p.lineTo(sx + ox0 + t, sy0 + t * 0.48f);
        p.lineTo(sx + ox1 + t, sy1 - t * 0.48f);
        p.lineTo(xm1, sy1);
        p.lineTo(sx + ox1, sy1 - t * 0.48f);
        p.lineTo(sx + ox0, sy0 + t * 0.48f);
        p.closeSubPath();
        return p;
    };

    const float mid = y + h * 0.5f;
    juce::Path segs[7] = {
        makeHSeg(y, w),                                     // A (bit 7)
        makeVSeg(x + w - t, y + t * 0.45f, mid),            // B (bit 6)
        makeVSeg(x + w - t, mid, y + h - t * 0.45f),        // C (bit 5)
        makeHSeg(y + h - t, w),                             // D (bit 4)
        makeVSeg(x, mid, y + h - t * 0.45f),                // E (bit 3)
        makeVSeg(x, y + t * 0.45f, mid),                    // F (bit 2)
        makeHSeg(mid - t * 0.5f, w)                         // G (bit 1)
    };
    const uint8_t bits[7] = { 0x80u, 0x40u, 0x20u, 0x10u, 0x08u, 0x04u, 0x02u };

    // Pass 1: unlit dark-cherry segment ghosts
    for (int i = 0; i < 7; ++i) {
        if ((mask & bits[i]) == 0) {
            g.setColour(juce::Colour(0xFF28090B));
            g.fillPath(segs[i]);
        }
    }
    // Pass 2: multi-layer phosphor bloom for lit segments!
    for (int i = 0; i < 7; ++i) {
        if (mask & bits[i]) {
            g.setColour(juce::Colour(0x36FF1A1E));
            g.strokePath(segs[i], juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colour(0x88FF262A));
            g.strokePath(segs[i], juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colour(0xFFFF3636));
            g.fillPath(segs[i]);
            g.setColour(juce::Colour(0x55FFD6D6));
            g.strokePath(segs[i], juce::PathStrokeType(0.55f));
        }
    }
    // Decimal point (bit 0)
    bool dp = (mask & 0x01u) != 0;
    float dpx = x + w + 2.5f;
    float dpy = y + h - t;
    if (dp) {
        g.setColour(juce::Colour(0x55FF1E22));
        g.fillEllipse(dpx - 3.5f, dpy - 3.5f, t + 7.0f, t + 7.0f);
        g.setColour(juce::Colour(0xFFFF3A3A));
    } else {
        g.setColour(juce::Colour(0xFF28090B));
    }
    g.fillEllipse(dpx, dpy, t, t);
}

void NordLead1Panel::draw7SegDisplay(juce::Graphics& g, juce::Rectangle<float> bezel) const {
    // Deep recessed anodized bezel frame
    g.setColour(juce::Colour(0xFF0A0304));
    g.fillRoundedRectangle(bezel.expanded(2.0f), 6.0f);

    // Inner ruby-smoked glass window
    juce::ColourGradient glassGrad(
        juce::Colour(0xFF1A0608), bezel.getX(), bezel.getY(),
        juce::Colour(0xFF0D0304), bezel.getX(), bezel.getBottom(), false);
    g.setGradientFill(glassGrad);
    g.fillRoundedRectangle(bezel, 4.5f);

    // Subtle interior ruby glow when display is active
    if (snap_.displayRaw[0] || snap_.displayRaw[1]) {
        juce::ColourGradient glow(
            juce::Colour(0x28FF1820), bezel.getCentreX(), bezel.getCentreY(),
            juce::Colour(0x00FF1820), bezel.getX(), bezel.getY(), true);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(bezel, 4.5f);
    }

    // Two 7-segment digits driven LIVE by MC68331 0x202008 / 0x20200C!
    draw7SegDigit(g, { bezel.getX() + 14.0f, bezel.getY() + 10.0f, 32.0f, 46.0f }, snap_.displayRaw[0]);
    draw7SegDigit(g, { bezel.getX() + 58.0f, bezel.getY() + 10.0f, 32.0f, 46.0f }, snap_.displayRaw[1]);

    // Subtle smoked-glass diagonal reflection sheen
    juce::Path sheen;
    sheen.addRoundedRectangle(bezel.getX() + 2.0f, bezel.getY() + 2.0f, bezel.getWidth() - 4.0f, bezel.getHeight() * 0.34f, 3.0f);
    juce::ColourGradient sg(juce::Colour(0x1CFFFFFF), bezel.getX(), bezel.getY(),
                            juce::Colour(0x00FFFFFF), bezel.getX(), bezel.getY() + bezel.getHeight() * 0.36f, false);
    g.setGradientFill(sg);
    g.fillPath(sheen);

    // Outer beveled rim shadow/highlight
    g.setColour(juce::Colour(0xAA000000));
    g.drawRoundedRectangle(bezel.expanded(2.0f), 6.0f, 1.4f);
    g.setColour(juce::Colour(0x38FFFFFF));
    g.drawHorizontalLine(int(bezel.getBottom() + 2.0f), bezel.getX() + 3.0f, bezel.getRight() - 3.0f);
}

void NordLead1Panel::drawHardwareLed(juce::Graphics& g, juce::Point<float> c, bool lit, float r) const {
    // Machined dark-chrome LED bezel collar
    g.setColour(juce::Colour(0x90000000));
    g.fillEllipse(c.x - r - 1.5f, c.y - r - 1.0f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
    g.setColour(juce::Colour(0xFF421014));
    g.fillEllipse(c.x - r - 0.9f, c.y - r - 0.9f, (r + 0.9f) * 2.0f, (r + 0.9f) * 2.0f);

    if (lit) {
        // Multi-layer incandescent ruby-red bloom
        juce::ColourGradient halo(
            juce::Colour(0x98FF2424), c.x, c.y,
            juce::Colour(0x00FF2424), c.x + r * 3.1f, c.y, true);
        g.setGradientFill(halo);
        g.fillEllipse(c.x - r * 3.1f, c.y - r * 3.1f, r * 6.2f, r * 6.2f);

        juce::ColourGradient dome(
            juce::Colour(0xFFFFD8D4), c.x - r * 0.25f, c.y - r * 0.25f,
            juce::Colour(0xFFE01418), c.x + r, c.y + r, true);
        dome.addColour(0.45, juce::Colour(0xFFFF3632));
        g.setGradientFill(dome);
        g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    } else {
        // Dark translucent unlit ruby LED dome
        juce::ColourGradient offDome(
            juce::Colour(0xFF6B1A1E), c.x - r * 0.3f, c.y - r * 0.3f,
            juce::Colour(0xFF28080A), c.x + r, c.y + r, true);
        g.setGradientFill(offDome);
        g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        // Tiny studio lens reflection dot
        g.setColour(juce::Colour(0x45FFFFFF));
        g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.52f, r * 0.55f, r * 0.42f);
    }
}

void NordLead1Panel::drawGlyph(juce::Graphics& g, GlyphKind kind, juce::Rectangle<float> r, bool lit) const {
    juce::Path p;
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    const float my = y + h * 0.5f;
    switch (kind) {
        case GlyphKind::WaveTri:
            p.startNewSubPath(x, my);
            p.lineTo(x + w * 0.25f, y + 1.0f);
            p.lineTo(x + w * 0.75f, y + h - 1.0f);
            p.lineTo(x + w, my);
            break;
        case GlyphKind::WaveSaw:
            p.startNewSubPath(x, y + h - 1.0f);
            p.lineTo(x + w * 0.78f, y + 1.0f);
            p.lineTo(x + w * 0.78f, y + h - 1.0f);
            p.lineTo(x + w, y + h * 0.55f);
            break;
        case GlyphKind::WavePulse:
            p.startNewSubPath(x, y + h - 1.0f);
            p.lineTo(x, y + 1.0f);
            p.lineTo(x + w * 0.48f, y + 1.0f);
            p.lineTo(x + w * 0.48f, y + h - 1.0f);
            p.lineTo(x + w, y + h - 1.0f);
            p.lineTo(x + w, y + 1.0f);
            break;
        case GlyphKind::WaveSH:
            p.startNewSubPath(x, my + 2.0f);
            p.lineTo(x + w * 0.28f, my + 2.0f);
            p.lineTo(x + w * 0.28f, y + 1.5f);
            p.lineTo(x + w * 0.56f, y + 1.5f);
            p.lineTo(x + w * 0.56f, y + h - 1.5f);
            p.lineTo(x + w * 0.82f, y + h - 1.5f);
            p.lineTo(x + w * 0.82f, my - 1.0f);
            p.lineTo(x + w, my - 1.0f);
            break;
        case GlyphKind::WaveNoise:
            p.startNewSubPath(x, my);
            p.lineTo(x + w * 0.14f, y + 1.5f);
            p.lineTo(x + w * 0.28f, y + h - 2.0f);
            p.lineTo(x + w * 0.42f, y + 3.0f);
            p.lineTo(x + w * 0.56f, y + h - 1.0f);
            p.lineTo(x + w * 0.70f, y + 1.0f);
            p.lineTo(x + w * 0.85f, y + h - 2.5f);
            p.lineTo(x + w, my);
            break;
        case GlyphKind::FilterLP:
            p.startNewSubPath(x, y + 2.0f);
            p.lineTo(x + w * 0.52f, y + 2.0f);
            p.lineTo(x + w, y + h - 1.0f);
            break;
        case GlyphKind::FilterBP:
            p.startNewSubPath(x, y + h - 1.0f);
            p.lineTo(x + w * 0.5f, y + 1.5f);
            p.lineTo(x + w, y + h - 1.0f);
            break;
        case GlyphKind::FilterHP:
            p.startNewSubPath(x, y + h - 1.0f);
            p.lineTo(x + w * 0.48f, y + 2.0f);
            p.lineTo(x + w, y + 2.0f);
            break;
        default:
            return;
    }
    g.setColour(lit ? juce::Colours::white : juce::Colour(0xCCF7EAEB));
    g.strokePath(p, juce::PathStrokeType(1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void NordLead1Panel::drawNordKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const {
    const auto r = k.bounds;
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;

    // 1. Crisp radial silkscreen dial ticks around the knob
    const int numTicks = 11;
    for (int t = 0; t < numTicks; ++t) {
        float frac = float(t) / float(numTicks - 1);
        float a = (-135.0f + frac * 270.0f) * (kPi / 180.0f);
        bool major = (t == 0 || t == numTicks - 1 || (k.bipolar && t == 5));
        float r0 = rad + 3.0f;
        float r1 = rad + (major ? 7.2f : 5.2f);
        g.setColour(major ? juce::Colour(0xFFFDF8F8) : juce::Colour(0xB8F6E8E8));
        g.drawLine(c.x + std::sin(a) * r0, c.y - std::cos(a) * r0,
                   c.x + std::sin(a) * r1, c.y - std::cos(a) * r1,
                   major ? 1.55f : 1.05f);
    }

    // Optional end-stop hints positioned cleanly outside the radial tick ring
    if (k.leftHint.isNotEmpty() || k.rightHint.isNotEmpty()) {
        g.setFont(makeFont(tfCondBold_, 8.8f));
        g.setColour(juce::Colour(0xDCF6EAEA));
        if (k.leftHint.isNotEmpty())
            g.drawText(k.leftHint, int(c.x - rad - 26.0f), int(c.y + rad * 0.62f), 22, 11, juce::Justification::centredRight);
        if (k.rightHint.isNotEmpty())
            g.drawText(k.rightHint, int(c.x + rad + 4.0f), int(c.y + rad * 0.62f), 24, 11, juce::Justification::centredLeft);
    }

    // 2. Multi-layer realistic studio cast shadow onto the red powder-coat chassis
    g.setColour(juce::Colour(0x5A000000));
    g.fillEllipse(r.translated(3.0f, 5.2f).expanded(1.2f));
    g.setColour(juce::Colour(0x38000000));
    g.fillEllipse(r.translated(5.0f, 8.0f).expanded(2.0f));

    // 3. Authentic Clavia sculpted 10-flute Bakelite skirt!
    const float angleRad = (-135.0f + value * 270.0f) * (kPi / 180.0f);
    juce::Path skirt;
    const int lobes = 10;
    const int pts = lobes * 8;
    for (int i = 0; i <= pts; ++i) {
        float theta = angleRad + float(i) * (2.0f * kPi / float(pts));
        float flute = 1.0f - 0.048f * (0.5f - 0.5f * std::cos(float(lobes) * (theta - angleRad)));
        float rr = rad * flute;
        float px = c.x + std::sin(theta) * rr;
        float py = c.y - std::cos(theta) * rr;
        if (i == 0) skirt.startNewSubPath(px, py);
        else skirt.lineTo(px, py);
    }
    skirt.closeSubPath();

    juce::ColourGradient skirtGrad(
        juce::Colour(0xFF3E3A3E), c.x - rad * 0.7f, c.y - rad * 0.7f,
        juce::Colour(0xFF0E0C0E), c.x + rad * 0.8f, c.y + rad * 0.8f, false);
    g.setGradientFill(skirtGrad);
    g.fillPath(skirt);
    g.setColour(active ? juce::Colour(0xFFFF7A7E) : (hovered ? juce::Colour(0xAAFFFFFF) : juce::Colour(0x70000000)));
    g.strokePath(skirt, juce::PathStrokeType(active ? 1.5f : 1.0f));

    // 4. Inner raised beveled knob cap (satin charcoal with soft specular crown)
    const float capR = rad * 0.74f;
    juce::Rectangle<float> capRect(c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    juce::ColourGradient capGrad(
        juce::Colour(0xFF363336), c.x - capR * 0.55f, c.y - capR * 0.65f,
        juce::Colour(0xFF151315), c.x + capR * 0.65f, c.y + capR * 0.75f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(capRect);

    // Subtle metallic top-left rim sheen on cap
    juce::ColourGradient rimGrad(
        juce::Colour(0x50FFFFFF), c.x - capR, c.y - capR,
        juce::Colour(0x00FFFFFF), c.x + capR * 0.4f, c.y + capR * 0.4f, false);
    g.setGradientFill(rimGrad);
    g.drawEllipse(capRect.reduced(0.6f), 1.1f);

    // 5. Iconic crisp white recessed indicator pointer bar!
    const float pIn = capR * 0.16f;
    const float pOut = rad * 0.90f;
    float x1 = c.x + std::sin(angleRad) * pIn;
    float y1 = c.y - std::cos(angleRad) * pIn;
    float x2 = c.x + std::sin(angleRad) * pOut;
    float y2 = c.y - std::cos(angleRad) * pOut;

    // Slight dark recess outline around white indicator
    g.setColour(juce::Colour(0x90000000));
    g.drawLine(x1, y1, x2, y2, 4.2f);
    g.setColour(active ? juce::Colour(0xFFFFFFFF) : juce::Colour(0xFFF6F2F0));
    g.drawLine(x1, y1, x2, y2, 2.5f);

    // 6. Crisp white Clavia silkscreen label underneath
    g.setFont(makeFont(tfCondBold_, 11.2f));
    g.setColour(juce::Colour(0xFFFBF6F6));
    g.drawText(k.label, int(c.x - rad - 20.0f), int(r.getBottom() + 7.0f),
               int((rad + 20.0f) * 2.0f), 14, juce::Justification::centred);
}

void NordLead1Panel::drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered) const {
    auto r = b.bounds;
    // Recessed mechanical switch well
    g.setColour(juce::Colour(0x90180204));
    g.fillRoundedRectangle(r.expanded(1.4f), 4.0f);

    auto cap = down ? r.translated(0.0f, 1.0f) : r;
    juce::Colour topCol = b.accentRed
        ? (down ? juce::Colour(0xFF421014) : (hovered ? juce::Colour(0xFF6B1E22) : juce::Colour(0xFF521519)))
        : (down ? juce::Colour(0xFF1A181A) : (hovered ? juce::Colour(0xFF3A363B) : juce::Colour(0xFF282529)));
    juce::Colour botCol = b.accentRed
        ? (down ? juce::Colour(0xFF2B090C) : juce::Colour(0xFF2E0B0E))
        : (down ? juce::Colour(0xFF121012) : juce::Colour(0xFF161417));

    juce::ColourGradient grad(topCol, cap.getX(), cap.getY(), botCol, cap.getX(), cap.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(cap, 3.2f);

    // Top specular lip highlight
    if (!down) {
        g.setColour(juce::Colour(hovered ? 0x55FFFFFF : 0x2EFFFFFF));
        g.drawHorizontalLine(int(cap.getY() + 1.0f), cap.getX() + 3.0f, cap.getRight() - 3.0f);
    }

    // Crisp silkscreen rim
    g.setColour(hovered ? juce::Colour(0xD8FFFFFF) : juce::Colour(0x88E5D8D9));
    g.drawRoundedRectangle(cap, 3.2f, 0.95f);

    // Centered label
    g.setFont(makeFont(tfCondBold_, 10.8f));
    g.setColour(down ? juce::Colour(0xFFFFA8AA) : juce::Colour(0xFFF8F4F4));
    g.drawText(b.label, cap.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::drawPitchStick(juce::Graphics& g) const {
    auto r = pitchStickRect_;
    // Recessed aluminum/matte-black controller bay
    g.setColour(juce::Colour(0xFF0C0A0C));
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour(0xFF2E292D));
    g.drawRoundedRectangle(r, 7.0f, 1.2f);

    // Inner horizontal movement trough
    juce::Rectangle<float> trough(r.getX() + 12.0f, r.getY() + 26.0f, r.getWidth() - 24.0f, 92.0f);
    juce::ColourGradient trGrad(juce::Colour(0xFF060506), trough.getX(), trough.getY(),
                                juce::Colour(0xFF1A171A), trough.getX(), trough.getBottom(), false);
    g.setGradientFill(trGrad);
    g.fillRoundedRectangle(trough, 5.0f);

    // Subtle mechanical pivot plate & center notch ticks
    g.setColour(juce::Colour(0x45FFFFFF));
    g.drawVerticalLine(int(trough.getCentreX()), trough.getY() + 3.0f, trough.getY() + 11.0f);
    g.drawVerticalLine(int(trough.getCentreX()), trough.getBottom() - 11.0f, trough.getBottom() - 3.0f);
    g.setFont(makeFont(tfCondBold_, 9.5f));
    g.setColour(juce::Colour(0x80FFFFFF));
    g.drawText("-", int(trough.getX() + 4), int(trough.getY() + 2), 14, 12, juce::Justification::centredLeft);
    g.drawText("+", int(trough.getRight() - 18), int(trough.getY() + 2), 14, 12, juce::Justification::centredRight);

    // Iconic Sculpted Scandinavian Wooden Pitch Stick!
    const float bend = snap_.pitchStick; // -1 .. +1
    const float cx = trough.getCentreX() + bend * 24.0f;
    const float pw = 24.0f;
    const float ph = 74.0f;
    juce::Rectangle<float> stick(cx - pw * 0.5f, trough.getCentreY() - ph * 0.5f, pw, ph);

    // Dynamic directional cast shadow inside the slot
    g.setColour(juce::Colour(0x90000000));
    g.fillRoundedRectangle(stick.translated(3.0f - bend * 3.0f, 5.0f), 6.0f);

    // Sculpted beech/oak wood grain gradient
    juce::ColourGradient woodG(
        juce::Colour(0xFFDCAA74), stick.getX(), stick.getY(),
        juce::Colour(0xFF8B5628), stick.getRight(), stick.getBottom(), false);
    woodG.addColour(0.32, juce::Colour(0xFFC89158));
    woodG.addColour(0.68, juce::Colour(0xFFA86F3C));
    g.setGradientFill(woodG);
    g.fillRoundedRectangle(stick, 6.0f);

    // Fine vertical wood grain lines across the paddle
    g.setColour(juce::Colour(0x30582C0C));
    for (int i = 1; i < 6; ++i) {
        float gx = stick.getX() + float(i) * (pw / 6.0f);
        g.drawLine(gx, stick.getY() + 4.0f, gx, stick.getBottom() - 4.0f, 0.9f);
    }
    // Ergonomic sculpted thumb hollow highlight
    juce::ColourGradient thumb(
        juce::Colour(0x38FFF0DC), stick.getCentreX() - 4.0f, stick.getCentreY() - 12.0f,
        juce::Colour(0x00FFF0DC), stick.getCentreX() + 10.0f, stick.getCentreY() + 18.0f, true);
    g.setGradientFill(thumb);
    g.fillRoundedRectangle(stick.reduced(3.0f, 10.0f), 4.0f);

    g.setColour(juce::Colour(0x60FFE2BE));
    g.drawRoundedRectangle(stick.reduced(0.5f), 5.5f, 0.9f);

    // Label
    g.setFont(makeFont(tfCondBold_, 11.0f));
    g.setColour(juce::Colour(0xE8F6EFEF));
    g.drawText("PITCH STICK", int(r.getX()), int(r.getBottom() - 22), int(r.getWidth()), 16, juce::Justification::centred);
}

void NordLead1Panel::drawModWheel(juce::Graphics& g) const {
    auto r = modWheelRect_;
    g.setColour(juce::Colour(0xFF0C0A0C));
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour(0xFF2E292D));
    g.drawRoundedRectangle(r, 7.0f, 1.2f);

    // Deep recessed slot
    juce::Rectangle<float> slot(r.getCentreX() - 19.0f, r.getY() + 24.0f, 38.0f, 98.0f);
    g.setColour(juce::Colour(0xFF050405));
    g.fillRoundedRectangle(slot, 5.0f);

    // Draw pre-rendered speckled granite stone wheel!
    g.saveState();
    g.reduceClipRegion(slot.reduced(1.0f).toNearestInt());
    g.drawImage(stoneWheelCache_, slot.reduced(1.0f));

    // Tactile horizontal groove notch moving with modWheel (0..1)
    float ny = slot.getBottom() - 14.0f - snap_.modWheel * (slot.getHeight() - 28.0f);
    g.setColour(juce::Colour(0xBB000000));
    g.fillRoundedRectangle(slot.getX() + 3.0f, ny - 3.5f, slot.getWidth() - 6.0f, 7.0f, 2.0f);
    g.setColour(juce::Colour(0xFFDF3238)); // Crisp crimson position marker line!
    g.fillRoundedRectangle(slot.getX() + 5.0f, ny - 1.2f, slot.getWidth() - 10.0f, 2.4f, 1.0f);
    g.restoreState();

    g.setColour(juce::Colour(0xFF3E383D));
    g.drawRoundedRectangle(slot, 5.0f, 1.0f);

    g.setFont(makeFont(tfCondBold_, 11.0f));
    g.setColour(juce::Colour(0xE8F6EFEF));
    g.drawText("MOD", int(r.getX()), int(r.getBottom() - 22), int(r.getWidth()), 16, juce::Justification::centred);
}

void NordLead1Panel::drawKeybed(juce::Graphics& g) const {
    // 1. Classic studio deep crimson felt dust strip tucked under chassis lip
    juce::Rectangle<float> felt(keybedRect_.getX() - 2.0f, keybedRect_.getY() - 8.0f, keybedRect_.getWidth() + 4.0f, 9.0f);
    juce::ColourGradient fg(juce::Colour(0xFF420609), felt.getX(), felt.getY(),
                            juce::Colour(0xFF8C1016), felt.getX(), felt.getBottom(), false);
    g.setGradientFill(fg);
    g.fillRect(felt);

    // 49 keys: C2 (MIDI 36) .. C6 (MIDI 84) -> 29 white keys
    static const bool kIsBlack[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();

    auto isNoteDown = [&](int midi) -> bool {
        if (midi < 64) return (snap_.activeNotesLo & (1ULL << midi)) != 0;
        return (snap_.activeNotesHi & (1ULL << (midi - 64))) != 0;
    };

    // Pass 1: Sculpted Ivory White Keys
    int wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (kIsBlack[k % 12]) continue;
        const bool down = isNoteDown(36 + k);
        juce::Rectangle<float> kr(keybedRect_.getX() + float(wi) * ww, keybedRect_.getY(), ww - 1.2f, wh);

        // Sculpted ivory white key shading (realistic depressed mechanical shadow + ruby glow bar)
        juce::Colour topC = down ? juce::Colour(0xFFE6DED6) : juce::Colour(0xFFFDFBF6);
        juce::Colour botC = down ? juce::Colour(0xFFD6CBC2) : juce::Colour(0xFFEAE3D8);
        juce::ColourGradient kg(topC, kr.getX(), kr.getY(), botC, kr.getX(), kr.getBottom(), false);
        g.setGradientFill(kg);
        g.fillRoundedRectangle(kr, 3.0f);

        // Realistic front key lip bevel (shortens when pressed down!)
        float lipH = down ? 3.5f : 7.5f;
        juce::Rectangle<float> lip(kr.getX() + 0.5f, kr.getBottom() - lipH, kr.getWidth() - 1.0f, lipH);
        g.setColour(down ? juce::Colour(0xFFB33238) : juce::Colour(0xFFC8BFB2));
        g.fillRoundedRectangle(lip, 2.0f);

        // Top ambient shadow cast by chassis overhang (deeper when depressed!)
        juce::ColourGradient topSh(juce::Colour(down ? 0x7A000000 : 0x4E000000), kr.getX(), kr.getY(),
                                   juce::Colour(0x00000000), kr.getX(), kr.getY() + (down ? 22.0f : 14.0f), false);
        g.setGradientFill(topSh);
        g.fillRect(kr.withHeight(down ? 22.0f : 14.0f));

        // Glowing ruby-crimson active note bar near key front edge
        if (down) {
            g.setColour(juce::Colour(0x40FF1E26));
            g.fillRoundedRectangle(kr.getX() + 3.0f, kr.getBottom() - lipH - 9.0f, kr.getWidth() - 6.0f, 8.0f, 3.0f);
            g.setColour(juce::Colour(0xFFFF2830));
            g.fillRoundedRectangle(kr.getX() + 5.0f, kr.getBottom() - lipH - 6.5f, kr.getWidth() - 10.0f, 3.5f, 1.8f);
        }

        // Delicate octave label on C keys (C2..C6)
        if (k % 12 == 0) {
            int oct = 2 + k / 12;
            g.setFont(makeFont(tfMono_, 9.2f));
            g.setColour(down ? juce::Colour(0xFF7D1116) : juce::Colour(0xFF9C9388));
            g.drawText("C" + juce::String(oct), int(kr.getX()), int(kr.getBottom() - 22.0f), int(kr.getWidth()), 12, juce::Justification::centred);
        }

        g.setColour(juce::Colour(0xFF282321));
        g.drawRoundedRectangle(kr, 3.0f, 0.85f);
        wi++;
    }

    // Pass 2: Sculpted Glossy Ebony Black Keys with cast side shadows
    wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (!kIsBlack[k % 12]) { wi++; continue; }
        const bool down = isNoteDown(36 + k);
        const float bw = ww * 0.62f;
        const float bh = wh * 0.61f;
        juce::Rectangle<float> kr(keybedRect_.getX() + float(wi) * ww - bw * 0.5f, keybedRect_.getY(), bw, bh);

        // Right-side drop shadow onto white keys
        g.setColour(juce::Colour(0x50000000));
        g.fillRoundedRectangle(kr.translated(3.0f, 4.0f), 2.5f);

        // Ebony base body
        juce::ColourGradient bg(
            down ? juce::Colour(0xFF421216) : juce::Colour(0xFF282528), kr.getX(), kr.getY(),
            down ? juce::Colour(0xFF1F080A) : juce::Colour(0xFF0A090B), kr.getX(), kr.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(kr, 2.5f);

        // Sculpted raised top face
        juce::Rectangle<float> face = kr.reduced(2.6f, 0.0f).withTrimmedBottom(down ? 5.0f : 11.0f);
        juce::ColourGradient fg2(
            down ? juce::Colour(0xFF781B20) : juce::Colour(0xFF3A363B), face.getX(), face.getY(),
            down ? juce::Colour(0xFF3A0C10) : juce::Colour(0xFF181619), face.getX(), face.getBottom(), false);
        g.setGradientFill(fg2);
        g.fillRoundedRectangle(face, 1.8f);

        // Specular bevel highlight on front nose of black key
        g.setColour(down ? juce::Colour(0xFFFF464A) : juce::Colour(0x38FFFFFF));
        g.fillRect(face.getX() + 1.0f, face.getBottom() - 2.0f, face.getWidth() - 2.0f, 1.8f);
    }
}

juce::String NordLead1Panel::formatKnobValue(const KnobItem& k, float v) const {
    if (k.adcCh == nl1::NordLead1Board::ADC_OSC2_SEMI) {
        int st = int(std::lround((v - 0.5f) * 48.0f));
        return (st > 0 ? "+" : "") + juce::String(st) + " st";
    }
    if (k.adcCh == nl1::NordLead1Board::ADC_OSC2_FINE) {
        int ct = int(std::lround((v - 0.5f) * 100.0f));
        return (ct > 0 ? "+" : "") + juce::String(ct) + " ct";
    }
    if (k.bipolar) {
        int pct = int(std::lround((v - 0.5f) * 200.0f));
        return (pct > 0 ? "+" : "") + juce::String(pct) + "%";
    }
    return juce::String(int(std::lround(v * 100.0f))) + "%";
}

void NordLead1Panel::drawFloatingHud(juce::Graphics& g) const {
    int idx = (draggingKnob_ >= 0) ? draggingKnob_ : hoverKnob_;
    if (idx < 0 || idx >= int(knobs_.size())) return;
    const auto& k = knobs_[size_t(idx)];
    float v = k.defaultVal;
    if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) v = p->load();

    juce::String txt = k.label + "  :  " + formatKnobValue(k, v);
    auto font = makeFont(tfMono_, 11.5f);
    float tw = juce::GlyphArrangement::getStringWidth(font, txt) + 20.0f;
    float hx = std::clamp(k.bounds.getCentreX() - tw * 0.5f, 52.0f, float(kLogicalW) - 52.0f - tw);
    float hy = std::max(50.0f, k.bounds.getY() - 32.0f);
    juce::Rectangle<float> box(hx, hy, tw, 22.0f);

    g.setColour(juce::Colour(0xE6141013));
    g.fillRoundedRectangle(box, 4.5f);
    g.setColour(draggingKnob_ >= 0 ? juce::Colour(0xFFFF464B) : juce::Colour(0xAAFFFFFF));
    g.drawRoundedRectangle(box, 4.5f, 1.0f);
    g.setFont(font);
    g.setColour(juce::Colours::white);
    g.drawText(txt, box.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::paint(juce::Graphics& g) {
    // 1. Pre-rendered Clavia crimson powder-coated faceplate & oiled Scandinavian wood end cheeks
    g.drawImageAt(chassisCache_, 40, 44);
    g.drawImageAt(woodLeftCache_, 0, 44);
    g.drawImageAt(woodRightCache_, kLogicalW - 40, 44);

    // 2. Top bent-steel fold specular highlight & recessed chassis screws
    g.setColour(juce::Colour(0x42FF9696));
    g.fillRect(40.0f, 45.0f, float(kLogicalW - 80), 2.0f);
    g.setColour(juce::Colour(0xFF42060A));
    g.fillRect(40.0f, 483.0f, float(kLogicalW - 80), 4.0f);

    // Corner faceplate screws
    for (juce::Point<float> sp : { juce::Point<float>(50, 56), juce::Point<float>(kLogicalW - 50, 56),
                                   juce::Point<float>(50, 474), juce::Point<float>(kLogicalW - 50, 474) }) {
        g.setColour(juce::Colour(0x90000000));
        g.fillEllipse(sp.x - 4.2f, sp.y - 4.2f, 8.4f, 8.4f);
        g.setColour(juce::Colour(0xFF282426));
        g.fillEllipse(sp.x - 3.4f, sp.y - 3.4f, 6.8f, 6.8f);
        g.setColour(juce::Colour(0x55FFFFFF));
        g.drawLine(sp.x - 2.0f, sp.y - 1.5f, sp.x + 2.0f, sp.y + 1.5f, 0.9f);
    }

    // 3. Top Studio Utility Bar
    drawTopStudioBar(g);

    // 4. Iconic Clavia Silkscreen Header Identity Strip (y = 50 .. 84)
    {
        auto brandFont = makeFont(tfJostSemi_, 27.5f);
        g.setFont(brandFont);
        g.setColour(juce::Colour(0xFFFDF8F8));
        g.drawText("nord lead", 60, 49, 130, 32, juce::Justification::centredLeft);

        float textW = juce::GlyphArrangement::getStringWidth(brandFont, "nord lead");
        float badgeX = 60.0f + textW + 8.0f;

        // Signature white rounded badge "1" tucked right against "nord lead"
        juce::Rectangle<float> badge(badgeX, 55.0f, 22.0f, 22.0f);
        g.setColour(juce::Colour(0xFFFDF8F8));
        g.fillRoundedRectangle(badge, 4.0f);
        g.setFont(makeFont(tfJostSemi_, 16.5f));
        g.setColour(juce::Colour(0xFFB3171E));
        g.drawText("1", badge.toNearestInt(), juce::Justification::centred);

        g.setFont(makeFont(tfCondBold_, 12.5f));
        g.setColour(juce::Colour(0xE8FCEEEE));
        g.drawText("VIRTUAL ANALOG SYNTHESIZER", int(badgeX + 32.0f), 59, 250, 16, juce::Justification::centredLeft);

        // Right-side Stockholm hardware provenance silkscreen (pure ASCII separators!)
        g.setFont(makeFont(tfCondBold_, 11.2f));
        g.setColour(juce::Colour(0xC2FAE8E8));
        juce::String rightTag = snap_.expansion12Voice
            ? "CLAVIA STOCKHOLM 1995   |   12-VOICE EXPANSION BOARD   |   REAL v2.70 EPROM"
            : "CLAVIA STOCKHOLM 1995   |   4-VOICE STOCK HARDWARE   |   REAL v2.70 EPROM";
        g.drawText(rightTag, 880, 60, 544, 15, juce::Justification::centredRight);
    }

    // 5. Modular Hardware Section Frames (crisp authentic white Clavia silkscreen!)
    drawSectionFrame(g, { 56.0f,  88.0f, 278.0f, 386.0f }, "MASTER / PROGRAM / SLOTS");
    drawSectionFrame(g, { 346.0f, 88.0f, 288.0f, 122.0f }, "LFO 1");
    drawSectionFrame(g, { 346.0f, 218.0f, 288.0f, 122.0f }, "LFO 2 / ARPEGGIATOR");
    drawSectionFrame(g, { 346.0f, 348.0f, 288.0f, 126.0f }, "MODULATION ENVELOPE", true);
    drawSectionFrame(g, { 646.0f, 88.0f, 306.0f, 386.0f }, "OSCILLATORS 1 & 2");
    drawSectionFrame(g, { 964.0f, 88.0f, 288.0f, 386.0f }, "FILTER");
    drawSectionFrame(g, { 1264.0f, 88.0f, 160.0f, 386.0f }, "AMPLIFIER", true);

    // Internal silkscreen sub-dividers & signal-flow accents
    g.setColour(juce::Colour(0x55FFFFFF));
    // Master section dividers
    g.drawHorizontalLine(220, 66.0f, 324.0f);
    g.drawHorizontalLine(314, 66.0f, 324.0f);
    g.drawHorizontalLine(404, 66.0f, 324.0f);
    g.drawVerticalLine(208, 412.0f, 466.0f); // Clean divider between OCTAVE SHIFT and MOD WHEEL!
    // Oscillators horizontal divider between Osc 1 & Osc 2
    g.drawHorizontalLine(246, 658.0f, 940.0f);
    // Filter divider above Filter Envelope
    g.drawHorizontalLine(250, 976.0f, 1240.0f);
    g.setFont(makeFont(tfCondBold_, 10.5f));
    g.setColour(juce::Colour(0xDDFBF0F0));
    g.drawText("FILTER ENVELOPE", 978, 254, 130, 14, juce::Justification::centredLeft);
    // Mini Filter ADSR graphic right of label
    {
        juce::Path fp;
        float x0 = 1196.0f, y0 = 265.0f;
        fp.startNewSubPath(x0, y0);
        fp.lineTo(x0 + 8.0f, y0 - 9.0f);
        fp.lineTo(x0 + 17.0f, y0 - 4.5f);
        fp.lineTo(x0 + 27.0f, y0 - 4.5f);
        fp.lineTo(x0 + 36.0f, y0);
        g.strokePath(fp, juce::PathStrokeType(1.25f));
    }
    // Amplifier divider above Gain + live signal activity LED
    g.drawHorizontalLine(342, 1274.0f, 1414.0f);
    g.setColour(juce::Colour(0xDDFBF0F0));
    g.drawText("OUTPUT LEVEL", 1276, 348, 120, 14, juce::Justification::centredLeft);
    {
        float sig = std::max(snap_.peakL, snap_.peakR);
        bool activeSig = sig > 0.015f;
        bool clipSig = sig > 0.88f;
        juce::Point<float> sc(1406.0f, 355.0f);
        g.setColour(juce::Colour(0x88000000));
        g.fillEllipse(sc.x - 4.5f, sc.y - 4.5f, 9.0f, 9.0f);
        if (activeSig) {
            juce::Colour col = clipSig ? juce::Colour(0xFFFF3030) : juce::Colour(0xFF34EA7C);
            g.setColour(col.withAlpha(0.35f));
            g.fillEllipse(sc.x - 8.5f, sc.y - 8.5f, 17.0f, 17.0f);
            g.setColour(col);
        } else {
            g.setColour(juce::Colour(0xFF1F3826));
        }
        g.fillEllipse(sc.x - 3.3f, sc.y - 3.3f, 6.6f, 6.6f);
    }

    // Subtle silkscreen signal-flow arrows between sections (OSC -> FILTER -> AMP)
    auto drawArrow = [&](float x, float y) {
        juce::Path ap;
        ap.startNewSubPath(x - 4.0f, y);
        ap.lineTo(x + 4.0f, y);
        ap.lineTo(x + 1.0f, y - 3.0f);
        ap.startNewSubPath(x + 4.0f, y);
        ap.lineTo(x + 1.0f, y + 3.0f);
        g.setColour(juce::Colour(0xB8FFFFFF));
        g.strokePath(ap, juce::PathStrokeType(1.4f));
    };
    drawArrow(640.0f, 200.0f);
    drawArrow(958.0f, 166.0f);
    drawArrow(1258.0f, 166.0f);

    // 6. Recessed Ruby-Glass 2-Digit 7-Segment LED Display
    draw7SegDisplay(g, displayRect_);

    // 7. All 25 Custom Fluted Nord Knobs
    for (int i = 0; i < int(knobs_.size()); ++i) {
        float v = knobs_[size_t(i)].defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(knobs_[size_t(i)].paramId)) v = p->load();
        drawNordKnob(g, knobs_[size_t(i)], v, i == hoverKnob_, i == draggingKnob_);
    }

    // 8. All Tactile Hardware Buttons
    for (int i = 0; i < int(buttons_.size()); ++i) {
        const auto& b = buttons_[size_t(i)];
        bool down = (b.hwBit >= 0) && ((snap_.buttonMask & (1u << b.hwBit)) != 0 || heldHwBtn_ == b.hwBit);
        drawTactileButton(g, b, down, i == hoverBtn_);
    }

    // 9. All Live Firmware-Driven Chrome-Bezeled LEDs + Vector Waveform / Filter Glyphs
    g.setFont(makeFont(tfCondBold_, 9.8f));
    for (const auto& l : leds_) {
        bool lit = (l.logicalId >= 0 && l.logicalId < 49) && ((snap_.ledMask & (1ULL << l.logicalId)) != 0);
        drawHardwareLed(g, l.pos, lit, 4.1f);
        if (l.glyph != GlyphKind::None) {
            drawGlyph(g, l.glyph, { l.pos.x + 10.0f, l.pos.y - 5.5f, 19.0f, 11.0f }, lit);
        } else if (l.label.isNotEmpty()) {
            g.setColour(lit ? juce::Colours::white : juce::Colour(0xD8FAEAEA));
            if (l.labelAbove) {
                g.drawText(l.label, int(l.pos.x - 24), int(l.pos.y - 18), 48, 12, juce::Justification::centred);
            } else {
                g.drawText(l.label, int(l.pos.x + 8), int(l.pos.y - 6), 48, 12, juce::Justification::centredLeft);
            }
        }
    }

    // 10. Lower Recessed Performance Well (Pitch Stick, Stone Mod Wheel, 49-Key Velocity Keybed)
    juce::ColourGradient wellG(juce::Colour(0xFF1A1618), 40.0f, 487.0f,
                               juce::Colour(0xFF0B090A), 40.0f, float(kLogicalH), false);
    g.setGradientFill(wellG);
    g.fillRect(40.0f, 487.0f, float(kLogicalW - 80), float(kLogicalH - 487));

    // Bottom crimson chassis trim bar under keybed
    g.setColour(juce::Colour(0xFF8C1016));
    g.fillRect(40.0f, float(kLogicalH - 6), float(kLogicalW - 80), 6.0f);

    drawPitchStick(g);
    drawModWheel(g);
    drawKeybed(g);

    // 11. Floating Studio Value HUD on hover/drag
    drawFloatingHud(g);
}

int NordLead1Panel::hitTestKeybed(juce::Point<float> pt, uint8_t& outVel) const {
    if (!keybedRect_.contains(pt)) return -1;
    static const bool kIsBlack[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();
    float relY = std::clamp((pt.y - keybedRect_.getY()) / wh, 0.0f, 1.0f);
    outVel = uint8_t(std::clamp(int(std::lround(42.0f + relY * 85.0f)), 20, 127));

    int wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (!kIsBlack[k % 12]) { wi++; continue; }
        float bw = ww * 0.62f;
        float bh = wh * 0.61f;
        juce::Rectangle<float> kr(keybedRect_.getX() + float(wi) * ww - bw * 0.5f, keybedRect_.getY(), bw, bh);
        if (kr.contains(pt)) return k;
    }
    wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (kIsBlack[k % 12]) continue;
        juce::Rectangle<float> kr(keybedRect_.getX() + float(wi) * ww, keybedRect_.getY(), ww, wh);
        if (kr.contains(pt)) return k;
        wi++;
    }
    return -1;
}

void NordLead1Panel::mouseMove(const juce::MouseEvent& e) {
    auto pt = e.position;
    int nk = -1, nb = -1, nu = -1;
    for (int i = 0; i < int(knobs_.size()); ++i) {
        if (knobs_[size_t(i)].bounds.expanded(5.0f).contains(pt)) { nk = i; break; }
    }
    if (nk < 0) {
        for (int i = 0; i < int(buttons_.size()); ++i) {
            if (buttons_[size_t(i)].bounds.contains(pt)) { nb = i; break; }
        }
    }
    if (nk < 0 && nb < 0) {
        for (int i = 0; i < int(utilBtns_.size()); ++i) {
            if (utilBtns_[size_t(i)].bounds.contains(pt)) { nu = i; break; }
        }
    }
    if (nk != hoverKnob_ || nb != hoverBtn_ || nu != hoverUtil_) {
        hoverKnob_ = nk;
        hoverBtn_ = nb;
        hoverUtil_ = nu;
        setMouseCursor((nk >= 0 || nb >= 0 || nu >= 0 || pitchStickRect_.contains(pt) || modWheelRect_.contains(pt))
                       ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void NordLead1Panel::mouseExit(const juce::MouseEvent&) {
    if (hoverKnob_ != -1 || hoverBtn_ != -1 || hoverUtil_ != -1) {
        hoverKnob_ = hoverBtn_ = hoverUtil_ = -1;
        repaint();
    }
}

void NordLead1Panel::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    auto pt = e.position;

    for (const auto& ub : utilBtns_) {
        if (ub.bounds.contains(pt)) {
            if (ub.id == "load_rom") openRomChooser();
            else if (ub.id == "mode_12v") {
                if (auto* p = proc_.apvts().getParameter("expansion_12v")) {
                    p->setValueNotifyingHost(snap_.expansion12Voice ? 0.0f : 1.0f);
                }
            } else if (ub.id == "load_syx") openSysexChooser();
            else if (ub.id == "reset") proc_.uiHardReset(false);
            else if (ub.id == "scale75")  { activeScale_ = 0.75f; if (onScaleRequest) onScaleRequest(0.75f); }
            else if (ub.id == "scale100") { activeScale_ = 1.00f; if (onScaleRequest) onScaleRequest(1.00f); }
            else if (ub.id == "scale125") { activeScale_ = 1.25f; if (onScaleRequest) onScaleRequest(1.25f); }
            refreshSnapshot();
            return;
        }
    }

    for (int i = 0; i < int(knobs_.size()); ++i) {
        if (knobs_[size_t(i)].bounds.expanded(5.0f).contains(pt)) {
            draggingKnob_ = i;
            dragStartY_ = pt.y;
            dragStartVal_ = knobs_[size_t(i)].defaultVal;
            if (auto* p = proc_.apvts().getRawParameterValue(knobs_[size_t(i)].paramId)) {
                dragStartVal_ = p->load();
            }
            repaint();
            return;
        }
    }

    for (const auto& b : buttons_) {
        if (b.bounds.contains(pt)) {
            if (b.momentaryHold) {
                heldHwBtn_ = b.hwBit;
                proc_.uiPressButton(b.hwBit, true);
            } else {
                proc_.uiTapButton(b.hwBit);
            }
            repaint();
            return;
        }
    }

    if (pitchStickRect_.contains(pt)) {
        draggingPitch_ = true;
        float v = std::clamp((pt.x - pitchStickRect_.getCentreX()) / 32.0f, -1.0f, 1.0f);
        proc_.uiSetPitchStick(v);
        repaint();
        return;
    }

    if (modWheelRect_.contains(pt)) {
        draggingMod_ = true;
        float v = std::clamp((modWheelRect_.getBottom() - 34.0f - pt.y) / 76.0f, 0.0f, 1.0f);
        proc_.uiSetModWheel(v);
        repaint();
        return;
    }

    uint8_t vel = 100;
    int key = hitTestKeybed(pt, vel);
    if (key >= 0) {
        activeMouseKey_ = key;
        proc_.uiSetKeybedKey(key, true, vel);
        repaint();
    }
}

void NordLead1Panel::mouseDrag(const juce::MouseEvent& e) {
    auto pt = e.position;
    if (draggingKnob_ >= 0) {
        float sens = e.mods.isShiftDown() ? 480.0f : 165.0f;
        float nv = std::clamp(dragStartVal_ + (dragStartY_ - pt.y) / sens, 0.0f, 1.0f);
        proc_.uiSetKnobAdc(knobs_[size_t(draggingKnob_)].adcCh, nv);
        repaint();
        return;
    }
    if (draggingPitch_) {
        float v = std::clamp((pt.x - pitchStickRect_.getCentreX()) / 32.0f, -1.0f, 1.0f);
        proc_.uiSetPitchStick(v);
        repaint();
        return;
    }
    if (draggingMod_) {
        float v = std::clamp((modWheelRect_.getBottom() - 34.0f - pt.y) / 76.0f, 0.0f, 1.0f);
        proc_.uiSetModWheel(v);
        repaint();
        return;
    }
    if (activeMouseKey_ >= 0) {
        uint8_t vel = 100;
        int key = hitTestKeybed(pt, vel);
        if (key >= 0 && key != activeMouseKey_) {
            proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
            activeMouseKey_ = key;
            proc_.uiSetKeybedKey(key, true, vel);
            repaint();
        }
    }
}

void NordLead1Panel::mouseUp(const juce::MouseEvent&) {
    draggingKnob_ = -1;
    if (draggingPitch_) {
        draggingPitch_ = false;
        proc_.uiSetPitchStick(0.0f); // Authentic spring-return wooden pitch stick
    }
    draggingMod_ = false;
    if (heldHwBtn_ >= 0) {
        proc_.uiPressButton(heldHwBtn_, false);
        heldHwBtn_ = -1;
    }
    if (activeMouseKey_ >= 0) {
        proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
        activeMouseKey_ = -1;
    }
    repaint();
}

void NordLead1Panel::mouseDoubleClick(const juce::MouseEvent& e) {
    for (const auto& k : knobs_) {
        if (k.bounds.expanded(5.0f).contains(e.position)) {
            proc_.uiSetKnobAdc(k.adcCh, k.defaultVal);
            repaint();
            return;
        }
    }
}

void NordLead1Panel::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    for (const auto& k : knobs_) {
        if (k.bounds.expanded(5.0f).contains(e.position)) {
            float cur = k.defaultVal;
            if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) cur = p->load();
            float step = e.mods.isShiftDown() ? 0.01f : 0.04f;
            proc_.uiSetKnobAdc(k.adcCh, std::clamp(cur + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
            repaint();
            return;
        }
    }
}

bool NordLead1Panel::keyStateChanged(bool) {
    for (int i = 0; i < 24; ++i) {
        bool down = juce::KeyPress::isKeyCurrentlyDown(kQwertyKeys[i]);
        if (down != qwertyDown_[size_t(i)]) {
            qwertyDown_[size_t(i)] = down;
            proc_.uiSetKeybedKey(12 + i, down, 105);
        }
    }
    return true;
}

void NordLead1Panel::openRomChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Clavia Nord Lead 1 EPROM (.bin, .rom, or .zip)",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"),
        "*.bin;*.rom;*.zip");
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile()) {
                proc_.loadRomFile(f);
                refreshSnapshot();
            }
        });
}

void NordLead1Panel::openSysexChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Load Nord Lead 1 SysEx Bank / Patch (.syx)",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        "*.syx");
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile()) {
                proc_.loadSysexFile(f);
                refreshSnapshot();
            }
        });
}

} // namespace nl1ui
