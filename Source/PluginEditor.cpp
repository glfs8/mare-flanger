#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
using namespace juce;
const Colour kInk (0xff1d1410), kCream (0xfff6e7c4), kWhite (0xfffffaf0), kTeal (0xff2f7f7c), kTealDark (0xff17494d),
             kRed (0xffc9402a), kPink (0xffd98c86), kGreen (0xff8b9a4a), kBrown (0xffb8742f), kShadow (0x80502a0c);
constexpr float pi = MathConstants<float>::pi;

Path svg (const char* d) { return Drawable::parseSVGPath (d); }
Path oval (float cx, float cy, float rx, float ry) { Path p; p.addEllipse (cx - rx, cy - ry, rx * 2, ry * 2); return p; }

// Tremor de desenho a mao: desloca os pontos por um campo suave, entao formas vizinhas continuam casadas
Path shaky (const Path& in, float amount = 0.8f, float seed = 0.0f)
{
    const auto move = [=] (Point<float> p) -> Point<float>
    {
        return { p.x + amount * (std::sin (p.y * 0.13f + seed) + 0.6f * std::sin (p.x * 0.07f + p.y * 0.31f + seed * 2)),
                 p.y + amount * (std::sin (p.x * 0.12f + seed * 3) + 0.6f * std::sin (p.y * 0.08f - p.x * 0.29f + seed)) };
    };
    Path out;
    PathFlatteningIterator it (in, {}, 0.15f);
    while (it.next())
    {
        const Point<float> a (it.x1, it.y1), b (it.x2, it.y2);
        if (it.subPathIndex == 0) out.startNewSubPath (move (a));
        const int steps = jmax (1, (int) (a.getDistanceFrom (b) / 4.0f));
        for (int i = 1; i <= steps; ++i) out.lineTo (move (a + (b - a) * ((float) i / (float) steps)));
        if (it.closesSubPath) out.closeSubPath();
    }
    return out;
}

void line (Graphics& g, const Path& p, float w, Colour c = kInk)
{
    g.setColour (c);
    g.strokePath (p, { w, PathStrokeType::curved, PathStrokeType::rounded });
}

void ink (Graphics& g, const Path& p, Colour fill, float w)
{
    g.setColour (fill);
    g.fillPath (p);
    line (g, p, w);
}

// Letra gravada: luz na borda de baixo, tinta no fundo, sombra na borda de cima
void engrave (Graphics& g, const Path& p, float alpha = 1.0f)
{
    g.setColour (Colour (0xffffe7a6).withAlpha (0.85f * alpha));
    g.fillPath (p, AffineTransform::translation (0.7f, 1.5f));
    g.setColour (Colour (0xff3a2114).withAlpha (alpha));
    g.fillPath (p);
    g.saveState();
    g.reduceClipRegion (p);
    g.setColour (Colour (0xff120a06).withAlpha (alpha));
    g.strokePath (p, PathStrokeType (1.7f), AffineTransform::translation (0.3f, 0.6f));
    g.restoreState();
}

Path textPath (const Font& f, const String& s)
{
    GlyphArrangement a;
    a.addLineOfText (f, s, 0, 0);
    Path p;
    a.createPath (p);
    return p;
}

Path straightText (const Font& f, const String& s, float cx, float baseline)
{
    auto p = textPath (f, s);
    p.applyTransform (AffineTransform::translation (cx - p.getBounds().getCentreX(), baseline));
    return shaky (p, 0.35f, cx);
}

// Texto em arco: por cima (bottom = false) ou por baixo do circulo, sempre lido da esquerda pra direita
Path arcText (const Font& f, const String& s, Point<float> c, float radius, bool bottom, float spacing)
{
    GlyphArrangement a;
    a.addLineOfText (f, s, 0, 0);
    const int n = a.getNumGlyphs();
    if (n == 0) return {};
    const float total = a.getGlyph (n - 1).getRight() + spacing * (float) (n - 1);
    // o meio da altura da letra define o arco, nao a linha de base
    const float mid = bottom ? radius - 7.0f : radius + 7.0f;
    // o valor tem que caber no vao da escala
    if (bottom && total / mid > 1.42f)
        return arcText (f.withHeight (f.getHeight() * 1.38f * mid / total), s, c, radius, bottom, spacing);
    Path out;
    for (int i = 0; i < n; ++i)
    {
        auto& gl = a.getGlyph (i);
        Path p;
        gl.createPath (p);
        const float half = (gl.getRight() - gl.getLeft()) * 0.5f;
        const float along = gl.getLeft() + half + spacing * (float) i - total * 0.5f;
        const float ang = along / mid * (bottom ? -1.0f : 1.0f);
        p.applyTransform (AffineTransform::translation (-gl.getLeft() - half, bottom ? radius : -radius).rotated (ang).translated (c));
        out.addPath (p);
    }
    return shaky (out, 0.35f, radius);
}

// Olho de torta. lid: 0 aberto, 1 fechado
void eye (Graphics& g, float x, float y, float rx, float ry, Point<float> look, float lid, Colour skin)
{
    const auto ball = shaky (oval (x, y, rx, ry), 0.4f, x);
    if (lid >= 0.95f)
    {
        ink (g, ball, skin.darker (0.12f), 3.0f);
        Path p;
        p.startNewSubPath (x - rx, y + ry * 0.15f);
        p.quadraticTo (x, y + ry * 0.95f, x + rx, y + ry * 0.15f);
        line (g, p, 3.0f);
        return;
    }
    g.setColour (kWhite);
    g.fillPath (ball);
    g.saveState();
    g.reduceClipRegion (ball);
    const float px = x + look.x * rx * 0.36f, py = y + look.y * ry * 0.36f, r = rx * 0.62f;
    g.setColour (kInk);
    g.fillPath (oval (px, py, r, r * 1.45f));
    Path cut;
    cut.addTriangle (px, py, px + r * 1.2f, py - r * 1.3f, px + r * 1.4f, py - r * 0.1f);
    g.setColour (kWhite);
    g.fillPath (cut);
    if (lid > 0.02f)
    {
        const float edge = y - ry + 2 * ry * lid;
        g.setColour (skin.darker (0.12f));
        g.fillRect (x - rx, y - ry, rx * 2, edge - y + ry);
        Path p;
        p.addLineSegment ({ x - rx, edge, x + rx, edge }, 0.1f);
        line (g, p, 3.0f);
    }
    g.restoreState();
    line (g, ball, 3.0f);
}

void shade (Graphics& g, const Path& p)
{
    const auto b = p.getBounds();
    ColourGradient gr (Colours::white.withAlpha (0.42f), b.getX() + b.getWidth() * 0.32f, b.getY() + b.getHeight() * 0.26f,
                       Colour (0x603a1504), b.getX() + b.getWidth() * 0.32f, b.getBottom() + b.getHeight() * 0.1f, true);
    gr.addColour (0.42, Colours::white.withAlpha (0.0f));
    g.setGradientFill (gr);
    g.fillPath (p);
}

void snore (Graphics& g, const MareLook& look, float x, float y, float s)
{
    for (int i = 0; i < 2; ++i)
    {
        auto p = textPath (look.text (s * (1.0f + 0.35f * (float) i)), "z");
        p.applyTransform (AffineTransform::rotation (-0.2f).translated (x + (float) i * s * 0.6f, y - (float) i * s * 0.6f));
        line (g, p, 4.0f);
        g.setColour (kWhite);
        g.fillPath (p);
    }
}
}

//==============================================================================
MareLook::MareLook()
    : face (Typeface::createSystemTypefaceFor (BinaryData::NationalParkExtraBold_ttf, BinaryData::NationalParkExtraBold_ttfSize))
{
    setColour (PopupMenu::backgroundColourId, kCream);
    setColour (PopupMenu::textColourId, kInk);
    setColour (PopupMenu::highlightedBackgroundColourId, kRed);
    setColour (PopupMenu::highlightedTextColourId, kWhite);
}

//==============================================================================
bool FaceKnob::hitTest (int x, int y) { return Point<int> (x, y).getDistanceFrom ({ 66, 98 }) < 66; }

void FaceKnob::paint (Graphics& g)
{
    const Point<float> c (66, 98);
    const float v = (float) valueToProportionOfLength (getValue());
    const float ang = (-0.75f + 1.5f * v) * pi;
    const Point<float> dir (std::sin (ang), -std::cos (ang));
    static const Colour skins[] = { kGreen, kRed, kPink, kTeal, kCream, kBrown };
    const Colour skin = skins[who];
    const float cx = c.x, cy = c.y;

    // escala
    for (int k = 0; k < 11; ++k)
    {
        const float a = (-0.75f + 0.15f * (float) k) * pi;
        const bool big = k % 5 == 0;
        Path p;
        p.startNewSubPath (c.getPointOnCircumference (57, a));
        p.lineTo (c.getPointOnCircumference (big ? 65.0f : 61.5f, a));
        line (g, p, big ? 4.6f : 3.4f);
    }
    g.setColour (kShadow);
    g.fillEllipse (cx - 45, cy - 38, 98, 95);

    // borda de tampinha, gira com o valor
    Path rim;
    const int n = 16;
    for (int k = 0; k <= n * 2; ++k)
    {
        const auto p = c.getPointOnCircumference (k % 2 ? 50.5f : 45.5f, ang + pi * (float) k / n);
        if (k == 0) rim.startNewSubPath (p);
        else if (k % 2 == 0) rim.quadraticTo (c.getPointOnCircumference (52.5f, ang + pi * (float) (k - 1) / n), p);
    }
    rim.closeSubPath();
    ink (g, shaky (rim, 0.5f), who == tone ? kCream : kTealDark, 5.5f);

    const auto head = shaky (oval (cx, cy, 39, 39), 0.6f, (float) who);
    g.setColour (skin);
    g.fillPath (head);
    if (who == mix)
    {   // a parte molhada sobe com o Mix
        g.saveState();
        g.reduceClipRegion (head);
        Path water;
        const float top = cy + 40 - 80 * v;
        water.startNewSubPath (cx - 42, top);
        for (int i = 0; i <= 20; ++i) water.lineTo (cx - 42 + 4.2f * (float) i, top + 2.4f * std::sin ((float) i * 0.95f));
        water.lineTo (cx + 42, cy + 42); water.lineTo (cx - 42, cy + 42); water.closeSubPath();
        ink (g, water, kTeal.brighter (0.15f), 3.0f);
        g.restoreState();
    }
    shade (g, head);
    line (g, head, 5.0f);

    // olhos
    float lid = 0;
    if (who == rate)  lid = idle ? 0.55f : 0.5f * (1 - v);
    if (who == color) lid = 0.18f + 0.35f * v;
    if (who == tone)  lid = 0.5f * (1 - v);
    if (idle) lid = jmax (lid, 0.5f);
    if (asleep) lid = 1;
    const float grow = who == output ? 1.0f + 0.12f * v : 1.0f;
    for (float s : { -1.0f, 1.0f })
        eye (g, cx + s * 13, cy - 13, 9.5f * grow, 13 * grow, dir, lid, skin);

    // boca
    Path m;
    if (asleep)
    {
        ink (g, shaky (oval (cx, cy + 21, 5, 4), 0.3f), kInk, 3.0f);
    }
    else switch (who)
    {
        case rate:
        {
            const float w = 13 + 5 * v;
            if (idle || v < 0.55f) { m.startNewSubPath (cx - w, cy + 19); m.quadraticTo (cx, cy + 19 + (idle ? 7.0f : 6.0f - 14.0f * v), cx + w, cy + 19); line (g, m, 4.2f); }
            else
            {   // dentes cerrados
                m.addRoundedRectangle (cx - w, cy + 13, 2 * w, 14, 6);
                ink (g, shaky (m, 0.4f), kWhite, 4.0f);
                Path t;
                for (float x = cx - w + 8; x < cx + w - 3; x += 8) { t.startNewSubPath (x, cy + 14); t.lineTo (x, cy + 26); }
                t.startNewSubPath (cx - w, cy + 20); t.lineTo (cx + w, cy + 20);
                line (g, t, 2.0f);
            }
            if (! idle)
                for (int i = 0; i < jmin (3, (int) (v * 4)); ++i)
                {
                    const float x = cx + (i == 1 ? -30.0f : 31.0f - 6 * (float) i), y = cy - 24 + 9 * (float) i;
                    Path d;
                    d.startNewSubPath (x, y); d.quadraticTo (x + 8, y + 11, x, y + 13); d.quadraticTo (x - 8, y + 11, x, y); d.closeSubPath();
                    ink (g, d, Colour (0xffcfe8e2), 2.4f);
                }
            break;
        }
        case range:
        {
            const float w = 11 + 11 * v, h = 4 + 21 * v;
            m.startNewSubPath (cx - w, cy + 11); m.quadraticTo (cx, cy + 16, cx + w, cy + 11);
            m.quadraticTo (cx + w * 0.8f, cy + 11 + h, cx, cy + 11 + h); m.quadraticTo (cx - w * 0.8f, cy + 11 + h, cx - w, cy + 11); m.closeSubPath();
            g.setColour (kInk); g.fillPath (m);
            g.saveState(); g.reduceClipRegion (m);
            g.setColour (kWhite); g.fillRect (cx - w, cy + 8, 2 * w, 5.0f + 4 * v);
            g.setColour (kPink); g.fillEllipse (cx - 9, cy + 7 + h, 18, 10);
            g.restoreState();
            line (g, m, 4.0f);
            break;
        }
        case color:
            m.startNewSubPath (cx - 12, cy + 17); m.quadraticTo (cx, cy + 21 + 9 * v, cx + 12, cy + 17);
            line (g, m, 4.2f);
            g.setColour (kRed.withAlpha (0.12f + 0.75f * v));
            for (float s : { -1.0f, 1.0f }) g.fillEllipse (cx + s * 26 - 7.5f, cy + 1, 15, 14);
            break;
        case tone:
            ink (g, shaky (oval (cx, cy + 21, 9 - 4 * v, 5 + 4 * v), 0.3f), kInk, 3.5f);
            break;
        case mix:
            m.startNewSubPath (cx - 16, cy + 17); m.quadraticTo (cx - 8, cy + 27, cx, cy + 20); m.quadraticTo (cx + 8, cy + 13, cx + 16, cy + 23);
            line (g, m, 4.2f);
            break;
        case output:
        {
            const float h = 3 + 12 * v, w = 8 + 7 * v;
            const auto o = oval (cx, cy + 20, w, h);
            g.setColour (kInk); g.fillPath (o);
            g.saveState(); g.reduceClipRegion (o);
            g.setColour (kRed); g.fillEllipse (cx - w * 0.8f, cy + 20 + h * 0.25f, w * 1.6f, h * 1.4f);
            g.restoreState();
            line (g, shaky (o, 0.4f), 4.2f);
            break;
        }
    }

    // nariz = ponteiro
    const Colour noseCol = who == range ? kCream : kRed;
    const auto tip = c + dir * 41.0f;
    Path nose;
    nose.startNewSubPath (cx, cy + 5);
    nose.lineTo (tip);
    line (g, nose, 14.5f);
    line (g, nose, 6.5f, noseCol);
    ink (g, shaky (oval (tip.x, tip.y, 11.5f, 11.5f), 0.4f), noseCol, 5.0f);
    g.setColour (kWhite);
    g.fillEllipse (tip.x - 6.5f, tip.y - 7, 5.5f, 5.5f);
    if (asleep) snore (g, *look, cx + 16, cy + 8, 15);

    // nome e valor fecham o circulo
    engrave (g, arcText (look->text (25), label, c, 71, false, 1.3f));
    const auto t = idle ? idleText : getTextFromValue (getValue());
    engrave (g, arcText (look->text (25), t, c, 80, true, 0.9f), asleep ? 0.55f : 1.0f);
}

//==============================================================================
void GloveSwitch::paintButton (Graphics& g, bool, bool)
{
    const bool on = getToggleState();
    const float a = isEnabled() ? 1.0f : 0.45f;
    g.beginTransparencyLayer (a);
    g.addTransform (AffineTransform::scale (0.76f).translated ((float) getWidth() * 0.5f, 66));
    g.setColour (kShadow);
    g.fillEllipse (-30, -11, 68, 38);
    ink (g, shaky (oval (0, 0, 33, 18), 0.8f), ring, 6);
    g.setColour (kInk);
    g.fillEllipse (-19, -8, 38, 16);
    const auto t = on ? AffineTransform() : AffineTransform::verticalFlip (0.0f);
    const auto draw = [&] (const char* d, Colour c, float w) { auto p = svg (d); p.applyTransform (t); ink (g, shaky (p, 0.6f), c, w); };
    const auto pen = [&] (const char* d, float w, Colour c) { auto p = svg (d); p.applyTransform (t); line (g, shaky (p, 0.6f), w, c); };
    pen ("M0 0C-9 -12 9 -20 0 -36", 17, kInk);
    pen ("M0 0C-9 -12 9 -20 0 -36", 7, kTealDark);
    draw ("M-15 -46C-27 -52 -25 -72 -13 -74C-10 -84 3 -84 5 -77C14 -81 22 -73 19 -64C24 -56 18 -46 14 -45Q0 -39 -15 -46Z", kWhite, 5);
    draw ("M-17 -36Q0 -29 17 -36L16 -46Q0 -40 -16 -46Z", kWhite, 4.5f);
    pen ("M-13 -73C-15 -66 -12 -62 -8 -61M4 -76C2 -69 4 -64 8 -63", 4, kInk);
    draw ("M-22 -58C-33 -58 -36 -72 -28 -75C-21 -77 -17 -69 -14 -62Z", kWhite, 4.5f);
    g.endTransparencyLayer();
}

void Stomp::paintButton (Graphics& g, bool, bool down)
{
    const bool off = getToggleState();
    const float squash = down ? 14.0f : (off ? 8.0f : 0.0f);
    const Colour red = off ? kRed.interpolatedWith (Colour (0xff6b4a3a), 0.45f) : kRed;
    g.addTransform (AffineTransform::translation (-700, -388).scaled (0.88f));
    g.setColour (kShadow);
    g.fillEllipse (712, 444, 148, 84);
    ink (g, shaky (oval (780, 476, 72, 40), 0.9f), kTealDark, 7);
    g.setColour (kInk);
    g.fillEllipse (720, 436, 120, 60);
    auto dome = svg ("M728 456C724 412 748 394 780 394C812 394 836 412 832 456C832 484 728 484 728 456Z");
    dome.applyTransform (AffineTransform::scale (1.0f + squash * 0.003f, 1.0f - squash * 0.012f, 780, 478));
    dome = shaky (dome, 0.8f);
    g.setColour (red); g.fillPath (dome);
    shade (g, dome);
    line (g, dome, 7);
    const float y = squash * 0.55f;
    for (float s : { -1.0f, 1.0f })
        eye (g, 780 + s * 14, 430 + y, 11, 16 - squash * 0.35f, { -s * 0.2f, -0.4f }, off ? 1.0f : (down ? 0.75f : 0.22f), red);
    Path m;
    m.startNewSubPath (759, 456 + y); m.quadraticTo (780, (off ? 460.0f : 472.0f) + y, 801, 456 + y);
    line (g, m, 5);
    Path shine = svg ("M741 422Q746 406 762 402");
    shine.applyTransform (AffineTransform::translation (0, y));
    line (g, shine, 6, Colours::white.withAlpha (0.8f));
}

//==============================================================================
Ribbon::Ribbon (RangedAudioParameter& p) : att (p, [this] (float v) { index = roundToInt (v); repaint(); })
{
    setTitle ("Bars");
    setMouseCursor (MouseCursor::PointingHandCursor);
    att.sendInitialUpdate();
}

void Ribbon::set (int i) { att.setValueAsCompleteGesture ((float) jlimit (0, MareProcessor::divisionNames.size() - 1, i)); }

void Ribbon::mouseUp (const MouseEvent& e)
{
    if (! isEnabled() || ! e.mouseWasClicked()) return;
    if (e.x < getWidth() / 3) return set (index - 1);
    if (e.x > getWidth() * 2 / 3) return set (index + 1);
    PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    for (int i = 0; i < MareProcessor::divisionNames.size(); ++i)
        menu.addItem (i + 1, MareProcessor::divisionNames[i], true, i == index);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<Ribbon> (this)] (int r)
    {
        if (safe != nullptr && r > 0) safe->set (r - 1);
    });
}

void Ribbon::paint (Graphics& g)
{
    g.beginTransparencyLayer (isEnabled() ? 1.0f : 0.45f);
    g.addTransform (AffineTransform::translation ((float) getWidth() * 0.5f, 42));
    ink (g, shaky (svg ("M-62 -8L-40 -14L-40 26L-64 30L-52 12ZM62 -8L40 -14L40 26L64 30L52 12Z")), Colour (0xffa23320), 5);
    ink (g, shaky (svg ("M-50 -24Q0 -36 50 -24L50 17Q0 5 -50 17Z")), kRed, 5.5f);
    const auto name = MareProcessor::divisionNames[index].upToFirstOccurrenceOf (" ", false, false);
    auto t = straightText (look->text (name.length() > 1 ? 26.0f : 34.0f), name, 0, name.length() > 1 ? 3.0f : 6.0f);
    line (g, t, 5);
    g.setColour (kCream);
    g.fillPath (t);
    const int last = MareProcessor::divisionNames.size() - 1;
    if (index > 0)    ink (g, svg ("M-31 -5l-10 -6l0 12Z"), kCream, 2.5f);
    if (index < last) ink (g, svg ("M31 -5l10 -6l0 12Z"), kCream, 2.5f);
    g.endTransparencyLayer();
}

//==============================================================================
static constexpr float seaX = 22, seaW = 836;

float Sea::surface (double ph) const
{
    if (value ("bypass") > 0.5f) return 116;
    const bool m = value ("matrix") > 0.5f;
    const double r = value ("range"), lo = mare::Flanger::targetDelayMs (r, m, 0.0), hi = mare::Flanger::targetDelayMs (r, m, 0.5);
    // Mesmos extremos e mesmo tempo do LFO, com a curva arredondada pra parecer mar
    const double d = lo + (hi - lo) * (0.5 - 0.5 * std::cos (2.0 * mare::kPi * ph));
    return 130.0f - 68.0f * (float) std::pow (d / mare::kDelayMaxMs, 0.7);
}

Rectangle<int> Sea::boatArea() const
{
    const float x = seaX + seaW * (float) phase;
    return Rectangle<float> (120, 100).withCentre ({ x, surface (phase) - 20 }).toNearestInt();
}

void Sea::tick()
{
    phase = value ("matrix") > 0.5f ? 0.5 : (double) proc.phaseForUi.load();
    const auto now = boatArea();
    String k;
    for (auto* id : { "range", "matrix", "sync", "division", "bypass" }) k << value (id) << "|";
    if (k != key) { key = k; cache = {}; repaint(); }
    else if (now != lastBoat) { repaint (lastBoat); repaint (now); }
    lastBoat = now;
}

void Sea::drawSea (Graphics& g)
{
    const bool off = value ("bypass") > 0.5f;
    const float chop = off ? 0.35f : 1.0f;
    const auto band = [&] (float dy, float h, Colour c, Colour hi, float amp, float seed)
    {
        Path p, foam;
        const int n = 209;
        for (int i = 0; i <= n; ++i)
        {
            const float ph = (float) i / (float) n, x = seaX + seaW * ph, y = surface (ph) + dy + chop * amp * std::sin (ph * 46 + seed);
            i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
            if (i % 11 == 4 && i < n - 8) { foam.startNewSubPath (x, surface (ph) + dy + h * 0.52f); foam.quadraticTo (x + 9, surface (ph) + dy + h * 0.52f - 7, x + 20, surface (ph + 0.024) + dy + h * 0.52f); }
        }
        for (int i = n; i >= 0; --i) { const float ph = (float) i / (float) n; p.lineTo (seaX + seaW * ph, surface (ph) + dy + h + chop * amp * 0.6f * std::sin (ph * 40 + seed + 1)); }
        p.closeSubPath();
        ink (g, shaky (p, 0.7f), off ? c.interpolatedWith (Colour (0xff9a7a4a), 0.4f) : c, 5);
        line (g, foam, 2.8f, hi.withAlpha (0.7f));
    };
    band (0, 33, kTeal, Colour (0xff8fc9bd), 2.4f, 0);
    band (31, 24, kCream, Colours::white, 2.2f, 2);
    band (53, 18, kRed, Colour (0xffeb8a6b), 1.8f, 4);

    if (! off)
        for (float x : { 158.0f, 330.0f, 648.0f, 772.0f })
        {
            const float ph = (x - seaX) / seaW;
            const auto t = AffineTransform::scale (0.52f).translated (x, surface (ph) + 7);
            auto body = svg ("M-46 8C-40 -16 -22 -40 4 -40C28 -40 38 -20 26 -8C18 0 4 -4 6 -14C-4 -8 -2 10 18 12"),
                 cap = svg ("M4 -40C28 -40 38 -20 26 -8C18 0 4 -4 6 -14C-8 -14 -18 -20 -20 -31C-14 -38 -6 -40 4 -40Z");
            body.applyTransform (t); cap.applyTransform (t);
            g.setColour (kTeal); g.fillPath (body);
            line (g, body, 4.2f);
            ink (g, cap, kWhite, 3.6f);
        }

    const double beats = MareProcessor::divisionBeats[jlimit (0, 6, (int) value ("division"))];
    if (value ("sync") > 0.5f && value ("matrix") < 0.5f && ! off && beats > 1)
        for (int b = 0; b < (int) beats; ++b)
        {
            const double ph = b / beats;
            const float x = seaX + seaW * (float) ph;
            if (b % 4 == 0 && beats >= 4)
            {
                const float cx = b == 0 ? x + 20 : x, cy = surface ((cx - seaX) / seaW) + 16;
                ink (g, shaky (oval (cx, cy, 16, 16), 0.5f, cx), kCream, 4.4f);
                g.setColour (kInk);
                g.fillPath (straightText (look->text (21), String (b / 4 + 1), cx, cy + 7.5f));
            }
            else if (beats <= 16)
                ink (g, oval (x, surface (ph) + 17, 4.5f, 4.5f), kCream, 3.0f);
        }
}

void Sea::paint (Graphics& g)
{
    const float s = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (cache.isNull() || std::abs ((float) cache.getWidth() - (float) getWidth() * s) > 1.5f)
    {
        cache = Image (Image::ARGB, roundToInt ((float) getWidth() * s), roundToInt ((float) getHeight() * s), true);
        Graphics cg (cache);
        cg.addTransform (AffineTransform::scale (s));
        drawSea (cg);
    }
    g.drawImage (cache, getLocalBounds().toFloat());

    // barco
    const bool off = value ("bypass") > 0.5f;
    const float y = surface (phase), slope = (surface (jmin (1.0, phase + 0.02)) - surface (jmax (0.0, phase - 0.02))) / (seaW * 0.04f);
    g.addTransform (AffineTransform::scale (0.86f).rotated (std::atan (slope)).translated (seaX + seaW * (float) phase, y + 5));
    const auto hull = shaky (svg ("M-42 -34Q0 -44 42 -36Q40 8 12 14Q-24 18 -36 -2Q-44 -16 -42 -34Z"), 0.6f);
    ink (g, svg ("M-8 -36L-8 -56L12 -56L12 -36Z"), kRed, 5);
    line (g, svg ("M-10 -51H14"), 6);
    if (! off)
        for (auto [x, yy, r] : { std::tuple { -14.0f, -66.0f, 6.5f }, { -27.0f, -67.0f, 5.0f }, { -38.0f, -64.0f, 3.2f } })
            ink (g, oval (x, yy, r, r), kWhite, 3.2f);
    g.setColour (kCream); g.fillPath (hull);
    g.saveState();
    g.reduceClipRegion (hull);
    g.setColour (kRed); g.fillPath (svg ("M-50 -9Q0 4 50 -11L50 30L-50 30Z"));
    g.restoreState();
    line (g, hull, 5.5f);
    eye (g, -5, -22, 8, 11, { 0.7f, 0 }, off ? 1.0f : 0.0f, kCream);
    eye (g, 14, -22, 8, 11, { 0.7f, 0 }, off ? 1.0f : 0.0f, kCream);
    line (g, svg (off ? "M-1 -4h12" : "M-7 -5Q7 9 23 -7"), 4);
    if (off) snore (g, *look, 20, -44, 20);
}

//==============================================================================
MareFace::MareFace (MareProcessor& p)
    : proc (p),
      background (ImageCache::getFromMemory (BinaryData::fundo_jpg, BinaryData::fundo_jpgSize)),
      grain (Image::ARGB, 256, 256, true),
      sea (p), division (*p.state.getParameter ("division"))
{
    setLookAndFeel (&look);
    {
        Image::BitmapData px (grain, Image::BitmapData::writeOnly);
        Random r (7);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x)
                px.setPixelColour (x, y, r.nextBool() ? Colour (0xff2a1408).withAlpha (r.nextFloat() * 0.12f)
                                                      : Colours::white.withAlpha (r.nextFloat() * 0.07f));
    }
    sea.look = &look;
    addAndMakeVisible (sea);
    sea.setBounds (0, 200, W, 214);

    static const char* ids[]   = { "rate", "range", "color", "tone", "mix", "output" };
    for (int i = 0; i < 6; ++i)
    {
        auto& k = knobs[i];
        k.who = (FaceKnob::Who) i;
        k.look = &look;
        k.label = ids[i];
        k.setTitle (p.state.getParameter (ids[i])->getName (32));
        k.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        k.setBounds (44 + 132 * i, 24, FaceKnob::W, FaceKnob::H);
        addAndMakeVisible (k);
        knobAtt[i] = std::make_unique<APVTS::SliderAttachment> (p.state, ids[i], k);
    }

    matrix.setTitle ("Filter Matrix");  matrix.ring = kRed;
    sync.setTitle ("Sync");             sync.ring = kGreen;
    bypass.setTitle ("Bypass");
    division.look = &look;
    for (Component* c : std::initializer_list<Component*> { &matrix, &sync, &bypass, &division }) addAndMakeVisible (*c);
    matrix.setBounds (372, 384, 76, 128);
    sync.setBounds (464, 384, 76, 128);
    division.setBounds (556, 424, 136, 84);
    bypass.setBounds (698, 392, 152, 146);
    matrixAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "matrix", matrix);
    syncAtt   = std::make_unique<APVTS::ButtonAttachment> (p.state, "sync", sync);
    bypassAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "bypass", bypass);
    setSize (W, H);
    timerCallback();
    startTimerHz (40);
}

MareFace::~MareFace() { stopTimer(); setLookAndFeel (nullptr); }

void MareFace::timerCallback()
{
    const bool m = value ("matrix") > 0.5f, s = value ("sync") > 0.5f, off = value ("bypass") > 0.5f;
    for (int i = 0; i < 6; ++i)
    {
        auto& k = knobs[i];
        const bool idle = i == 0 && (m || s);
        const String t = m ? "off" : "synced";
        if (k.asleep != off || k.idle != idle || k.idleText != t) { k.asleep = off; k.idle = idle; k.idleText = t; k.setEnabled (! idle); k.repaint(); }
    }
    sync.setEnabled (! m);
    division.setEnabled (! m && s);
    sea.tick();
}

void MareFace::paint (Graphics& g)
{
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (background, getLocalBounds().toFloat());
    engrave (g, straightText (look.text (22), "matrix", 410, 530));
    engrave (g, straightText (look.text (22), "sync", 502, 530));
    engrave (g, straightText (look.text (22), "bars", 624, 530));
}

void MareFace::paintOverChildren (Graphics& g)
{
    g.setTiledImageFill (grain, 0, 0, 1.0f);
    g.fillRect (20, 26, W - 40, H - 48);
}

//==============================================================================
MareEditor::MareEditor (MareProcessor& p) : AudioProcessorEditor (p), proc (p), face (p)
{
    addAndMakeVisible (face);
    setResizable (true, true);
    setResizeLimits (528, 336, 1760, 1120);
    getConstrainer()->setFixedAspectRatio ((double) MareFace::W / MareFace::H);
    const int w = jlimit (528, 1760, (int) p.state.state.getProperty ("largura", MareFace::W));
    setSize (w, roundToInt (w * MareFace::H / (double) MareFace::W));
}

void MareEditor::resized()
{
    face.setTransform (AffineTransform::scale ((float) getWidth() / MareFace::W, (float) getHeight() / MareFace::H));
    proc.state.state.setProperty ("largura", getWidth(), nullptr);
}
