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
constexpr float kPitchTravelPx = 28.0f;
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
// Authentic 1995 Clavia Nord Lead 1 powder-coated crimson steel palette
const juce::Colour chassisRedTop    { 0xFFCC2028 };
const juce::Colour chassisRedMid    { 0xFFBC1A22 };
const juce::Colour chassisRedBot    { 0xFF9C1219 };
const juce::Colour chassisRedDark   { 0xFF62090E };

// Subtly recessed oxblood-crimson module interiors for studio contrast on crimson steel
const juce::Colour moduleRedTop     { 0xFFA2141B };
const juce::Colour moduleRedBot     { 0xFF830E14 };
const juce::Colour moduleBorder     { 0xCCF5EBEB };
const juce::Colour moduleDivider    { 0x5CF6EAEA };

// Sleek obsidian-charcoal section header bars & top DAW bar
const juce::Colour topBarTop        { 0xFF1F2127 };
const juce::Colour topBarBot        { 0xFF121418 };
const juce::Colour headerTop        { 0xFF25282F };
const juce::Colour headerBot        { 0xFF14161B };
const juce::Colour subWindowBg      { 0xFF1A1B20 };

// Crisp silkscreen inks
const juce::Colour inkBright        { 0xFFFBFBFB };
const juce::Colour inkMuted         { 0xD4F0DCDC };
const juce::Colour inkLip           { 0xF2FFF6F6 };
const juce::Colour accentActive     { 0xFFFF7A80 };

// Authentic ruby LED & 7-segment phosphor tones
const juce::Colour rubyCore         { 0xFFFF3A3E };
const juce::Colour rubyGlow         { 0xFFFF1E24 };
const juce::Colour rubyGhost        { 0xFF2E0B0E };
const juce::Colour rubyHot          { 0xFFFFE0DE };
const juce::Colour ledGreen         { 0xFF39E67B };
const juce::Colour ledAmber         { 0xFFFFB830 };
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
    g.setColour(juce::Colour(0x9C000000));
    g.fillEllipse(center.x - radius - 1.1f, center.y - radius - 0.6f, (radius + 1.1f) * 2.0f, (radius + 1.1f) * 2.0f);

    juce::ColourGradient head(
        juce::Colour(0xFF4E525B), center.x - radius * 0.6f, center.y - radius * 0.7f,
        juce::Colour(0xFF181A1F), center.x + radius * 0.7f, center.y + radius * 0.8f, true);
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
    g.setColour(juce::Colour(0xDCFFF4F4));
    g.strokePath(ap, juce::PathStrokeType(1.45f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void drawMiniAdsrCurve(juce::Graphics& g, float x, float y, float width, float height, juce::Colour col) {
    juce::Path env;
    env.startNewSubPath(x, y);
    env.lineTo(x + width * 0.23f, y - height);
    env.lineTo(x + width * 0.48f, y - height * 0.50f);
    env.lineTo(x + width * 0.76f, y - height * 0.50f);
    env.lineTo(x + width, y);
    g.setColour(col);
    g.strokePath(env, juce::PathStrokeType(1.45f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void drawDiamond(juce::Graphics& g, float cx, float cy, float halfSize, juce::Colour col) {
    juce::Path d;
    d.startNewSubPath(cx, cy - halfSize);
    d.lineTo(cx + halfSize, cy);
    d.lineTo(cx, cy + halfSize);
    d.lineTo(cx - halfSize, cy);
    d.closeSubPath();
    g.setColour(col);
    g.fillPath(d);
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
    releaseAllHeldInputs();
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
    // 1. Clavia Crimson Powder-Coated Bent-Steel Chassis (2x resolution)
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
        grad.addColour(0.80, juce::Colour(0xFFA7141B));
        g.setGradientFill(grad);
        g.fillAll();

        // Subtle overhead softbox specular sheen across the powder-coat steel
        juce::ColourGradient softbox(
            juce::Colour(0x26FF9890), float(cw) * 0.48f, float(ch) * 0.14f,
            juce::Colour(0x00FF9890), float(cw) * 0.48f, float(ch) * 0.84f, true);
        g.setGradientFill(softbox);
        g.fillAll();

        // Ambient occlusion where matte-black end cheeks meet the steel chassis
        const float aoW = 24.0f * float(kTexScale);
        juce::ColourGradient aoL(juce::Colour(0x66000000), 0.0f, 0.0f, juce::Colour(0x00000000), aoW, 0.0f, false);
        g.setGradientFill(aoL);
        g.fillRect(0.0f, 0.0f, aoW, float(ch));

        juce::ColourGradient aoR(juce::Colour(0x66000000), float(cw), 0.0f, juce::Colour(0x00000000), float(cw) - aoW, 0.0f, false);
        g.setGradientFill(aoR);
        g.fillRect(float(cw) - aoW, 0.0f, aoW, float(ch));
    }
    // Fine anodized powder-coat micro-stipple using platform-independent PixelARGB
    {
        juce::Image::BitmapData bd(chassisCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < ch; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            for (int x = 0; x < cw; ++x) {
                const int delta = int(hash2d(x, y, 0x51A7u) & 7u) - 3;
                const uint8_t r = uint8_t(std::clamp(int(row[x].getRed()) + delta, 0, 255));
                const uint8_t gr = uint8_t(std::clamp(int(row[x].getGreen()) + delta, 0, 255));
                const uint8_t b = uint8_t(std::clamp(int(row[x].getBlue()) + delta, 0, 255));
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
                const float v = float(y) / float(wh - 1);
                for (int x = 0; x < ww; ++x) {
                    const float u = float(x) / float(ww - 1);
                    const float edge = isRight ? (1.0f - u) : u;
                    float bevel = 0.56f + 0.50f * std::sin(std::clamp(edge, 0.0f, 1.0f) * kPi * 0.88f);
                    if (edge > 0.88f) bevel *= 0.65f;
                    if (edge > 0.14f && edge < 0.28f) bevel += 0.14f;
                    bevel *= (1.06f - 0.18f * v);

                    const float grain = (hash01(x, y, isRight ? 0x621u : 0x519u) - 0.5f) * 5.0f;
                    const uint8_t r = uint8_t(std::clamp(31.0f * bevel + grain, 10.0f, 78.0f));
                    const uint8_t gr = uint8_t(std::clamp(33.0f * bevel + grain, 11.0f, 82.0f));
                    const uint8_t b = uint8_t(std::clamp(38.0f * bevel + grain, 13.0f, 90.0f));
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

    // 3. Swedish Speckled Granite Stone Mod Wheel (2x resolution, authentic coarse cool-grey stone)
    const int sw = 36 * kTexScale;
    const int sh = 160 * kTexScale;
    stoneWheelCache_ = juce::Image(juce::Image::ARGB, sw, sh, true);
    {
        juce::Image::BitmapData bd(stoneWheelCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < sh; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            for (int x = 0; x < sw; ++x) {
                const float nx = (float(x) - float(sw) * 0.5f) / (float(sw) * 0.5f);
                float sideBevel = 1.0f - 0.24f * nx * nx;
                if (std::fabs(nx) > 0.78f && std::fabs(nx) < 0.92f) sideBevel += 0.08f;

                const float fine = hash01(x, y, 0x777u);
                const float coarse = hash01(x / 2, y / 2, 0x888u);
                const float crystal = hash01(x / 3, y / 3, 0xA41u);
                const float vein = hash01(x / 6, y / 5, 0x999u);

                float base = 166.0f + (coarse - 0.5f) * 34.0f + (vein - 0.5f) * 18.0f;
                if (fine > 0.82f || crystal > 0.90f) base += 56.0f; // pale quartz fleck
                if (fine < 0.20f || crystal < 0.14f) base -= 74.0f; // dark biotite/mica mineral fleck

                const float lum = std::clamp(base * sideBevel, 24.0f, 246.0f);
                const uint8_t r = uint8_t(std::clamp(lum * 0.99f, 0.0f, 255.0f));
                const uint8_t gr = uint8_t(std::clamp(lum * 0.995f, 0.0f, 255.0f));
                const uint8_t b = uint8_t(std::clamp(lum * 1.015f, 0.0f, 255.0f));
                row[x].setARGB(255, r, gr, b);
            }
        }
    }

    // 4. Sculpted Horizontal Scandinavian Blonde Beechwood Pitch Stick (2x resolution)
    const int pw = 62 * kTexScale;
    const int ph = 32 * kTexScale;
    pitchWoodCache_ = juce::Image(juce::Image::ARGB, pw, ph, true);
    {
        juce::Image::BitmapData bd(pitchWoodCache_, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < ph; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            const float v = float(y) / float(ph - 1);
            const float ny = (v - 0.5f) * 2.0f;
            for (int x = 0; x < pw; ++x) {
                const float u = float(x) / float(pw - 1);
                const float nx = (u - 0.5f) * 2.0f;

                // Horizontal warm Scandinavian beechwood fibers & silky medullary rays
                const float warp = std::sin(u * 4.8f + v * 1.4f) * 0.55f;
                const float grain = std::sin((v * 11.0f + warp) * kPi) * 0.12f
                                  + std::sin((v * 34.0f + warp * 1.8f) * kPi) * 0.045f;
                const float ray = (hash01(x / 6, y / 2, 0xBEEFu) - 0.5f) * 0.09f;
                const float fiber = 0.58f + grain + ray;

                // Sculpted ergonomic Clavia beechwood saddle: smooth contoured center scoop + warm flared crowns
                const float edgeDark = 1.0f - 0.26f * std::pow(std::fabs(nx), 2.5f)
                                     - 0.34f * std::pow(std::fabs(ny), 2.2f);
                const float endFlare = std::exp(-std::pow(std::fabs(nx) - 0.70f, 2.0f) * 8.5f) * 0.16f;
                const float centerScoop = -std::exp(-(nx * nx * 5.2f + ny * ny * 3.0f)) * 0.12f;
                const float topLight = (1.0f - v) * 0.17f;
                const float shade = std::clamp(edgeDark + endFlare + centerScoop + topLight, 0.38f, 1.25f);

                const uint8_t r = uint8_t(std::clamp((202.0f + 38.0f * fiber) * shade, 56.0f, 250.0f));
                const uint8_t gr = uint8_t(std::clamp((156.0f + 34.0f * fiber) * shade, 40.0f, 220.0f));
                const uint8_t b = uint8_t(std::clamp((100.0f + 24.0f * fiber) * shade, 24.0f, 162.0f));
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
    scopeRect_  = { 778.0f, 5.0f, 286.0f, 28.0f };
    meterRect_  = { 1078.0f, 7.0f, 214.0f, 24.0f };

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
                      ButtonAccent accent = ButtonAccent::Standard) {
        buttons_.push_back({ bit, label, { x, y, w, h }, accent });
    };
    auto addLed = [&](int id, const char* label, float x, float y,
                      GlyphKind glyph = GlyphKind::None, bool labelAbove = false) {
        leds_.push_back({ id, label, { x, y }, glyph, labelAbove });
    };

    // 1. MASTER / PROGRAM / SLOTS (x = 40..334, y = 78..486)
    addKnob(nl1::NordLead1Board::ADC_MASTER_LEVEL, "MASTER LEVEL", 104.0f, 150.0f, 50.0f, false, 0.92f, "0", "10");
    displayRect_ = { 176.0f, 110.0f, 136.0f, 62.0f };
    addBtn(OpenAmNl1Processor::BTN_PROG_DOWN, "DOWN", 176.0f, 180.0f, 64.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_PROG_UP,   "UP",   248.0f, 180.0f, 64.0f, 22.0f);

    const char* slotNames[4] = { "SLOT A", "SLOT B", "SLOT C", "SLOT D" };
    for (int i = 0; i < 4; ++i) {
        const float sx = 55.0f + float(i) * 68.0f;
        addLed(16 + i, "", sx + 30.0f, 224.0f);
        addBtn(OpenAmNl1Processor::BTN_SLOT_A + i, slotNames[i], sx, 234.0f, 60.0f, 22.0f);
    }

    addLed(2, "", 153.0f, 270.0f);
    addLed(1, "", 289.0f, 270.0f);
    addBtn(OpenAmNl1Processor::BTN_SHIFT,   "SHIFT",  55.0f,  280.0f, 60.0f, 22.0f, ButtonAccent::ShiftWhiteFrame);
    addBtn(OpenAmNl1Processor::BTN_MANUAL,  "MANUAL", 123.0f, 280.0f, 60.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_STORE,   "STORE",  191.0f, 280.0f, 60.0f, 22.0f, ButtonAccent::StoreCrimson);
    addBtn(OpenAmNl1Processor::BTN_SPECIAL, "MORPH",  259.0f, 280.0f, 60.0f, 22.0f);

    addLed(23, "POLY",   64.0f, 326.0f);
    addLed(22, "LEGATO", 64.0f, 341.0f);
    addLed(21, "MONO",   64.0f, 356.0f);
    addBtn(OpenAmNl1Processor::BTN_VOICE_MODE, "MODE", 55.0f, 374.0f, 64.0f, 22.0f);

    addLed(20, "", 157.0f, 358.0f);
    addBtn(OpenAmNl1Processor::BTN_UNISON, "UNISON", 127.0f, 374.0f, 60.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_PORTAMENTO, "PORTA", 225.0f, 352.0f, 40.0f, false, 0.0f);
    addLed(24, "", 291.0f, 358.0f);
    addBtn(OpenAmNl1Processor::BTN_PORTA_AUTO, "AUTO", 263.0f, 374.0f, 56.0f, 22.0f);

    const char* octLabels[5] = { "-2", "-1", "0", "+1", "+2" };
    for (int i = 0; i < 5; ++i) {
        addLed(25 + i, octLabels[i], 68.0f + float(i) * 27.0f, 440.0f, GlyphKind::None, true);
    }
    addBtn(OpenAmNl1Processor::BTN_OCT_DOWN, "OCT -", 55.0f,  454.0f, 64.0f, 22.0f);
    addBtn(OpenAmNl1Processor::BTN_OCT_UP,   "OCT +", 125.0f, 454.0f, 64.0f, 22.0f);

    const char* mwLabels[4] = { "FLT", "O2", "FM", "L1" };
    for (int i = 0; i < 4; ++i) {
        addLed(30 + i, mwLabels[i], 221.0f + float(i) * 28.0f, 440.0f, GlyphKind::None, true);
    }
    addBtn(OpenAmNl1Processor::BTN_MOD_WHEEL_DEST, "MOD WHEEL", 209.0f, 454.0f, 110.0f, 22.0f);

    // 2. LFO 1 / LFO 2 ARPEGGIATOR / MODULATION ENVELOPE (x = 346..644)
    addKnob(nl1::NordLead1Board::ADC_LFO1_RATE, "RATE",   392.0f, 148.0f, 46.0f, false, 0.38f);
    addKnob(nl1::NordLead1Board::ADC_LFO1_AMT,  "AMOUNT", 462.0f, 148.0f, 46.0f, false, 0.00f);
    addLed(34, "", 520.0f, 119.0f, GlyphKind::WaveTri);
    addLed(35, "", 520.0f, 137.0f, GlyphKind::WaveSaw);
    addLed(36, "", 520.0f, 155.0f, GlyphKind::WaveSH);
    addBtn(OpenAmNl1Processor::BTN_LFO1_WAVE, "WAVE", 507.0f, 175.0f, 58.0f, 22.0f);

    addLed(38, "1+2",  582.0f, 116.0f);
    addLed(39, "OSC2", 582.0f, 130.0f);
    addLed(40, "FILT", 582.0f, 144.0f);
    addLed(41, "PW",   582.0f, 158.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO1_DEST, "DEST", 573.0f, 175.0f, 60.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_LFO2_RATE, "RATE",      392.0f, 287.0f, 46.0f, false, 0.45f);
    addKnob(nl1::NordLead1Board::ADC_LFO2_AMT,  "RANGE/AMT", 468.0f, 287.0f, 46.0f, false, 0.00f);
    addLed(10, "UP",    544.0f, 255.0f);
    addLed(11, "DOWN",  544.0f, 269.0f);
    addLed(12, "UP/DN", 544.0f, 283.0f);
    addLed(13, "RAND",  544.0f, 297.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO2_ARP_MODE, "ARP / LFO 2", 528.0f, 314.0f, 105.0f, 22.0f);

    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_ATK, "ATTACK", 385.0f, 428.0f, 44.0f, false, 0.05f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_DEC, "DECAY",  450.0f, 428.0f, 44.0f, false, 0.35f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_AMT, "AMOUNT", 516.0f, 428.0f, 44.0f, true,  0.50f, "-", "+");
    addLed(14, "OSC 2", 580.0f, 408.0f);
    addLed(15, "FM",    580.0f, 428.0f);
    addBtn(OpenAmNl1Processor::BTN_MOD_ENV_DEST, "DEST", 569.0f, 452.0f, 64.0f, 22.0f);

    // 3. OSCILLATORS 1 & 2 (x = 656..962, y = 78..486)
    addLed(3, "", 688.0f, 129.0f, GlyphKind::WaveTri);
    addLed(4, "", 688.0f, 152.0f, GlyphKind::WaveSaw);
    addLed(5, "", 688.0f, 175.0f, GlyphKind::WavePulse);
    addBtn(OpenAmNl1Processor::BTN_OSC1_WAVE, "OSC 1", 672.0f, 198.0f, 64.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_FM_AMT,  "FM AMT",  776.0f, 160.0f, 48.0f, false, 0.00f);
    addKnob(nl1::NordLead1Board::ADC_OSC_PW,  "P.WIDTH", 848.0f, 160.0f, 48.0f, false, 0.50f);
    addKnob(nl1::NordLead1Board::ADC_OSC_MIX, "OSC MIX", 920.0f, 160.0f, 48.0f, true,  0.50f, "1", "2");

    addLed(6, "", 688.0f, 276.0f, GlyphKind::WaveTri);
    addLed(7, "", 688.0f, 298.0f, GlyphKind::WaveSaw);
    addLed(8, "", 688.0f, 320.0f, GlyphKind::WavePulse);
    addLed(9, "", 688.0f, 342.0f, GlyphKind::WaveNoise);
    addBtn(OpenAmNl1Processor::BTN_OSC2_WAVE, "OSC 2", 672.0f, 368.0f, 64.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_OSC2_SEMI, "SEMITONES", 800.0f, 316.0f, 54.0f, true, 0.50f, "-24", "+24");
    addKnob(nl1::NordLead1Board::ADC_OSC2_FINE, "FINE TUNE", 902.0f, 316.0f, 54.0f, true, 0.50f, "-50", "+50");

    addLed(43, "", 748.0f, 430.0f);
    addBtn(OpenAmNl1Processor::BTN_OSC_SYNC, "SYNC", 696.0f, 446.0f, 104.0f, 24.0f);
    addLed(42, "", 874.0f, 430.0f);
    addBtn(OpenAmNl1Processor::BTN_OSC2_KBD_TRACK, "KBD TRACK", 822.0f, 446.0f, 104.0f, 24.0f);

    // 4. FILTER & FILTER ENVELOPE (x = 974..1276, y = 78..486)
    addLed(44, "", 1004.0f, 129.0f, GlyphKind::FilterLP);
    addLed(45, "", 1004.0f, 152.0f, GlyphKind::FilterBP);
    addLed(46, "", 1004.0f, 175.0f, GlyphKind::FilterHP);
    addBtn(OpenAmNl1Processor::BTN_FILTER_MODE, "MODE", 990.0f, 198.0f, 58.0f, 24.0f);

    addKnob(nl1::NordLead1Board::ADC_FILT_FREQ,    "FREQUENCY", 1096.0f, 160.0f, 54.0f, false, 0.78f);
    addKnob(nl1::NordLead1Board::ADC_FILT_RES,     "RESONANCE", 1172.0f, 160.0f, 46.0f, false, 0.12f);
    addKnob(nl1::NordLead1Board::ADC_FILT_ENV_AMT, "ENV AMT",   1238.0f, 160.0f, 46.0f, false, 0.45f);

    addKnob(nl1::NordLead1Board::ADC_FILT_ATK, "ATTACK",  1018.0f, 324.0f, 44.0f, false, 0.04f);
    addKnob(nl1::NordLead1Board::ADC_FILT_DEC, "DECAY",   1089.0f, 324.0f, 44.0f, false, 0.42f);
    addKnob(nl1::NordLead1Board::ADC_FILT_SUS, "SUSTAIN", 1160.0f, 324.0f, 44.0f, false, 0.55f);
    addKnob(nl1::NordLead1Board::ADC_FILT_REL, "RELEASE", 1231.0f, 324.0f, 44.0f, false, 0.35f);

    addLed(48, "", 1062.0f, 430.0f);
    addBtn(OpenAmNl1Processor::BTN_FILTER_KBD, "KBD TRACK", 1010.0f, 446.0f, 104.0f, 24.0f);
    addLed(47, "", 1188.0f, 430.0f);
    addBtn(OpenAmNl1Processor::BTN_FILTER_VEL, "VELOCITY",  1136.0f, 446.0f, 104.0f, 24.0f);

    // 5. AMPLIFIER (x = 1288..1480, y = 78..374) — lower-right exposes red steel brand corner
    addKnob(nl1::NordLead1Board::ADC_AMP_ATK, "ATTACK",  1340.0f, 146.0f, 44.0f, false, 0.02f);
    addKnob(nl1::NordLead1Board::ADC_AMP_DEC, "DECAY",   1428.0f, 146.0f, 44.0f, false, 0.48f);
    addKnob(nl1::NordLead1Board::ADC_AMP_SUS, "SUSTAIN", 1340.0f, 228.0f, 44.0f, false, 0.82f);
    addKnob(nl1::NordLead1Board::ADC_AMP_REL, "RELEASE", 1428.0f, 228.0f, 44.0f, false, 0.32f);
    addKnob(nl1::NordLead1Board::ADC_GAIN,    "GAIN",    1384.0f, 325.0f, 46.0f, false, 0.86f, "0", "10");

    // 6. LOWER PERFORMANCE DECK: Horizontal Beechwood Pitch Stick, Granite Mod Wheel, 49-Key Fatar Keybed
    controllerBayRect_ = { 40.0f,  514.0f, 224.0f, 182.0f };
    pitchStickRect_    = { 50.0f,  524.0f, 134.0f, 162.0f };
    modWheelRect_      = { 190.0f, 524.0f, 66.0f,  162.0f };
    keybedRect_        = { 280.0f, 516.0f, 1202.0f, 180.0f };
}

juce::Rectangle<float> NordLead1Panel::pitchTroughRect() const {
    return { pitchStickRect_.getX() + 6.0f, pitchStickRect_.getY() + 38.0f,
             pitchStickRect_.getWidth() - 12.0f, 66.0f };
}

juce::Rectangle<float> NordLead1Panel::modWheelSlotRect() const {
    return { modWheelRect_.getCentreX() - 18.0f, modWheelRect_.getY() + 14.0f, 36.0f, 114.0f };
}

void NordLead1Panel::modWheelGrooveBounds(float& outTopY, float& outBottomY) const {
    const auto slot = modWheelSlotRect();
    outTopY = slot.getY() + 16.0f;
    outBottomY = slot.getBottom() - 16.0f;
}

float NordLead1Panel::modWheelFromY(float y) const {
    float topY = 0.0f, botY = 0.0f;
    modWheelGrooveBounds(topY, botY);
    const float span = std::max(1.0f, botY - topY);
    return std::clamp((botY - y) / span, 0.0f, 1.0f);
}

float NordLead1Panel::pitchStickFromX(float x) const {
    const auto trough = pitchTroughRect();
    return std::clamp((x - trough.getCentreX()) / kPitchTravelPx, -1.0f, 1.0f);
}

juce::Rectangle<float> NordLead1Panel::utilButtonBounds(const juce::String& id) const {
    for (const auto& ub : utilBtns_) {
        if (ub.id == id) return ub.bounds;
    }
    return {};
}

juce::Rectangle<float> NordLead1Panel::hwButtonBounds(int hwBit) const {
    for (const auto& b : buttons_) {
        if (b.hwBit == hwBit) return b.bounds;
    }
    return {};
}

juce::Rectangle<float> NordLead1Panel::keyCenterRect(int key0to48) const {
    if (key0to48 < 0 || key0to48 >= 49) return {};
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();
    int wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (kIsBlackKey[k % 12]) {
            if (k == key0to48) return blackKeyRectFor(k, wi);
            continue;
        }
        if (k == key0to48) {
            return { keybedRect_.getX() + float(wi) * ww, keybedRect_.getY() + wh * 0.65f, ww, wh * 0.35f };
        }
        wi++;
    }
    return {};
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
    if (shiftLatched_ && (snap_.buttonMask & (1u << OpenAmNl1Processor::BTN_SHIFT)) == 0) {
        shiftLatched_ = false;
    }
    if (morphLatched_ && (snap_.buttonMask & (1u << OpenAmNl1Processor::BTN_SPECIAL)) == 0) {
        morphLatched_ = false;
    }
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

    const juce::Colour dotCol = snap_.romLoaded ? pal::ledGreen : juce::Colour(0xFFFF464A);
    g.setColour(dotCol.withAlpha(0.28f));
    g.fillEllipse(pill.getX() + 6.0f, pill.getCentreY() - 5.5f, 11.0f, 11.0f);
    g.setColour(dotCol);
    g.fillEllipse(pill.getX() + 8.5f, pill.getCentreY() - 3.0f, 6.0f, 6.0f);

    g.setFont(makeFont(tfMono_, 10.8f));
    g.setColour(snap_.romLoaded ? juce::Colour(0xFFD6E8DE) : juce::Colour(0xFFFF9A9C));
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

        juce::Colour topC(0xFF292D34);
        juce::Colour botC(0xFF1B1E24);
        juce::Colour borderC(0xFF474D58);
        if (hov) {
            topC = juce::Colour(0xFF3A3F48);
            botC = juce::Colour(0xFF272A31);
            borderC = juce::Colour(0xFF8C95A4);
        }
        if (isActiveScale) {
            topC = juce::Colour(0xFFC82028);
            botC = juce::Colour(0xFF881118);
            borderC = juce::Colour(0xFFFF8288);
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
            const juce::Colour mDot = snap_.expansion12Voice ? pal::ledGreen : pal::ledAmber;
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
        const float x = scopeRect_.getX() + scopeRect_.getWidth() * float(gx) / 8.0f;
        g.drawVerticalLine(int(x), scopeRect_.getY() + 3.0f, scopeRect_.getBottom() - 3.0f);
    }

    juce::Path wave;
    const float midY = scopeRect_.getCentreY();
    const float ampY = scopeRect_.getHeight() * 0.42f;
    for (int i = 0; i < OpenAmNl1Processor::kScopeSize; ++i) {
        const float x = scopeRect_.getX() + 3.0f
                      + (scopeRect_.getWidth() - 6.0f) * float(i) / float(OpenAmNl1Processor::kScopeSize - 1);
        const float y = midY - std::clamp(snap_.scopeL[size_t(i)], -1.0f, 1.0f) * ampY;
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
        g.setFont(makeFont(tfMono_, 9.4f));
        g.setColour(juce::Colour(0xFFA6ACB8));
        g.drawText(ch, int(meterRect_.getX()), int(y - 1.0f), 12, 10, juce::Justification::centredLeft);

        const int segs = 26;
        const float sx = meterRect_.getX() + 14.0f;
        const float sw = (meterRect_.getWidth() - 14.0f) / float(segs);
        const int litCount = int(std::lround(std::clamp(val, 0.0f, 1.0f) * float(segs)));
        for (int s = 0; s < segs; ++s) {
            const bool on = (s < litCount);
            juce::Colour col(0xFF2FE47E);
            if (s >= 18) col = pal::ledAmber;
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

    // Bent-steel upper bevel highlight & subtle sheet-metal crease
    juce::ColourGradient foldG(
        juce::Colour(0x3EFFB8B0), lipX, lipY,
        juce::Colour(0x00FFB8B0), lipX, lipY + 9.0f, false);
    g.setGradientFill(foldG);
    g.fillRect(lipX, lipY, lipW, 9.0f);

    g.setColour(juce::Colour(0x58FFA29C));
    g.fillRect(lipX, lipY + 0.5f, lipW, 1.2f);

    g.setColour(juce::Colour(0x64240204));
    g.fillRect(lipX, lipY + kFoldLipH - 1.8f, lipW, 1.8f);
    g.setColour(juce::Colour(0x2EFFABA5));
    g.fillRect(lipX, lipY + kFoldLipH, lipW, 1.0f);

    for (float sx : { 176.0f, 760.0f, 1344.0f }) {
        drawPhillipsScrew(g, { sx, lipY + 8.5f }, 4.0f);
    }

    // Authentic Nord Lead 1 rear-panel jack legends sized cleanly for legibility down to 75% scale
    struct JackMark { float x; const char* text; };
    static constexpr JackMark kJacks[] = {
        { 98.0f,   "PHONES" },
        { 258.0f,  "OUT L / MONO" },
        { 372.0f,  "OUT R" },
        { 518.0f,  "MIDI IN" },
        { 614.0f,  "MIDI OUT" },
        { 866.0f,  "CTRL PEDAL" },
        { 976.0f,  "SUSTAIN" },
        { 1154.0f, "PCMCIA" },
        { 1430.0f, "POWER" }
    };

    g.setFont(makeFont(tfSemiBold_, 10.4f));
    for (const auto& j : kJacks) {
        g.setColour(juce::Colour(0x9CFFF2F2));
        g.drawVerticalLine(int(j.x), lipY + 8.0f, lipY + 12.0f);
        g.setColour(pal::inkLip);
        g.drawText(j.text, int(j.x - 48.0f), int(lipY + 13.5f), 96, 13, juce::Justification::centred);
    }
}

void NordLead1Panel::drawSectionFrame(juce::Graphics& g, juce::Rectangle<float> r,
                                      const juce::String& title, bool drawAdsrIcon) const {
    // Subtle outer stamp shadow lifting the silkscreened module edge on the red steel body
    g.setColour(juce::Colour(0x32000000));
    g.fillRoundedRectangle(r.translated(0.0f, 1.8f).expanded(0.8f), 5.5f);

    // Subtly recessed satin crimson-oxblood interior on the iconic Clavia red steel body
    juce::ColourGradient plateGrad(
        pal::moduleRedTop, r.getX(), r.getY(),
        pal::moduleRedBot, r.getX(), r.getBottom(), false);
    g.setGradientFill(plateGrad);
    g.fillRoundedRectangle(r, 5.0f);

    // Subtle inner bevel shadow below the obsidian section header bar
    juce::ColourGradient subSh(
        juce::Colour(0x40000000), r.getX(), r.getY() + 22.0f,
        juce::Colour(0x00000000), r.getX(), r.getY() + 34.0f, false);
    g.setGradientFill(subSh);
    g.fillRect(r.getX() + 1.0f, r.getY() + 22.0f, r.getWidth() - 2.0f, 12.0f);

    // Sleek matte-obsidian Clavia header bar with crisp white uppercase condensed lettering
    const juce::Rectangle<float> hdr(r.getX(), r.getY(), r.getWidth(), 22.0f);
    juce::Path hp;
    hp.addRoundedRectangle(hdr.getX(), hdr.getY(), hdr.getWidth(), hdr.getHeight(), 5.0f, 5.0f, true, true, false, false);
    juce::ColourGradient hdrGrad(
        pal::headerTop, hdr.getX(), hdr.getY(),
        pal::headerBot, hdr.getX(), hdr.getBottom(), false);
    g.setGradientFill(hdrGrad);
    g.fillPath(hp);

    g.setColour(juce::Colour(0x2AFFFFFF));
    g.drawHorizontalLine(int(hdr.getY() + 1.0f), hdr.getX() + 4.0f, hdr.getRight() - 4.0f);

    g.setFont(makeFont(tfCondBold_, 12.8f));
    g.setColour(pal::inkBright);
    g.drawText(title, hdr.reduced(9.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft);

    if (drawAdsrIcon) {
        drawMiniAdsrCurve(g, hdr.getRight() - 40.0f, hdr.getBottom() - 5.5f, 32.0f, 10.0f, juce::Colour(0xE8FFFFFF));
    }

    // Crisp 1995 Clavia white silkscreen perimeter border
    g.setColour(pal::moduleBorder);
    g.drawRoundedRectangle(r, 5.0f, 1.15f);
}

void NordLead1Panel::drawBrandCorner(juce::Graphics& g) const {
    const juce::Rectangle<float> area(1288.0f, 386.0f, 192.0f, 96.0f);

    g.setFont(makeFont(tfJostSemi_, 28.0f));
    g.setColour(juce::Colour(0x60340407));
    g.drawText("OpenAM-NL1", area.withHeight(36.0f).translated(0.0f, 1.5f).toNearestInt(), juce::Justification::centred);
    g.setColour(pal::inkBright);
    g.drawText("OpenAM-NL1", area.withHeight(36.0f).toNearestInt(), juce::Justification::centred);

    g.setColour(juce::Colour(0xE8FFFFFF));
    g.fillRect(area.getX() + 6.0f, area.getY() + 42.0f, area.getWidth() - 12.0f, 1.5f);

    g.setFont(makeFont(tfCondBold_, 11.8f));
    g.setColour(juce::Colour(0xFAFFF8F8));
    g.drawText("VIRTUAL ANALOG SYNTHESIZER",
               int(area.getX()), int(area.getY() + 50.0f), int(area.getWidth()), 16,
               juce::Justification::centred);

    g.setFont(makeFont(tfMono_, 9.8f));
    g.setColour(juce::Colour(0xDCFFEAEA));
    const juce::String voiceTag = snap_.expansion12Voice ? "12-VOICE EXPANSION" : "4-VOICE STOCK";
    const juce::String romTag = snap_.romLoaded ? "v2.70" : "NO ROM";
    g.drawText(voiceTag + " | " + romTag,
               int(area.getX()), int(area.getY() + 70.0f), int(area.getWidth()), 14,
               juce::Justification::centred);
}

void NordLead1Panel::draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask) const {
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    const float t = std::max(3.6f, w * 0.165f);
    const float skew = 2.5f;

    auto makeHSeg = [&](float sy, float sw) {
        const float ox = (1.0f - (sy - y) / h) * skew;
        juce::Path p;
        const float x0 = x + ox + t * 0.65f;
        const float x1 = x + ox + sw - t * 0.65f;
        const float ym = sy + t * 0.5f;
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
        const float ox0 = (1.0f - (sy0 - y) / h) * skew;
        const float ox1 = (1.0f - (sy1 - y) / h) * skew;
        juce::Path p;
        const float xm0 = sx + ox0 + t * 0.5f;
        const float xm1 = sx + ox1 + t * 0.5f;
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
        g.setColour(juce::Colour(0x3CFF1A1E));
        g.strokePath(segs[i], juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0x8EFF282C));
        g.strokePath(segs[i], juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(pal::rubyCore);
        g.fillPath(segs[i]);
        g.setColour(juce::Colour(0x5CFFDEDE));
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
        juce::Colour(0xFF0B0305), bezel.getX(), bezel.getBottom(), false);
    g.setGradientFill(glassGrad);
    g.fillRoundedRectangle(bezel, 4.0f);

    if (snap_.displayRaw[0] || snap_.displayRaw[1]) {
        juce::ColourGradient glow(
            juce::Colour(0x32FF1820), bezel.getCentreX(), bezel.getCentreY(),
            juce::Colour(0x00FF1820), bezel.getX(), bezel.getY(), true);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(bezel, 4.0f);
    }

    draw7SegDigit(g, { bezel.getX() + 25.0f, bezel.getY() + 9.0f, 34.0f, 44.0f }, snap_.displayRaw[0]);
    draw7SegDigit(g, { bezel.getX() + 73.0f, bezel.getY() + 9.0f, 34.0f, 44.0f }, snap_.displayRaw[1]);

    juce::Path sheen;
    sheen.addRoundedRectangle(bezel.getX() + 2.0f, bezel.getY() + 2.0f,
                              bezel.getWidth() - 4.0f, bezel.getHeight() * 0.34f, 2.5f);
    juce::ColourGradient sg(juce::Colour(0x18FFFFFF), bezel.getX(), bezel.getY(),
                            juce::Colour(0x00FFFFFF), bezel.getX(), bezel.getY() + bezel.getHeight() * 0.36f, false);
    g.setGradientFill(sg);
    g.fillPath(sheen);

    g.setColour(juce::Colour(0xB8000000));
    g.drawRoundedRectangle(bezel.expanded(2.5f), 5.5f, 1.3f);
    g.setColour(juce::Colour(0x3CFFFFFF));
    g.drawHorizontalLine(int(bezel.getBottom() + 2.5f), bezel.getX() + 4.0f, bezel.getRight() - 4.0f);
}

void NordLead1Panel::drawHardwareLed(juce::Graphics& g, juce::Point<float> c, bool lit, float r) const {
    g.setColour(juce::Colour(0xB4000000));
    g.fillEllipse(c.x - r - 1.6f, c.y - r - 1.0f, (r + 1.6f) * 2.0f, (r + 1.6f) * 2.0f);
    g.setColour(juce::Colour(0xFF181B21));
    g.fillEllipse(c.x - r - 1.0f, c.y - r - 1.0f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);
    g.setColour(juce::Colour(0x36FFFFFF));
    g.drawEllipse(c.x - r - 1.0f, c.y - r - 1.0f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f, 0.65f);

    if (lit) {
        juce::ColourGradient halo(
            juce::Colour(0xA4FF262A), c.x, c.y,
            juce::Colour(0x00FF262A), c.x + r * 3.2f, c.y, true);
        g.setGradientFill(halo);
        g.fillEllipse(c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);

        juce::ColourGradient dome(
            pal::rubyHot, c.x - r * 0.25f, c.y - r * 0.25f,
            juce::Colour(0xFFDC1218), c.x + r, c.y + r, true);
        dome.addColour(0.45, pal::rubyCore);
        g.setGradientFill(dome);
        g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        return;
    }

    juce::ColourGradient offDome(
        juce::Colour(0xFF4B1E22), c.x - r * 0.3f, c.y - r * 0.3f,
        juce::Colour(0xFF180A0D), c.x + r, c.y + r, true);
    g.setGradientFill(offDome);
    g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    g.setColour(juce::Colour(0x46FFFFFF));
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
            // Clean textbook two-tooth Clavia sawtooth icon
            p.startNewSubPath(x, y + h - 1.0f);
            p.lineTo(x + w * 0.48f, y + 1.0f);
            p.lineTo(x + w * 0.48f, y + h - 1.0f);
            p.lineTo(x + w, y + 1.0f);
            p.lineTo(x + w, y + h - 1.0f);
            break;
        case GlyphKind::WavePulse:
            p.startNewSubPath(x, y + h - 1.0f);
            p.lineTo(x, y + 1.0f);
            p.lineTo(x + w * 0.50f, y + 1.0f);
            p.lineTo(x + w * 0.50f, y + h - 1.0f);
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
            p.lineTo(x + w * 0.50f, y + 1.5f);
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
    g.setColour(lit ? pal::inkBright : juce::Colour(0xC8D8DDE6));
    g.strokePath(p, juce::PathStrokeType(1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void NordLead1Panel::drawNordKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const {
    const auto r = k.bounds;
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;

    // 1. Calibrated radial white Clavia silkscreen tick scale
    const int numTicks = 11;
    for (int t = 0; t < numTicks; ++t) {
        const float frac = float(t) / float(numTicks - 1);
        const float a = (-135.0f + frac * 270.0f) * (kPi / 180.0f);
        const bool major = (t == 0 || t == numTicks - 1 || (k.bipolar && t == 5));
        const float r0 = rad + 3.0f;
        const float r1 = rad + (major ? 7.0f : 4.8f);
        g.setColour(major ? pal::inkBright : juce::Colour(0xC0F6E6E6));
        g.drawLine(c.x + std::sin(a) * r0, c.y - std::cos(a) * r0,
                   c.x + std::sin(a) * r1, c.y - std::cos(a) * r1,
                   major ? 1.55f : 1.0f);
    }

    // Endpoint hints positioned cleanly outside the +/-135-deg diagonal ticks (zero overlap)
    if (k.leftHint.isNotEmpty() || k.rightHint.isNotEmpty()) {
        const float hintY = c.y + (rad + 7.5f) * 0.72f - 1.0f;
        const float hintOffset = (rad + 8.5f) * 0.72f + 4.0f;
        g.setFont(makeFont(tfCondBold_, 9.0f));
        g.setColour(juce::Colour(0xE8FFF4F4));
        if (k.leftHint.isNotEmpty()) {
            g.drawText(k.leftHint, int(c.x - hintOffset - 22.0f), int(hintY), 22, 10, juce::Justification::centredRight);
        }
        if (k.rightHint.isNotEmpty()) {
            g.drawText(k.rightHint, int(c.x + hintOffset), int(hintY), 24, 10, juce::Justification::centredLeft);
        }
    }

    // 2. Soft studio cast shadow & recessed potentiometer bushing collar
    g.setColour(juce::Colour(0x74000000));
    g.fillEllipse(r.translated(2.6f, 5.0f).expanded(1.4f));
    g.setColour(juce::Colour(0x3C000000));
    g.fillEllipse(r.translated(4.2f, 7.8f).expanded(2.0f));

    g.setColour(juce::Colour(0xFF14161B));
    g.fillEllipse(r.expanded(1.8f));
    g.setColour(juce::Colour(0x38FFFFFF));
    g.drawEllipse(r.expanded(1.8f), 0.75f);

    // 3. Authentic Clavia 8-flute matte-charcoal Bakelite skirt with subtle facet catch-lights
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
        juce::Colour(0xFF4C505A), c.x - rad * 0.72f, c.y - rad * 0.72f,
        juce::Colour(0xFF0C0E12), c.x + rad * 0.78f, c.y + rad * 0.78f, false);
    skirtGrad.addColour(0.45, juce::Colour(0xFF252930));
    g.setGradientFill(skirtGrad);
    g.fillPath(skirt);

    for (int l = 0; l < lobes; ++l) {
        const float fa = angleRad + (float(l) + 0.5f) * (2.0f * kPi / float(lobes));
        const float light = std::max(0.0f, -std::sin(fa) * 0.65f - std::cos(fa) * 0.75f);
        if (light < 0.08f) continue;
        g.setColour(juce::Colours::white.withAlpha(light * 0.17f));
        g.drawLine(c.x + std::sin(fa) * (rad * 0.71f), c.y - std::cos(fa) * (rad * 0.71f),
                   c.x + std::sin(fa) * (rad * 0.93f), c.y - std::cos(fa) * (rad * 0.93f), 1.3f);
    }

    juce::Colour ringCol(0x90000000);
    if (hovered) ringCol = juce::Colour(0xD8FFFFFF);
    if (active) ringCol = pal::accentActive;
    g.setColour(ringCol);
    g.strokePath(skirt, juce::PathStrokeType(active ? 1.55f : 1.0f));

    // 4. Stepped chamfered crown & satin matte top cap
    const float capR = rad * 0.68f;
    const juce::Rectangle<float> capRect(c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(juce::Colour(0xA807080B));
    g.fillEllipse(capRect.expanded(1.4f));

    juce::ColourGradient capGrad(
        juce::Colour(0xFF40454F), c.x - capR * 0.58f, c.y - capR * 0.68f,
        juce::Colour(0xFF15181E), c.x + capR * 0.65f, c.y + capR * 0.75f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(capRect);

    juce::ColourGradient rimGrad(
        juce::Colour(0x6EFFFFFF), c.x - capR, c.y - capR,
        juce::Colour(0x00FFFFFF), c.x + capR * 0.45f, c.y + capR * 0.45f, false);
    g.setGradientFill(rimGrad);
    g.drawEllipse(capRect.reduced(0.55f), 1.15f);

    // 5. Iconic crisp white Clavia recessed pointer bar extending cleanly to outer edge
    const float pIn = capR * 0.12f;
    const float pOut = rad * 0.92f;
    const float x1 = c.x + std::sin(angleRad) * pIn;
    const float y1 = c.y - std::cos(angleRad) * pIn;
    const float x2 = c.x + std::sin(angleRad) * pOut;
    const float y2 = c.y - std::cos(angleRad) * pOut;

    g.setColour(juce::Colour(0xB0000000));
    g.drawLine(x1, y1, x2, y2, 4.3f);
    g.setColour(active ? pal::accentActive : pal::inkBright);
    g.drawLine(x1, y1, x2, y2, 2.55f);

    // 6. Crisp condensed white silkscreen label underneath
    g.setFont(makeFont(tfCondBold_, 10.9f));
    g.setColour(pal::inkBright);
    g.drawText(k.label, int(c.x - rad - 22.0f), int(r.getBottom() + 7.0f),
               int((rad + 22.0f) * 2.0f), 13, juce::Justification::centred);
}

void NordLead1Panel::drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered, bool latched) const {
    const auto r = b.bounds;

    // Authentic Nord Lead 1 crisp white border outline accent around SHIFT
    if (b.accent == ButtonAccent::ShiftWhiteFrame && !latched) {
        g.setColour(juce::Colour(0xE8FFFFFF));
        g.drawRoundedRectangle(r.expanded(1.8f), 4.0f, 1.45f);
    }

    g.setColour(juce::Colour(0xBC0A0C10));
    g.fillRoundedRectangle(r.expanded(1.2f), 3.6f);

    if (latched) {
        g.setColour(pal::ledAmber.withAlpha(0.38f));
        g.drawRoundedRectangle(r.expanded(2.1f), 4.4f, 3.2f);
        g.setColour(pal::ledAmber);
        g.drawRoundedRectangle(r.expanded(1.9f), 4.2f, 1.65f);
    }

    const auto cap = down ? r.translated(0.0f, 1.0f) : r;
    juce::Colour topC(0xFF2B2F37);
    juce::Colour botC(0xFF181B21);
    if (hovered) topC = juce::Colour(0xFF3E444F);
    if (down) {
        topC = juce::Colour(0xFF181A20);
        botC = juce::Colour(0xFF101216);
    }
    if (latched) {
        topC = hovered ? juce::Colour(0xFF664716) : juce::Colour(0xFF543A10);
        botC = juce::Colour(0xFF281A06);
    }
    if (b.accent == ButtonAccent::StoreCrimson) {
        topC = hovered ? juce::Colour(0xFFD62B34) : juce::Colour(0xFFB51E26);
        botC = juce::Colour(0xFF7A1218);
        if (down) {
            topC = juce::Colour(0xFF6E1217);
            botC = juce::Colour(0xFF470B0F);
        }
    }
    juce::ColourGradient grad(topC, cap.getX(), cap.getY(), botC, cap.getX(), cap.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(cap, 3.0f);

    if (!down) {
        g.setColour(juce::Colour(hovered ? 0x5EFFFFFF : 0x30FFFFFF));
        g.drawHorizontalLine(int(cap.getY() + 1.0f), cap.getX() + 3.0f, cap.getRight() - 3.0f);
    }

    juce::Colour rimCol(0x8CD8DCE4);
    if (b.accent == ButtonAccent::StoreCrimson) rimCol = juce::Colour(0xA4FFA6AA);
    if (hovered) rimCol = juce::Colour(0xECFFFFFF);
    if (latched) rimCol = pal::ledAmber;
    g.setColour(rimCol);
    g.drawRoundedRectangle(cap, 3.0f, latched ? 1.45f : 0.9f);

    if (latched) {
        const float px = cap.getX() + 7.0f;
        const float py = cap.getCentreY();
        g.setColour(pal::ledAmber.withAlpha(0.45f));
        g.fillEllipse(px - 4.2f, py - 4.2f, 8.4f, 8.4f);
        g.setColour(pal::ledAmber);
        g.fillEllipse(px - 2.1f, py - 2.1f, 4.2f, 4.2f);
        g.setColour(juce::Colour(0xFFFFF4D6));
        g.fillEllipse(px - 0.9f, py - 0.9f, 1.8f, 1.8f);
    }

    g.setFont(makeFont(tfCondBold_, 10.7f));
    juce::Colour textCol = pal::inkBright;
    if (down) textCol = juce::Colour(0xFFFFB2B6);
    if (latched) textCol = juce::Colour(0xFFFFF4D6);
    g.setColour(textCol);
    const auto textRect = latched ? cap.withTrimmedLeft(7.0f) : cap;
    g.drawText(b.label, textRect.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::drawControllerBay(juce::Graphics& g) const {
    const auto r = controllerBayRect_;

    // Recessed matte-black anodized aluminum controller bay set into the crimson wrap-around cheek
    g.setColour(juce::Colour(0x3CFFA8A4));
    g.drawRoundedRectangle(r.expanded(1.0f), 6.5f, 1.2f);

    juce::ColourGradient bayGrad(
        juce::Colour(0xFF21242B), r.getX(), r.getY(),
        juce::Colour(0xFF121418), r.getX(), r.getBottom(), false);
    g.setGradientFill(bayGrad);
    g.fillRoundedRectangle(r, 6.0f);

    g.setColour(juce::Colour(0xFF0A0B0E));
    g.drawRoundedRectangle(r, 6.0f, 1.5f);

    drawPhillipsScrew(g, { r.getX() + 9.0f, r.getY() + 9.0f }, 2.6f);
    drawPhillipsScrew(g, { r.getRight() - 9.0f, r.getY() + 9.0f }, 2.6f);
    drawPhillipsScrew(g, { r.getX() + 9.0f, r.getBottom() - 9.0f }, 2.6f);
    drawPhillipsScrew(g, { r.getRight() - 9.0f, r.getBottom() - 9.0f }, 2.6f);

    drawPitchStick(g);
    drawModWheel(g);
}

void NordLead1Panel::drawPitchStick(juce::Graphics& g) const {
    const auto r = pitchStickRect_;
    const auto trough = pitchTroughRect();

    // Deep milled horizontal pitch-bend movement trough
    g.setColour(juce::Colour(0xFF07080A));
    g.fillRoundedRectangle(trough.expanded(2.0f), 6.0f);

    juce::ColourGradient trGrad(
        juce::Colour(0xFF08090C), trough.getX(), trough.getY(),
        juce::Colour(0xFF191C22), trough.getX(), trough.getBottom(), false);
    g.setGradientFill(trGrad);
    g.fillRoundedRectangle(trough, 4.5f);

    // Horizontal recessed mechanical rail channel
    const juce::Rectangle<float> track(trough.getX() + 10.0f, trough.getCentreY() - 5.5f,
                                       trough.getWidth() - 20.0f, 11.0f);
    g.setColour(juce::Colour(0xFF030406));
    g.fillRoundedRectangle(track, 3.5f);
    g.setColour(juce::Colour(0x20FFFFFF));
    g.drawHorizontalLine(int(track.getBottom() + 0.5f), track.getX() + 3.0f, track.getRight() - 3.0f);

    // Zero-crossing center diamonds & -/+ silkscreen ticks above and below trough
    const float midX = trough.getCentreX();
    drawDiamond(g, midX, trough.getY() - 9.5f, 3.0f, juce::Colour(0xDCFFFFFF));
    drawDiamond(g, midX, trough.getBottom() + 9.5f, 3.0f, juce::Colour(0xDCFFFFFF));

    g.setFont(makeFont(tfCondBold_, 11.0f));
    g.setColour(pal::inkMuted);
    g.drawText("-", int(trough.getX() + 4.0f), int(trough.getBottom() + 3.0f), 16, 13, juce::Justification::centredLeft);
    g.drawText("+", int(trough.getRight() - 20.0f), int(trough.getBottom() + 3.0f), 16, 13, juce::Justification::centredRight);

    // Iconic Clavia HORIZONTAL sculpted blonde Scandinavian beechwood Pitch Stick
    const float bend = snap_.pitchStick;
    const float cx = midX + bend * kPitchTravelPx;
    const float cy = trough.getCentreY();
    const float pw = 58.0f;
    const float ph = 29.0f;
    const juce::Rectangle<float> stick(cx - pw * 0.5f, cy - ph * 0.5f, pw, ph);

    // Horizontal contoured hourglass/saddle profile (narrower sculpted waist at cx, flared rounded ends)
    auto makeHorizontalPaddle = [](juce::Rectangle<float> s) {
        juce::Path p;
        const float x0 = s.getX(), x1 = s.getRight();
        const float y0 = s.getY(), y1 = s.getBottom();
        const float xm = s.getCentreX();
        const float pinch = 3.8f;
        p.startNewSubPath(x0 + 7.0f, y0);
        p.quadraticTo(xm, y0 + pinch, x1 - 7.0f, y0);
        p.quadraticTo(x1, y0, x1, y0 + 7.5f);
        p.lineTo(x1, y1 - 7.5f);
        p.quadraticTo(x1, y1, x1 - 7.0f, y1);
        p.quadraticTo(xm, y1 - pinch, x0 + 7.0f, y1);
        p.quadraticTo(x0, y1, x0, y1 - 7.5f);
        p.lineTo(x0, y0 + 7.5f);
        p.quadraticTo(x0, y0, x0 + 7.0f, y0);
        p.closeSubPath();
        return p;
    };

    // Dynamic cast shadow inside trough & warm dark wood underside plinth giving real 3D height
    const juce::Path shadowPath = makeHorizontalPaddle(stick.translated(3.0f - bend * 5.0f, 6.5f));
    g.setColour(juce::Colour(0xBE000000));
    g.fillPath(shadowPath);

    // Dark anodized mechanical pivot collar beneath the wood saddle
    g.setColour(juce::Colour(0xFF14161B));
    g.fillRoundedRectangle(cx - 12.0f, cy - 8.5f, 24.0f, 17.0f, 4.0f);

    const juce::Path basePath = makeHorizontalPaddle(stick.translated(0.0f, 3.2f).expanded(0.6f, 0.5f));
    g.setColour(juce::Colour(0xFF563418));
    g.fillPath(basePath);

    const juce::Path paddlePath = makeHorizontalPaddle(stick);
    g.saveState();
    g.reduceClipRegion(paddlePath);
    g.drawImage(pitchWoodCache_, stick, juce::RectanglePlacement::stretchToFit);

    // Overhead satin sheen emphasizing the contoured beechwood saddle
    juce::ColourGradient crownHl(
        juce::Colour(0x42FFF6E6), stick.getX() + 4.0f, stick.getY() + 1.5f,
        juce::Colour(0x00FFF6E6), stick.getX() + 4.0f, stick.getBottom() - 2.0f, false);
    g.setGradientFill(crownHl);
    g.fillPath(paddlePath);
    g.restoreState();

    // Subtle recessed top edge specular rim along the sculpted beechwood saddle
    g.setColour(juce::Colour(0x34FFFFFF));
    g.drawHorizontalLine(int(stick.getY() + 2.2f), stick.getX() + 9.0f, stick.getRight() - 9.0f);

    const juce::Colour stickRim = (draggingPitch_ || hoverPitch_) ? pal::accentActive : juce::Colour(0x9CFFF0D2);
    g.setColour(stickRim);
    g.strokePath(paddlePath, juce::PathStrokeType((draggingPitch_ || hoverPitch_) ? 1.35f : 0.95f));

    g.setColour(juce::Colour(0xFF343943));
    g.drawRoundedRectangle(trough, 4.5f, 1.0f);

    g.setFont(makeFont(tfCondBold_, 10.8f));
    g.setColour(pal::inkBright);
    g.drawText("PITCH STICK", int(r.getX()), int(r.getBottom() - 20.0f), int(r.getWidth()), 15, juce::Justification::centred);
}

void NordLead1Panel::drawModWheel(juce::Graphics& g) const {
    const auto r = modWheelRect_;
    const auto slot = modWheelSlotRect();

    g.setColour(juce::Colour(0xFF060709));
    g.fillRoundedRectangle(slot.expanded(2.5f), 5.5f);

    g.saveState();
    juce::Path clipSlot;
    clipSlot.addRoundedRectangle(slot.reduced(1.0f), 4.0f);
    g.reduceClipRegion(clipSlot);

    // Scroll coarse speckled Swedish granite grain vertically with wheel rotation
    const float scrollOffset = (snap_.modWheel - 0.5f) * 30.0f;
    const juce::Rectangle<float> texRect(slot.getX() + 1.0f, slot.getY() - 24.0f - scrollOffset,
                                         slot.getWidth() - 2.0f, slot.getHeight() + 48.0f);
    g.drawImage(stoneWheelCache_, texRect, juce::RectanglePlacement::stretchToFit);

    // 3D cylindrical roll-off shading at top & bottom of the stone wheel
    juce::ColourGradient cylShade(
        juce::Colour(0xDC050608), slot.getX(), slot.getY(),
        juce::Colour(0xE6050608), slot.getX(), slot.getBottom(), false);
    cylShade.addColour(0.20, juce::Colour(0x28000000));
    cylShade.addColour(0.42, juce::Colour(0x26FFFFFF));
    cylShade.addColour(0.68, juce::Colour(0x26000000));
    g.setGradientFill(cylShade);
    g.fillRect(slot);

    // Carved tactile finger groove + refined crimson position stripe inside the notch
    float topY = 0.0f, botY = 0.0f;
    modWheelGrooveBounds(topY, botY);
    const float ny = botY - snap_.modWheel * (botY - topY);

    g.setColour(juce::Colour(0xDC050608));
    g.fillRoundedRectangle(slot.getX() + 2.5f, ny - 4.0f, slot.getWidth() - 5.0f, 8.0f, 2.0f);
    g.setColour(juce::Colour(0x52FFFFFF));
    g.drawHorizontalLine(int(ny + 4.1f), slot.getX() + 3.5f, slot.getRight() - 3.5f);
    g.setColour(juce::Colour(0xFFE2242C));
    g.fillRoundedRectangle(slot.getX() + 5.5f, ny - 1.1f, slot.getWidth() - 11.0f, 2.2f, 1.0f);
    g.restoreState();

    const juce::Colour slotRim = (draggingMod_ || hoverMod_) ? pal::accentActive : juce::Colour(0xFF424854);
    g.setColour(slotRim);
    g.drawRoundedRectangle(slot, 4.5f, (draggingMod_ || hoverMod_) ? 1.35f : 1.0f);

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
    // Deep burgundy velour felt dust strip tucked beneath the stepped crimson steel overhang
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

        if (down) {
            juce::ColourGradient pressGlow(
                juce::Colour(0x00FF242C), kr.getX(), kr.getBottom() - 40.0f,
                juce::Colour(0x28FF242C), kr.getX(), kr.getBottom() - 8.0f, false);
            g.setGradientFill(pressGlow);
            g.fillRoundedRectangle(kr, 2.8f);
        }

        g.setColour(juce::Colour(down ? 0x26FFFFFF : 0x58FFFFFF));
        g.drawVerticalLine(int(kr.getX() + 1.2f), kr.getY() + 10.0f, kr.getBottom() - 10.0f);
        g.setColour(juce::Colour(0x1E000000));
        g.drawVerticalLine(int(kr.getRight() - 1.2f), kr.getY() + 10.0f, kr.getBottom() - 10.0f);

        const float lipH = down ? 3.5f : 8.0f;
        const juce::Rectangle<float> lip(kr.getX() + 0.5f, kr.getBottom() - lipH, kr.getWidth() - 1.0f, lipH);
        g.setColour(down ? juce::Colour(0xFFB82E34) : juce::Colour(0xFFC8C0B4));
        g.fillRoundedRectangle(lip, 1.8f);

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

        // Place octave labels cleanly ABOVE the active ruby indicator bar so C3 never collides
        if (k % 12 == 0) {
            const int oct = 2 + k / 12;
            g.setFont(makeFont(tfMono_, 9.0f));
            g.setColour(down ? juce::Colour(0xFF9E1820) : juce::Colour(0xFF8E877E));
            g.drawText("C" + juce::String(oct), int(kr.getX()), int(kr.getBottom() - 31.0f),
                       int(kr.getWidth()), 12, juce::Justification::centred);
        }

        g.setColour(juce::Colour(0xFF232022));
        g.drawRoundedRectangle(kr, 2.8f, 0.85f);
        wi++;
    }

    // Pass 2: Sculpted glossy ebony black keys with authentic Fatar offsets & cast shadows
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
            down ? juce::Colour(0xFF52161C) : juce::Colour(0xFF2B2C32), kr.getX(), kr.getY(),
            down ? juce::Colour(0xFF24080C) : juce::Colour(0xFF0B0C0E), kr.getX(), kr.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(kr, 2.5f);

        const juce::Rectangle<float> face = kr.reduced(2.6f, 0.0f).withTrimmedBottom(down ? 5.5f : 11.5f);
        juce::ColourGradient fg2(
            down ? juce::Colour(0xFF8C1E26) : juce::Colour(0xFF3E4048), face.getX(), face.getY(),
            down ? juce::Colour(0xFF420D12) : juce::Colour(0xFF191B20), face.getX(), face.getBottom(), false);
        g.setGradientFill(fg2);
        g.fillRoundedRectangle(face, 1.8f);

        g.setColour(down ? juce::Colour(0xFFFF5256) : juce::Colour(0x3EFFFFFF));
        g.fillRect(face.getX() + 1.0f, face.getBottom() - 2.2f, face.getWidth() - 2.0f, 2.0f);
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
    if (k.adcCh == nl1::NordLead1Board::ADC_OSC_MIX) {
        const int osc2Pct = int(std::lround(std::clamp(v, 0.0f, 1.0f) * 100.0f));
        const int osc1Pct = 100 - osc2Pct;
        return "1:" + juce::String(osc1Pct) + "% / 2:" + juce::String(osc2Pct) + "%";
    }
    if (k.adcCh == nl1::NordLead1Board::ADC_MASTER_LEVEL || k.adcCh == nl1::NordLead1Board::ADC_GAIN) {
        return juce::String(v * 10.0f, 1) + " / 10";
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

    if (draggingPitch_ || hoverPitch_) {
        const int pct = int(std::lround(snap_.pitchStick * 100.0f));
        txt = "PITCH STICK : " + juce::String(pct > 0 ? "+" : "") + juce::String(pct) + "%";
        anchorX = pitchStickRect_.getCentreX();
        anchorY = pitchStickRect_.getY() - 26.0f;
        active = draggingPitch_;
    }
    if (txt.isEmpty() && (draggingMod_ || hoverMod_)) {
        const int pct = int(std::lround(snap_.modWheel * 100.0f));
        txt = "MOD WHEEL : " + juce::String(pct) + "%";
        anchorX = modWheelRect_.getCentreX();
        anchorY = modWheelRect_.getY() - 26.0f;
        active = draggingMod_;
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

    g.setColour(juce::Colour(0xEE121419));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(active ? pal::accentActive : juce::Colour(0xB8FFFFFF));
    g.drawRoundedRectangle(box, 4.0f, 1.05f);
    g.setFont(font);
    g.setColour(pal::inkBright);
    g.drawText(txt, box.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::paint(juce::Graphics& g) {
    // 1. Pre-rendered 2x Clavia crimson bent-steel body
    const juce::Rectangle<float> chassisDest(kCheekW, kTopBarH, float(kLogicalW) - kCheekW * 2.0f,
                                             float(kLogicalH) - kTopBarH);
    g.drawImage(chassisCache_, chassisDest, juce::RectanglePlacement::stretchToFit);

    // 2. Integrated top DAW bar & folded crimson top lip with rear jack legends
    drawTopStudioBar(g);
    drawTopFoldLip(g);

    // 3. Five balanced 1995 Clavia crimson synthesis modules with obsidian headers & crisp white framing
    drawSectionFrame(g, { 40.0f,   78.0f, 294.0f, 408.0f }, "MASTER / PROGRAM / SLOTS");
    drawSectionFrame(g, { 346.0f,  78.0f, 298.0f, 130.0f }, "LFO 1");
    drawSectionFrame(g, { 346.0f, 217.0f, 298.0f, 130.0f }, "LFO 2 / ARPEGGIATOR");
    drawSectionFrame(g, { 346.0f, 356.0f, 298.0f, 130.0f }, "MODULATION ENVELOPE", true);
    drawSectionFrame(g, { 656.0f,  78.0f, 306.0f, 408.0f }, "OSCILLATORS 1 & 2");
    drawSectionFrame(g, { 974.0f,  78.0f, 302.0f, 408.0f }, "FILTER & FILTER ENVELOPE");
    drawSectionFrame(g, { 1288.0f, 78.0f, 192.0f, 296.0f }, "AMPLIFIER", true);

    // Exposed bright Clavia red lower-right corner with signature OpenAM-NL1 logotype
    drawBrandCorner(g);

    // Recessed matte-charcoal sub-windows behind stacked LED selector groups for studio contrast
    for (const juce::Rectangle<float>& win : {
             juce::Rectangle<float>(55.0f,  317.0f, 64.0f, 49.0f),  // Voice mode (Poly/Legato/Mono)
             juce::Rectangle<float>(507.0f, 108.0f, 58.0f, 58.0f),  // LFO 1 wave
             juce::Rectangle<float>(573.0f, 108.0f, 60.0f, 58.0f),  // LFO 1 dest
             juce::Rectangle<float>(528.0f, 246.0f, 105.0f, 62.0f), // LFO 2 / Arp mode
             juce::Rectangle<float>(569.0f, 394.0f, 64.0f, 48.0f),  // Mod Env dest
             juce::Rectangle<float>(672.0f, 114.0f, 64.0f, 76.0f),  // OSC 1 wave
             juce::Rectangle<float>(672.0f, 262.0f, 64.0f, 98.0f),  // OSC 2 wave
             juce::Rectangle<float>(990.0f, 114.0f, 58.0f, 76.0f)   // Filter mode
         }) {
        g.setColour(pal::subWindowBg);
        g.fillRoundedRectangle(win, 4.0f);
        g.setColour(juce::Colour(0x52000000));
        g.drawRoundedRectangle(win, 4.0f, 1.0f);
        g.setColour(juce::Colour(0x28FFFFFF));
        g.drawHorizontalLine(int(win.getBottom()), win.getX() + 3.0f, win.getRight() - 3.0f);
    }

    // Internal silkscreen hairline sub-dividers aligned cleanly across columns
    g.setColour(pal::moduleDivider);
    g.drawHorizontalLine(211, 52.0f, 322.0f);
    g.drawHorizontalLine(311, 52.0f, 322.0f);
    g.drawHorizontalLine(406, 52.0f, 322.0f);
    g.drawVerticalLine(197, 415.0f, 478.0f);
    g.drawHorizontalLine(244, 668.0f, 950.0f);
    g.drawHorizontalLine(406, 668.0f, 950.0f);
    g.drawHorizontalLine(244, 986.0f, 1264.0f);
    g.drawHorizontalLine(406, 986.0f, 1264.0f);
    g.drawHorizontalLine(274, 1300.0f, 1468.0f);

    // Filter Envelope sub-header & crisp white mini ADSR curve
    g.setFont(makeFont(tfCondBold_, 10.6f));
    g.setColour(pal::inkBright);
    g.drawText("FILTER ENVELOPE", 990, 250, 134, 15, juce::Justification::centredLeft);
    drawMiniAdsrCurve(g, 1226.0f, 262.0f, 34.0f, 8.5f, juce::Colour(0xE8FFFFFF));

    // Amplifier output sub-header + live signal LED
    g.setFont(makeFont(tfCondBold_, 10.6f));
    g.setColour(pal::inkBright);
    g.drawText("OUTPUT", 1302, 281, 90, 14, juce::Justification::centredLeft);
    g.setFont(makeFont(tfCondBold_, 9.0f));
    g.setColour(pal::inkMuted);
    g.drawText("SIG", 1424, 281, 26, 14, juce::Justification::centredRight);
    {
        const float sig = std::max(snap_.peakL, snap_.peakR);
        const bool activeSig = sig > 0.015f;
        const bool clipSig = sig > 0.88f;
        const juce::Point<float> sc(1458.0f, 288.0f);
        g.setColour(juce::Colour(0x9C000000));
        g.fillEllipse(sc.x - 4.5f, sc.y - 4.5f, 9.0f, 9.0f);
        juce::Colour sigCol(0xFF1F3828);
        if (activeSig) {
            sigCol = clipSig ? juce::Colour(0xFFFF3238) : pal::ledGreen;
            g.setColour(sigCol.withAlpha(0.38f));
            g.fillEllipse(sc.x - 8.5f, sc.y - 8.5f, 17.0f, 17.0f);
        }
        g.setColour(sigCol);
        g.fillEllipse(sc.x - 3.3f, sc.y - 3.3f, 6.6f, 6.6f);
    }

    // Crisp white signal-flow arrows horizontally across LFO -> OSC -> FILTER -> AMP
    drawSignalArrow(g, 650.0f, 160.0f);
    drawSignalArrow(g, 968.0f, 160.0f);
    drawSignalArrow(g, 1282.0f, 160.0f);

    // 4. Recessed ruby 2-digit 7-segment display
    draw7SegDisplay(g, displayRect_);

    // 5. All 26 fluted Clavia knobs
    for (int i = 0; i < int(knobs_.size()); ++i) {
        float v = knobs_[size_t(i)].defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(knobs_[size_t(i)].paramId)) v = p->load();
        drawNordKnob(g, knobs_[size_t(i)], v, i == hoverKnob_, i == draggingKnob_);
    }

    // 6. All 27 tactile switches
    for (int i = 0; i < int(buttons_.size()); ++i) {
        const auto& b = buttons_[size_t(i)];
        const bool latched = (b.hwBit == OpenAmNl1Processor::BTN_SHIFT && shiftLatched_)
                          || (b.hwBit == OpenAmNl1Processor::BTN_SPECIAL && morphLatched_);
        const bool down = latched || ((b.hwBit >= 0) && ((snap_.buttonMask & (1u << b.hwBit)) != 0));
        drawTactileButton(g, b, down, i == hoverBtn_, latched);
    }

    // 7. All live firmware LEDs & waveform/filter glyphs
    g.setFont(makeFont(tfCondBold_, 9.8f));
    for (const auto& l : leds_) {
        const bool lit = (l.logicalId >= 0 && l.logicalId < 49) && ((snap_.ledMask & (1ULL << l.logicalId)) != 0);
        drawHardwareLed(g, l.pos, lit, 4.0f);
        if (l.glyph != GlyphKind::None) {
            drawGlyph(g, l.glyph, { l.pos.x + 10.0f, l.pos.y - 5.5f, 20.0f, 11.0f }, lit);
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

    // 8. Lower recessed performance deck: stepped crimson overhang, controller bay, and 49-key keybed
    g.setColour(pal::chassisRedDark);
    g.fillRect(kCheekW, kDeckBottomY + 4.0f, float(kLogicalW) - kCheekW * 2.0f, 5.0f);
    g.setColour(juce::Colour(0x38FFA8A4));
    g.fillRect(kCheekW, kDeckBottomY + 2.5f, float(kLogicalW) - kCheekW * 2.0f, 1.5f);

    const juce::Rectangle<float> keybedWell(274.0f, 507.0f, float(kLogicalW) - kCheekW - 274.0f, float(kLogicalH) - 507.0f);
    juce::ColourGradient wellG(
        juce::Colour(0xFF17191E), keybedWell.getX(), keybedWell.getY(),
        juce::Colour(0xFF0A0B0E), keybedWell.getX(), keybedWell.getBottom(), false);
    g.setGradientFill(wellG);
    g.fillRect(keybedWell);

    g.setColour(juce::Colour(0x22FFFFFF));
    g.fillRect(keybedWell.getX(), 697.5f, keybedWell.getWidth(), 1.0f);

    juce::ColourGradient cheekDrop(juce::Colour(0x88000000), 274.0f, 507.0f,
                                   juce::Colour(0x00000000), 283.0f, 507.0f, false);
    g.setGradientFill(cheekDrop);
    g.fillRect(274.0f, 507.0f, 9.0f, float(kLogicalH) - 507.0f);

    // Unifying Clavia crimson bottom trim flange along the front base edge
    g.setColour(pal::chassisRedMid);
    g.fillRect(274.0f, float(kLogicalH - 5), float(kLogicalW) - kCheekW - 274.0f, 5.0f);
    g.setColour(juce::Colour(0x38FFA6A0));
    g.fillRect(274.0f, float(kLogicalH - 5), float(kLogicalW) - kCheekW - 274.0f, 1.0f);

    drawControllerBay(g);
    drawKeybed(g);

    // 9. Sculpted matte-black 1995 Nord Lead 1 end cheeks drawn flush on top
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
    const bool np = pitchTroughRect().expanded(4.0f).contains(pt);
    const bool nm = modWheelSlotRect().expanded(4.0f).contains(pt);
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
    menu.setLookAndFeel(&getLookAndFeel());
    menu.addSectionHeader(k.label + " (" + formatKnobValue(k, cur) + ")");
    menu.addItem(1, "Reset to Default (" + formatKnobValue(k, k.defaultVal) + ")");
    menu.addItem(2, "Set to Minimum (0%)");
    menu.addItem(3, "Set to Center (50%)");
    menu.addItem(4, "Set to Maximum (100%)");

    const int adc = k.adcCh;
    const float defVal = k.defaultVal;
    juce::Component::SafePointer<NordLead1Panel> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
        [safeThis, adc, defVal](int choice) {
            if (safeThis == nullptr || choice <= 0) return;
            if (choice == 1) safeThis->proc_.uiSetKnobAdc(adc, defVal);
            if (choice == 2) safeThis->proc_.uiSetKnobAdc(adc, 0.0f);
            if (choice == 3) safeThis->proc_.uiSetKnobAdc(adc, 0.5f);
            if (choice == 4) safeThis->proc_.uiSetKnobAdc(adc, 1.0f);
            safeThis->refreshSnapshot();
        });
}

void NordLead1Panel::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    const auto pt = e.position;
    const bool rightClick = e.mods.isRightButtonDown() || e.mods.isPopupMenu();

    for (int i = 0; i < int(knobs_.size()); ++i) {
        if (!knobs_[size_t(i)].bounds.expanded(5.0f).contains(pt)) continue;
        if (rightClick) {
            showKnobContextMenu(i);
            return;
        }
        if (!e.mods.isLeftButtonDown()) return;
        draggingKnob_ = i;
        dragStartY_ = pt.y;
        dragStartVal_ = knobs_[size_t(i)].defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(knobs_[size_t(i)].paramId)) {
            dragStartVal_ = p->load();
        }
        repaint();
        return;
    }

    if (rightClick || !e.mods.isLeftButtonDown()) return;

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

    for (const auto& b : buttons_) {
        if (!b.bounds.contains(pt)) continue;

        // Latch SHIFT for single-mouse VSTi SHIFT + <button> and SHIFT + knob workflows
        if (b.hwBit == OpenAmNl1Processor::BTN_SHIFT) {
            if (morphLatched_) {
                morphLatched_ = false;
                proc_.uiPressButton(OpenAmNl1Processor::BTN_SPECIAL, false);
            }
            shiftLatched_ = !shiftLatched_;
            proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, shiftLatched_);
            refreshSnapshot();
            return;
        }

        // Latch MORPH (when SHIFT is not latched) so users can hold MORPH while turning knobs
        if (b.hwBit == OpenAmNl1Processor::BTN_SPECIAL && !shiftLatched_) {
            if ((proc_.getUiSnapshot().buttonMask & (1u << OpenAmNl1Processor::BTN_SHIFT)) != 0) {
                proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, false);
            }
            morphLatched_ = !morphLatched_;
            proc_.uiPressButton(OpenAmNl1Processor::BTN_SPECIAL, morphLatched_);
            refreshSnapshot();
            return;
        }

        if (morphLatched_) {
            morphLatched_ = false;
            proc_.uiPressButton(OpenAmNl1Processor::BTN_SPECIAL, false);
        }

        if (!shiftLatched_ && (proc_.getUiSnapshot().buttonMask & (1u << OpenAmNl1Processor::BTN_SHIFT)) != 0) {
            proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, false);
        }

        proc_.uiTapButton(b.hwBit);
        if (shiftLatched_) {
            shiftLatched_ = false;
            // Hold SHIFT 20 ms past the 45 ms target tap so firmware debouncing sees the full combo
            proc_.uiTapButton(OpenAmNl1Processor::BTN_SHIFT, 65);
        }
        refreshSnapshot();
        return;
    }

    if (pitchTroughRect().expanded(4.0f).contains(pt)) {
        draggingPitch_ = true;
        proc_.uiSetPitchStick(pitchStickFromX(pt.x));
        refreshSnapshot();
        return;
    }

    if (modWheelSlotRect().expanded(4.0f).contains(pt)) {
        draggingMod_ = true;
        const float nv = modWheelFromY(pt.y);
        modDragStartY_ = pt.y;
        modDragStartVal_ = nv;
        proc_.uiSetModWheel(nv);
        refreshSnapshot();
        return;
    }

    uint8_t vel = 100;
    const int key = hitTestKeybed(pt, vel);
    if (key >= 0) {
        activeMouseKey_ = key;
        proc_.uiSetKeybedKey(key, true, vel);
        refreshSnapshot();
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
        const float scale = e.mods.isShiftDown() ? 2.5f : 1.0f;
        const float v = std::clamp((pt.x - pitchTroughRect().getCentreX()) / (kPitchTravelPx * scale), -1.0f, 1.0f);
        proc_.uiSetPitchStick(v);
        refreshSnapshot();
        return;
    }
    if (draggingMod_) {
        const float nv = e.mods.isShiftDown()
            ? std::clamp(modDragStartVal_ + (modDragStartY_ - pt.y) / 360.0f, 0.0f, 1.0f)
            : modWheelFromY(pt.y);
        proc_.uiSetModWheel(nv);
        refreshSnapshot();
        return;
    }
    if (activeMouseKey_ >= 0) {
        uint8_t vel = 100;
        const int key = hitTestKeybed(pt, vel);
        if (key >= 0 && key != activeMouseKey_) {
            proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
            activeMouseKey_ = key;
            proc_.uiSetKeybedKey(key, true, vel);
            refreshSnapshot();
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
    if (activeMouseKey_ >= 0) {
        proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
        activeMouseKey_ = -1;
    }
    refreshSnapshot();
}

void NordLead1Panel::mouseDoubleClick(const juce::MouseEvent& e) {
    for (const auto& k : knobs_) {
        if (!k.bounds.expanded(5.0f).contains(e.position)) continue;
        proc_.uiSetKnobAdc(k.adcCh, k.defaultVal);
        repaint();
        return;
    }
    if (modWheelSlotRect().expanded(4.0f).contains(e.position)) {
        proc_.uiSetModWheel(0.0f);
        refreshSnapshot();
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
    if (modWheelSlotRect().expanded(4.0f).contains(e.position)) {
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        proc_.uiSetModWheel(std::clamp(snap_.modWheel + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
        refreshSnapshot();
    }
}

bool NordLead1Panel::keyStateChanged(bool) {
    bool handled = false;
    for (int i = 0; i < 24; ++i) {
        const bool down = juce::KeyPress::isKeyCurrentlyDown(kQwertyKeys[i]);
        if (down != qwertyDown_[size_t(i)]) {
            qwertyDown_[size_t(i)] = down;
            proc_.uiSetKeybedKey(12 + i, down, 105);
            handled = true;
        }
    }
    if (handled) refreshSnapshot();
    return handled;
}

void NordLead1Panel::focusLost(FocusChangeType) {
    releaseAllHeldInputs();
    refreshSnapshot();
}

void NordLead1Panel::releaseAllHeldInputs() {
    for (int i = 0; i < 24; ++i) {
        if (qwertyDown_[size_t(i)]) {
            qwertyDown_[size_t(i)] = false;
            proc_.uiSetKeybedKey(12 + i, false, 0);
        }
    }
    if (draggingPitch_) {
        draggingPitch_ = false;
        proc_.uiSetPitchStick(0.0f);
    }
    draggingMod_ = false;
    draggingKnob_ = -1;
    if (shiftLatched_) {
        shiftLatched_ = false;
        proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, false);
    }
    if (morphLatched_) {
        morphLatched_ = false;
        proc_.uiPressButton(OpenAmNl1Processor::BTN_SPECIAL, false);
    }
    if (activeMouseKey_ >= 0) {
        proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
        activeMouseKey_ = -1;
    }
}

void NordLead1Panel::openRomChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Clavia Nord Lead 1 EPROM (.bin, .rom, or .zip)",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"),
        "*.bin;*.rom;*.zip");
    juce::Component::SafePointer<NordLead1Panel> safeThis(this);
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& fc) {
            if (safeThis == nullptr) return;
            auto f = fc.getResult();
            if (f.existsAsFile()) {
                safeThis->proc_.loadRomFile(f);
                safeThis->refreshSnapshot();
            }
        });
}

void NordLead1Panel::openSysexChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Load Nord Lead 1 SysEx Bank / Patch (.syx)",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        "*.syx");
    juce::Component::SafePointer<NordLead1Panel> safeThis(this);
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& fc) {
            if (safeThis == nullptr) return;
            auto f = fc.getResult();
            if (f.existsAsFile()) {
                safeThis->proc_.loadSysexFile(f);
                safeThis->refreshSnapshot();
            }
        });
}

} // namespace nl1ui
