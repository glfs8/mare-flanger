#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "FlangerDSP.h"
#include "Presets.h"

class MareProcessor : public juce::AudioProcessor
{
public:
    MareProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Mare"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }

    static const juce::StringArray divisionNames;
    // Em seminimas, considerando 4/4
    static constexpr double divisionBeats[] = { 32, 16, 8, 4, 2, 1, 0.5 };
    juce::AudioProcessorValueTreeState state;
    Presets presets;
    std::atomic<float> delayMsForUi { 1.3f }, phaseForUi { 0.0f };

private:
    float get (const char* id) const { return state.getRawParameterValue (id)->load(); }
    mare::Flanger flanger;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> active;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MareProcessor)
};
