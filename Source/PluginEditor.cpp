#include "PluginEditor.h"
#include <complex>

namespace
{
const juce::Colour kBg (0xff10262b), kPanel (0xff17343a), kLine (0xff2c535a),
                   kText (0xffe9efe6), kDim (0xff9db8b6), kAccent (0xffffb45c);
const char* kIds[]   = { "rate", "range", "color", "tone", "mix", "output" };
const char* kNames[] = { "Rate", "Range", "Color", "Tone", "Mix", "Output" };
}

MareLook::MareLook()
{
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, kDim);
    setColour (juce::ComboBox::backgroundColourId, kPanel);
    setColour (juce::ComboBox::outlineColourId, kLine);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::arrowColourId, kDim);
    setColour (juce::PopupMenu::backgroundColourId, kPanel);
    setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kLine);
}

void MareLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                 float a0, float a1, juce::Slider& s)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;
    const juce::PathStrokeType stroke (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track, fill;
    track.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, a1, true);
    g.setColour (kLine.withMultipliedAlpha (alpha));
    g.strokePath (track, stroke);
    fill.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, ang, true);
    g.setColour (kAccent.withMultipliedAlpha (alpha));
    g.strokePath (fill, stroke);
    g.setColour (kPanel);
    g.fillEllipse (juce::Rectangle<float> (2 * r - 18, 2 * r - 18).withCentre (c));
    g.setColour (kText.withMultipliedAlpha (alpha));
    g.drawLine ({ c.getPointOnCircumference (r * 0.30f, ang), c.getPointOnCircumference (r * 0.66f, ang) }, 3.0f);
}

void MareLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const bool on = b.getToggleState();
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (on ? kAccent : (over ? kLine : kPanel));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? kAccent : kLine);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.setColour (on ? kBg : kText);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

MareEditor::MareEditor (MareProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    for (int i = 0; i < 6; ++i)
    {
        auto& k = knobs[i];
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        k.label.setText (kNames[i], juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (juce::FontOptions (15.0f));
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
        k.att = std::make_unique<APVTS::SliderAttachment> (p.state, kIds[i], k.slider);
    }
    for (auto* b : { &matrix, &sync, &bypass }) addAndMakeVisible (*b);
    division.addItemList (MareProcessor::divisionNames, 1);
    addAndMakeVisible (division);
    matrixAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "matrix", matrix);
    syncAtt   = std::make_unique<APVTS::ButtonAttachment> (p.state, "sync", sync);
    bypassAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "bypass", bypass);
    divisionAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.state, "division", division);
    setSize (660, 400);
    timerCallback();
    startTimerHz (30);
}

MareEditor::~MareEditor() { setLookAndFeel (nullptr); }

void MareEditor::timerCallback()
{
    const bool m = value ("matrix") > 0.5f, s = value ("sync") > 0.5f;
    knobs[0].slider.setEnabled (! m && ! s);
    sync.setEnabled (! m);
    division.setEnabled (! m && s);
    repaint (graph);
}

void MareEditor::resized()
{
    auto r = getLocalBounds().reduced (20);
    auto top = r.removeFromTop (30);
    bypass.setBounds (top.removeFromRight (90));
    r.removeFromTop (12);
    graph = r.removeFromTop (130);
    r.removeFromTop (14);
    auto bottom = r.removeFromBottom (30);
    matrix.setBounds (bottom.removeFromLeft (130));
    bottom.removeFromLeft (10);
    sync.setBounds (bottom.removeFromLeft (110));
    bottom.removeFromLeft (10);
    division.setBounds (bottom.removeFromLeft (150));
    r.removeFromBottom (12);
    const int w = r.getWidth() / 6;
    for (auto& k : knobs)
    {
        auto c = r.removeFromLeft (w);
        k.label.setBounds (c.removeFromTop (20));
        k.slider.setBounds (c);
    }
}

void MareEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kText);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText (juce::String::fromUTF8 ("Mar\xc3\xa9 Flanger"), 20, 20, 300, 30, juce::Justification::centredLeft);

    const auto a = graph.toFloat();
    g.setColour (kPanel);
    g.fillRoundedRectangle (a, 6.0f);

    // Resposta do pente neste instante, 50 Hz a 18 kHz
    const double delay = proc.delayMsForUi * 0.001, mix = value ("mix");
    const double fb = value ("color") * mare::kFeedbackMax, tone = value ("tone");
    juce::Path path;
    for (int x = 0; x <= graph.getWidth(); ++x)
    {
        const double f = 50.0 * std::pow (360.0, x / (double) graph.getWidth());
        const double lp = 1.0 / (1.0 + std::pow (f / tone, 4.0)); // dois Butterworth de 2a ordem
        const auto z = std::polar (lp, -2.0 * mare::kPi * f * delay);
        const double mag = std::abs ((1.0 - mix) + mix * z / (1.0 - fb * z));
        const double db = juce::jlimit (-36.0, 18.0, juce::Decibels::gainToDecibels (mag, -60.0));
        const float y = a.getBottom() - 6.0f - (float) ((db + 36.0) / 54.0) * (a.getHeight() - 12.0f);
        x == 0 ? path.startNewSubPath (a.getX(), y) : path.lineTo (a.getX() + (float) x, y);
    }
    g.saveState();
    g.reduceClipRegion (graph);
    g.setColour (kAccent.withAlpha (value ("bypass") > 0.5f ? 0.3f : 1.0f));
    g.strokePath (path, juce::PathStrokeType (2.0f));
    g.restoreState();
    g.setColour (kDim);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (juce::String (delay * 1000.0, 2) + " ms", graph.reduced (10, 6), juce::Justification::topLeft);
}
