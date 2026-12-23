#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

struct Palette
{
    const char* name;
    juce::uint32 screen, panel, line, text, dim, accent, accent2, warn;
};

//==============================================================================
// The whole front panel is one immediate-mode component (fixed 1000x648 design space, scaled by the editor).
class NatcomContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 648;
    explicit NatcomContent (NatcomProcessor&);
    ~NatcomContent() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseExit (const juce::MouseEvent&) override;

    std::function<void (float)> onScaleRequested;
    void debugSetView (int scopeTab, float hx, float hy);   // used by the offline screenshot tool
    void timerCallbackForTest() { timerCallback(); }        // offline frame-sequence tool


private:
    enum class Kind { Item, Field, Stripe, Toggle, Push, ArrowL, ArrowR, Knob, HwButton, Fader, Tab, Name, Gear, Custom };
    struct Widget
    {
        Kind kind = Kind::Item;
        juce::Rectangle<float> r, track;
        juce::String label, minLabel, maxLabel;
        juce::RangedAudioParameter* prm = nullptr;
        int index = 0;                    // item index / tab index
        bool latch = true;                // HwButton latching
        bool stepped = false;             // knob with discrete positions
        bool cell = false;                // item drawn as a bordered cell
        bool inverse = false;
        std::function<juce::String()> textFn;   // custom value text
        std::function<void()> onClick;    // extra action after the click
    };

    void timerCallback() override;
    void build();
    void addItem (const juce::String& id, int idx, const juce::String& text, float x, float y, float w, std::function<void()> extra = nullptr);
    void addItems (const juce::String& id, const juce::StringArray& labels, float x, float y, float gap, const std::vector<float>* widths = nullptr);
    void addField (const juce::String& id, const juce::String& label, float x, float y);
    void addStripe (const juce::String& id, float x, float y, float w, bool inverse = false);
    void addToggle (const juce::String& id, const juce::String& label, float x, float y, float w);
    void addKnob (const juce::String& id, const juce::String& label, const juce::String& lo, const juce::String& hi, float cx, float cy, float rad, bool stepped = false);
    void addArrows (const juce::String& id, float xl, float xr, float y);
    void snapSpeed();
    void stepSpeed (int dir);

    // painting
    void paintStatic (juce::Graphics&);
    void paintPlate (juce::Graphics&);
    void paintScreen (juce::Graphics&, float pixelScale);
    void paintPinkLettering (juce::Graphics&);
    void paintPinkHardware (juce::Graphics&);
    void layoutHardware();
    void engrave (juce::Graphics&, const juce::String&, float cx, float cy, float capH, float advance, juce::Colour);
    void paintHeader (juce::Graphics&);
    void paintPanelFrame (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
    void paintWidgets (juce::Graphics&);
    void paintScope (juce::Graphics&);
    void paintScopeOverlay (juce::Graphics&);   // BYPASS / RETRAIN tags over the CH1 views
    void paintModem (juce::Graphics&);
    void paintCodec (juce::Graphics&);
    void paintOutput (juce::Graphics&);
    void paintHardware (juce::Graphics&);
    void paintTooltip (juce::Graphics&);
    void paintTerrainPanel (juce::Graphics&);
    void touchOrder();
    void logLine (const juce::String&);
    void paintKnob (juce::Graphics&, const Widget&);
    void paintStripe (juce::Graphics&, const Widget&);
    void drawText (juce::Graphics&, const juce::String&, float x, float y, float h, juce::Colour, juce::Justification j = juce::Justification::centredLeft, float w = 200.0f, bool bold = false);
    juce::Font font (float h) const;
    juce::Font caseFont (float h) const;
    const Palette& pal() const;
    juce::Colour col (juce::uint32 c) const { return juce::Colour (c); }

    // value helpers
    float realOf (juce::RangedAudioParameter* p) const { return p->convertFrom0to1 (p->getValue()); }
    int indexOf (juce::RangedAudioParameter* p) const { return (int) std::lround (realOf (p)); }
    void setReal (juce::RangedAudioParameter* p, float real, bool gesture = true);
    void setNorm (juce::RangedAudioParameter* p, float norm);
    juce::RangedAudioParameter* P (const juce::String& id) const { return proc.apvts.getParameter (id); }
    Widget* hit (juce::Point<float> pt);

    NatcomProcessor& proc;
    std::vector<Widget> widgets;
    juce::Image bg;
    int bgSkin = -1;
    juce::Typeface::Ptr typeface, caseTypeface;   // screen text (VT323) / engravings on the case (Share Tech Mono)
    Widget* active = nullptr;
    juce::Point<float> dragStart; float dragStartNorm = 0.0f;
    int scopeMode = 2;   // TERRAIN is the default view
    uint32_t lastProcTick = 0; int idleFrames = 0;   // idleFrames: UI frames since the audio last ran
    juce::String hoverText;
    // terminal / status
    std::vector<juce::String> term;
    int lastState = -1, lastEngine = -1, lastSpeed = -1; int termTyping = 0; juce::String pendingLine;
    float inShown = -90, outShown = -90;
    std::vector<std::array<float, 48>> terrain; std::vector<uint32_t> terrainId; uint32_t terrainSerial = 0; float terrainTopDb = -30.0f;
    std::array<float, 48> spectrumNow {};
    int lastWaveW = 0, frame = 0, crtFrames = 0;
    // snapshot of WAVE / SEGMENTS taken when BYPASS goes in: the views hold still while bypassed
    bool frozenViews = false; std::array<float, natcom::Telemetry::kWave> fWave {}; std::array<uint8_t, natcom::Telemetry::kSeg> fSeg {}, fSegLvl {}; int fWaveW = 0, fSegW = 0;   // crtFrames: CRT wave sweeping CH1 at the start of a retrain
    const Widget* hoverW = nullptr; juce::Point<float> hoverPos; int hoverFrames = 0;
    bool lastBypass = false, lastHold = false, lastDrop = false; juce::String lastCodecLine, pendingAfter;
    std::vector<float> hSnr, hBer, hLoss;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NatcomContent)
};

//==============================================================================
class NatcomEditor : public juce::AudioProcessorEditor
{
public:
    explicit NatcomEditor (NatcomProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
private:
    NatcomProcessor& proc;
    NatcomContent content;
    juce::ComponentBoundsConstrainer constrainer;
    void applyScale (float s);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NatcomEditor)
};
