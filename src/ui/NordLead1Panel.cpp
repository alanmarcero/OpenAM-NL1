#include "ui/NordLead1Panel.h"
#include "NL1Fonts.h"
#include <algorithm>
#include <cmath>

namespace nl1ui {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kCheekW = 26.0f;
constexpr float kTopBarH = 38.0f;
constexpr float kFoldLipH = 30.0f;
constexpr float kDeckBottomY = 496.0f;
constexpr int kTexScale = 2;

static constexpr int kQwertyKeys[24] = {
    'Z', 'S', 'X', 'D', 'C', 'V', 'G', 'B', 'H', 'N', 'J', 'M',
    'Q', '2', 'W', '3', 'E', 'R', '5', 'T', '6', 'Y', '7', 'U'
};

static constexpr bool kIsBlackKey[12] = {
    false, true, false, true, false, false, true, false, true, false, true, false
};

// Authentic Fatar synth-action black-key center offsets within each octave
static constexpr float kBlackOffset[12] = {
    0.0f, -0.07f, 0.0f, 0.07f, 0.0f, 0.0f, -0.09f, 0.0f, 0.0f, 0.09f, 0.0f, 0.0f
};

namespace pal {
const juce::Colour chassisRedTop    { 0xFFCE2028 };
const juce::Colour chassisRedMid    { 0xFFC01B23 };
const juce::Colour chassisRedBot    { 0xFFA1131A };
const juce::Colour chassisRedDark   { 0xFF6B0B10 };

const juce::Colour topBarTop        { 0xFF1E2025 };
const juce::Colour topBarBot        { 0xFF111317 };
const juce::Colour deckWellBg       { 0xFF15181E };
const juce::Colour slateTop         { 0xFF424B58 };
const juce::Colour slateBot         { 0xFF333B46 };
const juce::Colour slateDivider     { 0x52D8E0EC };

const juce::Colour goldHeaderTop    { 0xFFE2B463 };
const juce::Colour goldHeaderBot    { 0xFFC89643 };
const juce::Colour goldBorder       { 0xC8D8A95A };
const juce::Colour goldInkDark      { 0xFF171A20 };

const juce::Colour inkBright        { 0xFFF7F8FA };
const juce::Colour inkMuted         { 0xCCD8DFE8 };
const juce::Colour inkLip           { 0xDCFDF2F2 };

const juce::Colour rubyCore         { 0xFFFF3A3E };
const juce::Colour rubyGlow         { 0xFFFF1E24 };
const juce::Colour rubyGhost        { 0xFF2B0B0D };
const juce::Colour rubyHot          { 0xFFFFD8D6 };
} // namespace pal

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

void drawPhillipsScrew(juce::Graphics& g, juce::Point<float> center, float radius) {
    g.setColour(juce::Colour(0x96000000));
    g.fillEllipse(center.x - radius - 1.1f, center.y - radius - 0.6f, (radius + 1.1f) * 2.0f, (radius + 1.1f) * 2.0f);

    juce::ColourGradient head(
        juce::Colour(0xFF4C5058), center.x - radius * 0.6f, center.y - radius * 0.7f,
        juce::Colour(0xFF1A1C21), center.x + radius * 0.7f, center.y + radius * 0.8f, true);
    g.setGradientFill(head);
    g.fillEllipse(center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colour(0x40FFFFFF));
    g.drawEllipse(center.x - radius + 0.4f, center.y - radius + 0.4f, (radius - 0.4f) * 2.0f, (radius - 0.4f) * 2.0f, 0.7f);

    const float sl = radius * 0.54f;
    g.setColour(juce::Colour(0xCC0A0B0D));
    g.drawLine(center.x - sl, center.y - sl * 0.25f, center.x + sl, center.y + sl * 0.25f, 1.3f);
    g.drawLine(center.x + sl * 0.25f, center.y - sl, center.x - sl * 0.25f, center.y + sl, 1.3f);
}

void drawSignalArrow(juce::Graphics& g, float x, float y) {
    juce::Path ap;
    ap.startNewSubPath(x - 4.0f, y);
    ap.lineTo(x + 4.0f, y);
    ap.lineTo(x + 1.0f, y - 3.0f);
    ap.startNewSubPath(x + 4.0f, y);
    ap.lineTo(x + 1.0f, y + 3.0f);
    g.setColour(pal::goldHeaderTop.withAlpha(0.85f));
    g.strokePath(ap, juce::PathStrokeType(1.45f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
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
    // 1. Clavia Crimson Powder-Coated Bent-Steel Chassis (2x resolution for crisp Retina/125%)
    const int innerW = kLogicalW - int(kCheekW) * 2;
    const int chassisH = kLogicalH - int(kTopBarH);
    const int cw = innerW * kTexScale;
    const int ch = chassisH * kTexScale;
    chassisCache_ = juce::Image(juce::Image::ARGB, cw, ch, true);
    {
        juce::Graphics g(chassisCache_);
        juce::ColourGradient grad(
            pal::chassisRedTop, float(cw) * 0.45f, 0.0f,
            pal::chassisRedBot, float(cw) * 0.50f, float(ch), false);
        grad.addColour(0.06, pal::chassisRedTop);
        grad.addColour(0.32, pal::chassisRedMid);
        grad.addColour(0.80, juce::Colour(0xFFAA151C));
        g.setGradientFill(grad);
        g.fillAll();

        // Subtle overhead softbox specular sheen across the powder-coat metal
        juce::ColourGradient softbox(
            juce::Colour(0x22FF928A), float(cw) * 0.48f, float(ch) * 0.14f,
            juce::Colour(0x00FF928A), float(cw) * 0.48f, float(ch) * 0.85f, true);
        g.setGradientFill(softbox);
        g.fillAll();

        // Ambient occlusion where matte-black end cheeks meet the steel chassis
        const float aoW = 24.0f * float(kTexScale);
        juce::ColourGradient aoL(juce::Colour(0x64000000), 0.0f, 0.0f, juce::Colour(0x00000000), aoW, 0.0f, false);
        g.setGradientFill(aoL);
        g.fillRect(0.0f, 0.0f, aoW, float(ch));

        juce::ColourGradient aoR(juce::Colour(0x64000000), float(cw), 0.0f, juce::Colour(0x00000000), float(cw) - aoW, 0.0f, false);
        g.setGradientFill(aoR);
        g.fillRect(float(cw) - aoW, 0.0f, aoW, float(ch));
    }
    // Fine anodized powder-coat stipple using platform-independent PixelARGB
    {
        juce::Image::BitmapData bd(chassisCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < ch; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            for (int x = 0; x < cw; ++x) {
                int delta = int(hash2d(x, y, 0x51A7u) & 7u) - 3;
                uint8_t r = uint8_t(std::clamp(int(row[x].getRed()) + delta, 0, 255));
                uint8_t gr = uint8_t(std::clamp(int(row[x].getGreen()) + delta, 0, 255));
                uint8_t b = uint8_t(std::clamp(int(row[x].getBlue()) + delta, 0, 255));
                row[x].setARGB(255, r, gr, b);
            }
        }
    }

    // 2. Authentic 1995 Nord Lead 1 Matte-Black Sculpted End Cheeks (2x resolution)
    auto makeEndCheek = [](bool isRight) -> juce::Image {
        const int ww = int(kCheekW) * kTexScale;
        const int wh = kLogicalH * kTexScale;
        juce::Image img(juce::Image::ARGB, ww, wh, true);
        {
            juce::Image::BitmapData bd(img, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < wh; ++y) {
                auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
                float v = float(y) / float(wh - 1);
                for (int x = 0; x < ww; ++x) {
                    float u = float(x) / float(ww - 1);
                    float edge = isRight ? (1.0f - u) : u; // 0 = outer edge, 1 = chassis seam
                    float bevel = 0.56f + 0.50f * std::sin(std::clamp(edge, 0.0f, 1.0f) * kPi * 0.88f);
                    if (edge > 0.88f) bevel *= 0.65f; // crisp chassis seam groove
                    if (edge > 0.14f && edge < 0.28f) bevel += 0.14f; // satin outer chamfer highlight
                    bevel *= (1.06f - 0.18f * v);

                    float grain = (hash01(x, y, isRight ? 0x621u : 0x519u) - 0.5f) * 5.0f;
                    uint8_t r = uint8_t(std::clamp(31.0f * bevel + grain, 10.0f, 78.0f));
                    uint8_t gr = uint8_t(std::clamp(33.0f * bevel + grain, 11.0f, 82.0f));
                    uint8_t b = uint8_t(std::clamp(38.0f * bevel + grain, 13.0f, 90.0f));
                    row[x].setARGB(255, r, gr, b);
                }
            }
        }
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(float(kTexScale)));
        const float bx = isRight ? 14.0f : 12.0f;
        for (float by : { 104.0f, 360.0f, 616.0f }) {
            drawPhillipsScrew(g, { bx, by }, 3.8f);
        }
        return img;
    };
    cheekLeftCache_ = makeEndCheek(false);
    cheekRightCache_ = makeEndCheek(true);

    // 3. Swedish Speckled Granite Stone Mod Wheel (2x resolution, authentic cool mineral grey)
    const int sw = 38 * kTexScale;
    const int sh = 160 * kTexScale;
    stoneWheelCache_ = juce::Image(juce::Image::ARGB, sw, sh, true);
    {
        juce::Image::BitmapData bd(stoneWheelCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < sh; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            for (int x = 0; x < sw; ++x) {
                float nx = (float(x) - float(sw) * 0.5f) / (float(sw) * 0.5f);
                float sideBevel = 1.0f - 0.22f * nx * nx;
                // Subtle tactile edge sheen along outer rims of the stone wheel
                if (std::fabs(nx) > 0.78f && std::fabs(nx) < 0.92f) sideBevel += 0.08f;

                float fine = hash01(x, y, 0x777u);
                float coarse = hash01(x / 2, y / 2, 0x888u);
                float vein = hash01(x / 5, y / 4, 0x999u);

                float base = 152.0f + (coarse - 0.5f) * 38.0f + (vein - 0.5f) * 20.0f;
                if (fine > 0.84f) base += 64.0f; // pale quartz mineral fleck
                if (fine < 0.20f) base -= 72.0f; // dark biotite mineral fleck

                float lum = std::clamp(base * sideBevel, 22.0f, 242.0f);
                uint8_t r = uint8_t(std::clamp(lum * 0.98f, 0.0f, 255.0f));
                uint8_t gr = uint8_t(std::clamp(lum * 0.99f, 0.0f, 255.0f));
                uint8_t b = uint8_t(std::clamp(lum * 1.02f, 0.0f, 255.0f));
                row[x].setARGB(255, r, gr, b);
            }
        }
    }

    // 4. Sculpted Scandinavian Blonde Beechwood Pitch Stick Cap (2x resolution)
    const int pw = 32 * kTexScale;
    const int ph = 64 * kTexScale;
    pitchWoodCache_ = juce::Image(juce::Image::ARGB, pw, ph, true);
    {
        juce::Image::BitmapData bd(pitchWoodCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < ph; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            float v = float(y) / float(ph - 1);
            for (int x = 0; x < pw; ++x) {
                float u = float(x) / float(pw - 1);
                float nx = (u - 0.5f) * 2.0f;
                float ny = (v - 0.5f) * 2.0f;

                // Fine warm Scandinavian beechwood fibers & medullary ray flecks
                float warp = std::sin(v * 5.0f + u * 1.6f) * 0.65f;
                float grain = std::sin((u * 13.0f + warp) * kPi) * 0.13f
                            + std::sin((u * 38.0f + warp * 2.0f) * kPi) * 0.05f;
                float ray = (hash01(x / 2, y / 6, 0xBEEFu) - 0.5f) * 0.10f;
                float fiber = 0.56f + grain + ray;

                // 3D beveled side flanks + raised rounded crown catching overhead light
                float edgeDark = 1.0f - 0.34f * std::pow(std::fabs(nx), 2.4f) - 0.22f * std::pow(std::fabs(ny), 2.6f);
                float ridge = std::exp(-((nx + 0.18f) * (nx + 0.18f) * 4.5f)) * 0.18f;
                float topCatch = (1.0f - v) * 0.14f;
                float shade = std::clamp(edgeDark + ridge + topCatch, 0.36f, 1.24f);

                uint8_t r = uint8_t(std::clamp((198.0f + 42.0f * fiber) * shade, 52.0f, 250.0f));
                uint8_t gr = uint8_t(std::clamp((148.0f + 36.0f * fiber) * shade, 36.0f, 218.0f));
                uint8_t b = uint8_t(std::clamp((90.0f + 26.0f * fiber) * shade, 20.0f, 158.0f));
                row[x].setARGB(255, r, gr, b);
            }
        }
    }
}

void NordLead1Panel::buildLayout() {
    knobs_.clear();
    buttons_.clear();
    leds_.clear();
    utilBtns_.clear();

    topBarRect_ = { kCheekW, 0.0f, float(kLogicalW) - kCheekW * 2.0f, kTopBarH };
    scopeRect_  = { 780.0f, 5.0f, 286.0f, 28.0f };
    meterRect_  = { 1080.0f, 7.0f, 212.0f, 24.0f };

    utilBtns_.push_back({ "load_rom", "LOAD ROM",  { 404.0f, 7.0f, 84.0f,  24.0f } });
    utilBtns_.push_back({ "mode_12v", "12V EXP",   { 494.0f, 7.0f, 116.0f, 24.0f } });
    utilBtns_.push_back({ "load_syx", "LOAD .SYX", { 616.0f, 7.0f, 82.0f,  24.0f } });
    utilBtns_.push_back({ "reset",    "RESET",     { 704.0f, 7.0f, 60.0f,  24.0f } });
    utilBtns_.push_back({ "scale75",  "75%",       { 1312.0f, 7.0f, 50.0f, 24.0f } });
    utilBtns_.push_back({ "scale100", "100%",      { 1366.0f, 7.0f, 56.0f, 24.0f } });
    utilBtns_.push_back({ "scale125", "125%",      { 1426.0f, 7.0f, 56.0f, 24.0f } });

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

    // 1. MASTER / PROGRAM / SLOTS (x = 40..330, y = 79..486)
    addKnob(nl1::NordLead1Board::ADC_MASTER_LEVEL, "MASTER LEVEL", 104.0f, 150.0f, 50.0f, false, 0.92f, "0", "10");
    displayRect_ = { 176.0f, 110.0f, 132.0f, 62.0f };
    addBtn(OpenAmNl1Processor::BTN_PROG_DOWN, "DOWN", 176.0f, 180.0f, 62.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_PROG_UP,   "UP",   246.0f, 180.0f, 62.0f, 22.0f);

    const char* slotNames[4] = { "SLOT A", "SLOT B", "SLOT C", "SLOT D" };
    for (int i = 0; i < 4; ++i) {
        float sx = 53.0f + float(i) * 68.0f;
        addLed(16 + i, "", sx + 30.0f, 225.0f);
        addBtn(OpenAmNl1Processor::BTN_SLOT_A + i, slotNames[i], sx, 235.0f, 60.0f, 22.0f);
    }

    addLed(2, "", 151.0f, 270.0f);
    addLed(1, "", 287.0f, 270.0f);
    addBtn(OpenAmNl1Processor::BTN_SHIFT,   "SHIFT",  53.0f,  280.0f, 60.0f, 22.0f, "", true,  true);
    addBtn(OpenAmNl1Processor::BTN_MANUAL,  "MANUAL", 121.0f, 280.0f, 60.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_STORE,   "STORE",  189.0f, 280.0f, 60.0f, 22.0f, "", false, true);
    addBtn(OpenAmNl1Processor::BTN_SPECIAL, "MORPH",  257.0f, 280.0f, 60.0f, 22.0f);

    addLed(23, "POLY",   60.0f, 329.0f);
    addLed(22, "LEGATO", 60.0f, 344.0f);
    addLed(21, "MONO",   60.0f, 359.0f);
    addBtn(OpenAmNl1Processor::BTN_VOICE_MODE, "MODE", 53.0f, 374.0f, 64.0f, 22.0f);

    addLed(20, "UNISON", 155.0f, 354.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_UNISON, "UNISON", 125.0f, 374.0f, 60.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_PORTAMENTO, "PORTA", 222.0f, 352.0f, 40.0f, false, 0.0f);
    addLed(24, "AUTO", 289.0f, 354.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_PORTA_AUTO, "AUTO", 261.0f, 374.0f, 56.0f, 22.0f);

    const char* octLabels[5] = { "-2", "-1", "0", "+1", "+2" };
    for (int i = 0; i < 5; ++i) {
        addLed(25 + i, octLabels[i], 66.0f + float(i) * 27.0f, 440.0f, GlyphKind::None, true);
    }
    addBtn(OpenAmNl1Processor::BTN_OCT_DOWN, "OCT -", 53.0f,  454.0f, 64.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_OCT_UP,   "OCT +", 123.0f, 454.0f, 64.0f, 22.0f);

    const char* mwLabels[4] = { "FLT", "O2", "FM", "L1" };
    for (int i = 0; i < 4; ++i) {
        addLed(30 + i, mwLabels[i], 219.0f + float(i) * 28.0f, 440.0f, GlyphKind::None, true);
    }
    addBtn(OpenAmNl1Processor::BTN_MOD_WHEEL_DEST, "MOD WHEEL", 207.0f, 454.0f, 110.0f, 22.0f);

    // 2. LFO 1 / LFO 2 ARPEGGIATOR / MODULATION ENVELOPE (x = 342..642)
    addKnob(nl1::NordLead1Board::ADC_LFO1_RATE, "RATE",   388.0f, 150.0f, 46.0f, false, 0.38f);
    addKnob(nl1::NordLead1Board::ADC_LFO1_AMT,  "AMOUNT", 458.0f, 150.0f, 46.0f, false, 0.00f);
    addLed(34, "", 518.0f, 118.0f, GlyphKind::WaveTri);
    addLed(35, "", 518.0f, 136.0f, GlyphKind::WaveSaw);
    addLed(36, "", 518.0f, 154.0f, GlyphKind::WaveSH);
    addBtn(OpenAmNl1Processor::BTN_LFO1_WAVE, "WAVE", 504.0f, 174.0f, 56.0f, 22.0f);

    addLed(38, "1+2",  577.0f, 114.0f);
    addLed(39, "OSC2", 577.0f, 128.0f);
    addLed(40, "FILT", 577.0f, 142.0f);
    addLed(41, "PW",   577.0f, 156.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO1_DEST, "DEST", 570.0f, 174.0f, 60.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_LFO2_RATE, "RATE",      388.0f, 288.0f, 46.0f, false, 0.45f);
    addKnob(nl1::NordLead1Board::ADC_LFO2_AMT,  "RANGE/AMT", 466.0f, 288.0f, 46.0f, false, 0.00f);
    addLed(10, "UP",    540.0f, 252.0f);
    addLed(11, "DOWN",  540.0f, 266.0f);
    addLed(12, "UP/DN", 540.0f, 280.0f);
    addLed(13, "RAND",  540.0f, 294.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO2_ARP_MODE, "ARP / LFO 2", 526.0f, 312.0f, 104.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_ATK, "ATTACK", 380.0f, 428.0f, 44.0f, false, 0.05f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_DEC, "DECAY",  444.0f, 428.0f, 44.0f, false, 0.35f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_AMT, "AMOUNT", 512.0f, 428.0f, 44.0f, true,  0.50f, "-", "+");
    addLed(14, "OSC 2", 574.0f, 404.0f);
    addLed(15, "FM",    574.0f, 424.0f);
    addBtn(OpenAmNl1Processor::BTN_MOD_ENV_DEST, "DEST", 566.0f, 450.0f, 64.0f, 22.0f);

    // 3. OSCILLATORS 1 & 2 (x = 654..968, y = 79..486)
    addLed(3, "", 687.0f, 128.0f, GlyphKind::WaveTri);
    addLed(4, "", 687.0f, 150.0f, GlyphKind::WaveSaw);
    addLed(5, "", 687.0f, 172.0f, GlyphKind::WavePulse);
    addBtn(OpenAmNl1Processor::BTN_OSC1_WAVE, "OSC 1", 670.0f, 198.0f, 64.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_FM_AMT,  "FM AMT",  778.0f, 162.0f, 48.0f, false, 0.00f);
    addKnob(nl1::NordLead1Board::ADC_OSC_PW,  "P.WIDTH", 850.0f, 162.0f, 48.0f, false, 0.50f);
    addKnob(nl1::NordLead1Board::ADC_OSC_MIX, "OSC MIX", 922.0f, 162.0f, 48.0f, true,  0.50f, "1", "2");

    addLed(6, "", 687.0f, 274.0f, GlyphKind::WaveTri);
    addLed(7, "", 687.0f, 296.0f, GlyphKind::WaveSaw);
    addLed(8, "", 687.0f, 318.0f, GlyphKind::WavePulse);
    addLed(9, "", 687.0f, 340.0f, GlyphKind::WaveNoise);
    addBtn(OpenAmNl1Processor::BTN_OSC2_WAVE, "OSC 2", 670.0f, 368.0f, 64.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_OSC2_SEMI, "SEMITONES", 798.0f, 316.0f, 54.0f, true, 0.50f, "-24", "+24");
    addKnob(nl1::NordLead1Board::ADC_OSC2_FINE, "FINE TUNE", 902.0f, 316.0f, 54.0f, true, 0.50f, "-50", "+50");

    addLed(43, "SYNC",      798.0f, 428.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_OSC_SYNC, "SYNC", 758.0f, 444.0f, 80.0f, 24.0f);
    addLed(42, "KBD TRACK", 902.0f, 428.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_OSC2_KBD_TRACK, "KBD TRK", 862.0f, 444.0f, 80.0f, 24.0f);

    // 4. FILTER & FILTER ENVELOPE (x = 980..1278, y = 79..486)
    addLed(44, "", 1007.0f, 128.0f, GlyphKind::FilterLP);
    addLed(45, "", 1007.0f, 150.0f, GlyphKind::FilterBP);
    addLed(46, "", 1007.0f, 172.0f, GlyphKind::FilterHP);
    addBtn(OpenAmNl1Processor::BTN_FILTER_MODE, "MODE", 994.0f, 198.0f, 56.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_FILT_FREQ,    "FREQUENCY", 1100.0f, 162.0f, 54.0f, false, 0.78f);
    addKnob(nl1::NordLead1Board::ADC_FILT_RES,     "RESONANCE", 1174.0f, 162.0f, 46.0f, false, 0.12f);
    addKnob(nl1::NordLead1Board::ADC_FILT_ENV_AMT, "ENV AMT",   1240.0f, 162.0f, 46.0f, false, 0.45f);

    addKnob(nl1::NordLead1Board::ADC_FILT_ATK, "ATTACK",  1022.0f, 324.0f, 44.0f, false, 0.04f);
    addKnob(nl1::NordLead1Board::ADC_FILT_DEC, "DECAY",   1094.0f, 324.0f, 44.0f, false, 0.42f);
    addKnob(nl1::NordLead1Board::ADC_FILT_SUS, "SUSTAIN", 1166.0f, 324.0f, 44.0f, false, 0.55f);
    addKnob(nl1::NordLead1Board::ADC_FILT_REL, "RELEASE", 1238.0f, 324.0f, 44.0f, false, 0.35f);

    addLed(48, "KBD TRACK", 1064.0f, 428.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_FILTER_KBD, "KBD TRK",  1018.0f, 444.0f, 92.0f, 24.0f);
    addLed(47, "VELOCITY",  1194.0f, 428.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_FILTER_VEL, "VELOCITY", 1148.0f, 444.0f, 92.0f, 24.0f);

    // 5. AMPLIFIER (x = 1290..1480, y = 79..380) — lower-right exposes red steel brand plate
    addKnob(nl1::NordLead1Board::ADC_AMP_ATK, "ATTACK",  1342.0f, 148.0f, 46.0f, false, 0.02f);
    addKnob(nl1::NordLead1Board::ADC_AMP_DEC, "DECAY",   1428.0f, 148.0f, 46.0f, false, 0.48f);
    addKnob(nl1::NordLead1Board::ADC_AMP_SUS, "SUSTAIN", 1342.0f, 234.0f, 46.0f, false, 0.82f);
    addKnob(nl1::NordLead1Board::ADC_AMP_REL, "RELEASE", 1428.0f, 234.0f, 46.0f, false, 0.32f);
    addKnob(nl1::NordLead1Board::ADC_GAIN,    "GAIN",    1385.0f, 330.0f, 48.0f, false, 0.86f, "0", "10");

    // 6. LOWER PERFORMANCE DECK: Pitch Stick, Stone Mod Wheel, 49-Key Velocity Keybed
    controllerBayRect_ = { 40.0f,  514.0f, 224.0f, 182.0f };
    pitchStickRect_    = { 50.0f,  524.0f, 120.0f, 162.0f };
    modWheelRect_      = { 178.0f, 524.0f, 76.0f,  162.0f };
    keybedRect_        = { 280.0f, 516.0f, 1202.0f, 180.0f };
}

void NordLead1Panel::timerCallback() {
    refreshSnapshot();
}

void NordLead1Panel::refreshSnapshot() {
    if (previewOverride_.has_value()) {
        snap_ = *previewOverride_;
        repaint();
        return;
    }
    snap_ = proc_.getUiSnapshot();
    repaint();
}

void NordLead1Panel::setDisplayedScale(float scale) {
    if (std::fabs(activeScale_ - scale) < 0.01f) return;
    activeScale_ = scale;
    repaint();
}

void NordLead1Panel::setPreviewSnapshot(const OpenAmNl1Processor::UiSnapshot& previewSnap) {
    previewOverride_ = previewSnap;
    snap_ = previewSnap;
    repaint();
}

void NordLead1Panel::drawTopStudioBar(juce::Graphics& g) const {
    juce::ColourGradient barGrad(
        pal::topBarTop, topBarRect_.getX(), topBarRect_.getY(),
        pal::topBarBot, topBarRect_.getX(), topBarRect_.getBottom(), false);
    g.setGradientFill(barGrad);
    g.fillRect(topBarRect_);

    g.setColour(juce::Colour(0x28FFFFFF));
    g.fillRect(topBarRect_.getX(), topBarRect_.getY(), topBarRect_.getWidth(), 1.0f);
    g.setColour(juce::Colour(0xFF090A0D));
    g.fillRect(topBarRect_.getX(), topBarRect_.getBottom() - 1.5f, topBarRect_.getWidth(), 1.5f);

    g.setFont(makeFont(tfMichroma_, 14.5f));
    g.setColour(pal::inkBright);
    g.drawText("OpenAM-NL1", 40, 6, 134, 26, juce::Justification::centredLeft);

    // Hardware silicon status readout pill
    const juce::Rectangle<float> pill(180.0f, 7.0f, 212.0f, 24.0f);
    g.setColour(juce::Colour(0xFF090A0E));
    g.fillRoundedRectangle(pill, 4.0f);
    g.setColour(juce::Colour(0xFF2D313B));
    g.drawRoundedRectangle(pill, 4.0f, 1.0f);

    const juce::Colour dotCol = snap_.romLoaded ? juce::Colour(0xFF39E67B) : juce::Colour(0xFFFF464A);
    g.setColour(dotCol.withAlpha(0.28f));
    g.fillEllipse(pill.getX() + 6.0f, pill.getCentreY() - 5.5f, 11.0f, 11.0f);
    g.setColour(dotCol);
    g.fillEllipse(pill.getX() + 8.5f, pill.getCentreY() - 3.0f, 6.0f, 6.0f);

    g.setFont(makeFont(tfMono_, 10.8f));
    g.setColour(snap_.romLoaded ? juce::Colour(0xFFD6E6DC) : juce::Colour(0xFFFF989A));
    juce::String hwInfo = "NO ROM - CLICK LOAD ROM";
    if (snap_.romLoaded) {
        hwInfo = snap_.expansion12Voice ? "68331 + 3x56002 | 12V | 98k" : "68331 + 1x56002 | 4V | 98k";
    }
    g.drawText(hwInfo, pill.withTrimmedLeft(20.0f).toNearestInt(), juce::Justification::centredLeft);

    for (int i = 0; i < int(utilBtns_.size()); ++i) {
        const auto& ub = utilBtns_[size_t(i)];
        const bool hov = (i == hoverUtil_);
        const bool isActiveScale = (ub.id == "scale75" && std::fabs(activeScale_ - 0.75f) < 0.05f)
                                || (ub.id == "scale100" && std::fabs(activeScale_ - 1.00f) < 0.05f)
                                || (ub.id == "scale125" && std::fabs(activeScale_ - 1.25f) < 0.05f);
        const bool isMode = (ub.id == "mode_12v");

        juce::Colour topC(0xFF282C33);
        juce::Colour botC(0xFF1B1E23);
        juce::Colour borderC(0xFF454B56);
        if (hov) {
            topC = juce::Colour(0xFF393E47);
            botC = juce::Colour(0xFF262930);
            borderC = juce::Colour(0xFF848D9B);
        }
        if (isActiveScale) {
            topC = juce::Colour(0xFFC42028);
            botC = juce::Colour(0xFF831117);
            borderC = juce::Colour(0xFFFF757B);
        }

        juce::ColourGradient bg(topC, ub.bounds.getX(), ub.bounds.getY(),
                                botC, ub.bounds.getX(), ub.bounds.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(ub.bounds, 3.8f);
        g.setColour(borderC);
        g.drawRoundedRectangle(ub.bounds, 3.8f, 0.95f);

        juce::String lbl = ub.label;
        if (isMode) {
            lbl = snap_.expansion12Voice ? "12V EXPANSION" : "4V STOCK";
            const juce::Colour mDot = snap_.expansion12Voice ? juce::Colour(0xFFFF3A3E) : juce::Colour(0xFFFFB830);
            g.setColour(mDot.withAlpha(0.32f));
            g.fillEllipse(ub.bounds.getX() + 5.0f, ub.bounds.getCentreY() - 5.0f, 10.0f, 10.0f);
            g.setColour(mDot);
            g.fillEllipse(ub.bounds.getX() + 7.2f, ub.bounds.getCentreY() - 2.8f, 5.6f, 5.6f);
        }
        g.setFont(makeFont(tfSemiBold_, 10.8f));
        g.setColour(pal::inkBright);
        const auto textRect = isMode ? ub.bounds.withTrimmedLeft(14.0f) : ub.bounds;
        g.drawText(lbl, textRect.toNearestInt(), juce::Justification::centred);
    }

    // Recessed glass ruby-phosphor oscilloscope
    g.setColour(juce::Colour(0xFF070608));
    g.fillRoundedRectangle(scopeRect_, 4.0f);
    g.setColour(juce::Colour(0x1BFFFFFF));
    g.drawHorizontalLine(int(scopeRect_.getCentreY()), scopeRect_.getX() + 2.0f, scopeRect_.getRight() - 2.0f);
    for (int gx = 1; gx < 8; ++gx) {
        float x = scopeRect_.getX() + scopeRect_.getWidth() * float(gx) / 8.0f;
        g.drawVerticalLine(int(x), scopeRect_.getY() + 3.0f, scopeRect_.getBottom() - 3.0f);
    }

    juce::Path wave;
    const float midY = scopeRect_.getCentreY();
    const float ampY = scopeRect_.getHeight() * 0.42f;
    for (int i = 0; i < OpenAmNl1Processor::kScopeSize; ++i) {
        float x = scopeRect_.getX() + 3.0f
                + (scopeRect_.getWidth() - 6.0f) * float(i) / float(OpenAmNl1Processor::kScopeSize - 1);
        float y = midY - std::clamp(snap_.scopeL[size_t(i)], -1.0f, 1.0f) * ampY;
        if (i == 0) {
            wave.startNewSubPath(x, y);
            continue;
        }
        wave.lineTo(x, y);
    }
    g.setColour(juce::Colour(0x52FF2026));
    g.strokePath(wave, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xFFFF4A4E));
    g.strokePath(wave, juce::PathStrokeType(1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0x88FFD8D8));
    g.strokePath(wave, juce::PathStrokeType(0.65f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour(juce::Colour(0x16FFFFFF));
    g.fillRoundedRectangle(scopeRect_.withHeight(scopeRect_.getHeight() * 0.36f).reduced(1.5f, 1.0f), 2.5f);
    g.setColour(juce::Colour(0xFF424652));
    g.drawRoundedRectangle(scopeRect_, 4.0f, 1.0f);

    // Segmented stereo peak meters
    auto drawSegMeter = [&](float y, float val, const char* ch) {
        g.setFont(makeFont(tfMono_, 9.2f));
        g.setColour(juce::Colour(0xFF9EA4B0));
        g.drawText(ch, int(meterRect_.getX()), int(y - 1.0f), 12, 10, juce::Justification::centredLeft);

        const int segs = 26;
        const float sx = meterRect_.getX() + 14.0f;
        const float sw = (meterRect_.getWidth() - 14.0f) / float(segs);
        const int litCount = int(std::lround(std::clamp(val, 0.0f, 1.0f) * float(segs)));
        for (int s = 0; s < segs; ++s) {
            const bool on = (s < litCount);
            juce::Colour col(0xFF2FE47E);
            if (s >= 18) col = juce::Colour(0xFFFFB830);
            if (s >= 23) col = juce::Colour(0xFFFF2C32);
            g.setColour(on ? col : col.withAlpha(0.14f));
            g.fillRoundedRectangle(sx + float(s) * sw, y, sw - 2.0f, 8.0f, 1.4f);
        }
    };
    drawSegMeter(meterRect_.getY() + 2.0f,  snap_.peakL, "L");
    drawSegMeter(meterRect_.getY() + 14.0f, snap_.peakR, "R");
}

void NordLead1Panel::drawTopFoldLip(juce::Graphics& g) const {
    const float lipY = kTopBarH;
    const float lipX = kCheekW;
    const float lipW = float(kLogicalW) - kCheekW * 2.0f;

    // Bent-steel upper bevel highlight and crease shadow
    juce::ColourGradient foldG(
        juce::Colour(0x36FFB0A8), lipX, lipY,
        juce::Colour(0x00FFB0A8), lipX, lipY + 9.0f, false);
    g.setGradientFill(foldG);
    g.fillRect(lipX, lipY, lipW, 9.0f);

    g.setColour(juce::Colour(0x52FF9C96));
    g.fillRect(lipX, lipY + 0.5f, lipW, 1.2f);

    // Subtle sheet-metal crease separating folded top lip from front face
    g.setColour(juce::Colour(0x58240204));
    g.fillRect(lipX, lipY + kFoldLipH - 1.5f, lipW, 1.5f);
    g.setColour(juce::Colour(0x28FFA49E));
    g.fillRect(lipX, lipY + kFoldLipH, lipW, 1.0f);

    for (float sx : { 174.0f, 760.0f, 1346.0f }) {
        drawPhillipsScrew(g, { sx, lipY + 8.5f }, 4.0f);
    }

    // Authentic Nord Lead 1 rear-panel jack legends with tiny alignment ticks
    struct JackMark { float x; const char* text; };
    static constexpr JackMark kJacks[] = {
        { 98.0f,  "PHONES" },
        { 258.0f, "OUT L / MONO" },
        { 368.0f, "OUT R" },
        { 518.0f, "MIDI IN" },
        { 612.0f, "MIDI OUT" },
        { 864.0f, "CTRL PEDAL" },
        { 972.0f, "SUSTAIN" },
        { 1152.0f, "PCMCIA" },
        { 1430.0f, "POWER" }
    };

    g.setFont(makeFont(tfCondBold_, 9.4f));
    for (const auto& j : kJacks) {
        g.setColour(juce::Colour(0x88FFF0F0));
        g.drawVerticalLine(int(j.x), lipY + 9.5f, lipY + 13.5f);
        g.setColour(pal::inkLip);
        g.drawText(j.text, int(j.x - 44.0f), int(lipY + 15.0f), 88, 11, juce::Justification::centred);
    }
}

void NordLead1Panel::drawControlDeckWell(juce::Graphics& g) const {
    // L-shaped recessed matte-charcoal bezel wrapping the 5 slate modules while leaving
    // the lower-right Clavia crimson metal corner open for the iconic brand wordmark
    const float r = 7.0f;
    const float x0 = 33.0f;
    const float y0 = 72.0f;
    const float x1 = 1487.0f;
    const float yStep = 387.0f;
    const float xStep = 1285.0f;
    const float y1 = 493.0f;

    juce::Path well;
    well.startNewSubPath(x0 + r, y0);
    well.lineTo(x1 - r, y0);
    well.quadraticTo(x1, y0, x1, y0 + r);
    well.lineTo(x1, yStep - r);
    well.quadraticTo(x1, yStep, x1 - r, yStep);
    well.lineTo(xStep + r, yStep);
    well.quadraticTo(xStep, yStep, xStep, yStep + r);
    well.lineTo(xStep, y1 - r);
    well.quadraticTo(xStep, y1, xStep - r, y1);
    well.lineTo(x0 + r, y1);
    well.quadraticTo(x0, y1, x0, y1 - r);
    well.lineTo(x0, y0 + r);
    well.quadraticTo(x0, y0, x0 + r, y0);
    well.closeSubPath();

    // Subtle rim bevel stamped into the crimson steel
    g.setColour(juce::Colour(0x36FFA8A4));
    g.strokePath(well, juce::PathStrokeType(2.2f), juce::AffineTransform::translation(0.0f, 1.0f));
    g.setColour(pal::deckWellBg);
    g.fillPath(well);
    g.setColour(juce::Colour(0xA8050608));
    g.strokePath(well, juce::PathStrokeType(1.4f));
}

void NordLead1Panel::drawSectionFrame(juce::Graphics& g, juce::Rectangle<float> r,
                                      const juce::String& title, bool drawAdsrIcon) const {
    juce::ColourGradient plateGrad(
        pal::slateTop, r.getX(), r.getY(),
        pal::slateBot, r.getX(), r.getBottom(), false);
    g.setGradientFill(plateGrad);
    g.fillRoundedRectangle(r, 5.0f);

    // Subtle inner top-to-bottom depth shadow under header
    juce::ColourGradient subSh(
        juce::Colour(0x28000000), r.getX(), r.getY() + 21.0f,
        juce::Colour(0x00000000), r.getX(), r.getY() + 33.0f, false);
    g.setGradientFill(subSh);
    g.fillRect(r.getX() + 1.0f, r.getY() + 21.0f, r.getWidth() - 2.0f, 12.0f);

    // Warm brushed-gold Clavia section header strip
    const juce::Rectangle<float> hdr(r.getX(), r.getY(), r.getWidth(), 21.0f);
    juce::Path hp;
    hp.addRoundedRectangle(hdr.getX(), hdr.getY(), hdr.getWidth(), hdr.getHeight(), 5.0f, 5.0f, true, true, false, false);
    juce::ColourGradient hdrGrad(
        pal::goldHeaderTop, hdr.getX(), hdr.getY(),
        pal::goldHeaderBot, hdr.getX(), hdr.getBottom(), false);
    g.setGradientFill(hdrGrad);
    g.fillPath(hp);

    // Subtle specular hairline on top of header bar
    g.setColour(juce::Colour(0x45FFF2D0));
    g.drawHorizontalLine(int(hdr.getY() + 1.0f), hdr.getX() + 4.0f, hdr.getRight() - 4.0f);

    g.setFont(makeFont(tfCondBold_, 12.6f));
    g.setColour(pal::goldInkDark);
    g.drawText(title, hdr.reduced(9.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft);

    if (drawAdsrIcon) {
        const float ex = hdr.getRight() - 40.0f;
        const float ey = hdr.getBottom() - 5.0f;
        juce::Path env;
        env.startNewSubPath(ex, ey);
        env.lineTo(ex + 7.5f, ey - 10.0f);
        env.lineTo(ex + 15.5f, ey - 5.2f);
        env.lineTo(ex + 24.5f, ey - 5.2f);
        env.lineTo(ex + 32.0f, ey);
        g.setColour(pal::goldInkDark);
        g.strokePath(env, juce::PathStrokeType(1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }

    // Crisp hairline gold border framing the slate module plate
    g.setColour(pal::goldBorder);
    g.drawRoundedRectangle(r, 5.0f, 1.15f);
}

void NordLead1Panel::drawBrandCorner(juce::Graphics& g) const {
    const juce::Rectangle<float> area(1292.0f, 396.0f, 190.0f, 92.0f);

    auto brandFont = makeFont(tfJostSemi_, 28.0f);
    g.setFont(brandFont);
    g.setColour(juce::Colour(0x52380408));
    g.drawText("OpenAM-NL1", area.withHeight(36.0f).translated(0.0f, 1.5f).toNearestInt(), juce::Justification::centred);
    g.setColour(pal::inkBright);
    g.drawText("OpenAM-NL1", area.withHeight(36.0f).toNearestInt(), juce::Justification::centred);

    g.setColour(juce::Colour(0xD8FDF2F2));
    g.fillRect(area.getX() + 8.0f, area.getY() + 42.0f, area.getWidth() - 16.0f, 1.5f);

    g.setFont(makeFont(tfCondBold_, 11.8f));
    g.setColour(juce::Colour(0xF6FFF6F6));
    g.drawText("VIRTUAL ANALOG SYNTHESIZER",
               int(area.getX()), int(area.getY() + 49.0f), int(area.getWidth()), 16,
               juce::Justification::centred);

    g.setFont(makeFont(tfMono_, 9.5f));
    g.setColour(juce::Colour(0xC8FCE6E6));
    const juce::String hwTag = snap_.expansion12Voice ? "12-VOICE EXPANSION | v2.70" : "4-VOICE STOCK | v2.70";
    g.drawText(hwTag, int(area.getX()), int(area.getY() + 69.0f), int(area.getWidth()), 14,
               juce::Justification::centred);
}

void NordLead1Panel::draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask) const {
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    const float t = std::max(3.6f, w * 0.165f);
    const float skew = 2.5f;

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
    const juce::Path segs[7] = {
        makeHSeg(y, w),
        makeVSeg(x + w - t, y + t * 0.45f, mid),
        makeVSeg(x + w - t, mid, y + h - t * 0.45f),
        makeHSeg(y + h - t, w),
        makeVSeg(x, mid, y + h - t * 0.45f),
        makeVSeg(x, y + t * 0.45f, mid),
        makeHSeg(mid - t * 0.5f, w)
    };
    static constexpr uint8_t kBits[7] = { 0x80u, 0x40u, 0x20u, 0x10u, 0x08u, 0x04u, 0x02u };

    for (int i = 0; i < 7; ++i) {
        if ((mask & kBits[i]) == 0) {
            g.setColour(pal::rubyGhost);
            g.fillPath(segs[i]);
        }
    }
    for (int i = 0; i < 7; ++i) {
        if ((mask & kBits[i]) == 0) continue;
        g.setColour(juce::Colour(0x38FF1A1E));
        g.strokePath(segs[i], juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0x8AFF282C));
        g.strokePath(segs[i], juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(pal::rubyCore);
        g.fillPath(segs[i]);
        g.setColour(juce::Colour(0x58FFDADA));
        g.strokePath(segs[i], juce::PathStrokeType(0.55f));
    }

    const bool dp = (mask & 0x01u) != 0;
    const float dpx = x + w + 3.0f;
    const float dpy = y + h - t;
    if (dp) {
        g.setColour(juce::Colour(0x55FF1E22));
        g.fillEllipse(dpx - 3.5f, dpy - 3.5f, t + 7.0f, t + 7.0f);
        g.setColour(pal::rubyCore);
        g.fillEllipse(dpx, dpy, t, t);
        return;
    }
    g.setColour(pal::rubyGhost);
    g.fillEllipse(dpx, dpy, t, t);
}

void NordLead1Panel::draw7SegDisplay(juce::Graphics& g, juce::Rectangle<float> bezel) const {
    g.setColour(juce::Colour(0xFF0A0B0F));
    g.fillRoundedRectangle(bezel.expanded(2.5f), 5.5f);

    juce::ColourGradient glassGrad(
        juce::Colour(0xFF1A0709), bezel.getX(), bezel.getY(),
        juce::Colour(0xFF0C0305), bezel.getX(), bezel.getBottom(), false);
    g.setGradientFill(glassGrad);
    g.fillRoundedRectangle(bezel, 4.0f);

    if (snap_.displayRaw[0] || snap_.displayRaw[1]) {
        juce::ColourGradient glow(
            juce::Colour(0x2EFF1820), bezel.getCentreX(), bezel.getCentreY(),
            juce::Colour(0x00FF1820), bezel.getX(), bezel.getY(), true);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(bezel, 4.0f);
    }

    // Center the two 7-seg digits generously inside the wider 132px display window
    draw7SegDigit(g, { bezel.getX() + 24.0f, bezel.getY() + 9.0f, 34.0f, 44.0f }, snap_.displayRaw[0]);
    draw7SegDigit(g, { bezel.getX() + 72.0f, bezel.getY() + 9.0f, 34.0f, 44.0f }, snap_.displayRaw[1]);

    juce::Path sheen;
    sheen.addRoundedRectangle(bezel.getX() + 2.0f, bezel.getY() + 2.0f,
                              bezel.getWidth() - 4.0f, bezel.getHeight() * 0.34f, 2.5f);
    juce::ColourGradient sg(juce::Colour(0x18FFFFFF), bezel.getX(), bezel.getY(),
                            juce::Colour(0x00FFFFFF), bezel.getX(), bezel.getY() + bezel.getHeight() * 0.36f, false);
    g.setGradientFill(sg);
    g.fillPath(sheen);

    g.setColour(juce::Colour(0xB4000000));
    g.drawRoundedRectangle(bezel.expanded(2.5f), 5.5f, 1.3f);
    g.setColour(juce::Colour(0x36FFFFFF));
    g.drawHorizontalLine(int(bezel.getBottom() + 2.5f), bezel.getX() + 4.0f, bezel.getRight() - 4.0f);
}

void NordLead1Panel::drawHardwareLed(juce::Graphics& g, juce::Point<float> c, bool lit, float r) const {
    g.setColour(juce::Colour(0xA0000000));
    g.fillEllipse(c.x - r - 1.5f, c.y - r - 1.0f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
    g.setColour(juce::Colour(0xFF20242C));
    g.fillEllipse(c.x - r - 0.9f, c.y - r - 0.9f, (r + 0.9f) * 2.0f, (r + 0.9f) * 2.0f);

    if (lit) {
        juce::ColourGradient halo(
            juce::Colour(0x98FF2428), c.x, c.y,
            juce::Colour(0x00FF2428), c.x + r * 3.1f, c.y, true);
        g.setGradientFill(halo);
        g.fillEllipse(c.x - r * 3.1f, c.y - r * 3.1f, r * 6.2f, r * 6.2f);

        juce::ColourGradient dome(
            pal::rubyHot, c.x - r * 0.25f, c.y - r * 0.25f,
            juce::Colour(0xFFDC1218), c.x + r, c.y + r, true);
        dome.addColour(0.45, pal::rubyCore);
        g.setGradientFill(dome);
        g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        return;
    }

    juce::ColourGradient offDome(
        juce::Colour(0xFF5A2428), c.x - r * 0.3f, c.y - r * 0.3f,
        juce::Colour(0xFF1E0E11), c.x + r, c.y + r, true);
    g.setGradientFill(offDome);
    g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    g.setColour(juce::Colour(0x42FFFFFF));
    g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.50f, r * 0.55f, r * 0.42f);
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
    g.setColour(lit ? pal::inkBright : pal::inkMuted);
    g.strokePath(p, juce::PathStrokeType(1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void NordLead1Panel::drawNordKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const {
    const auto r = k.bounds;
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;

    // 1. Calibrated radial silkscreen tick scale
    const int numTicks = 11;
    for (int t = 0; t < numTicks; ++t) {
        const float frac = float(t) / float(numTicks - 1);
        const float a = (-135.0f + frac * 270.0f) * (kPi / 180.0f);
        const bool major = (t == 0 || t == numTicks - 1 || (k.bipolar && t == 5));
        const float r0 = rad + 3.0f;
        const float r1 = rad + (major ? 7.2f : 5.0f);
        g.setColour(major ? pal::inkBright : juce::Colour(0xB4D6DEE8));
        g.drawLine(c.x + std::sin(a) * r0, c.y - std::cos(a) * r0,
                   c.x + std::sin(a) * r1, c.y - std::cos(a) * r1,
                   major ? 1.55f : 1.0f);
    }

    if (k.leftHint.isNotEmpty() || k.rightHint.isNotEmpty()) {
        g.setFont(makeFont(tfCondBold_, 8.5f));
        g.setColour(pal::inkMuted);
        if (k.leftHint.isNotEmpty()) {
            g.drawText(k.leftHint, int(c.x - rad - 22.0f), int(c.y + rad * 0.72f), 20, 10, juce::Justification::centredRight);
        }
        if (k.rightHint.isNotEmpty()) {
            g.drawText(k.rightHint, int(c.x + rad + 2.0f), int(c.y + rad * 0.72f), 22, 10, juce::Justification::centredLeft);
        }
    }

    // 2. Soft studio cast drop shadow & recessed potentiometer bushing collar
    g.setColour(juce::Colour(0x6E000000));
    g.fillEllipse(r.translated(2.8f, 5.2f).expanded(1.4f));
    g.setColour(juce::Colour(0x38000000));
    g.fillEllipse(r.translated(4.5f, 8.2f).expanded(2.2f));

    g.setColour(juce::Colour(0xFF14171D));
    g.fillEllipse(r.expanded(1.8f));
    g.setColour(juce::Colour(0x34FFFFFF));
    g.drawEllipse(r.expanded(1.8f), 0.75f);

    // 3. Authentic Clavia 8-flute matte charcoal skirt with subtle per-lobe grip shading
    const float angleRad = (-135.0f + value * 270.0f) * (kPi / 180.0f);
    juce::Path skirt;
    const int lobes = 8;
    const int pts = lobes * 10;
    for (int i = 0; i <= pts; ++i) {
        const float theta = angleRad + float(i) * (2.0f * kPi / float(pts));
        const float flute = 1.0f - 0.068f * (0.5f - 0.5f * std::cos(float(lobes) * (theta - angleRad)));
        const float rr = rad * flute;
        const float px = c.x + std::sin(theta) * rr;
        const float py = c.y - std::cos(theta) * rr;
        if (i == 0) {
            skirt.startNewSubPath(px, py);
            continue;
        }
        skirt.lineTo(px, py);
    }
    skirt.closeSubPath();

    juce::ColourGradient skirtGrad(
        juce::Colour(0xFF4B505A), c.x - rad * 0.72f, c.y - rad * 0.72f,
        juce::Colour(0xFF0C0E12), c.x + rad * 0.78f, c.y + rad * 0.78f, false);
    skirtGrad.addColour(0.45, juce::Colour(0xFF262A31));
    g.setGradientFill(skirtGrad);
    g.fillPath(skirt);

    // Subtle radial grip flute lines catching overhead light on top-left facets
    for (int l = 0; l < lobes; ++l) {
        const float fa = angleRad + (float(l) + 0.5f) * (2.0f * kPi / float(lobes));
        const float light = std::max(0.0f, -std::sin(fa) * 0.65f - std::cos(fa) * 0.75f);
        if (light < 0.08f) continue;
        g.setColour(juce::Colours::white.withAlpha(light * 0.16f));
        g.drawLine(c.x + std::sin(fa) * (rad * 0.71f), c.y - std::cos(fa) * (rad * 0.71f),
                   c.x + std::sin(fa) * (rad * 0.93f), c.y - std::cos(fa) * (rad * 0.93f), 1.3f);
    }

    juce::Colour ringCol(0x8A000000);
    if (hovered) ringCol = juce::Colour(0xC8FFFFFF);
    if (active) ringCol = pal::goldHeaderTop;
    g.setColour(ringCol);
    g.strokePath(skirt, juce::PathStrokeType(active ? 1.55f : 1.0f));

    // 4. Stepped chamfered crown ring & matte satin top cap
    const float capR = rad * 0.68f;
    const juce::Rectangle<float> capRect(c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(juce::Colour(0xA407080B));
    g.fillEllipse(capRect.expanded(1.4f));

    juce::ColourGradient capGrad(
        juce::Colour(0xFF3E434D), c.x - capR * 0.58f, c.y - capR * 0.68f,
        juce::Colour(0xFF16191F), c.x + capR * 0.65f, c.y + capR * 0.75f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(capRect);

    juce::ColourGradient rimGrad(
        juce::Colour(0x68FFFFFF), c.x - capR, c.y - capR,
        juce::Colour(0x00FFFFFF), c.x + capR * 0.45f, c.y + capR * 0.45f, false);
    g.setGradientFill(rimGrad);
    g.drawEllipse(capRect.reduced(0.55f), 1.15f);

    // 5. Iconic crisp white Clavia recessed pointer bar
    const float pIn = capR * 0.12f;
    const float pOut = rad * 0.91f;
    const float x1 = c.x + std::sin(angleRad) * pIn;
    const float y1 = c.y - std::cos(angleRad) * pIn;
    const float x2 = c.x + std::sin(angleRad) * pOut;
    const float y2 = c.y - std::cos(angleRad) * pOut;

    g.setColour(juce::Colour(0xA8000000));
    g.drawLine(x1, y1, x2, y2, 4.3f);
    g.setColour(active ? pal::goldHeaderTop : pal::inkBright);
    g.drawLine(x1, y1, x2, y2, 2.5f);

    // 6. Crisp condensed silkscreen label underneath
    g.setFont(makeFont(tfCondBold_, 10.8f));
    g.setColour(pal::inkBright);
    g.drawText(k.label, int(c.x - rad - 22.0f), int(r.getBottom() + 6.5f),
               int((rad + 22.0f) * 2.0f), 13, juce::Justification::centred);
}

void NordLead1Panel::drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered) const {
    const auto r = b.bounds;
    g.setColour(juce::Colour(0xB40C0E12));
    g.fillRoundedRectangle(r.expanded(1.5f), 4.0f);

    const auto cap = down ? r.translated(0.0f, 1.0f) : r;
    juce::Colour topC(0xFF2B3038);
    juce::Colour botC(0xFF1A1E24);
    if (hovered) topC = juce::Colour(0xFF3E444F);
    if (down) {
        topC = juce::Colour(0xFF191C21);
        botC = juce::Colour(0xFF121418);
    }
    if (b.accentRed) {
        topC = hovered ? juce::Colour(0xFFC92830) : juce::Colour(0xFFAA1E25);
        botC = juce::Colour(0xFF771319);
        if (down) {
            topC = juce::Colour(0xFF6B1419);
            botC = juce::Colour(0xFF450B0F);
        }
    }
    juce::ColourGradient grad(topC, cap.getX(), cap.getY(), botC, cap.getX(), cap.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(cap, 3.2f);

    if (!down) {
        g.setColour(juce::Colour(hovered ? 0x58FFFFFF : 0x2CFFFFFF));
        g.drawHorizontalLine(int(cap.getY() + 1.0f), cap.getX() + 3.0f, cap.getRight() - 3.0f);
    }

    juce::Colour rimCol(0x78C8D0DC);
    if (b.accentRed) rimCol = juce::Colour(0x90FFA2A6);
    if (hovered) rimCol = juce::Colour(0xE0FFFFFF);
    g.setColour(rimCol);
    g.drawRoundedRectangle(cap, 3.2f, 0.9f);

    g.setFont(makeFont(tfCondBold_, 10.6f));
    g.setColour(down ? juce::Colour(0xFFFFB2B6) : pal::inkBright);
    g.drawText(b.label, cap.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::drawControllerBay(juce::Graphics& g) const {
    const auto r = controllerBayRect_;

    // Recessed matte-black controller cheek well set into the bright crimson wrap-around frame
    g.setColour(juce::Colour(0x36FFA4A0));
    g.drawRoundedRectangle(r.expanded(1.0f), 6.5f, 1.2f);

    juce::ColourGradient bayGrad(
        juce::Colour(0xFF21242B), r.getX(), r.getY(),
        juce::Colour(0xFF121418), r.getX(), r.getBottom(), false);
    g.setGradientFill(bayGrad);
    g.fillRoundedRectangle(r, 6.0f);

    g.setColour(juce::Colour(0xFF0A0B0E));
    g.drawRoundedRectangle(r, 6.0f, 1.5f);

    // Four machined micro-screws anchoring the controller plate
    drawPhillipsScrew(g, { r.getX() + 9.0f, r.getY() + 9.0f }, 2.6f);
    drawPhillipsScrew(g, { r.getRight() - 9.0f, r.getY() + 9.0f }, 2.6f);
    drawPhillipsScrew(g, { r.getX() + 9.0f, r.getBottom() - 9.0f }, 2.6f);
    drawPhillipsScrew(g, { r.getRight() - 9.0f, r.getBottom() - 9.0f }, 2.6f);

    drawPitchStick(g);
    drawModWheel(g);
}

void NordLead1Panel::drawPitchStick(juce::Graphics& g) const {
    const auto r = pitchStickRect_;

    // Deep milled horizontal pitch-bend movement trough
    const juce::Rectangle<float> trough(r.getX() + 6.0f, r.getY() + 30.0f, r.getWidth() - 12.0f, 78.0f);
    g.setColour(juce::Colour(0xFF07080A));
    g.fillRoundedRectangle(trough.expanded(2.0f), 6.0f);

    juce::ColourGradient trGrad(
        juce::Colour(0xFF090A0D), trough.getX(), trough.getY(),
        juce::Colour(0xFF1A1D23), trough.getX(), trough.getBottom(), false);
    g.setGradientFill(trGrad);
    g.fillRoundedRectangle(trough, 4.5f);

    // Horizontal inner rail track groove
    const juce::Rectangle<float> track(trough.getX() + 10.0f, trough.getCentreY() - 5.0f, trough.getWidth() - 20.0f, 10.0f);
    g.setColour(juce::Colour(0xFF040507));
    g.fillRoundedRectangle(track, 3.0f);

    // Subtle mechanical center zero tick & -/+ markers
    const float midX = trough.getCentreX();
    g.setColour(juce::Colour(0x52FFFFFF));
    g.drawVerticalLine(int(midX), trough.getY() + 3.0f, trough.getY() + 10.0f);
    g.drawVerticalLine(int(midX), trough.getBottom() - 10.0f, trough.getBottom() - 3.0f);

    g.setFont(makeFont(tfCondBold_, 10.5f));
    g.setColour(pal::inkMuted);
    g.drawText("-", int(trough.getX() + 4.0f), int(trough.getBottom() + 4.0f), 16, 13, juce::Justification::centredLeft);
    g.drawText("+", int(trough.getRight() - 20.0f), int(trough.getBottom() + 4.0f), 16, 13, juce::Justification::centredRight);

    // Zero-crossing center diamond mark below trough
    juce::Path diamond;
    const float dy = trough.getBottom() + 10.5f;
    diamond.startNewSubPath(midX, dy - 3.2f);
    diamond.lineTo(midX + 3.2f, dy);
    diamond.lineTo(midX, dy + 3.2f);
    diamond.lineTo(midX - 3.2f, dy);
    diamond.closeSubPath();
    g.setColour(pal::goldHeaderTop.withAlpha(0.85f));
    g.fillPath(diamond);

    // Iconic sculpted Scandinavian blonde beechwood Pitch Stick (ergonomic contoured paddle)
    const float bend = snap_.pitchStick;
    const float cx = midX + bend * 28.0f;
    const float cy = trough.getCentreY();
    const float pw = 26.0f;
    const float ph = 60.0f;
    const juce::Rectangle<float> stick(cx - pw * 0.5f, cy - ph * 0.5f, pw, ph);

    auto makePaddlePath = [&](juce::Rectangle<float> s) {
        juce::Path p;
        const float x0 = s.getX(), x1 = s.getRight();
        const float y0 = s.getY(), y1 = s.getBottom();
        const float ym = s.getCentreY();
        const float pinch = 2.6f; // subtle hourglass violin-peg thumb waist
        p.startNewSubPath(x0 + 5.5f, y0);
        p.lineTo(x1 - 5.5f, y0);
        p.quadraticTo(x1, y0, x1, y0 + 6.0f);
        p.quadraticTo(x1 - pinch, ym, x1, y1 - 6.0f);
        p.quadraticTo(x1, y1, x1 - 5.5f, y1);
        p.lineTo(x0 + 5.5f, y1);
        p.quadraticTo(x0, y1, x0, y1 - 6.0f);
        p.quadraticTo(x0 + pinch, ym, x0, y0 + 6.0f);
        p.quadraticTo(x0, y0, x0 + 5.5f, y0);
        p.closeSubPath();
        return p;
    };

    // Deep cast shadow inside trough & dark wood lower plinth showing physical height
    const juce::Path shadowPath = makePaddlePath(stick.translated(3.5f - bend * 4.0f, 6.0f));
    g.setColour(juce::Colour(0xB4000000));
    g.fillPath(shadowPath);

    const juce::Path basePath = makePaddlePath(stick.translated(0.0f, 3.0f).expanded(0.8f, 0.5f));
    g.setColour(juce::Colour(0xFF543218));
    g.fillPath(basePath);

    const juce::Path paddlePath = makePaddlePath(stick);
    g.saveState();
    g.reduceClipRegion(paddlePath);
    g.drawImage(pitchWoodCache_, stick, juce::RectanglePlacement::stretchToFit);

    // Subtle overhead satin highlight along raised thumb crown
    juce::ColourGradient crownHl(
        juce::Colour(0x40FFF4E2), stick.getX() + 3.0f, stick.getY() + 2.0f,
        juce::Colour(0x00FFF4E2), stick.getRight() - 2.0f, stick.getBottom() - 6.0f, false);
    g.setGradientFill(crownHl);
    g.fillPath(paddlePath);
    g.restoreState();

    juce::Colour stickRim = (draggingPitch_ || hoverPitch_) ? pal::goldHeaderTop : juce::Colour(0x88FFECC8);
    g.setColour(stickRim);
    g.strokePath(paddlePath, juce::PathStrokeType((draggingPitch_ || hoverPitch_) ? 1.3f : 0.95f));

    g.setColour(juce::Colour(0xFF343943));
    g.drawRoundedRectangle(trough, 4.5f, 1.0f);

    g.setFont(makeFont(tfCondBold_, 10.8f));
    g.setColour(pal::inkBright);
    g.drawText("PITCH STICK", int(r.getX()), int(r.getBottom() - 20.0f), int(r.getWidth()), 15, juce::Justification::centred);
}

void NordLead1Panel::drawModWheel(juce::Graphics& g) const {
    const auto r = modWheelRect_;
    const juce::Rectangle<float> slot(r.getCentreX() - 19.0f, r.getY() + 14.0f, 38.0f, 114.0f);

    g.setColour(juce::Colour(0xFF060709));
    g.fillRoundedRectangle(slot.expanded(2.5f), 5.5f);

    g.saveState();
    juce::Path clipSlot;
    clipSlot.addRoundedRectangle(slot.reduced(1.0f), 4.0f);
    g.reduceClipRegion(clipSlot);

    // Scroll granite mineral texture slightly with modWheel rotation for tactile realism
    const float scrollOffset = (snap_.modWheel - 0.5f) * 28.0f;
    const juce::Rectangle<float> texRect(slot.getX() + 1.0f, slot.getY() - 22.0f - scrollOffset,
                                         slot.getWidth() - 2.0f, slot.getHeight() + 44.0f);
    g.drawImage(stoneWheelCache_, texRect, juce::RectanglePlacement::stretchToFit);

    // Authentic 3D cylindrical top-to-bottom curvature shading over the pale granite wheel
    juce::ColourGradient cylShade(
        juce::Colour(0xD8050608), slot.getX(), slot.getY(),
        juce::Colour(0xE2050608), slot.getX(), slot.getBottom(), false);
    cylShade.addColour(0.22, juce::Colour(0x28000000));
    cylShade.addColour(0.42, juce::Colour(0x24FFFFFF));
    cylShade.addColour(0.66, juce::Colour(0x24000000));
    g.setGradientFill(cylShade);
    g.fillRect(slot);

    // Tactile horizontal milled groove notch + crisp Clavia crimson indicator stripe
    const float ny = slot.getBottom() - 16.0f - snap_.modWheel * (slot.getHeight() - 32.0f);
    g.setColour(juce::Colour(0xD4000000));
    g.fillRoundedRectangle(slot.getX() + 2.5f, ny - 4.2f, slot.getWidth() - 5.0f, 8.4f, 2.0f);
    g.setColour(juce::Colour(0x44FFFFFF));
    g.drawHorizontalLine(int(ny + 4.2f), slot.getX() + 4.0f, slot.getRight() - 4.0f);
    g.setColour(pal::rubyCore);
    g.fillRoundedRectangle(slot.getX() + 5.0f, ny - 1.3f, slot.getWidth() - 10.0f, 2.6f, 1.1f);
    g.restoreState();

    juce::Colour slotRim = (draggingMod_ || hoverMod_) ? pal::goldHeaderTop : juce::Colour(0xFF424854);
    g.setColour(slotRim);
    g.drawRoundedRectangle(slot, 4.5f, (draggingMod_ || hoverMod_) ? 1.3f : 1.0f);

    g.setFont(makeFont(tfCondBold_, 10.8f));
    g.setColour(pal::inkBright);
    g.drawText("MOD WHEEL", int(r.getX()), int(r.getBottom() - 20.0f), int(r.getWidth()), 15, juce::Justification::centred);
}

juce::Rectangle<float> NordLead1Panel::blackKeyRectFor(int keyIndex, int whiteIndexBefore) const {
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();
    const float bw = ww * 0.62f;
    const float bh = wh * 0.61f;
    const float offset = kBlackOffset[keyIndex % 12] * ww;
    return { keybedRect_.getX() + float(whiteIndexBefore) * ww - bw * 0.5f + offset,
             keybedRect_.getY(), bw, bh };
}

void NordLead1Panel::drawKeybed(juce::Graphics& g) const {
    // Deep burgundy velour felt dust strip tucked beneath the red steel nose
    const juce::Rectangle<float> felt(keybedRect_.getX() - 2.0f, keybedRect_.getY() - 9.0f,
                                      keybedRect_.getWidth() + 4.0f, 10.0f);
    juce::ColourGradient fg(juce::Colour(0xFF3E0509), felt.getX(), felt.getY(),
                            juce::Colour(0xFF941219), felt.getX(), felt.getBottom(), false);
    g.setGradientFill(fg);
    g.fillRect(felt);

    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();

    auto isNoteDown = [&](int midi) -> bool {
        if (midi < 64) return (snap_.activeNotesLo & (1ULL << midi)) != 0;
        return (snap_.activeNotesHi & (1ULL << (midi - 64))) != 0;
    };

    // Pass 1: Dimensional ivory white keys
    int wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (kIsBlackKey[k % 12]) continue;
        const bool down = isNoteDown(36 + k);
        const juce::Rectangle<float> kr(keybedRect_.getX() + float(wi) * ww, keybedRect_.getY(), ww - 1.25f, wh);

        const juce::Colour topC = down ? juce::Colour(0xFFEBE7E0) : juce::Colour(0xFFFDFCF8);
        const juce::Colour botC = down ? juce::Colour(0xFFD9D3C9) : juce::Colour(0xFFEBE5DA);
        juce::ColourGradient kg(topC, kr.getX(), kr.getY(), botC, kr.getX(), kr.getBottom(), false);
        g.setGradientFill(kg);
        g.fillRoundedRectangle(kr, 2.8f);

        // Localized ruby reflection near the front indicator bar when depressed
        if (down) {
            juce::ColourGradient pressGlow(
                juce::Colour(0x00FF242C), kr.getX(), kr.getBottom() - 42.0f,
                juce::Colour(0x28FF242C), kr.getX(), kr.getBottom() - 8.0f, false);
            g.setGradientFill(pressGlow);
            g.fillRoundedRectangle(kr, 2.8f);
        }

        // Tactile left/right subtle bevel on each white key face
        g.setColour(juce::Colour(down ? 0x26FFFFFF : 0x58FFFFFF));
        g.drawVerticalLine(int(kr.getX() + 1.2f), kr.getY() + 10.0f, kr.getBottom() - 10.0f);
        g.setColour(juce::Colour(0x1E000000));
        g.drawVerticalLine(int(kr.getRight() - 1.2f), kr.getY() + 10.0f, kr.getBottom() - 10.0f);

        // Front mechanical lip bevel (shortens cleanly when pressed)
        const float lipH = down ? 3.5f : 8.0f;
        const juce::Rectangle<float> lip(kr.getX() + 0.5f, kr.getBottom() - lipH, kr.getWidth() - 1.0f, lipH);
        g.setColour(down ? juce::Colour(0xFFB82E34) : juce::Colour(0xFFC8C0B4));
        g.fillRoundedRectangle(lip, 1.8f);

        // Overhang ambient shadow under red chassis nose
        const float shH = down ? 26.0f : 15.0f;
        juce::ColourGradient topSh(juce::Colour(down ? 0x82000000 : 0x52000000), kr.getX(), kr.getY(),
                                   juce::Colour(0x00000000), kr.getX(), kr.getY() + shH, false);
        g.setGradientFill(topSh);
        g.fillRect(kr.withHeight(shH));

        if (down) {
            g.setColour(juce::Colour(0x46FF1E26));
            g.fillRoundedRectangle(kr.getX() + 3.0f, kr.getBottom() - lipH - 9.0f, kr.getWidth() - 6.0f, 7.5f, 3.0f);
            g.setColour(pal::rubyCore);
            g.fillRoundedRectangle(kr.getX() + 5.0f, kr.getBottom() - lipH - 6.5f, kr.getWidth() - 10.0f, 3.2f, 1.6f);
        }

        if (k % 12 == 0) {
            const int oct = 2 + k / 12;
            g.setFont(makeFont(tfMono_, 9.0f));
            g.setColour(down ? juce::Colour(0xFF8C141A) : juce::Colour(0xFF9A9288));
            g.drawText("C" + juce::String(oct), int(kr.getX()), int(kr.getBottom() - 22.0f),
                       int(kr.getWidth()), 12, juce::Justification::centred);
        }

        g.setColour(juce::Colour(0xFF232022));
        g.drawRoundedRectangle(kr, 2.8f, 0.85f);
        wi++;
    }

    // Pass 2: Sculpted glossy ebony black keys with authentic piano offsets & cast shadows
    wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (!kIsBlackKey[k % 12]) {
            wi++;
            continue;
        }
        const bool down = isNoteDown(36 + k);
        const auto kr = blackKeyRectFor(k, wi);

        g.setColour(juce::Colour(0x52000000));
        g.fillRoundedRectangle(kr.translated(3.0f, 4.5f), 2.5f);

        juce::ColourGradient bg(
            down ? juce::Colour(0xFF4C1419) : juce::Colour(0xFF2B2C32), kr.getX(), kr.getY(),
            down ? juce::Colour(0xFF22080B) : juce::Colour(0xFF0B0C0E), kr.getX(), kr.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(kr, 2.5f);

        const juce::Rectangle<float> face = kr.reduced(2.6f, 0.0f).withTrimmedBottom(down ? 5.5f : 11.5f);
        juce::ColourGradient fg2(
            down ? juce::Colour(0xFF821D24) : juce::Colour(0xFF3E4048), face.getX(), face.getY(),
            down ? juce::Colour(0xFF3E0D12) : juce::Colour(0xFF191B20), face.getX(), face.getBottom(), false);
        g.setGradientFill(fg2);
        g.fillRoundedRectangle(face, 1.8f);

        g.setColour(down ? juce::Colour(0xFFFF4C50) : juce::Colour(0x3EFFFFFF));
        g.fillRect(face.getX() + 1.0f, face.getBottom() - 2.0f, face.getWidth() - 2.0f, 1.8f);
    }
}

juce::String NordLead1Panel::formatKnobValue(const KnobItem& k, float v) const {
    if (k.adcCh == nl1::NordLead1Board::ADC_OSC2_SEMI) {
        const int st = int(std::lround((v - 0.5f) * 48.0f));
        return (st > 0 ? "+" : "") + juce::String(st) + " st";
    }
    if (k.adcCh == nl1::NordLead1Board::ADC_OSC2_FINE) {
        const int ct = int(std::lround((v - 0.5f) * 100.0f));
        return (ct > 0 ? "+" : "") + juce::String(ct) + " ct";
    }
    if (k.bipolar) {
        const int pct = int(std::lround((v - 0.5f) * 200.0f));
        return (pct > 0 ? "+" : "") + juce::String(pct) + "%";
    }
    return juce::String(int(std::lround(v * 100.0f))) + "%";
}

void NordLead1Panel::drawFloatingHud(juce::Graphics& g) const {
    juce::String txt;
    float anchorX = 0.0f;
    float anchorY = 0.0f;
    bool active = false;

    if (draggingPitch_) {
        const int pct = int(std::lround(snap_.pitchStick * 100.0f));
        txt = "PITCH STICK : " + juce::String(pct > 0 ? "+" : "") + juce::String(pct) + "%";
        anchorX = pitchStickRect_.getCentreX();
        anchorY = pitchStickRect_.getY() - 28.0f;
        active = true;
    }
    if (!active && draggingMod_) {
        const int pct = int(std::lround(snap_.modWheel * 100.0f));
        txt = "MOD WHEEL : " + juce::String(pct) + "%";
        anchorX = modWheelRect_.getCentreX();
        anchorY = modWheelRect_.getY() - 28.0f;
        active = true;
    }
    if (txt.isEmpty()) {
        const int idx = (draggingKnob_ >= 0) ? draggingKnob_ : hoverKnob_;
        if (idx < 0 || idx >= int(knobs_.size())) return;
        const auto& k = knobs_[size_t(idx)];
        float v = k.defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) v = p->load();
        txt = k.label + " : " + formatKnobValue(k, v);
        anchorX = k.bounds.getCentreX();
        anchorY = std::max(kTopBarH + 6.0f, k.bounds.getY() - 32.0f);
        active = (draggingKnob_ >= 0);
    }

    const auto font = makeFont(tfMono_, 11.2f);
    const float tw = juce::GlyphArrangement::getStringWidth(font, txt) + 20.0f;
    const float hx = std::clamp(anchorX - tw * 0.5f, kCheekW + 10.0f, float(kLogicalW) - kCheekW - 10.0f - tw);
    const juce::Rectangle<float> box(hx, anchorY, tw, 22.0f);

    g.setColour(juce::Colour(0xEC121419));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(active ? pal::goldHeaderTop : juce::Colour(0xA8FFFFFF));
    g.drawRoundedRectangle(box, 4.0f, 1.0f);
    g.setFont(font);
    g.setColour(pal::inkBright);
    g.drawText(txt, box.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::paint(juce::Graphics& g) {
    // 1. Pre-rendered 2x Clavia crimson bent-steel body & matte-black sculpted end cheeks
    const juce::Rectangle<float> chassisDest(kCheekW, kTopBarH, float(kLogicalW) - kCheekW * 2.0f,
                                             float(kLogicalH) - kTopBarH);
    g.drawImage(chassisCache_, chassisDest, juce::RectanglePlacement::stretchToFit);

    // 2. Integrated top DAW bar & folded crimson top lip with rear jack legends
    drawTopStudioBar(g);
    drawTopFoldLip(g);

    // 3. Recessed anthracite control deck cutout & 5 slate-and-gold hardware section plates
    drawControlDeckWell(g);

    drawSectionFrame(g, { 40.0f,   79.0f, 290.0f, 407.0f }, "MASTER / PROGRAM / SLOTS");
    drawSectionFrame(g, { 342.0f,  79.0f, 300.0f, 129.0f }, "LFO 1");
    drawSectionFrame(g, { 342.0f, 217.0f, 300.0f, 129.0f }, "LFO 2 / ARPEGGIATOR");
    drawSectionFrame(g, { 342.0f, 355.0f, 300.0f, 131.0f }, "MODULATION ENVELOPE", true);
    drawSectionFrame(g, { 654.0f,  79.0f, 314.0f, 407.0f }, "OSCILLATORS 1 & 2");
    drawSectionFrame(g, { 980.0f,  79.0f, 298.0f, 407.0f }, "FILTER & FILTER ENVELOPE");
    drawSectionFrame(g, { 1290.0f, 79.0f, 190.0f, 301.0f }, "AMPLIFIER", true);

    // Iconic exposed Clavia red lower-right brand corner
    drawBrandCorner(g);

    // Subtle dark recessed waveform/filter selector windows anchoring the LED+glyph stacks
    for (const juce::Rectangle<float>& win : {
             juce::Rectangle<float>(504.0f, 108.0f, 56.0f, 58.0f),  // LFO 1 wave
             juce::Rectangle<float>(670.0f, 114.0f, 64.0f, 74.0f),  // OSC 1 wave
             juce::Rectangle<float>(670.0f, 260.0f, 64.0f, 96.0f),  // OSC 2 wave
             juce::Rectangle<float>(994.0f, 114.0f, 56.0f, 74.0f)   // Filter mode
         }) {
        g.setColour(juce::Colour(0xFF252B34));
        g.fillRoundedRectangle(win, 4.0f);
        g.setColour(juce::Colour(0x44000000));
        g.drawRoundedRectangle(win, 4.0f, 1.0f);
    }

    // Internal hairline sub-dividers
    g.setColour(pal::slateDivider);
    g.drawHorizontalLine(211, 50.0f, 320.0f);
    g.drawHorizontalLine(312, 50.0f, 320.0f);
    g.drawHorizontalLine(408, 50.0f, 320.0f);
    g.drawVerticalLine(196, 416.0f, 478.0f);
    g.drawHorizontalLine(244, 666.0f, 956.0f);
    g.drawHorizontalLine(248, 992.0f, 1266.0f);
    g.drawHorizontalLine(282, 1302.0f, 1468.0f);

    // Filter Envelope sub-header & mini ADSR curve
    g.setFont(makeFont(tfCondBold_, 10.2f));
    g.setColour(pal::goldHeaderTop);
    g.drawText("FILTER ENVELOPE", 994, 253, 130, 14, juce::Justification::centredLeft);
    {
        juce::Path fp;
        const float x0 = 1224.0f, y0 = 264.0f;
        fp.startNewSubPath(x0, y0);
        fp.lineTo(x0 + 8.0f, y0 - 8.5f);
        fp.lineTo(x0 + 17.0f, y0 - 4.2f);
        fp.lineTo(x0 + 27.0f, y0 - 4.2f);
        fp.lineTo(x0 + 36.0f, y0);
        g.strokePath(fp, juce::PathStrokeType(1.3f));
    }

    // Amplifier output sub-header + live signal LED
    g.setColour(pal::goldHeaderTop);
    g.drawText("OUTPUT", 1304, 288, 90, 13, juce::Justification::centredLeft);
    g.setFont(makeFont(tfCondBold_, 8.8f));
    g.setColour(pal::inkMuted);
    g.drawText("SIG", 1424, 288, 26, 13, juce::Justification::centredRight);
    {
        const float sig = std::max(snap_.peakL, snap_.peakR);
        const bool activeSig = sig > 0.015f;
        const bool clipSig = sig > 0.88f;
        const juce::Point<float> sc(1458.0f, 294.0f);
        g.setColour(juce::Colour(0x98000000));
        g.fillEllipse(sc.x - 4.5f, sc.y - 4.5f, 9.0f, 9.0f);
        juce::Colour sigCol(0xFF1F3828);
        if (activeSig) {
            sigCol = clipSig ? juce::Colour(0xFFFF3238) : juce::Colour(0xFF34EB7E);
            g.setColour(sigCol.withAlpha(0.36f));
            g.fillEllipse(sc.x - 8.5f, sc.y - 8.5f, 17.0f, 17.0f);
        }
        g.setColour(sigCol);
        g.fillEllipse(sc.x - 3.3f, sc.y - 3.3f, 6.6f, 6.6f);
    }

    // Subtle signal-flow arrows aligned horizontally across LFO -> OSC -> FILTER -> AMP
    drawSignalArrow(g, 648.0f, 162.0f);
    drawSignalArrow(g, 974.0f, 162.0f);
    drawSignalArrow(g, 1284.0f, 162.0f);

    // 4. Recessed ruby 2-digit 7-segment display
    draw7SegDisplay(g, displayRect_);

    // 5. All 25 fluted Clavia knobs
    for (int i = 0; i < int(knobs_.size()); ++i) {
        float v = knobs_[size_t(i)].defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(knobs_[size_t(i)].paramId)) v = p->load();
        drawNordKnob(g, knobs_[size_t(i)], v, i == hoverKnob_, i == draggingKnob_);
    }

    // 6. All tactile buttons
    for (int i = 0; i < int(buttons_.size()); ++i) {
        const auto& b = buttons_[size_t(i)];
        const bool down = (b.hwBit >= 0) && ((snap_.buttonMask & (1u << b.hwBit)) != 0 || heldHwBtn_ == b.hwBit);
        drawTactileButton(g, b, down, i == hoverBtn_);
    }

    // 7. All live firmware LEDs & waveform/filter glyphs
    g.setFont(makeFont(tfCondBold_, 9.6f));
    for (const auto& l : leds_) {
        const bool lit = (l.logicalId >= 0 && l.logicalId < 49) && ((snap_.ledMask & (1ULL << l.logicalId)) != 0);
        drawHardwareLed(g, l.pos, lit, 4.0f);
        if (l.glyph != GlyphKind::None) {
            drawGlyph(g, l.glyph, { l.pos.x + 10.0f, l.pos.y - 5.5f, 19.0f, 11.0f }, lit);
            continue;
        }
        if (l.label.isEmpty()) continue;
        g.setColour(lit ? pal::inkBright : pal::inkMuted);
        if (l.labelAbove) {
            g.drawText(l.label, int(l.pos.x - 24.0f), int(l.pos.y - 18.0f), 48, 12, juce::Justification::centred);
            continue;
        }
        g.drawText(l.label, int(l.pos.x + 8.0f), int(l.pos.y - 6.0f), 50, 12, juce::Justification::centredLeft);
    }

    // 8. Lower recessed performance deck: keybed bay + Clavia red cheek surround
    // Horizontal bent-steel overhang bevel across full chassis width above performance bay
    g.setColour(pal::chassisRedDark);
    g.fillRect(kCheekW, kDeckBottomY + 4.0f, float(kLogicalW) - kCheekW * 2.0f, 5.0f);
    g.setColour(juce::Colour(0x34FFA29E));
    g.fillRect(kCheekW, kDeckBottomY + 2.5f, float(kLogicalW) - kCheekW * 2.0f, 1.5f);

    // Dark recessed keybed housing (leaves Clavia crimson surround cleanly wrapping the left controller cheek)
    const juce::Rectangle<float> keybedWell(274.0f, 507.0f, float(kLogicalW) - kCheekW - 274.0f, float(kLogicalH) - 507.0f);
    juce::ColourGradient wellG(
        juce::Colour(0xFF17191E), keybedWell.getX(), keybedWell.getY(),
        juce::Colour(0xFF0A0B0E), keybedWell.getX(), keybedWell.getBottom(), false);
    g.setGradientFill(wellG);
    g.fillRect(keybedWell);

    // Subtle brushed dark anodized front lip rail + full-width bottom crimson steel flange
    g.setColour(juce::Colour(0x22FFFFFF));
    g.fillRect(keybedWell.getX(), 697.5f, keybedWell.getWidth(), 1.0f);

    // 3D vertical step shadow where crimson cheek meets dark recessed keybed well
    juce::ColourGradient cheekDrop(juce::Colour(0x88000000), 274.0f, 507.0f,
                                   juce::Colour(0x00000000), 283.0f, 507.0f, false);
    g.setGradientFill(cheekDrop);
    g.fillRect(274.0f, 507.0f, 9.0f, float(kLogicalH) - 507.0f);

    // Unifying Clavia crimson bottom trim flange along the front base edge
    g.setColour(pal::chassisRedMid);
    g.fillRect(274.0f, float(kLogicalH - 5), float(kLogicalW) - kCheekW - 274.0f, 5.0f);
    g.setColour(juce::Colour(0x36FFA09A));
    g.fillRect(274.0f, float(kLogicalH - 5), float(kLogicalW) - kCheekW - 274.0f, 1.0f);

    drawControllerBay(g);
    drawKeybed(g);

    // 9. Sculpted matte-black Nord Lead 1 end cheeks drawn on top so outer silhouette is flush
    g.drawImage(cheekLeftCache_, { 0.0f, 0.0f, kCheekW, float(kLogicalH) }, juce::RectanglePlacement::stretchToFit);
    g.drawImage(cheekRightCache_, { float(kLogicalW) - kCheekW, 0.0f, kCheekW, float(kLogicalH) }, juce::RectanglePlacement::stretchToFit);

    // 10. Floating dark-glass value readout HUD
    drawFloatingHud(g);
}

int NordLead1Panel::hitTestKeybed(juce::Point<float> pt, uint8_t& outVel) const {
    if (!keybedRect_.contains(pt)) return -1;
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();
    const float relY = std::clamp((pt.y - keybedRect_.getY()) / wh, 0.0f, 1.0f);
    outVel = uint8_t(std::clamp(int(std::lround(42.0f + relY * 85.0f)), 20, 127));

    int wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (!kIsBlackKey[k % 12]) {
            wi++;
            continue;
        }
        if (blackKeyRectFor(k, wi).contains(pt)) return k;
    }
    wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (kIsBlackKey[k % 12]) continue;
        const juce::Rectangle<float> kr(keybedRect_.getX() + float(wi) * ww, keybedRect_.getY(), ww, wh);
        if (kr.contains(pt)) return k;
        wi++;
    }
    return -1;
}

void NordLead1Panel::mouseMove(const juce::MouseEvent& e) {
    const auto pt = e.position;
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
    const bool np = pitchStickRect_.contains(pt);
    const bool nm = modWheelRect_.contains(pt);
    const bool onKey = keybedRect_.contains(pt);

    if (nk != hoverKnob_ || nb != hoverBtn_ || nu != hoverUtil_ || np != hoverPitch_ || nm != hoverMod_) {
        hoverKnob_ = nk;
        hoverBtn_ = nb;
        hoverUtil_ = nu;
        hoverPitch_ = np;
        hoverMod_ = nm;
        repaint();
    }
    const bool interactive = (nk >= 0 || nb >= 0 || nu >= 0 || np || nm || onKey);
    setMouseCursor(interactive ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void NordLead1Panel::mouseExit(const juce::MouseEvent&) {
    if (hoverKnob_ == -1 && hoverBtn_ == -1 && hoverUtil_ == -1 && !hoverPitch_ && !hoverMod_) return;
    hoverKnob_ = hoverBtn_ = hoverUtil_ = -1;
    hoverPitch_ = hoverMod_ = false;
    repaint();
}

void NordLead1Panel::showKnobContextMenu(int knobIndex) {
    if (knobIndex < 0 || knobIndex >= int(knobs_.size())) return;
    const auto& k = knobs_[size_t(knobIndex)];
    float cur = k.defaultVal;
    if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) cur = p->load();

    juce::PopupMenu menu;
    menu.addSectionHeader(k.label + " (" + formatKnobValue(k, cur) + ")");
    menu.addItem(1, "Reset to Default (" + formatKnobValue(k, k.defaultVal) + ")");
    menu.addItem(2, "Set to Minimum (0%)");
    menu.addItem(3, "Set to Center (50%)");
    menu.addItem(4, "Set to Maximum (100%)");

    const int adc = k.adcCh;
    const float defVal = k.defaultVal;
    menu.showMenuAsync(juce::PopupMenu::Options(), [this, adc, defVal](int choice) {
        if (choice == 1) proc_.uiSetKnobAdc(adc, defVal);
        if (choice == 2) proc_.uiSetKnobAdc(adc, 0.0f);
        if (choice == 3) proc_.uiSetKnobAdc(adc, 0.5f);
        if (choice == 4) proc_.uiSetKnobAdc(adc, 1.0f);
        if (choice > 0) repaint();
    });
}

void NordLead1Panel::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    const auto pt = e.position;

    for (const auto& ub : utilBtns_) {
        if (!ub.bounds.contains(pt)) continue;
        if (ub.id == "load_rom") openRomChooser();
        if (ub.id == "mode_12v") {
            if (auto* p = proc_.apvts().getParameter("expansion_12v")) {
                p->setValueNotifyingHost(snap_.expansion12Voice ? 0.0f : 1.0f);
            }
        }
        if (ub.id == "load_syx") openSysexChooser();
        if (ub.id == "reset") proc_.uiHardReset(false);
        if (ub.id == "scale75") {
            activeScale_ = 0.75f;
            if (onScaleRequest) onScaleRequest(0.75f);
        }
        if (ub.id == "scale100") {
            activeScale_ = 1.00f;
            if (onScaleRequest) onScaleRequest(1.00f);
        }
        if (ub.id == "scale125") {
            activeScale_ = 1.25f;
            if (onScaleRequest) onScaleRequest(1.25f);
        }
        refreshSnapshot();
        return;
    }

    for (int i = 0; i < int(knobs_.size()); ++i) {
        if (!knobs_[size_t(i)].bounds.expanded(5.0f).contains(pt)) continue;
        if (e.mods.isRightButtonDown()) {
            showKnobContextMenu(i);
            return;
        }
        draggingKnob_ = i;
        dragStartY_ = pt.y;
        dragStartVal_ = knobs_[size_t(i)].defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(knobs_[size_t(i)].paramId)) {
            dragStartVal_ = p->load();
        }
        repaint();
        return;
    }

    for (const auto& b : buttons_) {
        if (!b.bounds.contains(pt)) continue;
        if (b.momentaryHold) {
            heldHwBtn_ = b.hwBit;
            proc_.uiPressButton(b.hwBit, true);
            repaint();
            return;
        }
        proc_.uiTapButton(b.hwBit);
        repaint();
        return;
    }

    if (pitchStickRect_.contains(pt)) {
        draggingPitch_ = true;
        const float v = std::clamp((pt.x - pitchStickRect_.getCentreX()) / 36.0f, -1.0f, 1.0f);
        proc_.uiSetPitchStick(v);
        repaint();
        return;
    }

    if (modWheelRect_.contains(pt)) {
        draggingMod_ = true;
        const float v = std::clamp((modWheelRect_.getBottom() - 36.0f - pt.y) / 86.0f, 0.0f, 1.0f);
        proc_.uiSetModWheel(v);
        repaint();
        return;
    }

    uint8_t vel = 100;
    const int key = hitTestKeybed(pt, vel);
    if (key >= 0) {
        activeMouseKey_ = key;
        proc_.uiSetKeybedKey(key, true, vel);
        repaint();
    }
}

void NordLead1Panel::mouseDrag(const juce::MouseEvent& e) {
    const auto pt = e.position;
    if (draggingKnob_ >= 0) {
        const float sens = e.mods.isShiftDown() ? 520.0f : 165.0f;
        const float nv = std::clamp(dragStartVal_ + (dragStartY_ - pt.y) / sens, 0.0f, 1.0f);
        proc_.uiSetKnobAdc(knobs_[size_t(draggingKnob_)].adcCh, nv);
        repaint();
        return;
    }
    if (draggingPitch_) {
        const float v = std::clamp((pt.x - pitchStickRect_.getCentreX()) / 36.0f, -1.0f, 1.0f);
        proc_.uiSetPitchStick(v);
        repaint();
        return;
    }
    if (draggingMod_) {
        const float v = std::clamp((modWheelRect_.getBottom() - 36.0f - pt.y) / 86.0f, 0.0f, 1.0f);
        proc_.uiSetModWheel(v);
        repaint();
        return;
    }
    if (activeMouseKey_ >= 0) {
        uint8_t vel = 100;
        const int key = hitTestKeybed(pt, vel);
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
        proc_.uiSetPitchStick(0.0f);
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
        if (!k.bounds.expanded(5.0f).contains(e.position)) continue;
        proc_.uiSetKnobAdc(k.adcCh, k.defaultVal);
        repaint();
        return;
    }
    if (modWheelRect_.contains(e.position)) {
        proc_.uiSetModWheel(0.0f);
        repaint();
    }
}

void NordLead1Panel::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    for (const auto& k : knobs_) {
        if (!k.bounds.expanded(5.0f).contains(e.position)) continue;
        float cur = k.defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) cur = p->load();
        const float step = e.mods.isShiftDown() ? 0.01f : 0.04f;
        proc_.uiSetKnobAdc(k.adcCh, std::clamp(cur + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
        repaint();
        return;
    }
    if (modWheelRect_.contains(e.position)) {
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        proc_.uiSetModWheel(std::clamp(snap_.modWheel + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
        repaint();
    }
}

bool NordLead1Panel::keyStateChanged(bool) {
    for (int i = 0; i < 24; ++i) {
        const bool down = juce::KeyPress::isKeyCurrentlyDown(kQwertyKeys[i]);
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
