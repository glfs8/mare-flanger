#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray MareProcessor::divisionNames { "8 compassos", "4 compassos", "2 compassos",
                                                       "1 compasso", "1/2", "1/4", "1/8" };
// Em seminimas, considerando 4/4
static constexpr double divisionBeats[] = { 32, 16, 8, 4, 2, 1, 0.5 };

static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    using namespace juce;
    using F = AudioParameterFloat;
    using B = AudioParameterBool;
    const auto id = [] (const char* s) { return ParameterID { s, 1 }; };
    const auto pct = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
        .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; });
    const auto unit = [] (const char* u, int decimals)
    {
        return AudioParameterFloatAttributes().withStringFromValueFunction (
            [u, decimals] (float v, int) { return String (v, decimals) + " " + u; });
    };
    NormalisableRange<float> rate (0.03f, 10.0f), tone (2000.0f, 18000.0f);
    rate.setSkewForCentre (0.5f);
    tone.setSkewForCentre (7000.0f);

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<F> (id ("rate"),  "Rate",  rate, 0.25f, unit ("Hz", 2)));
    l.add (std::make_unique<F> (id ("range"), "Range", NormalisableRange<float> (0, 1), 0.7f, pct));
    l.add (std::make_unique<F> (id ("color"), "Color", NormalisableRange<float> (0, 1), 0.5f, pct));
    l.add (std::make_unique<F> (id ("tone"),  "Tone",  tone, 10000.0f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return String (v / 1000.0f, 1) + " kHz"; })
            .withValueFromStringFunction ([] (const String& s)
                { const float v = s.getFloatValue(); return v < 100.0f ? v * 1000.0f : v; })));
    l.add (std::make_unique<F> (id ("mix"),   "Mix",   NormalisableRange<float> (0, 1), 0.5f, pct));
    l.add (std::make_unique<F> (id ("output"), "Output", NormalisableRange<float> (-18, 12), 0.0f, unit ("dB", 1)));
    l.add (std::make_unique<B> (id ("matrix"), "Filter Matrix", false));
    l.add (std::make_unique<B> (id ("sync"), "Sync", false));
    l.add (std::make_unique<AudioParameterChoice> (id ("division"), "Divisao", MareProcessor::divisionNames, 2));
    l.add (std::make_unique<B> (id ("bypass"), "Bypass", false));
    return l;
}

MareProcessor::MareProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "MARE", makeLayout()) {}

bool MareProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == l.getMainInputChannelSet()
        && (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo());
}

void MareProcessor::prepareToPlay (double fs, int block)
{
    const int channels = juce::jmax (1, getTotalNumOutputChannels());
    flanger.prepare (fs, channels);
    dry.setSize (channels, block);
    active.reset (fs, 0.01);
    active.setCurrentAndTargetValue (get ("bypass") > 0.5f ? 0.0f : 1.0f);
}

void MareProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin (buffer.getNumChannels(), dry.getNumChannels());
    const int total = buffer.getNumSamples();
    if (total == 0 || dry.getNumSamples() == 0) return;

    mare::Params p;
    p.rateHz  = get ("rate");
    p.range   = get ("range");
    p.color   = get ("color");
    p.matrix  = get ("matrix") > 0.5f;
    p.toneHz  = get ("tone");
    p.mix     = get ("mix");
    p.outGain = juce::Decibels::decibelsToGain (get ("output"));

    if (get ("sync") > 0.5f)
    {
        const double beats = divisionBeats[juce::jlimit (0, 6, (int) get ("division"))];
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition())
                    {
                        const double cycles = *ppq / beats;
                        p.syncPhase = cycles - std::floor (cycles);
                    }
            }
        p.rateHz = bpm / 60.0 / beats;
    }

    active.setTargetValue (get ("bypass") > 0.5f ? 0.0f : 1.0f);

    // Alguns hosts mandam blocos maiores que o combinado
    for (int start = 0; start < total; start += dry.getNumSamples())
    {
        const int n = juce::jmin (dry.getNumSamples(), total - start);
        float* ptr[2] = {};
        for (int c = 0; c < channels; ++c)
        {
            dry.copyFrom (c, 0, buffer, c, start, n);
            ptr[c] = buffer.getWritePointer (c, start);
        }
        flanger.process (ptr, channels, n, p);
        p.syncPhase = -1.0;

        for (int i = 0; i < n; ++i)
        {
            const float a = active.getNextValue();
            if (a < 1.0f)
                for (int c = 0; c < channels; ++c)
                    ptr[c][i] = a * ptr[c][i] + (1.0f - a) * dry.getSample (c, i);
        }
    }
    delayMsForUi = (float) flanger.currentDelayMs();
}

void MareProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void MareProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MareProcessor::createEditor() { return new MareEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MareProcessor(); }
