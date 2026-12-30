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
    static constexpr int kLogicalH = 512;
    static constexpr int kClearMorph = OpenAmNl1Processor::BTN_MORPH_CLEAR; // Hardware bit 24 (v2.70 0x109AD0)
    static constexpr int kModWheelDestBtn = -3; // Legend click target tapping shared Shift/ModWheelDest bit 7
    static constexpr int kUnisonOnBtn = -10;
    static constexpr int kUnisonModelBtn = -11;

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
    void buildUnisonModelMenu(juce::PopupMenu& menu) const;
    void applyUnisonModelMenuResult(int choice);
    juce::Rectangle<float> pitchTroughRect() const;
    juce::Rectangle<float> modWheelSlotRect() const;
    juce::Rectangle<float> utilButtonBounds(const juce::String& id) const;
    juce::Rectangle<float> hwButtonBounds(int hwBit) const;
    juce::Rectangle<float> keyCenterRect(int key0to48) const;
    juce::Point<float> ledPositionForId(int logicalId) const;

    std::function<void(float)> onScaleRequest;
    std::function<void(const juce::String& name, const juce::String& value, int cc, bool locked, bool learning, const juce::String& desc)> onHoverInfo;
    void setQwertyEnabled(bool enabled) noexcept { qwertyEnabled_ = enabled; setWantsKeyboardFocus(enabled); }
    void setOverlayBlockingQwerty(bool blocked);
    void releaseAllHeldInputs();
    void setScrollWheelEnabled(bool enabled) noexcept { scrollWheelEnabled_ = enabled; }

private:
    enum class GlyphKind {
        None,
        WaveTri,
        WaveSaw,
        WavePulse,
        WaveSH
    };

    struct KnobItem {
        int adcCh = 0;
        juce::String paramId;
        juce::String label;
        juce::Rectangle<float> bounds;
        float defaultVal = 0.5f;
        bool bipolar = false;
        const std::atomic<float>* rawPtr = nullptr;
        const MidiCcMapping::Entry* ccEntry = nullptr;
        juce::RangedAudioParameter* param = nullptr;
    };

    struct ButtonItem {
        int hwBit = -1;
        juce::String label;
        juce::Rectangle<float> bounds;
    };

    struct LedItem {
        int logicalId = -1;
        juce::String label;
        juce::Point<float> pos;
        GlyphKind glyph = GlyphKind::None;
        float labelWidth = 30.0f;
    };

    struct UtilBtn {
        juce::String id;
        juce::String label;
        juce::Rectangle<float> bounds;
    };

    void timerCallback() override;
    void refreshSnapshotIfDirty();
    uint64_t computeUiHash(const OpenAmNl1Processor::UiSnapshot& s) const noexcept;
    void loadEmbeddedFonts();
    void buildTextures();
    void buildLayout();

    void drawUtilityStrip(juce::Graphics& g, juce::Rectangle<float> clipF) const;
    void drawSilkscreen(juce::Graphics& g) const;
    void drawDisplay(juce::Graphics& g, bool emissive) const;
    void draw7SegDigit(juce::Graphics& g, juce::Rectangle<float> r, uint8_t mask, bool emissive = false) const;
    void drawHardwareLed(juce::Graphics& g, juce::Point<float> center, bool lit, bool green = false) const;
    void drawGlyph(juce::Graphics& g, GlyphKind kind, juce::Rectangle<float> r) const;
    void drawPanelKnob(juce::Graphics& g, const KnobItem& k, float value, bool hovered, bool active) const;
    void drawTactileButton(juce::Graphics& g, const ButtonItem& b, bool down, bool hovered, bool latched) const;
    void drawPitchStick(juce::Graphics& g) const;
    void drawModWheel(juce::Graphics& g) const;
    void drawKeybed(juce::Graphics& g, uint64_t notesLo, uint64_t notesHi, juce::Rectangle<float> clipF) const;
    void drawFloatingHud(juce::Graphics& g) const;
    juce::Rectangle<int> currentHudBounds() const;
    juce::Rectangle<int> keyDirtyBounds(int key0to48) const;
    void repaintHudAndControl(juce::Rectangle<float> controlBounds);
    void updateDisplayBloomCache();
    void rebuildLampRegion(juce::Rectangle<int> dirtyLogical);

    juce::Rectangle<float> blackKeyRectFor(int keyIndex, int whiteIndexBefore) const;
    void modWheelGrooveBounds(float& outTopY, float& outBottomY) const;
    float modWheelFromY(float y) const;
    float pitchStickFromX(float x) const;
    float knobNormValue(const KnobItem& k) const noexcept;
    void beginKnobGesture(const KnobItem& k);
    void endKnobGesture();
    void setKnobNormFromUi(const KnobItem& k, float norm01, bool wrapGesture = true);
    void showUnisonModelMenu();
    juce::String formatKnobValue(const KnobItem& k, float v) const;
    int hitTestKeybed(juce::Point<float> pt, uint8_t& outVel) const;
    void showKnobContextMenu(int knobIndex);
    void openRomChooser();
    void openSysexChooser();
    bool overlayBlockingQwerty_ = false;

    OpenAmNl1Processor& proc_;
    OpenAmNl1Processor::UiSnapshot snap_;
    std::optional<OpenAmNl1Processor::UiSnapshot> previewOverride_;

    juce::Typeface::Ptr tfCondBold_;
    juce::Typeface::Ptr tfSemiBold_;
    juce::Typeface::Ptr tfJostSemi_;
    juce::Typeface::Ptr tfMono_;
    juce::Typeface::Ptr tfMichroma_;

    juce::Image chassisCache_;
    juce::Image chassisLampBase_;
    juce::Image lampCache_;
    juce::Image stoneGrain_;
    juce::Image knobSprite_;
    juce::Image pitchStickSprite_;
    std::vector<uint16_t> ledBloom2x_;
    std::vector<uint16_t> displayBloom2x_;
    juce::Image dispBloomSrc_;
    juce::Image dispBloomTmp_;
    uint64_t lastLeds_ = 0;
    std::array<uint8_t, 2> lastDigits_{};
    std::vector<float> lastKnobVals_;
    mutable juce::Rectangle<int> lastHudRect_;
    uint64_t lastUiHash_ = 0;
    uint32_t lastUnisonPlateState_ = 0xFFFFFFFFu;
    bool hasUiHash_ = false;

    std::vector<KnobItem> knobs_;
    std::vector<ButtonItem> buttons_;
    std::vector<LedItem> leds_;
    std::vector<UtilBtn> utilBtns_;

    juce::Rectangle<float> topBarRect_;
    juce::Rectangle<float> scopeRect_;
    juce::Rectangle<float> meterRect_;
    juce::Rectangle<float> displayRect_;
    juce::Rectangle<float> keybedRect_;

    int hoverKnob_ = -1;
    int hoverBtn_ = -1;
    int hoverUtil_ = -1;
    bool hoverPitch_ = false;
    bool hoverMod_ = false;
    int draggingKnob_ = -1;
    juce::RangedAudioParameter* activeGestureParam_ = nullptr;
    float dragStartY_ = 0.0f;
    float dragStartVal_ = 0.0f;
    bool draggingPitch_ = false;
    bool draggingMod_ = false;
    float modDragStartY_ = 0.0f;
    float modDragStartVal_ = 0.0f;
    bool shiftLatched_ = false;
    bool morphLatched_ = false;
    bool lastPaintedShiftLatched_ = false;
    bool lastPaintedMorphLatched_ = false;
    bool qwertyEnabled_ = false;
    bool scrollWheelEnabled_ = true;
    int activeMouseKey_ = -1;
    float activeScale_ = 1.0f;
    std::array<bool, 24> qwertyDown_{};

    std::unique_ptr<juce::FileChooser> fileChooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NordLead1Panel)
};

} // namespace nl1ui
