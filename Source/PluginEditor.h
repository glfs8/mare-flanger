#pragma once
#include "PluginProcessor.h"

struct MareLook : juce::LookAndFeel_V4
{
    MareLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return text (19.0f); }
    juce::Font getPopupMenuFont() override { return text (18.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    juce::Font text (float px) const  { return juce::Font (juce::FontOptions (labels).withPointHeight (px)); }
    juce::Font title (float px) const { return juce::Font (juce::FontOptions (display).withPointHeight (px)); }
    juce::Typeface::Ptr labels, display;
};

// Pisante: desenha a porca de metal, o clique liga e desliga
struct Footswitch : juce::ToggleButton
{
    void paintButton (juce::Graphics&, bool, bool) override;
};

// Face do pedal, sempre em 880 x 560. O editor so aplica a escala.
class MareFace : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 880, H = 560;
    explicit MareFace (MareProcessor&);
    ~MareFace() override;
    void paint (juce::Graphics&) override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    void timerCallback() override;
    void paintWave (juce::Graphics&);
    float value (const char* id) const { return proc.state.getRawParameterValue (id)->load(); }

    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    MareProcessor& proc;
    MareLook look;
    Knob knobs[6];
    std::function<juce::String (double)> rateText;
    juce::ToggleButton matrix { "Filter Matrix" }, sync { "Sync BPM" };
    Footswitch bypass;
    juce::ComboBox division;
    std::unique_ptr<APVTS::ButtonAttachment> matrixAtt, syncAtt, bypassAtt;
    std::unique_ptr<APVTS::ComboBoxAttachment> divisionAtt;
};

class MareEditor : public juce::AudioProcessorEditor
{
public:
    explicit MareEditor (MareProcessor&);
    void resized() override;

private:
    MareProcessor& proc;
    MareFace face;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MareEditor)
};
