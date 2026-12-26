#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
using juce::Colour;
const Colour kFloor (0xff20282a), kBody (0xffeeb02f), kLight (0xffffd878), kShade (0xffb87d12),
             kInk (0xff0d4247), kCream (0xfffff6df), kRed (0xffd8502c), kKnob (0xff161c1e);

const char* kIds[]   = { "rate", "range", "color", "tone", "mix", "output" };
const char* kNames[] = { "Rate", "Range", "Color", "Tone", "Mix", "Output" };

const juce::Rectangle<float> kPanel (14, 14, 852, 532);
const juce::Rectangle<int> kWave (14, 204, 852, 176), kLed (680, 445, 34, 34);
constexpr float kWaveBase = 318.0f, kWaveHeight = 95.0f;

juce::Rectangle<int> knobArea (int i) { return { 46 + i * 132 + (132 - 128) / 2 - 2, 62, 128, 142 }; }
}

//==============================================================================
MareLook::MareLook()
    : labels (juce::Typeface::createSystemTypefaceFor (BinaryData::VigaRegular_ttf, BinaryData::VigaRegular_ttfSize)),
      display (juce::Typeface::createSystemTypefaceFor (BinaryData::SonsieOneRegular_ttf, BinaryData::SonsieOneRegular_ttfSize))
{
    setColour (juce::ComboBox::textColourId, kInk);
    setColour (juce::PopupMenu::backgroundColourId, kCream);
    setColour (juce::PopupMenu::textColourId, kInk);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kInk);
    setColour (juce::PopupMenu::highlightedTextColourId, kCream);
    setColour (juce::TextEditor::highlightColourId, kLight);
    setColour (juce::TextEditor::focusedOutlineColourId, kInk);
    setColour (juce::CaretComponent::caretColourId, kInk);
}

void MareLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                 float a0, float a1, juce::Slider& s)
{
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float alpha = s.isEnabled() ? 1.0f : 0.45f;

    g.setColour (kInk.withAlpha (alpha));
    for (int i = 0; i < 11; ++i)
        g.fillEllipse (juce::Rectangle<float> (4, 4).withCentre (c.getPointOnCircumference (52.0f, a0 + (a1 - a0) * (float) i / 10.0f)));

    const auto disc = [&] (float r, Colour col, float dy = 0.0f)
    {
        g.setColour (col);
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c.translated (0, dy)));
    };
    disc (41, Colour (0xffa86f0d), 3);
    disc (41, kKnob);
    const float ang = a0 + pos * (a1 - a0);
    g.setColour (Colour (0xff39464a));
    for (int i = 0; i < 24; ++i)
    {
        const float a = ang + juce::MathConstants<float>::twoPi * (float) i / 24.0f;
        g.drawLine ({ c.getPointOnCircumference (36.5f, a), c.getPointOnCircumference (41, a) }, 5.0f);
    }
    disc (31, Colour (0xff2a3538));
    juce::Path p;
    p.startNewSubPath (c.getPointOnCircumference (11, ang));
    p.lineTo (c.getPointOnCircumference (38, ang));
    g.setColour (kCream.withAlpha (alpha));
    g.strokePath (p, { 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
}

void MareLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool, bool)
{
    g.setColour (kInk);
    g.drawRoundedRectangle (b.getLocalBounds().toFloat().reduced (1.5f), 21.5f, 3.0f);
}

void MareLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.45f;
    g.setColour (on ? kInk.withAlpha (alpha) : (over ? kLight : kBody));
    g.fillRoundedRectangle (r, 21.5f);
    g.setColour (kInk.withAlpha (alpha));
    g.drawRoundedRectangle (r, 21.5f, 3.0f);
    g.setColour (on ? kCream : kInk.withAlpha (alpha));
    g.setFont (text (19.0f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void MareLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    const float alpha = b.isEnabled() ? 1.0f : 0.45f;
    const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (1.5f);
    g.setColour (kBody);
    g.fillRoundedRectangle (r, 21.5f);
    g.setColour (kInk.withAlpha (alpha));
    g.drawRoundedRectangle (r, 21.5f, 3.0f);
    juce::Path p;
    const float x = (float) w - 28, y = (float) h * 0.5f;
    p.startNewSubPath (x, y - 3); p.lineTo (x + 6, y + 3); p.lineTo (x + 12, y - 3);
    g.strokePath (p, { 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
}

void MareLook::positionComboBoxText (juce::ComboBox& b, juce::Label& l)
{
    l.setBounds (14, 0, b.getWidth() - 46, b.getHeight());
    l.setFont (getComboBoxFont (b));
}

void Footswitch::paintButton (juce::Graphics& g, bool, bool down)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    juce::Path hex;
    hex.addPolygon (c, 6, 52.0f, 0.0f);
    g.setColour (kShade);
    g.fillPath (hex, juce::AffineTransform::translation (0, 4));
    g.setColour (Colour (0xff8e9a9c));
    g.fillPath (hex);
    const auto disc = [&] (float r, Colour col)
    {
        g.setColour (col);
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c));
    };
    disc (38, Colour (0xffc9d1d1));
    disc (down ? 29.0f : 31.0f, Colour (0xff8e9a9c));
    disc (down ? 27.0f : 29.0f, Colour (0xffe6ebea));
    juce::Path shine;
    shine.addCentredArc (c.x, c.y, 20, 20, 0, -1.4f, -0.1f, true);
    g.setColour (juce::Colours::white);
    g.strokePath (shine, { 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
}

//==============================================================================
MareFace::MareFace (MareProcessor& p) : proc (p)
{
    setLookAndFeel (&look);
    for (int i = 0; i < 6; ++i)
    {
        auto& s = knobs[i].slider;
        s.setTitle (kNames[i]);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setColour (juce::Slider::textBoxTextColourId, kInk);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 118, 26);
        addAndMakeVisible (s);
        s.setBounds (knobArea (i));
        knobs[i].att = std::make_unique<APVTS::SliderAttachment> (p.state, kIds[i], s);
        for (auto* c : s.getChildren())
            if (auto* l = dynamic_cast<juce::Label*> (c)) l->setFont (look.text (20.0f));
    }
    rateText = knobs[0].slider.textFromValueFunction;
    knobs[0].slider.textFromValueFunction = [this] (double v)
    {
        return value ("sync") > 0.5f ? juce::String ("no tempo") : rateText (v);
    };

    division.addItemList (MareProcessor::divisionNames, 1);
    division.setTitle ("Divisao");
    bypass.setTitle ("Bypass");
    for (juce::Component* c : { (juce::Component*) &matrix, (juce::Component*) &sync,
                                (juce::Component*) &bypass, (juce::Component*) &division })
        addAndMakeVisible (*c);
    matrix.setBounds (50, 472, 138, 46);
    sync.setBounds (200, 472, 122, 46);
    division.setBounds (334, 472, 166, 46);
    bypass.setBounds (730, 406, 112, 112);
    matrixAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "matrix", matrix);
    syncAtt   = std::make_unique<APVTS::ButtonAttachment> (p.state, "sync", sync);
    bypassAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "bypass", bypass);
    divisionAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.state, "division", division);
    setSize (W, H);
    timerCallback();
    startTimerHz (40);
}

MareFace::~MareFace() { setLookAndFeel (nullptr); }

void MareFace::timerCallback()
{
    const bool m = value ("matrix") > 0.5f, s = value ("sync") > 0.5f;
    auto& rate = knobs[0].slider;
    rate.setEnabled (! m && ! s);
    sync.setEnabled (! m);
    division.setEnabled (! m && s);
    const juce::String wanted = rate.getTextFromValue (rate.getValue());
    if (rate.getName() != wanted) { rate.setName (wanted); rate.updateText(); }
    repaint (kWave);
    repaint (kLed);
}

// A onda e um ciclo inteiro da varredura: altura = tempo de delay, da esquerda pra direita = tempo.
void MareFace::paintWave (juce::Graphics& g)
{
    const bool m = value ("matrix") > 0.5f, off = value ("bypass") > 0.5f, s = value ("sync") > 0.5f;
    const double range = value ("range");
    const auto x = [] (double ph) { return kPanel.getX() + (float) ph * kPanel.getWidth(); };
    const auto y = [&] (double ph)
    {
        // Mesmos extremos e mesmo tempo do LFO, com a curva arredondada pra parecer onda
        const double lo = mare::Flanger::targetDelayMs (range, m, 0.0), hi = mare::Flanger::targetDelayMs (range, m, 0.5);
        const double d = lo + (hi - lo) * (0.5 - 0.5 * std::cos (2.0 * mare::kPi * ph));
        return kWaveBase - kWaveHeight * (float) std::pow (d / mare::kDelayMaxMs, 0.7);
    };

    juce::Path line;
    line.startNewSubPath (x (-0.02), y (0.02));
    for (int i = 0; i <= 142; ++i) line.lineTo (x (i / 142.0), y (i / 142.0));
    line.lineTo (x (1.02), y (0.02));

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (kWave);
    const auto stripe = [&] (float dy, float w, Colour c)
    {
        g.setColour (c);
        g.strokePath (line, juce::PathStrokeType (w, juce::PathStrokeType::curved), juce::AffineTransform::translation (0, dy));
    };
    stripe (0, 30, kInk);
    stripe (26, 22, kCream);
    stripe (45, 16, kRed);

    const double beats = MareProcessor::divisionBeats[juce::jlimit (0, 6, (int) value ("division"))];
    if (s && ! m && beats > 1)
    {
        const bool everyBeat = beats <= 16;
        g.setFont (look.text (22.0f));
        for (int b = 0; b < (int) beats; ++b)
        {
            const double ph = b / beats;
            const bool bar = b % 4 == 0;
            if (bar && beats >= 4)
            {
                g.setColour (kCream);
                g.drawText (juce::String (b / 4 + 1), juce::Rectangle<float> (28, 24).withCentre ({ x (ph) + 16, y (ph + 16.0 / kPanel.getWidth()) }),
                            juce::Justification::centred);
            }
            if (b > 0 && (bar || everyBeat))
            {
                g.setColour (kInk);
                g.fillRect (x (ph) - (bar ? 3.0f : 1.5f), y (ph) + 15, bar ? 6.0f : 3.0f, bar ? 22.0f : 12.0f);
            }
        }
    }

    // O que ainda nao tocou fica desbotado
    const double ph = m ? 0.5 : (double) proc.phaseForUi.load();
    const float hx = x (ph), hy = y (ph);
    if (off || ! m)
    {
        g.setColour (kBody.withAlpha (off ? 0.72f : 0.58f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (off ? kPanel.getX() : hx, (float) kWave.getY(),
                                                                kPanel.getRight(), (float) kWave.getBottom()));
    }
    if (! off)
    {
        const juce::Rectangle<float> ball (44, 44);
        g.setColour (kInk);
        g.fillEllipse (ball.withCentre ({ hx, hy }));
        g.setColour (kCream);
        g.fillEllipse (ball.reduced (6).withCentre ({ hx, hy }));
        g.setColour (kRed);
        g.fillEllipse (ball.reduced (13).withCentre ({ hx, hy }));
    }
}

void MareFace::paint (juce::Graphics& g)
{
    g.fillAll (kFloor);
    juce::Path body;
    body.addRoundedRectangle (kPanel, 26.0f);
    g.setColour (kShade);
    g.fillPath (body);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (body);
        g.setColour (kLight);
        g.fillRoundedRectangle (kPanel.withTrimmedBottom (8), 26.0f);
        g.setColour (kBody);
        g.fillRoundedRectangle (kPanel.withTrimmedBottom (8).withTrimmedTop (3), 25.0f);
    }
    paintWave (g);

    g.setColour (kInk);
    g.setFont (look.text (21.0f));
    for (int i = 0; i < 6; ++i)
        g.drawText (kNames[i], knobArea (i).withY (33).withHeight (27), juce::Justification::centred);
    g.setFont (look.title (62.0f));
    g.drawText (juce::String::fromUTF8 ("Mar\xc3\xa8"), 50, 376, 400, 96, juce::Justification::centredLeft);

    // LED acompanha a varredura
    const bool off = value ("bypass") > 0.5f;
    const double ph = proc.phaseForUi.load();
    const float glow = value ("matrix") > 0.5f ? 1.0f : 0.35f + 0.65f * (float) mare::Flanger::lfoShape (ph);
    const auto led = kLed.toFloat();
    g.setColour (kKnob);
    g.fillEllipse (led.reduced (2));
    g.setColour (Colour (0xff5c1512));
    g.fillEllipse (led.reduced (7));
    if (! off)
    {
        g.setColour (Colour (0xffff4a36).withAlpha (glow));
        g.fillEllipse (led.reduced (7));
    }
}

//==============================================================================
MareEditor::MareEditor (MareProcessor& p) : AudioProcessorEditor (p), proc (p), face (p)
{
    addAndMakeVisible (face);
    setResizable (true, true);
    setResizeLimits (528, 336, 1760, 1120);
    getConstrainer()->setFixedAspectRatio ((double) MareFace::W / MareFace::H);
    const int w = juce::jlimit (528, 1760, (int) p.state.state.getProperty ("largura", MareFace::W));
    setSize (w, juce::roundToInt (w * MareFace::H / (double) MareFace::W));
}

void MareEditor::resized()
{
    face.setTransform (juce::AffineTransform::scale ((float) getWidth() / MareFace::W, (float) getHeight() / MareFace::H));
    proc.state.state.setProperty ("largura", getWidth(), nullptr);
}
