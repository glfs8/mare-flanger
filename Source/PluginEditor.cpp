#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
using namespace juce;

// Altura do desenho do mar. E so a figura (as ondas de massinha foram renderizadas nela);
// o tempo de delay de verdade vem de mare::Flanger
double pictureHeight (double range, bool matrix, double phase)
{
    const double ratio = 8.83 / 0.20;
    if (matrix) return 0.20 * std::pow (ratio, range) / 8.83;
    const double centre = std::sqrt (0.20 * 8.83), spread = std::pow (ratio, 0.5 * range);
    const double lo = centre / spread, hi = centre * spread;
    return (lo + (hi - lo) * (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * phase))) / 8.83;
}

const Colour kInk (0xff1d1410), kCream (0xfff6e7c4), kWhite (0xfffffaf0), kPink (0xffd98c86), kGreen (0xff8b9a4a), kBrown (0xffb8742f), kShadow (0x80502a0c);
// Cores da paleta em uso. Cada paint() chama use() antes de desenhar (tudo na thread de interface)
Colour kPanel, kTeal, kTealDark, kRed;
void use (const MareLook& l)
{
    const auto& t = themes::all[l.theme];
    kPanel = Colour (t.panel); kTeal = Colour (t.sea); kRed = Colour (t.red);
    kTealDark = kTeal.interpolatedWith (Colours::black, 0.38f);
}

// Ajustes vindos das bancadas de design
constexpr float kLetter = 18.0f;                              // cartoon
constexpr float kClayLetter = 16.0f, kClayDepth = 0.3f;       // massinha, em maiusculas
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
    g.setColour (Colour (0xff2b170d).withAlpha (alpha));
    g.fillPath (p);
}

// Letra riscada na massinha: fundo escuro, parede iluminada e brilho na borda de baixo
void carve (Graphics& g, const Path& p, const Theme& t, float alpha = 1.0f)
{
    const Colour panel (t.panel), tone = panel.interpolatedWith (Colours::black, 0.72f).interpolatedWith (Colour (t.sea).interpolatedWith (Colours::black, 0.4f), 0.65f);
    const Colour deep = panel.interpolatedWith (tone.interpolatedWith (Colours::black, 0.35f), jmin (1.0f, t.ink + 0.2f)), ground = panel.interpolatedWith (tone, t.ink);
    g.setColour (panel.interpolatedWith (Colours::white, 0.6f).withAlpha (0.75f * alpha));
    g.fillPath (p, AffineTransform::translation (kClayDepth, 1.35f * kClayDepth));
    g.setColour (deep.withAlpha (alpha));
    g.fillPath (p);
    g.saveState();
    g.reduceClipRegion (p);
    g.setColour (ground.withAlpha (alpha));
    g.fillPath (p, AffineTransform::translation (kClayDepth, 1.3f * kClayDepth));
    g.restoreState();
}

// A camera do render tem perspectiva: leva um ponto do painel pra tela
Point<float> onClay (float x, float y)
{
    static constexpr float map[][2] = { { 0, 4.53f }, { 126, 127.83f }, { 280, 280 }, { 450, 449.91f }, { 560, 560.95f } };
    int i = 0;
    while (i < 3 && y > map[i + 1][0]) ++i;
    return { 440 + (x - 440) * (0.988f + 0.0197f * y / 560), jmap (y, map[i][0], map[i + 1][0], map[i][1], map[i + 1][1]) };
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
    : face (Typeface::createSystemTypefaceFor (BinaryData::MargarineRegular_ttf, BinaryData::MargarineRegular_ttfSize))
{
    setColour (PopupMenu::backgroundColourId, kCream);
    setColour (PopupMenu::textColourId, kInk);
    setColour (PopupMenu::highlightedBackgroundColourId, kRed);
    setColour (PopupMenu::highlightedTextColourId, kWhite);
}

//==============================================================================
bool FaceKnob::hitTest (int x, int y) { return Point<int> (x, y).getDistanceFrom (look->clay ? Point<int> (70, 80) : Point<int> (66, 98)) < 64; }

void FaceKnob::place (int i)
{
    if (look->clay) setBounds (roundToInt (110 + 132 * i + (i - 2.5f) * 0.6f) - 68, 46, 148, 180);
    else            setBounds (44 + 132 * i, 24, 132, 184);
}

void FaceKnob::paintClay (Graphics& g)
{
    const float v = (float) valueToProportionOfLength (getValue());
    const auto prefix = String (asleep ? "z" : (idle ? "i" : "k")) + String ((int) who) + "_";
    const auto c = onClay (110.0f + 132.0f * (float) who, 126) - getPosition().toFloat();
    const auto t = (idle ? idleText : getTextFromValue (getValue())).toUpperCase();
    carve (g, arcText (look->text (kClayLetter), t, c, 81, true, 1.0f), themes::all[look->theme], asleep ? 0.5f : 1.0f);
    look->pieces.draw (g, look->pieces.frame (prefix, v), 0, 0);
}

void FaceKnob::paint (Graphics& g)
{
    use (*look);
    if (look->clay) return paintClay (g);
    const Point<float> c (66, 98);
    const float v = (float) valueToProportionOfLength (getValue());
    const float ang = (-0.75f + 1.5f * v) * pi;
    const Point<float> dir (std::sin (ang), -std::cos (ang));
    const Colour skins[] = { kGreen, kRed, kPink, kTeal, kCream, kBrown };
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
        ink (g, water, kTeal.interpolatedWith (Colours::white, 0.15f), 3.0f);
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
    engrave (g, arcText (look->text (kLetter), label, c, 71, false, 1.3f));
    const auto t = idle ? idleText : getTextFromValue (getValue());
    engrave (g, arcText (look->text (kLetter), t, c, 80, true, 0.9f), asleep ? 0.55f : 1.0f);
}

//==============================================================================
void GloveSwitch::paintButton (Graphics& g, bool, bool)
{
    use (*look);
    const bool on = getToggleState();
    if (look->clay)
    {
        g.beginTransparencyLayer (isEnabled() ? 1.0f : 0.6f);
        look->pieces.draw (g, String (green ? "syn" : "mat") + (on ? "1" : "0"), 0, 0);
        g.endTransparencyLayer();
        return;
    }
    const Colour ring = green ? kGreen : kRed;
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
    use (*look);
    const bool off = getToggleState();
    if (look->clay) return look->pieces.draw (g, down ? "std" : (off ? "stz" : "st"), 0, 0);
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
    use (*look);
    if (look->clay)
    {
        g.beginTransparencyLayer (isEnabled() ? 1.0f : 0.6f);
        look->pieces.draw (g, "sel" + String (index), 22, 16);
        g.endTransparencyLayer();
        return;
    }
    g.beginTransparencyLayer (isEnabled() ? 1.0f : 0.45f);
    g.addTransform (AffineTransform::translation ((float) getWidth() * 0.5f, 42));
    ink (g, shaky (svg ("M-62 -8L-40 -14L-40 26L-64 30L-52 12ZM62 -8L40 -14L40 26L64 30L52 12Z")), kRed.interpolatedWith (Colours::black, 0.2f), 5);
    ink (g, shaky (svg ("M-50 -24Q0 -36 50 -24L50 17Q0 5 -50 17Z")), kRed, 5.5f);
    const auto name = MareProcessor::divisionNames[index].upToFirstOccurrenceOf (" ", false, false);
    auto t = straightText (look->text (name.length() > 1 ? 28.0f : 36.0f), name, 0, name.length() > 1 ? 4.0f : 7.0f);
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

// Na massinha o mar tem alturas fixas, uma por render
int Sea::level() const { return look->pieces.frame ("sea", value ("range")).getTrailingIntValue(); }

float Sea::surface (double ph) const
{
    if (value ("bypass") > 0.5f) return look->clay ? 118.0f : 116.0f;
    const bool m = value ("matrix") > 0.5f;
    double r = value ("range");
    if (look->clay && ! m) r = level() / (double) look->pieces.frame ("sea", 1.0f).getTrailingIntValue();
    const float h = (float) std::pow (pictureHeight (r, m, ph), 0.7);
    return look->clay ? 135.0f - 78.0f * h : 130.0f - 68.0f * h;
}

bool Sea::twoBoats() const { return value ("width") > 0.5f && value ("matrix") < 0.5f && proc.getMainBusNumOutputChannels() > 1; }

double Sea::otherPhase() const
{
    const double p = phase + mare::Flanger::rightOffset (roundToInt (value ("width")));
    return p - std::floor (p);
}

Rectangle<int> Sea::boatArea (double ph) const
{
    const float x = seaX + seaW * (float) ph;
    return Rectangle<float> (150, 130).withCentre ({ x, surface (ph) - 20 }).toNearestInt();
}

void Sea::tick()
{
    phase = value ("matrix") > 0.5f ? 0.5 : (double) proc.phaseForUi.load();
    const auto now = boatArea (phase), other = twoBoats() ? boatArea (otherPhase()) : Rectangle<int>();
    String k (look->clay ? "c" : "d");
    k << look->theme;
    for (auto* id : { "range", "matrix", "sync", "division", "bypass", "width" }) k << value (id) << "|";
    if (k != key) { key = k; cache = {}; repaint(); }
    else
    {
        if (now != lastBoat)    { repaint (lastBoat); repaint (now); }
        if (other != lastOther) { repaint (lastOther); repaint (other); }
    }
    lastBoat = now;
    lastOther = other;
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
    band (0, 33, kTeal, kTeal.interpolatedWith (Colours::white, 0.5f), 2.4f, 0);
    band (31, 24, kCream, Colours::white, 2.2f, 2);
    band (53, 18, kRed, kRed.interpolatedWith (Colours::white, 0.4f), 1.8f, 4);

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

void Sea::paintClay (Graphics& g)
{
    auto& p = look->pieces;
    const bool off = value ("bypass") > 0.5f, flat = off || value ("matrix") > 0.5f;
    if (flat) p.draw (g, "flat", 0, 70 + surface (0) - 100, off);
    else      p.draw (g, p.frame ("sea", value ("range")), 0, 20);
    const auto at = [this] (float x, float dy) { const auto q = onClay (x, 200 + surface ((x - 14) / 852) + dy); return Point<float> (q.x, q.y - 200); };

    if (! off)
        for (float x : { 178.0f, 330.0f, 770.0f }) { const auto q = at (x, -13); p.draw (g, "foam", q.x - 40, q.y - 30); }

    const double beats = MareProcessor::divisionBeats[jlimit (0, 6, (int) value ("division"))];
    if (value ("sync") > 0.5f && ! flat && beats > 1)
        for (int b = 0; b < (int) beats; ++b)
        {
            const bool bar = b % 4 == 0 && beats >= 4;
            const auto q = at (14 + 852 * (float) (b / beats) + (b == 0 ? 26.0f : 0.0f), bar ? 1.0f : 4.0f);
            if (bar)
            {
                p.draw (g, "disc", q.x - 24, q.y - 24);
                const auto n = straightText (look->text (21), String (b / 4 + 1), q.x - 1, q.y + 6);
                g.setColour (Colours::white.withAlpha (0.7f));
                g.fillPath (n, AffineTransform::translation (0.8f, 1.0f));
                g.setColour (kTealDark);
                g.fillPath (n);
            }
            else if (beats <= 16) p.draw (g, "dot", q.x - 12, q.y - 12);
        }

    const auto sail = [&] (double ph)
    {
        const float slope = (surface (jmin (1.0, ph + 0.02)) - surface (jmax (0.0, ph - 0.02))) / (852 * 0.04f);
        const auto q = at (14 + 852 * (float) ph, -8);
        g.saveState();
        g.addTransform (AffineTransform::rotation (std::atan (slope)).translated (q));
        p.draw (g, off ? "boatz" : "boat", -60, -64);
        g.restoreState();
    };
    if (twoBoats()) sail (otherPhase());
    sail (phase);
}

void Sea::paint (Graphics& g)
{
    use (*look);
    if (look->clay) return paintClay (g);
    const float s = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (cache.isNull() || std::abs ((float) cache.getWidth() - (float) getWidth() * s) > 1.5f)
    {
        cache = Image (Image::ARGB, roundToInt ((float) getWidth() * s), roundToInt ((float) getHeight() * s), true);
        Graphics cg (cache);
        cg.addTransform (AffineTransform::scale (s));
        drawSea (cg);
    }
    g.drawImage (cache, getLocalBounds().toFloat());

    if (twoBoats()) drawBoat (g, otherPhase()); // canal direito
    drawBoat (g, phase);
}

void Sea::drawBoat (Graphics& g, double phase)
{
    Graphics::ScopedSaveState save (g);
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
StringArray LookBar::names (int item) const
{
    if (item == 0) { StringArray a; for (auto& t : themes::all) a.add (t.name); return a; }
    if (item == 1) return { "Cartoon", "Clay" };
    if (item == 2) return { "10.45 V", "10.31 V" }; // pico da varredura: esquema / pedal medido
    return { "Mono", "Stereo", "Ping" };
}

int LookBar::current (int item) const
{
    if (item == 0) return look->theme;
    if (item == 1) return look->clay ? 1 : 0;
    auto* p = item == 2 ? volts : width;
    return p != nullptr ? roundToInt (p->convertFrom0to1 (p->getValue())) : 0;
}

void LookBar::set (int item, int i)
{
    if (item == 0) return change (i, look->clay);
    if (item == 1) return change (look->theme, i == 1);
    auto* p = item == 2 ? volts : width;
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
    p->endChangeGesture();
    repaint();
}

void LookBar::paint (Graphics& g)
{
    use (*look);
    const auto& t = themes::all[look->theme];
    for (int item = 0; item < 4; ++item)
    {
        const float x = (float) starts[item];
        const int now = current (item);
        const auto disc = shaky (oval (x + 13, 13, 10, 10), 0.4f, (float) item);
        if (look->clay)
        {
            g.setColour (Colour (0x50101c1a));
            g.fillPath (disc, AffineTransform::translation (1.5f, 2.5f));
        }
        g.setColour (item == 2 ? kRed : (item == 3 ? kTeal : (look->clay ? kCream : kWhite)));
        g.fillPath (disc);
        if (item == 0)
        {   // potinho com as tres cores da paleta
            const Colour cols[] = { kPanel.interpolatedWith (Colours::white, 0.25f), kTeal, kRed };
            g.saveState();
            g.reduceClipRegion (disc);
            for (int i = 0; i < 3; ++i)
            {
                Path w;
                w.addPieSegment (x - 3, -3, 32, 32, (float) i * pi * 2 / 3, (float) (i + 1) * pi * 2 / 3, 0);
                g.setColour (cols[i]);
                g.fillPath (w);
            }
            g.restoreState();
        }
        if (look->clay) shade (g, disc); else line (g, disc, 2.6f);
        g.addTransform (AffineTransform::translation (x, 0));
        if (item == 1)
        {
            g.setColour (kInk);
            g.fillEllipse (8.6f, 8, 3, 5);
            g.fillEllipse (14.4f, 8, 3, 5);
            line (g, svg ("M8 16Q13 20 18 16"), 1.6f);
        }
        if (item == 2)
        {
            g.setColour (kWhite);
            g.fillPath (svg ("M14.5 5.5L8.5 14L12.5 14L11 20.5L17.5 11.5L13.3 11.5Z"));
        }
        if (item == 3)
        {   // mono: um ponto; stereo: dois; ping: um de cada lado, em alturas trocadas
            g.setColour (kWhite);
            const auto dot = [&g] (float cx, float cy) { g.fillEllipse (cx - 2.6f, cy - 2.6f, 5.2f, 5.2f); };
            if (now == 0) dot (13, 13);
            if (now == 1) { dot (9, 13); dot (17, 13); }
            if (now == 2) { dot (9, 9.5f); dot (17, 16.5f); }
        }
        const auto name = names (item)[now];
        auto p = textPath (look->text (look->clay ? 13.0f : 15.0f), item == 2 ? name : (look->clay ? name.toUpperCase() : name.toLowerCase()));
        p.applyTransform (AffineTransform::translation (28, 18));
        p = shaky (p, 0.3f);
        if (look->clay) carve (g, p, t); else engrave (g, p);
        g.addTransform (AffineTransform::translation (-x, 0));
    }
}

void LookBar::mouseUp (const MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    const int item = itemAt (e.x);
    const auto list = names (item);
    if (! e.mods.isPopupMenu()) return set (item, (current (item) + 1) % list.size());
    PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    for (int i = 0; i < list.size(); ++i)
        menu.addItem (i + 1, item == 2 ? list[i] + (i == 0 ? " (schematic)" : " (measured)") : list[i], true, i == current (item));
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<LookBar> (this), item] (int r)
    {
        if (safe != nullptr && r > 0) safe->set (item, r - 1);
    });
}

//==============================================================================
namespace
{
// Letra sobre a massa ou o papel creme do menu
const Theme kPaper { "Paper", 0xffe9ddbb, 0xff3a4a48, 0xffd1493f, 0.86f, "" };

void write (Graphics& g, const MareLook& look, const Path& p, float alpha = 1.0f)
{
    if (look.clay) return carve (g, p, kPaper, alpha);
    g.setColour (kInk.withAlpha (alpha));
    g.fillPath (p);
}

Path label (const MareLook& look, const String& s, float x, float baseline, float size)
{
    auto p = textPath (look.text (size), look.clay ? s.toUpperCase() : s);
    p.applyTransform (AffineTransform::translation (x, baseline));
    return shaky (p, 0.3f, baseline);
}
}

void PresetSign::update()
{
    const auto now = presets.currentName();
    const bool m = presets.modified();
    if (now != shown || m != changed) { shown = now; changed = m; repaint(); }
}

void PresetSign::paint (Graphics& g)
{
    use (*look);
    if (look->clay) look->pieces.draw (g, "sign", 0, 0);
    else
    {
        Path b;
        b.addRoundedRectangle (16.0f, 2.0f, 196.0f, 25.0f, 5.0f);
        ink (g, shaky (b, 0.9f, 3), kCream, 4.0f);
    }
    for (float side : { -1.0f, 1.0f })
    {
        Path a;
        a.addTriangle (114 + side * 78, 9, 114 + side * 78, 20, 114 + side * 87, 14.5f);
        g.setColour (kRed);
        g.fillPath (shaky (a, 0.3f));
    }
    const float size = look->clay ? 15.0f : 17.0f;
    auto t = label (*look, shown, 0, 0, size);
    const auto b = t.getBounds();
    const float fit = jmin (1.0f, 134.0f / jmax (1.0f, b.getWidth()));
    t.applyTransform (AffineTransform::translation (-b.getCentreX(), 0).scaled (fit).translated (114, 20));
    write (g, *look, t);
    if (changed) { g.setColour (kRed); g.fillEllipse (jmin (180.0f, 119 + b.getWidth() * fit * 0.5f), 8, 5, 5); } // mexeu e nao salvou
}

void PresetSign::mouseUp (const MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.y > 29) return;
    if (e.x < 50) presets.step (-1);
    else if (e.x > 178) presets.step (1);
    else toggleMenu();
    update();
}

PresetMenu::PresetMenu (Presets& p, const MareLook& l) : presets (p), look (l)
{
    name.setInputRestrictions (24);
    name.setSelectAllWhenFocused (true);
    name.setIndents (8, 4);
    name.onReturnKey = [this] { finishName (true); };
    name.onEscapeKey = [this] { finishName (false); };
    addChildComponent (name);
    setVisible (false);
}

int PresetMenu::countOf (bool factory) const
{
    int n = 0;
    for (const auto& i : presets.items()) n += i.factory == factory ? 1 : 0;
    return n;
}

Rectangle<int> PresetMenu::rowBounds (bool factory, int row) const { return { factory ? 146 : 446, 76 + row * 29, 284, 28 }; }

Rectangle<int> PresetMenu::actionBounds (Action a) const
{
    switch (a)
    {
        case save:       return { 150, 384, 90, 30 };
        case saveAs:     return { 256, 384, 110, 30 };
        case remove:     return { 446, 384, 110, 30 };
        case showFolder: return { 574, 384, 110, 30 };
        case ok:         return { 470, 384, 80, 30 };
        case cancel:     return { 566, 384, 110, 30 };
        case shut:       return { 706, 40, 32, 32 };
        case none:       break;
    }
    return {};
}

int PresetMenu::presetAt (Point<int> p) const
{
    const int first = countOf (true);
    for (int r = 0; r < rows; ++r)
    {
        if (rowBounds (true, r).contains (p) && r < first) return r;
        if (rowBounds (false, r).contains (p) && r + scroll < countOf (false)) return first + r + scroll;
    }
    return -1;
}

PresetMenu::Action PresetMenu::actionAt (Point<int> p) const
{
    if (actionBounds (shut).contains (p)) return shut;
    const bool naming = name.isVisible();
    for (auto a : { save, saveAs, remove, showFolder, ok, cancel })
        if ((a == ok || a == cancel) == naming && actionBounds (a).contains (p)) return a;
    return none;
}

void PresetMenu::open()
{
    presets.refresh();
    note = {};
    sure = false;
    name.setVisible (false);
    const int mine = presets.current() - countOf (true);
    scroll = jlimit (0, jmax (0, countOf (false) - rows), mine - rows / 2);
    setVisible (true);
    repaint();
}

void PresetMenu::close()
{
    name.setVisible (false);
    setVisible (false);
    if (onChange) onChange();
}

void PresetMenu::askName()
{
    note = {};
    name.setFont (look.text (19));
    name.setColour (TextEditor::backgroundColourId, kWhite);
    name.setColour (TextEditor::textColourId, kInk);
    name.setColour (TextEditor::outlineColourId, kInk);
    name.setColour (TextEditor::focusedOutlineColourId, kRed);
    name.setColour (TextEditor::highlightColourId, kRed.withAlpha (0.35f));
    name.setColour (TextEditor::highlightedTextColourId, kInk);
    name.applyFontToAllText (look.text (19));
    name.applyColourToAllText (kInk);
    name.setBounds (150, 383, 300, 31);
    name.setText (presets.freeName (presets.currentName()), false);
    name.setVisible (true);
    if (isShowing()) name.grabKeyboardFocus();
    repaint();
}

void PresetMenu::finishName (bool keep)
{
    if (keep)
    {
        const auto wanted = Presets::cleanName (name.getText());
        bool taken = false;
        for (const auto& i : presets.items()) taken = taken || i.name.equalsIgnoreCase (wanted);
        if (wanted.isEmpty()) note = "Type a name first";
        else if (taken) note = "That name is taken";
        else if (! presets.saveAs (wanted)) note = "Could not write the file";
        else note = {};
        if (note.isNotEmpty()) return repaint();
        scroll = jlimit (0, jmax (0, countOf (false) - rows), presets.current() - countOf (true) - rows / 2);
    }
    note = {};
    name.setVisible (false);
    if (onChange) onChange();
    repaint();
}

void PresetMenu::mouseMove (const MouseEvent& e)
{
    const int h = presetAt (e.getPosition());
    const auto a = actionAt (e.getPosition());
    setMouseCursor (h >= 0 || a != none ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    if (h != hover || a != hoverAction) { hover = h; hoverAction = a; repaint(); }
}

void PresetMenu::mouseExit (const MouseEvent&) { hover = -1; hoverAction = none; repaint(); }

void PresetMenu::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    const int to = jlimit (0, jmax (0, countOf (false) - rows), scroll + (w.deltaY < 0 ? 1 : -1));
    if (to != scroll) { scroll = to; repaint(); }
}

void PresetMenu::mouseUp (const MouseEvent& e) { tap (e.getPosition()); }

void PresetMenu::tap (Point<int> at)
{
    if (! Rectangle<int> (122, 28, 636, 408).contains (at)) return close();
    const int i = presetAt (at);
    const auto a = actionAt (at);
    if (a != remove) sure = false;
    if (i >= 0 && ! name.isVisible()) presets.load (i);
    const bool mine = presets.current() >= countOf (true);
    switch (a)
    {
        case save:       if (mine) presets.save(); else return askName(); break;
        case saveAs:     return askName();
        case remove:     if (! mine) break;
                         if (sure) presets.removeCurrent();
                         sure = ! sure;
                         break;
        case showFolder: Presets::folder().createDirectory(); Presets::folder().startAsProcess(); break;
        case ok:         return finishName (true);
        case cancel:     return finishName (false);
        case shut:       return close();
        case none:       break;
    }
    if (onChange) onChange();
    repaint();
}

void PresetMenu::drawAction (Graphics& g, Action a, const String& text, bool enabled)
{
    const auto r = actionBounds (a).toFloat();
    const float x = r.getX() + 14, y = r.getCentreY(), alpha = enabled ? 1.0f : 0.35f;
    const auto disc = shaky (oval (x, y, hoverAction == a && enabled ? 12.5f : 11.0f, hoverAction == a && enabled ? 12.5f : 11.0f), 0.4f, (float) a);
    g.beginTransparencyLayer (alpha);
    if (look.clay) { g.setColour (Colour (0x50101c1a)); g.fillPath (disc, AffineTransform::translation (1.5f, 2.5f)); }
    g.setColour (a == remove || a == cancel || a == shut ? kRed : kTeal);
    g.fillPath (disc);
    if (look.clay) shade (g, disc); else line (g, disc, 2.8f);
    Path icon;
    const auto seg = [&] (float x1, float y1, float x2, float y2) { icon.startNewSubPath (x + x1, y + y1); icon.lineTo (x + x2, y + y2); };
    if (a == save)       { seg (0, -5, 0, 2.5f); seg (-3.5f, -0.5f, 0, 3); seg (3.5f, -0.5f, 0, 3); seg (-5, 6, 5, 6); }
    if (a == saveAs)     { seg (-5, 0, 5, 0); seg (0, -5, 0, 5); }
    if (a == remove || a == cancel || a == shut) { seg (-3.8f, -3.8f, 3.8f, 3.8f); seg (3.8f, -3.8f, -3.8f, 3.8f); }
    if (a == ok)         { seg (-4.5f, 0.5f, -1, 4); seg (-1, 4, 5, -3.5f); }
    if (a == showFolder) { seg (-5, -3.5f, -1, -3.5f); seg (-1, -3.5f, 0.5f, -1.8f); seg (0.5f, -1.8f, 5, -1.8f); seg (5, -1.8f, 5, 4); seg (5, 4, -5, 4); seg (-5, 4, -5, -3.5f); }
    line (g, icon, 2.2f, kWhite);
    write (g, look, label (look, text, r.getX() + 32, r.getCentreY() + 6, look.clay ? 15.0f : 18.0f));
    g.endTransparencyLayer();
}

void PresetMenu::paint (Graphics& g)
{
    use (look);
    g.fillAll (Colour (0x59100c0a));
    if (look.clay) look.pieces.draw (g, "board", 112, 20);
    else
    {
        Path b;
        b.addRoundedRectangle (124.0f, 30.0f, 632.0f, 404.0f, 16.0f);
        b = shaky (b, 1.3f, 5);
        g.setColour (kInk.withAlpha (0.45f));
        g.fillPath (b, AffineTransform::translation (6, 8));
        ink (g, b, kCream, 7);
        Path fold;
        fold.startNewSubPath (438, 52); fold.lineTo (438, 366);
        line (g, shaky (fold, 0.8f), 2.0f, kInk.withAlpha (0.3f));
    }

    const float big = look.clay ? 21.0f : 25.0f, small = look.clay ? 16.0f : 19.0f;
    write (g, look, label (look, "Factory", 156, 66, big));
    write (g, look, label (look, "Yours", 456, 66, big));

    const int first = countOf (true), mineCount = countOf (false), now = presets.current();
    const auto row = [&] (int index, Rectangle<int> r)
    {
        const auto& item = presets.items()[(size_t) index];
        const bool on = index == now;
        if (on || index == hover)
        {
            Path b;
            b.addRoundedRectangle (r.toFloat().reduced (1, 1.5f), 8);
            b = shaky (b, 0.6f, (float) index);
            if (on && look.clay) { g.setColour (Colour (0x40101c1a)); g.fillPath (b, AffineTransform::translation (1.5f, 2.5f)); }
            g.setColour (on ? kRed : kTeal.withAlpha (0.18f));
            g.fillPath (b);
            if (on && look.clay)
            {
                g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (0.22f), (float) r.getY(), Colours::black.withAlpha (0.16f), (float) r.getBottom()));
                g.fillPath (b);
            }
            else if (on) line (g, b, 3);
        }
        const auto t = label (look, item.name, (float) r.getX() + 12, (float) r.getY() + 20, small);
        if (on) { g.setColour (kWhite); g.fillPath (t); }
        else write (g, look, t);
        if (on && presets.modified()) { g.setColour (kWhite); g.fillEllipse ((float) r.getRight() - 20, (float) r.getCentreY() - 3.5f, 7, 7); }
    };
    for (int r = 0; r < jmin (rows, first); ++r) row (r, rowBounds (true, r));
    for (int r = 0; r < rows && r + scroll < mineCount; ++r) row (first + r + scroll, rowBounds (false, r));
    if (mineCount == 0)
    {
        write (g, look, label (look, "Nothing here yet.", 458, 100, small), 0.75f);
        write (g, look, label (look, "Move the knobs, then save as.", 458, 126, small), 0.75f);
    }
    if (mineCount > rows)
    {   // onde a lista esta
        const float h = 288.0f * rows / (float) mineCount, y = 76 + (288.0f - h) * (float) scroll / (float) (mineCount - rows);
        g.setColour (kTeal.withAlpha (0.7f));
        g.fillRoundedRectangle (735, y, 6, h, 3);
    }

    drawAction (g, shut, "", true);
    if (name.isVisible())
    {
        drawAction (g, ok, "Save", true);
        drawAction (g, cancel, "Cancel", true);
        if (note.isNotEmpty()) { g.setColour (kRed.darker (0.2f)); g.fillPath (label (look, note, 156, 380, small)); }
        return;
    }
    const bool mine = now >= first;
    drawAction (g, save, "Save", mine && presets.modified());
    drawAction (g, saveAs, "Save as", true);
    drawAction (g, remove, sure && mine ? "Sure?" : "Delete", mine);
    drawAction (g, showFolder, "Folder", true);
}

//==============================================================================
MareFace::MareFace (MareProcessor& p)
    : proc (p),
      grain (Image::ARGB, 256, 256, true),
      sea (p), menu (p.presets, look), sign (p.presets), division (*p.state.getParameter ("division"))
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
    sea.setBounds (0, 200, W, 222);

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
        addAndMakeVisible (k);
        knobAtt[i] = std::make_unique<APVTS::SliderAttachment> (p.state, ids[i], k);
    }

    matrix.setTitle ("Filter Matrix");  matrix.look = &look;
    sync.setTitle ("Sync");             sync.look = &look;  sync.green = true;
    bypass.setTitle ("Bypass");         bypass.look = &look;
    division.look = &look;
    for (Component* c : std::initializer_list<Component*> { &matrix, &sync, &bypass, &division }) addAndMakeVisible (*c);
    lookBar.look = &look;
    lookBar.setTitle ("Look and mode");
    lookBar.volts = p.state.getParameter ("voltage");
    lookBar.width = p.state.getParameter ("width");
    lookBar.setMouseCursor (MouseCursor::PointingHandCursor);
    lookBar.change = [this] (int t, bool clay)
    {
        proc.state.state.setProperty ("theme", t, nullptr);
        proc.state.state.setProperty ("clay", clay, nullptr);
        applyLook();
    };
    addAndMakeVisible (lookBar);
    matrixAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "matrix", matrix);
    syncAtt   = std::make_unique<APVTS::ButtonAttachment> (p.state, "sync", sync);
    bypassAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "bypass", bypass);
    menu.onChange = [this] { sign.menuOpen = menu.isVisible(); sign.update(); };
    sign.look = &look;
    sign.setTitle ("Presets");
    sign.toggleMenu = [this] { if (menu.isVisible()) menu.close(); else { menu.open(); menu.toFront (false); sign.toFront (false); } };
    addChildComponent (menu);
    addAndMakeVisible (sign);
    menu.setBounds (0, 0, W, H);
    sign.setBounds (326, 0, 228, 40);
    setSize (W, H);
    applyLook();
    sign.update();
    timerCallback();
    startTimerHz (40);
}

MareFace::~MareFace() { stopTimer(); setLookAndFeel (nullptr); }

void MareFace::applyLook()
{
    // Ficam guardados com o projeto, fora dos parametros
    look.theme = jlimit (0, themes::count - 1, (int) proc.state.state.getProperty ("theme", 0));
    look.clay = (bool) proc.state.state.getProperty ("clay", false);
    look.pieces.setTheme (look.theme);
    use (look);
    look.setColour (PopupMenu::highlightedBackgroundColourId, kRed);
    background = {};
    for (int i = 0; i < 6; ++i) knobs[i].place (i);
    if (look.clay)
    {
        matrix.setBounds (348, 388, 96, 144);
        sync.setBounds (438, 388, 96, 144);
        division.setBounds (534, 400, 136, 116);
        bypass.setBounds (732, 388, 128, 132);
        lookBar.setBounds (40, 392, 344, 26);
    }
    else
    {
        matrix.setBounds (372, 384, 76, 128);
        sync.setBounds (464, 384, 76, 128);
        division.setBounds (556, 424, 136, 84);
        bypass.setBounds (698, 392, 152, 146);
        lookBar.setBounds (36, 407, 344, 26);
    }
    sea.tick();
    repaint();
}

void MareFace::timerCallback()
{
    if ((int) proc.state.state.getProperty ("theme", 0) != look.theme || (bool) proc.state.state.getProperty ("clay", false) != look.clay)
        applyLook(); // o host carregou outro projeto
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
    if (++ticks % 8 == 0) { sign.update(); if (menu.isVisible() && ! menu.isMouseButtonDown()) menu.repaint(); }
    const int modes = lookBar.current (2) * 10 + lookBar.current (3);
    if (modes != lastModes) { lastModes = modes; lookBar.repaint(); }
    sea.tick();
}

void MareFace::paint (Graphics& g)
{
    use (look);
    const float s = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (background.isNull() || std::abs ((float) background.getWidth() - W * s) > 1.5f)
    {
        background = Image (Image::RGB, roundToInt (W * s), roundToInt (H * s), true);
        Graphics b (background);
        b.addTransform (AffineTransform::scale (s));
        paintBackground (b);
    }
    g.drawImage (background, getLocalBounds().toFloat());
}

void MareFace::paintBackground (Graphics& g)
{
    const auto& t = themes::all[look.theme];
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    if (! look.clay)
    {
        int size = 0;
        const auto* data = BinaryData::getNamedResource (t.background, size);
        g.drawImage (ImageFileFormat::loadFrom (data, (size_t) size), getLocalBounds().toFloat());
        engrave (g, straightText (look.text (kLetter * 0.86f), "matrix", 410, 536));
        engrave (g, straightText (look.text (kLetter * 0.86f), "sync", 502, 536));
        engrave (g, straightText (look.text (kLetter * 0.86f), "bars", 624, 536));
        return;
    }

    look.pieces.draw (g, "plate", 0, 0);
    Path all;
    for (int i = 0; i < 6; ++i)
    {
        const auto c = onClay (110.0f + 132.0f * (float) i, 126);
        for (int k = 0; k < 11; ++k)
        {
            const float a = (-0.75f + 0.15f * (float) k) * pi;
            Path tick, solid;
            tick.startNewSubPath (c.getPointOnCircumference (58, a));
            tick.lineTo (c.getPointOnCircumference (k % 5 == 0 ? 66.0f : 62.0f, a));
            PathStrokeType (k % 5 == 0 ? 4.2f : 3.0f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (solid, tick);
            all.addPath (solid);
        }
        all.addPath (arcText (look.text (kClayLetter), knobs[i].label.toUpperCase(), c, 73, false, 1.0f));
    }
    const auto put = [&] (const String& s, float x, float y, float k) { const auto p = onClay (x, y); all.addPath (straightText (look.text (kClayLetter * k), s, p.x, p.y)); };
    put ("MATRIX", 392, 533, 0.94f); put ("SYNC", 482, 533, 0.94f); put ("BARS", 600, 533, 0.94f);
    for (int k = 0; k < MareProcessor::divisionNames.size(); ++k)
    {
        const float a = (-120.0f + 40.0f * (float) k) * pi / 180;
        put (MareProcessor::divisionNames[k].upToFirstOccurrenceOf (" ", false, false), 600 + 55 * std::sin (a), 468 - 53 * std::cos (a), k < 4 ? 0.9f : 0.8f);
    }
    carve (g, all, t);
}

void MareFace::paintOverChildren (Graphics& g)
{
    if (look.clay) return;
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
