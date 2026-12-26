#pragma once
#include "PluginProcessor.h"

struct MareLook : juce::LookAndFeel_V4
{
    MareLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

class MareEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MareEditor (MareProcessor&);
    ~MareEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    void timerCallback() override;
    float value (const char* id) const { return proc.state.getRawParameterValue (id)->load(); }

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    MareProcessor& proc;
    MareLook look;
    Knob knobs[6];
    juce::ToggleButton matrix { "Filter Matrix" }, sync { "Sync BPM" }, bypass { "Bypass" };
    juce::ComboBox division;
    std::unique_ptr<APVTS::ButtonAttachment> matrixAtt, syncAtt, bypassAtt;
    std::unique_ptr<APVTS::ComboBoxAttachment> divisionAtt;
    juce::Rectangle<int> graph;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MareEditor)
};
