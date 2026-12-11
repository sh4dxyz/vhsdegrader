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
    { "PIP-BOY",    0xff020a04u, 0xff04100au, 0xff1f6b35u, 0xffb6ffc4u, 0xff4fa866u, 0xff2bff88u, 0xff9dffb0u, 0xffe4ff5au },   // terminal green
};
static constexpr int kNumPalettes = (int) (sizeof (kPalettes) / sizeof (Palette));

const Palette& NatcomContent::pal() const { return kPalettes[jlimit (0, kNumPalettes - 1, proc.paletteIndex.load())]; }

Font NatcomContent::font (float h) const
{
    Font f (FontOptions (typeface).withHeight (h * 1.26f));   // VT323 draws small for its height: scaled to keep the layout
    return f.withExtraKerningFactor (0.02f);
}

Font NatcomContent::caseFont (float h) const
{
    Font f (FontOptions (caseTypeface).withHeight (h));
    return f.withExtraKerningFactor (0.04f);
}

void NatcomContent::drawText (Graphics& g, const String& t, float x, float y, float h, Colour c, Justification j, float w, bool bold)
{
    g.setColour (c);
    g.setFont ((y < 52.0f || y > 536.0f) ? caseFont (h) : font (h));   // header and control plate = case engravings, the rest is the screen
    Rectangle<float> r (x, y - h * 0.8f, w, h * 1.6f);
    if (j.testFlags (Justification::right)) r = Rectangle<float> (x - w, y - h * 0.8f, w, h * 1.6f);
    else if (j.testFlags (Justification::horizontallyCentred)) r = Rectangle<float> (x - w * 0.5f, y - h * 0.8f, w, h * 1.6f);
    g.drawText (t, r, j, false);
    if (bold) g.drawText (t, r.translated (0.4f, 0.0f), j, false);
}

//==============================================================================
NatcomContent::NatcomContent (NatcomProcessor& p) : proc (p)
{
    // VT323 (DEC VT320 terminal face, SIL OFL), like the original's screen text
    typeface = Typeface::createSystemTypefaceFor (BinaryData::VT323Regular_ttf, BinaryData::VT323Regular_ttfSize);
    caseTypeface = Typeface::createSystemTypefaceFor (BinaryData::ShareTechMonoRegular_ttf, BinaryData::ShareTechMonoRegular_ttfSize);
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

// The lower control plate is as wide as the screen housing above it (x 20..980); everything on it is laid out for the old 8..992 plate,
// so its x positions are remapped into the new width (positions only: sizes stay the same).
static inline float bx (float x) { return 20.0f + (x - 8.0f) * (960.0f / 984.0f); }
static inline float bxr (float x, float w) { return bx (x + 0.5f * w) - 0.5f * w; }   // left edge of a w-wide item centred where it used to be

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
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::bypass); w.label = "BYPASS"; w.r = { bxr (24, 46), 575, 46, 44 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::drop); w.label = "DROP"; w.latch = false; w.r = { bxr (78, 46), 575, 46, 44 }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::hold); w.label = "HOLD\nLINE"; w.r = { bxr (132, 46), 575, 46, 44 }; widgets.push_back (w); }
    addKnob (ids::noise, "NOISE", "0", "100%", bx (228), 597, 22);
    addKnob (ids::biterr, "BIT ERR", "0", "100%", bx (312), 597, 22);
    addKnob (ids::snap, "SNAP", "0", "100%", bx (415), 597, 22);
    addKnob (ids::baud, "BAUD", "LO", "HI", bx (491), 597, 22);
    addKnob (ids::rotate, "ROTATE", "-", "+", bx (567), 597, 22);
    addKnob (ids::order, "ORDER", "", "", bx (644), 596, 16, true);
    { Widget w; w.kind = Kind::Fader; w.prm = P (ids::connection); w.r = { bxr (706, 150), 588, 150, 20 }; w.track = { bxr (706, 150) + 6.0f, 597, 138, 0 }; widgets.push_back (w); }
    addKnob (ids::mix, "", "DRY", "WET", bx (932), 596, 25);
    { Widget w; w.kind = Kind::Toggle; w.prm = P (ids::qamany); w.label = ""; w.r = { bxr (466, 14), 543, 14, 14 }; w.index = 1; widgets.push_back (w); }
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
    // the CH1 screen picks up interference as the line degrades (like the original): row jitter, grain, the odd tear line
    const float glitchAmt = std::pow (jlimit (0.0f, 1.0f, (0.85f - realOf (P (ids::connection))) / 0.85f), 1.3f) * (P (ids::bypass)->getValue() > 0.5f ? 0.0f : 1.0f);
    if (crtFrames > 0 || glitchAmt > 0.01f)
    {   // CRT wave (seen on the original when a retrain starts): a band sweeps CH1 from top to bottom, shifting the lines sideways with a ghost
        paintScope (g); paintScopeOverlay (g);              // title and tab row stay untouched; only the screen below them is disturbed
        const Rectangle<int> R (400, 136, 300, 208);
        Image img (Image::ARGB, R.getWidth() * 2, R.getHeight() * 2, true);
        {
            Graphics ig (img);
            ig.addTransform (AffineTransform::translation ((float) -R.getX(), (float) -R.getY()).scaled (2.0f));
            ig.setImageResamplingQuality (Graphics::highResamplingQuality);
            ig.drawImage (bg, Rectangle<float> (0.0f, 0.0f, (float) W, (float) H));
            paintScope (ig); paintScopeOverlay (ig);
        }
        const float prog = 1.0f - (float) crtFrames / 22.0f, bandY = (float) R.getY() - 30.0f + prog * ((float) R.getHeight() + 60.0f);
        for (int y = 0; y < R.getHeight(); y += 2)
        {
            const float yy = (float) (R.getY() + y), d = (yy - bandY) / 18.0f, env = std::exp (-d * d);
            int off = crtFrames > 0 ? roundToInt (env * 7.0f * std::sin (yy * 0.55f + (float) frame * 1.7f)) : 0;
            if (glitchAmt > 0.01f)
            {   // interference: a few rows slip sideways, changing every other frame
                uint32_t hsh = (uint32_t) (y * 2654435761u) ^ (uint32_t) ((frame / 2) * 40503u); hsh ^= hsh >> 13; hsh *= 0x5bd1e995u; hsh ^= hsh >> 15;
                if ((float) (hsh & 1023u) / 1023.0f < glitchAmt * 0.07f) off += (int) ((hsh >> 10) % 7u) - 3;
            }
            g.setOpacity (1.0f);
            g.drawImage (img, R.getX() + off, (int) yy, R.getWidth(), 2, 0, y * 2, R.getWidth() * 2, 4);
            if (env > 0.15f) { g.setOpacity (0.35f * env); g.drawImage (img, R.getX() + off + 4, (int) yy + 2, R.getWidth(), 2, 0, y * 2, R.getWidth() * 2, 4); }
        }
        g.setOpacity (1.0f);
        if (crtFrames > 0) { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect ((float) R.getX(), bandY - 2.0f, (float) R.getWidth(), 3.0f); }   // bright scan line
        if (glitchAmt > 0.01f)
        {
            Random rnd ((int64) frame * 7919 + 17);
            const int specks = (int) (glitchAmt * 140.0f);
            for (int k = 0; k < specks; ++k)
            {
                g.setColour (col (pal().accent).withAlpha (0.10f + 0.25f * rnd.nextFloat()));
                g.fillRect ((float) R.getX() + rnd.nextFloat() * (float) R.getWidth(), (float) R.getY() + 40.0f + rnd.nextFloat() * ((float) R.getHeight() - 40.0f), 1.0f, 1.0f);
            }
            if (rnd.nextFloat() < glitchAmt * 0.35f)
            {   // tear line
                const float ty = (float) R.getY() + 44.0f + rnd.nextFloat() * ((float) R.getHeight() - 50.0f);
                g.setColour (Colours::white.withAlpha (0.06f + 0.10f * glitchAmt)); g.fillRect ((float) R.getX() + 6.0f, ty, (float) R.getWidth() - 12.0f, 1.0f);
            }
        }
    }
    else { paintScope (g); paintScopeOverlay (g); }
    paintModem (g);
    paintCodec (g);
    paintOutput (g);
    paintHardware (g);
    paintTooltip (g);
}

// soft drop shadow helper
static void softShadow (Graphics& g, const Path& p, float radius, Point<int> off, float alpha)
{
    DropShadow (Colours::black.withAlpha (alpha), (int) radius, off).drawForPath (g, p);
}

// plastic edge: light on the top-left, dark on the bottom-right
static void bevelStroke (Graphics& g, Rectangle<float> r, float corner, float width, float hi, float lo)
{
    ColourGradient gr (Colours::white.withAlpha (hi), r.getX(), r.getY(), Colours::black.withAlpha (lo), r.getRight(), r.getBottom(), false);
    gr.addColour (0.5, Colours::transparentBlack);
    g.setGradientFill (gr); g.drawRoundedRectangle (r, corner, width);
}

void NatcomContent::paintChassis (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    // ---- main body: thick moulded plastic shell
    {
        Path body; body.addRoundedRectangle (b.reduced (1.0f), 26.0f);
        softShadow (g, body, 6.0f, { 0, 2 }, 0.45f);
        ColourGradient bodyG (Colour (0xffe3dcea), 0, 0, Colour (0xffb4a9c4), 0, (float) H, false);
        bodyG.addColour (0.18, Colour (0xffd9d1e3)); bodyG.addColour (0.62, Colour (0xffc9bfd6));
        g.setGradientFill (bodyG); g.fillPath (body);
        // broad soft light across the top and a darker lower edge (gives the shell volume)
        ColourGradient sheen (Colours::white.withAlpha (0.28f), 0, 0, Colours::transparentWhite, 0, 80.0f, false);
        g.setGradientFill (sheen); g.fillPath (body);
        ColourGradient under (Colours::transparentBlack, 0, (float) H - 120.0f, Colours::black.withAlpha (0.22f), 0, (float) H, false);
        g.setGradientFill (under); g.fillPath (body);
    }
    // ---- grain, speckles and fine scratches (aged plastic)
    {
        Random rnd (1337);
        for (int i = 0; i < 9000; ++i)
        {
            const float x = rnd.nextFloat() * W, y = rnd.nextFloat() * H;
            g.setColour ((rnd.nextBool() ? Colours::white : Colour (0xff4d4160)).withAlpha (0.04f + 0.08f * rnd.nextFloat()));
            g.fillRect (x, y, 1.0f + (rnd.nextFloat() < 0.15f ? 1.0f : 0.0f), 1.0f);
        }
        for (int i = 0; i < 60; ++i)
        {
            const float x = rnd.nextFloat() * W, y = rnd.nextFloat() * H, len = 8.0f + rnd.nextFloat() * 46.0f, ang = rnd.nextFloat() * 6.2832f;
            g.setColour ((rnd.nextBool() ? Colours::white : Colour (0xff3d3150)).withAlpha (0.05f + 0.07f * rnd.nextFloat()));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len * 0.35f, 0.6f);
        }
    }
    // ---- outer rim: crisp highlight + dark edge
    bevelStroke (g, b.reduced (2.0f), 25.0f, 2.2f, 0.85f, 0.35f);
    g.setColour (Colour (0xff4b4160).withAlpha (0.8f)); g.drawRoundedRectangle (b.reduced (0.6f), 26.0f, 1.2f);

    // ---- raised screen housing (thick lip standing proud of the faceplate)
    {
        const Rectangle<float> lip (20.0f, 44.0f, 960.0f, 494.0f);
        Path lipP; lipP.addRoundedRectangle (lip, 24.0f);
        softShadow (g, lipP, 9.0f, { 0, 4 }, 0.55f);
        ColourGradient lg (Colour (0xffeae4f0), 0, lip.getY(), Colour (0xffb9aecb), 0, lip.getBottom(), false);
        lg.addColour (0.5, Colour (0xffd2c9de));
        g.setGradientFill (lg); g.fillPath (lipP);
        bevelStroke (g, lip.reduced (1.2f), 23.0f, 2.4f, 0.95f, 0.5f);
        g.setColour (Colour (0xff463c5a).withAlpha (0.85f)); g.drawRoundedRectangle (lip, 24.0f, 1.2f);
        // inner shoulder where the lip drops into the well
        const Rectangle<float> shoulder (30.0f, 54.0f, 940.0f, 474.0f);
        ColourGradient sg (Colour (0xff6d6280), 0, shoulder.getY(), Colour (0xffe9e3f0), 0, shoulder.getBottom(), false);
        g.setGradientFill (sg); g.fillRoundedRectangle (shoulder.expanded (1.5f), 16.0f);
        g.setColour (Colour (0xff1b1424)); g.fillRoundedRectangle (shoulder, 15.0f);
    }
    // ---- ribbed grips on both sides
    for (int i = 0; i < 10; ++i)
    {
        const float y = 255.0f + (float) i * 6.4f;
        for (int side = 0; side < 2; ++side)
        {
            const float x = side == 0 ? 3.0f : (float) W - 17.0f;
            g.setColour (Colour (0xff4b4160).withAlpha (0.7f)); g.fillRoundedRectangle (x, y, 14.0f, 3.0f, 1.5f);
            g.setColour (Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (x, y + 3.2f, 14.0f, 1.1f, 0.5f);
        }
    }
    // ---- lower control plate: slightly recessed panel with a machined seam
    {
        const Rectangle<float> plate (20.0f, 538.0f, (float) W - 40.0f, (float) H - 546.0f);   // same width as the screen housing above
        Path pp; pp.addRoundedRectangle (plate, 18.0f);
        ColourGradient pg (Colour (0xffcfc6dc), 0, plate.getY(), Colour (0xffbdb2cc), 0, plate.getBottom(), false);
        g.setGradientFill (pg); g.fillPath (pp);
        // inset edge (shadow on top, light on bottom)
        ColourGradient ie (Colours::black.withAlpha (0.45f), 0, plate.getY(), Colours::transparentBlack, 0, plate.getY() + 14.0f, false);
        g.setGradientFill (ie); g.fillPath (pp);
        g.setColour (Colours::white.withAlpha (0.55f)); g.drawLine (plate.getX() + 16.0f, plate.getBottom() - 0.5f, plate.getRight() - 16.0f, plate.getBottom() - 0.5f, 1.4f);
        g.setColour (Colour (0xff4b4160).withAlpha (0.55f)); g.drawRoundedRectangle (plate, 18.0f, 1.0f);
    }
    // ---- corner screws with slot, bevel and shadow
    for (auto pt : { Point<float> (17, 17), Point<float> (W - 17.0f, 17), Point<float> (29, H - 17.0f), Point<float> (W - 29.0f, H - 17.0f) })
    {
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillEllipse (pt.x - 6.0f, pt.y - 4.6f, 12.0f, 12.0f);
        ColourGradient sc (Colour (0xfff4f0f8), pt.x - 4.0f, pt.y - 5.0f, Colour (0xff7c7090), pt.x + 5.0f, pt.y + 6.0f, true);
        g.setGradientFill (sc); g.fillEllipse (pt.x - 5.5f, pt.y - 5.5f, 11.0f, 11.0f);
        g.setColour (Colour (0xff3b3249)); g.drawEllipse (pt.x - 5.5f, pt.y - 5.5f, 11.0f, 11.0f, 0.9f);
        g.setColour (Colour (0xff3b3249)); g.drawLine (pt.x - 3.4f, pt.y - 1.2f, pt.x + 3.4f, pt.y + 1.2f, 1.6f);
        g.setColour (Colours::white.withAlpha (0.6f)); g.drawLine (pt.x - 3.4f, pt.y - 0.2f, pt.x + 3.4f, pt.y + 2.2f, 0.7f);
    }
}

void NatcomContent::paintHeader (Graphics& g)
{
    const auto& P = pal();
    // logo bars
    for (int i = 0; i < 6; ++i)
    {   // vent slots cut into the case (like the original): dark deep interior, shadowed upper wall, light catching the lower lip
        const Rectangle<float> sl (44.0f + (float) i * 10.5f, 17.0f, 6.0f, 24.0f);   // centred on the NATCOM lettering, clear of the line below
        g.setColour (Colours::white.withAlpha (0.65f)); g.fillRoundedRectangle (sl.translated (0.0f, 1.2f).expanded (0.6f), 3.2f);   // lower lip light
        g.setColour (Colour (0xff6c6180).withAlpha (0.55f)); g.fillRoundedRectangle (sl.expanded (0.6f), 3.2f);                       // cut edge
        ColourGradient in (Colour (0xff050407), sl.getX(), sl.getY(), Colour (0xff3a3344), sl.getX(), sl.getBottom(), false);
        in.addColour (0.55, Colour (0xff120f16));
        g.setGradientFill (in); g.fillRoundedRectangle (sl, 3.0f);
        ColourGradient wall (Colours::black.withAlpha (0.8f), sl.getX(), sl.getY(), Colours::transparentBlack, sl.getX(), sl.getY() + 7.0f, false);
        g.setGradientFill (wall); g.fillRoundedRectangle (sl, 3.0f);                                                                    // upper wall in shadow
    }
    // wordmark
    g.setColour (Colour (0xff2c2438));
    g.setFont (caseFont (30.0f).withExtraKerningFactor (0.12f));   // the engraved case lettering (not the screen face)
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
    {   // Wear on the plastic case, modelled on the original's case: a faint mottled finish, clusters of fine curved scratches, a few short
        // dark scuffs (as if it rubbed against a wall) mostly near the edges, and tiny light chips on the rims.
        // Case areas only (screen and bezel stay clean); fixed seed so it never changes between sessions.
        Random rnd (0x5EED);
        auto onCase = [] (float x, float y) { return y < 50.0f || y > 540.0f || x < 34.0f || x > (float) W - 34.0f; };
        g.saveState();
        {   // case-only clip
            RectangleList<int> rl; rl.add (Rectangle<int> (0, 0, W, H)); rl.subtract (Rectangle<int> (34, 50, W - 68, 490)); g.reduceClipRegion (rl);
        }
        {   // 1) mottling: a smooth low-res value-noise field, scaled up
            Image mot (Image::ARGB, 100, 65, true);
            Random rm (0xB10B);
            for (int y = 0; y < 65; ++y) for (int x = 0; x < 100; ++x)
            {
                const float v = rm.nextFloat();
                mot.setPixelAt (x, y, v > 0.5f ? Colours::white.withAlpha ((v - 0.5f) * 0.10f) : Colour (0xff2c2438).withAlpha ((0.5f - v) * 0.09f));
            }
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (mot, Rectangle<float> (0.0f, 0.0f, (float) W, (float) H));
            for (int k = 0; k < 2600; ++k)
            {   // fine grain
                const float x = rnd.nextFloat() * (float) W, y = rnd.nextFloat() * (float) H;
                g.setColour ((rnd.nextBool() ? Colours::white : Colour (0xff2c2438)).withAlpha (0.035f + 0.04f * rnd.nextFloat())); g.fillRect (x, y, 0.6f, 0.6f);
            }
        }
        // 2) scratches: clusters of 2-5 nearly parallel fine curved hairlines
        for (int c = 0; c < 46; ++c)
        {
            float cx, cy; do { cx = rnd.nextFloat() * (float) W; cy = rnd.nextFloat() * (float) H; } while (! onCase (cx, cy));
            const float ang = (rnd.nextFloat() - 0.5f) * 3.1f, n = 2.0f + std::floor (rnd.nextFloat() * 4.0f);
            for (int k = 0; k < (int) n; ++k)
            {
                const float len = 3.0f + 11.0f * rnd.nextFloat(), off = (float) k * (0.7f + 1.2f * rnd.nextFloat());
                const float a2 = ang + (rnd.nextFloat() - 0.5f) * 0.25f, bend = (rnd.nextFloat() - 0.5f) * 2.2f;
                const float x0 = cx - std::sin (a2) * off + (rnd.nextFloat() - 0.5f) * 3.0f, y0 = cy + std::cos (a2) * off;
                const float x1 = x0 + std::cos (a2) * len, y1 = y0 + std::sin (a2) * len;
                Path sc; sc.startNewSubPath (x0, y0); sc.quadraticTo ((x0 + x1) * 0.5f - std::sin (a2) * bend, (y0 + y1) * 0.5f + std::cos (a2) * bend, x1, y1);
                // hairlines: faint and thin (a few slightly stronger ones, never dark strokes)
                const bool strong = rnd.nextFloat() < 0.2f;
                g.setColour (Colour (0xff4a4152).withAlpha (strong ? 0.08f + 0.05f * rnd.nextFloat() : 0.03f + 0.05f * rnd.nextFloat())); g.strokePath (sc, PathStrokeType (strong ? 0.32f : 0.2f + 0.1f * rnd.nextFloat()));
                g.setColour (Colours::white.withAlpha (0.07f + 0.07f * rnd.nextFloat())); g.strokePath (sc, PathStrokeType (0.22f), AffineTransform::translation (0.25f, 0.45f));
            }
        }
        // 3) dark scuffs: short soft smudges, mostly near the outer edges and the plate's lower lip
        for (int k = 0; k < 26; ++k)
        {
            float x, y;
            const float side = rnd.nextFloat();
            if (side < 0.35f) { x = 14.0f + rnd.nextFloat() * ((float) W - 28.0f); y = (float) H - 6.0f - rnd.nextFloat() * 22.0f; }
            else if (side < 0.55f) { x = 14.0f + rnd.nextFloat() * ((float) W - 28.0f); y = 4.0f + rnd.nextFloat() * 14.0f; }
            else if (side < 0.78f) { x = 4.0f + rnd.nextFloat() * 24.0f; y = 20.0f + rnd.nextFloat() * ((float) H - 40.0f); }
            else { x = (float) W - 28.0f + rnd.nextFloat() * 24.0f; y = 20.0f + rnd.nextFloat() * ((float) H - 40.0f); }
            const float len = 1.5f + 6.0f * rnd.nextFloat(), ang = (rnd.nextFloat() - 0.5f) * 0.9f + (side >= 0.55f ? 1.5708f : 0.0f);
            const float al = 0.04f + 0.08f * rnd.nextFloat();
            for (int s2 = 0; s2 < 3; ++s2)
            {   // soft: a few slightly offset, fainter strokes
                const float o = (float) s2 * 0.3f;
                g.setColour (Colour (0xff17121b).withAlpha (al * (s2 == 0 ? 1.0f : 0.4f)));
                g.drawLine (x + o, y + o * 0.6f, x + std::cos (ang) * len + o, y + std::sin (ang) * len + o * 0.6f, s2 == 0 ? 0.45f : 0.8f);
            }
        }
        // 4) chips on the rims: tiny lighter flecks along the case edges
        for (int k = 0; k < 70; ++k)
        {
            const bool horiz = rnd.nextBool(); float x, y;
            if (horiz) { x = 20.0f + rnd.nextFloat() * ((float) W - 40.0f); y = rnd.nextBool() ? 3.0f + rnd.nextFloat() * 3.0f : (float) H - 6.0f + rnd.nextFloat() * 3.0f; }
            else { y = 20.0f + rnd.nextFloat() * ((float) H - 40.0f); x = rnd.nextBool() ? 3.0f + rnd.nextFloat() * 3.0f : (float) W - 6.0f + rnd.nextFloat() * 3.0f; }
            g.setColour (Colours::white.withAlpha (0.20f + 0.25f * rnd.nextFloat())); g.fillEllipse (x, y, 0.8f + rnd.nextFloat() * 1.4f, 0.6f + rnd.nextFloat() * 0.8f);
        }
        g.restoreState();
    }
    // screen glass (the housing and well are drawn in paintChassis)
    g.setColour (col (P.screen)); g.fillRoundedRectangle (44, 66, 912, 455, 5);
    {   // inner shadow at the top-left of the glass and a faint reflection
        ColourGradient ish (Colours::black.withAlpha (0.55f), 44.0f, 66.0f, Colours::transparentBlack, 44.0f, 82.0f, false);
        g.setGradientFill (ish); g.fillRoundedRectangle (44, 66, 912, 455, 5);
        ColourGradient refl (Colours::white.withAlpha (0.05f), 44.0f, 66.0f, Colours::transparentWhite, 560.0f, 330.0f, false);
        g.setGradientFill (refl); g.fillRoundedRectangle (44, 66, 912, 455, 5);
    }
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
        const float tw = caseFont (11.0f).getStringWidthFloat (t) * 0.5f + 6.0f;
        g.setColour (Colour (0xff6c6180).withAlpha (0.7f));
        g.drawLine (cx - halfW, y, cx - tw, y, 0.8f); g.drawLine (cx + tw, y, cx + halfW, y, 0.8f);
        drawText (g, t, cx, y, 11.0f, ink, Justification::centred, 140.0f);
    };
    const float ks = 960.0f / 984.0f;
    rule (bx (95), 550, 82 * ks, "LINE CONTROL"); rule (bx (270), 550, 82 * ks, "DEGRADATION"); rule (bx (528), 550, 112 * ks, "CONSTELLATION"); rule (bx (780), 550, 80 * ks, "CONNECTION"); rule (bx (932), 550, 42 * ks, "MIX");
    // connection scale labels
    drawText (g, "LOST", bx (708), 628, 11.0f, ink); drawText (g, "CLEAN", bx (858), 628, 11.0f, ink, Justification::centredRight, 60.0f);
    for (int x : { 365, 450 }) { g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine (bx ((float) x), 545.0f, bx ((float) x), 636.0f, 0.8f); }
    // the CONSTELLATION / CONNECTION divider sits clear of the ORDER "64" label
    for (int x : { 190, 692 }) { g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine (bx ((float) x), 545.0f, bx ((float) x), 636.0f, 0.8f); }
    for (int x : { 872 }) { g.setColour (Colour (0xff6c6180).withAlpha (0.5f)); g.drawLine (bx ((float) x), 545.0f, bx ((float) x), 636.0f, 0.8f); }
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
    if (id == ids::freeze)  return String (roundToInt (30.0f * std::pow (33.33f, real))) + " MS";   // HOLD LINE loop length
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
                const bool spdOff = w.prm != nullptr && w.prm == P (ids::speed) && ! natcom::speedAudible (engine, indexOf (P (ids::codec)), P (ids::qamany)->getValue() > 0.5f);
                g.setColour (spdOff ? dim.withAlpha (0.45f) : accent);   // SPEED arrows greyed when the speed has no effect (still usable)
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
        // greyed when SPEED has no effect with the current engine / codec (natcom::speedAudible)
        const bool spdOn = natcom::speedAudible (engine, indexOf (P (ids::codec)), P (ids::qamany)->getValue() > 0.5f);
        drawText (g, choices::speed[si], 154.0f, 265, 19.0f, spdOn ? text : dim.withAlpha (0.55f), Justification::centred, 70.0f);
        drawText (g, "BPS", 184.0f, 268, 11.0f, spdOn ? dim : dim.withAlpha (0.45f));
        g.setColour (text.withAlpha (spdOn ? 0.6f : 0.2f)); g.drawLine (126.0f, 277.0f, 182.0f, 277.0f, 1.0f);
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
// Like the original: a filled tag over the CH1 view while bypassed ("BYPASS", view dimmed) or during a retrain ("RETRAIN")
void NatcomContent::paintScopeOverlay (Graphics& g)
{
    const auto& pl = pal();
    // BYPASS tag only on I/Q (on the original the other views simply freeze while bypassed); RETRAIN tag on every view
    const bool byp = P (ids::bypass)->getValue() > 0.5f && scopeMode != 2, rt = proc.engine.tele.state.load() == natcom::kRetrain;   // TERRAIN just freezes
    if (! byp && ! rt) return;
    const Rectangle<float> area = scopeMode == 2 ? Rectangle<float> (407, 140, 280, 196) : Rectangle<float> (407, 140, 160, 176);
    if (byp) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (area.reduced (1.0f)); }
    const String t = byp ? "BYPASS" : "RETRAIN";
    const float cy = scopeMode == 2 ? 190.0f : area.getCentreY();   // centred on the view
    const float tw = font (15.0f).getStringWidthFloat (t) + 14.0f;
    const Rectangle<float> tag (area.getCentreX() - tw * 0.5f, cy - 10.0f, tw, 20.0f);
    g.setColour (col (pl.accent)); g.fillRect (tag);
    drawText (g, t, tag.getCentreX(), tag.getCentreY() + 1.0f, 15.0f, col (pl.screen), Justification::centred, tw);
}

//==============================================================================
void NatcomContent::paintScope (Graphics& g)
{
    const auto& pl = pal();
    const Colour text = col (pl.text), dim = col (pl.dim), accent = col (pl.accent), line = col (pl.line), screen = col (pl.screen), a2 = col (pl.accent2);
    const auto& tele = proc.engine.tele;
    {   // panel title follows the tab
        static const char* titles[4] = { "CH1 CONSTELLATION", "CH1 WAVE", "CH1 TERRAIN", "CH1 SEGMENTS" };
        // wipe the static title ("CH1 CONSTELLATION", letters taller than its 9 px gap) completely, then re-draw the frame rules where the new,
        // shorter title leaves them uncovered
        const String t = titles[jlimit (0, 3, scopeMode)];
        const float x0 = 410.0f, wOld = font (12.0f).getStringWidthFloat ("CH1 CONSTELLATION") + 14.0f, wNew = font (12.0f).getStringWidthFloat (t) + 14.0f;
        g.setColour (col (pl.panel)); g.fillRect (x0, 99.0f, wOld + 2.0f, 15.0f);
        g.setColour (line); g.drawLine (x0 + wNew, 103.5f, x0 + wOld + 2.0f, 103.5f, 1.0f); g.drawLine (x0 + wNew, 106.5f, x0 + wOld + 2.0f, 106.5f, 0.6f);
        drawText (g, t, 417.0f, 106.5f, 12.0f, text);
    }
    if (scopeMode == 2) { paintTerrainPanel (g); return; }
    const Rectangle<float> box (407, 140, 160, 176);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillRect (box);
    g.setColour (line); g.drawRect (box, 1.0f);
    const auto c = box.getCentre(); const float rad = 74.0f;
    const int engine = tele.engineShown.load(), orderIdx = tele.modOrder.load();

    if (scopeMode == 0)
    {
        // Smith chart in thin grey, like the original
        const Colour grid = text.withAlpha (0.30f);
        g.saveState(); Path clip; clip.addEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2); g.reduceClipRegion (clip);
        g.setColour (grid);
        for (float rr : { 0.2f, 0.5f, 1.0f, 2.0f, 5.0f }) { const float cr = 1.0f / (1.0f + rr); g.drawEllipse (c.x + rad * rr * cr - rad * cr, c.y - rad * cr, rad * cr * 2.0f, rad * cr * 2.0f, 0.6f); }
        for (float xx : { 0.2f, 0.5f, 1.0f, 2.0f, 5.0f }) for (int sgn = -1; sgn <= 1; sgn += 2)
        { const float cr = 1.0f / xx; g.drawEllipse (c.x + rad - rad * cr, c.y + (float) sgn * rad * cr - rad * cr, rad * cr * 2, rad * cr * 2, 0.6f); }
        g.restoreState();
        g.setColour (text.withAlpha (0.45f)); g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 0.9f);
        // axes with dense ticks
        g.setColour (text.withAlpha (0.55f)); g.drawLine (c.x - rad - 4, c.y, c.x + rad + 4, c.y, 0.7f); g.drawLine (c.x, c.y - rad - 4, c.x, c.y + rad + 4, 0.7f);
        for (int i = -20; i <= 20; ++i)
        {
            const float t = (float) i * rad / 20.0f, len = (i % 5 == 0) ? 2.6f : 1.4f;
            g.drawLine (c.x + t, c.y - len, c.x + t, c.y + len, 0.6f); g.drawLine (c.x - len, c.y + t, c.x + len, c.y + t, 0.6f);
        }
        // lattice of the modem's real constellation: every point is a small dark pixel when nothing lands on it
        const int L = jmax (2, tele.latL.load()), cn = tele.latCorner.load(), kind = tele.latKind.load();
        const float sc = rad * 0.6f;
        auto latticePts = [&] (std::vector<Point<float>>& pts)
        {
            if (kind == 1) for (int k = 0; k < 8; ++k) { const float an = (float) k * MathConstants<float>::pi / 4.0f; pts.push_back ({ 0.9f * std::cos (an), 0.9f * std::sin (an) }); }
            else if (kind == 2) for (int k = 0; k < 4; ++k) { const float an = MathConstants<float>::pi * (0.25f + 0.5f * (float) k); pts.push_back ({ 0.9f * std::cos (an), 0.9f * std::sin (an) }); }
            else if (kind == 3) { pts.push_back ({ -0.7f, 0.0f }); pts.push_back ({ 0.7f, 0.0f }); }
            else for (int a2 = 0; a2 < L; ++a2) for (int b2 = 0; b2 < L; ++b2)
            {
                if (cn > 0 && (a2 < cn || a2 >= L - cn) && (b2 < cn || b2 >= L - cn)) continue;
                pts.push_back ({ (float) a2 * 2.0f / (float) (L - 1) - 1.0f, (float) b2 * 2.0f / (float) (L - 1) - 1.0f });
            }
        };
        std::vector<Point<float>> pts; latticePts (pts);
        g.setColour (accent.withAlpha (0.22f));
        for (auto& q : pts) g.fillRect (c.x + q.x * sc - 0.7f, c.y - q.y * sc - 0.7f, 1.4f, 1.4f);
        // received symbols light up with the music (nothing lights while bypassed, like the original)
        const bool bypassedIQ = P (ids::bypass)->getValue() > 0.5f;
        const int w = tele.constW.load();
        const int n = natcom::Telemetry::kConst, shown = n;
        int lastLit = -1;
        if (! bypassedIQ)
            for (int k = shown - 1; k >= 0; --k)
            {
                const int idx = (w - 1 - k + n * 2) % n;
                const float fresh = 1.0f - (float) k / (float) shown, lvl = tele.constA[idx];
                const float al = std::pow (fresh, 0.7f) * lvl;
                if (al < 0.03f) continue;
                const float px = c.x + tele.constI[idx] * sc, py = c.y - tele.constQ[idx] * sc;
                g.setColour (accent.withAlpha (0.30f * al)); g.fillRect (px - 2.0f, py - 2.0f, 4.0f, 4.0f);
                g.setColour (accent.brighter (0.4f + 0.4f * fresh).withAlpha (jmin (1.0f, 0.25f + al))); g.fillRect (px - 1.0f, py - 1.0f, 2.0f, 2.0f);
                if (k < 4 && lastLit < 0) lastLit = idx;
            }
        if (lastLit >= 0)
        {   // MKR1 follows the latest lit symbol
            const float px = c.x + tele.constI[lastLit] * sc, py = c.y - tele.constQ[lastLit] * sc;
            g.setColour (text); Path tri; tri.addTriangle (px - 3.5f, py - 9.0f, px + 3.5f, py - 9.0f, px, py - 3.5f); g.fillPath (tri);
            drawText (g, "1", px + 6.0f, py - 7.0f, 8.5f, text);
        }
    }
    else if (scopeMode == 1)
    {
        g.setColour (line.withAlpha (0.6f)); g.drawLine (box.getX(), c.y, box.getRight(), c.y, 0.7f);
        Path p; const int n = natcom::Telemetry::kWave; const int w = frozenViews ? fWaveW : tele.waveW.load();
        const float* wv = frozenViews ? fWave.data() : tele.wave;
        for (int i = 0; i < 160; ++i)
        {
            const int idx = (w - 1 - (159 - i) * 4 + n * 4) % n;
            const float y = c.y - jlimit (-1.0f, 1.0f, wv[idx] * 2.2f) * 80.0f;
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
        const int n = natcom::Telemetry::kSeg; const int w = frozenViews ? fSegW : tele.segW.load();
        const uint8_t* sg = frozenViews ? fSeg.data() : tele.seg; const uint8_t* sl = frozenViews ? fSegLvl.data() : tele.segLvl;
        float mean = 0.0f; int cnt = 0;   // average packet level over the shown window: colours are relative to it, so the view moves with the music
        for (int i = 0; i < n; ++i) if (sg[i] == 0 && sl[i] > 0) { mean += (float) sl[i]; ++cnt; }   // empty history ignored
        mean = cnt > 0 ? mean / (float) cnt : 128.0f;
        for (int i = 0; i < n; ++i)
        {
            const int idx = (w + i) % n; const int s = sg[idx];
            const int row = i / 16, colIdx = i % 16;
            const Rectangle<float> r (box.getX() + 6.0f + (float) colIdx * 9.4f, box.getY() + 10.0f + (float) row * 26.0f, 8.0f, 22.0f);
            if (s == 0 && sl[idx] > 0)
            {   // quieter than usual -> secondary colour, usual -> accent, louder (hits, transients) -> towards white with a glow
                const float relDb = ((float) sl[idx] - mean) * (60.0f / 255.0f);
                const float t = jlimit (0.0f, 1.0f, (relDb + 8.0f) / 10.0f), hot = jlimit (0.0f, 1.0f, (relDb - 2.0f) / 6.0f);
                const Colour cc = col (pl.accent2).withAlpha (0.45f).interpolatedWith (accent, t).interpolatedWith (Colours::white, hot * 0.8f);
                if (hot > 0.05f) { g.setColour (accent.withAlpha (0.35f * hot)); g.fillRect (r.expanded (1.5f)); }
                g.setColour (cc); g.fillRect (r);
            }
            else { g.setColour (s == 1 ? col (pl.warn) : (s == 2 ? Colour (0xffe0364d) : col (pl.line).withAlpha (0.35f))); g.fillRect (r); }   // ERR / LOST / IDLE (or not yet filled)
        }
        drawText (g, "OK", box.getX() + 8, box.getBottom() - 10, 9.0f, accent); drawText (g, "ERR", box.getX() + 36, box.getBottom() - 10, 9.0f, col (pl.warn)); drawText (g, "LOST", box.getX() + 70, box.getBottom() - 10, 9.0f, Colour (0xffe0364d)); drawText (g, "IDLE", box.getX() + 106, box.getBottom() - 10, 9.0f, col (pl.dim));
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
    String bs = ber < 1.0e-7f ? String ("<1E-7") : String::formatted ("%.1fE%d", ber / std::pow (10.0, std::floor (std::log10 (ber))), (int) std::floor (std::log10 (ber)));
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
    const float connV = realOf (P (ids::connection));
    const bool bypassedM = P (ids::bypass)->getValue() > 0.5f;   // bypassed: BYPASS; clean line: CLEAN
    // status from the shown BER, like the original (its videos: BAD LINE -> DEGRADED -> NOISY -> GOOD -> CLEAN as the BER readout recovers)
    const float berQ = tele.ber.load();
    const int lvl = berQ >= 1.0e-3f ? 4 : berQ >= 3.0e-5f ? 3 : berQ >= 5.0e-6f ? 2 : berQ >= 1.0e-7f ? 1 : 0;
    static const char* lvlName[5] = { "CLEAN", "GOOD", "NOISY", "DEGRADED", "BAD LINE" };
    const String q = bypassedM ? "BYPASS" : state == natcom::kLost ? "NO CARRIER" : state == natcom::kRetrain ? "TRAINING" : lvlName[lvl];
    const Colour qc = bypassedM ? accent : (state != natcom::kOnline || lvl >= 3) ? warn : lvl == 2 ? warn.interpolatedWith (accent, 0.5f) : accent;
    { const float tw = font (12.0f).getStringWidthFloat (q) + 12.0f; g.setColour (col (pl.panel)); g.fillRect (384.0f - tw, 303.0f, tw, 9.0f); }
    drawText (g, q, 380, 312, 12.0f, qc, Justification::centredRight, 140.0f);

    if (state == natcom::kRetrain)
    {   // like the original: the RETRAIN key becomes a small red progress box "RETRAIN.. nn%"
        const Rectangle<float> rb (297, 322, 88, 20); const Colour red (0xffe0364d);
        const float prog = jlimit (0.0f, 1.0f, tele.retrainProgress.load());
        g.setColour (col (pl.panel)); g.fillRect (rb.expanded (1.0f));
        g.setColour (red); g.drawRect (rb, 1.0f);
        drawText (g, "RETRAIN..", rb.getX() + 5.0f, rb.getY() + 7.5f, 9.0f, text.withAlpha (0.8f), Justification::centredLeft, 60.0f);
        drawText (g, String (roundToInt (prog * 100.0f)) + "%", rb.getRight() - 5.0f, rb.getY() + 7.5f, 9.0f, text.withAlpha (0.8f), Justification::centredRight, 30.0f);
        for (int k = 0; k < 13; ++k) { g.setColour ((float) k / 13.0f < prog ? text.withAlpha (0.85f) : col (pl.line).withAlpha (0.5f)); g.fillRect (rb.getX() + 5.0f + (float) k * 6.0f, rb.getY() + 14.0f, 4.0f, 1.6f); }
    }

    // LEDs, driven like a real modem front panel (as on the original):
    //  bypassed: AA + EC on, MR blinking slowly; online: AA CD OH EC MR steady, RD / SD / TR flickering with the data, HS on at 9600 bit/s and up;
    //  retraining: CD off, RD / SD racing; carrier lost: only OH and AA
    const char* names[] = { "HS", "AA", "CD", "OH", "RD", "SD", "TR", "EC", "MR" };
    {
        const bool byp = P (ids::bypass)->getValue() > 0.5f;
        const int eng = indexOf (P (ids::engine));
        const float bps = eng <= natcom::kV90 ? natcom::nearestValidSpeed (eng, choices::speedValues[indexOf (P (ids::speed))]) : 0.0f;
        const float lvl = jlimit (0.0f, 1.0f, (tele.outDb.load() + 50.0f) / 40.0f);   // data activity follows the signal
        auto flick = [&] (int salt, float rate) { uint32_t h = (uint32_t) (frame * 2654435761u) ^ (uint32_t) (salt * 40503u); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (float) (h & 1023u) / 1023.0f < rate; };
        bool on[9] {};
        if (byp) { on[1] = true; on[7] = true; on[8] = (frame / 15) % 2 == 0; }
        else if (state == natcom::kRetrain) { on[1] = on[3] = on[7] = on[8] = true; on[4] = flick (4, 0.7f); on[5] = flick (5, 0.7f); on[6] = true; }
        else if (state == natcom::kLost) { on[1] = on[3] = true; }
        else
        {
            on[0] = bps >= 9600.0f; on[1] = on[2] = on[3] = on[7] = on[8] = true;
            on[4] = flick (4, 0.25f + 0.6f * lvl); on[5] = flick (5, 0.2f + 0.6f * lvl); on[6] = flick (6, 0.15f + 0.5f * lvl);
        }
        for (int i = 0; i < 9; ++i)
        {   // small light lamps: grey dot when off, bright dot with a soft halo when on
            const float cx = 68.0f + (float) i * 26.0f, cy = 331.0f;
            if (on[i])
            {
                g.setColour (accent.withAlpha (0.18f)); g.fillEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
                g.setColour (accent.brighter (0.6f)); g.fillEllipse (cx - 2.2f, cy - 2.2f, 4.4f, 4.4f);
            }
            else { g.setColour (dim.withAlpha (0.35f)); g.fillEllipse (cx - 2.0f, cy - 2.0f, 4.0f, 4.0f); }
            drawText (g, names[i], cx, 346, 10.5f, dim, Justification::centred, 24.0f);
        }
    }

    // terminal (last 5 lines; "TRAINING|nn" draws a progress bar)
    {
        // like the original: the line being typed shows letter by letter with a blinking block cursor at the end of the last line;
        // while bypassed the statistics row is hidden and the terminal gets one more line
        const bool bypassedT = P (ids::bypass)->getValue() > 0.5f;
        std::vector<String> shown (term.begin(), term.end());
        if (pendingLine.isNotEmpty()) shown.push_back (pendingLine.substring (0, jmin (termTyping, pendingLine.length())));
        const int maxLines = bypassedT ? 5 : 4, from = jmax (0, (int) shown.size() - maxLines);
        for (int i = from; i < (int) shown.size(); ++i)
        {
            const float y = 364.0f + (float) (i - from) * 15.5f;
            const bool last = i == (int) shown.size() - 1;
            const Colour c = last ? text : text.withAlpha (0.6f);
            const String& line = shown[(size_t) i];
            if (last && (frame / 8) % 2 == 0 && ! line.startsWith ("TRAINING|"))
            {   // block cursor right after the text
                const float tw = font (14.0f).getStringWidthFloat (line);
                g.setColour (text); g.fillRect (59.0f + tw + 2.0f, y - 6.0f, 8.0f, 12.0f);
            }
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
    if (P (ids::bypass)->getValue() < 0.5f)
    {   // live line statistics, always the last terminal row: SNR, BER, clock slips and symbol rate (hidden while bypassed, like the original)
        const float ber = tele.ber.load();
        String bs = ber < 1.0e-7f ? String ("<1E-7") : "1E-" + String (jlimit (1, 7, (int) std::lround (-std::log10 (ber))));
        drawText (g, "SNR " + String (tele.snr.load(), 1) + " BER " + bs + " SLIP " + String ((int) tele.slips.load()) + " " + String (roundToInt (tele.baud.load())) + "BD", 59, 364.0f + 4.0f * 15.5f + 3.0f, 11.0f, text.withAlpha (0.8f), Justification::centredLeft, 330.0f);
    }
    // status bar (replaced by the hint of a hovered hardware button, like the original)
    const Rectangle<float> bar (59, 446, 325, 17);
    if (hoverW != nullptr && hoverW->kind == Kind::HwButton && !hoverW->cell && hoverW->prm != nullptr)
    {
        const auto tp = tips::tipFor (hoverW->prm->paramID, 0);
        g.setColour (Colours::black.withAlpha (0.85f)); g.fillRect (bar);
        g.setColour (col (pl.line)); g.drawRect (bar, 1.0f);
        // short one-liners for the status bar (the full text stays in the tooltip)
        const auto& id = hoverW->prm->paramID;
        String hint = id == ids::hold ? String ("LOOPS THE LAST MOMENT OF THE LINE")
                    : id == ids::drop ? String ("CUTS THE CONNECTION")
                    : tp.body.upToFirstOccurrenceOf (". ", false, false).upToFirstOccurrenceOf (".", false, false);
        drawText (g, tp.title, 64, 454.5f, 11.0f, dim, Justification::centredLeft, 90.0f);
        const float hx = 64.0f + 7.0f * (float) tp.title.length() + 10.0f, avail = bar.getRight() - 4.0f - hx;
        float fs = 11.0f; while (fs > 8.5f && font (fs).getStringWidthFloat (hint) > avail) fs -= 0.5f;   // never spill out of the bar
        g.saveState(); g.reduceClipRegion (bar.toNearestInt());
        drawText (g, hint, hx, 454.5f, fs, col (pl.accent2), Justification::centredLeft, avail);
        g.restoreState();
        return;
    }
    g.setColour (accent); g.fillRect (bar);
    const int si = indexOf (P (ids::speed));
    const uint32_t secs = tele.onlineSeconds.load();
    const bool bypassed = P (ids::bypass)->getValue() > 0.5f;
    String st = bypassed ? "BYPASS" : (state == natcom::kOnline ? "ONLINE" : (state == natcom::kRetrain ? "RETRAIN" : "NO CARRIER"));
    String tm = bypassed ? String() : String::formatted ("%02d:%02d:%02d", (int) (secs / 3600), (int) ((secs / 60) % 60), (int) (secs % 60));   // the original drops the clock while bypassed
    const int eng = indexOf (P (ids::engine));
    const String spd = eng <= natcom::kV90 ? String (roundToInt (natcom::nearestValidSpeed (eng, choices::speedValues[si]))) : choices::speed[si];
    drawText (g, "ANSI|" + spd + " N81|FDX|" + st + (tm.isEmpty() ? String() : " " + tm), 64, 454.5f, 11.0f, screen, Justification::centredLeft, 320.0f);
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
    if (P (ids::hold)->getValue() > 0.5f) drawText (g, "FREEZE", 706, 436, 10.5f, col (pal().accent));   // FREEZE sets the HOLD LINE loop: lit while HOLD LINE is in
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
// static (non-rotating) part of a potentiometer: black skirt, knurled grip ring and brushed-metal cap. Cached per radius.
static Image makeKnobBody (float rad)
{
    const float sc = 4.0f, pad = 8.0f;
    const int px = (int) ((rad + pad) * 2.0f * sc);
    Image img (Image::ARGB, px, px, true);
    Graphics g (img);
    g.addTransform (AffineTransform::scale (sc).translated (0, 0));
    const Point<float> c (rad + pad, rad + pad);
    // contact shadow
    g.setColour (Colours::black.withAlpha (0.28f)); g.fillEllipse (c.x - rad - 1.0f, c.y - rad + 2.4f, rad * 2.0f + 2.0f, rad * 2.0f + 2.0f);
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillEllipse (c.x - rad, c.y - rad + 1.6f, rad * 2.0f, rad * 2.0f);
    // skirt
    {
        ColourGradient sk (Colour (0xff4a4650), c.x - rad * 0.6f, c.y - rad, Colour (0xff060508), c.x + rad * 0.5f, c.y + rad, false);
        g.setGradientFill (sk); g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
    }
    // knurled ring
    const int teeth = jmax (28, (int) (rad * 2.1f));
    for (int i = 0; i < teeth; ++i)
    {
        const float a0 = (float) i / (float) teeth * MathConstants<float>::twoPi, a1 = a0 + MathConstants<float>::twoPi / (float) teeth * 0.62f;
        const float r0 = rad * 0.80f, r1 = rad * 0.97f;
        Path t; t.addQuadrilateral (c.x + std::sin (a0) * r0, c.y - std::cos (a0) * r0, c.x + std::sin (a0) * r1, c.y - std::cos (a0) * r1,
                                    c.x + std::sin (a1) * r1, c.y - std::cos (a1) * r1, c.x + std::sin (a1) * r0, c.y - std::cos (a1) * r0);
        const float light = 0.5f + 0.5f * std::sin (a0 + 0.9f);          // lit from the upper left
        g.setColour (Colour::fromFloatRGBA (0.20f + 0.55f * light, 0.19f + 0.55f * light, 0.22f + 0.55f * light, 1.0f));
        g.fillPath (t);
    }
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawEllipse (c.x - rad * 0.79f, c.y - rad * 0.79f, rad * 1.58f, rad * 1.58f, 0.9f);
    // brushed-metal cap: anisotropic wedges (two opposite highlights, like a spun aluminium disc)
    const float cap = rad * 0.74f; const int wedges = 140;
    for (int i = 0; i < wedges; ++i)
    {
        const float a0 = (float) i / (float) wedges * MathConstants<float>::twoPi, a1 = a0 + MathConstants<float>::twoPi / (float) wedges + 0.012f;
        Path w; w.startNewSubPath (c.x, c.y); w.lineTo (c.x + std::sin (a0) * cap, c.y - std::cos (a0) * cap); w.lineTo (c.x + std::sin (a1) * cap, c.y - std::cos (a1) * cap); w.closeSubPath();
        const float v = 0.60f + 0.30f * std::pow (std::max (0.0f, std::cos (2.0f * (a0 - 0.8f))), 1.6f) + 0.07f * std::sin (a0 * 7.0f);
        g.setColour (Colour::fromFloatRGBA (v, v, v * 1.03f, 1.0f)); g.fillPath (w);
    }
    // dome shading
    { ColourGradient dome (Colours::white.withAlpha (0.35f), c.x - cap * 0.45f, c.y - cap * 0.55f, Colours::black.withAlpha (0.28f), c.x + cap * 0.7f, c.y + cap * 0.8f, true);
      g.setGradientFill (dome); g.fillEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f); }
    g.setColour (Colours::black.withAlpha (0.75f)); g.drawEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f, 0.9f);
    g.setColour (Colours::white.withAlpha (0.55f)); g.drawEllipse (c.x - cap + 0.8f, c.y - cap + 0.8f, cap * 2.0f - 1.6f, cap * 2.0f - 1.6f, 0.6f);
    return img;
}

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
        const float r0 = rad + 5.0f;
        g.setColour (ink.withAlpha (0.9f)); g.fillEllipse (c.x + std::sin (a) * r0 - 1.1f, c.y - std::cos (a) * r0 - 1.1f, 2.2f, 2.2f);
    }
    // cached metal body
    static std::map<int, Image> cache;
    const int key = (int) std::lround (rad * 10.0f);
    auto it = cache.find (key);
    if (it == cache.end()) it = cache.emplace (key, makeKnobBody (rad)).first;
    {   // soft shadow cast down onto the plate (like the original)
        ColourGradient sh (Colours::black.withAlpha (0.42f), c.x, c.y + 9.0f, Colours::transparentBlack, c.x, c.y + 9.0f + rad + 12.0f, true);
        g.setGradientFill (sh); g.fillEllipse (c.x - rad - 12.0f, c.y + 9.0f - rad - 12.0f, (rad + 12.0f) * 2.0f, (rad + 12.0f) * 2.0f);
    }
    const float pad = 8.0f;
    g.drawImage (it->second, Rectangle<float> (c.x - rad - pad, c.y - rad - pad, (rad + pad) * 2.0f, (rad + pad) * 2.0f));
    // pointer (engraved dark line with a light edge)
    const float a = a0 + v * (a1 - a0);
    const float cap = rad * 0.74f;
    const Point<float> p0 (c.x + std::sin (a) * cap * 0.22f, c.y - std::cos (a) * cap * 0.22f), p1 (c.x + std::sin (a) * cap * 0.94f, c.y - std::cos (a) * cap * 0.94f);
    g.setColour (Colours::white.withAlpha (0.55f)); g.drawLine (p0.x + 0.5f, p0.y + 0.6f, p1.x + 0.5f, p1.y + 0.6f, 2.0f);
    g.setColour (Colour (0xff17121f)); g.drawLine (p0.x, p0.y, p1.x, p1.y, 2.0f);
    // labels
    drawText (g, w.label, c.x, w.stepped ? 630.0f : c.y - rad - 12.5f, 11.0f, ink, Justification::centred, 90.0f);   // ORDER sits on the same baseline as the other legends
    if (w.stepped)
    {
        static const char* lab[] = { "4", "8PSK", "16", "32X", "64", "256" };
        const auto idx = indexOf (w.prm);
        for (int i = 0; i < 6; ++i)
        {
            const float f = (float) i / 5.0f; const float aa = a0 + f * (a1 - a0);
            const float lr = rad + 14.0f;
            const float lx = c.x + std::sin (aa) * lr - (i == 1 ? 8.0f : 0.0f) + (i == 4 ? 4.0f : 0.0f), ly = c.y - std::cos (aa) * lr + 1.0f;
            drawText (g, lab[i], lx, ly, 9.0f, i == idx ? Colour (0xff1d1728) : ink.withAlpha (0.75f), Justification::centred, 30.0f);
            if (i == idx) { g.setColour (col (pl.accent2).withAlpha (0.35f)); g.fillEllipse (c.x + std::sin (aa) * (rad + 6.5f) - 4.0f, c.y - std::cos (aa) * (rad + 6.5f) - 4.0f, 8.0f, 8.0f); g.setColour (col (pl.accent2)); g.fillEllipse (c.x + std::sin (aa) * (rad + 6.5f) - 2.2f, c.y - std::cos (aa) * (rad + 6.5f) - 2.2f, 4.4f, 4.4f); }
        }
    }
    else
    {
        drawText (g, w.minLabel, c.x - rad - 2.0f, 630.0f, 10.5f, ink, Justification::centredLeft, 40.0f);   // one baseline for every knob legend
        drawText (g, w.maxLabel, c.x + rad + 2.0f, 630.0f, 10.5f, ink, Justification::centredRight, 40.0f);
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
            const auto r = w.r;
            { Path fp; fp.addRoundedRectangle (r.translated (0.0f, 4.0f).expanded (1.5f), 7.0f); softShadow (g, fp, 12.0f, { 0, 8 }, 0.35f); }   // soft diffuse shadow falling below

            // no pit around the key: just a thin dark housing edge and a contact shadow on the plate, so a released key clearly stands proud
            if (!on) { g.setColour (Colours::black.withAlpha (0.30f)); g.fillRoundedRectangle (r.translated (0.0f, 8.5f).expanded (0.5f, 0.0f), 7.0f); }
            g.setColour (Colours::black.withAlpha (on ? 0.55f : 0.35f)); g.fillRoundedRectangle (r.translated (0.0f, on ? 2.0f : 4.0f).expanded (1.5f), 7.0f);
            // the key: side wall (thickness) + top face; pressed keys sink
            // released = standing proud (thick visible wall, top raised); pressed = sunk flush into the well
            const float depth = on ? 0.8f : 7.0f;
            const Rectangle<float> top = r.translated (0.0f, on ? 3.5f : -3.5f).reduced (1.0f, 0.0f);
            const Rectangle<float> wall = top.translated (0.0f, depth);
            
            ColourGradient wallG (Colour (0xff8f879d), wall.getX(), wall.getY(), Colour (0xff5d556f), wall.getX(), wall.getBottom(), false);
            g.setGradientFill (wallG); g.fillRoundedRectangle (wall, 6.0f);
            g.setColour (Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (wall, 6.0f, 1.0f);
            ColourGradient topG (on ? Colour (0xffdad5e0) : Colour (0xfff4f1f6), top.getX(), top.getY(), on ? Colour (0xffb7b0c4) : Colour (0xffc9c2d3), top.getX(), top.getBottom(), false);
            g.setGradientFill (topG); g.fillRoundedRectangle (top, 6.0f);
            // keycap dish: soft concave centre and rim light
            ColourGradient dish (Colours::white.withAlpha (0.20f), top.getCentreX() - 6.0f, top.getY() + 6.0f, Colours::black.withAlpha (0.10f), top.getCentreX() + 8.0f, top.getBottom(), true);
            g.setGradientFill (dish); g.fillRoundedRectangle (top.reduced (4.0f), 4.0f);
            bevelStroke (g, top.reduced (0.8f), 5.5f, 1.6f, 0.9f, 0.35f);
            g.setColour (Colour (0xff2a2434)); g.drawRoundedRectangle (top, 6.0f, 1.0f);
            // LED
            const auto led = Rectangle<float> (top.getRight() - 11.0f, top.getY() + 5.0f, 6.0f, 6.0f);
            g.setColour (on ? col (pl.accent) : Colour (0xff3b3249)); g.fillRect (led);
            if (on) { g.setColour (col (pl.accent).withAlpha (0.4f)); g.fillRect (led.expanded (2.5f)); }
            g.setColour (Colours::black.withAlpha (0.55f)); g.drawRect (led, 0.8f);
            // legend
            if (w.label.contains ("\n"))
            {
                auto parts = StringArray::fromTokens (w.label, "\n", "");
                drawText (g, parts[0], top.getCentreX (), top.getBottom () - 20.0f, 10.5f, ink, Justification::centred, 60.0f);
                drawText (g, parts[1], top.getCentreX (), top.getBottom () - 9.0f, 10.5f, ink, Justification::centred, 60.0f);
            }
            else drawText (g, w.label, top.getCentreX (), top.getBottom () - 12.0f, 10.5f, ink, Justification::centred, 60.0f);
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
            // LED ladder, like the original: a black rounded bezel holding 10 square pastel lamps (2 red, 3 amber, 5 green) with a soft glow when lit
            const float v = w.prm->getValue();
            const Colour segc[] = { Colour (0xfff4a8a4), Colour (0xfff4a8a4), Colour (0xfff5cba0), Colour (0xfff5cba0), Colour (0xfff5cba0),
                                    Colour (0xffcdefbc), Colour (0xffcdefbc), Colour (0xffcdefbc), Colour (0xffcdefbc), Colour (0xffcdefbc) };
            const float fx = bxr (706, 150) - 706.0f;   // the fader group moved with the plate
            const Rectangle<float> bez (706.0f + fx, 566.0f, 146.0f, 21.0f);
            softShadow (g, [&] { Path p; p.addRoundedRectangle (bez, 6.0f); return p; }(), 5.0f, { 0, 2 }, 0.30f);
            g.setColour (Colour (0xff0d0b10)); g.fillRoundedRectangle (bez, 6.0f);
            g.setColour (Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (bez.translated (0.0f, 0.8f), 6.0f, 0.8f);   // lower rim catching light
            for (int i = 0; i < 10; ++i)
            {
                const bool lit = v >= ((float) i + 0.5f) / 10.0f;
                const Rectangle<float> cell (709.5f + fx + (float) i * 14.0f, 569.5f, 12.0f, 14.0f);
                if (lit)
                {
                    g.setColour (segc[i].withAlpha (0.35f)); g.fillRoundedRectangle (cell.expanded (1.2f), 2.0f);   // glow
                    ColourGradient lamp (segc[i].brighter (0.15f), cell.getCentreX(), cell.getY(), segc[i].darker (0.08f), cell.getCentreX(), cell.getBottom(), false);
                    g.setGradientFill (lamp); g.fillRoundedRectangle (cell, 1.5f);
                    g.setColour (Colours::white.withAlpha (0.25f)); g.fillRoundedRectangle (cell.withHeight (3.0f).reduced (1.5f, 0.0f).translated (0.0f, 1.2f), 1.0f);
                }
                else { g.setColour (segc[i].withMultipliedBrightness (0.22f).withMultipliedSaturation (0.8f)); g.fillRoundedRectangle (cell, 1.5f); }
            }
            // track + cap
            g.setColour (Colour (0xff231c30)); g.fillRoundedRectangle (710.0f + fx, 594.0f, 142.0f, 7.0f, 3.0f);
            g.setColour (Colour (0xff6c6180)); g.drawRoundedRectangle (710.0f + fx, 594.0f, 142.0f, 7.0f, 3.0f, 1.0f);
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
    g.saveState(); g.reduceClipRegion (Rectangle<int> (408, 154, 278, 80));   // ridges never leave the terrain window
    const float sig = jlimit (0.0f, 1.0f, (outShown + 48.0f) / 48.0f);
    drawText (g, "[SIGNAL..] [" + String (roundToInt (sig * 100.0f)) + "%]", 683, 147, 10.0f, text, Justification::centredRight, 140.0f);
    // terrain: a waterfall in perspective. Rows arrive at the front and recede continuously towards the back (sub-row motion between two
    // updates); every row keeps its own dot pattern. Colour follows the level: loud crests in the accent colour, middle orange, quiet red.
    const int rows = (int) terrain.size();
    const float sub = frozenViews ? 0.0f : (float) (frame % 2) * 0.5f;     // progress towards the next row (rows arrive every 2 frames); still while bypassed
    auto hash01 = [] (uint32_t v) { v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; v ^= v >> 16; return (float) (v & 0xffffff) / 16777216.0f; };
    const Colour cLoud = accent, cMid = warn, cLow (0xffe0364d);
    auto levelColour = [&] (float v) { return v > 0.5f ? cMid.interpolatedWith (cLoud, jlimit (0.0f, 1.0f, (v - 0.5f) / 0.35f)) : cLow.interpolatedWith (cMid, jlimit (0.0f, 1.0f, (v - 0.15f) / 0.35f)); };
    for (int r = 0; r < rows; ++r)
    {
        const auto& row = terrain[(size_t) r]; const uint32_t id = terrainId[(size_t) r];
        const float depth = jlimit (0.0f, 1.0f, ((float) (rows - 1 - r) + sub) / 23.0f);   // 0 = newest (front), 1 = oldest (back)
        const float y0 = 228.0f - depth * 46.0f, inset = depth * 34.0f, scale = 1.0f - 0.5f * depth;
        const int hang = depth < 0.3f ? 3 : 1;   // only the front rows drop dots towards the floor; the back shows the crest lines
        const float alpha = 1.0f - 0.75f * depth;
        for (int c = 0; c < 94; ++c)
        {
            const float fb = (float) c * 47.0f / 93.0f; const int b0 = (int) fb, b1 = jmin (47, b0 + 1);
            const float amp = natcom::lerpf (row[(size_t) b0], row[(size_t) b1], fb - (float) b0);
            const float x = 414.0f + inset + (float) c * ((266.0f - inset * 2.0f) / 93.0f);
            for (int k = 0; k < hang; ++k)
            {
                const uint32_t h = id * 7919u + (uint32_t) c * 104729u + (uint32_t) k * 1299709u;
                const float u = k == 0 ? 1.0f : 0.2f + 0.75f * hash01 (h);       // dots hang from the crest down towards the floor
                const float v = amp * u;
                if (v < 0.04f || (k > 0 && hash01 (h + 3u) > 0.45f)) continue;
                const float y = y0 - v * 44.0f * scale + (hash01 (h + 5u) - 0.5f) * 1.5f;
                g.setColour (levelColour (v).withAlpha (alpha * (0.5f + 0.5f * jlimit (0.0f, 1.0f, v * 1.6f))));
                g.fillRect (x + (hash01 (h + 9u) - 0.5f) * 1.2f, y, 1.6f, 1.6f);
            }
        }
    }
    g.restoreState();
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
    const Colour hot (0xffe5384f);   // every bar uses the same colour; NOISE turns red once it gets high
    const M ms[5] = { { "SIGNAL", sig, accent }, { "LOSS", loss, accent }, { "NOISE", noiseV, noiseV > 0.5f ? hot : accent }, { "JITTER", jit, accent }, { "DRIFT", drift, accent } };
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
    // like the original: picking a data modem connects at its top speed (BELL103 4800, V.22BIS 2400, V.32BIS 14400, V.34 33600, V.90 53333)
    if (indexOf (P (ids::engine)) <= natcom::kV90) best = valid.back();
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
            // programs named "CATEGORY: NAME" go into one sub-menu per category (DRUMS, VOCALS ... CLASSIC)
            PopupMenu m; const int n = proc.getNumPrograms();
            StringArray cats; std::vector<PopupMenu> subs;
            for (int i = 0; i < n; ++i)
            {
                const String name = proc.getProgramName (i);
                if (! name.contains (": ")) { m.addItem (i + 1, name, true, i == proc.getCurrentProgram()); continue; }
                const String cat = name.upToFirstOccurrenceOf (": ", false, false), item = name.fromFirstOccurrenceOf (": ", false, false);
                int ci = cats.indexOf (cat); if (ci < 0) { cats.add (cat); subs.emplace_back(); ci = cats.size() - 1; }
                subs[(size_t) ci].addItem (i + 1, item, true, i == proc.getCurrentProgram());
            }
            m.addSeparator();
            const int classic = cats.indexOf ("CLASSIC");   // CLASSIC first, then DRUMS, VOCALS ...
            if (classic >= 0) m.addSubMenu (cats[classic], subs[(size_t) classic]);
            for (int c = 0; c < cats.size(); ++c) if (c != classic) m.addSubMenu (cats[c], subs[(size_t) c]);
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
            if (w->prm->paramID == ids::order || w->prm->paramID == ids::snap || w->prm->paramID == ids::baud || w->prm->paramID == ids::rotate) touchOrder();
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
    if (byp != lastBypass) { logLine (byp ? "ATH BYPASS ON" : "ATA BYPASS OFF"); lastBypass = byp; }
    if (hold != lastHold) { logLine (hold ? "HOLD LINE ON" : "HOLD LINE OFF"); lastHold = hold; }
    if (drop != lastDrop) { logLine (drop ? "DROP ON" : "DROP OFF"); lastDrop = drop; }
    if (state != lastState)
    {
        if (state == natcom::kLost) logLine ("NO CARRIER");
        else if (state == natcom::kRetrain) { logLine ("ATO RETRAIN"); logLine ("RETRAIN REQUESTED"); logLine ("TRAINING|0"); crtFrames = 22; }
        else { pendingLine = connectLine; pendingAfter = "AT+CODEC=" + codecName; termTyping = 0; }
        lastState = state;
    }
    else if (engine != lastEngine || sp != lastSpeed)
    {
        // like the original: "AT+MS=V34  OK" / "NEGOTIATING..." / "CONNECT 33600/V.34 LAPM" (typed) / "AT+CODEC=..."
        static const char* ms[natcom::kNumEngines] = { "B103", "V22B", "V32B", "V34", "V90", "FAX", "TAPE", "DISC", "STRM", "CELL", "RADIO", "DIRECT", "QAM" };
        logLine ("AT+MS=" + String (ms[jlimit (0, natcom::kNumEngines - 1, engine)]) + "  OK"); logLine ("NEGOTIATING...");
        pendingLine = connectLine; pendingAfter = "AT+CODEC=" + codecName; termTyping = 0;
        lastEngine = engine; lastSpeed = sp; lastCodecLine = codecName;
    }
    else if (codecName != lastCodecLine) { logLine ("AT+CODEC=" + codecName); lastCodecLine = codecName; }
    if (state == natcom::kRetrain)
        for (int i = (int) term.size() - 1; i >= 0; --i)
            if (term[(size_t) i].startsWith ("TRAINING|")) { term[(size_t) i] = "TRAINING|" + String (roundToInt (tele.retrainProgress.load() * 100.0f)); break; }
    if (pendingLine.isNotEmpty() && frame % 2 == 0)
    {
        termTyping += 3;
        if (termTyping >= pendingLine.length()) { logLine (pendingLine); pendingLine = {}; if (pendingAfter.isNotEmpty()) { logLine (pendingAfter); pendingAfter = {}; } }
    }

    {   // BYPASS freezes WAVE / SEGMENTS / TERRAIN / LINE STREAM (like the original)
        const bool bp = P (ids::bypass)->getValue() > 0.5f;
        if (bp && ! frozenViews)
        {
            for (int i = 0; i < natcom::Telemetry::kWave; ++i) fWave[(size_t) i] = tele.wave[i];
            for (int i = 0; i < natcom::Telemetry::kSeg; ++i) { fSeg[(size_t) i] = tele.seg[i]; fSegLvl[(size_t) i] = tele.segLvl[i]; }
            fWaveW = tele.waveW.load(); fSegW = tele.segW.load();
        }
        frozenViews = bp;
    }
    // line histories for the TERRAIN view
    if (frame % 3 == 0 && ! frozenViews)
    {
        const float snr = tele.snr.load(), ber = tele.ber.load();
        hSnr.push_back (jlimit (0.0f, 1.0f, snr / 60.0f));
        hBer.push_back (ber < 1.0e-9f ? 0.0f : jlimit (0.0f, 1.0f, (std::log10 (ber) + 7.0f) / 7.0f));
        hLoss.push_back (state != natcom::kOnline ? 1.0f : (tele.stallFlash.load() > 0 ? 0.5f : 0.0f));
        for (auto* h : { &hSnr, &hBer, &hLoss }) while (h->size() > 120) h->erase (h->begin());
    }
    // terrain rows come from the engine's 48-band spectrum
    // a new row every 2 frames (15 rows/s); each row keeps its own id so its dots travel with it as it recedes.
    // Level scale follows the music: the loudest band of the last seconds sits near the top, 60 dB of range below it
    {   // is the audio running? (a stopped host no longer calls the plugin: its last spectrum would otherwise be drawn for ever)
        const uint32_t pt = tele.procTick.load (std::memory_order_relaxed);
        idleFrames = pt != lastProcTick ? 0 : idleFrames + 1; lastProcTick = pt;
    }
    if (scopeMode == 2 && frame % 2 == 0 && P (ids::bypass)->getValue() < 0.5f)   // frozen while bypassed, like the original
    {
        std::array<float, 48> db {}; float mx = -120.0f;
        for (int b = 0; b < 48; ++b) { db[(size_t) b] = 20.0f * std::log10 (tele.spec[b] + 1.0e-7f); mx = jmax (mx, db[(size_t) b]); }
        terrainTopDb = mx > terrainTopDb ? terrainTopDb + 0.5f * (mx - terrainTopDb) : jmax (-40.0f, terrainTopDb - 0.15f);   // never zooms into the residual hiss of a silence
        std::array<float, 48> row {};
        const bool silent = idleFrames > 3 || outShown < -66.0f;   // audio stopped or silent: the terrain keeps flowing but draws nothing
        if (! silent)
        for (int b = 0; b < 48; ++b) row[(size_t) b] = jlimit (0.0f, 1.0f, (db[(size_t) b] - (terrainTopDb + 2.0f - 60.0f)) / 60.0f);
        terrain.push_back (row); terrainId.push_back (terrainSerial++);
        while (terrain.size() > 24) { terrain.erase (terrain.begin()); terrainId.erase (terrainId.begin()); }
    }
    if (crtFrames > 0) --crtFrames;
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
