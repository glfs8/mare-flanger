#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Presets guardam so o som. Paleta, visual e bypass ficam de fora.
// Os do usuario sao arquivos .mare, um por preset, numa pasta que sobrevive a atualizacoes.
class Presets
{
public:
    explicit Presets (juce::AudioProcessorValueTreeState&);

    struct Item
    {
        juce::String name;
        bool factory = true;
        juce::NamedValueSet values;
        juce::File file;
    };

    void refresh();                                  // rele a pasta
    const std::vector<Item>& items() const { return list; }
    int current() const;                             // -1 se nao existe mais
    juce::String currentName() const;
    bool modified() const;                           // mexeu depois de carregar?

    void load (int index);
    void step (int delta);
    bool saveAs (const juce::String& name);          // grava como preset do usuario e passa a usar ele
    bool save();                                     // regrava o atual, so se for do usuario
    bool removeCurrent();                            // manda pro Lixo
    juce::String freeName (const juce::String& wish) const;
    static juce::String cleanName (const juce::String&);
    static juce::File folder();
    static juce::File testFolder;

private:
    juce::NamedValueSet capture() const;
    void remember (const Item&);
    juce::AudioProcessorValueTreeState& state;
    std::vector<Item> list;
};
