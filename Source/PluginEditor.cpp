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

const Colour kInk (0xff1d1410), kCream (0xfff6e7c4), kWhite (0xfffffaf0);
// Cores da paleta em uso. Cada paint() chama use() antes de desenhar (tudo na thread de interface)
Colour kPanel, kTeal, kTealDark, kRed;
void use (const MareLook& l)
{
    const auto& t = themes::all[l.theme];
    kPanel = Colour (t.panel); kTeal = Colour (t.sea); kRed = Colour (t.red);
    kTealDark = kTeal.interpolatedWith (Colours::black, 0.38f);
}

// Ajuste vindo da bancada de design
constexpr float kLetter = 13.0f, kDepth = 0.3f; // letra em maiusculas, risco raso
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

// Letra riscada na massinha: fundo escuro, parede iluminada e brilho na borda de baixo
void carve (Graphics& g, const Path& p, const Theme& t, float alpha = 1.0f)
{
    const Colour panel (t.panel), tone = panel.interpolatedWith (Colours::black, 0.72f).interpolatedWith (Colour (t.sea).interpolatedWith (Colours::black, 0.4f), 0.65f);
    const Colour deep = panel.interpolatedWith (tone.interpolatedWith (Colours::black, 0.35f), jmin (1.0f, t.ink + 0.2f)), ground = panel.interpolatedWith (tone, t.ink);
    g.setColour (panel.interpolatedWith (Colours::white, 0.6f).withAlpha (0.75f * alpha));
    g.fillPath (p, AffineTransform::translation (kDepth, 1.35f * kDepth));
    g.setColour (deep.withAlpha (alpha));
    g.fillPath (p);
    g.saveState();
    g.reduceClipRegion (p);
    g.setColour (ground.withAlpha (alpha));
    g.fillPath (p, AffineTransform::translation (kDepth, 1.3f * kDepth));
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
    return p;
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

void shade (Graphics& g, const Path& p)
{
    const auto b = p.getBounds();
    ColourGradient gr (Colours::white.withAlpha (0.42f), b.getX() + b.getWidth() * 0.32f, b.getY() + b.getHeight() * 0.26f,
                       Colour (0x603a1504), b.getX() + b.getWidth() * 0.32f, b.getBottom() + b.getHeight() * 0.1f, true);
    gr.addColour (0.42, Colours::white.withAlpha (0.0f));
    g.setGradientFill (gr);
    g.fillPath (p);
}

}

//==============================================================================
MareLook::MareLook()
    : face (Typeface::createSystemTypefaceFor (BinaryData::LexendMedium_ttf, BinaryData::LexendMedium_ttfSize))
{
    setColour (PopupMenu::backgroundColourId, kCream);
    setColour (PopupMenu::textColourId, kInk);
    setColour (PopupMenu::highlightedBackgroundColourId, kRed);
    setColour (PopupMenu::highlightedTextColourId, kWhite);
}

//==============================================================================
bool FaceKnob::hitTest (int x, int y) { return Point<int> (x, y).getDistanceFrom ({ 70, 80 }) < 64; }

void FaceKnob::place (int i) { setBounds (roundToInt (110 + 132 * i + (i - 2.5f) * 0.6f) - 68, 46, 148, 180); }

void FaceKnob::paint (Graphics& g)
{
    use (*look);
    const float v = (float) valueToProportionOfLength (getValue());
    const auto prefix = String (asleep ? "z" : (idle ? "i" : "k")) + String ((int) who) + "_";
    if (const float alpha = hint.alpha(); alpha > 0)
    {
        const auto c = onClay (110.0f + 132.0f * (float) who, 126) - getPosition().toFloat();
        const auto t = (idle ? idleText : getTextFromValue (getValue()));
        carve (g, straightText (look->text (kLetter), t.toLowerCase(), c.x, c.y + 78), themes::all[look->theme], alpha);
    }
    look->pieces.draw (g, plain ? "L" + String ((int) who) + "_00" : look->pieces.frame (prefix, v), 0, 0);
}

//==============================================================================
// Nome da chave, riscado embaixo dela
static void paintName (Graphics& g, const Component& c, const MareLook& look, const String& name, float x, float alpha)
{
    if (alpha <= 0) return;
    const auto p = onClay (x, 533) - c.getPosition().toFloat();
    carve (g, straightText (look.text (kLetter * 0.94f), name, p.x, p.y), themes::all[look.theme], alpha);
}

void LeverSwitch::paintButton (Graphics& g, bool, bool)
{
    g.beginTransparencyLayer (isEnabled() ? 1.0f : 0.6f);
    look->pieces.draw (g, String (green ? "syn" : "mat") + (getToggleState() ? "1" : "0"), 0, 0);
    g.endTransparencyLayer();
    paintName (g, *this, *look, green ? "sync" : "matrix", green ? 482.0f : 392.0f, hint.alpha());
}

void Stomp::paintButton (Graphics& g, bool, bool down)
{
    look->pieces.draw (g, down ? "std" : (getToggleState() ? "stz" : "st"), 0, 0);
}

//==============================================================================
BarsKnob::BarsKnob (RangedAudioParameter& p) : att (p, [this] (float v) { index = roundToInt (v); repaint(); })
{
    setTitle ("Bars");
    setMouseCursor (MouseCursor::PointingHandCursor);
    att.sendInitialUpdate();
}

void BarsKnob::set (int i) { att.setValueAsCompleteGesture ((float) jlimit (0, MareProcessor::divisionNames.size() - 1, i)); }

void BarsKnob::mouseUp (const MouseEvent& e)
{
    hint.release();
    if (! isEnabled() || ! e.mouseWasClicked()) return;
    if (e.x < getWidth() / 3) return set (index - 1);
    if (e.x > getWidth() * 2 / 3) return set (index + 1);
    PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    for (int i = 0; i < MareProcessor::divisionNames.size(); ++i)
        menu.addItem (i + 1, MareProcessor::divisionNames[i], true, i == index);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<BarsKnob> (this)] (int r)
    {
        if (safe != nullptr && r > 0) safe->set (r - 1);
    });
}

void BarsKnob::paint (Graphics& g)
{
    g.beginTransparencyLayer (isEnabled() ? 1.0f : 0.6f);
    look->pieces.draw (g, "sel" + String (index), 22, 16);
    g.endTransparencyLayer();
    paintName (g, *this, *look, "BARS", 600, hint.alpha());
}

//==============================================================================
static constexpr float seaX = 14, seaW = 852;

// O mar tem alturas fixas, uma por render
int Sea::level() const { return look->pieces.frame ("sea", value ("range")).getTrailingIntValue(); }

float Sea::surface (double ph) const
{
    if (value ("bypass") > 0.5f) return 118.0f;
    const bool m = value ("matrix") > 0.5f;
    double r = value ("range");
    if (! m) r = level() / (double) look->pieces.frame ("sea", 1.0f).getTrailingIntValue();
    const float h = (float) std::pow (pictureHeight (r, m, ph), 0.7);
    return 135.0f - 78.0f * h;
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
    String k (look->theme);
    k << "|";
    for (auto* id : { "range", "matrix", "sync", "division", "bypass", "width" }) k << value (id) << "|";
    if (k != key) { key = k; repaint(); }
    else
    {
        if (now != lastBoat)    { repaint (lastBoat); repaint (now); }
        if (other != lastOther) { repaint (lastOther); repaint (other); }
    }
    lastBoat = now;
    lastOther = other;
}

void Sea::paint (Graphics& g)
{
    use (*look);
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

//==============================================================================
StringArray LookBar::names (int item) const
{
    if (item == 0) { StringArray a; for (auto& t : themes::all) a.add (t.name); return a; }
    if (item == 1) return { "10.45 V", "10.31 V" }; // pico da varredura: esquema / pedal medido
    return { "Mono", "Stereo", "Ping" };
}

int LookBar::current (int item) const
{
    if (item == 0) return look->theme;
    auto* p = item == 1 ? volts : width;
    return p != nullptr ? roundToInt (p->convertFrom0to1 (p->getValue())) : 0;
}

void LookBar::set (int item, int i)
{
    if (item == 0) return change (i);
    auto* p = item == 1 ? volts : width;
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
    p->endChangeGesture();
    repaint();
}

void LookBar::paint (Graphics& g)
{
    use (*look);
    const auto& t = themes::all[look->theme];
    for (int item = 0; item < 3; ++item)
    {
        const float x = (float) starts[item];
        const int now = current (item);
        const auto disc = shaky (oval (x + 13, 13, 10, 10), 0.4f, (float) item);
        g.setColour (Colour (0x50101c1a));
        g.fillPath (disc, AffineTransform::translation (1.5f, 2.5f));
        g.setColour (item == 1 ? kRed : kTeal);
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
        shade (g, disc);
        g.addTransform (AffineTransform::translation (x, 0));
        if (item == 1)
        {
            g.setColour (kWhite);
            g.fillPath (svg ("M14.5 5.5L8.5 14L12.5 14L11 20.5L17.5 11.5L13.3 11.5Z"));
        }
        if (item == 2)
        {   // mono: um ponto; stereo: dois; ping: um de cada lado, em alturas trocadas
            g.setColour (kWhite);
            const auto dot = [&g] (float cx, float cy) { g.fillEllipse (cx - 2.6f, cy - 2.6f, 5.2f, 5.2f); };
            if (now == 0) dot (13, 13);
            if (now == 1) { dot (9, 13); dot (17, 13); }
            if (now == 2) { dot (9, 9.5f); dot (17, 16.5f); }
        }
        const auto name = names (item)[now];
        auto p = textPath (look->text (11), (name.endsWith (" V") ? name : name.toLowerCase()));
        p.applyTransform (AffineTransform::translation (28, 18));
        carve (g, shaky (p, 0.3f), t);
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
        menu.addItem (i + 1, item == 1 ? list[i] + (i == 0 ? " (schematic)" : " (measured)") : list[i], true, i == current (item));
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<LookBar> (this), item] (int r)
    {
        if (safe != nullptr && r > 0) safe->set (item, r - 1);
    });
}

//==============================================================================
namespace
{
// Letra riscada na massa creme do menu
const Theme kPaper { "Paper", 0xffe9ddbb, 0xff3a4a48, 0xffd1493f, 0.86f };

Path label (const MareLook& look, const String& s, float x, float baseline, float size)
{
    auto p = textPath (look.text (size * 0.86f), (s.contains (" V") ? s : s.toLowerCase()));
    p.applyTransform (AffineTransform::translation (x, baseline));
    return p;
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
    constexpr float cx = 145, base = 18, room = 200, size = 14;
    auto t = label (*look, shown, 0, 0, size);
    const auto b = t.getBounds();
    const float fit = jmin (1.0f, room / jmax (1.0f, b.getWidth())), half = b.getWidth() * fit * 0.5f;
    t.applyTransform (AffineTransform::translation (-b.getCentreX(), 0).scaled (fit).translated (cx, base));
    const float away = half + 16, mid = base - size * 0.36f;
    arrowsAt = (int) half + 8;
    for (float side : { -1.0f, 1.0f })
    {
        Path a;
        a.addTriangle (cx + side * away, mid - 4, cx + side * away, mid + 4, cx + side * (away + 6.5f), mid);
        g.setColour (kRed);
        g.fillPath (shaky (a, 0.3f));
    }
    carve (g, t, themes::all[look->theme]);
    if (changed) { g.setColour (kRed); g.fillEllipse (cx + half + 2.5f, mid - 5.5f, 4, 4); } // mexeu e nao salvou
}

void PresetSign::mouseUp (const MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    // as setas acompanham o tamanho do nome
    if (e.x < 145 - arrowsAt) presets.step (-1);
    else if (e.x > 145 + arrowsAt) presets.step (1);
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
    g.setColour (Colour (0x50101c1a));
    g.fillPath (disc, AffineTransform::translation (1.5f, 2.5f));
    g.setColour (a == remove || a == cancel || a == shut ? kRed : kTeal);
    g.fillPath (disc);
    shade (g, disc);
    Path icon;
    const auto seg = [&] (float x1, float y1, float x2, float y2) { icon.startNewSubPath (x + x1, y + y1); icon.lineTo (x + x2, y + y2); };
    if (a == save)       { seg (0, -5, 0, 2.5f); seg (-3.5f, -0.5f, 0, 3); seg (3.5f, -0.5f, 0, 3); seg (-5, 6, 5, 6); }
    if (a == saveAs)     { seg (-5, 0, 5, 0); seg (0, -5, 0, 5); }
    if (a == remove || a == cancel || a == shut) { seg (-3.8f, -3.8f, 3.8f, 3.8f); seg (3.8f, -3.8f, -3.8f, 3.8f); }
    if (a == ok)         { seg (-4.5f, 0.5f, -1, 4); seg (-1, 4, 5, -3.5f); }
    if (a == showFolder) { seg (-5, -3.5f, -1, -3.5f); seg (-1, -3.5f, 0.5f, -1.8f); seg (0.5f, -1.8f, 5, -1.8f); seg (5, -1.8f, 5, 4); seg (5, 4, -5, 4); seg (-5, 4, -5, -3.5f); }
    line (g, icon, 2.2f, kWhite);
    carve (g, label (look, text, r.getX() + 32, r.getCentreY() + 6, 15), kPaper);
    g.endTransparencyLayer();
}

void PresetMenu::paint (Graphics& g)
{
    use (look);
    g.fillAll (Colour (0x59100c0a));
    look.pieces.draw (g, "board", 112, 20);

    constexpr float big = 21, small = 16;
    carve (g, label (look, "Factory", 156, 66, big), kPaper);
    carve (g, label (look, "Yours", 456, 66, big), kPaper);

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
            if (on) { g.setColour (Colour (0x40101c1a)); g.fillPath (b, AffineTransform::translation (1.5f, 2.5f)); }
            g.setColour (on ? kRed : kTeal.withAlpha (0.18f));
            g.fillPath (b);
            if (on)
            {
                g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (0.22f), (float) r.getY(), Colours::black.withAlpha (0.16f), (float) r.getBottom()));
                g.fillPath (b);
            }
        }
        const auto t = label (look, item.name, (float) r.getX() + 12, (float) r.getY() + 20, small);
        if (on) { g.setColour (kWhite); g.fillPath (t); }
        else carve (g, t, kPaper);
        if (on && presets.modified()) { g.setColour (kWhite); g.fillEllipse ((float) r.getRight() - 20, (float) r.getCentreY() - 3.5f, 7, 7); }
    };
    for (int r = 0; r < jmin (rows, first); ++r) row (r, rowBounds (true, r));
    for (int r = 0; r < rows && r + scroll < mineCount; ++r) row (first + r + scroll, rowBounds (false, r));
    if (mineCount == 0)
    {
        carve (g, label (look, "Nothing here yet.", 458, 100, small), kPaper, 0.75f);
        carve (g, label (look, "Move the knobs, then save as.", 458, 126, small), kPaper, 0.75f);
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
      sea (p), menu (p.presets, look), sign (p.presets), division (*p.state.getParameter ("division"))
{
    setLookAndFeel (&look);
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
    lookBar.change = [this] (int t)
    {
        proc.state.state.setProperty ("theme", t, nullptr);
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
    sign.setBounds (40, 512, 290, 28);
    for (int i = 0; i < 6; ++i) knobs[i].place (i);
    matrix.setBounds (348, 388, 96, 154);
    sync.setBounds (438, 388, 96, 154);
    division.setBounds (534, 400, 136, 142);
    bypass.setBounds (732, 388, 128, 132);
    lookBar.setBounds (40, 392, 300, 26);
    setSize (W, H);
    applyLook();
    sign.update();
    timerCallback();
    startTimerHz (40);
}

MareFace::~MareFace() { stopTimer(); setLookAndFeel (nullptr); }

void MareFace::applyLook()
{
    // Fica guardada com o projeto, fora dos parametros
    look.theme = jlimit (0, themes::count - 1, (int) proc.state.state.getProperty ("theme", 0));
    look.pieces.setTheme (look.theme);
    use (look);
    look.setColour (PopupMenu::highlightedBackgroundColourId, kRed);
    background = {};
    sea.tick();
    repaint();
}

void MareFace::tickHints()
{
    for (auto& k : knobs) if (k.hint.tick()) k.repaint();
    for (auto* b : { &matrix, &sync }) if (b->hint.tick()) b->repaint();
    if (division.hint.tick()) division.repaint();
}

void MareFace::showHints()
{
    for (auto& k : knobs) k.hint.release();
    matrix.hint.release(); sync.hint.release(); division.hint.release();
    repaint();
}

void MareFace::timerCallback()
{
    if ((int) proc.state.state.getProperty ("theme", 0) != look.theme)
        applyLook(); // o host carregou outro projeto
    const bool m = value ("matrix") > 0.5f, s = value ("sync") > 0.5f, off = value ("bypass") > 0.5f;
    for (int i = 0; i < 6; ++i)
    {
        auto& k = knobs[i];
        const bool idle = i == 0 && (m || s);
        const String t = m ? "off" : "synced";
        if (k.asleep != off || k.idle != idle || k.idleText != t) { k.asleep = off; k.idle = idle; k.idleText = t; k.setEnabled (! idle); k.repaint(); }
    }
    tickHints();
    sync.setEnabled (! m);
    division.setEnabled (! m && s);
    if (++ticks % 8 == 0) { sign.update(); if (menu.isVisible() && ! menu.isMouseButtonDown()) menu.repaint(); }
    const int modes = lookBar.current (1) * 10 + lookBar.current (2);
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
        all.addPath (straightText (look.text (kLetter), knobs[i].label.toLowerCase(), c.x, c.y - 74));
    }
    const auto put = [&] (const String& s, float x, float y, float k) { const auto p = onClay (x, y); all.addPath (straightText (look.text (kLetter * k), s, p.x, p.y)); };
    for (int k = 0; k < MareProcessor::divisionNames.size(); ++k)
    {
        const float a = (-120.0f + 40.0f * (float) k) * pi / 180;
        put (MareProcessor::divisionNames[k].upToFirstOccurrenceOf (" ", false, false), 600 + 55 * std::sin (a), 468 - 53 * std::cos (a), k < 4 ? 0.9f : 0.8f);
    }
    carve (g, all, t);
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
