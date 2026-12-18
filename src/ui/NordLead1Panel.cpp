#include "ui/NordLead1Panel.h"
#include "NL1Fonts.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace nl1ui {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kCheekW = 14.0f;
constexpr float kTopBarH = 0.0f;
constexpr float kUtilH = 28.0f;
constexpr float kPitchTravelPx = 28.0f;
constexpr int kTexScale = 2;

// 1995 keyboard: light periwinkle modules, a dark cheek for master / program / wheels,
// and the red case with the wordmark above the keys.
constexpr float kPlateX = 16.0f;
constexpr float kPlateW = 214.0f;
constexpr float kModX = 242.0f;
constexpr float kModY = 16.0f;
constexpr float kModW = 668.0f;
constexpr float kModH = 360.0f;
constexpr float kKeyX = 242.0f;
constexpr float kKeyY = 396.0f;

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
// 1995 Clavia powder coat, sampled toward studio photos of the keyboard panel:
// a saturated signal red, lighter where the softbox hits, deeper toward the front lip.
const juce::Colour chassisRedTop    { 0xFFE23B32 };
const juce::Colour chassisRedMid    { 0xFFD12628 };
const juce::Colour chassisRedBot    { 0xFFB01A22 };
const juce::Colour chassisRedDark   { 0xFF7A1016 };

const juce::Colour silk             { 0xFFF4F1EF };
const juce::Colour moduleDivider    { 0xC8F4F1EF };

const juce::Colour topBarTop        { 0xFF2A2C31 };
const juce::Colour topBarBot        { 0xFF121316 };

const juce::Colour inkBright        { 0xFFF7F4F2 };
const juce::Colour inkMuted         { 0xD6E4DEDE };
const juce::Colour moduleInk        { 0xFF1A2034 };
const juce::Colour cheekInk         { 0xFFE6E4EC };
const juce::Colour logoInk          { 0xFF243056 };
const juce::Colour rule             { 0xFF1A1E2C };
const juce::Colour inkLip           { 0xF4F7F3F1 };
const juce::Colour inkShadow        { 0xCC000000 };
const juce::Colour accentActive     { 0xFFFFE7C2 };

const juce::Colour rubyCore         { 0xFFFF3A32 };
const juce::Colour rubyGhost        { 0xFF241012 };
const juce::Colour rubyHot          { 0xFFFFF4F1 };
const juce::Colour ledGreen         { 0xFF3DDC78 };
const juce::Colour ledAmber         { 0xFFFFB020 };
} // namespace pal

void blurAxis(juce::Image& src, juce::Image& dst, int radius, bool horizontal) {
    const int w = src.getWidth();
    const int h = src.getHeight();
    const int win = radius * 2 + 1;
    juce::Image::BitmapData srcData(src, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dstData(dst, juce::Image::BitmapData::writeOnly);

    if (horizontal) {
        for (int y = 0; y < h; ++y) {
            const auto* row = reinterpret_cast<const juce::PixelARGB*>(srcData.getLinePointer(y));
            auto* out = reinterpret_cast<juce::PixelARGB*>(dstData.getLinePointer(y));
            int accR = 0;
            int accG = 0;
            int accB = 0;
            for (int i = -radius; i <= radius; ++i) {
                const auto& px = row[std::clamp(i, 0, w - 1)];
                accR += px.getRed();
                accG += px.getGreen();
                accB += px.getBlue();
            }
            for (int x = 0; x < w; ++x) {
                out[x].setARGB(255,
                               uint8_t((accR + win / 2) / win),
                               uint8_t((accG + win / 2) / win),
                               uint8_t((accB + win / 2) / win));
                const auto& removePx = row[std::clamp(x - radius, 0, w - 1)];
                const auto& addPx = row[std::clamp(x + radius + 1, 0, w - 1)];
                accR += addPx.getRed() - removePx.getRed();
                accG += addPx.getGreen() - removePx.getGreen();
                accB += addPx.getBlue() - removePx.getBlue();
            }
        }
        return;
    }

    for (int x = 0; x < w; ++x) {
        int accR = 0;
        int accG = 0;
        int accB = 0;
        for (int i = -radius; i <= radius; ++i) {
            const auto* row = reinterpret_cast<const juce::PixelARGB*>(srcData.getLinePointer(std::clamp(i, 0, h - 1)));
            accR += row[x].getRed();
            accG += row[x].getGreen();
            accB += row[x].getBlue();
        }
        for (int y = 0; y < h; ++y) {
            auto* out = reinterpret_cast<juce::PixelARGB*>(dstData.getLinePointer(y));
            out[x].setARGB(255,
                           uint8_t((accR + win / 2) / win),
                           uint8_t((accG + win / 2) / win),
                           uint8_t((accB + win / 2) / win));
            const auto* removeRow = reinterpret_cast<const juce::PixelARGB*>(
                srcData.getLinePointer(std::clamp(y - radius, 0, h - 1)));
            const auto* addRow = reinterpret_cast<const juce::PixelARGB*>(
                srcData.getLinePointer(std::clamp(y + radius + 1, 0, h - 1)));
            accR += addRow[x].getRed() - removeRow[x].getRed();
            accG += addRow[x].getGreen() - removeRow[x].getGreen();
            accB += addRow[x].getBlue() - removeRow[x].getBlue();
        }
    }
}

void compositeBloom(juce::Image& frame, const juce::Image& bloom, float gain) {
    const int fw = frame.getWidth();
    const int fh = frame.getHeight();
    const int bw = bloom.getWidth();
    const int bh = bloom.getHeight();
    juce::Image::BitmapData frameData(frame, juce::Image::BitmapData::readWrite);
    juce::Image::BitmapData bloomData(bloom, juce::Image::BitmapData::readOnly);

    for (int y = 0; y < fh; ++y) {
        auto* frameRow = reinterpret_cast<juce::PixelARGB*>(frameData.getLinePointer(y));
        const float sy = (float(y) + 0.5f) * float(bh) / float(fh) - 0.5f;
        const int y0 = std::clamp(int(std::floor(sy)), 0, bh - 1);
        const int y1 = std::min(y0 + 1, bh - 1);
        const float fy = std::clamp(sy - std::floor(sy), 0.0f, 1.0f);
        const auto* row0 = reinterpret_cast<const juce::PixelARGB*>(bloomData.getLinePointer(y0));
        const auto* row1 = reinterpret_cast<const juce::PixelARGB*>(bloomData.getLinePointer(y1));
        for (int x = 0; x < fw; ++x) {
            const float sx = (float(x) + 0.5f) * float(bw) / float(fw) - 0.5f;
            const int x0 = std::clamp(int(std::floor(sx)), 0, bw - 1);
            const int x1 = std::min(x0 + 1, bw - 1);
            const float fx = std::clamp(sx - std::floor(sx), 0.0f, 1.0f);
            const float w00 = (1.0f - fx) * (1.0f - fy);
            const float w10 = fx * (1.0f - fy);
            const float w01 = (1.0f - fx) * fy;
            const float w11 = fx * fy;
            const float br = (row0[x0].getRed() * w00) + (row0[x1].getRed() * w10)
                           + (row1[x0].getRed() * w01) + (row1[x1].getRed() * w11);
            const float bg = (row0[x0].getGreen() * w00) + (row0[x1].getGreen() * w10)
                           + (row1[x0].getGreen() * w01) + (row1[x1].getGreen() * w11);
            const float bb = (row0[x0].getBlue() * w00) + (row0[x1].getBlue() * w10)
                           + (row1[x0].getBlue() * w01) + (row1[x1].getBlue() * w11);
            if (br + bg + bb < 36.0f) continue;
            frameRow[x].setARGB(255,
                                uint8_t(std::min(255, int(frameRow[x].getRed()) + int(br * gain))),
                                uint8_t(std::min(255, int(frameRow[x].getGreen()) + int(bg * gain))),
                                uint8_t(std::min(255, int(frameRow[x].getBlue()) + int(bb * gain))));
        }
    }
}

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

bool onModule(float x, float y) {
    return x >= kModX && x < kModX + kModW && y >= kModY && y < kModY + kModH;
}

juce::Colour printedInk(float x, float y) {
    return onModule(x, y) ? pal::moduleInk : pal::cheekInk;
}

void appendSvgPath(juce::Path& path, const char* d) {
    const char* p = d;
    char cmd = 0;
    float cx = 0.0f;
    float cy = 0.0f;
    auto skip = [&] {
        while (*p == ' ' || *p == ',') ++p;
    };
    auto num = [&] {
        skip();
        char* end = nullptr;
        const float v = std::strtof(p, &end);
        p = end != nullptr ? end : p;
        return v;
    };
    while (*p != 0) {
        skip();
        if (*p == 0) break;
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) cmd = *p++;
        if (cmd == 'M') {
            cx = num();
            cy = num();
            path.startNewSubPath(cx, cy);
            cmd = 'L';
        } else if (cmd == 'L') {
            cx = num();
            cy = num();
            path.lineTo(cx, cy);
        } else if (cmd == 'H') {
            cx = num();
            path.lineTo(cx, cy);
        } else if (cmd == 'V') {
            cy = num();
            path.lineTo(cx, cy);
        } else if (cmd == 'C') {
            const float x1 = num();
            const float y1 = num();
            const float x2 = num();
            const float y2 = num();
            const float x = num();
            const float y = num();
            path.cubicTo(x1, y1, x2, y2, x, y);
            cx = x;
            cy = y;
        } else if (cmd == 'Z' || cmd == 'z') {
            path.closeSubPath();
        } else {
            break;
        }
    }
}

juce::Path nordWordmarkPath() {
    static const char* kPaths[] = {
        "M134.714 28.8761H154.335V33.4338H134.714V28.8761Z",
        "M57.312 17.3249H62.1543V46.0426H57.312V17.3249Z",
        "M61.2632 20.8522C64.2964 18.3277 66.7992 17.3998 70.7437 17.3248C75.0012 17.2497 77.7896 18.2595 81.0132 21.0501L78.6465 25.3076C76.6878 22.633 74.3483 21.4731 71.043 21.5413C66.2075 21.6437 62.0657 25.3963 62.0657 30.1246L61.27 20.8454L61.2632 20.8522Z",
        "M99.1787 11H103.919V46.0426H99.1787V11Z",
        "M118.8 11H123.54V46.0426H118.8V11Z",
        "M178.764 31.0595H183.109V46.0427H178.764V31.0595Z",
        "M207.756 11H212V46.0426H207.756V11Z",
        "M4.8423 32.2467V46.0427H0V17.325H4.83549L4.80829 21.4938C7.6443 18.4849 10.6775 17.2772 15.0098 17.325C22.0556 17.4 27.5644 22.1079 28.7681 29.0741V46.0427H24.3883V30.7593C23.783 25.6762 19.716 22.0533 14.6153 22.0396C8.92288 22.026 4.98512 26.1334 4.78789 32.8676L4.83549 32.2399L4.8423 32.2467Z",
        "M33.1818 31.5984C33.1818 26.1537 37.582 21.7393 43.0092 21.7393C48.4364 21.7393 52.8366 26.1537 52.8366 31.5984C52.8366 37.0431 48.4364 41.4576 43.0092 41.4576C37.582 41.4576 33.1818 37.0431 33.1818 31.5984ZM28.7407 31.5984C28.7407 23.6906 35.1268 17.2839 43.0092 17.2839C50.8915 17.2839 57.2776 23.6906 57.2776 31.5984C57.2776 39.5062 50.8915 45.913 43.0092 45.913C35.1268 45.913 28.7407 39.5062 28.7407 31.5984Z",
        "M79.2384 31.6394C79.2384 26.1947 83.6386 21.7802 89.0658 21.7802C94.493 21.7802 98.8932 26.1947 98.8932 31.6394C98.8932 37.0841 94.493 41.4985 89.0658 41.4985C83.6386 41.4985 79.2384 37.0841 79.2384 31.6394ZM74.7974 31.6394C74.7974 23.7316 81.1835 17.3249 89.0658 17.3249C96.9481 17.3249 103.334 23.7316 103.334 31.6394C103.334 39.5472 96.9481 45.9539 89.0658 45.9539C81.1835 45.9539 74.7974 39.5472 74.7974 31.6394Z",
        "M187.85 31.7282C187.85 26.2835 192.25 21.8691 197.677 21.8691C203.104 21.8691 207.505 26.2835 207.505 31.7282C207.505 37.1729 203.104 41.5874 197.677 41.5874C192.25 41.5874 187.85 37.1729 187.85 31.7282ZM183.409 31.7282C183.409 23.8204 189.795 17.4137 197.677 17.4137C205.559 17.4137 211.946 23.8204 211.946 31.7282C211.946 39.636 205.559 46.0428 197.677 46.0428C189.795 46.0428 183.409 39.636 183.409 31.7282Z",
        "M159.116 31.6394C159.116 26.1947 163.516 21.7802 168.943 21.7802C174.37 21.7802 178.771 26.1947 178.771 31.6394C178.771 37.0841 174.37 41.4985 168.943 41.4985C163.516 41.4985 159.116 37.0841 159.116 31.6394ZM154.75 31.6394C154.75 23.7316 161.136 17.3249 169.018 17.3249C176.9 17.3249 183.286 23.7316 183.286 31.6394C183.286 39.5472 176.9 45.9539 169.018 45.9539C161.136 45.9539 154.75 39.5472 154.75 31.6394Z",
        "M148.758 36.6747C147.044 39.5608 143.902 41.4985 140.311 41.4985C134.884 41.4985 130.484 37.0841 130.484 31.6394C130.484 26.1947 134.884 21.7802 140.311 21.7802C145.738 21.7802 150.138 26.1947 150.138 31.6394H154.579C154.579 23.7316 148.193 17.3249 140.311 17.3249C132.429 17.3249 126.042 23.7316 126.042 31.6394C126.042 39.5472 132.429 45.9539 140.311 45.9539C146.411 45.9539 151.614 42.1126 153.654 36.7088L148.758 36.6747Z",
    };
    juce::Path out;
    for (const char* d : kPaths) appendSvgPath(out, d);
    return out;
}

template <size_t... Is>
constexpr std::array<uint32_t, sizeof...(Is)> makeIndexArray(std::index_sequence<Is...>) {
    return { static_cast<uint32_t>(Is)... };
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
    const int chassisH = kLogicalH - int(kTopBarH) - int(kUtilH);
    const int cw = innerW * kTexScale;
    const int ch = chassisH * kTexScale;
    chassisCache_ = juce::Image(juce::Image::ARGB, cw, ch, true, juce::SoftwareImageType());
    {
        juce::Graphics g(chassisCache_);
        juce::ColourGradient grad(
            juce::Colour(0xFFD22B2C), float(cw) * 0.42f, 0.0f,
            juce::Colour(0xFFC2252A), float(cw) * 0.55f, float(ch), false);
        grad.addColour(0.18, juce::Colour(0xFFD63334));
        grad.addColour(0.46, juce::Colour(0xFFD22B2C));
        grad.addColour(0.82, juce::Colour(0xFFC6282C));
        g.setGradientFill(grad);
        g.fillAll();

        // Key light: a large softbox above and left of center, plus a cool fill from the right.
        juce::ColourGradient softbox(
            juce::Colour(0x18FFF0EC), float(cw) * 0.34f, float(ch) * 0.08f,
            juce::Colour(0x00FFF0EC), float(cw) * 0.34f, float(ch) * 0.72f, true);
        g.setGradientFill(softbox);
        g.fillAll();

        juce::ColourGradient fillLight(
            juce::Colour(0x18FFD8D0), float(cw) * 0.86f, float(ch) * 0.62f,
            juce::Colour(0x00FFD8D0), float(cw) * 0.86f, float(ch) * 0.10f, true);
        g.setGradientFill(fillLight);
        g.fillAll();

        const float aoW = 28.0f * float(kTexScale);
        juce::ColourGradient aoL(juce::Colour(0x70000000), 0.0f, 0.0f, juce::Colour(0x00000000), aoW, 0.0f, false);
        g.setGradientFill(aoL);
        g.fillRect(0.0f, 0.0f, aoW, float(ch));

        juce::ColourGradient aoR(juce::Colour(0x70000000), float(cw), 0.0f, juce::Colour(0x00000000), float(cw) - aoW, 0.0f, false);
        g.setGradientFill(aoR);
        g.fillRect(float(cw) - aoW, 0.0f, aoW, float(ch));

        juce::ColourGradient frontFalloff(
            juce::Colour(0x00000000), 0.0f, float(ch) * 0.72f,
            juce::Colour(0x38000000), 0.0f, float(ch), false);
        g.setGradientFill(frontFalloff);
        g.fillRect(0.0f, float(ch) * 0.72f, float(cw), float(ch) * 0.28f);
    }
    // Powder-coat orange peel: fine grit plus a coarser cell so the steel is not a flat fill.
    {
        juce::Image::BitmapData bd(chassisCache_, juce::Image::BitmapData::readWrite);
        const float lightX = float(cw) * 0.36f;
        const float lightY = float(ch) * 0.12f;
        for (int y = 0; y < ch; ++y) {
            auto* row = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(y));
            for (int x = 0; x < cw; ++x) {
                const int grit = int(hash2d(x, y, 0x51A7u) & 15u) - 7;
                const int peel = int(hash2d(x >> 2, y >> 2, 0xC31u) & 11u) - 5;
                const float dx = (float(x) - lightX) / float(cw);
                const float dy = (float(y) - lightY) / float(ch);
                const float key = std::exp(-(dx * dx * 7.5f + dy * dy * 10.0f));
                const int lift = int(key * 8.0f);
                const uint8_t r = uint8_t(std::clamp(int(row[x].getRed()) + grit + peel + lift, 0, 255));
                const uint8_t gr = uint8_t(std::clamp(int(row[x].getGreen()) + grit / 2 + peel / 2 + lift / 3, 0, 255));
                const uint8_t b = uint8_t(std::clamp(int(row[x].getBlue()) + grit / 3 + int(key * 6.0f), 0, 255));
                row[x].setARGB(255, r, gr, b);
            }
        }
    }

    // 2. Authentic 1995 Nord Lead 1 Matte-Black Sculpted End Cheeks (2x resolution)
    auto makeEndCheek = [](bool isRight) -> juce::Image {
        const int ww = int(kCheekW) * kTexScale;
        const int wh = kLogicalH * kTexScale;
        juce::Image img(juce::Image::ARGB, ww, wh, true, juce::SoftwareImageType());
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
        for (float by : { 96.0f, 360.0f, 640.0f }) {
            drawPhillipsScrew(g, { bx, by }, 3.8f);
        }
        return img;
    };
    cheekLeftCache_ = makeEndCheek(false);
    cheekRightCache_ = makeEndCheek(true);
}

void NordLead1Panel::buildLayout() {
    knobs_.clear();
    buttons_.clear();
    leds_.clear();
    utilBtns_.clear();

    const float utilY = float(kLogicalH) - kUtilH;
    topBarRect_ = { kCheekW, utilY, float(kLogicalW) - kCheekW * 2.0f, kUtilH };
    scopeRect_  = { 560.0f, utilY + 4.0f, 210.0f, 20.0f };
    meterRect_  = { 782.0f, utilY + 4.0f, 200.0f, 20.0f };

    utilBtns_.push_back({ "load_rom", "LOAD ROM",  { 132.0f, utilY + 3.0f, 72.0f,  22.0f } });
    utilBtns_.push_back({ "mode_12v", "12V EXP",   { 208.0f, utilY + 3.0f, 108.0f, 22.0f } });
    utilBtns_.push_back({ "load_syx", "LOAD .SYX", { 320.0f, utilY + 3.0f, 76.0f,  22.0f } });
    utilBtns_.push_back({ "reset",    "RESET",     { 400.0f, utilY + 3.0f, 52.0f,  22.0f } });
    utilBtns_.push_back({ "scale75",  "75%",       { 1288.0f, utilY + 3.0f, 44.0f, 22.0f } });
    utilBtns_.push_back({ "scale100", "100%",      { 1336.0f, utilY + 3.0f, 50.0f, 22.0f } });
    utilBtns_.push_back({ "scale125", "125%",      { 1390.0f, utilY + 3.0f, 50.0f, 22.0f } });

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

    // Light modules in the hardware grid. Master, program, and the wheels
    // sit on the dark cheek to the left of the keys.
    addKnob(nl1::NordLead1Board::ADC_MASTER_LEVEL, "LEVEL", 118.0f, 48.0f, 32.0f, false, 0.92f);

    addKnob(nl1::NordLead1Board::ADC_LFO1_RATE, "RATE",   292.0f, 72.0f, 30.0f, false, 0.38f);
    addKnob(nl1::NordLead1Board::ADC_LFO1_AMT,  "AMOUNT", 340.0f, 72.0f, 30.0f, false, 0.00f);
    addLed(34, "", 368.0f, 50.0f, GlyphKind::WaveTri);
    addLed(35, "", 368.0f, 68.0f, GlyphKind::WaveSaw);
    addLed(36, "", 368.0f, 86.0f, GlyphKind::WaveSH);
    addBtn(OpenAmNl1Processor::BTN_LFO1_WAVE, "WAVE", 346.0f, 108.0f, 46.0f, 16.0f);
    addLed(38, "1+2",  412.0f, 48.0f);
    addLed(39, "OSC2", 412.0f, 66.0f);
    addLed(40, "FILT", 412.0f, 84.0f);
    addLed(41, "PW",   412.0f, 102.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO1_DEST, "DEST", 394.0f, 136.0f, 46.0f, 16.0f);

    addKnob(nl1::NordLead1Board::ADC_LFO2_RATE, "RATE", 292.0f, 238.0f, 30.0f, false, 0.45f);
    addKnob(nl1::NordLead1Board::ADC_LFO2_AMT,  "AMT",  340.0f, 238.0f, 30.0f, false, 0.00f);
    addLed(10, "OSC1+2", 400.0f, 214.0f);
    addLed(11, "AMP",    400.0f, 232.0f);
    addLed(12, "ARP UP", 400.0f, 250.0f);
    addLed(13, "RND ARP", 400.0f, 268.0f);
    addBtn(OpenAmNl1Processor::BTN_LFO2_ARP_MODE, "DEST", 292.0f, 300.0f, 50.0f, 16.0f);

    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_ATK, "ATK", 508.0f, 242.0f, 26.0f, false, 0.05f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_DEC, "DEC", 540.0f, 242.0f, 26.0f, false, 0.35f);
    addKnob(nl1::NordLead1Board::ADC_MOD_ENV_AMT, "AMT", 572.0f, 242.0f, 26.0f, true,  0.50f, "-", "+");
    addLed(14, "OSC2", 496.0f, 286.0f);
    addLed(15, "FM",   496.0f, 304.0f);
    addBtn(OpenAmNl1Processor::BTN_MOD_ENV_DEST, "DEST", 528.0f, 308.0f, 48.0f, 16.0f);

    addLed(3, "", 496.0f, 48.0f, GlyphKind::WaveTri);
    addLed(4, "", 496.0f, 68.0f, GlyphKind::WaveSaw);
    addLed(5, "", 496.0f, 88.0f, GlyphKind::WavePulse);
    addBtn(OpenAmNl1Processor::BTN_OSC1_WAVE, "OSC 1", 484.0f, 110.0f, 46.0f, 16.0f);
    addKnob(nl1::NordLead1Board::ADC_FM_AMT,  "FM",   542.0f, 66.0f, 26.0f, false, 0.00f);
    addKnob(nl1::NordLead1Board::ADC_OSC_PW,  "PW",   580.0f, 66.0f, 26.0f, false, 0.50f);
    addKnob(nl1::NordLead1Board::ADC_OSC_MIX, "MIX",  560.0f, 118.0f, 26.0f, true,  0.50f, "1", "2");

    addLed(6, "", 606.0f, 46.0f, GlyphKind::WaveTri);
    addLed(7, "", 606.0f, 64.0f, GlyphKind::WaveSaw);
    addLed(8, "", 606.0f, 82.0f, GlyphKind::WavePulse);
    addLed(9, "", 606.0f, 100.0f, GlyphKind::WaveNoise);
    addBtn(OpenAmNl1Processor::BTN_OSC2_WAVE, "OSC 2", 608.0f, 116.0f, 40.0f, 16.0f);
    addKnob(nl1::NordLead1Board::ADC_OSC2_SEMI, "SEMI", 656.0f, 70.0f, 28.0f, true, 0.50f, "-24", "+24");
    addKnob(nl1::NordLead1Board::ADC_OSC2_FINE, "FINE", 724.0f, 70.0f, 28.0f, true, 0.50f, "-50", "+50");
    addLed(43, "", 668.0f, 124.0f);
    addBtn(OpenAmNl1Processor::BTN_OSC_SYNC, "SYNC", 646.0f, 136.0f, 48.0f, 16.0f);
    addLed(42, "", 730.0f, 124.0f);
    addBtn(OpenAmNl1Processor::BTN_OSC2_KBD_TRACK, "KBD", 708.0f, 136.0f, 46.0f, 16.0f);

    addLed(44, "", 620.0f, 214.0f, GlyphKind::FilterLP);
    addLed(45, "", 620.0f, 232.0f, GlyphKind::FilterBP);
    addLed(46, "", 620.0f, 250.0f, GlyphKind::FilterHP);
    addBtn(OpenAmNl1Processor::BTN_FILTER_MODE, "TYPE", 606.0f, 270.0f, 44.0f, 16.0f);
    addKnob(nl1::NordLead1Board::ADC_FILT_FREQ,    "FREQ", 692.0f, 232.0f, 28.0f, false, 0.78f);
    addKnob(nl1::NordLead1Board::ADC_FILT_RES,     "RES",  736.0f, 232.0f, 28.0f, false, 0.12f);
    addKnob(nl1::NordLead1Board::ADC_FILT_ENV_AMT, "ENV",  780.0f, 232.0f, 28.0f, false, 0.45f);
    addKnob(nl1::NordLead1Board::ADC_FILT_ATK, "ATK", 682.0f, 308.0f, 22.0f, false, 0.04f);
    addKnob(nl1::NordLead1Board::ADC_FILT_DEC, "DEC", 716.0f, 308.0f, 22.0f, false, 0.42f);
    addKnob(nl1::NordLead1Board::ADC_FILT_SUS, "SUS", 750.0f, 308.0f, 22.0f, false, 0.55f);
    addKnob(nl1::NordLead1Board::ADC_FILT_REL, "REL", 784.0f, 308.0f, 22.0f, false, 0.35f);
    addLed(48, "", 848.0f, 214.0f);
    addBtn(OpenAmNl1Processor::BTN_FILTER_KBD, "KBD", 832.0f, 226.0f, 46.0f, 16.0f);
    addLed(47, "", 848.0f, 258.0f);
    addBtn(OpenAmNl1Processor::BTN_FILTER_VEL, "VEL", 832.0f, 270.0f, 46.0f, 16.0f);

    addKnob(nl1::NordLead1Board::ADC_AMP_ATK, "ATK",  772.0f, 78.0f, 22.0f, false, 0.02f);
    addKnob(nl1::NordLead1Board::ADC_AMP_DEC, "DEC",  798.0f, 78.0f, 22.0f, false, 0.48f);
    addKnob(nl1::NordLead1Board::ADC_AMP_SUS, "SUS",  824.0f, 78.0f, 22.0f, false, 0.82f);
    addKnob(nl1::NordLead1Board::ADC_AMP_REL, "REL",  850.0f, 78.0f, 22.0f, false, 0.32f);
    addKnob(nl1::NordLead1Board::ADC_GAIN,    "GAIN", 876.0f, 78.0f, 22.0f, false, 0.86f);

    displayRect_ = { 108.0f, 86.0f, 114.0f, 58.0f };
    addBtn(OpenAmNl1Processor::BTN_STORE,     "STORE", 22.0f, 96.0f, 52.0f, 20.0f, ButtonAccent::StoreCrimson);
    addBtn(OpenAmNl1Processor::BTN_PROG_DOWN, "DN",    22.0f, 122.0f, 32.0f, 16.0f);
    addBtn(OpenAmNl1Processor::BTN_PROG_UP,   "UP",    58.0f, 122.0f, 32.0f, 16.0f);

    const char* slotNames[4] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i) {
        const float sx = 22.0f + float(i) * 48.0f;
        addLed(16 + i, "", sx + 16.0f, 152.0f);
        addBtn(OpenAmNl1Processor::BTN_SLOT_A + i, slotNames[i], sx, 164.0f, 42.0f, 16.0f);
    }
    addBtn(OpenAmNl1Processor::BTN_SHIFT,  "SHIFT",  22.0f, 188.0f, 60.0f, 16.0f, ButtonAccent::ShiftWhiteFrame);
    addBtn(OpenAmNl1Processor::BTN_MANUAL, "MANUAL", 88.0f, 188.0f, 58.0f, 16.0f);
    addBtn(OpenAmNl1Processor::BTN_SPECIAL, "MORPH", 152.0f, 188.0f, 58.0f, 16.0f);

    addLed(23, "POLY",   40.0f, 230.0f, GlyphKind::None, true);
    addLed(22, "LEGATO", 104.0f, 230.0f, GlyphKind::None, true);
    addLed(21, "MONO",   170.0f, 230.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_VOICE_MODE, "MODE", 22.0f, 246.0f, 50.0f, 16.0f);
    addLed(20, "", 96.0f, 250.0f);
    addBtn(OpenAmNl1Processor::BTN_UNISON, "UNISON", 108.0f, 246.0f, 58.0f, 16.0f);

    addKnob(nl1::NordLead1Board::ADC_PORTAMENTO, "PORTA", 192.0f, 248.0f, 20.0f, false, 0.0f);
    addLed(24, "", 36.0f, 304.0f);
    addBtn(OpenAmNl1Processor::BTN_PORTA_AUTO, "AUTO", 22.0f, 318.0f, 48.0f, 16.0f);

    const char* octLabels[5] = { "-2", "-1", "0", "+1", "+2" };
    for (int i = 0; i < 5; ++i)
        addLed(25 + i, octLabels[i], 100.0f + float(i) * 18.0f, 304.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_OCT_DOWN, "OCT-", 86.0f, 318.0f, 40.0f, 16.0f);
    addBtn(OpenAmNl1Processor::BTN_OCT_UP,   "OCT+", 130.0f, 318.0f, 40.0f, 16.0f);

    const char* mwLabels[4] = { "FLT", "OSC2", "FM", "LFO1" };
    for (int i = 0; i < 4; ++i)
        addLed(30 + i, mwLabels[i], 40.0f + float(i) * 44.0f, 360.0f, GlyphKind::None, true);
    addBtn(OpenAmNl1Processor::BTN_MOD_WHEEL_DEST, "WHEEL", 22.0f, 374.0f, 176.0f, 16.0f);

    const float faceBottom = float(kLogicalH) - kUtilH;
    controllerBayRect_ = { kPlateX, kKeyY, kPlateW, faceBottom - kKeyY };
    pitchStickRect_    = { 32.0f, 430.0f, 100.0f, 58.0f };
    modWheelRect_      = { 148.0f, 418.0f, 52.0f, 176.0f };
    keybedRect_        = { kKeyX, kKeyY, float(kLogicalW) - kCheekW - kKeyX, faceBottom - kKeyY - 12.0f };
}

juce::Rectangle<float> NordLead1Panel::pitchTroughRect() const {
    return { pitchStickRect_.getX(), pitchStickRect_.getY() + 18.0f,
             pitchStickRect_.getWidth(), 36.0f };
}

juce::Rectangle<float> NordLead1Panel::modWheelSlotRect() const {
    return { modWheelRect_.getCentreX() - 12.0f, modWheelRect_.getY() + 18.0f, 24.0f, 126.0f };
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

void NordLead1Panel::drawUtilityStrip(juce::Graphics& g) const {
    juce::ColourGradient barGrad(
        juce::Colour(0xFF1A1C22), topBarRect_.getX(), topBarRect_.getY(),
        juce::Colour(0xFF0C0D10), topBarRect_.getX(), topBarRect_.getBottom(), false);
    g.setGradientFill(barGrad);
    g.fillRect(topBarRect_);
    g.setColour(juce::Colour(0xFF3A1216));
    g.fillRect(topBarRect_.getX(), topBarRect_.getY(), topBarRect_.getWidth(), 1.0f);

    g.setFont(makeFont(tfJostSemi_, 11.0f));
    g.setColour(juce::Colour(0xFFD7D9DE));
    g.drawText("OpenAM-NL1", int(topBarRect_.getX() + 8.0f), int(topBarRect_.getY()), 110, int(topBarRect_.getHeight()),
               juce::Justification::centredLeft);

    for (int i = 0; i < int(utilBtns_.size()); ++i) {
        const auto& ub = utilBtns_[size_t(i)];
        const bool hov = (i == hoverUtil_);
        const bool isActiveScale = (ub.id == "scale75" && std::fabs(activeScale_ - 0.75f) < 0.05f)
                                || (ub.id == "scale100" && std::fabs(activeScale_ - 1.00f) < 0.05f)
                                || (ub.id == "scale125" && std::fabs(activeScale_ - 1.25f) < 0.05f);
        const bool isMode = (ub.id == "mode_12v");

        juce::Colour topC(0xFF2A2E36);
        juce::Colour botC(0xFF16181C);
        juce::Colour borderC(0xFF3E4450);
        if (hov) {
            topC = juce::Colour(0xFF3A404A);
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
        g.fillRoundedRectangle(ub.bounds, 3.0f);
        g.setColour(borderC);
        g.drawRoundedRectangle(ub.bounds, 3.0f, 0.8f);

        juce::String lbl = ub.label;
        auto textRect = ub.bounds;
        if (isMode) {
            lbl = snap_.expansion12Voice ? "12V EXP" : "4V STOCK";
            const juce::Colour mDot = snap_.expansion12Voice ? pal::ledGreen : pal::ledAmber;
            g.setColour(mDot);
            g.fillEllipse(ub.bounds.getX() + 6.0f, ub.bounds.getCentreY() - 3.0f, 6.0f, 6.0f);
            textRect = ub.bounds.withTrimmedLeft(12.0f);
        }
        g.setFont(makeFont(tfSemiBold_, 9.4f));
        g.setColour(pal::inkBright);
        g.drawText(lbl, textRect.toNearestInt(), juce::Justification::centred);
    }

    g.setColour(juce::Colour(0xFF070608));
    g.fillRoundedRectangle(scopeRect_, 2.0f);
    juce::Path wave;
    const float midY = scopeRect_.getCentreY();
    const float ampY = scopeRect_.getHeight() * 0.38f;
    for (int i = 0; i < OpenAmNl1Processor::kScopeSize; ++i) {
        const float x = scopeRect_.getX() + 2.0f
                      + (scopeRect_.getWidth() - 4.0f) * float(i) / float(OpenAmNl1Processor::kScopeSize - 1);
        const float y = midY - std::clamp(snap_.scopeL[size_t(i)], -1.0f, 1.0f) * ampY;
        if (i == 0) {
            wave.startNewSubPath(x, y);
            continue;
        }
        wave.lineTo(x, y);
    }
    g.setColour(juce::Colour(0xFFFF3A3E));
    g.strokePath(wave, juce::PathStrokeType(1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    auto drawSegMeter = [&](float y, float val, const char* ch) {
        g.setFont(makeFont(tfMono_, 8.0f));
        g.setColour(juce::Colour(0xFFA6ACB8));
        g.drawText(ch, int(meterRect_.getX()), int(y), 10, 8, juce::Justification::centredLeft);
        const int segs = 22;
        const float sx = meterRect_.getX() + 12.0f;
        const float sw = (meterRect_.getWidth() - 12.0f) / float(segs);
        const int litCount = int(std::lround(std::clamp(val, 0.0f, 1.0f) * float(segs)));
        for (int s = 0; s < segs; ++s) {
            const bool on = (s < litCount);
            juce::Colour col(0xFF2FE47E);
            if (s >= 15) col = pal::ledAmber;
            if (s >= 19) col = juce::Colour(0xFFFF2C32);
            g.setColour(on ? col : col.withAlpha(0.16f));
            g.fillRect(sx + float(s) * sw, y, sw - 1.4f, 7.0f);
        }
    };
    drawSegMeter(meterRect_.getY() + 1.0f, snap_.peakL, "L");
    drawSegMeter(meterRect_.getY() + 10.0f, snap_.peakR, "R");
}

void NordLead1Panel::drawSectionFrame(juce::Graphics& g, juce::Rectangle<float> r,
                                      const juce::String& title, bool drawAdsrIcon) const {
    const bool light = onModule(r.getCentreX(), r.getCentreY());
    const auto ink = light ? pal::moduleInk : pal::cheekInk;
    auto font = makeFont(tfCondBold_, 10.0f);
    font.setExtraKerningFactor(0.08f);
    g.setFont(font);
    g.setColour(light ? pal::rule : juce::Colour(0x55E6E4EC));
    g.drawRect(r, 1.15f);
    g.setColour(ink);
    g.drawText(title, int(r.getX() + 6.0f), int(r.getY() + 3.0f), int(r.getWidth() - 12.0f), 12,
               juce::Justification::centredLeft);
    if (!drawAdsrIcon) return;
    drawMiniAdsrCurve(g, r.getRight() - 36.0f, r.getY() + 18.0f, 24.0f, 8.0f, ink);
}

void NordLead1Panel::drawBrandCorner(juce::Graphics& g) const {
    // The Clavia wordmark, navy on the red case, sitting just above the keys.
    juce::Path mark = nordWordmarkPath();
    const auto bounds = mark.getBounds();
    const float scale = 460.0f / bounds.getWidth();
    const float x = 980.0f;
    const float y = 248.0f;
    mark.applyTransform(juce::AffineTransform::scale(scale).translated(x - bounds.getX() * scale, y - bounds.getY() * scale));
    g.setColour(pal::logoInk);
    g.fillPath(mark);

    auto sub = makeFont(tfCondBold_, 12.0f);
    sub.setExtraKerningFactor(0.55f);
    g.setFont(sub);
    g.setColour(pal::logoInk);
    g.drawText("virtual analog", int(x), int(y + bounds.getHeight() * scale + 4.0f), 460, 16,
               juce::Justification::centred);
}

void NordLead1Panel::draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask, bool emissive) const {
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

    if (!emissive) {
        for (int i = 0; i < 7; ++i) {
            if ((mask & kBits[i]) != 0) continue;
            g.setColour(pal::rubyGhost);
            g.fillPath(segs[i]);
        }
    }
    for (int i = 0; i < 7; ++i) {
        if ((mask & kBits[i]) == 0) continue;
        if (emissive) {
            g.setColour(juce::Colour(0xFFFF4A42));
            g.strokePath(segs[i], juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colour(0xFFFFF6F3));
            g.fillPath(segs[i]);
            continue;
        }
        g.setColour(juce::Colour(0x44FF241C));
        g.strokePath(segs[i], juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(pal::rubyCore);
        g.fillPath(segs[i]);
        g.setColour(juce::Colour(0xCCFFF6F3));
        g.strokePath(segs[i], juce::PathStrokeType(0.7f));
    }

    const bool dp = (mask & 0x01u) != 0;
    const float dpx = x + w + 3.0f;
    const float dpy = y + h - t;
    if (emissive && dp) {
        g.setColour(juce::Colour(0xFFFFF6F3));
        g.fillEllipse(dpx - 1.0f, dpy - 1.0f, t + 2.0f, t + 2.0f);
        return;
    }
    if (emissive) return;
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
    g.setColour(juce::Colour(0x66000000));
    g.fillRoundedRectangle(bezel.translated(0.0f, 2.4f).expanded(3.0f), 4.0f);

    g.setColour(juce::Colour(0xFF07080C));
    g.fillRoundedRectangle(bezel.expanded(3.2f), 4.2f);

    juce::ColourGradient glassGrad(
        juce::Colour(0xFF2A0C10), bezel.getX(), bezel.getY(),
        juce::Colour(0xFF100406), bezel.getX(), bezel.getBottom(), false);
    glassGrad.addColour(0.45, juce::Colour(0xFF1A070A));
    g.setGradientFill(glassGrad);
    g.fillRoundedRectangle(bezel, 3.2f);

    juce::ColourGradient windowAO(
        juce::Colour(0x99000000), bezel.getX(), bezel.getY(),
        juce::Colour(0x00000000), bezel.getX(), bezel.getY() + 10.0f, false);
    g.setGradientFill(windowAO);
    g.fillRoundedRectangle(bezel, 3.2f);

    draw7SegDigit(g, { bezel.getX() + 25.0f, bezel.getY() + 9.0f, 34.0f, 44.0f }, snap_.displayRaw[0]);
    draw7SegDigit(g, { bezel.getX() + 73.0f, bezel.getY() + 9.0f, 34.0f, 44.0f }, snap_.displayRaw[1]);

    juce::ColourGradient sg(juce::Colour(0x38FFFFFF), bezel.getX(), bezel.getY(),
                            juce::Colour(0x00FFFFFF), bezel.getRight(), bezel.getY() + bezel.getHeight() * 0.55f, false);
    g.setGradientFill(sg);
    g.fillRoundedRectangle(bezel.reduced(1.5f).withHeight(bezel.getHeight() * 0.42f), 2.0f);

    g.setColour(juce::Colour(0x22FFFFFF));
    g.drawLine(bezel.getX() + 8.0f, bezel.getY() + 4.0f, bezel.getRight() - 18.0f, bezel.getY() + 9.0f, 1.1f);

    g.setColour(juce::Colour(0xFF05060A));
    g.drawRoundedRectangle(bezel.expanded(3.2f), 4.2f, 1.4f);
    g.setColour(juce::Colour(0x66FFFFFF));
    g.drawRoundedRectangle(bezel.expanded(3.2f).reduced(0.8f), 3.6f, 0.7f);
}

void NordLead1Panel::drawHardwareLed(juce::Graphics& g, juce::Point<float> c, bool lit, float r) const {
    g.setColour(juce::Colour(0x88000000));
    g.fillEllipse(c.x - r - 1.5f, c.y - r - 0.4f, (r + 1.5f) * 2.0f, (r + 1.8f) * 2.0f);

    g.setColour(juce::Colour(0xFF0C0E12));
    g.fillEllipse(c.x - r - 1.35f, c.y - r - 1.35f, (r + 1.35f) * 2.0f, (r + 1.35f) * 2.0f);
    juce::ColourGradient bezel(
        juce::Colour(0xFF8A909A), c.x - r, c.y - r,
        juce::Colour(0xFF2A2E36), c.x + r, c.y + r, true);
    g.setGradientFill(bezel);
    g.fillEllipse(c.x - r - 1.05f, c.y - r - 1.05f, (r + 1.05f) * 2.0f, (r + 1.05f) * 2.0f);
    g.setColour(juce::Colour(0xFF07080B));
    g.fillEllipse(c.x - r - 0.15f, c.y - r - 0.15f, (r + 0.15f) * 2.0f, (r + 0.15f) * 2.0f);

    juce::ColourGradient dome(
        lit ? pal::rubyHot : juce::Colour(0xFF5A2428),
        c.x - r * 0.35f, c.y - r * 0.45f,
        lit ? juce::Colour(0xFFB01018) : juce::Colour(0xFF240C10),
        c.x + r * 0.8f, c.y + r * 0.9f, true);
    if (lit) dome.addColour(0.42, pal::rubyCore);
    g.setGradientFill(dome);
    g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    g.setColour(juce::Colour(lit ? 0xE0FFFFFF : 0x55FFFFFF));
    g.fillEllipse(c.x - r * 0.42f, c.y - r * 0.62f, r * 0.55f, r * 0.36f);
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
    const bool light = onModule(r.getCentreX(), r.getCentreY());
    g.setColour(lit ? (light ? pal::moduleInk : pal::inkBright) : (light ? pal::moduleInk : juce::Colour(0xD0F4F1EF)));
    g.strokePath(p, juce::PathStrokeType(1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void NordLead1Panel::drawNordKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const {
    const auto r = k.bounds;
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;

    // Silkscreen end ticks only. The 1995 knobs are not printed with a full dial scale.
    auto drawEndTick = [&](float frac) {
        const float a = (-135.0f + frac * 270.0f) * (kPi / 180.0f);
        g.setColour(printedInk(c.x, c.y));
        g.drawLine(c.x + std::sin(a) * (rad + 2.4f), c.y - std::cos(a) * (rad + 2.4f),
                   c.x + std::sin(a) * (rad + 6.2f), c.y - std::cos(a) * (rad + 6.2f), 1.25f);
    };
    drawEndTick(0.0f);
    if (k.bipolar) drawEndTick(0.5f);
    drawEndTick(1.0f);

    // Endpoint hints positioned cleanly outside the +/-135-deg diagonal ticks (zero overlap)
    if (k.leftHint.isNotEmpty() || k.rightHint.isNotEmpty()) {
        g.setFont(makeFont(tfCondBold_, 8.0f));
        g.setColour(printedInk(c.x, c.y));
        const bool wide = k.leftHint.length() > 2 || k.rightHint.length() > 2;
        if (wide) {
            const juce::String range = k.leftHint + "  " + k.rightHint;
            g.drawText(range, int(c.x - 6.0f), int(r.getBottom() + 18.0f), 48, 10, juce::Justification::centred);
        }
        if (!wide && k.leftHint.isNotEmpty()) {
            g.drawText(k.leftHint, int(c.x - rad - 16.0f), int(c.y + rad * 0.15f), 14, 10, juce::Justification::centredRight);
        }
        if (!wide && k.rightHint.isNotEmpty()) {
            g.drawText(k.rightHint, int(c.x + rad + 2.0f), int(c.y + rad * 0.15f), 14, 10, juce::Justification::centredLeft);
        }
    }

    // Contact shadow and the dark bushing the knob sits in.
    g.setColour(juce::Colour(0x55000000));
    g.fillEllipse(r.translated(1.4f, 3.6f).expanded(2.4f));
    g.setColour(juce::Colour(0x28000000));
    g.fillEllipse(r.translated(2.8f, 6.4f).expanded(4.0f));

    g.setColour(juce::Colour(0xFF0A0C10));
    g.fillEllipse(r.expanded(2.0f));
    juce::ColourGradient bushing(
        juce::Colour(0xFF3A3E46), c.x - rad, c.y - rad,
        juce::Colour(0xFF101216), c.x + rad, c.y + rad, true);
    g.setGradientFill(bushing);
    g.fillEllipse(r.expanded(1.15f));

    const float angleRad = (-135.0f + value * 270.0f) * (kPi / 180.0f);
    const float sx = std::sin(angleRad);
    const float sy = -std::cos(angleRad);

    // Key light from the upper left. The body is a turned cylinder, brighter on the lit side.
    juce::ColourGradient body(
        hovered ? juce::Colour(0xFF6A707A) : juce::Colour(0xFF565C66),
        c.x - rad * 0.82f, c.y - rad * 0.88f,
        juce::Colour(0xFF07080B), c.x + rad * 0.9f, c.y + rad * 0.95f, false);
    body.addColour(0.38, juce::Colour(0xFF2C3138));
    body.addColour(0.70, juce::Colour(0xFF14171C));
    g.setGradientFill(body);
    g.fillEllipse(r);

    g.saveState();
    juce::Path bodyClip;
    bodyClip.addEllipse(r.reduced(0.6f));
    g.reduceClipRegion(bodyClip);
    g.setColour(juce::Colour(0x30FFFFFF));
    g.fillEllipse(c.x - rad * 1.15f, c.y - rad * 1.25f, rad * 1.35f, rad * 0.72f);
    for (int rib = 0; rib < 16; ++rib) {
        const float fa = angleRad + (float(rib) + 0.5f) * (2.0f * kPi / 16.0f);
        const float light = std::max(0.0f, -std::sin(fa) * 0.55f - std::cos(fa) * 0.84f);
        if (light < 0.2f) continue;
        g.setColour(juce::Colours::white.withAlpha(0.05f + light * 0.10f));
        g.drawLine(c.x + std::sin(fa) * rad * 0.22f, c.y - std::cos(fa) * rad * 0.22f,
                   c.x + std::sin(fa) * rad * 0.98f, c.y - std::cos(fa) * rad * 0.98f, 1.15f);
    }
    g.restoreState();

    g.setColour(hovered ? juce::Colour(0xCCFFFFFF) : juce::Colour(0x55FFFFFF));
    if (active) g.setColour(pal::accentActive.withAlpha(0.9f));
    g.drawEllipse(r.reduced(0.4f), active ? 1.35f : 0.8f);

    const float capR = rad * 0.70f;
    const juce::Rectangle<float> capRect(c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(juce::Colour(0xFF050608));
    g.fillEllipse(capRect.expanded(1.3f));

    juce::ColourGradient capGrad(
        juce::Colour(0xFF727886), c.x - capR * 0.55f, c.y - capR * 0.72f,
        juce::Colour(0xFF101318), c.x + capR * 0.62f, c.y + capR * 0.78f, true);
    capGrad.addColour(0.28, juce::Colour(0xFF4A515C));
    capGrad.addColour(0.62, juce::Colour(0xFF1A1E24));
    g.setGradientFill(capGrad);
    g.fillEllipse(capRect);

    g.saveState();
    juce::Path capClip;
    capClip.addEllipse(capRect);
    g.reduceClipRegion(capClip);
    g.setColour(juce::Colour(0x88FFFFFF));
    g.fillEllipse(c.x - capR * 0.48f, c.y - capR * 0.70f, capR * 0.42f, capR * 0.24f);
    g.setColour(juce::Colour(0x22FFFFFF));
    g.fillEllipse(c.x - capR * 0.22f, c.y - capR * 0.28f, capR * 0.85f, capR * 0.40f);
    g.setColour(juce::Colour(0x66000000));
    g.fillEllipse(c.x - capR * 0.15f, c.y + capR * 0.25f, capR * 1.15f, capR * 0.70f);
    g.restoreState();

    // Painted indicator slot: a dark groove with a white inlay and a lit edge.
    const float pIn = capR * 0.16f;
    const float pOut = rad * 0.94f;
    const float x1 = c.x + sx * pIn;
    const float y1 = c.y + sy * pIn;
    const float x2 = c.x + sx * pOut;
    const float y2 = c.y + sy * pOut;
    const float px = std::cos(angleRad);
    const float py = std::sin(angleRad);
    const float slotW = std::max(2.4f, rad * 0.11f);
    g.setColour(juce::Colour(0xFF050608));
    g.drawLine(x1, y1, x2, y2, slotW + 1.6f);
    g.setColour(pal::inkBright);
    g.drawLine(x1, y1, x2, y2, slotW);
    g.setColour(juce::Colour(0x99FFFFFF));
    g.drawLine(x1 + px * 0.45f, y1 + py * 0.45f, x2 + px * 0.45f, y2 + py * 0.45f, 0.7f);

    auto labelFont = makeFont(tfCondBold_, 10.6f);
    labelFont.setExtraKerningFactor(0.04f);
    g.setFont(labelFont);
    const int labelX = int(c.x - rad - 8.0f);
    const int labelW = int((rad + 8.0f) * 2.0f);
    const int labelY = int(r.getBottom() + 6.0f);
    const auto labelInk = printedInk(c.x, c.y);
    g.setColour(labelInk.withAlpha(0.35f));
    g.drawText(k.label, labelX + 1, labelY + 1, labelW, 13, juce::Justification::centred);
    g.setColour(labelInk);
    g.drawText(k.label, labelX, labelY, labelW, 13, juce::Justification::centred);
}

void NordLead1Panel::drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered, bool latched) const {
    const auto r = b.bounds;

    if (b.accent == ButtonAccent::ShiftWhiteFrame && !latched) {
        g.setColour(pal::silk);
        g.drawRoundedRectangle(r.expanded(2.2f), 3.2f, 1.25f);
    }
    if (latched) {
        g.setColour(pal::ledAmber.withAlpha(0.55f));
        g.drawRoundedRectangle(r.expanded(2.4f), 3.4f, 1.6f);
    }

    g.setColour(juce::Colour(0xCC000000));
    g.fillRoundedRectangle(r.translated(0.0f, 1.4f).expanded(0.8f), 2.4f);
    g.setColour(juce::Colour(0xFF07080B));
    g.fillRoundedRectangle(r.expanded(1.1f), 2.6f);

    const auto cap = down ? r.reduced(0.4f).translated(0.0f, 0.9f) : r;
    juce::Colour topC(0xFF3A3E46);
    juce::Colour botC(0xFF16181C);
    if (hovered) topC = juce::Colour(0xFF4A505A);
    if (down) {
        topC = juce::Colour(0xFF1A1C22);
        botC = juce::Colour(0xFF101216);
    }
    if (latched) {
        topC = juce::Colour(0xFF6A4A16);
        botC = juce::Colour(0xFF2A1C08);
    }
    if (b.accent == ButtonAccent::StoreCrimson && !latched) {
        topC = juce::Colour(0xFFE23A32);
        botC = juce::Colour(0xFF8E1418);
    }
    juce::ColourGradient grad(topC, cap.getX(), cap.getY(), botC, cap.getX(), cap.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(cap, 2.2f);

    if (!down) {
        g.setColour(juce::Colour(hovered ? 0x70FFFFFF : 0x38FFFFFF));
        g.drawHorizontalLine(int(cap.getY() + 1.0f), cap.getX() + 2.5f, cap.getRight() - 2.5f);
    }
    g.setColour(juce::Colour(down ? 0x18000000 : 0x66000000));
    g.drawHorizontalLine(int(cap.getBottom() - 1.5f), cap.getX() + 2.5f, cap.getRight() - 2.5f);

    g.setColour(latched ? pal::ledAmber : juce::Colour(hovered ? 0xEEFFFFFF : 0x88C8CCD4));
    g.drawRoundedRectangle(cap, 2.2f, latched ? 1.2f : 0.75f);

    auto font = makeFont(tfCondBold_, 10.4f);
    font.setExtraKerningFactor(0.03f);
    g.setFont(font);
    juce::Colour textCol = pal::inkBright;
    if (down) textCol = juce::Colour(0xFFE7D6D4);
    if (latched) textCol = juce::Colour(0xFFFFF6E4);
    const auto legend = cap.translated(0.0f, down ? 0.4f : -0.3f);
    g.setColour(juce::Colour(0x99000000));
    g.drawText(b.label, legend.translated(0.0f, 0.7f).toNearestInt(), juce::Justification::centred);
    g.setColour(textCol);
    g.drawText(b.label, legend.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::drawControllerBay(juce::Graphics& g) const {
    const auto r = controllerBayRect_;

    // Front lip of the red case. The stick and wheel sit in their own slots.
    juce::Path redCut;
    redCut.startNewSubPath(r.getX(), r.getBottom() - 40.0f);
    redCut.lineTo(r.getRight(), r.getBottom());
    redCut.lineTo(r.getX(), r.getBottom());
    redCut.closeSubPath();
    juce::ColourGradient redG(
        pal::chassisRedTop, r.getX(), r.getBottom() - 40.0f,
        pal::chassisRedDark, r.getX() + 40.0f, r.getBottom(), false);
    g.setGradientFill(redG);
    g.fillPath(redCut);

    g.setColour(juce::Colour(0x55FFFFFF));
    g.drawLine(r.getX() + 1.0f, r.getY() + 1.0f, r.getRight() - 1.0f, r.getY() + 1.0f, 0.9f);

    drawPitchStick(g);
    drawModWheel(g);
}

void NordLead1Panel::drawPitchStick(juce::Graphics& g) const {
    const auto r = pitchStickRect_;
    const auto slot = pitchTroughRect();
    const bool active = draggingPitch_ || hoverPitch_;

    // Silkscreen label directly above the horizontal slot
    g.setFont(makeFont(tfCondBold_, 10.2f));
    g.setColour(pal::inkBright);
    g.drawText("PITCH STICK", int(r.getX()), int(r.getY()), int(r.getWidth()), 14, juce::Justification::centred);

    // Flush rectangular dark recessed cutout slot
    g.setColour(juce::Colour(0xFF06070A));
    g.fillRoundedRectangle(slot.expanded(1.2f), 2.5f);
    juce::ColourGradient slotGrad(
        juce::Colour(0xFF050608), slot.getX(), slot.getY(),
        juce::Colour(0xFF161920), slot.getX(), slot.getBottom(), false);
    g.setGradientFill(slotGrad);
    g.fillRoundedRectangle(slot, 2.0f);

    g.setColour(active ? pal::accentActive : juce::Colour(0x28FFFFFF));
    g.drawRoundedRectangle(slot, 2.0f, active ? 1.15f : 0.85f);

    // Center zero-crossing reference tick below slot
    const float midX = slot.getCentreX();
    g.setColour(juce::Colour(0x8CF4F6F8));
    g.fillRect(midX - 0.75f, slot.getBottom() + 3.5f, 1.5f, 4.5f);

    // Sculpted rectangular Scandinavian beechwood U-saddle block (W:H ~= 1.82:1)
    const float bend = std::clamp(snap_.pitchStick, -1.0f, 1.0f);
    const float woodH = slot.getHeight() - 4.5f;
    const float woodW = std::min(slot.getWidth() * 0.61f, woodH * 1.82f);
    const float maxVisualTravel = (slot.getWidth() - woodW) * 0.44f;
    const float cx = midX + bend * maxVisualTravel;
    const juce::Rectangle<float> wood(cx - woodW * 0.5f, slot.getCentreY() - woodH * 0.5f, woodW, woodH);

    // Dynamic cast shadow onto recessed dark slot floor
    g.setColour(juce::Colour(0xB8000000));
    g.fillRoundedRectangle(wood.translated(3.2f - bend * 2.4f, 2.4f), 2.2f);

    // 3D outer side flank depth (toasted beechwood right wall)
    const float flankW = std::max(3.5f, woodW * 0.11f);
    juce::ColourGradient flankGrad(
        juce::Colour(0xFF8C5320), wood.getRight() - flankW, wood.getY(),
        juce::Colour(0xFF562D0C), wood.getRight(), wood.getBottom(), false);
    g.setGradientFill(flankGrad);
    g.fillRoundedRectangle(wood, 2.2f);

    // Concave U-shaped finger saddle top face (raised left & right cheeks, scooped honey-beech valley)
    const juce::Rectangle<float> face(wood.getX(), wood.getY(), woodW - flankW * 0.65f, woodH);
    const uint32_t crestHex = active ? 0xFFF9DDAAu : 0xFFF3D196u;
    const uint32_t valleyHex = active ? 0xFFD99A4Eu : 0xFFCC8C40u;
    juce::ColourGradient saddleGrad(
        juce::Colour(0xFFE4B069), face.getX(), face.getY(),
        juce::Colour(0xFFA76726), face.getRight(), face.getY(), false);
    saddleGrad.addColour(0.11, juce::Colour(crestHex));
    saddleGrad.addColour(0.26, juce::Colour(0xFFB4732F));
    saddleGrad.addColour(0.52, juce::Colour(valleyHex));
    saddleGrad.addColour(0.80, juce::Colour(0xFFE6B46C));
    saddleGrad.addColour(0.91, juce::Colour(crestHex));
    g.setGradientFill(saddleGrad);
    g.fillRoundedRectangle(face, 2.0f);

    // Clipped diagonal natural beechwood grain & subtle overhead U-cradle shading
    g.saveState();
    juce::Path faceClip;
    faceClip.addRoundedRectangle(face, 2.0f);
    g.reduceClipRegion(faceClip);

    struct WoodFiber { float u; float bend; float width; bool dark; };
    static constexpr std::array<WoodFiber, 11> kGrainFibers = {{
        { -0.22f,  2.2f, 0.90f, true  }, { -0.07f,  1.4f, 0.75f, false },
        {  0.06f,  2.8f, 1.05f, true  }, {  0.17f,  1.1f, 0.70f, false },
        {  0.31f,  3.1f, 0.95f, true  }, {  0.46f,  1.9f, 0.80f, false },
        {  0.58f,  2.5f, 1.05f, true  }, {  0.71f,  1.3f, 0.70f, false },
        {  0.86f,  2.9f, 0.95f, true  }, {  1.02f,  1.7f, 0.75f, false },
        {  1.18f,  2.1f, 0.90f, true  },
    }};
    std::for_each(kGrainFibers.begin(), kGrainFibers.end(), [&](const WoodFiber& f) {
        const float x0 = face.getX() + f.u * face.getWidth();
        g.setColour(f.dark ? juce::Colour(0x286B3610) : juce::Colour(0x1EFFECC8));
        juce::Path fiber;
        fiber.startNewSubPath(x0 - 7.5f, face.getBottom() + 1.0f);
        fiber.quadraticTo(x0 + f.bend, face.getCentreY(), x0 + 8.5f, face.getY() - 1.0f);
        g.strokePath(fiber, juce::PathStrokeType(f.width));
    });

    juce::ColourGradient vertLight(
        juce::Colour(0x3CFFF6E0), face.getX(), face.getY(),
        juce::Colour(0x34461E06), face.getX(), face.getBottom(), false);
    vertLight.addColour(0.45, juce::Colours::transparentBlack);
    g.setGradientFill(vertLight);
    g.fillRect(face);

    // Subtle concave top lip contour emphasizing the carved U-trough
    juce::Path topLip;
    topLip.startNewSubPath(face.getX() + 2.0f, face.getY() + 1.4f);
    topLip.quadraticTo(face.getCentreX(), face.getY() + 3.2f, face.getRight() - 2.0f, face.getY() + 1.4f);
    g.setColour(juce::Colour(0x74FFF6E2));
    g.strokePath(topLip, juce::PathStrokeType(1.1f));
    g.restoreState();

    g.setColour(active ? juce::Colour(0xCCFCE0AA) : juce::Colour(0xB84A260B));
    g.drawRoundedRectangle(wood, 2.2f, 0.95f);
}

void NordLead1Panel::drawModWheel(juce::Graphics& g) const {
    const auto r = modWheelRect_;
    const auto slot = modWheelSlotRect();
    const bool active = draggingMod_ || hoverMod_;

    // Silkscreen label directly above the slim stone wheel slot
    g.setFont(makeFont(tfCondBold_, 10.0f));
    g.setColour(pal::inkBright);
    g.drawText("MOD WHEEL", int(r.getX()), int(r.getY()), int(r.getWidth()), 14, juce::Justification::centred);

    // Tight vertical recessed dark aperture
    g.setColour(juce::Colour(0xFF050608));
    g.fillRoundedRectangle(slot.expanded(1.2f), 2.5f);
    g.setColour(active ? pal::accentActive : juce::Colour(0x28FFFFFF));
    g.drawRoundedRectangle(slot.expanded(1.2f), 2.5f, active ? 1.15f : 0.85f);

    // Narrow arched pale Swedish stone wheel silhouette (H:W ~= 6.2:1, curved left dome profile)
    const juce::Rectangle<float> wheel = slot.reduced(2.2f, 3.0f);
    const float xL = wheel.getX();
    const float xR = wheel.getRight();
    const float yT = wheel.getY();
    const float yB = wheel.getBottom();
    const float yM = wheel.getCentreY();
    const float tipR = wheel.getWidth() * 0.42f;

    juce::Path stonePath;
    stonePath.startNewSubPath(xL + 2.6f, yT + tipR);
    stonePath.quadraticTo(xL + wheel.getWidth() * 0.48f, yT - 0.5f, xR - 1.2f, yT + tipR);
    stonePath.lineTo(xR - 0.8f, yB - tipR);
    stonePath.quadraticTo(xL + wheel.getWidth() * 0.48f, yB + 0.5f, xL + 2.6f, yB - tipR);
    stonePath.quadraticTo(xL - 1.2f, yM, xL + 2.6f, yT + tipR);
    stonePath.closeSubPath();

    // Subtle right-side slot depth shadow behind stone arc
    g.setColour(juce::Colour(0xB0000000));
    g.fillPath(stonePath, juce::AffineTransform::translation(1.4f, 0.8f));

    g.saveState();
    g.reduceClipRegion(stonePath);

    // Luminous pale Swedish mineral stone vertical cylindrical roll-off
    const uint32_t crownHex = active ? 0xFFEAECE8u : 0xFFDFE2DDu;
    juce::ColourGradient cylGrad(
        juce::Colour(0xFF7B7F7D), wheel.getX(), yT,
        juce::Colour(0xFF666A68), wheel.getX(), yB, false);
    cylGrad.addColour(0.14, juce::Colour(0xFFC5C8C3));
    cylGrad.addColour(0.38, juce::Colour(crownHex));
    cylGrad.addColour(0.68, juce::Colour(0xFFC2C6C1));
    cylGrad.addColour(0.88, juce::Colour(0xFF999D99));
    g.setGradientFill(cylGrad);
    g.fillRect(wheel.expanded(2.0f));

    // Domed rim cross-section shading (bright frosted left-center ridge, softly shaded right flank)
    juce::ColourGradient rimGrad(
        juce::Colour(0x38FFFFFF), xL, yM,
        juce::Colour(0x58242827), xR, yM, false);
    rimGrad.addColour(0.36, juce::Colour(0x46FFFFFF));
    rimGrad.addColour(0.65, juce::Colours::transparentWhite);
    g.setGradientFill(rimGrad);
    g.fillRect(wheel.expanded(2.0f));

    // Fine matte crystalline granite speckles scrolling smoothly with wheel rotation
    const float clamped = std::clamp(snap_.modWheel, 0.0f, 1.0f);
    const float scrollY = (1.0f - clamped) * 68.0f;
    static constexpr auto kSpeckIndices = makeIndexArray(std::make_index_sequence<96>{});
    std::for_each(kSpeckIndices.begin(), kSpeckIndices.end(), [&](uint32_t idx) {
        const uint32_t h = idx * 747796405u + 2891336453u;
        const float fx = float(h & 255u) / 255.0f;
        const float fy = float((h >> 8) & 255u) / 255.0f;
        const float sx = xL + 1.0f + fx * (wheel.getWidth() - 2.0f);
        const float sy = yT + std::fmod(fy * wheel.getHeight() + scrollY, wheel.getHeight());
        const uint32_t kind = (h >> 16) & 3u;
        const juce::Colour speck = (kind == 0u) ? juce::Colour(0x4C3E4240)
                                 : (kind == 1u) ? juce::Colour(0x58F7F9F5)
                                                : juce::Colour(0x406E7270);
        g.setColour(speck);
        const float sz = (h & 0x40000u) ? 1.50f : 0.95f;
        g.fillEllipse(sx, sy, sz, sz);
    });

    // Authentic carved tactile V-notch indented across the domed stone rim (no red plastic stripe)
    float topY = 0.0f, botY = 0.0f;
    modWheelGrooveBounds(topY, botY);
    const float ny = botY - clamped * (botY - topY);
    const float notchX = xL + 2.4f;
    const float notchW = wheel.getWidth() - 4.8f;

    g.setColour(juce::Colour(0x64626664));
    g.fillRoundedRectangle(notchX - 0.5f, ny - 2.3f, notchW + 1.0f, 1.1f, 0.55f);
    g.setColour(juce::Colour(0xC4424644));
    g.fillRoundedRectangle(notchX, ny - 1.3f, notchW, 2.0f, 0.95f);
    g.setColour(juce::Colour(0xE0F7F9F5));
    g.fillRoundedRectangle(notchX, ny + 0.8f, notchW, 1.2f, 0.6f);

    // Deep slot entry shadows at top & bottom tips
    juce::ColourGradient topAO(juce::Colour(0x98000000), xL, yT, juce::Colours::transparentBlack, xL, yT + 9.0f, false);
    g.setGradientFill(topAO);
    g.fillRect(wheel.getX() - 2.0f, yT, wheel.getWidth() + 4.0f, 10.0f);
    juce::ColourGradient botAO(juce::Colours::transparentBlack, xL, yB - 9.0f, juce::Colour(0x98000000), xL, yB, false);
    g.setGradientFill(botAO);
    g.fillRect(wheel.getX() - 2.0f, yB - 10.0f, wheel.getWidth() + 4.0f, 10.0f);
    g.restoreState();

    g.setColour(juce::Colour(0x88242826));
    g.strokePath(stonePath, juce::PathStrokeType(0.85f));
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
        g.setColour(down ? juce::Colour(0x55FFB0B4) : juce::Colour(0x40FFFFFF));
        g.fillEllipse(face.getX() + face.getWidth() * 0.16f, face.getY() + 2.4f,
                      face.getWidth() * 0.34f, 3.4f);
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

void NordLead1Panel::paint(juce::Graphics& windowG) {
    // Software images: the bloom edits pixels while g is still open, and Direct2D images
    // defer drawing until the context closes, so a native frame shows only the bloom.
    if (frameImage_.getWidth() != kLogicalW || frameImage_.getHeight() != kLogicalH)
        frameImage_ = juce::Image(juce::Image::ARGB, kLogicalW, kLogicalH, true, juce::SoftwareImageType());
    juce::Graphics g(frameImage_);
    g.fillAll(juce::Colour(0xFF100E10));

    const float faceBottom = float(kLogicalH) - kUtilH;
    const juce::Rectangle<float> chassisDest(kCheekW, 0.0f, float(kLogicalW) - kCheekW * 2.0f, faceBottom);
    g.drawImage(chassisCache_, chassisDest, juce::RectanglePlacement::stretchToFit);

    const juce::Rectangle<float> cheek(kPlateX, 14.0f, kPlateW, faceBottom - 14.0f);
    const juce::Rectangle<float> modules(kModX, kModY, kModW, kModH);
    g.setColour(juce::Colour(0x44000000));
    g.fillRect(modules.translated(2.0f, 3.0f));
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xFF3A4060), cheek.getX(), cheek.getY(),
        juce::Colour(0xFF222636), cheek.getX(), cheek.getBottom(), false));
    g.fillRect(cheek);
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xFFB7C4DE), modules.getX(), modules.getY(),
        juce::Colour(0xFF97A8C8), modules.getX(), modules.getBottom(), false));
    g.fillRect(modules);
    g.setColour(juce::Colour(0xFF1A1E2C));
    g.drawRect(modules, 1.2f);

    drawSectionFrame(g, { 248.0f, 22.0f, 230.0f, 164.0f }, "LFO 1");
    drawSectionFrame(g, { 478.0f, 22.0f, 120.0f, 164.0f }, "OSC 1");
    drawSectionFrame(g, { 598.0f, 22.0f, 160.0f, 164.0f }, "OSC 2");
    drawSectionFrame(g, { 758.0f, 22.0f, 146.0f, 164.0f }, "AMPLIFIER");
    drawSectionFrame(g, { 248.0f, 186.0f, 230.0f, 176.0f }, "LFO 2 / ARPEGGIATOR");
    drawSectionFrame(g, { 478.0f, 186.0f, 120.0f, 176.0f }, "MOD ENV");
    drawSectionFrame(g, { 598.0f, 186.0f, 306.0f, 176.0f }, "FILTER");

    g.setFont(makeFont(tfCondBold_, 9.0f));
    g.setColour(pal::cheekInk);
    g.drawText("MASTER", 28, 18, 80, 12, juce::Justification::centredLeft);
    g.drawText("PROGRAM", 28, 74, 80, 12, juce::Justification::centredLeft);
    g.setColour(pal::moduleInk);
    g.drawText("POLYPHONIC LEAD SYNTHESIZER   MADE IN SWEDEN BY CLAVIA",
               int(modules.getX() + 8.0f), int(modules.getBottom() - 16.0f), int(modules.getWidth() - 16.0f), 12,
               juce::Justification::centredRight);

    drawBrandCorner(g);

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
        g.setColour(printedInk(l.pos.x, l.pos.y));
        if (l.labelAbove) {
            g.drawText(l.label, int(l.pos.x - 24.0f), int(l.pos.y - 18.0f), 48, 12, juce::Justification::centred);
            continue;
        }
        g.drawText(l.label, int(l.pos.x + 8.0f), int(l.pos.y - 6.0f), 58, 12, juce::Justification::centredLeft);
    }

    const juce::Rectangle<float> keybedWell(kKeyX - 6.0f, kKeyY - 16.0f,
                                            float(kLogicalW) - kCheekW - (kKeyX - 6.0f),
                                            faceBottom - (kKeyY - 16.0f));
    juce::ColourGradient wellG(
        juce::Colour(0xFF17191E), keybedWell.getX(), keybedWell.getY(),
        juce::Colour(0xFF0A0B0E), keybedWell.getX(), keybedWell.getBottom(), false);
    g.setGradientFill(wellG);
    g.fillRect(keybedWell);

    drawControllerBay(g);
    drawKeybed(g);
    drawUtilityStrip(g);

    g.drawImage(cheekLeftCache_, { 0.0f, 0.0f, kCheekW, float(kLogicalH) }, juce::RectanglePlacement::stretchToFit);
    g.drawImage(cheekRightCache_, { float(kLogicalW) - kCheekW, 0.0f, kCheekW, float(kLogicalH) }, juce::RectanglePlacement::stretchToFit);

    // 10. Floating dark-glass value readout HUD
    drawFloatingHud(g);

    // Additive bloom on LEDs, the 7-segment window, and the scope. Alpha blending
    // cannot brighten the red panel, so this pass adds light in the image.
    addEmissiveBloom(frameImage_);
    windowG.drawImageAt(frameImage_, 0, 0);
}

void NordLead1Panel::paintEmitters(juce::Graphics& g, float spread) const {
    // Only the lamps. A short red core stays on the dark field and does not lift the powder coat.
    const float core = 1.6f + spread * 1.1f;
    for (const auto& led : leds_) {
        const bool lit = (led.logicalId >= 0 && led.logicalId < 49)
                      && ((snap_.ledMask & (1ULL << led.logicalId)) != 0);
        if (!lit) continue;
        g.setColour(juce::Colour(0xFFFF2A24));
        g.fillEllipse(led.pos.x - core * 1.8f, led.pos.y - core * 1.8f, core * 3.6f, core * 3.6f);
        g.setColour(juce::Colour(0xFFFFF4F2));
        g.fillEllipse(led.pos.x - core, led.pos.y - core, core * 2.0f, core * 2.0f);
    }

    if ((snap_.displayRaw[0] | snap_.displayRaw[1]) == 0) return;
    draw7SegDigit(g, { displayRect_.getX() + 25.0f, displayRect_.getY() + 9.0f, 34.0f, 44.0f },
                  snap_.displayRaw[0], true);
    draw7SegDigit(g, { displayRect_.getX() + 73.0f, displayRect_.getY() + 9.0f, 34.0f, 44.0f },
                  snap_.displayRaw[1], true);
}

void NordLead1Panel::addEmissiveBloom(juce::Image& frame) {
    const int bw = kLogicalW / 2;
    const int bh = kLogicalH / 2;
    if (bloomSrc_.getWidth() != bw || bloomSrc_.getHeight() != bh) {
        bloomSrc_ = juce::Image(juce::Image::ARGB, bw, bh, true, juce::SoftwareImageType());
        bloomTmp_ = juce::Image(juce::Image::ARGB, bw, bh, true, juce::SoftwareImageType());
    }

    struct BloomPass { int radius; float gain; float spread; };
    const BloomPass passes[] = { { 2, 0.28f, 0.55f }, { 1, 0.62f, 0.0f } };
    for (const BloomPass& pass : passes) {
        bloomSrc_.clear(bloomSrc_.getBounds(), juce::Colours::black);
        {
            juce::Graphics emitters(bloomSrc_);
            emitters.addTransform(juce::AffineTransform::scale(0.5f));
            paintEmitters(emitters, pass.spread);
        }
        blurAxis(bloomSrc_, bloomTmp_, pass.radius, true);
        blurAxis(bloomTmp_, bloomSrc_, pass.radius, false);
        blurAxis(bloomSrc_, bloomTmp_, pass.radius, true);
        blurAxis(bloomTmp_, bloomSrc_, pass.radius, false);
        compositeBloom(frame, bloomSrc_, pass.gain);
    }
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
    const bool np = pitchTroughRect().expanded(6.0f).contains(pt);
    const bool nm = modWheelSlotRect().expanded(8.0f, 4.0f).contains(pt);
    const bool onKey = keybedRect_.contains(pt);

    if (nk != hoverKnob_ || nb != hoverBtn_ || nu != hoverUtil_ || np != hoverPitch_ || nm != hoverMod_) {
        hoverKnob_ = nk;
        hoverBtn_ = nb;
        hoverUtil_ = nu;
        hoverPitch_ = np;
        hoverMod_ = nm;
        if (onHoverInfo) {
            if (nk >= 0) {
                const auto& k = knobs_[size_t(nk)];
                float cur = k.defaultVal;
                if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) cur = proc_.midiCc().valueFor(p);
                onHoverInfo(k.label, formatKnobValue(k, cur), proc_.midiCc().assignment(k.paramId),
                            proc_.midiCc().isLocked(k.paramId), proc_.midiCc().isLearning(k.paramId),
                            "Right-click or Alt-click for Lock Param, MIDI Learn, Value, Reset, or Enter Value");
            } else if (nb >= 0) {
                onHoverInfo(buttons_[size_t(nb)].label, "Button", -1, false, false, "Hardware front-panel button");
            } else if (np) {
                onHoverInfo("Pitch Stick", juce::String::formatted("%+.0f%%", snap_.pitchStick * 100.0f), -1, false, false, "Wooden Pitch Stick (Shift for fine bend)");
            } else if (nm) {
                onHoverInfo("Mod Wheel", juce::String::formatted("%.0f%%", snap_.modWheel * 100.0f), 1, false, false, "Stone Mod Wheel (double-click to reset)");
            } else {
                onHoverInfo({}, {}, -1, false, false, {});
            }
        }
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
    proc_.midiCc().showMenu(k.paramId, *this);
}

void NordLead1Panel::mouseDown(const juce::MouseEvent& e) {
    if (qwertyEnabled_)
        grabKeyboardFocus();
    const auto pt = e.position;
    const bool rightClick = e.mods.isRightButtonDown() || e.mods.isPopupMenu();
    const bool popupTrigger = rightClick || e.mods.isAltDown();

    for (int i = 0; i < int(knobs_.size()); ++i) {
        if (!knobs_[size_t(i)].bounds.expanded(5.0f).contains(pt)) continue;
        if (popupTrigger) {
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

    if (popupTrigger || !e.mods.isLeftButtonDown()) return;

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

    if (pitchTroughRect().expanded(6.0f).contains(pt)) {
        draggingPitch_ = true;
        proc_.uiSetPitchStick(pitchStickFromX(pt.x));
        refreshSnapshot();
        return;
    }

    if (modWheelSlotRect().expanded(8.0f, 4.0f).contains(pt)) {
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
    if (draggingKnob_ >= 0 && draggingKnob_ < int(knobs_.size())) {
        proc_.recordUndoSnapshot(knobs_[size_t(draggingKnob_)].paramId);
    }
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
    if (modWheelSlotRect().expanded(8.0f, 4.0f).contains(e.position)) {
        proc_.uiSetModWheel(0.0f);
        refreshSnapshot();
    }
}

void NordLead1Panel::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (!scrollWheelEnabled_)
        return;
    for (const auto& k : knobs_) {
        if (!k.bounds.expanded(5.0f).contains(e.position)) continue;
        float cur = k.defaultVal;
        if (auto* p = proc_.apvts().getRawParameterValue(k.paramId)) cur = p->load();
        const float step = e.mods.isShiftDown() ? 0.01f : 0.04f;
        proc_.uiSetKnobAdc(k.adcCh, std::clamp(cur + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
        repaint();
        return;
    }
    if (modWheelSlotRect().expanded(8.0f, 4.0f).contains(e.position)) {
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        proc_.uiSetModWheel(std::clamp(snap_.modWheel + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
        refreshSnapshot();
    }
}

bool NordLead1Panel::keyStateChanged(bool) {
    if (!qwertyEnabled_)
        return false;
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
