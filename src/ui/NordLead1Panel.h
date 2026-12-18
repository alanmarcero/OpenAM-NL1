#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace nl1ui {

class NordLead1Panel : public juce::Component, private juce::Timer {
public:
    static constexpr int kLogicalW = 1520;
    static constexpr int kLogicalH = 716;

    explicit NordLead1Panel(OpenAmNl1Processor& proc);
    ~NordLead1Panel() override;

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    bool keyStateChanged(bool isKeyDown) override;
    void focusLost(FocusChangeType cause) override;

    void refreshSnapshot();
    void setDisplayedScale(float scale);
    void setPreviewSnapshot(const OpenAmNl1Processor::UiSnapshot& previewSnap);

    // Public geometry & interaction helpers for deterministic verification
    juce::Rectangle<float> pitchTroughRect() const;
    juce::Rectangle<float> modWheelSlotRect() const;
    juce::Rectangle<float> utilButtonBounds(const juce::String& id) const;
    juce::Rectangle<float> hwButtonBounds(int hwBit) const;
    juce::Rectangle<float> keyCenterRect(int key0to48) const;

    std::function<void(float)> onScaleRequest;
    std::function<void(const juce::String& name, const juce::String& value, int cc, bool locked, bool learning, const juce::String& desc)> onHoverInfo;
    void setQwertyEnabled(bool enabled) noexcept { qwertyEnabled_ = enabled; setWantsKeyboardFocus(enabled); }
    void setScrollWheelEnabled(bool enabled) noexcept { scrollWheelEnabled_ = enabled; }

private:
    enum class GlyphKind {
        None,
        WaveTri,
        WaveSaw,
        WavePulse,
        WaveSH,
        WaveNoise,
        FilterLP,
        FilterBP,
        FilterHP
    };

    enum class ButtonAccent {
        Standard,
        ShiftWhiteFrame,
        StoreCrimson
    };

    struct KnobItem {
        int adcCh = 0;
        juce::String paramId;
        juce::String label;
        juce::Rectangle<float> bounds;
        float defaultVal = 0.5f;
        bool bipolar = false;
        juce::String leftHint;
        juce::String rightHint;
    };

    struct ButtonItem {
        int hwBit = -1;
        juce::String label;
        juce::Rectangle<float> bounds;
        ButtonAccent accent = ButtonAccent::Standard;
    };

    struct LedItem {
        int logicalId = -1;
        juce::String label;
        juce::Point<float> pos;
        GlyphKind glyph = GlyphKind::None;
        bool labelAbove = false;
    };

    struct UtilBtn {
        juce::String id;
        juce::String label;
        juce::Rectangle<float> bounds;
    };

    void timerCallback() override;
    void loadEmbeddedFonts();
    void buildTextures();
    void buildLayout();

    void drawTopStudioBar(juce::Graphics& g) const;
    void drawTopFoldLip(juce::Graphics& g) const;
    void drawSectionFrame(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, bool drawAdsrIcon = false) const;
    void drawBrandCorner(juce::Graphics& g) const;
    void draw7SegDisplay(juce::Graphics& g, juce::Rectangle<float> bezel) const;
    void draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask, bool emissive = false) const;
    void drawHardwareLed(juce::Graphics& g, juce::Point<float> center, bool lit, float radius = 4.0f) const;
    void drawGlyph(juce::Graphics& g, GlyphKind kind, juce::Rectangle<float> r, bool lit) const;
    void drawNordKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const;
    void drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered, bool latched) const;
    void drawControllerBay(juce::Graphics& g) const;
    void drawPitchStick(juce::Graphics& g) const;
    void drawModWheel(juce::Graphics& g) const;
    void drawKeybed(juce::Graphics& g) const;
    void drawFloatingHud(juce::Graphics& g) const;
    void paintEmitters(juce::Graphics& g, float spread) const;
    void addEmissiveBloom(juce::Image& frame);

    juce::Rectangle<float> blackKeyRectFor(int keyIndex, int whiteIndexBefore) const;
    void modWheelGrooveBounds(float& outTopY, float& outBottomY) const;
    float modWheelFromY(float y) const;
    float pitchStickFromX(float x) const;
    juce::String formatKnobValue(const KnobItem& k, float v) const;
    int hitTestKeybed(juce::Point<float> pt, uint8_t& outVel) const;
    void showKnobContextMenu(int knobIndex);
    void openRomChooser();
    void openSysexChooser();
    void releaseAllHeldInputs();

    OpenAmNl1Processor& proc_;
    OpenAmNl1Processor::UiSnapshot snap_;
    std::optional<OpenAmNl1Processor::UiSnapshot> previewOverride_;

    juce::Typeface::Ptr tfCondBold_;
    juce::Typeface::Ptr tfSemiBold_;
    juce::Typeface::Ptr tfJostSemi_;
    juce::Typeface::Ptr tfMono_;
    juce::Typeface::Ptr tfMichroma_;

    // Pre-rendered 2x textures for crisp Retina & 125% scaling
    juce::Image chassisCache_;
    juce::Image cheekLeftCache_;
    juce::Image cheekRightCache_;
    juce::Image frameImage_;
    juce::Image bloomSrc_;
    juce::Image bloomTmp_;

    std::vector<KnobItem> knobs_;
    std::vector<ButtonItem> buttons_;
    std::vector<LedItem> leds_;
    std::vector<UtilBtn> utilBtns_;

    juce::Rectangle<float> topBarRect_;
    juce::Rectangle<float> scopeRect_;
    juce::Rectangle<float> meterRect_;
    juce::Rectangle<float> displayRect_;
    juce::Rectangle<float> controllerBayRect_;
    juce::Rectangle<float> pitchStickRect_;
    juce::Rectangle<float> modWheelRect_;
    juce::Rectangle<float> keybedRect_;

    int hoverKnob_ = -1;
    int hoverBtn_ = -1;
    int hoverUtil_ = -1;
    bool hoverPitch_ = false;
    bool hoverMod_ = false;
    int draggingKnob_ = -1;
    float dragStartY_ = 0.0f;
    float dragStartVal_ = 0.0f;
    bool draggingPitch_ = false;
    bool draggingMod_ = false;
    float modDragStartY_ = 0.0f;
    float modDragStartVal_ = 0.0f;
    bool shiftLatched_ = false;
    bool morphLatched_ = false;
    bool qwertyEnabled_ = false;
    bool scrollWheelEnabled_ = true;
    int activeMouseKey_ = -1;
    float activeScale_ = 1.0f;
    std::array<bool, 24> qwertyDown_{};

    std::unique_ptr<juce::FileChooser> fileChooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NordLead1Panel)
};

} // namespace nl1ui
