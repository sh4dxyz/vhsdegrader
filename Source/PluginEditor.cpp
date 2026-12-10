#include "PluginEditor.h"
#include "BinaryData.h"
#include "Tooltips.h"

using namespace juce;

//==============================================================================
static const Palette kPalettes[] = {
    //  name           screen      panel       line        text        dim         accent      accent2     warn
    { "VAPOR GRID", 0xff08040fu, 0xff0e0818u, 0xff6a4a8fu, 0xfff4e9ffu, 0xff9a82b8u, 0xffff63d4u, 0xff8c7bffu, 0xffffb347u },
    { "SUNSET FAX", 0xff0d0605u, 0xff140a08u, 0xff7a4a35u, 0xfffff0e4u, 0xffb08a78u, 0xffffa24au, 0xffff5f8du, 0xff7df2ffu },
    { "ANSI BBS",   0xff05050cu, 0xff0a0a14u, 0xff55557au, 0xfff2f2ffu, 0xff8a8ab4u, 0xffff55ffu, 0xff55ffffu, 0xffffff55u },
    { "ICE LINE",   0xff04080cu, 0xff08111au, 0xff3f6580u, 0xffeaf6ffu, 0xff86a6bcu, 0xff7fd1ffu, 0xffc9a0ffu, 0xffffb86cu },
};
static constexpr int kNumPalettes = (int) (sizeof (kPalettes) / sizeof (Palette));

const Palette& NatcomContent::pal() const { return kPalettes[jlimit (0, kNumPalettes - 1, proc.paletteIndex.load())]; }

Font NatcomContent::font (float h) const
{
    Font f (FontOptions (typeface).withHeight (h));
    return f.withExtraKerningFactor (0.04f);
}

void NatcomContent::drawText (Graphics& g, const String& t, float x, float y, float h, Colour c, Justification j, float w, bool bold)
{
    g.setColour (c);
    g.setFont (font (h));
    Rectangle<float> r (x, y - h * 0.8f, w, h * 1.6f);
    if (j.testFlags (Justification::right)) r = Rectangle<float> (x - w, y - h * 0.8f, w, h * 1.6f);
    else if (j.testFlags (Justification::horizontallyCentred)) r = Rectangle<float> (x - w * 0.5f, y - h * 0.8f, w, h * 1.6f);
    g.drawText (t, r, j, false);
    if (bold) g.drawText (t, r.translated (0.4f, 0.0f), j, false);
}

//==============================================================================
NatcomContent::NatcomContent (NatcomProcessor& p) : proc (p)
{
    typeface = Typeface::createSystemTypefaceFor (BinaryData::ShareTechMonoRegular_ttf, BinaryData::ShareTechMonoRegular_ttfSize);
    setSize (W, H);
    setOpaque (true);
    term = { "NATCOM DATA DEGRADER", "ATZ", "OK" };
    build();
    startTimerHz (30);
}

NatcomContent::~NatcomContent() { stopTimer(); }

//==============================================================================
void NatcomContent::setReal (RangedAudioParameter* p, float real, bool gesture)
{
    if (gesture) p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (real));
    if (gesture) p->endChangeGesture();
}
void NatcomContent::setNorm (RangedAudioParameter* p, float norm) { p->setValueNotifyingHost (jlimit (0.0f, 1.0f, norm)); }

void NatcomContent::addItem (const String& id, int idx, const String& text, float x, float y, float w, std::function<void()> extra)
{
    Widget wd; wd.kind = Kind::Item; wd.prm = P (id); wd.index = idx; wd.label = text; wd.r = { x, y - 8.0f, w, 16.0f }; wd.onClick = std::move (extra);
    widgets.push_back (std::move (wd));
}

void NatcomContent::addItems (const String& id, const StringArray& labels, float x, float y, float gap, const std::vector<float>* widths)
{
    const float cw = font (11.0f).getStringWidthFloat ("M");
    for (int i = 0; i < labels.size(); ++i)
    {
        const float w = widths ? (*widths)[(size_t) i] : cw * (float) labels[i].length() + 6.0f;
        addItem (id, i, labels[i], x, y, w);
        x += w + gap;
    }
}

void NatcomContent::addField (const String& id, const String& label, float x, float y)
{
    Widget wd; wd.kind = Kind::Field; wd.prm = P (id); wd.label = label; wd.r = { x, y, 78.0f, 38.0f }; widgets.push_back (std::move (wd));
}

void NatcomContent::addStripe (const String& id, float x, float y, float w, bool inverse)
{
    Widget wd; wd.kind = Kind::Stripe; wd.prm = P (id); wd.r = { x, y - 8.0f, w, 16.0f }; wd.track = { x, y - 4.0f, w, 8.0f }; wd.inverse = inverse; widgets.push_back (std::move (wd));
}

void NatcomContent::addToggle (const String& id, const String& label, float x, float y, float w)
{
    Widget wd; wd.kind = Kind::Toggle; wd.prm = P (id); wd.label = label; wd.r = { x, y - 8.0f, w, 16.0f }; widgets.push_back (std::move (wd));
}

void NatcomContent::addKnob (const String& id, const String& label, const String& lo, const String& hi, float cx, float cy, float rad, bool stepped)
{
    Widget wd; wd.kind = Kind::Knob; wd.prm = P (id); wd.label = label; wd.minLabel = lo; wd.maxLabel = hi; wd.stepped = stepped;
    wd.r = { cx - rad - 6.0f, cy - rad - 6.0f, (rad + 6.0f) * 2.0f, (rad + 6.0f) * 2.0f }; wd.track = { cx, cy, rad, 0.0f }; widgets.push_back (std::move (wd));
}

void NatcomContent::addArrows (const String& id, float xl, float xr, float y)
{
    Widget l; l.kind = Kind::ArrowL; l.prm = P (id); l.r = { xl - 6.0f, y - 8.0f, 14.0f, 16.0f };
    Widget r = l; r.kind = Kind::ArrowR; r.r = { xr - 6.0f, y - 8.0f, 14.0f, 16.0f };
    widgets.push_back (l); widgets.push_back (r);
}

void NatcomContent::build()
{
    widgets.clear();
    // ---- program / palette bar
    { Widget w; w.kind = Kind::Name; w.label = "program"; w.r = { 150, 70, 430, 22 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::ArrowL; w.label = "prog"; w.r = { 108, 70, 22, 22 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::ArrowR; w.label = "prog"; w.r = { 590, 70, 22, 22 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::ArrowL; w.label = "pal"; w.r = { 688, 70, 22, 22 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::ArrowR; w.label = "pal"; w.r = { 838, 70, 22, 22 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::Gear; w.r = { 912, 68, 34, 24 }; widgets.push_back (w); }

    // ---- 01 SOURCE
    addItems (ids::source, choices::source, 62.0f, 124.0f, 7.0f);
    addStripe (ids::lowkeep, 112, 144, 56); addStripe (ids::punch, 272, 144, 58);
    {
        const char* labs[] = { "FULL", "HIGHS", "MIDS", "LOWS" }; float x = 98;
        for (int i = 0; i < 4; ++i)
        {
            const float w = (float) String (labs[i]).length() * 6.4f + 7.0f;
            addItem (ids::band, i, labs[i], x, 162.0f, w, [this, i]
            {
                static const float lo[] = { 20, 3000, 300, 20 }, hi[] = { 20000, 20000, 3000, 300 };
                setReal (P (ids::lohz), lo[i], true); setReal (P (ids::hihz), jmax (2000.0f, hi[i]), true);
            });
            x += w + 4.0f;
        }
    }
    {
        Widget a; a.kind = Kind::Field; a.prm = P (ids::lohz); a.r = { 268, 154, 44, 16 }; a.label = "LO";
        a.textFn = [this] { const float v = realOf (P (ids::lohz)); return String (v >= 1000.0f ? String (v / 1000.0f, 1) + "K" : String (roundToInt (v))); };
        widgets.push_back (a);
        Widget b = a; b.prm = P (ids::hihz); b.r = { 344, 154, 42, 16 }; b.label = "HI";
        b.textFn = [this] { const float v = realOf (P (ids::hihz)); return String (v >= 1000.0f ? String (roundToInt (v / 1000.0f)) + "K" : String (roundToInt (v))); };
        widgets.push_back (b);
    }

    // ---- 02 TRANSMISSION
    {
        const StringArray lines { "BELL103", "V.22BIS", "V.32BIS", "V.34", "V.90", "FAX" };
        const StringArray media { "TAPE", "DISC", "STREAM", "CELL", "RADIO" };
        const StringArray base { "DIRECT", "QAM" };
        const float cw = 6.4f; float x = 108;
        for (int i = 0; i < lines.size(); ++i) { const float w = cw * (float) lines[i].length() + 6.0f; addItem (ids::engine, i, lines[i], x, 206, w, [this] { snapSpeed(); }); x += w + 5.0f; }
        x = 108;
        for (int i = 0; i < media.size(); ++i) { const float w = cw * (float) media[i].length() + 6.0f; addItem (ids::engine, 6 + i, media[i], x, 225, w, [this] { snapSpeed(); }); x += w + 5.0f; }
        x = 108;
        for (int i = 0; i < base.size(); ++i) { const float w = cw * (float) base[i].length() + 6.0f; addItem (ids::engine, 11 + i, base[i], x, 244, w, [this] { snapSpeed(); }); x += w + 5.0f; }
    }
    addArrows (ids::speed, 108, 214, 265);
    { Widget l; l.kind = Kind::ArrowL; l.label = "model"; l.r = { 286, 257, 14, 16 }; Widget r = l; r.kind = Kind::ArrowR; r.r = { 366, 257, 14, 16 }; widgets.push_back (l); widgets.push_back (r); }
    addToggle (ids::qamany, "QAM ON ANY ENGINE", 59, 286, 200);

    // ---- 03 MODEM
    { Widget w; w.kind = Kind::Push; w.prm = P (ids::retrain); w.label = "RETRAIN"; w.r = { 297, 322, 88, 20 }; widgets.push_back (w); }
    addToggle (ids::sync, "SYNC", 59, 478, 52);
    addArrows (ids::syncdiv, 119, 158, 478);
    addField (ids::chance, "", 0, 0); widgets.back().kind = Kind::Field; widgets.back().label = "CHANCE"; widgets.back().r = { 214, 469, 50, 18 };
    addArrows (ids::action, 318, 376, 478);
    addToggle (ids::autoretrain, "AUTO RETRAIN", 59, 499, 130);
    addItem (ids::sound, 0, "AUTO", 306, 499, 34); addItem (ids::sound, 1, "OFF", 345, 499, 28);

    // ---- CH1 constellation tabs
    {
        const char* tabs[] = { "I/Q", "WAVE", "TERRAIN", "SEGMENTS" }; float x = 405;
        for (int i = 0; i < 4; ++i) { Widget w; w.kind = Kind::Tab; w.index = i; w.label = tabs[i]; const float ww = (float) String (tabs[i]).length() * 6.4f + 8.0f; w.r = { x, 117, ww, 16 }; widgets.push_back (w); x += ww + 4.0f; }
    }

    // ---- CODEC grid
    {
        const float x0 = 405.0f, cwid = 56.0f, y0 = 363.0f, rowH = 17.0f;
        for (int i = 0; i < 15; ++i)
        {
            Widget w; w.kind = Kind::Item; w.cell = true; w.prm = P (ids::codec); w.index = i; w.label = choices::codec[i];
            w.r = { x0 + (float) (i % 5) * cwid, y0 + (float) (i / 5) * rowH, cwid - 1.0f, rowH - 1.0f };
            widgets.push_back (w);
        }
        for (int i = 0; i < 4; ++i) { Widget w; w.kind = Kind::Item; w.prm = P (ids::adpcm); w.index = i; w.label = choices::adpcm[i]; w.r = { 464.0f + (float) i * 24.0f, 418, 20, 20 }; w.cell = true; widgets.push_back (w); }
        addToggle (ids::correction, "CORRECTION", 588, 428, 100);
        addStripe (ids::locut, 446, 452, 56); addStripe (ids::hicut, 578, 452, 56);
        { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::phone); w.label = "PHONE"; w.latch = true; w.r = { 634, 463, 52, 18 }; w.cell = true; widgets.push_back (w); }
        addItems (ids::corrupt, choices::corrupt, 464.0f, 498.0f, 3.0f);
    }

    // ---- LINE fields
    {
        const float cx[3] = { 705, 787, 870 }, ry[4] = { 124, 168, 213, 257 };
        const char* nm[4][3] = { { "HISS", "IMPULSE", "ECHO" }, { "ECHO CXL", "DRIFT HZ", "JITTER" }, { "CLOCK PPM", "LINE", "EQ ADAPT" }, { "MONITOR", "WEATHER", "WX SPEED" } };
        const String id[4][3] = { { ids::hiss, ids::impulse, ids::echo }, { ids::echocxl, ids::drift, ids::jitter }, { ids::clockppm, ids::line, ids::eqadapt }, { ids::monitor, ids::weather, ids::wxspeed } };
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 3; ++c) addField (id[r][c], nm[r][c], cx[c], ry[r]);
    }

    // ---- OUTPUT
    addStripe (ids::ingain, 772, 327, 112); addStripe (ids::outgain, 772, 345, 112);
    addItems (ids::conceal, choices::conceal, 768.0f, 413.0f, 4.0f);
    addStripe (ids::freeze, 760, 436, 124); addStripe (ids::dubs, 760, 456, 124); addStripe (ids::tone, 760, 476, 124); addStripe (ids::width, 760, 496, 124);

    // ---- hardware
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::bypass); w.label = "BYPASS"; w.r = { 16, 574, 50, 46 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::drop); w.label = "DROP"; w.latch = false; w.r = { 70, 574, 50, 46 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::hold); w.label = "HOLD\nLINE"; w.r = { 124, 574, 50, 46 }; widgets.push_back (w); }
    addKnob (ids::noise, "NOISE", "0", "100%", 228, 597, 22);
    addKnob (ids::biterr, "BIT ERR", "0", "100%", 312, 597, 22);
    addKnob (ids::snap, "SNAP", "0", "100%", 415, 597, 22);
    addKnob (ids::baud, "BAUD", "LO", "HI", 491, 597, 22);
    addKnob (ids::rotate, "ROTATE", "-", "+", 567, 597, 22);
    addKnob (ids::order, "ORDER", "", "", 644, 599, 16, true);
    { Widget w; w.kind = Kind::Fader; w.prm = P (ids::connection); w.r = { 706, 588, 150, 20 }; w.track = { 712, 597, 138, 0 }; widgets.push_back (w); }
    addKnob (ids::mix, "", "DRY", "WET", 932, 599, 26);
    { Widget w; w.kind = Kind::Toggle; w.prm = P (ids::qamany); w.label = ""; w.r = { 466, 543, 14, 14 }; w.index = 1; widgets.push_back (w); }
}

//==============================================================================
// Painting
void NatcomContent::paint (Graphics& g)
{
    if (bg.isNull() || bg.getWidth() != W * 2)
    {
        bg = Image (Image::ARGB, W * 2, H * 2, true);
        Graphics gi (bg);
        gi.addTransform (AffineTransform::scale (2.0f));
        paintStatic (gi);
    }
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (bg, getLocalBounds().toFloat());
    paintWidgets (g);
    paintScope (g);
    paintModem (g);
    paintCodec (g);
    paintOutput (g);
    paintHardware (g);
    paintTooltip (g);
}

void NatcomContent::paintChassis (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    // body plate (lavender / pearl)
    ColourGradient body (Colour (0xffd9d1e2), 0, 0, Colour (0xffb7adc4), 0, (float) H, false);
    body.addColour (0.35, Colour (0xffcfc6da)); body.addColour (0.82, Colour (0xffc3b9cf));
    g.setGradientFill (body); g.fillRoundedRectangle (b, 22.0f);
    // speckle / grain
    Random rnd (1337);
    for (int i = 0; i < 5200; ++i)
    {
        const float x = rnd.nextFloat() * W, y = rnd.nextFloat() * H;
        g.setColour ((rnd.nextBool() ? Colours::white : Colour (0xff5d5070)).withAlpha (0.05f + 0.07f * rnd.nextFloat()));
        g.fillRect (x, y, 1.0f, 1.0f);
    }
    // top bevel & outline
    g.setColour (Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (b.reduced (1.5f), 21.0f, 1.6f);
    g.setColour (Colour (0xff6c6180).withAlpha (0.65f)); g.drawRoundedRectangle (b.reduced (0.5f), 22.0f, 1.0f);
    // side vents
    for (int i = 0; i < 9; ++i)
    {
        g.setColour (Colour (0xff7d7290).withAlpha (0.55f)); g.fillRoundedRectangle (2.0f, 262.0f + (float) i * 6.0f, 20.0f, 2.2f, 1.0f); g.fillRoundedRectangle ((float) W - 22.0f, 262.0f + (float) i * 6.0f, 20.0f, 2.2f, 1.0f);
    }
    // lower control plate seam
    g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine (6.0f, 530.0f, (float) W - 6.0f, 530.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.45f)); g.drawLine (6.0f, 531.5f, (float) W - 6.0f, 531.5f, 1.0f);
    // screws
    for (auto p : { Point<float> (16, 16), Point<float> (W - 16.0f, 16), Point<float> (16, H - 16.0f), Point<float> (W - 16.0f, H - 16.0f) })
    {
        g.setColour (Colour (0xff867a99)); g.fillEllipse (p.x - 4.5f, p.y - 4.5f, 9, 9);
        g.setColour (Colour (0xffe9e3f0)); g.drawEllipse (p.x - 4.5f, p.y - 4.5f, 9, 9, 0.8f);
        g.setColour (Colour (0xff5c5170)); g.drawLine (p.x - 3, p.y - 1, p.x + 3, p.y + 1, 1.0f);
    }
}

void NatcomContent::paintHeader (Graphics& g)
{
    const auto& P = pal();
    // logo bars
    for (int i = 0; i < 6; ++i) { g.setColour (Colour (0xff2c2438)); g.fillRoundedRectangle (44.0f + (float) i * 10.5f, 16.0f, 5.5f, 27.0f, 1.5f); }
    // wordmark
    g.setColour (Colour (0xff2c2438));
    g.setFont (font (30.0f).withExtraKerningFactor (0.12f));
    g.drawText ("NATCOM", Rectangle<float> (116, 12, 150, 34), Justification::centredLeft, false);
    g.setColour (Colour (0xff2c2438).withAlpha (0.35f)); g.drawText ("NATCOM", Rectangle<float> (116.7f, 12.0f, 150, 34), Justification::centredLeft, false);
    g.setColour (Colour (0xff6c6180)); g.drawLine (257.0f, 16.0f, 257.0f, 42.0f, 1.0f);
    drawText (g, "DATA DEGRADER", 266, 22, 10.5f, Colour (0xff3b3249));
    drawText (g, "CORRUPTION PROCESSOR", 266, 35, 10.5f, Colour (0xff3b3249));
    drawText (g, "MODEM", 698, 27, 11.0f, Colour (0xff3b3249));
    (void) P;
}

void NatcomContent::paintPanelFrame (Graphics& g, Rectangle<float> r, const String& title)
{
    const auto& P = pal();
    g.setColour (col (P.panel)); g.fillRect (r);
    g.setColour (col (P.line));
    g.drawRect (r.reduced (0.5f), 1.0f);
    g.drawRect (r.reduced (3.5f), 0.6f);
    if (title.isNotEmpty())
    {
        const float tw = font (12.0f).getStringWidthFloat (title) + 14.0f;
        g.setColour (col (P.panel)); g.fillRect (r.getX () + 10.0f, r.getY () - 1.0f, tw, 9.0f);
        drawText (g, title, r.getX () + 17.0f, r.getY () + 3.5f, 12.0f, col (P.text));
    }
}

void NatcomContent::paintStatic (Graphics& g)
{
    const auto& P = pal();
    paintChassis (g);
    paintHeader (g);
    // screen bezel
    g.setColour (Colour (0xff2a2236)); g.fillRoundedRectangle (30, 52, 940, 477, 14);
    g.setColour (Colour (0xff12091d)); g.fillRoundedRectangle (34, 56, 932, 469, 11);
    g.setColour (col (P.screen)); g.fillRoundedRectangle (44, 66, 912, 455, 5);
    g.setColour (Colour (0xff7d7290).withAlpha (0.8f)); g.drawRoundedRectangle (30, 52, 940, 477, 14, 1.0f);
    // program bar rule
    g.setColour (col (P.line)); g.drawLine (48.0f, 96.0f, 952.0f, 96.0f, 1.0f); g.drawLine (48.0f, 99.0f, 952.0f, 99.0f, 0.6f);
    // panels
    paintPanelFrame (g, { 53, 103, 337, 72 }, "01 SOURCE");
    paintPanelFrame (g, { 53, 184, 337, 113 }, "02 TRANSMISSION");
    paintPanelFrame (g, { 53, 306, 337, 204 }, "03 MODEM");
    paintPanelFrame (g, { 400, 103, 290, 237 }, "CH1 CONSTELLATION");
    paintPanelFrame (g, { 400, 350, 290, 160 }, "CODEC");
    paintPanelFrame (g, { 700, 103, 248, 194 }, "04 LINE");
    paintPanelFrame (g, { 700, 306, 248, 204 }, "05 OUTPUT");
    // static labels
    const auto dim = col (P.dim);
    drawText (g, "PROGRAM", 52, 81, 11.0f, dim); drawText (g, "PALETTE", 622, 81, 11.0f, dim);
    drawText (g, "LOW KEEP", 60, 144, 10.5f, dim); drawText (g, "PUNCH", 229, 144, 10.5f, dim); drawText (g, "BAND", 60, 162, 10.5f, dim);
    drawText (g, "LO", 252, 162, 10.5f, dim); drawText (g, "HI", 328, 162, 10.5f, dim);
    drawText (g, "LINES", 60, 206, 10.5f, dim); drawText (g, "MEDIA", 60, 225, 10.5f, dim); drawText (g, "BASE", 60, 244, 10.5f, dim); drawText (g, "SPEED", 60, 265, 10.5f, dim);
    drawText (g, "MODEL", 238, 265, 10.5f, dim);
    drawText (g, "CHANCE", 172, 478, 10.5f, dim); drawText (g, "ACTION", 270, 478, 10.5f, dim); drawText (g, "SOUND", 268, 499, 10.5f, dim);
    drawText (g, "ADPCM", 406, 428, 10.5f, dim); drawText (g, "LO CUT", 406, 452, 10.5f, dim); drawText (g, "HI CUT", 538, 452, 10.5f, dim); drawText (g, "CORRUPT", 406, 498, 10.5f, dim);
    drawText (g, "IN GAIN", 706, 327, 10.5f, dim); drawText (g, "OUT GAIN", 706, 345, 10.5f, dim); drawText (g, "CONCEAL", 706, 413, 10.5f, dim);
    drawText (g, "FREEZE", 706, 436, 10.5f, dim); drawText (g, "DUBS", 706, 456, 10.5f, dim); drawText (g, "TONE", 706, 476, 10.5f, dim); drawText (g, "WIDTH", 706, 496, 10.5f, dim);
    // ---- hardware engravings
    const auto ink = Colour (0xff3b3249);
    auto rule = [&] (float cx, float y, float halfW, const String& t)
    {
        const float tw = font (11.0f).getStringWidthFloat (t) * 0.5f + 6.0f;
        g.setColour (Colour (0xff6c6180).withAlpha (0.7f));
        g.drawLine (cx - halfW, y, cx - tw, y, 0.8f); g.drawLine (cx + tw, y, cx + halfW, y, 0.8f);
        drawText (g, t, cx, y, 11.0f, ink, Justification::centred, 140.0f);
    };
    rule (95, 550, 82, "LINE CONTROL"); rule (270, 550, 82, "DEGRADATION"); rule (528, 550, 112, "CONSTELLATION"); rule (780, 550, 80, "CONNECTION"); rule (932, 550, 42, "MIX");
    // connection scale labels
    drawText (g, "LOST", 708, 628, 11.0f, ink); drawText (g, "CLEAN", 858, 628, 11.0f, ink, Justification::centredRight, 60.0f);
    for (int x : { 365, 450 }) { g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine ((float) x, 545.0f, (float) x, 636.0f, 0.8f); }
    for (int x : { 190, 678 }) { g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine ((float) x, 545.0f, (float) x, 636.0f, 0.8f); }
    for (int x : { 872 }) { g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine ((float) x, 545.0f, (float) x, 636.0f, 0.8f); }
}

void NatcomContent::paintStripe (Graphics& g, const Widget& w)
{
    const auto& P = pal();
    const float v = w.prm->getValue();
    const int dots = (int) (w.track.getWidth() / 2.6f);
    for (int i = 0; i < dots; ++i)
    {
        const float f = (float) i / (float) (dots - 1);
        const bool lit = w.inverse ? f >= v : f <= v;
        g.setColour (lit ? col (P.accent).withAlpha (0.75f) : col (P.line).withAlpha (0.55f));
        g.fillRect (w.track.getX () + (float) i * 2.6f, w.track.getY () + 1.0f, 1.3f, w.track.getHeight () - 2.0f);
    }
    const bool bipolar = w.prm->paramID == ids::tone || w.prm->paramID == ids::drift;
    if (bipolar) { g.setColour (col (P.dim)); g.drawLine (w.track.getCentreX (), w.track.getY () - 1.0f, w.track.getCentreX (), w.track.getBottom () + 1.0f, 1.0f); }
    g.setColour (col (P.text)); g.fillRect (w.track.getX () + v * (w.track.getWidth () - 2.0f), w.track.getY () - 2.0f, 2.0f, w.track.getHeight () + 4.0f);
}

static int indexOf2 (NatcomProcessor& proc, const String& id) { auto* p = proc.apvts.getParameter (id); return p ? (int) std::lround (p->convertFrom0to1 (p->getValue())) : 0; }

static String stripeText (NatcomProcessor& proc, const String& id, float real)
{
    if (id == ids::lowkeep) return real >= 1.0f ? String (roundToInt (real)) : (natcom::sourceKeepHz (indexOf2 (proc, ids::source)) > 0.0f ? String ("AUTO") : String ("OFF"));
    if (id == ids::locut)   return real <= 21.0f ? "OFF" : String (roundToInt (real));
    if (id == ids::hicut)   return real >= 19900.0f ? "OFF" : (real >= 1000.0f ? String (real / 1000.0f, 1) + "K" : String (roundToInt (real)));
    if (id == ids::dubs)    return "X" + String (roundToInt (real));
    if (id == ids::tone)    return std::abs (real) < 0.03f ? String ("FLAT") : String (real > 0 ? "+" : "") + String (real * 6.0f, 1);
    if (id == ids::punch)   return real > 0.005f ? String (roundToInt (real * 100.0f)) + "%" : (natcom::sourcePunch (indexOf2 (proc, ids::source)) > 0.0f ? String ("AUTO") : String ("0%"));
    if (id == ids::freeze)  return String (roundToInt (real * 100.0f)) + "%";
    if (id == ids::width)   return String (roundToInt (real * 100.0f)) + "%";
    if (auto* p = proc.apvts.getParameter (id)) return p->getText (p->convertTo0to1 (real), 0);
    return {};
}

void NatcomContent::paintWidgets (Graphics& g)
{
    const auto& pl = pal();
    const Colour text = col (pl.text), dim = col (pl.dim), accent = col (pl.accent), panel = col (pl.panel), screen = col (pl.screen), line = col (pl.line);
    const int engine = indexOf (P (ids::engine));

    // program / palette bar
    drawText (g, proc.getProgramName (proc.getCurrentProgram()), 366, 81, 17.0f, text, Justification::centred, 420.0f);
    drawText (g, pl.name, 768, 81, 17.0f, text, Justification::centred, 150.0f);
    // gear icon
    {
        const auto r = Rectangle<float> (912, 68, 34, 24);
        g.setColour (line); g.drawRect (r, 1.0f);
        const auto c = r.getCentre();
        g.setColour (text);
        for (int i = 0; i < 8; ++i) { const float a = (float) i * MathConstants<float>::pi / 4.0f; g.drawLine (c.x + std::cos (a) * 5.0f, c.y + std::sin (a) * 5.0f, c.x + std::cos (a) * 8.5f, c.y + std::sin (a) * 8.5f, 2.2f); }
        g.drawEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f, 1.6f);
    }

    for (const auto& w : widgets)
    {
        switch (w.kind)
        {
            case Kind::Item:
            {
                const bool sel = indexOf (w.prm) == w.index;
                if (w.cell)
                {
                    g.setColour (sel ? accent : panel); g.fillRect (w.r);
                    g.setColour (sel ? accent : line); g.drawRect (w.r, 1.0f);
                    drawText (g, w.label, w.r.getCentreX(), w.r.getCentreY(), 10.0f, sel ? screen : text, Justification::centred, w.r.getWidth() + 4.0f);
                }
                else
                {
                    if (sel) { g.setColour (text); g.fillRect (w.r); }
                    // engine items for modem engines get a thin marker so the family stays readable
                    drawText (g, w.label, w.r.getCentreX(), w.r.getCentreY(), 11.0f, sel ? screen : (w.prm->paramID == ids::engine || w.prm->paramID == ids::source || w.prm->paramID == ids::band ? text.withAlpha (0.78f) : text), Justification::centred, w.r.getWidth() + 6.0f);
                }
                break;
            }
            case Kind::Field:
            {
                const bool isFreq = w.textFn != nullptr;
                const String t = isFreq ? w.textFn() : w.prm->getCurrentValueAsText();
                if (isFreq)
                {
                    drawText (g, "[", w.r.getX(), w.r.getCentreY(), 11.0f, dim);
                    drawText (g, t, w.r.getCentreX(), w.r.getCentreY(), 11.0f, accent.brighter (0.2f), Justification::centred, w.r.getWidth());
                    drawText (g, "]", w.r.getRight() - 6.0f, w.r.getCentreY(), 11.0f, dim);
                }
                else if (w.label == "CHANCE")
                {
                    drawText (g, "[", w.r.getX(), w.r.getCentreY(), 11.0f, dim);
                    drawText (g, t, w.r.getCentreX(), w.r.getCentreY(), 11.0f, text, Justification::centred, w.r.getWidth());
                    drawText (g, "]", w.r.getRight() - 6.0f, w.r.getCentreY(), 11.0f, dim);
                }
                else
                {
                    drawText (g, w.label, w.r.getX(), w.r.getY(), 11.0f, dim);
                    const float vy = w.r.getY() + 18.0f;
                    drawText (g, "[", w.r.getX(), vy, 17.0f, accent.withAlpha (0.9f));
                    drawText (g, t, w.r.getX() + 33.0f, vy, 17.0f, text, Justification::centred, 60.0f);
                    drawText (g, "]", w.r.getX() + 64.0f, vy, 17.0f, accent.withAlpha (0.9f));
                    // mini value bar
                    const float v = w.prm->getValue(); const int dots = 17;
                    for (int i = 0; i < dots; ++i)
                    {
                        const bool lit = (float) i / (float) (dots - 1) <= v;
                        g.setColour (lit ? accent.withAlpha (0.85f) : line.withAlpha (0.55f));
                        g.fillRect (w.r.getX() + 5.0f + (float) i * 3.3f, vy + 11.0f, 1.6f, 2.0f);
                    }
                }
                break;
            }
            case Kind::Stripe:
            {
                paintStripe (g, w);
                const String t = stripeText (proc, w.prm->paramID, realOf (w.prm));
                const float vdx = (w.prm->paramID == ids::locut || w.prm->paramID == ids::hicut) ? 24.0f : 52.0f;
                drawText (g, t, w.r.getRight() + vdx, w.r.getCentreY(), 11.0f, (t == "OFF" || t == "FLAT") ? dim : (t == "AUTO" ? accent : text), Justification::centredRight, 56.0f);
                break;
            }
            case Kind::Toggle:
            {
                const bool on = w.prm->getValue() > 0.5f;
                if (w.index == 1)   // constellation LED switch
                {
                    g.setColour (on ? col (pl.accent2) : Colour (0xff4a4058)); g.fillRoundedRectangle (w.r, 2.0f);
                    g.setColour (Colour (0xff2c2438)); g.drawRoundedRectangle (w.r, 2.0f, 1.2f);
                    if (on) { g.setColour (col (pl.accent2).withAlpha (0.35f)); g.fillRoundedRectangle (w.r.expanded (3.0f), 4.0f); }
                    break;
                }
                drawText (g, on ? "[X]" : "[ ]", w.r.getX(), w.r.getCentreY(), 11.0f, accent);
                drawText (g, w.label, w.r.getX() + 25.0f, w.r.getCentreY(), 11.0f, text, Justification::centredLeft, w.r.getWidth());
                break;
            }
            case Kind::Push:
            {
                const bool down = w.prm->getValue() > 0.5f;
                g.setColour (down ? accent : screen); g.fillRect (w.r);
                g.setColour (accent); g.drawRect (w.r, 1.2f);
                g.setColour (down ? screen : accent);
                Path tri; tri.addTriangle (w.r.getX() + 8, w.r.getCentreY() - 4.5f, w.r.getX() + 8, w.r.getCentreY() + 4.5f, w.r.getX() + 15, w.r.getCentreY());
                g.fillPath (tri);
                drawText (g, w.label, w.r.getX() + 52.0f, w.r.getCentreY(), 12.0f, down ? screen : text, Justification::centred, 70.0f);
                break;
            }
            case Kind::ArrowL: case Kind::ArrowR:
            {
                const bool left = w.kind == Kind::ArrowL;
                g.setColour (w.label == "pal" || w.label == "prog" ? accent : accent);
                Path t; const auto c = w.r.getCentre(); const float s = 5.0f;
                if (left) t.addTriangle (c.x + s, c.y - s, c.x + s, c.y + s, c.x - s, c.y); else t.addTriangle (c.x - s, c.y - s, c.x - s, c.y + s, c.x + s, c.y);
                g.fillPath (t);
                break;
            }
            case Kind::Tab:
            {
                const bool sel = scopeMode == w.index;
                if (sel) { g.setColour (accent); g.fillRect (w.r); }
                drawText (g, w.label, w.r.getCentreX(), w.r.getCentreY(), 11.0f, sel ? screen : dim, Justification::centred, w.r.getWidth() + 6.0f);
                break;
            }
            default: break;
        }
    }

    // transmission texts
    {
        const int si = indexOf (P (ids::speed));
        drawText (g, choices::speed[si], 154.0f, 265, 19.0f, text, Justification::centred, 70.0f);
        drawText (g, "BPS", 184.0f, 268, 11.0f, dim);
        g.setColour (text.withAlpha (0.6f)); g.drawLine (126.0f, 277.0f, 182.0f, 277.0f, 1.0f);
        const auto models = choices::modelsFor (engine);
        const int mi = jlimit (0, jmax (0, models.size() - 1), indexOf (P (ids::model)));
        drawText (g, models.isEmpty() ? String ("--") : models[mi], 333.0f, 265, 11.0f, models.isEmpty() ? dim : text, Justification::centred, 90.0f);
    }
    {   // sync division / action readouts
        drawText (g, choices::syncdiv[indexOf (P (ids::syncdiv))], 136.0f, 478, 11.0f, text, Justification::centred, 36.0f);
        drawText (g, choices::action[indexOf (P (ids::action))], 347.0f, 478, 11.0f, accent, Justification::centred, 66.0f);
    }
    // ADPCM label status (dim when codec isn't G.726)
    // knob-less value readout while dragging
    if (hoverText.isNotEmpty()) drawText (g, hoverText, 500.0f, 541.0f, 11.0f, col (pl.warn), Justification::centred, 400.0f);
}

//==============================================================================
void NatcomContent::paintScope (Graphics& g)
{
    const auto& pl = pal();
    const Colour text = col (pl.text), dim = col (pl.dim), accent = col (pl.accent), line = col (pl.line), screen = col (pl.screen), a2 = col (pl.accent2);
    const auto& tele = proc.engine.tele;
    {   // panel title follows the tab
        static const char* titles[4] = { "CH1 CONSTELLATION", "CH1 WAVE", "CH1 TERRAIN", "CH1 SEGMENTS" };
        g.setColour (col (pl.panel)); g.fillRect (410.0f, 102.0f, 200.0f, 9.0f);
        drawText (g, titles[jlimit (0, 3, scopeMode)], 417.0f, 106.5f, 12.0f, text);
    }
    if (scopeMode == 2) { paintTerrainPanel (g); return; }
    const Rectangle<float> box (407, 140, 160, 176);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillRect (box);
    g.setColour (line); g.drawRect (box, 1.0f);
    const auto c = box.getCentre(); const float rad = 74.0f;
    const int engine = tele.engineShown.load(), orderIdx = tele.modOrder.load();

    if (scopeMode == 0)
    {
        // Smith-style grid
        g.saveState(); Path clip; clip.addEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2); g.reduceClipRegion (clip);
        g.setColour (line.withAlpha (0.75f));
        for (float rr : { 0.2f, 0.5f, 1.0f, 2.0f, 5.0f }) { const float cr = 1.0f / (1.0f + rr); g.drawEllipse (c.x + rad * rr * cr - rad * cr, c.y - rad * cr, rad * cr * 2.0f, rad * cr * 2.0f, 0.7f); }
        for (float xx : { 0.2f, 0.5f, 1.0f, 2.0f, 5.0f }) for (int sgn = -1; sgn <= 1; sgn += 2)
        { const float cr = 1.0f / xx; g.drawEllipse (c.x + rad - rad * cr, c.y + (float) sgn * rad * cr - rad * cr, rad * cr * 2, rad * cr * 2, 0.7f); }
        g.restoreState();
        g.setColour (line); g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.0f);
        g.setColour (dim.withAlpha (0.8f)); g.drawLine (c.x - rad - 4, c.y, c.x + rad + 4, c.y, 0.8f); g.drawLine (c.x, c.y - rad - 4, c.x, c.y + rad + 4, 0.8f);
        for (int i = -7; i <= 7; ++i) { const float t = (float) i * rad / 7.0f; g.drawLine (c.x + t, c.y - 2, c.x + t, c.y + 2, 0.7f); g.drawLine (c.x - 2, c.y + t, c.x + 2, c.y + t, 0.7f); }
        // ideal lattice of the selected constellation (faint)
        {
            g.setColour (dim.withAlpha (0.35f));
            if (orderIdx == 1) { for (int k = 0; k < 8; ++k) { const float a = (float) k * 0.785398f; g.fillEllipse (c.x + std::cos (a) * rad * 0.7f - 1.0f, c.y - std::sin (a) * rad * 0.7f - 1.0f, 2.0f, 2.0f); } }
            else
            {
                const int L = natcom::orderLevels (orderIdx);
                for (int a = 0; a < L; ++a) for (int b = 0; b < L; ++b)
                {
                    if (L == 6 && (a == 0 || a == 5) && (b == 0 || b == 5)) continue;
                    const float u = (float) a * 2.0f / (float) (L - 1) - 1.0f, v = (float) b * 2.0f / (float) (L - 1) - 1.0f;
                    g.fillEllipse (c.x + u * rad * 0.78f - 1.0f, c.y - v * rad * 0.78f - 1.0f, 2.0f, 2.0f);
                }
            }
        }
        // constellation points
        const int w = tele.constW.load();
        const int n = natcom::Telemetry::kConst;
        for (int k = 0; k < n; ++k)
        {
            const int idx = (w - 1 - k + n * 2) % n;
            const float a = 0.95f * (1.0f - (float) k / (float) n);
            const float px = c.x + tele.constI[idx] * rad * 0.78f, py = c.y - tele.constQ[idx] * rad * 0.78f;
            g.setColour ((k < 24 ? accent.brighter (0.3f) : accent).withAlpha (a * a + 0.04f));
            g.fillEllipse (px - 1.5f, py - 1.5f, 3.0f, 3.0f);
        }
        g.setColour (text); Path tri; tri.addTriangle (c.x + 15, c.y - 79, c.x + 23, c.y - 79, c.x + 19, c.y - 73); g.fillPath (tri);
        drawText (g, "1", c.x + 26, c.y - 77, 9.0f, text);
    }
    else if (scopeMode == 1)
    {
        g.setColour (line.withAlpha (0.6f)); g.drawLine (box.getX(), c.y, box.getRight(), c.y, 0.7f);
        Path p; const int n = natcom::Telemetry::kWave; const int w = tele.waveW.load();
        for (int i = 0; i < 160; ++i)
        {
            const int idx = (w - 1 - (159 - i) * 4 + n * 4) % n;
            const float y = c.y - jlimit (-1.0f, 1.0f, tele.wave[idx] * 2.2f) * 80.0f;
            if (i == 0) p.startNewSubPath (box.getX() + (float) i, y); else p.lineTo (box.getX() + (float) i, y);
        }
        g.setColour (accent); g.strokePath (p, PathStrokeType (1.3f));
    }
    else if (scopeMode == 2)
    {
        const int rows = (int) terrain.size();
        for (int r = 0; r < rows; ++r)
        {
            const auto& row = terrain[(size_t) r];
            Path p; const float y0 = box.getBottom() - 14.0f - (float) (rows - 1 - r) * 3.0f; const float inset = (float) (rows - 1 - r) * 0.5f;
            for (int b = 0; b < 48; ++b)
            {
                const float x = box.getX() + 6.0f + inset + (float) b * ((box.getWidth() - 12.0f - inset * 2.0f) / 47.0f);
                const float y = y0 - row[(size_t) b] * 46.0f;
                if (b == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (Colour (pl.screen).withAlpha (0.9f)); Path fill (p); fill.lineTo (box.getRight() - 6.0f - inset, y0 + 3.0f); fill.lineTo (box.getX() + 6.0f + inset, y0 + 3.0f); fill.closeSubPath(); g.fillPath (fill);
            g.setColour ((r == rows - 1 ? accent : a2).withAlpha (0.25f + 0.75f * (float) r / (float) jmax (1, rows))); g.strokePath (p, PathStrokeType (1.0f));
        }
    }
    else
    {
        const int n = natcom::Telemetry::kSeg; const int w = tele.segW.load();
        for (int i = 0; i < n; ++i)
        {
            const int idx = (w + i) % n; const int s = tele.seg[idx];
            const int row = i / 16, colIdx = i % 16;
            const Rectangle<float> r (box.getX() + 6.0f + (float) colIdx * 9.4f, box.getY() + 10.0f + (float) row * 26.0f, 8.0f, 22.0f);
            g.setColour (s == 0 ? accent.withAlpha (0.8f) : (s == 1 ? col (pl.warn) : Colour (0xffe0364d))); g.fillRect (r);
        }
        drawText (g, "OK", box.getX() + 8, box.getBottom() - 10, 9.0f, accent); drawText (g, "ERR", box.getX() + 36, box.getBottom() - 10, 9.0f, col (pl.warn)); drawText (g, "LOST", box.getX() + 70, box.getBottom() - 10, 9.0f, Colour (0xffe0364d));
    }

    // readouts
    const float x = 580;
    const float snr = tele.snr.load(), ber = tele.ber.load(), evm = tele.evm.load();
    const String title = natcom::engineInfo (engine).name;
    drawText (g, title, x, 150, 18.0f, text);
    drawText (g, natcom::engineInfo (engine).sub, x, 164, 12.0f, accent);
    drawText (g, "MKR1 SNR", x, 182, 10.5f, dim);
    drawText (g, String (snr, 1), x, 199, 28.0f, text, Justification::centredLeft, 80.0f); drawText (g, "DB", x + 72, 204, 10.5f, accent);
    drawText (g, "BER", x, 220, 10.5f, dim);
    String bs = ber < 1.0e-9f ? String ("0.0E0") : String::formatted ("%.1fE%d", ber / std::pow (10.0, std::floor (std::log10 (ber))), (int) std::floor (std::log10 (ber)));
    drawText (g, bs.replace ("E-", "E-"), x, 237, 28.0f, text, Justification::centredLeft, 112.0f);
    drawText (g, "EVM", x, 254, 10.5f, dim);
    drawText (g, String (evm * 100.0f, 1), x, 271, 28.0f, text, Justification::centredLeft, 80.0f); drawText (g, "%", x + 62, 276, 10.5f, accent);
    drawText (g, "SYMBOL RATE", x, 294, 10.5f, dim);
    drawText (g, String (roundToInt (tele.baud.load())), x, 311, 28.0f, text, Justification::centredLeft, 90.0f); drawText (g, "BD", x + 75, 316, 10.5f, accent);
    const int lw = tele.constW.load(); const int pi = (lw - 1 + natcom::Telemetry::kConst) % natcom::Telemetry::kConst;
    drawText (g, "I" + String (tele.constI[pi], 2) + " Q" + String (tele.constQ[pi], 2), x, 328, 9.0f, dim);
    (void) orderIdx; (void) screen;
}

//==============================================================================
void NatcomContent::paintModem (Graphics& g)
{
    const auto& pl = pal();
    const Colour text = col (pl.text), dim = col (pl.dim), accent = col (pl.accent), screen = col (pl.screen), warn = col (pl.warn);
    const auto& tele = proc.engine.tele;
    const int state = tele.state.load();
    const float snr = tele.snr.load();
    String q = state == natcom::kLost ? "NO CARRIER" : state == natcom::kRetrain ? "RETRAINING" : (snr < 20.0f ? "BAD LINE" : (snr < 28.0f ? "FAIR LINE" : "GOOD LINE"));
    { const float tw = font (12.0f).getStringWidthFloat (q) + 12.0f; g.setColour (col (pl.panel)); g.fillRect (384.0f - tw, 303.0f, tw, 9.0f); }
    drawText (g, q, 380, 312, 12.0f, (state != natcom::kOnline || snr < 20.0f) ? warn : accent, Justification::centredRight, 120.0f);

    // LEDs
    const char* names[] = { "HS", "AA", "CD", "OH", "RD", "SD", "TR", "EC", "MR" };
    const int leds = tele.leds.load();
    const int bits[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256 };
    for (int i = 0; i < 9; ++i)
    {
        const float cx = 68.0f + (float) i * 26.0f; const bool on = (leds & bits[i]) != 0;
        g.setColour (on ? accent.withAlpha (0.3f) : Colours::transparentBlack); if (on) g.fillEllipse (cx - 6.5f, 324.5f, 13.0f, 13.0f);
        g.setColour (on ? accent.brighter (0.3f) : col (pl.line).withAlpha (0.9f)); g.fillEllipse (cx - 3.0f, 328.0f, 6.0f, 6.0f);
        drawText (g, names[i], cx, 346, 10.5f, dim, Justification::centred, 24.0f);
    }

    // terminal (last 5 lines; "TRAINING|nn" draws a progress bar)
    {
        const int maxLines = 5, from = jmax (0, (int) term.size() - maxLines);
        for (int i = from; i < (int) term.size(); ++i)
        {
            const float y = 364.0f + (float) (i - from) * 15.5f;
            const Colour c = i == (int) term.size() - 1 ? text : text.withAlpha (0.6f);
            const String& line = term[(size_t) i];
            if (line.startsWith ("TRAINING|"))
            {
                const int pct = line.fromFirstOccurrenceOf ("|", false, false).getIntValue();
                drawText (g, "TRAINING", 59, y, 14.0f, c, Justification::centredLeft, 100.0f);
                for (int k = 0; k < 10; ++k) { g.setColour (k * 10 < pct ? accent : col (pl.line).withAlpha (0.7f)); g.fillRect (127.0f + (float) k * 9.0f, y - 5.0f, 7.0f, 10.0f); }
                drawText (g, String (pct) + "%", 225, y, 14.0f, c, Justification::centredLeft, 60.0f);
            }
            else drawText (g, line, 59, y, 14.0f, c, Justification::centredLeft, 320.0f);
        }
    }
    // status bar (replaced by the hint of a hovered hardware button, like the original)
    const Rectangle<float> bar (59, 446, 325, 17);
    if (hoverW != nullptr && hoverW->kind == Kind::HwButton && !hoverW->cell && hoverW->prm != nullptr)
    {
        const auto tp = tips::tipFor (hoverW->prm->paramID, 0);
        g.setColour (Colours::black.withAlpha (0.85f)); g.fillRect (bar);
        g.setColour (col (pl.line)); g.drawRect (bar, 1.0f);
        String hint = tp.body.upToFirstOccurrenceOf (". ", false, false).upToFirstOccurrenceOf (".", false, false);
        drawText (g, tp.title, 64, 454.5f, 11.0f, dim, Justification::centredLeft, 90.0f);
        drawText (g, hint, 64.0f + 7.0f * (float) tp.title.length() + 10.0f, 454.5f, 11.0f, col (pl.accent2), Justification::centredLeft, 320.0f);
        return;
    }
    g.setColour (accent); g.fillRect (bar);
    const int si = indexOf (P (ids::speed));
    const uint32_t secs = tele.onlineSeconds.load();
    String st = state == natcom::kOnline ? "ONLINE" : (state == natcom::kRetrain ? "RETRAIN" : "NO CARRIER");
    String tm = String::formatted ("%02d:%02d:%02d", (int) (secs / 3600), (int) ((secs / 60) % 60), (int) (secs % 60));
    const int eng = indexOf (P (ids::engine));
    const String spd = eng <= natcom::kV90 ? String (roundToInt (natcom::nearestValidSpeed (eng, choices::speedValues[si]))) : choices::speed[si];
    drawText (g, "ANSI|" + spd + " N81|FDX|" + st + " " + tm, 64, 454.5f, 11.0f, screen, Justification::centredLeft, 320.0f);
    (void) dim;
}

//==============================================================================
void NatcomContent::paintCodec (Graphics& g)
{
    const auto& pl = pal();
    const Colour dim = col (pl.dim), accent = col (pl.accent), line = col (pl.line), text = col (pl.text);
    // band graph
    const Rectangle<float> gr (405, 463, 217, 14);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (gr);
    const float loCut = realOf (P (ids::locut)), hiCut = realOf (P (ids::hicut)); const bool phone = P (ids::phone)->getValue() > 0.5f;
    const auto xOf = [&] (float hz) { return gr.getX() + std::log (jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f) * gr.getWidth(); };
    const int bars = 86;
    for (int i = 0; i < bars; ++i)
    {
        const float f = 20.0f * std::pow (1000.0f, (float) i / (float) (bars - 1));
        float m = 1.0f;
        if (loCut > 21.0f) m *= 1.0f / std::sqrt (1.0f + std::pow (loCut / f, 4.0f));
        if (hiCut < 19900.0f) m *= 1.0f / std::sqrt (1.0f + std::pow (f / hiCut, 4.0f));
        if (phone) m *= (1.0f / std::sqrt (1.0f + std::pow (300.0f / f, 8.0f))) * (1.0f / std::sqrt (1.0f + std::pow (f / 3400.0f, 8.0f)));
        const float h = jlimit (0.0f, 1.0f, m) * (gr.getHeight() - 3.0f);
        g.setColour (m > 0.5f ? accent.withAlpha (0.85f) : line);
        g.fillRect (gr.getX() + 1.0f + (float) i * (gr.getWidth() - 2.0f) / (float) bars, gr.getBottom() - 1.5f - h, 1.8f, jmax (1.0f, h));
    }
    for (float hz : { 300.0f, 3400.0f }) { g.setColour (accent); g.drawLine (xOf (hz), gr.getY() - 2.0f, xOf (hz), gr.getBottom() + 1.0f, 1.0f); }
    drawText (g, "20", 405, 487, 10.0f, dim); drawText (g, "300", xOf (300.0f), 487, 10.0f, text, Justification::centred, 30.0f);
    drawText (g, "3.4K", xOf (3400.0f), 487, 10.0f, text, Justification::centred, 30.0f); drawText (g, "20K", 622, 487, 10.0f, dim, Justification::centredRight, 30.0f);
    // currently-resolved codec (AUTO shows the matched one)
    const int shown = proc.engine.tele.codecShown.load();
    if (P (ids::codec)->getValue() < 0.001f) drawText (g, "AUTO > " + String (choices::codec[jlimit (0, choices::codec.size() - 1, shown)]), 560, 358, 9.0f, accent, Justification::centredRight, 130.0f);
}

//==============================================================================
void NatcomContent::paintOutput (Graphics& g)
{
    const auto& pl = pal();
    const Colour dim = col (pl.dim), accent = col (pl.accent), line = col (pl.line), text = col (pl.text);
    auto meter = [&] (float y, float db, const String& label)
    {
        drawText (g, label, 706, y + 5, 19.0f, text);
        const int segs = 52; const float x0 = 748, w = 138;
        for (int i = 0; i < segs; ++i)
        {
            const float segDb = -48.0f + 48.0f * (float) i / (float) (segs - 1);
            const bool lit = db >= segDb;
            g.setColour (lit ? (segDb > -3.0f ? col (pl.warn) : accent) : line.withAlpha (0.55f));
            g.fillRect (x0 + (float) i * (w / (float) segs), y, 1.6f, 10.0f);
        }
        drawText (g, String (db <= -90.0f ? -99.9f : db, 1), 942, y + 5, 19.0f, text, Justification::centredRight, 66.0f);
        const float ticks[] = { -48, -36, -24, -12, -6, 0 };
        for (float t : ticks) drawText (g, String ((int) t), x0 + (t + 48.0f) / 48.0f * w, y + 17, 8.0f, dim, Justification::centred, 24.0f);
    };
    meter (357, inShown, "IN"); meter (380, outShown, "OUT");
}

//==============================================================================
void NatcomContent::paintKnob (Graphics& g, const Widget& w)
{
    const auto& pl = pal();
    const Point<float> c (w.track.getX(), w.track.getY()); const float rad = w.track.getWidth();
    const float v = w.prm->getValue();
    const float a0 = -2.356f, a1 = 2.356f;   // +-135 deg from top
    const Colour ink (0xff3b3249);
    // ticks
    const int nt = w.stepped ? 6 : 11;
    for (int i = 0; i < nt; ++i)
    {
        const float f = (float) i / (float) (nt - 1); const float a = a0 + f * (a1 - a0);
        const float r0 = rad + 4.0f, r1 = rad + (w.stepped ? 7.0f : 6.0f);
        g.setColour (ink.withAlpha (0.8f)); g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0, c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, 1.1f);
    }
    // body
    g.setColour (Colour (0x66000000)); g.fillEllipse (c.x - rad + 1.5f, c.y - rad + 3.0f, rad * 2, rad * 2);
    ColourGradient bodyG (Colour (0xfff2eef6), c.x - rad * 0.5f, c.y - rad * 0.7f, Colour (0xff8c8499), c.x + rad * 0.7f, c.y + rad, true);
    g.setGradientFill (bodyG); g.fillEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2);
    g.setColour (Colour (0xff2c2438)); g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.4f);
    // grip ridges
    g.setColour (Colour (0x30000000));
    for (int i = 0; i < 28; ++i) { const float a = (float) i / 28.0f * MathConstants<float>::twoPi; g.drawLine (c.x + std::sin (a) * rad * 0.8f, c.y - std::cos (a) * rad * 0.8f, c.x + std::sin (a) * rad * 0.97f, c.y - std::cos (a) * rad * 0.97f, 0.8f); }
    g.setColour (Colour (0x20ffffff)); g.fillEllipse (c.x - rad * 0.62f, c.y - rad * 0.68f, rad * 0.9f, rad * 0.55f);
    // pointer
    const float a = a0 + v * (a1 - a0);
    g.setColour (Colour (0xff1d1728));
    g.drawLine (c.x + std::sin (a) * rad * 0.28f, c.y - std::cos (a) * rad * 0.28f, c.x + std::sin (a) * rad * 0.88f, c.y - std::cos (a) * rad * 0.88f, 2.2f);
    // labels
    drawText (g, w.label, c.x, w.stepped ? c.y + rad + 22.0f : c.y - rad - 9.0f, 11.0f, ink, Justification::centred, 90.0f);
    if (w.stepped)
    {
        // order ring labels
        static const char* lab[] = { "4", "8PSK", "16", "32X", "64", "256" };
        const auto idx = indexOf (w.prm);
        for (int i = 0; i < 6; ++i)
        {
            const float f = (float) i / 5.0f; const float aa = a0 + f * (a1 - a0);
            const float lr = rad + 14.0f;
            const float lx = c.x + std::sin (aa) * lr - (i == 1 ? 8.0f : 0.0f) + (i == 4 ? 4.0f : 0.0f), ly = c.y - std::cos (aa) * lr + 1.0f;
            drawText (g, lab[i], lx, ly, 9.0f, i == idx ? Colour (0xff1d1728) : ink.withAlpha (0.75f), Justification::centred, 30.0f);
            if (i == idx) { g.setColour (col (pl.accent2)); g.fillEllipse (c.x + std::sin (aa) * (rad + 6.5f) - 2.2f, c.y - std::cos (aa) * (rad + 6.5f) - 2.2f, 4.4f, 4.4f); }
        }
    }
    else
    {
        drawText (g, w.minLabel, c.x - rad - 2.0f, c.y + rad + 11.0f, 10.5f, ink, Justification::centredLeft, 40.0f);
        drawText (g, w.maxLabel, c.x + rad + 2.0f, c.y + rad + 11.0f, 10.5f, ink, Justification::centredRight, 40.0f);
    }
}

void NatcomContent::paintHardware (Graphics& g)
{
    const auto& pl = pal();
    const auto& tele = proc.engine.tele;
    const Colour ink (0xff3b3249);
    for (const auto& w : widgets)
    {
        if (w.kind == Kind::Knob) paintKnob (g, w);
        else if (w.kind == Kind::HwButton && w.cell == false)
        {
            const bool on = w.prm->getValue() > 0.5f;
            auto r = w.r;
            g.setColour (Colour (0x55000000)); g.fillRoundedRectangle (r.translated (1.5f, 2.5f), 4.0f);
            ColourGradient bgr (on ? Colour (0xffb9b1c6) : Colour (0xffeae6f0), r.getX(), r.getY(), on ? Colour (0xff9d94ab) : Colour (0xffbab2c8), r.getX(), r.getBottom(), false);
            g.setGradientFill (bgr); g.fillRoundedRectangle (r.translated (0.0f, on ? 1.5f : 0.0f), 4.0f);
            g.setColour (Colour (0xff2c2438)); g.drawRoundedRectangle (r.translated (0.0f, on ? 1.5f : 0.0f), 4.0f, 1.3f);
            // LED
            const auto led = Rectangle<float> (r.getRight() - 11.0f, r.getY() + 5.0f, 6.0f, 6.0f).translated (0.0f, on ? 1.5f : 0.0f);
            g.setColour (on ? col (pl.accent) : Colour (0xff3b3249)); g.fillRect (led);
            if (on) { g.setColour (col (pl.accent).withAlpha (0.35f)); g.fillRect (led.expanded (2.5f)); }
            if (w.label.contains ("\n"))
            {
                auto parts = StringArray::fromTokens (w.label, "\n", "");
                drawText (g, parts[0], r.getCentreX (), r.getBottom () - 20.0f, 10.5f, ink, Justification::centred, 60.0f);
                drawText (g, parts[1], r.getCentreX (), r.getBottom () - 9.0f, 10.5f, ink, Justification::centred, 60.0f);
            }
            else drawText (g, w.label, r.getCentreX (), r.getBottom () - 12.0f, 10.5f, ink, Justification::centred, 60.0f);
        }
        else if (w.kind == Kind::HwButton)   // PHONE cell button
        {
            const bool on = w.prm->getValue() > 0.5f;
            g.setColour (on ? col (pl.accent) : col (pl.panel)); g.fillRect (w.r);
            g.setColour (on ? col (pl.accent) : col (pl.line)); g.drawRect (w.r, 1.2f);
            drawText (g, "PHONE", w.r.getCentreX (), w.r.getCentreY (), 11.0f, on ? col (pl.screen) : col (pl.text), Justification::centred, 60.0f);
        }
        else if (w.kind == Kind::Fader)
        {
            // LED ladder
            const float v = w.prm->getValue();
            const Colour segc[] = { Colour (0xfff25f5c), Colour (0xfff25f5c), Colour (0xfff2a65a), Colour (0xfff2a65a), Colour (0xfff2dc5a), Colour (0xff9be36b), Colour (0xff4d6a58), Colour (0xff4d6a58), Colour (0xff4d6a58), Colour (0xff4d6a58) };
            for (int i = 0; i < 10; ++i)
            {
                const bool lit = v >= ((float) i + 0.5f) / 10.0f;
                g.setColour (lit ? segc[i] : Colour (0xff3b3249)); g.fillRect (710.0f + (float) i * 14.2f, 569.0f, 12.0f, 15.0f);
                g.setColour (Colour (0xff1d1728)); g.drawRect (710.0f + (float) i * 14.2f, 569.0f, 12.0f, 15.0f, 0.8f);
            }
            // track + cap
            g.setColour (Colour (0xff231c30)); g.fillRoundedRectangle (710.0f, 594.0f, 142.0f, 7.0f, 3.0f);
            g.setColour (Colour (0xff6c6180)); g.drawRoundedRectangle (710.0f, 594.0f, 142.0f, 7.0f, 3.0f, 1.0f);
            const float cx = w.track.getX() + v * w.track.getWidth ();
            g.setColour (Colour (0x55000000)); g.fillRoundedRectangle (cx - 9.0f, 589.0f, 18.0f, 24.0f, 2.0f);
            ColourGradient cap (Colour (0xfff2eef6), cx - 9.0f, 587.0f, Colour (0xff9d94ab), cx + 9.0f, 611.0f, false);
            g.setGradientFill (cap); g.fillRoundedRectangle (cx - 9.0f, 586.0f, 18.0f, 24.0f, 2.0f);
            g.setColour (Colour (0xff2c2438)); g.drawRoundedRectangle (cx - 9.0f, 586.0f, 18.0f, 24.0f, 2.0f, 1.0f); g.drawLine (cx, 588.0f, cx, 608.0f, 1.2f);
        }
    }
    // header LEDs (top right)
    const int state = tele.state.load(); const bool online = state == natcom::kOnline;
    const bool err = tele.errFlash.load() > 0; const bool corr = P (ids::correction)->getValue() > 0.5f;
    struct L { const char* n; float x; bool on; Colour c; };
    const L leds[] = { { "LINK", 770.0f, online, col (pl.accent2) }, { "ERR", 826.0f, err, col (pl.accent2) }, { "CRC", 880.0f, tele.stallFlash.load() > 0 || state == natcom::kLost, Colour (0xffe0364d) }, { "LOSS", 934.0f, !online, Colour (0xffe0364d) } };
    for (const auto& l : leds)
    {
        g.setColour (l.on ? l.c : Colour (0xff2a2236)); g.fillRect (l.x - 13.0f, 18.0f, 14.0f, 14.0f);
        if (l.on) { g.setColour (l.c.withAlpha (0.28f)); g.fillRect (l.x - 17.0f, 14.0f, 22.0f, 22.0f); }
        g.setColour (Colour (0xff6c6180)); g.drawRect (l.x - 13.0f, 18.0f, 14.0f, 14.0f, 1.0f);
        drawText (g, l.n, l.x + 6.0f, 26.0f, 11.0f, ink, Justification::centredLeft, 40.0f);
    }
}

//==============================================================================
void NatcomContent::paintTerrainPanel (Graphics& g)
{
    const auto& pl = pal();
    const Colour text = col (pl.text), dim = col (pl.dim), accent = col (pl.accent), line = col (pl.line), a2 = col (pl.accent2), warn = col (pl.warn);
    const auto& tele = proc.engine.tele;
    const Rectangle<float> area (407, 140, 280, 196);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillRect (area);
    g.setColour (line); g.drawRect (area, 1.0f);
    drawText (g, "F / T / DB", 411, 147, 10.0f, dim);
    const float sig = jlimit (0.0f, 1.0f, (outShown + 48.0f) / 48.0f);
    drawText (g, "[SIGNAL..] [" + String (roundToInt (sig * 100.0f)) + "%]", 683, 147, 10.0f, text, Justification::centredRight, 140.0f);
    // terrain
    const int rows = (int) terrain.size();
    for (int r = 0; r < rows; ++r)
    {
        const auto& row = terrain[(size_t) r];
        Path p; const float y0 = 226.0f - (float) (rows - 1 - r) * 2.6f; const float inset = (float) (rows - 1 - r) * 0.9f;
        for (int b = 0; b < 48; ++b)
        {
            const float x = 414.0f + inset + (float) b * ((266.0f - inset * 2.0f) / 47.0f);
            const float y = y0 - row[(size_t) b] * 44.0f;
            if (b == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        Path fill (p); fill.lineTo (680.0f - inset, y0 + 2.0f); fill.lineTo (414.0f + inset, y0 + 2.0f); fill.closeSubPath();
        g.setColour (col (pl.screen)); g.fillPath (fill);
        g.setColour (Colour::fromHSV (0.95f - 0.12f * (float) (rows - 1 - r) / (float) jmax (1, rows), 0.55f, 0.95f, 0.25f + 0.75f * (float) r / (float) jmax (1, rows)));
        g.strokePath (p, PathStrokeType (1.0f));
    }
    // frequency axis: 100 Hz .. 6 kHz (log)
    const float fx0 = 414.0f, fw = 266.0f;
    auto fxOf = [&] (float hz) { return fx0 + std::log (hz / 100.0f) / std::log (60.0f) * fw; };
    drawText (g, "HZ", 411, 238, 9.5f, dim);
    for (auto t : { std::pair<float, const char*> { 100.0f, "100" }, { 300.0f, "300" }, { 1000.0f, "1K" }, { 3000.0f, "3K" }, { 6000.0f, "6.0K" } })
    { drawText (g, t.second, fxOf (t.first), 238, 9.5f, text, t.first >= 6000.0f ? Justification::centredRight : Justification::centred, 30.0f); g.setColour (dim); g.drawLine (fxOf (t.first), 229.0f, fxOf (t.first), 232.0f, 1.0f); }
    // line stream
    drawText (g, "LINE STREAM", 411, 252, 9.5f, text);
    const Rectangle<float> gr (409, 258, 140, 62);
    g.setColour (line.withAlpha (0.8f)); g.drawRect (gr, 1.0f);
    auto series = [&] (const std::vector<float>& h, Colour c)
    {
        if (h.size() < 2) return; Path p;
        for (size_t i = 0; i < h.size(); ++i) { const float x = gr.getX() + 2.0f + (float) i * (gr.getWidth() - 4.0f) / 119.0f, y = gr.getBottom() - 3.0f - jlimit (0.0f, 1.0f, h[i]) * (gr.getHeight() - 6.0f); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        g.setColour (c); g.strokePath (p, PathStrokeType (1.1f));
    };
    series (hSnr, text); series (hBer, warn); series (hLoss, accent);
    drawText (g, "-SNR", 411, 329, 9.0f, text); drawText (g, "-BER", 446, 329, 9.0f, warn); drawText (g, "-LOSS", 481, 329, 9.0f, accent);
    // line terrain meters
    drawText (g, "LINE TERRAIN", 557, 252, 9.5f, text);
    const int state = tele.state.load();
    const float snr = tele.snr.load(), storm = tele.storm.load();
    const float loss = state != natcom::kOnline ? 1.0f : (tele.stallFlash.load() > 0 ? 0.5f : 0.0f);
    const float noiseV = jlimit (0.0f, 1.0f, (50.0f - snr) / 50.0f);
    const float jit = jlimit (0.0f, 1.0f, realOf (P (ids::jitter)) + storm * 0.5f);
    const float drift = jlimit (0.0f, 1.0f, std::abs (realOf (P (ids::drift))) / 50.0f + storm * 0.3f);
    struct M { const char* n; float v; Colour c; };
    const M ms[5] = { { "SIGNAL", sig, text }, { "LOSS", loss, accent }, { "NOISE", noiseV, warn }, { "JITTER", jit, a2 }, { "DRIFT", drift, dim } };
    for (int r = 0; r < 5; ++r)
    {
        const float y = 268.0f + (float) r * 13.0f;
        drawText (g, ms[r].n, 557, y, 9.5f, dim);
        for (int k = 0; k < 12; ++k) { g.setColour ((float) k / 12.0f < ms[r].v ? ms[r].c.withAlpha (0.9f) : line.withAlpha (0.45f)); g.fillRect (606.0f + (float) k * 6.2f, y - 4.0f, 4.6f, 8.0f); }
    }
}

void NatcomContent::paintTooltip (Graphics& g)
{
    if (hoverW == nullptr || active != nullptr || hoverFrames < 12) return;
    juce::String id; int idx = hoverW->index;
    if (hoverW->kind == Kind::Tab) id = "tab";
    else if (hoverW->kind == Kind::Name || (hoverW->label == "prog")) id = "program";
    else if (hoverW->label == "pal") id = "palette";
    else if (hoverW->label == "model") id = ids::model;
    else if (hoverW->kind == Kind::Gear) id = "gear";
    else if (hoverW->kind == Kind::Toggle && hoverW->index == 1) id = "qamled";
    else if (hoverW->prm != nullptr) id = hoverW->prm->paramID;
    const auto tp = tips::tipFor (id, idx);
    if (!tp.valid()) return;
    const auto& pl = pal();
    AttributedString as;
    as.setWordWrap (AttributedString::byWord);
    as.append (tp.title + ": ", font (8.6f), col (pl.accent2));
    as.append (tp.body, font (8.6f), Colours::white);
    TextLayout layout; layout.createLayout (as, 236.0f);
    const float w = layout.getWidth() + 12.0f, h = layout.getHeight() + 10.0f;
    float x = hoverPos.x + 14.0f, y = hoverPos.y + 16.0f;
    x = jlimit (4.0f, (float) W - w - 4.0f, x); if (y + h > (float) H - 4.0f) y = hoverPos.y - h - 8.0f;
    g.setColour (Colours::black.withAlpha (0.94f)); g.fillRect (x, y, w, h);
    g.setColour (col (pl.line).withAlpha (0.8f)); g.drawRect (x, y, w, h, 0.8f);
    layout.draw (g, Rectangle<float> (x + 6.0f, y + 5.0f, w - 12.0f, h - 10.0f));
}

//==============================================================================
// Interaction
// speeds offered by the selected engine (e.g. V.22BIS: 1200 / 2400, V.34: 24000..33600, V.90: 33333..53333)
static std::vector<int> validSpeedIndices (int engine)
{
    const float* list = nullptr; const int n = natcom::validSpeeds (engine, list);
    std::vector<int> idx;
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < choices::speed.size(); ++k)
            if (std::abs (choices::speedValues[k] - list[i]) < 1.0f) { idx.push_back (k); break; }
    return idx;
}

void NatcomContent::snapSpeed()
{
    auto* sp = P (ids::speed);
    const auto valid = validSpeedIndices (indexOf (P (ids::engine)));
    if (valid.empty()) return;
    const int cur = indexOf (sp); int best = valid[0];
    for (int v : valid) if (std::abs (v - cur) < std::abs (best - cur)) best = v;
    if (best != cur) setReal (sp, (float) best);
}

void NatcomContent::stepSpeed (int dir)
{
    auto* sp = P (ids::speed);
    const auto valid = validSpeedIndices (indexOf (P (ids::engine)));
    if (valid.empty()) return;
    const int cur = indexOf (sp); int pos = 0;
    for (int i = 0; i < (int) valid.size(); ++i) if (valid[(size_t) i] <= cur) pos = i;
    pos = jlimit (0, (int) valid.size() - 1, pos + dir);
    setReal (sp, (float) valid[(size_t) pos]);
}

NatcomContent::Widget* NatcomContent::hit (Point<float> pt)
{
    for (auto it = widgets.rbegin(); it != widgets.rend(); ++it) if (it->r.contains (pt)) return &*it;
    return nullptr;
}

void NatcomContent::mouseMove (const MouseEvent& e)
{
    const Widget* w = hit (e.position);
    if (w != hoverW) { hoverW = w; hoverFrames = 0; }
    hoverPos = e.position;
}
void NatcomContent::debugSetView (int scopeTab, float hx, float hy)
{
    scopeMode = scopeTab;
    if (hx >= 0.0f) { hoverW = hit ({ hx, hy }); hoverPos = { hx, hy }; hoverFrames = 40; }
}
void NatcomContent::mouseExit (const MouseEvent&) { hoverW = nullptr; hoverFrames = 0; }

// ORDER only matters when the constellation stage runs: on any engine other than QAM, touching it switches QAM ON ANY ENGINE on
void NatcomContent::touchOrder()
{
    if (indexOf (P (ids::engine)) != natcom::kQam && P (ids::qamany)->getValue() < 0.5f) setReal (P (ids::qamany), 1.0f);
}

void NatcomContent::mouseDown (const MouseEvent& e)
{
    active = hit (e.position);
    if (!active) return;
    auto* w = active;
    dragStart = e.position;
    switch (w->kind)
    {
        case Kind::Item: { setReal (w->prm, (float) w->index); if (w->onClick) w->onClick(); break; }
        case Kind::Toggle: case Kind::HwButton:
        {
            if (e.mods.isPopupMenu()) { w->prm->beginChangeGesture(); setNorm (w->prm, w->prm->getDefaultValue()); w->prm->endChangeGesture(); break; }
            w->prm->beginChangeGesture();
            setNorm (w->prm, (w->kind == Kind::HwButton && !w->latch) ? 1.0f : (w->prm->getValue() > 0.5f ? 0.0f : 1.0f));
            if (w->kind == Kind::HwButton && w->latch) w->prm->endChangeGesture();
            if (w->kind == Kind::Toggle) w->prm->endChangeGesture();
            break;
        }
        case Kind::Push: w->prm->beginChangeGesture(); setNorm (w->prm, 1.0f); break;
        case Kind::ArrowL: case Kind::ArrowR:
        {
            const int dir = w->kind == Kind::ArrowL ? -1 : 1;
            if (w->label == "prog") { const int n = proc.getNumPrograms(); proc.setCurrentProgram ((proc.getCurrentProgram() + dir + n) % n); proc.updateHostDisplay(); }
            else if (w->label == "pal") proc.paletteIndex = (proc.paletteIndex.load() + dir + kNumPalettes) % kNumPalettes, bg = {};
            else if (w->label == "model") { auto* m = P (ids::model); setReal (m, (float) jlimit (0, 4, indexOf (m) + dir)); }
            else if (w->prm && w->prm->paramID == ids::speed) stepSpeed (dir);
            else if (w->prm)
            {
                const int n = (int) std::lround (w->prm->convertFrom0to1 (1.0f)) + 1;
                const bool wrap = w->prm->paramID != ids::speed;
                int v = indexOf (w->prm) + dir; if (wrap) v = (v + n) % n; else v = jlimit (0, n - 1, v);
                setReal (w->prm, (float) v);
            }
            break;
        }
        case Kind::Tab: scopeMode = w->index; break;
        case Kind::Name:
        {
            PopupMenu m; const int n = proc.getNumPrograms();
            for (int i = 0; i < n; ++i) m.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (w->r.toNearestInt())), [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); proc.updateHostDisplay(); } });
            break;
        }
        case Kind::Gear:
        {
            PopupMenu m; m.addSectionHeader ("NATCOM DATA DEGRADER");
            m.addItem (1, "Window 75%"); m.addItem (2, "Window 100%"); m.addItem (3, "Window 125%"); m.addItem (4, "Window 150%"); m.addItem (5, "Window 200%"); m.addSeparator();
            for (int i = 0; i < kNumPalettes; ++i) m.addItem (10 + i, String ("Palette: ") + kPalettes[i].name, true, i == proc.paletteIndex.load());
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (w->r.toNearestInt())), [this] (int r)
            {
                static const float sc[] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
                if (r >= 1 && r <= 5 && onScaleRequested) onScaleRequested (sc[r - 1]);
                if (r >= 10) { proc.paletteIndex = r - 10; bg = {}; }
            });
            break;
        }
        case Kind::Knob: case Kind::Stripe: case Kind::Field: case Kind::Fader:
            if (w->prm->paramID == ids::order) touchOrder();
            w->prm->beginChangeGesture(); dragStartNorm = w->prm->getValue();
            if (w->kind == Kind::Stripe || w->kind == Kind::Fader)
            {
                const auto& tr = w->kind == Kind::Fader ? w->track : w->track;
                setNorm (w->prm, (e.position.x - tr.getX()) / tr.getWidth());
                dragStartNorm = w->prm->getValue();
            }
            break;
        default: break;
    }
}

void NatcomContent::mouseDrag (const MouseEvent& e)
{
    if (!active) return;
    auto* w = active;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    if (w->kind == Kind::Knob)
    {
        const float dy = dragStart.y - e.position.y;
        if (w->stepped) { const int n = 6; const int idx = jlimit (0, n - 1, (int) std::lround (dragStartNorm * (n - 1) + dy / 18.0f)); setReal (w->prm, (float) idx, false); hoverText = "ORDER " + choices::order[idx]; }
        else { setNorm (w->prm, dragStartNorm + dy * 0.006f * fine); hoverText = w->label + "  " + w->prm->getCurrentValueAsText(); }
    }
    else if (w->kind == Kind::Field) { setNorm (w->prm, dragStartNorm + (dragStart.y - e.position.y) * 0.006f * fine); hoverText = w->label + "  " + w->prm->getCurrentValueAsText(); }
    else if (w->kind == Kind::Stripe) { setNorm (w->prm, (e.position.x - w->track.getX()) / w->track.getWidth()); hoverText = w->prm->getName (24) + "  " + stripeText (proc, w->prm->paramID, realOf (w->prm)); }
    else if (w->kind == Kind::Fader) { setNorm (w->prm, (e.position.x - w->track.getX()) / w->track.getWidth()); hoverText = "CONNECTION " + w->prm->getCurrentValueAsText(); }
}

void NatcomContent::mouseUp (const MouseEvent&)
{
    if (active)
    {
        if (active->kind == Kind::Push || (active->kind == Kind::HwButton && !active->latch)) { setNorm (active->prm, 0.0f); active->prm->endChangeGesture(); }
        else if (active->kind == Kind::Knob || active->kind == Kind::Stripe || active->kind == Kind::Field || active->kind == Kind::Fader) active->prm->endChangeGesture();
    }
    active = nullptr; hoverText = {};
}

void NatcomContent::mouseDoubleClick (const MouseEvent& e)
{
    if (auto* w = hit (e.position))
        if (w->prm && (w->kind == Kind::Knob || w->kind == Kind::Stripe || w->kind == Kind::Field || w->kind == Kind::Fader))
        { w->prm->beginChangeGesture(); setNorm (w->prm, w->prm->getDefaultValue()); w->prm->endChangeGesture(); }
}

void NatcomContent::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& d)
{
    if (auto* w = hit (e.position))
        if (w->prm && (w->kind == Kind::Knob || w->kind == Kind::Stripe || w->kind == Kind::Field || w->kind == Kind::Fader))
        {
            if (w->stepped) { touchOrder(); setReal (w->prm, (float) jlimit (0, 5, indexOf (w->prm) + (d.deltaY > 0 ? 1 : -1))); return; }
            w->prm->beginChangeGesture(); setNorm (w->prm, w->prm->getValue() + d.deltaY * 0.08f * (e.mods.isShiftDown() ? 0.2f : 1.0f)); w->prm->endChangeGesture();
        }
}

//==============================================================================
void NatcomContent::logLine (const String& l) { term.push_back (l); while (term.size() > 16) term.erase (term.begin()); }

void NatcomContent::timerCallback()
{
    ++frame;
    if (hoverW != nullptr) ++hoverFrames;
    const auto& tele = proc.engine.tele;
    inShown += 0.5f * (tele.inDb.load() - inShown); outShown += 0.5f * (tele.outDb.load() - outShown);

    const int state = tele.state.load();
    const int engine = indexOf (P (ids::engine)); const int sp = indexOf (P (ids::speed));
    const bool byp = P (ids::bypass)->getValue() > 0.5f, hold = P (ids::hold)->getValue() > 0.5f, drop = P (ids::drop)->getValue() > 0.5f;
    const String speedTxt = engine <= natcom::kV90 ? String (roundToInt (natcom::nearestValidSpeed (engine, choices::speedValues[sp]))) : choices::speed[sp];
    const String connectLine = "CONNECT " + speedTxt + "/" + String (natcom::engineInfo (engine).name) + " LAPM";
    String codecName;
    {
        const int c = jlimit (0, choices::codec.size() - 1, tele.codecShown.load());
        codecName = choices::codec[c];
        if (c == natcom::kG726) codecName = "G.726 " + String (indexOf (P (ids::codec)) == 0 ? natcom::engineInfo (engine).adpcmBits : 2 + indexOf (P (ids::adpcm))) + "BIT";
    }
    if (lastState == -1)
    {
        pendingLine = connectLine; pendingAfter = "AT+CODEC=" + codecName; termTyping = 0;
        lastState = state; lastEngine = engine; lastSpeed = sp; lastCodecLine = codecName; lastBypass = byp; lastHold = hold; lastDrop = drop;
    }
    if (byp != lastBypass) { logLine (byp ? "BYPASS ON" : "BYPASS OFF"); lastBypass = byp; }
    if (hold != lastHold) { logLine (hold ? "HOLD LINE ON" : "HOLD LINE OFF"); lastHold = hold; }
    if (drop != lastDrop) { logLine (drop ? "DROP ON" : "DROP OFF"); lastDrop = drop; }
    if (state != lastState)
    {
        if (state == natcom::kLost) logLine ("NO CARRIER");
        else if (state == natcom::kRetrain) { logLine ("ATO RETRAIN"); logLine ("RETRAIN REQUESTED"); logLine ("TRAINING|0"); }
        else { pendingLine = connectLine; pendingAfter = "AT+CODEC=" + codecName; termTyping = 0; }
        lastState = state;
    }
    else if (engine != lastEngine || sp != lastSpeed)
    {
        logLine ("ATDT " + String (natcom::engineInfo (engine).name)); pendingLine = connectLine; pendingAfter = "AT+CODEC=" + codecName; termTyping = 0;
        lastEngine = engine; lastSpeed = sp; lastCodecLine = codecName;
    }
    else if (codecName != lastCodecLine) { logLine ("CODEC=" + codecName); lastCodecLine = codecName; }
    if (state == natcom::kRetrain)
        for (int i = (int) term.size() - 1; i >= 0; --i)
            if (term[(size_t) i].startsWith ("TRAINING|")) { term[(size_t) i] = "TRAINING|" + String (roundToInt (tele.retrainProgress.load() * 100.0f)); break; }
    if (pendingLine.isNotEmpty() && frame % 2 == 0)
    {
        termTyping += 3;
        if (termTyping >= pendingLine.length()) { logLine (pendingLine); pendingLine = {}; if (pendingAfter.isNotEmpty()) { logLine (pendingAfter); pendingAfter = {}; } }
    }

    // line histories for the TERRAIN view
    if (frame % 3 == 0)
    {
        const float snr = tele.snr.load(), ber = tele.ber.load();
        hSnr.push_back (jlimit (0.0f, 1.0f, snr / 60.0f));
        hBer.push_back (ber < 1.0e-9f ? 0.0f : jlimit (0.0f, 1.0f, (std::log10 (ber) + 7.0f) / 7.0f));
        hLoss.push_back (state != natcom::kOnline ? 1.0f : (tele.stallFlash.load() > 0 ? 0.5f : 0.0f));
        for (auto* h : { &hSnr, &hBer, &hLoss }) while (h->size() > 120) h->erase (h->begin());
    }
    // terrain rows come from the engine's 48-band spectrum
    if (scopeMode == 2 && frame % 2 == 0)
    {
        std::array<float, 48> row {};
        for (int b = 0; b < 48; ++b) row[(size_t) b] = jlimit (0.0f, 1.0f, (20.0f * std::log10 (tele.spec[b] + 1.0e-6f) + 62.0f) / 46.0f);
        terrain.push_back (row); if (terrain.size() > 22) terrain.erase (terrain.begin());
    }
    repaint();
}

//==============================================================================
NatcomEditor::NatcomEditor (NatcomProcessor& p) : AudioProcessorEditor (&p), proc (p), content (p)
{
    addAndMakeVisible (content);
    content.onScaleRequested = [this] (float s) { applyScale (s); };
    setResizable (true, true);
    constrainer.setFixedAspectRatio ((double) NatcomContent::W / (double) NatcomContent::H);
    constrainer.setSizeLimits ((int) (NatcomContent::W * 0.5), (int) (NatcomContent::H * 0.5), NatcomContent::W * 3, NatcomContent::H * 3);
    setConstrainer (&constrainer);
    const float s = jlimit (0.5f, 3.0f, proc.uiScale.load());
    setSize ((int) (NatcomContent::W * s), (int) (NatcomContent::H * s));
}

void NatcomEditor::applyScale (float s)
{
    proc.uiScale = s;
    setSize ((int) (NatcomContent::W * s), (int) (NatcomContent::H * s));
}

void NatcomEditor::resized()
{
    const float s = (float) getWidth() / (float) NatcomContent::W;
    content.setBounds (0, 0, NatcomContent::W, NatcomContent::H);
    content.setTransform (AffineTransform::scale (s));
    proc.uiScale = s;
}
