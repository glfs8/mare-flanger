#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

struct Theme
{
    const char* name;
    juce::uint32 panel, sea, red;
    juce::uint32 knob;         // knobs, na cor das letras
    float ink;                 // quanto o risco na massa escurece
};

namespace themes
{
constexpr int count = 5, standard = 4;
extern const Theme all[count];
}

// Pecas da massinha renderizadas em 3D (Arte/massinha.bin), uma copia por processo
class ClayPack
{
public:
    ClayPack();
    struct Piece { int w = 0, h = 0, jpg = 0, png = 0; const char* data = nullptr; };
    juce::Image load (const juce::String& name, const Theme&, bool gray) const;
    juce::String frame (const juce::String& prefix, float proportion) const;
    static constexpr float width = 880.0f;
    float scale = 2.0f;

private:
    std::map<juce::String, Piece> pieces;
    std::map<juce::String, int> frames;
};

// Guarda as pecas ja pintadas na paleta atual
class ClayCache
{
public:
    void setTheme (int t) { if (t != theme) { theme = t; items.clear(); bytes = 0; } }
    void draw (juce::Graphics&, const juce::String& name, float x, float y, bool gray = false);
    juce::String frame (const juce::String& prefix, float proportion) const { return pack->frame (prefix, proportion); }

private:
    struct Item { juce::Image image; juce::uint32 used = 0; };
    juce::SharedResourcePointer<ClayPack> pack;
    std::map<juce::String, Item> items;
    size_t bytes = 0;
    juce::uint32 clock = 0;
    int theme = 0;
};
