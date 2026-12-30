#include "ui/NordLead1Panel.h"
#include "NL1Fonts.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace nl1ui {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kUtilH = 32.0f;
constexpr float kPitchTravelPx = 28.0f;
constexpr int kTexScale = 2;
constexpr int kLampWidth = 700;
constexpr int kLampHeight = 322;
constexpr int kLedBloomHalf = 28;
constexpr int kLedBloomLogical = kLedBloomHalf * 2;
constexpr int kLedBloom2x = kLedBloomLogical * kTexScale;
constexpr int kDispBloomX = 49;
constexpr int kDispBloomY = 170;
constexpr int kDispBloomW = 95;
constexpr int kDispBloomH = 82;
constexpr uint64_t kKeybedLoMask = 0xFFFFFFF000000000ULL;
constexpr uint64_t kKeybedHiMask = 0x00000000001FFFFFULL;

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
const juce::Colour silk       { 0xFFFFFEFA };
const juce::Colour navy       { 0xFF201F36 };
const juce::Colour logoInk    { 0xFF171832 };
const juce::Colour red        { 0xFFD93546 };
const juce::Colour inkBright  { 0xFFF7F4F2 };
const juce::Colour accentActive { 0xFFFFE7C2 };
const juce::Colour rubyCore   { 0xFFFF3A22 };
const juce::Colour rubyGhost  { 0xFF480D13 };
const juce::Colour ledGreen   { 0xFF3DDC78 };
const juce::Colour ledAmber   { 0xFFFFB020 };
}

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

void accumulateUpsampledBloom(std::vector<uint16_t>& accumRgb2x, int fw, int fh,
                              const juce::Image& bloom, float gain) {
    const int bw = bloom.getWidth();
    const int bh = bloom.getHeight();
    juce::Image::BitmapData bloomData(bloom, juce::Image::BitmapData::readOnly);

    for (int y = 0; y < fh; ++y) {
        const float sy = (float(y) + 0.5f) * float(bh) / float(fh) - 0.5f;
        const int y0 = std::clamp(int(std::floor(sy)), 0, bh - 1);
        const int y1 = std::min(y0 + 1, bh - 1);
        const float fy = std::clamp(sy - std::floor(sy), 0.0f, 1.0f);
        const auto* row0 = reinterpret_cast<const juce::PixelARGB*>(bloomData.getLinePointer(y0));
        const auto* row1 = reinterpret_cast<const juce::PixelARGB*>(bloomData.getLinePointer(y1));
        uint16_t* dstRow = accumRgb2x.data() + size_t(y * fw) * 3u;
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
            if (br + bg + bb < 1.0f) continue;
            dstRow[x * 3 + 0] = uint16_t(dstRow[x * 3 + 0] + int(br * gain));
            dstRow[x * 3 + 1] = uint16_t(dstRow[x * 3 + 1] + int(bg * gain));
            dstRow[x * 3 + 2] = uint16_t(dstRow[x * 3 + 2] + int(bb * gain));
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

void drawWordmark(juce::Graphics& g, const juce::Typeface::Ptr& tfMichroma) {
    auto badge = makeFont(tfMichroma, 9.5f);
    badge.setExtraKerningFactor(0.46f);
    g.setFont(badge);
    g.drawText("OPENAM", juce::Rectangle<float>(1275.0f, 154.0f, 204.0f, 12.0f),
               juce::Justification::centred, false);

    auto model = makeFont(tfMichroma, 24.0f);
    model.setExtraKerningFactor(0.16f);
    g.setFont(model);
    g.drawText("LEAD 1", juce::Rectangle<float>(1275.0f, 168.0f, 204.0f, 30.0f),
               juce::Justification::centred, false);
}

} // namespace

NordLead1Panel::NordLead1Panel(OpenAmNl1Processor& proc) : proc_(proc) {
    setOpaque(true);
    setWantsKeyboardFocus(true);
    loadEmbeddedFonts();
    buildLayout();
    buildTextures();
    refreshSnapshot();
    startTimerHz(30);
}

NordLead1Panel::~NordLead1Panel() {
    fileChooser_.reset();
    juce::PopupMenu::dismissAllActiveMenus();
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
    const int height = kLogicalH - int(kUtilH);
    chassisCache_ = juce::Image(juce::Image::ARGB, kLogicalW * kTexScale, height * kTexScale,
                                false, juce::SoftwareImageType());
    {
        juce::Graphics g(chassisCache_);
        g.addTransform(juce::AffineTransform::scale(float(kTexScale)));
        g.fillAll(juce::Colour(0xff110d12));
        juce::Path body;
        body.addRoundedRectangle(1, 1, kLogicalW - 2, height - 2, 7);
        g.reduceClipRegion(body);

        juce::ColourGradient coat(juce::Colour(0xff8e0b20), 0, 0, juce::Colour(0xff680515), 0, height, false);
        coat.addColour(0.009, juce::Colour(0xffdf5360));
        coat.addColour(0.016, juce::Colour(0xffbe1d31));
        coat.addColour(0.26, juce::Colour(0xffc71f34));
        coat.addColour(0.46, juce::Colour(0xffac1026));
        coat.addColour(0.83, juce::Colour(0xffc71c33));
        coat.addColour(0.98, juce::Colour(0xffa81329));
        g.setGradientFill(coat);
        g.fillAll();

        juce::ColourGradient key(juce::Colour(0x26ffb5a7), 553, -68, juce::Colour(0x00ffc0b8), 1180, 240, true);
        g.setGradientFill(key);
        g.fillAll();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0x64ffb7b2), 1407, 0,
                                              juce::Colour(0x16ffd9cb), 1394, 54, false));
        g.fillPath(juce::Drawable::parseSVGPath("M1227 0H1520V77Z"));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0x650e0008), 90, 468,
                                              juce::Colour(0x0b40000c), 110, 401, false));
        g.fillPath(juce::Drawable::parseSVGPath("M0 391L270 465V480H0Z"));
        g.setColour(juce::Colour(0x29ffffff));
        g.drawLine(0, 391, 270, 465, 1);
        g.drawLine(1227, 1, 1520, 77, 1);
        juce::ColourGradient rim(juce::Colour(0xad1b0005), 0, 0, juce::Colour(0xb41a0009), kLogicalW, 0, false);
        rim.addColour(0.003, juce::Colour(0x44ffaba9));
        rim.addColour(0.009, juce::Colours::transparentBlack);
        rim.addColour(0.987, juce::Colours::transparentBlack);
        rim.addColour(0.995, juce::Colour(0x1fffaeb0));
        g.setGradientFill(rim);
        g.fillAll();

        const auto plate = juce::Drawable::parseSVGPath(
            "M27 16H690Q696 16 696 22V216Q696 220 692 220H257V446Q257 451 252 450L26 389Q22 388 22 384V21Q22 16 27 16Z");
        juce::ColourGradient ink(pal::navy, 182, 16, juce::Colour(0xff19192e), 234, 442, false);
        ink.addColour(0.55, juce::Colour(0xff29273f));
        g.setGradientFill(ink);
        g.fillPath(plate);
        g.setColour(juce::Colour(0x29ffffff));
        g.strokePath(plate, juce::PathStrokeType(0.7f));

        const juce::Rectangle<float> unisonPlate(708.0f, 16.0f, 248.0f, 102.0f);
        juce::ColourGradient uniInk(pal::navy, 708.0f, 16.0f, juce::Colour(0xff19192e), 956.0f, 118.0f, false);
        uniInk.addColour(0.55, juce::Colour(0xff29273f));
        g.setGradientFill(uniInk);
        g.fillRoundedRectangle(unisonPlate, 5.0f);
        g.setColour(juce::Colour(0x29ffffff));
        g.drawRoundedRectangle(unisonPlate, 5.0f, 0.7f);

        const auto well = keybedRect_.expanded(4, 10);
        g.setColour(juce::Colour(0xff110e10));
        g.fillRect(well);
        juce::ColourGradient fold(juce::Colour(0xffce3945), 0, 220, juce::Colour(0xff41030e), 0, 230, false);
        fold.addColour(0.18, juce::Colour(0xffdb4656));
        fold.addColour(0.35, juce::Colour(0xff9c0b1d));
        g.setGradientFill(fold);
        g.fillRect(well.withHeight(10));
        g.setColour(juce::Colour(0xff373337));
        g.fillRect(well.withTrimmedTop(well.getHeight() - 2));

        drawSilkscreen(g);
    }

    stoneGrain_ = juce::Image(juce::Image::ARGB, 11, 80, true, juce::SoftwareImageType());
    for (int y = 0; y < stoneGrain_.getHeight(); ++y) {
        for (int x = 0; x < stoneGrain_.getWidth(); ++x) {
            const auto tint = hash01(x, y) > 0.5f ? juce::Colours::white : juce::Colours::black;
            stoneGrain_.setPixelAt(x, y, tint.withAlpha(hash01(x, y, 123) * 0.24f));
        }
    }

    juce::Image::BitmapData pixels(chassisCache_, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < pixels.height; ++y) {
        auto* row = reinterpret_cast<juce::PixelARGB*>(pixels.getLinePointer(y));
        for (int x = 0; x < pixels.width; ++x) {
            const int grain = int(hash2d(x, y) & 15u) - 8;
            const auto shade = [grain](int v) { return uint8_t(std::clamp(v + grain, 0, 255)); };
            row[x].setARGB(255, shade(row[x].getRed()), shade(row[x].getGreen()), shade(row[x].getBlue()));
        }
    }

    // Bake the resting 49-key keybed into chassisCache_ so idle/scope frames draw zero keys.
    {
        juce::Graphics gk(chassisCache_);
        gk.addTransform(juce::AffineTransform::scale(float(kTexScale)));
        drawKeybed(gk, 0, 0, keybedRect_.expanded(8.0f, 12.0f));
    }

    // Pre-bake static knob body + drop shadow sprite (44x44 logical @ 2x).
    knobSprite_ = juce::Image(juce::Image::ARGB, 44 * kTexScale, 44 * kTexScale, true, juce::SoftwareImageType());
    {
        juce::Graphics gk(knobSprite_);
        gk.addTransform(juce::AffineTransform::scale(float(kTexScale)));
        const juce::Rectangle<float> r(8.0f, 8.0f, 22.0f, 22.0f);
        const auto face = r.reduced(1.1f).translated(-0.5f, -1.7f);
        const auto c = face.getCentre();
        juce::ColourGradient shade(juce::Colour(0xc1080615), c.translated(5, 5),
                                   juce::Colour(0x00080615), c.translated(22, 5), true);
        shade.addColour(0.55, juce::Colour(0x6c080615));
        gk.setGradientFill(shade);
        gk.fillEllipse(r.translated(4, 3).expanded(7));
        juce::ColourGradient barrel(juce::Colour(0xff17171a), r.getTopLeft(), juce::Colour(0xff101014), r.getTopRight(), false);
        barrel.addColour(0.18, juce::Colour(0xff47484b));
        barrel.addColour(0.48, juce::Colour(0xff28292c));
        barrel.addColour(0.86, juce::Colour(0xff111116));
        gk.setGradientFill(barrel);
        gk.fillEllipse(r.translated(0.3f, 1.2f));
        gk.fillRect(r.withTrimmedTop(9).withHeight(4));
        gk.setColour(juce::Colour(0xff17181a));
        gk.fillEllipse(face.expanded(0.9f));
        juce::ColourGradient cap(juce::Colour(0xff464748), face.getTopLeft(),
                                 juce::Colour(0xff222326), face.getBottomRight(), false);
        cap.addColour(0.55, juce::Colour(0xff323335));
        gk.setGradientFill(cap);
        gk.fillEllipse(face);
        gk.setColour(juce::Colour(0x48000000));
        gk.drawEllipse(face.reduced(1.3f), 0.65f);
        gk.setGradientFill(juce::ColourGradient(juce::Colour(0x8cffffff), face.getTopLeft(),
                                                juce::Colour(0x06000000), face.getCentre(), false));
        gk.drawEllipse(face, 0.85f);
    }

    // Pre-bake wooden Pitch Stick sprite (44x40 logical @ 2x) with 46 wood-grain paths.
    pitchStickSprite_ = juce::Image(juce::Image::ARGB, 44 * kTexScale, 40 * kTexScale, true, juce::SoftwareImageType());
    {
        juce::Graphics gp(pitchStickSprite_);
        gp.addTransform(juce::AffineTransform::translation(22.0f, 18.0f).scaled(float(kTexScale)));
        const auto endGrain = juce::Drawable::parseSVGPath("M-19 7Q0 15 19 7L15 15Q0 19 -15 15Z");
        gp.setGradientFill(juce::ColourGradient(juce::Colour(0xffad662c), -12, 9, juce::Colour(0xff45230f), 14, 16, false));
        gp.fillPath(endGrain);
        const auto wood = juce::Drawable::parseSVGPath("M-19 -14Q0 -5 19 -14V8Q0 15 -19 8Z");
        juce::ColourGradient curve(juce::Colour(0xff8a4c23), -19, 0, juce::Colour(0xff905024), 19, 0, false);
        curve.addColour(0.07, juce::Colour(0xffefbd7d));
        curve.addColour(0.21, juce::Colour(0xffba7942));
        curve.addColour(0.46, juce::Colour(0xffca884b));
        curve.addColour(0.80, juce::Colour(0xffe5a95e));
        curve.addColour(0.93, juce::Colour(0xffffd18f));
        gp.setGradientFill(curve);
        gp.fillPath(wood);
        gp.setColour(juce::Colour(0xafffe4a7));
        gp.strokePath(wood, juce::PathStrokeType(0.6f));
        gp.reduceClipRegion(wood);
        for (int i = 0; i < 46; ++i) {
            const float y = float(i) * 0.6f - 16.0f;
            const float slope = hash01(i, 4) * 4.0f;
            juce::Path grain;
            grain.startNewSubPath(-20.0f, y);
            grain.cubicTo(-8.0f, y + 4.0f, 6.0f, y + slope, 20.0f, y - 2.0f);
            gp.setColour(juce::Colour(0xff603112).withAlpha(0.06f + hash01(i, 7) * 0.26f));
            gp.strokePath(grain, juce::PathStrokeType(0.25f + hash01(i, 2) * 0.5f));
        }
    }

    // Pre-bake translation-invariant 56x56 logical (112x112 @ 2x) radial LED bloom kernel.
    ledBloom2x_.assign(size_t(kLedBloom2x * kLedBloom2x) * 3u, 0u);
    {
        juce::Image src(juce::Image::ARGB, kLedBloomLogical, kLedBloomLogical, true, juce::SoftwareImageType());
        juce::Image tmp(juce::Image::ARGB, kLedBloomLogical, kLedBloomLogical, true, juce::SoftwareImageType());
        struct BloomPass { int radius; float gain; float spread; };
        const BloomPass passes[] = { { 6, 1.16f, 1.7f }, { 2, 0.85f, 0.3f }, { 1, 0.48f, 0.0f } };
        const juce::Point<float> ctr{ float(kLedBloomHalf), float(kLedBloomHalf) };
        for (const BloomPass& pass : passes) {
            src.clear(src.getBounds(), juce::Colours::black);
            {
                juce::Graphics ge(src);
                ge.setColour(juce::Colour(0xffff1805));
                ge.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre(ctr).expanded(pass.spread));
                ge.setColour(juce::Colour(0xffffaa5a));
                ge.fillEllipse(juce::Rectangle<float>(3.0f, 3.0f).withCentre(ctr));
            }
            blurAxis(src, tmp, pass.radius, true);
            blurAxis(tmp, src, pass.radius, false);
            blurAxis(src, tmp, pass.radius, true);
            blurAxis(tmp, src, pass.radius, false);
            accumulateUpsampledBloom(ledBloom2x_, kLedBloom2x, kLedBloom2x, src, pass.gain);
        }
    }
}

void NordLead1Panel::buildLayout() {
    knobs_.clear();
    buttons_.clear();
    leds_.clear();
    utilBtns_.clear();

    const float utilY = float(kLogicalH) - kUtilH;
    topBarRect_ = { 0, utilY, float(kLogicalW), kUtilH };
    scopeRect_  = { 560.0f, utilY + 6.0f, 210.0f, 20.0f };
    meterRect_  = { 782.0f, utilY + 6.0f, 200.0f, 20.0f };

    utilBtns_.push_back({ "load_rom", "LOAD ROM",  { 132.0f, utilY + 5.0f, 72.0f,  22.0f } });
    utilBtns_.push_back({ "mode_12v", "12V EXP",   { 208.0f, utilY + 5.0f, 108.0f, 22.0f } });
    utilBtns_.push_back({ "load_syx", "LOAD .SYX", { 320.0f, utilY + 5.0f, 76.0f,  22.0f } });
    utilBtns_.push_back({ "reset",    "RESET",     { 400.0f, utilY + 5.0f, 52.0f,  22.0f } });
    utilBtns_.push_back({ "scale75",  "75%",       { 1288.0f, utilY + 5.0f, 44.0f, 22.0f } });
    utilBtns_.push_back({ "scale100", "100%",      { 1336.0f, utilY + 5.0f, 50.0f, 22.0f } });
    utilBtns_.push_back({ "scale125", "125%",      { 1390.0f, utilY + 5.0f, 50.0f, 22.0f } });

    using Board = nl1::NordLead1Board;
    using Button = OpenAmNl1Processor;
    auto knob = [&](int adc, const char* label, float x, float y, float initial, bool bipolar = false) {
        const auto pid = Button::paramIdForAdc(adc);
        const auto* raw = proc_.apvts().getRawParameterValue(pid);
        auto* param = dynamic_cast<juce::RangedAudioParameter*>(proc_.apvts().getParameter(pid));
        knobs_.push_back({ adc, pid, label, { x - 11, y - 11, 22, 22 }, initial, bipolar, raw, proc_.midiCc().findEntry(raw), param });
    };
    auto button = [&](int bit, const char* label, float x, float y, float w = 30, float h = 17) {
        buttons_.push_back({ bit, label, { x, y, w, h } });
    };
    auto lamp = [&](int id, float x, float y, const char* label = "", GlyphKind glyph = GlyphKind::None,
                    float labelWidth = 30.0f) {
        leds_.push_back({ id, label, { x, y }, glyph, labelWidth });
    };

    knob(Board::ADC_MASTER_LEVEL, "Master level", 46, 54, 0.92f);
    button(Button::BTN_MORPH_SET, "Velocity / Morph Set", 31, 99);
    button(Button::BTN_MORPH_CLEAR, "Velocity / Morph Clear", 31, 127);
    button(Button::BTN_MANUAL, "Manual", 31, 159);

    knob(Board::ADC_LFO1_RATE, "Rate", 95, 56, 0.38f);
    button(Button::BTN_LFO1_WAVE, "LFO 1 waveform", 117, 44, 16, 29);
    lamp(3, 141, 47, "", GlyphKind::WaveTri);
    lamp(4, 141, 58, "", GlyphKind::WaveSaw);
    lamp(5, 141, 69, "", GlyphKind::WaveSH);
    button(Button::BTN_LFO1_DEST, "LFO 1 destination", 164, 44, 16, 29);
    lamp(6, 187, 44, "OSC 1+2");
    lamp(7, 187, 54, "OSC 2");
    lamp(8, 187, 64, "FILTER");
    lamp(9, 187, 74, "P WIDTH");
    knob(Board::ADC_LFO1_AMT, "Amount", 233, 56, 0.0f);

    knob(Board::ADC_LFO2_RATE, "Rate", 95, 109, 0.45f);
    button(Button::BTN_LFO2_ARP_MODE, "LFO 2 / Arpeggiator", 138, 97, 16, 30);
    // OSC 1+2 and ARP DOWN get 23 px so they end before the bracket at x 191.
    lamp(10, 162, 97, "OSC 1+2", GlyphKind::None, 23.0f);
    lamp(11, 162, 107, "AMP");
    lamp(12, 162, 117, "ARP UP");
    lamp(13, 162, 127, "ARP DOWN", GlyphKind::None, 23.0f);
    knob(Board::ADC_LFO2_AMT, "Amt / Arp range", 228, 109, 0.0f);

    knob(Board::ADC_MOD_ENV_ATK, "Attack", 95, 162, 0.05f);
    knob(Board::ADC_MOD_ENV_DEC, "Decay", 143, 162, 0.35f);
    button(Button::BTN_MOD_ENV_DEST, "Mod env destination", 165, 151, 16, 29);
    lamp(15, 188, 162, "FM AMT");
    lamp(14, 188, 173, "OSC 2");
    knob(Board::ADC_MOD_ENV_AMT, "Amount", 231, 162, 0.50f, true);

    lamp(34, 273, 51, "", GlyphKind::WaveTri);
    lamp(35, 273, 61, "", GlyphKind::WaveSaw);
    lamp(36, 273, 71, "", GlyphKind::WavePulse);
    button(Button::BTN_OSC1_WAVE, "Osc 1 waveform", 268, 79);
    knob(Board::ADC_FM_AMT, "FM amount", 283, 129, 0.0f);
    lamp(0, 334, 50);
    knob(Board::ADC_OSC2_SEMI, "Semitones", 334, 65, 0.50f, true);
    lamp(38, 372, 45, "", GlyphKind::WaveTri);
    lamp(39, 372, 54, "", GlyphKind::WaveSaw);
    lamp(40, 372, 63, "", GlyphKind::WavePulse);
    lamp(41, 372, 72, "NOISE");
    button(Button::BTN_OSC2_WAVE, "Osc 2 waveform", 368, 79);
    knob(Board::ADC_OSC2_FINE, "Fine tune", 334, 129, 0.50f, true);
    lamp(42, 366, 116, "KBD TRACK");
    button(Button::BTN_OSC2_KBD_TRACK, "Osc 2 keyboard tracking", 368, 123);
    knob(Board::ADC_OSC_PW, "Pulse width", 283, 185, 0.50f);
    lamp(43, 321, 173, "SYNC");
    button(Button::BTN_OSC_SYNC, "Oscillator sync", 319, 180);
    knob(Board::ADC_OSC_MIX, "Mix", 383, 185, 0.50f, true);

    knob(Board::ADC_AMP_ATK, "Attack", 441, 57, 0.02f);
    knob(Board::ADC_AMP_DEC, "Decay", 496, 57, 0.48f);
    knob(Board::ADC_AMP_SUS, "Sustain", 551, 57, 0.82f);
    knob(Board::ADC_AMP_REL, "Release", 606, 57, 0.32f);
    knob(Board::ADC_GAIN, "Gain", 661, 57, 0.86f);
    knob(Board::ADC_FILT_ATK, "Attack", 441, 119, 0.04f);
    knob(Board::ADC_FILT_DEC, "Decay", 496, 119, 0.42f);
    knob(Board::ADC_FILT_SUS, "Sustain", 551, 119, 0.55f);
    knob(Board::ADC_FILT_REL, "Release", 606, 119, 0.35f);
    lamp(46, 648, 109, "HP 24 dB");
    lamp(45, 648, 119, "LP 24 dB");
    lamp(44, 648, 129, "LP 12 dB");
    button(Button::BTN_FILTER_MODE, "Filter type", 646, 135);
    knob(Board::ADC_FILT_FREQ, "Frequency", 441, 185, 0.78f);
    knob(Board::ADC_FILT_RES, "Resonance", 496, 185, 0.12f);
    knob(Board::ADC_FILT_ENV_AMT, "Envelope amount", 551, 185, 0.45f);
    lamp(47, 590, 173, "VELOCITY");
    button(Button::BTN_FILTER_VEL, "Filter velocity", 591, 180);
    lamp(48, 642, 173, "KBD TRACK");
    button(Button::BTN_FILTER_KBD, "Filter keyboard tracking", 646, 180);

    displayRect_ = { 77, 198, 39, 26 };
    button(Button::BTN_PROG_UP, "Program up", 31, 192, 30, 16);
    button(Button::BTN_PROG_DOWN, "Program down", 31, 210, 30, 16);
    button(Button::BTN_STORE, "Store", 121, 201, 31, 18);
    const char* slots[] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i) {
        const float x = 31.0f + float(i) * 31.0f;
        lamp(16 + i, x + 10, 231, slots[i]);
        button(Button::BTN_SLOT_A + i, slots[i], x, 237);
    }
    lamp(20, 159, 231, "UNISON");
    button(Button::BTN_UNISON, "Unison", 157, 237);
    lamp(23, 191, 211, "POLY");
    lamp(22, 191, 221, "LEGATO");
    lamp(21, 193, 231, "MONO");
    button(Button::BTN_VOICE_MODE, "Poly / Legato / Mono", 188, 237);
    knob(Board::ADC_PORTAMENTO, "Portamento", 235, 211, 0.0f);
    lamp(24, 224, 231, "AUTO");
    button(Button::BTN_PORTA_AUTO, "Auto portamento", 220, 237);
    for (int i = 0; i < 5; ++i)
        lamp(25 + i, 58.0f + float(i) * 13.0f, 280);
    button(Button::BTN_OCT_DOWN, "Octave down", 53, 286);
    button(Button::BTN_OCT_UP, "Octave up", 84, 286);

    // The hardware shares bit 7 (Shift / Mod Wheel Dest). The destination legend is a separate click target.
    button(Button::BTN_SHIFT, "Shift", 196, 268, 17, 40);
    button(kModWheelDestBtn, "Mod wheel destination", 215, 266, 37, 51);
    lamp(33, 219, 272, "LFO 1");
    lamp(32, 219, 282, "OSC 2");
    lamp(31, 219, 292, "FM AMT");
    lamp(30, 219, 302, "FILTER");

    button(kUnisonOnBtn, "Analog Unison", 726, 48, 48, 17);
    button(kUnisonModelBtn, "Analog Unison Model", 726, 84, 48, 17);
    auto unisonKnob = [&](const char* pid, const char* label, float x, float y, float defNorm) {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(proc_.apvts().getParameter(pid));
        const auto* raw = proc_.apvts().getRawParameterValue(pid);
        knobs_.push_back({ -1, pid, label, { x - 11, y - 11, 22, 22 }, defNorm, false, raw, proc_.midiCc().findEntry(raw), ranged });
    };
    unisonKnob("openam_unison_voices", "Voices", 810, 62, 0.20f);
    unisonKnob("openam_unison_detune", "Detune", 864, 62, 0.28f);
    unisonKnob("openam_unison_spread", "Spread", 918, 62, 0.75f);

    keybedRect_ = { 273, 230, 1203, 240 };
    lastKnobVals_.assign(knobs_.size(), -1.0f);
}

juce::Rectangle<float> NordLead1Panel::pitchTroughRect() const {
    return { 131, 270, 57, 25 };
}

juce::Rectangle<float> NordLead1Panel::modWheelSlotRect() const {
    return { 197, 312, 15, 89 };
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

float NordLead1Panel::knobNormValue(const KnobItem& k) const noexcept {
    if (k.ccEntry == nullptr && k.rawPtr == nullptr)
        return k.defaultVal;
    const float plain = MidiCcMapping::valueForEntry(k.ccEntry, k.rawPtr);
    if (k.adcCh < 0 && k.param != nullptr)
        return std::clamp(k.param->convertTo0to1(plain), 0.0f, 1.0f);
    return std::clamp(plain, 0.0f, 1.0f);
}

void NordLead1Panel::beginKnobGesture(const KnobItem& k) {
    endKnobGesture();
    if (k.param != nullptr) {
        activeGestureParam_ = k.param;
        activeGestureParam_->beginChangeGesture();
    }
}

void NordLead1Panel::endKnobGesture() {
    if (activeGestureParam_ != nullptr) {
        activeGestureParam_->endChangeGesture();
        activeGestureParam_ = nullptr;
    }
}

void NordLead1Panel::setKnobNormFromUi(const KnobItem& k, float norm01, bool wrapGesture) {
    const float clamped = std::clamp(norm01, 0.0f, 1.0f);
    if (k.adcCh >= 0) {
        proc_.uiSetKnobAdc(k.adcCh, clamped, wrapGesture);
        return;
    }
    if (k.param != nullptr) {
        if (wrapGesture) k.param->beginChangeGesture();
        k.param->setValueNotifyingHost(clamped);
        if (wrapGesture) k.param->endChangeGesture();
    }
}

void NordLead1Panel::buildUnisonModelMenu(juce::PopupMenu& menu) const {
    if (proc_.apvts().getParameter("openam_unison_model") == nullptr)
        return;

    const int curModel = std::clamp(int(std::lround(proc_.apvts().getRawParameterValue("openam_unison_model")->load())), 0, 2);
    const auto* bodyRaw = proc_.apvts().getRawParameterValue("openam_unison_body");
    const auto* vintRaw = proc_.apvts().getRawParameterValue("openam_unison_vintage");
    const bool bodyOn = bodyRaw == nullptr || bodyRaw->load() >= 0.5f;
    const bool vintOn = vintRaw == nullptr || vintRaw->load() >= 0.5f;

    menu.addSectionHeader("Unison Circuit Model");
    menu.addItem(1, "Classic Digital", true, curModel == 0);
    menu.addItem(2, "Analog Ensemble (60% Detune)", true, curModel == 1);
    menu.addItem(3, "Analog Ensemble (Full Detune)", true, curModel == 2);
    menu.addSeparator();
    menu.addSectionHeader("Analog Character");
    menu.addItem(4, "Center Body Anchor (ZDF Low Split)", curModel > 0 && bodyRaw != nullptr, bodyOn);
    menu.addItem(5, "Vintage Card Drift & Trim", curModel > 0 && vintRaw != nullptr, vintOn);
    menu.addSeparator();
    menu.addItem(6, "Lock / MIDI CC...");
}

void NordLead1Panel::applyUnisonModelMenuResult(int choice) {
    if (choice <= 0)
        return;
    if (choice == 6) {
        const auto targetArea = localAreaToGlobal(hwButtonBounds(kUnisonModelBtn).getSmallestIntegerContainer());
        proc_.midiCc().showMenu(
            std::vector<juce::String>{ "openam_unison_model", "openam_unison_body", "openam_unison_vintage" },
            *this, targetArea);
        return;
    }
    if (choice >= 1 && choice <= 3) {
        if (auto* modelP = dynamic_cast<juce::RangedAudioParameter*>(proc_.apvts().getParameter("openam_unison_model"))) {
            modelP->beginChangeGesture();
            modelP->setValueNotifyingHost(modelP->convertTo0to1(float(choice - 1)));
            modelP->endChangeGesture();
            proc_.recordUndoSnapshot("openam_unison_model");
            repaint(706, 14, 254, 108);
        }
        return;
    }
    const char* toggleId = (choice == 4) ? "openam_unison_body" : ((choice == 5) ? "openam_unison_vintage" : nullptr);
    if (toggleId == nullptr)
        return;
    auto* param = dynamic_cast<juce::RangedAudioParameter*>(proc_.apvts().getParameter(toggleId));
    const auto* raw = proc_.apvts().getRawParameterValue(toggleId);
    if (param == nullptr || raw == nullptr)
        return;
    const bool wasOn = raw->load() >= 0.5f;
    param->beginChangeGesture();
    param->setValueNotifyingHost(wasOn ? 0.0f : 1.0f);
    param->endChangeGesture();
    proc_.recordUndoSnapshot(toggleId);
    repaint(706, 14, 254, 108);
}

void NordLead1Panel::showUnisonModelMenu() {
    juce::PopupMenu menu;
    buildUnisonModelMenu(menu);
    if (menu.getNumItems() == 0)
        return;
    const auto targetArea = localAreaToGlobal(hwButtonBounds(kUnisonModelBtn).getSmallestIntegerContainer());
    auto opts = juce::PopupMenu::Options()
        .withParentComponent(getTopLevelComponent())
        .withTargetComponent(this);
    if (!targetArea.isEmpty())
        opts = opts.withTargetScreenArea(targetArea);
    juce::Component::SafePointer<NordLead1Panel> safeThis(this);
    menu.showMenuAsync(opts,
        [safeThis](int choice) {
            if (safeThis != nullptr)
                safeThis->applyUnisonModelMenuResult(choice);
        });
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

juce::Point<float> NordLead1Panel::ledPositionForId(int logicalId) const {
    for (const auto& l : leds_) {
        if (l.logicalId == logicalId) return l.pos;
    }
    return { -1.0f, -1.0f };
}

uint64_t NordLead1Panel::computeUiHash(const OpenAmNl1Processor::UiSnapshot& s) const noexcept {
    auto mix = [](uint64_t h, uint64_t v) noexcept {
        h ^= v;
        return h * 1099511628211ULL;
    };
    uint64_t h = 14695981039346656037ULL;
    h = mix(h, uint64_t(s.romLoaded ? 1 : 0) | (uint64_t(s.expansion12Voice ? 2 : 0)) | (uint64_t(s.detectedVoices) << 4));
    h = mix(h, s.ledMask);
    h = mix(h, s.buttonMask);
    h = mix(h, uint64_t(s.displayRaw[0]) | (uint64_t(s.displayRaw[1]) << 8));
    h = mix(h, s.activeNotesLo);
    h = mix(h, s.activeNotesHi);
    const int pL = (s.peakL > 0.004f) ? int(std::lround(s.peakL * 64.0f)) : 0;
    const int pR = (s.peakR > 0.004f) ? int(std::lround(s.peakR * 64.0f)) : 0;
    h = mix(h, uint64_t(pL) | (uint64_t(pR) << 16));
    if (pL > 0 || pR > 0) {
        h = mix(h, uint64_t(std::lround(s.scopeL[0] * 1000.0f) + 2000));
        h = mix(h, uint64_t(std::lround(s.scopeL[64] * 1000.0f) + 2000));
    }
    h = mix(h, uint64_t(std::lround(s.pitchStick * 1000.0f) + 2000));
    h = mix(h, uint64_t(std::lround(s.modWheel * 1000.0f)));
    h = mix(h, uint64_t(proc_.midiCc().revision()));
    if (const auto* p = proc_.apvts().getRawParameterValue("openam_unison_on"))
        h = mix(h, uint64_t(p->load() >= 0.5f ? 1 : 0));
    if (const auto* p = proc_.apvts().getRawParameterValue("openam_unison_model"))
        h = mix(h, uint64_t(std::lround(p->load())));
    for (const auto& k : knobs_) {
        const float v = knobNormValue(k);
        h = mix(h, uint64_t(std::lround(v * 1000.0f)));
    }
    return h;
}

void NordLead1Panel::timerCallback() {
    refreshSnapshotIfDirty();
}

juce::Rectangle<int> NordLead1Panel::keyDirtyBounds(int key0to48) const {
    if (key0to48 < 0 || key0to48 >= 49) return {};
    const float ww = keybedRect_.getWidth() / 29.0f;
    int wi = 0;
    for (int k = 0; k < key0to48; ++k) {
        if (!kIsBlackKey[k % 12]) ++wi;
    }
    const float x = kIsBlackKey[key0to48 % 12]
        ? blackKeyRectFor(key0to48, wi).getX() - 4.0f
        : keybedRect_.getX() + float(wi) * ww - 4.0f;
    const float w = (kIsBlackKey[key0to48 % 12] ? (ww * 0.58f) : ww) + 12.0f;
    return juce::Rectangle<float>(x, keybedRect_.getY() - 2.0f, w, keybedRect_.getHeight() + 4.0f)
        .getSmallestIntegerContainer();
}

void NordLead1Panel::repaintHudAndControl(juce::Rectangle<float> controlBounds) {
    if (!lastHudRect_.isEmpty())
        repaint(lastHudRect_);
    if (!controlBounds.isEmpty())
        repaint(controlBounds.getSmallestIntegerContainer());
    const auto nextHud = currentHudBounds();
    if (!nextHud.isEmpty())
        repaint(nextHud);
}

void NordLead1Panel::refreshSnapshotIfDirty() {
    if (previewOverride_.has_value())
        return;
    const auto next = proc_.getUiSnapshot();
    bool latchChanged = (shiftLatched_ != lastPaintedShiftLatched_)
                     || (morphLatched_ != lastPaintedMorphLatched_);
    if (shiftLatched_ && (next.buttonMask & (1u << OpenAmNl1Processor::BTN_SHIFT)) == 0) {
        shiftLatched_ = false;
        latchChanged = true;
    }
    if (morphLatched_ && (next.buttonMask & (1u << OpenAmNl1Processor::BTN_MORPH_SET)) == 0) {
        morphLatched_ = false;
        latchChanged = true;
    }
    const uint64_t h = computeUiHash(next);
    if (hasUiHash_ && h == lastUiHash_ && !latchChanged)
        return;
    lastPaintedShiftLatched_ = shiftLatched_;
    lastPaintedMorphLatched_ = morphLatched_;

    const auto readUnisonPlateState = [&]() -> uint32_t {
        uint32_t st = uint32_t(proc_.midiCc().revision() & 0xFFFFu) << 8;
        if (proc_.apvts().getRawParameterValue("openam_unison_on") != nullptr)
            st |= uint32_t(proc_.midiCc().valueFor("openam_unison_on") >= 0.5f ? 1u : 0u);
        if (proc_.apvts().getRawParameterValue("openam_unison_model") != nullptr)
            st |= uint32_t(std::clamp(int(std::lround(proc_.midiCc().valueFor("openam_unison_model"))), 0, 7)) << 1;
        return st;
    };
    const uint32_t nextUnisonPlate = readUnisonPlateState();

    if (!hasUiHash_ || snap_.romLoaded != next.romLoaded
        || snap_.expansion12Voice != next.expansion12Voice) {
        snap_ = next;
        lastUiHash_ = h;
        lastUnisonPlateState_ = nextUnisonPlate;
        hasUiHash_ = true;
        for (size_t i = 0; i < knobs_.size(); ++i)
            lastKnobVals_[i] = knobNormValue(knobs_[i]);
        repaint();
        return;
    }

    const auto prev = snap_;
    juce::RectangleList<int> dirty;
    if (nextUnisonPlate != lastUnisonPlateState_) {
        lastUnisonPlateState_ = nextUnisonPlate;
        dirty.add(juce::Rectangle<int>(706, 14, 254, 108));
    }

    const uint64_t ledDiff = prev.ledMask ^ next.ledMask;
    if (ledDiff != 0) {
        for (const auto& led : leds_) {
            if ((ledDiff & (1ULL << led.logicalId)) != 0) {
                dirty.add(juce::Rectangle<int>(int(std::floor(led.pos.x)) - kLedBloomHalf - 2,
                                               int(std::floor(led.pos.y)) - kLedBloomHalf - 2,
                                               kLedBloomLogical + 4, kLedBloomLogical + 4));
            }
        }
        if ((ledDiff & (1ULL << 1)) != 0) dirty.add(juce::Rectangle<int>(16, 68, 36, 36));
        if ((ledDiff & (1ULL << 2)) != 0) dirty.add(juce::Rectangle<int>(16, 135, 36, 36));
    }
    if (latchChanged)
        dirty.add(juce::Rectangle<int>(16, 68, 36, 36));

    if (prev.displayRaw[0] != next.displayRaw[0] || prev.displayRaw[1] != next.displayRaw[1])
        dirty.add(juce::Rectangle<int>(kDispBloomX - 2, kDispBloomY - 2, kDispBloomW + 4, kDispBloomH + 4));

    const uint32_t btnDiff = prev.buttonMask ^ next.buttonMask;
    if (btnDiff != 0 || latchChanged) {
        for (const auto& b : buttons_) {
            const int bit = (b.hwBit == kModWheelDestBtn) ? int(OpenAmNl1Processor::BTN_SHIFT) : b.hwBit;
            if (latchChanged || (bit >= 0 && bit < 32 && ((btnDiff & (1u << bit)) != 0)))
                dirty.add(b.bounds.expanded(6.0f).getSmallestIntegerContainer());
        }
    }

    const uint64_t noteLoDiff = (prev.activeNotesLo ^ next.activeNotesLo) & kKeybedLoMask;
    const uint64_t noteHiDiff = (prev.activeNotesHi ^ next.activeNotesHi) & kKeybedHiMask;
    if (noteLoDiff != 0 || noteHiDiff != 0) {
        for (int k = 0; k < 49; ++k) {
            const int midi = 36 + k;
            const bool changed = (midi < 64)
                ? ((noteLoDiff & (1ULL << midi)) != 0)
                : ((noteHiDiff & (1ULL << (midi - 64))) != 0);
            if (changed) dirty.add(keyDirtyBounds(k));
        }
    }

    bool hudDirty = false;
    if (std::fabs(prev.pitchStick - next.pitchStick) > 0.0005f) {
        dirty.add(pitchTroughRect().expanded(24.0f).getSmallestIntegerContainer());
        hudDirty = hudDirty || draggingPitch_ || hoverPitch_;
    }
    if (std::fabs(prev.modWheel - next.modWheel) > 0.0005f) {
        dirty.add(modWheelSlotRect().expanded(24.0f, 10.0f).getSmallestIntegerContainer());
        hudDirty = hudDirty || draggingMod_ || hoverMod_;
    }

    if (prev.peakL > 0.004f || prev.peakR > 0.004f || next.peakL > 0.004f || next.peakR > 0.004f)
        dirty.add(scopeRect_.getUnion(meterRect_).expanded(3.0f).getSmallestIntegerContainer());

    for (size_t i = 0; i < knobs_.size(); ++i) {
        const float v = knobNormValue(knobs_[i]);
        if (std::fabs(v - lastKnobVals_[i]) > 0.0005f) {
            lastKnobVals_[i] = v;
            dirty.add(knobs_[i].bounds.expanded(12.0f).getSmallestIntegerContainer());
            if (int(i) == hoverKnob_ || int(i) == draggingKnob_)
                hudDirty = true;
        }
    }

    if (hudDirty && !lastHudRect_.isEmpty())
        dirty.add(lastHudRect_);

    snap_ = next;
    lastUiHash_ = h;
    hasUiHash_ = true;

    if (hudDirty) {
        const auto nextHud = currentHudBounds();
        if (!nextHud.isEmpty()) dirty.add(nextHud);
    }

    for (const auto& r : dirty) {
        if (!r.isEmpty()) repaint(r);
    }
}

void NordLead1Panel::refreshSnapshot() {
    if (previewOverride_.has_value()) {
        snap_ = *previewOverride_;
        repaint();
        return;
    }
    if (!hasUiHash_) {
        snap_ = proc_.getUiSnapshot();
        lastUiHash_ = computeUiHash(snap_);
        hasUiHash_ = true;
        for (size_t i = 0; i < knobs_.size(); ++i)
            lastKnobVals_[i] = knobNormValue(knobs_[i]);
        repaint();
        return;
    }
    refreshSnapshotIfDirty();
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

void NordLead1Panel::drawUtilityStrip(juce::Graphics& g, juce::Rectangle<float> clipF) const {
    juce::ColourGradient barGrad(
        juce::Colour(0xFF1A1C22), topBarRect_.getX(), topBarRect_.getY(),
        juce::Colour(0xFF0C0D10), topBarRect_.getX(), topBarRect_.getBottom(), false);
    g.setGradientFill(barGrad);
    g.fillRect(topBarRect_);
    g.setColour(juce::Colour(0xFF3A1216));
    g.fillRect(topBarRect_.getX(), topBarRect_.getY(), topBarRect_.getWidth(), 1.0f);

    if (clipF.getX() < 130.0f) {
        g.setFont(makeFont(tfJostSemi_, 15.0f));
        g.setColour(juce::Colour(0xFFD7D9DE));
        g.drawText("OpenAM-NL1", int(topBarRect_.getX() + 18.0f), int(topBarRect_.getY()), 110, int(topBarRect_.getHeight()),
                   juce::Justification::centredLeft);
    }

    for (int i = 0; i < int(utilBtns_.size()); ++i) {
        const auto& ub = utilBtns_[size_t(i)];
        if (!ub.bounds.expanded(2.0f).intersects(clipF)) continue;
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
        g.setFont(makeFont(tfSemiBold_, 12.0f));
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
    g.setColour(juce::Colour(0xFFFF5462));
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
            juce::Colour col(0xFF67CF99);
            if (s >= 15) col = pal::ledAmber;
            if (s >= 19) col = juce::Colour(0xFFFF2C32);
            g.setColour(on ? col : col.withAlpha(0.16f));
            g.fillRect(sx + float(s) * sw, y, sw - 1.4f, 7.0f);
        }
    };
    drawSegMeter(meterRect_.getY() + 1.0f, snap_.peakL, "L");
    drawSegMeter(meterRect_.getY() + 10.0f, snap_.peakR, "R");
}

void NordLead1Panel::drawSilkscreen(juce::Graphics& g) const {
    auto fit = [&](juce::Font font, const juce::String& name, float width) {
        const auto length = juce::GlyphArrangement::getStringWidth(font, name);
        if (length > width) font.setHorizontalScale((width - 0.5f) / length);
        g.setFont(font);
    };
    auto text = [&](const juce::String& name, float x, float y, float width, float size = 9.0f,
                    juce::Colour colour = pal::silk) {
        g.setColour(colour);
        fit(makeFont(tfCondBold_, size), name, width);
        g.drawText(name, juce::Rectangle<float>(x - width / 2, y - 6, width, 12),
                   juce::Justification::centred, false);
    };
    auto heading = [&](const char* title, float x, float y, float width) {
        auto font = makeFont(tfMichroma_, 9.0f);
        font.setExtraKerningFactor(0.12f);
        fit(font, title, width);
        g.setColour(pal::silk);
        g.drawText(title, juce::Rectangle<float>(x, y - 6, width, 12), juce::Justification::centred, false);
    };
    auto module = [&](float x, float y, float w, float h, const char* title) {
        const juce::Rectangle<float> r(x, y, w, h);
        g.setColour(pal::red);
        g.fillRect(r.translated(-2, 2));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff60719c), x, y,
                                              juce::Colour(0xff7889b1), x + 8, y + h, false));
        g.fillRect(r);
        if (title != nullptr) heading(title, x, y - 6, w);
    };
    module(74, 29, 177, 50, "LFO 1");
    module(74, 92, 177, 40, "LFO 2 / ARPEGGIATOR");
    module(74, 145, 177, 40, "MOD ENV");
    module(261, 29, 44, 126, "OSC 1");
    module(306, 29, 101, 126, "OSC 2");
    module(261, 157, 146, 50, nullptr);
    module(418, 29, 266, 55, "AMPLIFIER");
    module(418, 97, 266, 110, "FILTER");
    module(716, 29, 232, 81, "ANALOG UNISON");

    g.setColour(pal::red);
    g.fillRect(724, 46, 52, 21);
    g.fillRect(724, 82, 52, 21);
    g.fillRect(424, 172, 34, 35);
    g.fillRect(589, 185, 34, 16);
    g.fillRect(31, 201, 123, 19);
    g.fillRect(31, 243, 220, 20);
    g.fillRect(31, 170, 31, 15);
    g.fillRect(53, 296, 62, 16);
    g.fillRect(195, 266, 57, 51);
    g.drawRect(29, 81, 34, 65, 1);
    g.drawRect(31, 216, 123, 43, 1);
    g.drawLine(261, 103, 407, 103, 0.8f);
    g.drawLine(305, 29, 305, 155, 1.0f);

    heading("MASTER", 25, 27, 42);
    heading("LEVEL", 25, 35, 42);
    text("UNISON", 756, 40, 42, 8);
    text("Velocity / morph", 46, 76, 46, 8);
    text("ACTIVE", 50, 86, 24, 8);
    text("SET", 46, 95, 30, 8);
    text("CLEAR", 46, 123, 30, 8);
    text("MANUAL", 50, 153, 27, 8);
    text("PERF. MODE", 46, 181, 30, 7, pal::navy);
    text("Waveform", 138, 36, 43);
    text("Destination", 182, 36, 45);
    text("Destination", 201, 151, 36);
    text("Waveform", 283, 36, 42);
    text("Waveform", 383, 36, 42);
    text("Noise colour", 334, 94, 42, 8, pal::navy);
    text("OSC 2 > OSC 1", 334, 163, 46, 8);
    text("DEMO", 334, 202, 28, 8, pal::navy);
    text("Filter type", 661, 101, 40, 8);
    text("BP", 636, 114, 12, 8);
    text("PANIC", 661, 202, 30, 8, pal::navy);
    text("ECHO", 201, 102, 21, 7);
    text("RND", 203, 112, 17, 7);
    text("UP/DN", 204, 122, 22, 7);
    g.setColour(pal::silk);
    g.strokePath(juce::Drawable::parseSVGPath("M644 109H642V119H644 M191 97H193V107H191 M193 107H195V117H193 M191 117H193V127H191"),
                 juce::PathStrokeType(0.65f));

    heading("PROGRAM", 72, 192, 49);
    text("STORE", 137, 194, 32);
    text("Portamento", 235, 193, 38);
    g.setColour(pal::silk);
    g.fillPath(juce::Drawable::parseSVGPath("M64 203L68 196L72 203Z M64 213H72L68 220Z"));
    const char* functions[] = { "TUNE", "OUT MODE", "LOCAL", "PRG.CTRL", "MIDI CH", "SPECIAL", "SYSTEM" };
    for (int i = 0; i < 7; ++i)
        text(functions[i], 46.0f + float(i) * 31.4f, 258, 30, 7.5f, pal::navy);
    text("OCT SHIFT", 84, 271, 50);
    text("DUMP ALL", 68, 308, 30, 7.5f, pal::navy);
    text("DUMP ONE", 99, 308, 30, 7.5f, pal::navy);
    text("Pitch bend", 159, 303, 52, 10);
    text("SHIFT", 204, 304, 19, 8, pal::navy);
    text("MORPH", 235, 312, 25, 8);
    g.setColour(pal::silk);
    g.drawEllipse(215.8f, 308.8f, 6.4f, 6.4f, 1.0f);

    for (const auto& led : leds_) {
        if (led.glyph != GlyphKind::None)
            drawGlyph(g, led.glyph, { led.pos.x + 6, led.pos.y - 4, 13, 8 });
        if (led.label.isEmpty()) continue;
        fit(makeFont(tfCondBold_, 8.5f), led.label, led.labelWidth);
        g.setColour(pal::silk);
        g.drawText(led.label, juce::Rectangle<float>(led.pos.x + 5, led.pos.y - 5, 42, 10),
                   juce::Justification::centredLeft, false);
    }
    for (const auto& k : knobs_) {
        const float x = k.bounds.getCentreX();
        const float y = k.bounds.getCentreY();
        g.setColour(pal::silk);
        g.drawLine(x - 10, y + 8, x - 13, y + 10, 1.1f);
        g.drawLine(x + 10, y + 8, x + 13, y + 10, 1.1f);
        if (k.bipolar) g.drawLine(x, y - 14, x, y - 11, 1.1f);
        if (k.adcCh == nl1::NordLead1Board::ADC_MASTER_LEVEL || k.adcCh == nl1::NordLead1Board::ADC_PORTAMENTO)
            continue;
        if (k.adcCh == nl1::NordLead1Board::ADC_OSC_MIX) {
            text("OSC 1    Mix    OSC 2", x - 2, y + 17, 47, 8);
            continue;
        }
        if (k.adcCh == nl1::NordLead1Board::ADC_LFO2_AMT) {
            text(k.label, x, y + 17, 42, 8.5f);
            continue;
        }
        text(k.label, x, y + 17, 50, 9.5f);
    }
    for (float y : { 57.0f, 119.0f }) {
        g.setColour(pal::silk);
        const auto env = juce::Drawable::parseSVGPath("M-10 5L-5 0L0 3H5L10 6");
        for (float x : { 441.0f, 496.0f, 551.0f, 606.0f })
            g.strokePath(env, juce::PathStrokeType(0.9f), juce::AffineTransform::translation(x, y - 21));
    }
    g.setColour(pal::silk);
    auto caption = makeFont(tfMichroma_, 7.7f);
    caption.setExtraKerningFactor(0.52f);
    const juce::String legend = "POLYPHONIC LEAD SYNTHESIZER - OPENAM";
    fit(caption, legend, 423);
    g.drawText(legend, 260, 209, 425, 10,
               juce::Justification::centred, false);

    text("0", 334, 44, 9, 8);
    text("-12", 317, 51, 14, 7);
    text("+12", 351, 51, 14, 7);
    text("-24", 315, 65, 14, 7);
    text("+24", 353, 65, 14, 7);
    text("-", 317, 135, 6);
    text("+", 351, 135, 6);
    text("-", 215, 171, 6);
    text("+", 247, 171, 6);
    text("0", 334, 110, 9, 8);
    text("1", 213, 109, 6, 7);
    text("2", 218, 99, 6, 7);
    text("3", 238, 99, 6, 7);
    text("4", 243, 109, 6, 7);

    g.setColour(pal::logoInk);
    drawWordmark(g, tfMichroma_);
    auto sub = makeFont(tfMichroma_, 13.0f);
    sub.setExtraKerningFactor(0.62f);
    fit(sub, "virtual analog", 202);
    g.drawText("virtual analog", 1275, 202, 204, 14, juce::Justification::centred, false);
}

void NordLead1Panel::draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask, bool emissive) const {
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    const float t = w * 0.19f;
    const float skew = 1.1f;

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
            g.setColour(juce::Colour(0xFFFF1705));
            g.strokePath(segs[i], juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colour(0xFFFF4924));
            g.fillPath(segs[i]);
            continue;
        }
        g.setColour(juce::Colour(0x44FF241C));
        g.strokePath(segs[i], juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0xffff6131));
        g.fillPath(segs[i]);
    }

    const bool dp = (mask & 0x01u) != 0;
    const float dpx = x + w + 1.0f;
    const float dpy = y + h - t;
    if (emissive && dp) {
        g.setColour(juce::Colour(0xFFFF4924));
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

void NordLead1Panel::drawDisplay(juce::Graphics& g, bool emissive) const {
    const auto r = displayRect_;
    if (!emissive) {
        g.setColour(juce::Colour(0x80060008));
        g.fillRoundedRectangle(r.expanded(2).translated(1, 2), 1.6f);
        g.setColour(juce::Colour(0xff200811));
        g.fillRoundedRectangle(r.expanded(1.5f), 1.5f);
        juce::ColourGradient glass(juce::Colour(0xff4b0612), r.getTopLeft(),
                                   juce::Colour(0xff7f0a15), r.getBottomLeft(), false);
        glass.addColour(0.65, juce::Colour(0xff2a030b));
        g.setGradientFill(glass);
        g.fillRoundedRectangle(r, 1);
        g.setColour(juce::Colour(0x91ff8982));
        g.drawLine({ r.getTopLeft(), r.getTopRight() }, 0.8f);
    }
    const auto digit = r.reduced(5, 4).withWidth(11);
    draw7SegDigit(g, digit, snap_.displayRaw[0], emissive);
    draw7SegDigit(g, digit.translated(17, 0), snap_.displayRaw[1], emissive);
    if (emissive) return;

    juce::Path reflection;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0x40ffdee2), r.getTopLeft(),
                                          juce::Colour(0x00ffdad3), r.getBottomRight(), false));
    g.fillPath(reflection);
}

void NordLead1Panel::drawHardwareLed(juce::Graphics& g, juce::Point<float> c, bool lit, bool green) const {
    const auto lens = juce::Rectangle<float>(6.2f, 6.2f).withCentre(c);
    if (lit && green) {
        g.setGradientFill(juce::ColourGradient(pal::ledGreen, c, pal::ledGreen.withAlpha(0.0f),
                                              c.translated(9, 0), true));
        g.fillEllipse(lens.expanded(6));
    }
    g.setColour(juce::Colour(0x77040108));
    g.fillEllipse(lens.expanded(0.65f).translated(0.7f, 1.1f));
    g.setColour(juce::Colour(0xff190b13));
    g.fillEllipse(lens.expanded(0.45f));
    const auto tint = green ? pal::ledGreen : pal::rubyCore;
    juce::ColourGradient dome(tint.withMultipliedBrightness(0.49f), c.translated(-1, -1),
                              juce::Colour(0xff1b080e), c.translated(1, 2), true);
    dome.addColour(0.8, tint.withMultipliedBrightness(0.21f));
    dome.addColour(0.95, tint.withMultipliedBrightness(0.4f));
    if (lit) {
        dome = juce::ColourGradient(juce::Colour(0xfffff9d5), c.translated(-0.5f, -0.5f),
                                    tint.withMultipliedBrightness(0.48f), c.translated(2, 2), true);
        dome.addColour(0.35, green ? juce::Colour(0xffb9ffdc) : juce::Colour(0xffffda8c));
        dome.addColour(0.65, tint);
    }
    g.setGradientFill(dome);
    g.fillEllipse(lens);
    g.setColour(juce::Colour(0xb5ffffff));
    g.fillEllipse(c.x - 1.9f, c.y - 2.0f, 1.8f, 1.0f);
}

void NordLead1Panel::drawGlyph(juce::Graphics& g, GlyphKind kind, juce::Rectangle<float> r) const {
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
            // Clean textbook two-tooth sawtooth icon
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
        default:
            return;
    }
    g.setColour(pal::silk);
    g.strokePath(p, juce::PathStrokeType(1.0f));
}

void NordLead1Panel::drawPanelKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const {
    const auto r = k.bounds;
    const auto face = r.reduced(1.1f).translated(-0.5f, -1.7f);
    const auto c = face.getCentre();
    g.setColour(juce::Colours::white);
    g.drawImage(knobSprite_, juce::Rectangle<float>(r.getX() - 8.0f, r.getY() - 8.0f, 44.0f, 44.0f));
    const float angle = (value - 0.5f) * 1.43f * kPi;
    const auto pointer = juce::Line<float>(c.getPointOnCircumference(1.8f, angle),
                                           c.getPointOnCircumference(11.0f, angle));
    g.setColour(pal::silk);
    g.drawLine(pointer, 2.45f);
    if (!hovered && !active) return;
    g.setColour(active ? pal::accentActive : pal::silk);
    g.drawEllipse(face.expanded(1.4f), 1.1f);
}

void NordLead1Panel::drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered, bool latched) const {
    auto r = b.bounds;
    if (b.hwBit == OpenAmNl1Processor::BTN_SHIFT) r.removeFromBottom(10);
    if (b.hwBit == kModWheelDestBtn) {
        if (hovered || down) {
            g.setColour(pal::silk);
            g.drawRect(r, 1.0f);
        }
        return;
    }
    const bool store = b.hwBit == OpenAmNl1Processor::BTN_STORE;
    g.setColour(juce::Colour(0x55ffffff));
    g.fillRoundedRectangle(r.translated(0, 0.8f), 1.3f);
    g.setColour(juce::Colour(store ? 0xff680511 : 0xff09090d));
    g.fillRoundedRectangle(r, 1.3f);

    const auto base = r.reduced(1.4f);
    const auto cap = base.reduced(1.7f, 1.7f).translated(0, down ? 0.9f : -1.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(store ? 0xffa70f21 : 0xff101013), base.getTopLeft(),
                                          juce::Colour(store ? 0xffec4143 : 0xff404144), base.getBottomRight(), false));
    g.fillRoundedRectangle(base, 1.25f);
    g.setColour(juce::Colour(0x99000000));
    g.fillRoundedRectangle(cap.translated(0.6f, 1.2f).expanded(0.6f), 5);
    auto top = juce::Colour(store ? 0xfffa5252 : 0xff46494b);
    auto bottom = juce::Colour(store ? 0xffbc0d1b : 0xff212325);
    if (hovered) top = top.brighter(0.3f);
    if (down) std::swap(top, bottom);
    g.setGradientFill(juce::ColourGradient(top, cap.getTopLeft(), bottom, cap.getBottomRight(), false));
    g.fillRoundedRectangle(cap, 5);
    g.setColour(juce::Colour(0x36ffffff));
    g.drawRoundedRectangle(cap, 5, 0.55f);
    if (latched || hovered) {
        g.setColour(latched ? pal::accentActive : pal::silk);
        g.drawRoundedRectangle(r, 1.5f, 1.0f);
    }
}

void NordLead1Panel::drawPitchStick(juce::Graphics& g) const {
    const auto slot = pitchTroughRect();
    g.setColour(juce::Colour(0x39ffffff));
    g.fillRect(slot.expanded(0.7f));
    g.setColour(juce::Colour(0xff08060a));
    g.fillRect(slot);
    const float bend = std::clamp(snap_.pitchStick, -1.0f, 1.0f);
    g.setColour(juce::Colours::white);
    const auto xf = juce::AffineTransform::scale(1.0f / float(kTexScale))
                        .translated(-22.0f, -18.0f)
                        .rotated(bend * 0.10f)
                        .translated(slot.getCentreX() + bend * 13.0f, slot.getCentreY() - 2.0f);
    g.drawImageTransformed(pitchStickSprite_, xf);
}

void NordLead1Panel::drawModWheel(juce::Graphics& g) const {
    const auto slot = modWheelSlotRect();
    const auto wheel = slot.reduced(2, 1);
    const auto c = wheel.getCentre();
    g.setColour(juce::Colour(0x36ffffff));
    g.fillRect(slot.expanded(0.7f));
    g.setColour(juce::Colour(0xff08070b));
    g.fillRect(slot);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0x9008060a), c.x + 4, c.y,
                                          juce::Colour(0x0008060a), c.x + 18, c.y, false));
    g.fillEllipse(wheel.translated(5, 2).expanded(4, 0));

    juce::ColourGradient stone(juce::Colour(0xff4b4a46), wheel.getTopLeft(), juce::Colour(0xff343330), wheel.getBottomLeft(), false);
    stone.addColour(0.10, juce::Colour(0xffa3a29c));
    stone.addColour(0.35, juce::Colour(0xffd3d2c9));
    stone.addColour(0.64, juce::Colour(0xffc4c3bc));
    stone.addColour(0.90, juce::Colour(0xff84837d));
    g.setGradientFill(stone);
    g.fillRoundedRectangle(wheel, 5.5f);
    juce::ColourGradient bevel(juce::Colour(0x68000000), wheel.getTopLeft(),
                               juce::Colour(0xcf030207), wheel.getTopRight(), false);
    bevel.addColour(0.19, juce::Colour(0x55ffffff));
    bevel.addColour(0.51, juce::Colours::transparentBlack);
    g.setGradientFill(bevel);
    g.fillRoundedRectangle(wheel, 5.5f);
    float top, bottom;
    modWheelGrooveBounds(top, bottom);
    const float groove = bottom - snap_.modWheel * (bottom - top);
    {
        juce::Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(wheel.reduced(1, 3).toNearestInt());
        g.setTiledImageFill(stoneGrain_, int(wheel.getX()), juce::roundToInt(groove), 1.0f);
        g.fillRect(wheel);
    }
    g.setColour(juce::Colour(0x99ffffff));
    g.fillRect(wheel.getX(), groove, wheel.getWidth(), 1.4f);
    g.setColour(juce::Colour(0xb32e2b28));
    g.fillRect(wheel.getX(), groove - 1.0f, wheel.getWidth(), 1.55f);
}

juce::Rectangle<float> NordLead1Panel::blackKeyRectFor(int keyIndex, int whiteIndexBefore) const {
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();
    const float bw = ww * 0.58f;
    const float bh = wh * 0.625f;
    const float offset = kBlackOffset[keyIndex % 12] * ww;
    return { keybedRect_.getX() + float(whiteIndexBefore) * ww - bw * 0.5f + offset,
             keybedRect_.getY(), bw, bh };
}

void NordLead1Panel::drawKeybed(juce::Graphics& g, uint64_t notesLo, uint64_t notesHi,
                                juce::Rectangle<float> clipF) const {
    const float ww = keybedRect_.getWidth() / 29.0f;
    const float wh = keybedRect_.getHeight();
    auto isNoteDown = [&](int midi) {
        if (midi < 64) return (notesLo & (1ULL << midi)) != 0;
        return (notesHi & (1ULL << (midi - 64))) != 0;
    };

    int wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (kIsBlackKey[k % 12]) continue;
        const juce::Rectangle<float> key(keybedRect_.getX() + float(wi++) * ww, keybedRect_.getY(),
                                         ww - 1.4f, wh);
        if (!key.intersects(clipF)) continue;
        const bool down = isNoteDown(36 + k);
        const auto face = key.withTrimmedBottom(down ? 1.0f : 5.0f);
        juce::ColourGradient edge(juce::Colour(0xff87847e), key.getBottomLeft(),
                                  juce::Colour(0xffd4d1ca), key.getBottomLeft().translated(0, -6), false);
        g.setGradientFill(edge);
        g.fillRoundedRectangle(key, 3);
        juce::ColourGradient plastic(juce::Colour(0xff85827e), face.getTopLeft(),
                                     juce::Colour(0xffc7c4bd), face.getBottomLeft(), false);
        plastic.addColour(0.035, juce::Colour(0xffdad8d4));
        plastic.addColour(0.22, juce::Colour(0xffefeeea));
        plastic.addColour(0.65, juce::Colour(0xfff9f8f5));
        plastic.addColour(0.96, juce::Colour(0xffefede9));
        plastic.addColour(0.987, juce::Colour(0xfffdfcf9));
        g.setGradientFill(plastic);
        g.fillRoundedRectangle(face, 3);
        juce::ColourGradient side(juce::Colour(0x46090403), face.getTopLeft(),
                                  juce::Colour(0x680b0907), face.getTopRight(), false);
        side.addColour(0.055, juce::Colour(0x66ffffff));
        side.addColour(0.16, juce::Colours::transparentBlack);
        side.addColour(0.88, juce::Colours::transparentBlack);
        side.addColour(0.96, juce::Colour(0x18000000));
        g.setGradientFill(side);
        g.fillRoundedRectangle(face, 3);
        if (down) {
            juce::ColourGradient depression(juce::Colour(0x73151014), face.getBottomLeft(),
                                            juce::Colour(0x18151014), face.getBottomRight(), false);
            depression.addColour(0.2, juce::Colour(0x2a151014));
            depression.addColour(0.89, juce::Colour(0x21151014));
            g.setGradientFill(depression);
            g.fillRoundedRectangle(face, 3);
        }
    }

    wi = 0;
    for (int k = 0; k < 49; ++k) {
        if (!kIsBlackKey[k % 12]) {
            wi++;
            continue;
        }
        const bool down = isNoteDown(36 + k);
        const auto key = blackKeyRectFor(k, wi);
        if (!key.expanded(6.0f, 2.0f).intersects(clipF)) continue;
        const auto face = key.reduced(2.2f, 0).withTrimmedBottom(down ? 3.5f : 10.0f);
        const float cast = down ? 1.5f : 4.5f;
        for (float offset = 1.0f; offset > 0.0f; offset -= 0.125f) {
            g.setColour(juce::Colour(0x120d0806));
            g.fillRoundedRectangle(key.translated(cast * offset, cast * offset * 0.65f)
                                      .expanded(cast * offset, 1), 3);
        }
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff09090b), key.getBottomLeft(),
                                              juce::Colour(0xff262529), key.getBottomLeft().translated(0, -12), false));
        g.fillRoundedRectangle(key, 2.0f);
        juce::ColourGradient ebony(juce::Colour(0xff0a0a0c), face.getTopLeft(),
                                   juce::Colour(0xff111115), face.getBottomLeft(), false);
        ebony.addColour(0.17, juce::Colour(0xff242529));
        ebony.addColour(0.28, juce::Colour(0xff1c1d21));
        ebony.addColour(0.31, juce::Colour(0xff111216));
        ebony.addColour(0.91, juce::Colour(0xff1b1b1d));
        ebony.addColour(0.978, juce::Colour(0xff3f4043));
        ebony.addColour(0.986, juce::Colour(0xffb0b3b4));
        g.setGradientFill(ebony);
        g.fillRoundedRectangle(face, 2.3f);
        juce::ColourGradient gloss(juce::Colour(0x88000000), face.getTopLeft(),
                                   juce::Colour(0x90000000), face.getTopRight(), false);
        gloss.addColour(0.06, juce::Colour(0x42f4f4f4));
        gloss.addColour(0.12, juce::Colours::transparentBlack);
        gloss.addColour(0.83, juce::Colours::transparentBlack);
        gloss.addColour(0.94, juce::Colour(0x25ffffff));
        g.setGradientFill(gloss);
        g.fillRoundedRectangle(face, 2.3f);
        if (down) {
            g.setColour(juce::Colour(0x694a0d12));
            g.fillRoundedRectangle(face, 2.3f);
        }
    }
    const auto shadow = keybedRect_.withHeight(14);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0x9212060b), shadow.getTopLeft(),
                                          juce::Colours::transparentBlack, shadow.getBottomLeft(), false));
    g.fillRect(shadow);
}

juce::String NordLead1Panel::formatKnobValue(const KnobItem& k, float v) const {
    if (k.paramId == "openam_unison_voices")
        return juce::String(std::clamp(int(std::lround(2.0f + v * 10.0f)), 2, 12)) + " voices";
    if (k.paramId == "openam_unison_detune")
        return juce::String(v * 50.0f, 1) + " ct";
    if (k.paramId == "openam_unison_spread")
        return juce::String(int(std::lround(v * 100.0f))) + "%";
    if (k.adcCh == nl1::NordLead1Board::ADC_OSC2_SEMI) {
        const int st = int(std::lround((v - 0.5f) * 120.0f));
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

juce::Rectangle<int> NordLead1Panel::currentHudBounds() const {
    juce::String txt;
    float anchorX = 0.0f;
    float anchorY = 0.0f;

    if (draggingPitch_ || hoverPitch_) {
        const int pct = int(std::lround(snap_.pitchStick * 100.0f));
        txt = "PITCH STICK : " + juce::String(pct > 0 ? "+" : "") + juce::String(pct) + "%";
        anchorX = pitchTroughRect().getCentreX();
        anchorY = pitchTroughRect().getY() - 26.0f;
    }
    if (txt.isEmpty() && (draggingMod_ || hoverMod_)) {
        const int pct = int(std::lround(snap_.modWheel * 100.0f));
        txt = "MOD WHEEL : " + juce::String(pct) + "%";
        anchorX = modWheelSlotRect().getCentreX();
        anchorY = modWheelSlotRect().getY() - 26.0f;
    }
    if (txt.isEmpty()) {
        const int idx = (draggingKnob_ >= 0) ? draggingKnob_ : hoverKnob_;
        if (idx < 0 || idx >= int(knobs_.size())) return {};
        const auto& k = knobs_[size_t(idx)];
        const float v = knobNormValue(k);
        txt = k.label + " : " + formatKnobValue(k, v);
        anchorX = k.bounds.getCentreX();
        anchorY = std::max(6.0f, k.bounds.getY() - 32.0f);
    }

    const auto font = makeFont(tfMono_, 11.2f);
    const float tw = juce::GlyphArrangement::getStringWidth(font, txt) + 20.0f;
    const float hx = std::clamp(anchorX - tw * 0.5f, 10.0f, float(kLogicalW) - 10.0f - tw);
    return juce::Rectangle<float>(hx, anchorY, tw, 22.0f).expanded(3.0f).getSmallestIntegerContainer();
}

void NordLead1Panel::drawFloatingHud(juce::Graphics& g) const {
    juce::String txt;
    float anchorX = 0.0f;
    float anchorY = 0.0f;
    bool active = false;

    if (draggingPitch_ || hoverPitch_) {
        const int pct = int(std::lround(snap_.pitchStick * 100.0f));
        txt = "PITCH STICK : " + juce::String(pct > 0 ? "+" : "") + juce::String(pct) + "%";
        anchorX = pitchTroughRect().getCentreX();
        anchorY = pitchTroughRect().getY() - 26.0f;
        active = draggingPitch_;
    }
    if (txt.isEmpty() && (draggingMod_ || hoverMod_)) {
        const int pct = int(std::lround(snap_.modWheel * 100.0f));
        txt = "MOD WHEEL : " + juce::String(pct) + "%";
        anchorX = modWheelSlotRect().getCentreX();
        anchorY = modWheelSlotRect().getY() - 26.0f;
        active = draggingMod_;
    }
    if (txt.isEmpty()) {
        const int idx = (draggingKnob_ >= 0) ? draggingKnob_ : hoverKnob_;
        if (idx < 0 || idx >= int(knobs_.size())) {
            lastHudRect_ = {};
            return;
        }
        const auto& k = knobs_[size_t(idx)];
        const float v = knobNormValue(k);
        txt = k.label + " : " + formatKnobValue(k, v);
        anchorX = k.bounds.getCentreX();
        anchorY = std::max(6.0f, k.bounds.getY() - 32.0f);
        active = (draggingKnob_ >= 0);
    }

    const auto font = makeFont(tfMono_, 11.2f);
    const float tw = juce::GlyphArrangement::getStringWidth(font, txt) + 20.0f;
    const float hx = std::clamp(anchorX - tw * 0.5f, 10.0f, float(kLogicalW) - 10.0f - tw);
    const juce::Rectangle<float> box(hx, anchorY, tw, 22.0f);
    lastHudRect_ = box.expanded(3.0f).getSmallestIntegerContainer();

    g.setColour(juce::Colour(0xEE121419));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(active ? pal::accentActive : juce::Colour(0xB8FFFFFF));
    g.drawRoundedRectangle(box, 4.0f, 1.05f);
    g.setFont(font);
    g.setColour(pal::inkBright);
    g.drawText(txt, box.toNearestInt(), juce::Justification::centred);
}

void NordLead1Panel::updateDisplayBloomCache() {
    constexpr int kDispW2 = kDispBloomW * kTexScale;
    constexpr int kDispH2 = kDispBloomH * kTexScale;
    displayBloom2x_.assign(size_t(kDispW2 * kDispH2) * 3u, 0u);
    if (dispBloomSrc_.isNull()) {
        dispBloomSrc_ = juce::Image(juce::Image::ARGB, kDispBloomW, kDispBloomH, true, juce::SoftwareImageType());
        dispBloomTmp_ = juce::Image(juce::Image::ARGB, kDispBloomW, kDispBloomH, true, juce::SoftwareImageType());
    }
    struct BloomPass { int radius; float gain; };
    const BloomPass passes[] = { { 6, 1.16f }, { 2, 0.85f }, { 1, 0.48f } };
    for (const BloomPass& pass : passes) {
        dispBloomSrc_.clear(dispBloomSrc_.getBounds(), juce::Colours::black);
        {
            juce::Graphics emitters(dispBloomSrc_);
            emitters.addTransform(juce::AffineTransform::translation(float(-kDispBloomX), float(-kDispBloomY)));
            drawDisplay(emitters, true);
        }
        blurAxis(dispBloomSrc_, dispBloomTmp_, pass.radius, true);
        blurAxis(dispBloomTmp_, dispBloomSrc_, pass.radius, false);
        blurAxis(dispBloomSrc_, dispBloomTmp_, pass.radius, true);
        blurAxis(dispBloomTmp_, dispBloomSrc_, pass.radius, false);
        accumulateUpsampledBloom(displayBloom2x_, kDispW2, kDispH2, dispBloomSrc_, pass.gain);
    }
}

void NordLead1Panel::rebuildLampRegion(juce::Rectangle<int> dirtyLogical) {
    const auto region = dirtyLogical.getIntersection({ 0, 0, kLampWidth, kLampHeight });
    if (region.isEmpty()) return;
    const juce::Rectangle<int> r2(region.getX() * kTexScale, region.getY() * kTexScale,
                                  region.getWidth() * kTexScale, region.getHeight() * kTexScale);

    {
        juce::Image::BitmapData baseData(chassisLampBase_, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dstData(lampCache_, juce::Image::BitmapData::writeOnly);
        const size_t rowBytes = size_t(r2.getWidth()) * sizeof(juce::PixelARGB);
        for (int y = r2.getY(); y < r2.getBottom(); ++y) {
            const auto* srcRow = reinterpret_cast<const juce::PixelARGB*>(baseData.getLinePointer(y));
            auto* dstRow = reinterpret_cast<juce::PixelARGB*>(dstData.getLinePointer(y));
            std::memcpy(dstRow + r2.getX(), srcRow + r2.getX(), rowBytes);
        }
    }

    {
        juce::Graphics lamps(lampCache_);
        lamps.reduceClipRegion(r2);
        lamps.addTransform(juce::AffineTransform::scale(float(kTexScale)));
        const auto regionF = region.toFloat();
        if (regionF.intersects(displayRect_.expanded(4.0f)))
            drawDisplay(lamps, false);
        for (const auto& led : leds_) {
            if (regionF.expanded(8.0f).contains(led.pos))
                drawHardwareLed(lamps, led.pos, (snap_.ledMask & (1ULL << led.logicalId)) != 0);
        }
    }

    juce::Image::BitmapData frameData(lampCache_, juce::Image::BitmapData::readWrite);
    auto addStamp2x = [&](juce::Rectangle<int> stampBox2x, const std::vector<uint16_t>& rgb2x) {
        const auto inter = r2.getIntersection(stampBox2x);
        if (inter.isEmpty()) return;
        const int sw = stampBox2x.getWidth();
        for (int y = inter.getY(); y < inter.getBottom(); ++y) {
            auto* frameRow = reinterpret_cast<juce::PixelARGB*>(frameData.getLinePointer(y));
            const uint16_t* kRow = rgb2x.data() + size_t((y - stampBox2x.getY()) * sw) * 3u;
            for (int x = inter.getX(); x < inter.getRight(); ++x) {
                const int kx = (x - stampBox2x.getX()) * 3;
                const uint16_t ar = kRow[kx + 0];
                const uint16_t ag = kRow[kx + 1];
                const uint16_t ab = kRow[kx + 2];
                if ((ar | ag | ab) == 0u) continue;
                frameRow[x].setARGB(255,
                                    uint8_t(std::min(255, int(frameRow[x].getRed()) + int(ar))),
                                    uint8_t(std::min(255, int(frameRow[x].getGreen()) + int(ag))),
                                    uint8_t(std::min(255, int(frameRow[x].getBlue()) + int(ab))));
            }
        }
    };

    addStamp2x({ kDispBloomX * kTexScale, kDispBloomY * kTexScale,
                 kDispBloomW * kTexScale, kDispBloomH * kTexScale }, displayBloom2x_);

    for (const auto& led : leds_) {
        if ((snap_.ledMask & (1ULL << led.logicalId)) == 0) continue;
        const int cx2 = juce::roundToInt(led.pos.x * float(kTexScale));
        const int cy2 = juce::roundToInt(led.pos.y * float(kTexScale));
        addStamp2x({ cx2 - kLedBloom2x / 2, cy2 - kLedBloom2x / 2, kLedBloom2x, kLedBloom2x }, ledBloom2x_);
    }
}

void NordLead1Panel::paint(juce::Graphics& g) {
    const auto clip = g.getClipBounds().getIntersection(getLocalBounds());
    if (clip.isEmpty()) return;
    const auto clipF = clip.toFloat();

    const int chassisH = kLogicalH - int(kUtilH);
    const auto chassisClip = clip.getIntersection({ 0, 0, kLogicalW, chassisH });
    if (!chassisClip.isEmpty()) {
        g.setColour(juce::Colours::white);
        g.drawImage(chassisCache_,
                    chassisClip.getX(), chassisClip.getY(), chassisClip.getWidth(), chassisClip.getHeight(),
                    chassisClip.getX() * kTexScale, chassisClip.getY() * kTexScale,
                    chassisClip.getWidth() * kTexScale, chassisClip.getHeight() * kTexScale);
    }

    const std::array<uint8_t, 2> digits { snap_.displayRaw[0], snap_.displayRaw[1] };
    if (lampCache_.isNull()) {
        chassisLampBase_ = chassisCache_.getClippedImage({ 0, 0, kLampWidth * kTexScale, kLampHeight * kTexScale }).createCopy();
        lampCache_ = juce::Image(juce::Image::ARGB, kLampWidth * kTexScale, kLampHeight * kTexScale, false, juce::SoftwareImageType());
        updateDisplayBloomCache();
        rebuildLampRegion({ 0, 0, kLampWidth, kLampHeight });
        lastLeds_ = snap_.ledMask;
        lastDigits_ = digits;
    } else if (lastLeds_ != snap_.ledMask || lastDigits_ != digits) {
        juce::RectangleList<int> dirtyLamps;
        if (lastDigits_ != digits) {
            updateDisplayBloomCache();
            dirtyLamps.add(juce::Rectangle<int>(kDispBloomX, kDispBloomY, kDispBloomW, kDispBloomH));
            lastDigits_ = digits;
        }
        const uint64_t diff = lastLeds_ ^ snap_.ledMask;
        if (diff != 0) {
            for (const auto& led : leds_) {
                if ((diff & (1ULL << led.logicalId)) != 0) {
                    dirtyLamps.add(juce::Rectangle<int>(int(std::floor(led.pos.x)) - kLedBloomHalf - 1,
                                                        int(std::floor(led.pos.y)) - kLedBloomHalf - 1,
                                                        kLedBloomLogical + 2, kLedBloomLogical + 2));
                }
            }
            lastLeds_ = snap_.ledMask;
        }
        for (const auto& dr : dirtyLamps)
            rebuildLampRegion(dr);
    }

    const auto lampClip = clip.getIntersection({ 0, 0, kLampWidth, kLampHeight });
    if (!lampClip.isEmpty()) {
        g.setColour(juce::Colours::white);
        g.drawImage(lampCache_,
                    lampClip.getX(), lampClip.getY(), lampClip.getWidth(), lampClip.getHeight(),
                    lampClip.getX() * kTexScale, lampClip.getY() * kTexScale,
                    lampClip.getWidth() * kTexScale, lampClip.getHeight() * kTexScale);
    }

    const bool unisonOn = proc_.apvts().getRawParameterValue("openam_unison_on") != nullptr
                       && proc_.midiCc().valueFor("openam_unison_on") >= 0.5f;
    const int unisonModel = proc_.apvts().getRawParameterValue("openam_unison_model") != nullptr
                          ? std::clamp(int(std::lround(proc_.midiCc().valueFor("openam_unison_model"))), 0, 2)
                          : 1;

    for (int i = 0; i < int(knobs_.size()); ++i) {
        const auto& k = knobs_[size_t(i)];
        if (!k.bounds.expanded(12.0f).intersects(clipF)) continue;
        drawPanelKnob(g, k, knobNormValue(k), i == hoverKnob_, i == draggingKnob_);
    }
    for (int i = 0; i < int(buttons_.size()); ++i) {
        const auto& b = buttons_[size_t(i)];
        if (!b.bounds.expanded(4.0f).intersects(clipF)) continue;
        const bool latched = (b.hwBit == OpenAmNl1Processor::BTN_SHIFT && shiftLatched_)
                          || (b.hwBit == OpenAmNl1Processor::BTN_MORPH_SET && morphLatched_)
                          || (b.hwBit == kUnisonOnBtn && unisonOn)
                          || (b.hwBit == kUnisonModelBtn && unisonModel > 0);
        const int bit = (b.hwBit == kModWheelDestBtn) ? int(OpenAmNl1Processor::BTN_SHIFT) : b.hwBit;
        const bool down = (bit >= 0 && bit < 32) ? ((snap_.buttonMask & (1u << bit)) != 0) : false;
        drawTactileButton(g, b, down || latched, i == hoverBtn_, latched);
    }

    if (clipF.intersects(juce::Rectangle<float>(708.0f, 16.0f, 248.0f, 102.0f))) {
        drawHardwareLed(g, { 731.0f, 40.0f }, unisonOn);
        drawHardwareLed(g, { 731.0f, 76.0f }, unisonModel > 0, unisonModel == 2);
        const char* modelTxt = (unisonModel == 0) ? "CLASSIC" : (unisonModel == 1 ? "ANALOG" : "ANA FULL");
        g.setFont(makeFont(tfCondBold_, 7.8f));
        g.setColour(pal::silk);
        g.drawText(modelTxt, juce::Rectangle<float>(737.0f, 71.0f, 34.0f, 10.0f),
                   juce::Justification::centredLeft, false);
        juce::Path caret;
        caret.addTriangle(771.0f, 74.5f, 775.5f, 74.5f, 773.25f, 78.0f);
        g.fillPath(caret);
    }

    if (clipF.intersects(juce::Rectangle<float>(18.0f, 70.0f, 32.0f, 32.0f))) {
        const bool morphLed = ((snap_.ledMask & (1ULL << 1)) != 0) || morphLatched_;
        drawHardwareLed(g, { 34, 86 }, morphLed);
    }
    if (clipF.intersects(juce::Rectangle<float>(18.0f, 137.0f, 32.0f, 32.0f))) {
        const bool manualLed = (snap_.ledMask & (1ULL << 2)) != 0;
        drawHardwareLed(g, { 34, 153 }, manualLed, true);
    }
    if (pitchTroughRect().expanded(22.0f).intersects(clipF))
        drawPitchStick(g);
    if (modWheelSlotRect().expanded(24.0f, 8.0f).intersects(clipF))
        drawModWheel(g);

    const uint64_t activeLo = snap_.activeNotesLo & kKeybedLoMask;
    const uint64_t activeHi = snap_.activeNotesHi & kKeybedHiMask;
    if ((activeLo != 0 || activeHi != 0) && keybedRect_.expanded(8.0f, 12.0f).intersects(clipF)) {
        juce::RectangleList<int> pressedCols;
        for (int k = 0; k < 49; ++k) {
            const int midi = 36 + k;
            const bool down = (midi < 64)
                ? ((activeLo & (1ULL << midi)) != 0)
                : ((activeHi & (1ULL << (midi - 64))) != 0);
            if (down) {
                const auto kb = keyDirtyBounds(k).getIntersection(clip);
                if (!kb.isEmpty()) pressedCols.add(kb);
            }
        }
        if (!pressedCols.isEmpty()) {
            juce::Graphics::ScopedSaveState save(g);
            g.reduceClipRegion(pressedCols);
            drawKeybed(g, snap_.activeNotesLo, snap_.activeNotesHi, pressedCols.getBounds().toFloat());
        }
    }

    if (topBarRect_.intersects(clipF))
        drawUtilityStrip(g, clipF);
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
    const bool np = pitchTroughRect().expanded(6.0f).contains(pt);
    const bool nm = modWheelSlotRect().expanded(8.0f, 4.0f).contains(pt);
    const bool onKey = keybedRect_.contains(pt);

    if (nk != hoverKnob_ || nb != hoverBtn_ || nu != hoverUtil_ || np != hoverPitch_ || nm != hoverMod_) {
        juce::RectangleList<int> dirty;
        if (hoverKnob_ >= 0) dirty.add(knobs_[size_t(hoverKnob_)].bounds.expanded(12.0f).getSmallestIntegerContainer());
        if (nk >= 0) dirty.add(knobs_[size_t(nk)].bounds.expanded(12.0f).getSmallestIntegerContainer());
        if (hoverBtn_ >= 0) dirty.add(buttons_[size_t(hoverBtn_)].bounds.expanded(6.0f).getSmallestIntegerContainer());
        if (nb >= 0) dirty.add(buttons_[size_t(nb)].bounds.expanded(6.0f).getSmallestIntegerContainer());
        if (hoverUtil_ >= 0) dirty.add(utilBtns_[size_t(hoverUtil_)].bounds.expanded(3.0f).getSmallestIntegerContainer());
        if (nu >= 0) dirty.add(utilBtns_[size_t(nu)].bounds.expanded(3.0f).getSmallestIntegerContainer());
        if (!lastHudRect_.isEmpty()) dirty.add(lastHudRect_);

        hoverKnob_ = nk;
        hoverBtn_ = nb;
        hoverUtil_ = nu;
        hoverPitch_ = np;
        hoverMod_ = nm;
        if (onHoverInfo) {
            if (nk >= 0) {
                const auto& k = knobs_[size_t(nk)];
                const float cur = knobNormValue(k);
                onHoverInfo(k.label, formatKnobValue(k, cur), proc_.midiCc().assignment(k.paramId),
                            proc_.midiCc().isLocked(k.paramId), proc_.midiCc().isLearning(k.paramId),
                            "Right-click or Alt-click for Lock Param, MIDI Learn, Value, Reset, or Enter Value");
            } else if (nb >= 0) {
                const auto& b = buttons_[size_t(nb)];
                const auto* hint = "Hardware front-panel button";
                int cc = -1;
                bool locked = false;
                bool learning = false;
                if (b.hwBit == OpenAmNl1Processor::BTN_SHIFT) hint = "Click to latch Shift. Click the destination list to change wheel routing.";
                if (b.hwBit == kModWheelDestBtn) hint = "Click to cycle modulation wheel destinations.";
                if (b.hwBit == kUnisonOnBtn) {
                    hint = "Toggle multi-voice Analog Unison Ensemble stage; right-click for MIDI Learn / Lock / CC.";
                    cc = proc_.midiCc().assignment("openam_unison_on");
                    locked = proc_.midiCc().isLocked("openam_unison_on");
                    learning = proc_.midiCc().isLearning("openam_unison_on");
                }
                if (b.hwBit == kUnisonModelBtn) hint = "Click to cycle Classic / Analog 60% / Analog Full. Right-click for Body & Vintage menu.";
                onHoverInfo(b.label, "Button", cc, locked, learning, hint);
            } else if (nu >= 0) {
                const auto& ub = utilBtns_[size_t(nu)];
                if (ub.id == "mode_12v") {
                    onHoverInfo("12-Voice Expansion", snap_.expansion12Voice ? "12V ON" : "4V STD",
                                proc_.midiCc().assignment("expansion_12v"), proc_.midiCc().isLocked("expansion_12v"),
                                proc_.midiCc().isLearning("expansion_12v"),
                                "Click to toggle PCMCIA 12-voice expansion; right-click for Lock/CC");
                } else {
                    const char* hint = ub.id == "load_rom" ? "Load Lead 1 v2.70 EPROM image (.bin, .rom, or .zip)"
                                     : ub.id == "load_syx" ? "Import SysEx patch or bank (.syx)"
                                     : ub.id == "reset"    ? "Reboot hardware mainboard"
                                                           : "Set editor zoom scale";
                    onHoverInfo(ub.label, "", -1, false, false, hint);
                }
            } else if (np) {
                onHoverInfo("Pitch Stick", juce::String::formatted("%+.0f%%", snap_.pitchStick * 100.0f), -1, false, false, "Wooden Pitch Stick (Shift for fine bend)");
            } else if (nm) {
                onHoverInfo("Mod Wheel", juce::String::formatted("%.0f%%", snap_.modWheel * 100.0f), 1, false, false, "Stone Mod Wheel (double-click to reset)");
            } else {
                onHoverInfo({}, {}, -1, false, false, {});
            }
        }
        const auto nextHud = currentHudBounds();
        if (!nextHud.isEmpty()) dirty.add(nextHud);
        for (const auto& r : dirty) {
            if (!r.isEmpty()) repaint(r);
        }
    }
    const bool interactive = (nk >= 0 || nb >= 0 || nu >= 0 || np || nm || onKey);
    setMouseCursor(interactive ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void NordLead1Panel::mouseExit(const juce::MouseEvent&) {
    if (hoverKnob_ == -1 && hoverBtn_ == -1 && hoverUtil_ == -1 && !hoverPitch_ && !hoverMod_) return;
    juce::RectangleList<int> dirty;
    if (hoverKnob_ >= 0) dirty.add(knobs_[size_t(hoverKnob_)].bounds.expanded(12.0f).getSmallestIntegerContainer());
    if (hoverBtn_ >= 0) dirty.add(buttons_[size_t(hoverBtn_)].bounds.expanded(6.0f).getSmallestIntegerContainer());
    if (hoverUtil_ >= 0) dirty.add(utilBtns_[size_t(hoverUtil_)].bounds.expanded(3.0f).getSmallestIntegerContainer());
    if (!lastHudRect_.isEmpty()) dirty.add(lastHudRect_);
    hoverKnob_ = hoverBtn_ = hoverUtil_ = -1;
    hoverPitch_ = hoverMod_ = false;
    for (const auto& r : dirty) {
        if (!r.isEmpty()) repaint(r);
    }
}

void NordLead1Panel::showKnobContextMenu(int knobIndex) {
    if (knobIndex < 0 || knobIndex >= int(knobs_.size())) return;
    const auto& k = knobs_[size_t(knobIndex)];
    proc_.midiCc().showMenu(k.paramId, *this, localAreaToGlobal(k.bounds.getSmallestIntegerContainer()));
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
        dragStartVal_ = knobNormValue(knobs_[size_t(i)]);
        beginKnobGesture(knobs_[size_t(i)]);
        repaintHudAndControl(knobs_[size_t(i)].bounds.expanded(12.0f));
        return;
    }

    if (popupTrigger) {
        for (const auto& b : buttons_) {
            if (!b.bounds.contains(pt)) continue;
            if (b.hwBit == kUnisonModelBtn) {
                showUnisonModelMenu();
                return;
            }
            if (b.hwBit == kUnisonOnBtn) {
                proc_.midiCc().showMenu("openam_unison_on", *this, localAreaToGlobal(b.bounds.getSmallestIntegerContainer()));
                return;
            }
        }
        for (const auto& ub : utilBtns_) {
            if (ub.id == "mode_12v" && ub.bounds.contains(pt))
                proc_.midiCc().showMenu("expansion_12v", *this, localAreaToGlobal(ub.bounds.getSmallestIntegerContainer()));
        }
        return;
    }
    if (!e.mods.isLeftButtonDown()) return;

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

        if (b.hwBit == kUnisonOnBtn) {
            if (auto* p = proc_.apvts().getParameter("openam_unison_on")) {
                const bool on = proc_.apvts().getRawParameterValue("openam_unison_on")->load() >= 0.5f;
                p->beginChangeGesture();
                p->setValueNotifyingHost(on ? 0.0f : 1.0f);
                p->endChangeGesture();
                proc_.recordUndoSnapshot("openam_unison_on");
            }
            repaint(706, 14, 254, 108);
            return;
        }
        if (b.hwBit == kUnisonModelBtn) {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(proc_.apvts().getParameter("openam_unison_model"))) {
                const int cur = std::clamp(int(std::lround(proc_.apvts().getRawParameterValue("openam_unison_model")->load())), 0, 2);
                p->beginChangeGesture();
                p->setValueNotifyingHost(p->convertTo0to1(float((cur + 1) % 3)));
                p->endChangeGesture();
                proc_.recordUndoSnapshot("openam_unison_model");
            }
            repaint(706, 14, 254, 108);
            return;
        }

        // Latch SHIFT (bit 7) for single-mouse VSTi SHIFT + <button> and SHIFT + knob workflows
        if (b.hwBit == OpenAmNl1Processor::BTN_SHIFT) {
            if (morphLatched_) {
                morphLatched_ = false;
                proc_.uiPressButton(OpenAmNl1Processor::BTN_MORPH_SET, false);
            }
            shiftLatched_ = !shiftLatched_;
            proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, shiftLatched_);
            refreshSnapshot();
            return;
        }

        // Clicking the Mod Wheel destination legend taps shared bit 7 alone -> firmware cycles destination on release
        if (b.hwBit == kModWheelDestBtn) {
            if (morphLatched_) {
                morphLatched_ = false;
                proc_.uiPressButton(OpenAmNl1Processor::BTN_MORPH_SET, false);
            }
            if (shiftLatched_) {
                shiftLatched_ = false;
                proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, false);
            }
            proc_.uiTapButton(OpenAmNl1Processor::BTN_SHIFT);
            refreshSnapshot();
            return;
        }

        // Latch MORPH SET (bit 16) when SHIFT is not latched so users can hold MORPH while turning knobs
        if (b.hwBit == OpenAmNl1Processor::BTN_MORPH_SET && !shiftLatched_) {
            if ((proc_.getUiSnapshot().buttonMask & (1u << OpenAmNl1Processor::BTN_SHIFT)) != 0) {
                proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, false);
            }
            morphLatched_ = !morphLatched_;
            proc_.uiPressButton(OpenAmNl1Processor::BTN_MORPH_SET, morphLatched_);
            refreshSnapshot();
            return;
        }

        if (morphLatched_) {
            morphLatched_ = false;
            proc_.uiPressButton(OpenAmNl1Processor::BTN_MORPH_SET, false);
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
        setKnobNormFromUi(knobs_[size_t(draggingKnob_)], nv, false);
        lastKnobVals_[size_t(draggingKnob_)] = knobNormValue(knobs_[size_t(draggingKnob_)]);
        repaintHudAndControl(knobs_[size_t(draggingKnob_)].bounds.expanded(12.0f));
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
        if (key != activeMouseKey_) {
            proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
            activeMouseKey_ = key;
            if (key >= 0)
                proc_.uiSetKeybedKey(key, true, vel);
            refreshSnapshot();
        }
    }
}

void NordLead1Panel::mouseUp(const juce::MouseEvent& e) {
    if (e.mods.isRightButtonDown() && !e.mods.isLeftButtonDown())
        return;
    int prevDragKnob = draggingKnob_;
    endKnobGesture();
    if (draggingKnob_ >= 0 && draggingKnob_ < int(knobs_.size())) {
        proc_.recordUndoSnapshot(knobs_[size_t(draggingKnob_)].paramId);
    }
    draggingKnob_ = -1;
    if (prevDragKnob >= 0 && prevDragKnob < int(knobs_.size()))
        repaintHudAndControl(knobs_[size_t(prevDragKnob)].bounds.expanded(12.0f));
    if (draggingPitch_) {
        draggingPitch_ = false;
        proc_.uiSetPitchStick(0.0f);
    }
    if (draggingMod_) {
        draggingMod_ = false;
        repaintHudAndControl(modWheelSlotRect().expanded(24.0f, 10.0f));
    }
    if (activeMouseKey_ >= 0) {
        proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
        activeMouseKey_ = -1;
    }
    refreshSnapshot();
}

void NordLead1Panel::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu() || e.mods.isRightButtonDown() || e.mods.isAltDown())
        return;
    endKnobGesture();
    draggingKnob_ = -1;
    for (size_t i = 0; i < knobs_.size(); ++i) {
        const auto& k = knobs_[i];
        if (!k.bounds.expanded(5.0f).contains(e.position)) continue;
        proc_.midiCc().clearOverride(k.paramId);
        setKnobNormFromUi(k, k.defaultVal, true);
        proc_.recordUndoSnapshot(k.paramId);
        lastKnobVals_[i] = knobNormValue(k);
        repaintHudAndControl(k.bounds.expanded(12.0f));
        return;
    }
    if (modWheelSlotRect().expanded(8.0f, 4.0f).contains(e.position)) {
        draggingMod_ = false;
        proc_.midiCc().clearOverride("mod_wheel");
        proc_.uiSetModWheel(0.0f);
        refreshSnapshot();
    }
}

void NordLead1Panel::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (!scrollWheelEnabled_ || draggingKnob_ >= 0)
        return;
    for (size_t i = 0; i < knobs_.size(); ++i) {
        const auto& k = knobs_[i];
        if (!k.bounds.expanded(5.0f).contains(e.position)) continue;
        const float cur = knobNormValue(k);
        const float step = (k.paramId == "openam_unison_voices")
            ? 0.1f
            : (e.mods.isShiftDown() ? 0.01f : 0.04f);
        const float nv = std::clamp(cur + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f);
        setKnobNormFromUi(k, nv);
        lastKnobVals_[i] = knobNormValue(k);
        repaintHudAndControl(k.bounds.expanded(12.0f));
        return;
    }
    if (modWheelSlotRect().expanded(8.0f, 4.0f).contains(e.position)) {
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        proc_.uiSetModWheel(std::clamp(snap_.modWheel + (wheel.deltaY > 0 ? step : -step), 0.0f, 1.0f));
        refreshSnapshot();
    }
}

void NordLead1Panel::setOverlayBlockingQwerty(bool blocked) {
    if (overlayBlockingQwerty_ == blocked)
        return;
    overlayBlockingQwerty_ = blocked;
    if (!blocked)
        return;
    bool handled = false;
    for (int i = 0; i < 24; ++i) {
        if (qwertyDown_[size_t(i)]) {
            qwertyDown_[size_t(i)] = false;
            proc_.uiSetKeybedKey(12 + i, false, 0);
            handled = true;
        }
    }
    if (handled)
        refreshSnapshot();
}

bool NordLead1Panel::keyStateChanged(bool) {
    if (!qwertyEnabled_)
        return false;
    const auto mods = juce::ModifierKeys::getCurrentModifiersRealtime();
    const bool focusBlocked = overlayBlockingQwerty_
        || dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr
        || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0;
    const bool blockNew = focusBlocked || mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown();
    bool handled = false;
    for (int i = 0; i < 24; ++i) {
        const bool down = focusBlocked ? false : juce::KeyPress::isKeyCurrentlyDown(kQwertyKeys[i]);
        if (qwertyDown_[size_t(i)] && !down) {
            qwertyDown_[size_t(i)] = false;
            proc_.uiSetKeybedKey(12 + i, false, 0);
            handled = true;
        } else if (!qwertyDown_[size_t(i)] && down && !blockNew) {
            qwertyDown_[size_t(i)] = true;
            proc_.uiSetKeybedKey(12 + i, true, 105);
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
    endKnobGesture();
    draggingKnob_ = -1;
    if (shiftLatched_) {
        shiftLatched_ = false;
        proc_.uiPressButton(OpenAmNl1Processor::BTN_SHIFT, false);
    }
    if (morphLatched_) {
        morphLatched_ = false;
        proc_.uiPressButton(OpenAmNl1Processor::BTN_MORPH_SET, false);
    }
    if (activeMouseKey_ >= 0) {
        proc_.uiSetKeybedKey(activeMouseKey_, false, 0);
        activeMouseKey_ = -1;
    }
}

void NordLead1Panel::openRomChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Lead 1 EPROM (.bin, .rom, or .zip)",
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
        "Load Lead 1 SysEx Bank / Patch (.syx)",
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
