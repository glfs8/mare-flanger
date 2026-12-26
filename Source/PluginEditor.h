#pragma once
#include "PluginProcessor.h"
#include "Look.h"

struct MareLook : juce::LookAndFeel_V4
{
    MareLook();
    juce::Font getPopupMenuFont() override { return text (18.0f); }
    juce::Font text (float px) const { return juce::Font (juce::FontOptions (face).withPointHeight (px)); }
    juce::Typeface::Ptr face;
    int theme = 0;
    bool clay = false;
    mutable ClayCache pieces;
};

// Knob com cara: o nariz aponta o valor. Nome e valor gravados em volta.
struct FaceKnob : juce::Slider
{
    enum Who { rate, range, color, tone, mix, output };
    void place (int index);
    void paintClay (juce::Graphics&);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    Who who = rate;
    const MareLook* look = nullptr;
    bool asleep = false, idle = false; // bypass; sem efeito no momento
    juce::String label, idleText;
};

// Mao de luva: pra cima ligado, pra baixo desligado
struct GloveSwitch : juce::ToggleButton
{
    void paintButton (juce::Graphics&, bool, bool) override;
    bool green = false;
    const MareLook* look = nullptr;
};

struct Stomp : juce::ToggleButton
{
    void paintButton (juce::Graphics&, bool, bool) override;
    const MareLook* look = nullptr;
};

// Faixa de compassos: setas trocam, o meio abre a lista
struct Ribbon : juce::Component, juce::SettableTooltipClient
{
    explicit Ribbon (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void set (int);
    juce::ParameterAttachment att;
    int index = 0;
    const MareLook* look = nullptr;
};

// O mar e um ciclo da varredura e o barco e a posicao atual
struct Sea : juce::Component
{
    explicit Sea (MareProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    void tick();
    float surface (double phase) const;
    MareProcessor& proc;
    const MareLook* look = nullptr;

private:
    void drawSea (juce::Graphics&);
    void paintClay (juce::Graphics&);
    int level() const;
    juce::Rectangle<int> boatArea (double) const;
    void drawBoat (juce::Graphics&, double);
    double otherPhase() const;
    bool twoBoats() const;
    float value (const char* id) const { return proc.state.getRawParameterValue (id)->load(); }
    juce::Image cache;
    juce::String key;
    juce::Rectangle<int> lastBoat, lastOther;
    double phase = 0;
};

// Quatro trocas pequenas: paleta e visual (so aparencia), tensao e mono/stereo/ping (som)
struct LookBar : juce::Component, juce::SettableTooltipClient
{
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    const MareLook* look = nullptr;
    static constexpr int starts[] = { 0, 84, 180, 268, 344 };
    int itemAt (int x) const { int i = 0; while (i < 3 && x >= starts[i + 1]) ++i; return i; }
    void set (int item, int index);
    int current (int item) const;
    juce::StringArray names (int item) const;
    std::function<void (int theme, bool clay)> change;
    juce::RangedAudioParameter *volts = nullptr, *width = nullptr;
};

// Plaquinha do topo: setas trocam de preset, o meio abre o menu
struct PresetSign : juce::Component, juce::SettableTooltipClient
{
    explicit PresetSign (Presets& p) : presets (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();
    Presets& presets;
    const MareLook* look = nullptr;
    std::function<void()> toggleMenu;
    bool menuOpen = false;

private:
    juce::String shown;
    bool changed = false;
};

// Menu de presets, desenhado dentro do pedal. Clicar num nome ja carrega, e o menu fica aberto pra comparar
struct PresetMenu : juce::Component
{
    PresetMenu (Presets&, const MareLook&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void open();
    void close();
    void askName();
    void tap (juce::Point<int>);
    juce::TextEditor& nameBox() { return name; }
    std::function<void()> onChange;

private:
    enum Action { none = -1, save, saveAs, remove, showFolder, ok, cancel, shut };
    static constexpr int rows = 10;
    juce::Rectangle<int> rowBounds (bool factory, int row) const;
    juce::Rectangle<int> actionBounds (Action) const;
    int presetAt (juce::Point<int>) const;
    Action actionAt (juce::Point<int>) const;
    void drawAction (juce::Graphics&, Action, const juce::String& label, bool enabled);
    void finishName (bool keep);
    int countOf (bool factory) const;
    Presets& presets;
    const MareLook& look;
    juce::TextEditor name;
    int hover = -1, scroll = 0;
    Action hoverAction = none;
    bool sure = false;
    juce::String note;
};

// Face do pedal, sempre em 880 x 560. O editor so aplica a escala.
class MareFace : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 880, H = 560;
    explicit MareFace (MareProcessor&);
    ~MareFace() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    PresetMenu& presetMenu() { return menu; }

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    void timerCallback() override;
    void applyLook();
    void paintBackground (juce::Graphics&);
    float value (const char* id) const { return proc.state.getRawParameterValue (id)->load(); }

    MareProcessor& proc;
    MareLook look;
    juce::Image background, grain;
    LookBar lookBar;
    PresetMenu menu;
    PresetSign sign;
    int lastModes = -1, ticks = 0;
    Sea sea;
    FaceKnob knobs[6];
    std::unique_ptr<APVTS::SliderAttachment> knobAtt[6];
    GloveSwitch matrix, sync;
    Stomp bypass;
    Ribbon division;
    std::unique_ptr<APVTS::ButtonAttachment> matrixAtt, syncAtt, bypassAtt;
};

class MareEditor : public juce::AudioProcessorEditor
{
public:
    explicit MareEditor (MareProcessor&);
    void resized() override;
    MareFace& pedal() { return face; }

private:
    MareProcessor& proc;
    MareFace face;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MareEditor)
};
