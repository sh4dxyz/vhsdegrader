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

// The case is the metal of the final interface design (Assets/chassis.jpg, built by tools/make_chassis.py). Everything on it that
// must stay sharp or move (lettering, LEDs, knobs, keys, fader) is drawn in vector on top, at the mock-up's positions.
static const Colour kInk (0xff111217);

// Two skins: VAPOR GRID has its own pink case, every other palette uses the brushed-metal one (until they get theirs)
static bool isPinkSkin (const NatcomProcessor& proc) { return proc.paletteIndex.load() == 0; }

// The screen content is laid out in its own coordinates and squeezed a little vertically into the glass of the case
static AffineTransform screenTransform (bool pink)
{
    const float sy = pink ? 0.945f : 0.969f;
    return AffineTransform (1.0f, 0.0f, 0.0f, 0.0f, sy, 66.0f * (1.0f - sy));
}

// pink skin: positions are given in pixels of its mock-up (design/vapor-grid.png)
static Point<float> vp (float x, float y) { return { x * (1000.0f / 1558.0f), y * (648.0f / 1009.0f) }; }
static Rectangle<float> vr (float x, float y, float w, float h) { return { vp (x, y), vp (x + w, y + h) }; }
static const Point<float> kPinkOrderCentre (vp (1007.5f, 896.5f));
static const Point<float> kPinkOrderDot[] = { vp (976.0f, 914.0f), vp (975.0f, 882.5f), vp (991.5f, 861.5f), vp (1021.5f, 861.0f), vp (1039.0f, 882.5f), vp (1037.0f, 914.0f) };
static const Colour kPinkInk (0xff1a0a14);

// knobs: centre of each labelled dot of ORDER; the pointer and the lit dot both come from this table
static const Point<float> kOrderCentre (643.6f, 580.6f);
static const Point<float> kOrderDot[] = { { 624.4f, 590.6f }, { 624.4f, 572.2f }, { 634.0f, 559.2f }, { 653.2f, 559.2f }, { 662.8f, 572.2f }, { 662.8f, 590.6f } };
// sweep of the other knobs: +-135 degrees from the top, the same as the printed dots
static constexpr float kSweep = 2.3562f;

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
    // lower plate and MIX, at the positions of the interface design
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::bypass); w.label = "BYPASS"; w.r = { 15.6f, 554.0f, 49.4f, 49.4f }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::drop); w.label = "DROP"; w.latch = false; w.r = { 69.6f, 554.0f, 49.4f, 49.4f }; widgets.push_back (w); }
    { Widget w; w.kind = Kind::HwButton; w.prm = P (ids::hold); w.label = "HOLD\nLINE"; w.r = { 123.8f, 554.0f, 49.4f, 49.4f }; widgets.push_back (w); }
    addKnob (ids::noise, "NOISE", "0", "100%", 231.4f, 580.2f, 21.2f);
    addKnob (ids::biterr, "BIT ERR", "0", "100%", 313.6f, 580.2f, 21.2f);
    addKnob (ids::snap, "SNAP", "0", "100%", 416.2f, 580.2f, 21.2f);
    addKnob (ids::baud, "BAUD", "LO", "HI", 491.4f, 580.2f, 21.2f);
    addKnob (ids::rotate, "ROTATE", "-", "+", 567.0f, 580.2f, 21.2f);
    addKnob (ids::order, "ORDER", "", "", kOrderCentre.x, kOrderCentre.y, 15.8f, true);
    { Widget w; w.kind = Kind::Fader; w.prm = P (ids::connection); w.r = { 706.0f, 567.0f, 145.0f, 34.0f }; w.track = { 716.5f, 582.0f, 123.6f, 0.0f }; widgets.push_back (w); }
    addKnob (ids::mix, "", "DRY", "WET", 932.0f, 580.4f, 26.4f);
    { Widget w; w.kind = Kind::Toggle; w.prm = P (ids::qamany); w.label = ""; w.r = { 469.0f, 525.2f, 15.0f, 15.0f }; w.index = 1; widgets.push_back (w); }
}

//==============================================================================
// Painting
void NatcomContent::paint (Graphics& g)
{
    // the static layer is cached at the physical resolution it is shown at (window size x Retina factor), so it is never resampled
    const float px = jlimit (1.0f, 6.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int bw = roundToInt ((float) W * px), bh = roundToInt ((float) H * px);
    const int skin = isPinkSkin (proc) ? 1 : 0;
    if (bg.isNull() || bg.getWidth() != bw || bg.getHeight() != bh || skin != bgSkin)
    {
        bgSkin = skin;
        layoutHardware();
        bg = Image (Image::ARGB, bw, bh, true);
        Graphics gi (bg);
        gi.addTransform (AffineTransform::scale ((float) bw / (float) W, (float) bh / (float) H));
        paintStatic (gi);
    }
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (bg, getLocalBounds().toFloat());
    {
        Graphics::ScopedSaveState screenState (g);
        g.addTransform (screenTransform (isPinkSkin (proc)));
        paintScreen (g, px);
    }
    paintHardware (g);
    paintTooltip (g);
}

void NatcomContent::paintScreen (Graphics& g, float px)
{
    const int res = jlimit (2, 6, (int) std::ceil (px));
    paintWidgets (g);
    // the CH1 screen picks up interference as the line degrades (like the original): row jitter, grain, the odd tear line
    const float glitchAmt = std::pow (jlimit (0.0f, 1.0f, (0.85f - realOf (P (ids::connection))) / 0.85f), 1.3f) * (P (ids::bypass)->getValue() > 0.5f ? 0.0f : 1.0f);
    if (crtFrames > 0 || glitchAmt > 0.01f)
    {   // CRT wave (seen on the original when a retrain starts): a band sweeps CH1 from top to bottom, shifting the lines sideways with a ghost
        paintScope (g); paintScopeOverlay (g);              // title and tab row stay untouched; only the screen below them is disturbed
        const Rectangle<int> R (400, 136, 300, 208);
        Image img (Image::ARGB, R.getWidth() * res, R.getHeight() * res, true);
        {
            Graphics ig (img);
            ig.addTransform (AffineTransform::translation ((float) -R.getX(), (float) -R.getY()).scaled ((float) res));
            ig.setImageResamplingQuality (Graphics::highResamplingQuality);
            ig.drawImageTransformed (bg, AffineTransform::scale ((float) W / (float) bg.getWidth(), (float) H / (float) bg.getHeight()).followedBy (screenTransform (isPinkSkin (proc)).inverted()));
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
            g.drawImage (img, R.getX() + off, (int) yy, R.getWidth(), 2, 0, y * res, R.getWidth() * res, 2 * res);
            if (env > 0.15f) { g.setOpacity (0.35f * env); g.drawImage (img, R.getX() + off + 4, (int) yy + 2, R.getWidth(), 2, 0, y * res, R.getWidth() * res, 2 * res); }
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
}


// engraved case lettering: capital height and letter advance are given, so labels match the design whatever the font metrics
void NatcomContent::engrave (Graphics& g, const String& t, float cx, float cy, float capH, float advance, Colour c)
{
    const Font f (FontOptions (caseTypeface).withHeight (100.0f));
    GlyphArrangement ref; ref.addLineOfText (f, "H", 0.0f, 0.0f);
    Path h; ref.createPath (h);
    GlyphArrangement ga; ga.addLineOfText (f, t, 0.0f, 0.0f);
    Path p; ga.createPath (p);
    const float sx = advance / GlyphArrangement::getStringWidth (f, "0"), sy = capH / h.getBounds().getHeight();
    p.applyTransform (AffineTransform::scale (sx, sy).translated (cx - advance * (float) t.length() * 0.5f, cy + capH * 0.5f));
    const PathStrokeType bold (capH * 0.085f);
    g.setColour (Colours::white.withAlpha (0.22f)); g.fillPath (p, AffineTransform::translation (0.0f, 0.8f));   // light caught by the lower edge
    g.setColour (c); g.fillPath (p); g.strokePath (p, bold);
}

static void paintWordmark (Graphics& g)
{
    const float top = 17.6f, h = 17.8f;
    Path solid; solid.setUsingNonZeroWinding (false);
    auto poly = [&] (float x, std::initializer_list<Point<float>> pts)
    {
        bool first = true;
        for (auto q : pts) { if (first) solid.startNewSubPath (x + q.x, top + q.y); else solid.lineTo (x + q.x, top + q.y); first = false; }
        solid.closeSubPath();
    };
    const float nw = 23.0f, aw = 26.4f, tw = 21.6f, mw = 23.2f;
    poly (127.6f, { { 0, 0 }, { 5.6f, 0 }, { nw - 5.2f, h - 6.0f }, { nw - 5.2f, 0 }, { nw, 0 }, { nw, h }, { nw - 5.6f, h }, { 5.2f, 6.0f }, { 5.2f, h }, { 0, h } });
    poly (152.0f, { { 0, h }, { aw * 0.5f - 4.2f, 0 }, { aw * 0.5f + 4.2f, 0 }, { aw, h }, { aw - 6.0f, h }, { aw - 7.6f, h - 3.8f }, { 7.6f, h - 3.8f }, { 6.0f, h } });
    poly (152.0f, { { aw * 0.5f, 4.6f }, { aw - 9.4f, h - 7.6f }, { 9.4f, h - 7.6f } });
    poly (178.6f, { { 0, 0 }, { tw, 0 }, { tw, 4.3f }, { tw * 0.5f + 2.7f, 4.3f }, { tw * 0.5f + 2.7f, h }, { tw * 0.5f - 2.7f, h }, { tw * 0.5f - 2.7f, 4.3f }, { 0, 4.3f } });
    poly (248.6f, { { 0, 0 }, { 6.2f, 0 }, { mw * 0.5f, h - 7.4f }, { mw - 6.2f, 0 }, { mw, 0 }, { mw, h }, { mw - 4.8f, h }, { mw - 4.8f, 6.6f },
                    { mw * 0.5f + 2.2f, h }, { mw * 0.5f - 2.2f, h }, { 4.8f, 6.6f }, { 4.8f, h }, { 0, h } });
    // C and O: thick rounded-square strokes
    Path round;
    const float t = 4.4f, y0 = top + t * 0.5f, y1 = top + h - t * 0.5f;
    round.startNewSubPath (222.8f, y0); round.lineTo (208.6f, y0); round.quadraticTo (204.4f, y0, 204.4f, y0 + 4.2f);
    round.lineTo (204.4f, y1 - 4.2f); round.quadraticTo (204.4f, y1, 208.6f, y1); round.lineTo (222.8f, y1);
    round.addRoundedRectangle (227.4f, y0, 17.6f, y1 - y0, 4.8f);
    // four-pointed star
    Path star; const Point<float> c (292.0f, 27.0f); const float rx = 15.6f, ry = 13.2f, k = 2.4f;
    star.startNewSubPath (c.x, c.y - ry); star.quadraticTo (c.x + k, c.y - k, c.x + rx, c.y); star.quadraticTo (c.x + k, c.y + k, c.x, c.y + ry);
    star.quadraticTo (c.x - k, c.y + k, c.x - rx, c.y); star.quadraticTo (c.x - k, c.y - k, c.x, c.y - ry); star.closeSubPath();
    const PathStrokeType thick (t, PathStrokeType::mitered, PathStrokeType::butt);
    auto draw = [&] (Colour col, float dy)
    {
        g.setColour (col);
        const auto at = AffineTransform::translation (0.0f, dy);
        g.fillPath (solid, at); g.fillPath (star, at); g.strokePath (round, thick, at);
    };
    draw (Colours::white.withAlpha (0.35f), 0.9f);
    draw (Colour (0xff26282e), 0.0f);
}

void NatcomContent::paintHeader (Graphics& g)
{
    for (int i = 0; i < 6; ++i)
    {   // vent slots cut into the metal: dark interior, light catching the edge
        const Rectangle<float> sl (44.4f + (float) i * 11.8f, 14.2f, 6.6f, 26.0f);
        g.setColour (Colours::white.withAlpha (0.60f)); g.fillRoundedRectangle (sl.translated (0.0f, 0.9f).expanded (1.4f), 4.6f);
        g.setColour (Colour (0xff5d626d)); g.fillRoundedRectangle (sl.expanded (0.8f), 4.0f);
        ColourGradient in (Colour (0xff030304), sl.getX(), sl.getY(), Colour (0xff25262b), sl.getRight(), sl.getBottom(), false);
        g.setGradientFill (in); g.fillRoundedRectangle (sl, 3.3f);
    }
    paintWordmark (g);
    g.setColour (Colour (0xff3a3d45)); g.fillRect (318.0f, 15.0f, 1.3f, 24.0f);
    g.setColour (Colours::white.withAlpha (0.35f)); g.fillRect (319.3f, 15.0f, 0.8f, 24.0f);
    engrave (g, "DATA DEGRADER", 372.5f, 27.2f, 10.0f, 6.85f, kInk);
    engrave (g, "MODEM", 721.8f, 28.2f, 8.8f, 6.7f, kInk);
    const char* names[] = { "LINK", "ERR", "CRC", "LOSS" }; const float xs[] = { 775.5f, 831.5f, 881.0f, 930.0f };
    for (int i = 0; i < 4; ++i) engrave (g, names[i], xs[i] + 3.35f * (float) String (names[i]).length(), 28.2f, 8.8f, 6.7f, kInk);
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
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    const bool pink = isPinkSkin (proc);
    const auto whole = Rectangle<float> (0.0f, 0.0f, (float) W, (float) H);
    if (pink)
    {
        g.drawImage (ImageCache::getFromMemory (BinaryData::chassis_vapor_jpg, BinaryData::chassis_vapor_jpgSize), whole);
        paintPinkLettering (g);
        g.setColour (col (P.screen)); g.fillRoundedRectangle (42.5f, 66.0f, 914.0f, 425.0f, 9.0f);
    }
    else
    {
        g.drawImage (ImageCache::getFromMemory (BinaryData::chassis_jpg, BinaryData::chassis_jpgSize), whole);
        paintHeader (g);
        paintPlate (g);
        g.setColour (col (P.screen)); g.fillRoundedRectangle (43.0f, 66.0f, 914.0f, 435.5f, 9.0f);
    }
    g.saveState();
    g.addTransform (screenTransform (isPinkSkin (proc)));
    {   // faint reflection on the glass
        ColourGradient refl (Colours::white.withAlpha (0.04f), 44.0f, 66.0f, Colours::transparentWhite, 560.0f, 330.0f, false);
        g.setGradientFill (refl); g.fillRoundedRectangle (44, 66, 912, 446, 8);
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
    g.restoreState();
}

// soft drop shadow helper
static void softShadow (Graphics& g, const Path& p, float radius, Point<int> off, float alpha)
{
    DropShadow (Colours::black.withAlpha (alpha), (int) radius, off).drawForPath (g, p);
}

// pink skin: its art already holds the frames, dots, keys and knobs; only the lettering is printed here, in vector
void NatcomContent::paintPinkLettering (Graphics& g)
{
    auto put = [&] (const String& t, float x, float y, float capH, float adv) { const auto c = vp (x, y); engrave (g, t, c.x, c.y, capH, adv, kPinkInk); };
    put ("MODEM", 1140.0f, 42.0f, 8.6f, 6.6f);
    put ("LINK", 1233.0f, 42.0f, 8.6f, 6.5f); put ("ERR", 1309.5f, 42.0f, 8.6f, 6.5f); put ("CRC", 1386.5f, 42.0f, 8.6f, 6.5f); put ("LOSS", 1466.0f, 42.0f, 8.6f, 6.5f);
    put ("LINE CONTROL", 149.5f, 817.5f, 8.4f, 6.6f); put ("DEGRADATION", 433.0f, 810.5f, 8.4f, 6.6f); put ("CONSTELLATION", 832.0f, 810.5f, 8.4f, 6.6f);
    put ("CONNECTION", 1215.5f, 816.5f, 8.4f, 6.6f); put ("MIX", 1452.5f, 816.5f, 8.4f, 6.6f);
    put ("NOISE", 363.0f, 840.0f, 7.6f, 5.4f); put ("BIT ERR", 489.5f, 840.0f, 7.6f, 5.4f); put ("SNAP", 651.0f, 840.0f, 7.6f, 5.4f);
    put ("BAUD", 765.5f, 840.0f, 7.6f, 5.4f); put ("ROTATE", 886.0f, 839.5f, 7.6f, 5.4f);
    const std::pair<const char*, float> legends[] = { { "0", 326.0f }, { "100%", 392.0f }, { "0", 454.5f }, { "100%", 520.5f }, { "0", 614.5f }, { "100%", 678.5f },
        { "LO", 734.0f }, { "HI", 796.0f }, { "-", 854.0f }, { "+", 917.0f }, { "ORDER", 1005.5f }, { "LOST", 1117.5f }, { "CLEAN", 1312.5f }, { "DRY", 1409.0f }, { "WET", 1495.5f } };
    for (const auto& l : legends) put (l.first, l.second, 948.0f, 8.6f, 6.6f);
    put ("4", 959.5f, 920.0f, 6.8f, 4.9f); put ("8PSK", 954.5f, 879.5f, 6.8f, 4.9f); put ("16", 983.5f, 848.0f, 6.8f, 4.9f);
    put ("32X", 1029.5f, 848.0f, 6.8f, 4.9f); put ("64", 1058.0f, 879.5f, 6.8f, 4.9f); put ("256", 1055.5f, 920.0f, 6.8f, 4.9f);
    // the dot lit in the art goes dark, the selected one is lit live
    g.setColour (Colour (0xff24101c));
    for (const auto& d : kPinkOrderDot) g.fillEllipse (d.x - 2.7f, d.y - 2.7f, 5.4f, 5.4f);
}

// positions of the case controls in the current skin
void NatcomContent::layoutHardware()
{
    const bool pink = isPinkSkin (proc);
    for (auto& w : widgets)
    {
        if (w.kind == Kind::HwButton && ! w.cell)
        {
            const int i = w.prm->paramID == ids::bypass ? 0 : w.prm->paramID == ids::drop ? 1 : 2;
            const float pinkX[] = { 26.0f, 112.0f, 197.0f };
            w.r = pink ? vr (pinkX[i], 846.0f, 79.0f, 86.0f) : Rectangle<float> (15.6f + 54.1f * (float) i, 554.0f, 49.4f, 49.4f);
        }
        else if (w.kind == Kind::Knob)
        {
            // grey centre and radius, pink centre (pixels) and radius
            struct K { const String& id; float x, y, r, px, py, pr; };
            const K ks[] = { { ids::noise, 231.4f, 580.2f, 21.2f, 362.5f, 897.5f, 24.0f }, { ids::biterr, 313.6f, 580.2f, 21.2f, 489.5f, 897.5f, 24.0f },
                             { ids::snap, 416.2f, 580.2f, 21.2f, 649.5f, 895.5f, 24.0f }, { ids::baud, 491.4f, 580.2f, 21.2f, 765.0f, 895.5f, 24.0f },
                             { ids::rotate, 567.0f, 580.2f, 21.2f, 888.0f, 893.5f, 24.0f }, { ids::order, kOrderCentre.x, kOrderCentre.y, 15.8f, 1007.5f, 896.5f, 17.0f },
                             { ids::mix, 932.0f, 580.4f, 26.4f, 1454.5f, 899.5f, 30.0f } };
            for (const auto& k : ks)
                if (w.prm->paramID == k.id)
                {
                    const Point<float> c = pink ? vp (k.px, k.py) : Point<float> (k.x, k.y);
                    const float rad = pink ? k.pr : k.r;
                    w.track = { c.x, c.y, rad, 0.0f };
                    w.r = { c.x - rad - 6.0f, c.y - rad - 6.0f, (rad + 6.0f) * 2.0f, (rad + 6.0f) * 2.0f };
                }
        }
        else if (w.kind == Kind::Fader)
        {
            w.r = pink ? vr (1101.0f, 879.0f, 222.0f, 47.0f) : Rectangle<float> (706.0f, 567.0f, 145.0f, 34.0f);
            w.track = pink ? vr (1119.0f, 900.0f, 186.0f, 0.0f) : Rectangle<float> (716.5f, 582.0f, 123.6f, 0.0f);
        }
        else if (w.kind == Kind::Toggle && w.index == 1)
            w.r = pink ? vr (734.0f, 799.0f, 24.0f, 24.0f) : Rectangle<float> (469.0f, 525.2f, 15.0f, 15.0f);
    }
}

// square lamp of the pink skin: the black bezel is in the art
static void pinkLed (Graphics& g, Rectangle<float> r, bool on)
{
    const Colour c (0xffff72dc);
    g.setColour (on ? c : Colour (0xff35132c)); g.fillRoundedRectangle (r, 1.0f);
    if (on) { g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (r.expanded (2.0f), 2.5f); g.setColour (Colour (0xffffd6f4)); g.fillRect (r.reduced (r.getWidth() * 0.22f)); }
}

// radial pointer from a knob's axis
static void knobPointer (Graphics& g, Point<float> c, float a, float from, float to, float width, Colour colour, float glow)
{
    Path ptr; ptr.startNewSubPath (c.x + std::sin (a) * from, c.y - std::cos (a) * from); ptr.lineTo (c.x + std::sin (a) * to, c.y - std::cos (a) * to);
    if (glow > 0.0f) { g.setColour (colour.withAlpha (glow)); g.strokePath (ptr, PathStrokeType (width * 2.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
    g.setColour (colour); g.strokePath (ptr, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
}

void NatcomContent::paintPinkHardware (Graphics& g)
{
    const auto& tele = proc.engine.tele;
    for (const auto& w : widgets)
    {
        if (w.kind == Kind::Knob)
        {
            const Point<float> c (w.track.getX(), w.track.getY());
            const int idx = w.stepped ? jlimit (0, 5, indexOf (w.prm)) : 0;
            const float a = w.stepped ? std::atan2 (kPinkOrderDot[idx].x - c.x, c.y - kPinkOrderDot[idx].y) : -kSweep + w.prm->getValue() * kSweep * 2.0f;
            const float cap = w.track.getWidth() * (w.prm->paramID == ids::mix ? 0.76f : 0.72f);
            const bool isMix = w.prm->paramID == ids::mix;
            knobPointer (g, c, a, cap * 0.36f, cap * 0.93f, isMix ? 2.4f : 1.8f, Colour (isMix ? 0xffff6fd8u : 0xffffa8e8u), isMix ? 0.35f : 0.22f);
            if (w.stepped)
            {
                const auto d = kPinkOrderDot[idx];
                g.setColour (Colour (0x66ff3fc0)); g.fillEllipse (d.x - 4.4f, d.y - 4.4f, 8.8f, 8.8f);
                g.setColour (Colour (0xfff01fa8)); g.fillEllipse (d.x - 2.7f, d.y - 2.7f, 5.4f, 5.4f);
            }
        }
        else if (w.kind == Kind::Toggle && w.index == 1) pinkLed (g, w.r.reduced (3.0f), w.prm->getValue() > 0.5f);
        else if (w.kind == Kind::HwButton && ! w.cell)
        {
            const bool on = w.prm->getValue() > 0.5f;
            const auto r = w.r;
            const float dy = on ? 1.3f : 0.0f;
            if (on)
            {   // pressed: the cap sinks into its well and falls into shadow
                const auto cap = r.reduced (3.6f);
                g.setColour (Colour (0xff1a0614).withAlpha (0.26f)); g.fillRoundedRectangle (cap, 4.0f);
                ColourGradient sh (Colours::black.withAlpha (0.45f), cap.getX(), cap.getY(), Colours::transparentBlack, cap.getX(), cap.getY() + 9.0f, false);
                g.setGradientFill (sh); g.fillRoundedRectangle (cap, 4.0f);
            }
            const int i = w.prm->paramID == ids::bypass ? 0 : w.prm->paramID == ids::drop ? 1 : 2;
            const float ledX[] = { 79.5f, 164.5f, 249.5f };
            pinkLed (g, vr (ledX[i], 862.5f, 10.0f, 10.0f), on);
            const float cx = r.getCentreX();
            if (i == 2)
            {
                engrave (g, "HOLD", cx, vp (0.0f, 891.0f).y + dy, 7.8f, 5.6f, kPinkInk);
                engrave (g, "LINE", cx, vp (0.0f, 905.0f).y + dy, 7.8f, 5.6f, kPinkInk);
            }
            else engrave (g, w.label, cx, vp (0.0f, 896.0f).y + dy, 7.8f, 5.6f, kPinkInk);
        }
        else if (w.kind == Kind::Fader)
        {
            const float v = w.prm->getValue();
            const uint32_t lampCol[] = { 0xffff2aa6, 0xffff55c4, 0xffffeaf8, 0xffffd8f4, 0xffee86da, 0xffd596de, 0xffbd9ada, 0xffb090d4, 0xffa888ce, 0xffa080c8 };
            for (int i = 0; i < 10; ++i)
            {
                const auto cell = vr (1110.0f + 21.1f * (float) i, 850.0f, 18.0f, 16.0f);
                const bool lit = v >= ((float) i + 0.5f) / 10.0f;
                const Colour c (lampCol[i]);
                if (lit) { g.setColour (c.withAlpha (0.30f)); g.fillRoundedRectangle (cell.expanded (1.3f), 2.0f); }
                ColourGradient lamp (lit ? c.brighter (0.15f) : Colour (0xff342d38), cell.getX(), cell.getY(), lit ? c.darker (0.10f) : Colour (0xff231e27), cell.getX(), cell.getBottom(), false);
                g.setGradientFill (lamp); g.fillRoundedRectangle (cell, 1.0f);
            }
            const float cx = w.track.getX() + v * w.track.getWidth();
            const auto size = vr (0.0f, 879.0f, 31.0f, 47.0f);
            const auto cap = size.withX (cx - size.getWidth() * 0.5f);
            { Path p; p.addRoundedRectangle (cap, 2.5f); softShadow (g, p, 9.0f, { 0, 6 }, 0.55f); }
            Graphics::ScopedSaveState clip (g);
            Path round; round.addRoundedRectangle (cap, 2.5f); g.reduceClipRegion (round);
            g.setOpacity (1.0f);
            g.drawImage (ImageCache::getFromMemory (BinaryData::vapor_cap_png, BinaryData::vapor_cap_pngSize), cap);
        }
    }
    const int state = tele.state.load(); const bool online = state == natcom::kOnline;
    pinkLed (g, vr (1188.0f, 33.0f, 17.0f, 17.0f), online);
    pinkLed (g, vr (1270.0f, 33.0f, 17.0f, 17.0f), tele.errFlash.load() > 0);
    pinkLed (g, vr (1346.0f, 33.0f, 17.0f, 17.0f), tele.stallFlash.load() > 0 || state == natcom::kLost);
    pinkLed (g, vr (1421.0f, 33.0f, 17.0f, 17.0f), ! online);
    if (hoverText.isNotEmpty()) engrave (g, hoverText.toUpperCase(), 500.0f, 504.0f, 7.4f, 5.4f, kPinkInk);
}

// everything printed on the lower control plate: frame, dividers, titles, knob dots and legends
void NatcomContent::paintPlate (Graphics& g)
{
    auto engraved = [&] (const Path& p, float width)
    {
        g.setColour (Colours::white.withAlpha (0.50f)); g.strokePath (p, PathStrokeType (width), AffineTransform::translation (0.6f, 0.9f));
        g.setColour (Colour (0xff4a4f5b)); g.strokePath (p, PathStrokeType (width));
    };
    {   // rounded frame, interrupted by the section titles
        const float l = 187.5f, r = 875.4f, t = 532.8f, b = 627.2f, c = 7.0f;
        Path f;
        f.startNewSubPath (234.0f, t); f.lineTo (l + c, t); f.quadraticTo (l, t, l, t + c);
        f.lineTo (l, b - c); f.quadraticTo (l, b, l + c, b); f.lineTo (r - c, b); f.quadraticTo (r, b, r, b - c);
        f.lineTo (r, t + c); f.quadraticTo (r, t, r - c, t); f.lineTo (825.0f, t);
        f.startNewSubPath (320.0f, t); f.lineTo (464.0f, t);
        f.startNewSubPath (581.0f, t); f.lineTo (731.0f, t);
        engraved (f, 1.0f);
        Path d;
        d.startNewSubPath (272.3f, 558.0f); d.lineTo (272.3f, 615.0f);
        d.startNewSubPath (365.5f, 544.0f); d.lineTo (365.5f, 616.0f);
        d.startNewSubPath (686.6f, 544.0f); d.lineTo (686.6f, 616.0f);
        engraved (d, 0.9f);
    }
    const float titleCap = 8.8f, titleAdv = 6.65f;
    engrave (g, "LINE CONTROL", 96.0f, 533.6f, titleCap, titleAdv, kInk);
    engrave (g, "DEGRADATION", 277.0f, 532.8f, titleCap, titleAdv, kInk);
    engrave (g, "CONSTELLATION", 531.0f, 532.8f, titleCap, titleAdv, kInk);
    engrave (g, "CONNECTION", 778.4f, 532.8f, titleCap, titleAdv, kInk);
    engrave (g, "MIX", 930.8f, 534.2f, titleCap, titleAdv, kInk);
    auto small = [&] (const String& t, float x, float y) { engrave (g, t, x, y, 7.6f, 5.3f, kInk); };
    auto legend = [&] (const String& t, float x) { engrave (g, t, x, 611.2f, 8.8f, 6.7f, kInk); };
    small ("NOISE", 231.4f, 547.6f); small ("BIT ERR", 313.4f, 547.6f); small ("SNAP", 416.2f, 547.6f); small ("BAUD", 491.4f, 547.6f); small ("ROTATE", 567.0f, 547.6f);
    legend ("0", 210.4f); legend ("100%", 251.8f); legend ("0", 293.0f); legend ("100%", 334.6f); legend ("0", 395.6f); legend ("100%", 436.2f);
    legend ("LO", 471.0f); legend ("HI", 511.6f); legend ("-", 547.4f); legend ("+", 586.4f); engrave (g, "DRY", 903.0f, 613.6f, titleCap, titleAdv, kInk); engrave (g, "WET", 961.0f, 613.6f, titleCap, titleAdv, kInk);
    legend ("LOST", 716.2f); legend ("CLEAN", 841.0f); legend ("ORDER", 644.0f);
    for (const auto& w : widgets)
        if (w.kind == Kind::Knob && ! w.stepped)
        {
            const float r = w.track.getWidth() + (w.track.getWidth() > 24.0f ? 5.5f : 5.0f);
            for (int i = 0; i < 11; ++i)
            {
                const float a = -kSweep + kSweep * 0.2f * (float) i;
                g.setColour (kInk); g.fillEllipse (w.track.getX() + std::sin (a) * r - 1.2f, w.track.getY() - std::cos (a) * r - 1.2f, 2.4f, 2.4f);
            }
        }
    // ORDER: six labelled positions
    const char* lab[] = { "4", "8PSK", "16", "32X", "64", "256" };
    const Point<float> at[] = { { 614.8f, 594.2f }, { 610.4f, 570.8f }, { 629.4f, 551.4f }, { 660.0f, 551.4f }, { 675.2f, 570.8f }, { 672.8f, 594.2f } };
    for (int i = 0; i < 6; ++i)
    {
        engrave (g, lab[i], at[i].x, at[i].y, 6.8f, 4.9f, kInk);
        g.setColour (kInk); g.fillEllipse (kOrderDot[i].x - 2.2f, kOrderDot[i].y - 2.2f, 4.4f, 4.4f);
    }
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
                if (w.index == 1) break;   // constellation LED switch: drawn with the case
                drawText (g, on ? "[X]" : "[ ]", w.r.getX(), w.r.getCentreY(), 11.0f, accent);
                drawText (g, w.label, w.r.getX() + 25.0f, w.r.getCentreY(), 11.0f, text, Justification::centredLeft, w.r.getWidth());
                break;
            }
            case Kind::HwButton:
            {
                if (! w.cell) break;   // PHONE; the hardware keys are drawn with the case
                const bool on = w.prm->getValue() > 0.5f;
                g.setColour (on ? accent : panel); g.fillRect (w.r);
                g.setColour (on ? accent : line); g.drawRect (w.r, 1.2f);
                drawText (g, "PHONE", w.r.getCentreX(), w.r.getCentreY(), 11.0f, on ? screen : text, Justification::centred, 60.0f);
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
    const float sc = 6.0f, pad = 3.0f;
    const int px = (int) ((rad + pad) * 2.0f * sc);
    Image img (Image::ARGB, px, px, true);
    Graphics g (img);
    g.addTransform (AffineTransform::scale (sc));
    // exact centre of the image, so the body and the pointer share the same axis
    const Point<float> c ((float) px * 0.5f / sc, (float) px * 0.5f / sc);
    auto disc = [&] (float r) { return Rectangle<float> (c.x - r, c.y - r, r * 2.0f, r * 2.0f); };
    // black skirt with a thin light lip
    { ColourGradient sk (Colour (0xff3c3e45), c.x - rad * 0.6f, c.y - rad, Colour (0xff030304), c.x + rad * 0.4f, c.y + rad, false); g.setGradientFill (sk); g.fillEllipse (disc (rad)); }
    g.setColour (Colours::black); g.drawEllipse (disc (rad - 0.3f), 0.9f);
    g.setColour (Colour (0xff0a0a0c)); g.fillEllipse (disc (rad * 0.90f));
    // knurling: a ring of small facets, lit from the upper left
    const int teeth = jmax (20, (int) (rad * 1.15f));
    for (int i = 0; i < teeth; ++i)
    {
        const float a = (float) i / (float) teeth * MathConstants<float>::twoPi, r = rad * 0.795f, d = rad * 0.115f;
        const float light = 0.5f + 0.5f * std::cos (a + 0.8f);
        g.setColour (Colour (0xff1c1d22).interpolatedWith (Colour (0xff9598a2), light * 0.8f));
        g.fillEllipse (c.x + std::sin (a) * r - d * 0.5f, c.y - std::cos (a) * r - d * 0.5f, d, d);
    }
    // spun aluminium cap
    const float cap = rad * 0.66f; const int wedges = 180;
    g.setColour (Colours::black.withAlpha (0.8f)); g.fillEllipse (disc (cap + 1.2f));
    for (int i = 0; i < wedges; ++i)
    {
        const float a0 = (float) i / (float) wedges * MathConstants<float>::twoPi, a1 = a0 + MathConstants<float>::twoPi / (float) wedges + 0.012f;
        Path w; w.startNewSubPath (c.x, c.y); w.lineTo (c.x + std::sin (a0) * cap, c.y - std::cos (a0) * cap); w.lineTo (c.x + std::sin (a1) * cap, c.y - std::cos (a1) * cap); w.closeSubPath();
        const float v = 0.62f + 0.22f * std::pow (std::max (0.0f, std::cos (2.0f * (a0 + 0.7f))), 1.5f) + 0.03f * std::sin (a0 * 11.0f);
        g.setColour (Colour::fromFloatRGBA (v, v, v * 1.02f, 1.0f)); g.fillPath (w);
    }
    { ColourGradient dome (Colours::white.withAlpha (0.28f), c.x - cap * 0.4f, c.y - cap * 0.6f, Colours::black.withAlpha (0.20f), c.x + cap * 0.6f, c.y + cap * 0.8f, false);
      g.setGradientFill (dome); g.fillEllipse (disc (cap)); }
    g.setColour (Colours::white.withAlpha (0.65f)); g.drawEllipse (disc (cap - 0.5f), 0.7f);
    return img;
}

void NatcomContent::paintKnob (Graphics& g, const Widget& w)
{
    const auto& pl = pal();
    const Point<float> c (w.track.getX(), w.track.getY()); const float rad = w.track.getWidth();
    // cached metal body
    static std::map<int, Image> cache;
    const int key = (int) std::lround (rad * 10.0f);
    auto it = cache.find (key);
    if (it == cache.end()) it = cache.emplace (key, makeKnobBody (rad)).first;
    {   // soft shadow cast down onto the plate
        ColourGradient sh (Colours::black.withAlpha (0.60f), c.x, c.y + 7.0f, Colours::transparentBlack, c.x, c.y + 7.0f + rad + 9.0f, true);
        sh.addColour (0.55, Colours::black.withAlpha (0.45f));
        g.setGradientFill (sh); g.fillEllipse (c.x - rad - 9.0f, c.y + 7.0f - rad - 9.0f, (rad + 9.0f) * 2.0f, (rad + 9.0f) * 2.0f);
    }
    const float half = (float) it->second.getWidth() / 12.0f;   // the body is rendered at 6x
    g.setOpacity (1.0f);
    g.drawImage (it->second, Rectangle<float> (c.x - half, c.y - half, half * 2.0f, half * 2.0f));
    // pointer: a radial line from the knob's axis. ORDER aims exactly at the dot of the selected position, the others follow the value
    const int idx = w.stepped ? jlimit (0, 5, indexOf (w.prm)) : 0;
    const float a = w.stepped ? std::atan2 (kOrderDot[idx].x - c.x, c.y - kOrderDot[idx].y) : -kSweep + w.prm->getValue() * kSweep * 2.0f;
    const float cap = rad * 0.66f;
    const bool isMix = w.prm->paramID == ids::mix;
    Path ptr; ptr.startNewSubPath (c.x + std::sin (a) * cap * 0.36f, c.y - std::cos (a) * cap * 0.36f); ptr.lineTo (c.x + std::sin (a) * cap * 0.90f, c.y - std::cos (a) * cap * 0.90f);
    const PathStrokeType round (isMix ? 2.6f : 1.9f, PathStrokeType::curved, PathStrokeType::rounded);
    if (isMix) { g.setColour (col (pl.accent).withAlpha (0.30f)); g.strokePath (ptr, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
    g.setColour (isMix ? col (pl.accent) : Colour (0xff15161a)); g.strokePath (ptr, round);
    if (w.stepped)
    {   // lit dot of the selected order
        const auto d = kOrderDot[idx];
        g.setColour (col (pl.accent).withAlpha (0.40f)); g.fillEllipse (d.x - 4.2f, d.y - 4.2f, 8.4f, 8.4f);
        g.setColour (col (pl.accent).brighter (0.3f)); g.fillEllipse (d.x - 2.3f, d.y - 2.3f, 4.6f, 4.6f);
    }
}

// small square lamp in a black bezel
static void squareLed (Graphics& g, Rectangle<float> r, Colour c, bool on)
{
    g.setColour (Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (0.0f, 0.9f).expanded (0.4f), 3.0f);
    g.setColour (Colour (0xff0b0c0f)); g.fillRoundedRectangle (r, 2.6f);
    const auto in = r.reduced (r.getWidth() * 0.2f);
    if (on) { g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (in.expanded (2.2f), 2.5f); }
    ColourGradient lamp (on ? c.brighter (0.35f) : c.withMultipliedBrightness (0.24f), in.getX(), in.getY(), on ? c : c.withMultipliedBrightness (0.16f), in.getRight(), in.getBottom(), false);
    g.setGradientFill (lamp); g.fillRoundedRectangle (in, 1.2f);
}

void NatcomContent::paintHardware (Graphics& g)
{
    const auto& pl = pal();
    const auto& tele = proc.engine.tele;
    if (isPinkSkin (proc)) { paintPinkHardware (g); return; }
    for (const auto& w : widgets)
    {
        if (w.kind == Kind::Knob) paintKnob (g, w);
        else if (w.kind == Kind::Toggle && w.index == 1) squareLed (g, w.r, col (pl.accent), w.prm->getValue() > 0.5f);   // constellation switch
        else if (w.kind == Kind::HwButton && w.cell == false)
        {
            const bool on = w.prm->getValue() > 0.5f;
            const auto r = w.r;
            { Path fp; fp.addRoundedRectangle (r.translated (0.0f, 2.0f), 6.0f); softShadow (g, fp, on ? 6.0f : 11.0f, { 0, on ? 3 : 6 }, on ? 0.35f : 0.55f); }
            // black well around the key
            g.setColour (Colours::white.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (0.0f, 1.0f).expanded (0.4f), 6.4f);
            g.setColour (Colour (0xff0d0e11)); g.fillRoundedRectangle (r, 6.0f);
            // chamfered metal cap; a pressed key sinks and darkens
            const auto cap = r.reduced (3.0f).translated (0.0f, on ? 1.2f : -0.4f);
            ColourGradient side (Colour (on ? 0xffaeb3bd : 0xffd9dde5), cap.getX(), cap.getY(), Colour (on ? 0xff555a65 : 0xff6a6f7b), cap.getRight(), cap.getBottom(), false);
            g.setGradientFill (side); g.fillRoundedRectangle (cap, 4.0f);
            const auto face = cap.reduced (4.0f);
            ColourGradient top (Colour (on ? 0xff8d929e : 0xffb4b9c4), face.getX(), face.getY(), Colour (on ? 0xff7e8390 : 0xff979ca9), face.getX(), face.getBottom(), false);
            g.setGradientFill (top); g.fillRoundedRectangle (face, 2.5f);
            g.setColour (Colours::white.withAlpha (on ? 0.20f : 0.45f)); g.drawRoundedRectangle (face, 2.5f, 0.8f);
            squareLed (g, { face.getRight() - 9.6f, face.getY() + 2.2f, 8.0f, 8.0f }, col (pl.accent), on);
            const float cx = r.getCentreX(), dy = on ? 1.2f : -0.4f;
            if (w.label.contains ("\n"))
            {
                const auto parts = StringArray::fromTokens (w.label, "\n", "");
                engrave (g, parts[0], cx, 576.4f + dy, 7.8f, 5.6f, kInk);
                engrave (g, parts[1], cx, 586.0f + dy, 7.8f, 5.6f, kInk);
            }
            else engrave (g, w.label, cx, 581.0f + dy, 7.8f, 5.6f, kInk);
        }
        else if (w.kind == Kind::Fader)
        {
            const float v = w.prm->getValue();
            auto slot = [&] (Rectangle<float> r)
            {
                g.setColour (Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (0.0f, 1.0f).expanded (0.5f), 5.5f);
                g.setColour (Colour (0xff555a64)); g.fillRoundedRectangle (r.expanded (0.8f), 5.5f);
                g.setColour (Colour (0xff0a0b0d)); g.fillRoundedRectangle (r, 5.0f);
            };
            slot ({ 706.4f, 549.6f, 143.6f, 15.4f });
            for (int i = 0; i < 10; ++i)
            {   // 2 red, 3 amber, 5 green
                const Colour c (i < 2 ? 0xffee5f58u : i < 4 ? 0xfff2a24cu : i < 5 ? 0xffeec15fu : 0xff86d46cu);
                const bool lit = v >= ((float) i + 0.5f) / 10.0f;
                const Rectangle<float> cell (710.2f + (float) i * 13.82f, 553.0f, 11.6f, 8.6f);
                if (lit) { g.setColour (c.withAlpha (0.30f)); g.fillRoundedRectangle (cell.expanded (1.4f), 2.0f); }
                ColourGradient lamp (lit ? c.brighter (0.2f) : c.withMultipliedSaturation (0.35f).withMultipliedBrightness (0.17f), cell.getX(), cell.getY(),
                                     lit ? c.darker (0.08f) : c.withMultipliedSaturation (0.35f).withMultipliedBrightness (0.12f), cell.getX(), cell.getBottom(), false);
                g.setGradientFill (lamp); g.fillRoundedRectangle (cell, 1.2f);
            }
            slot ({ 707.0f, 576.6f, 142.6f, 11.4f });
            g.setColour (Colour (0xff24262c)); g.fillRoundedRectangle (711.0f, 581.0f, 134.6f, 2.6f, 1.3f);
            const float cx = w.track.getX() + v * w.track.getWidth();
            const Rectangle<float> cap (cx - 9.5f, 569.0f, 19.0f, 30.0f);
            { Path p; p.addRoundedRectangle (cap, 2.5f); softShadow (g, p, 9.0f, { 0, 6 }, 0.55f); }
            ColourGradient body (Colour (0xffe6e9ef), cap.getX(), cap.getY(), Colour (0xff777c88), cap.getRight(), cap.getBottom(), false);
            g.setGradientFill (body); g.fillRoundedRectangle (cap, 2.5f);
            g.setColour (Colour (0xff22242a)); g.drawRoundedRectangle (cap, 2.5f, 1.0f);
            g.setColour (Colour (0xff15161a)); g.fillRect (cx - 1.5f, cap.getY() + 2.0f, 3.0f, cap.getHeight() - 4.0f);
            g.setColour (Colours::white.withAlpha (0.7f)); g.fillRect (cx + 1.5f, cap.getY() + 2.0f, 0.8f, cap.getHeight() - 4.0f);
        }
    }
    // header LEDs (top right)
    const int state = tele.state.load(); const bool online = state == natcom::kOnline;
    const Colour red (0xffe0364d);
    squareLed (g, { 756.0f, 20.6f, 15.0f, 15.0f }, col (pl.accent), online);
    squareLed (g, { 811.2f, 20.6f, 15.0f, 15.0f }, col (pl.accent), tele.errFlash.load() > 0);
    squareLed (g, { 861.2f, 20.6f, 15.0f, 15.0f }, red, tele.stallFlash.load() > 0 || state == natcom::kLost);
    squareLed (g, { 909.4f, 20.6f, 15.0f, 15.0f }, red, ! online);
    // value readout while a control is being moved, on the metal between the screen and the plate
    if (hoverText.isNotEmpty()) engrave (g, hoverText.toUpperCase(), 500.0f, 519.0f, 7.4f, 5.4f, kInk);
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
    const auto p = pt.y < 505.0f ? pt.transformedBy (screenTransform (isPinkSkin (proc)).inverted()) : pt;   // the screen is drawn through screenTransform()
    for (auto it = widgets.rbegin(); it != widgets.rend(); ++it) if (it->r.contains (p)) return &*it;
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
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (w->r.transformedBy (screenTransform (isPinkSkin (proc))).toNearestInt())), [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); proc.updateHostDisplay(); } });
            break;
        }
        case Kind::Gear:
        {
            PopupMenu m; m.addSectionHeader ("NATCOM DATA DEGRADER");
            m.addItem (1, "Window 75%"); m.addItem (2, "Window 100%"); m.addItem (3, "Window 125%"); m.addItem (4, "Window 150%"); m.addItem (5, "Window 200%"); m.addSeparator();
            for (int i = 0; i < kNumPalettes; ++i) m.addItem (10 + i, String ("Palette: ") + kPalettes[i].name, true, i == proc.paletteIndex.load());
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (w->r.transformedBy (screenTransform (isPinkSkin (proc))).toNearestInt())), [this] (int r)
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
