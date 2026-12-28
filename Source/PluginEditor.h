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
    mutable ClayCache pieces;
};

// Texto que so aparece enquanto se mexe no controle, e some suave depois de soltar
class Hint
{
public:
    void hold() { held = true; left = kStay + kFade; }
    void release() { held = false; left = kStay + kFade; }
    bool tick() { return ! held && left > 0 && --left < kFade; } // true quando precisa redesenhar
    float alpha() const { return juce::jlimit (0.0f, 1.0f, (float) left / (float) kFade); }

private:
    static constexpr int kStay = 32, kFade = 12; // quadros do relogio de 40 Hz: 0.8 s e 0.3 s
    int left = 0;
    bool held = false;
};

// Knob com cara: o nariz aponta o valor. Nome e valor gravados em volta.
struct FaceKnob : juce::Slider
{
    enum Who { rate, range, color, tone, mix, output };
    void place (int index);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    Who who = rate;
    inline static bool plain = false;
    const MareLook* look = nullptr;
    bool asleep = false, idle = false; // bypass; sem efeito no momento
    juce::String label, idleText;

    void mouseDown (const juce::MouseEvent& e) override { hint.hold(); repaint(); juce::Slider::mouseDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { hint.release(); juce::Slider::mouseUp (e); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { hint.release(); repaint(); juce::Slider::mouseWheelMove (e, w); }
    Hint hint;
};

// Alavanca: pra cima ligado, pra baixo desligado
struct LeverSwitch : juce::ToggleButton
{
    void paintButton (juce::Graphics&, bool, bool) override;
    void mouseDown (const juce::MouseEvent& e) override { hint.hold(); repaint(); juce::ToggleButton::mouseDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { hint.release(); juce::ToggleButton::mouseUp (e); }
    Hint hint;
    bool green = false;
    const MareLook* look = nullptr;
};

struct Stomp : juce::ToggleButton
{
    void paintButton (juce::Graphics&, bool, bool) override;
    const MareLook* look = nullptr;
};

// Seletor de compassos: os lados trocam, o meio abre a lista
struct BarsKnob : juce::Component, juce::SettableTooltipClient
{
    explicit BarsKnob (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { hint.hold(); repaint(); }
    void mouseUp (const juce::MouseEvent&) override;
    void set (int);
    Hint hint;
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
    int level() const;
    juce::Rectangle<int> boatArea (double) const;
    double otherPhase() const;
    bool twoBoats() const;
    float value (const char* id) const { return proc.state.getRawParameterValue (id)->load(); }
    juce::String key;
    juce::Rectangle<int> lastBoat, lastOther;
    double phase = 0;
};

// Tres trocas pequenas: paleta (so aparencia), tensao e mono/stereo/ping (som)
struct LookBar : juce::Component, juce::SettableTooltipClient
{
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    const MareLook* look = nullptr;
    static constexpr int starts[] = { 0, 100, 196, 300 };
    int itemAt (int x) const { int i = 0; while (i < 2 && x >= starts[i + 1]) ++i; return i; }
    void set (int item, int index);
    int current (int item) const;
    juce::StringArray names (int item) const;
    std::function<void (int theme)> change;
    juce::RangedAudioParameter *volts = nullptr, *width = nullptr;
};

// Nome do preset, riscado embaixo do logo: setas trocam, o nome abre o menu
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
    int arrowsAt = 40;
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
    PresetMenu& presetMenu() { return menu; }
    FaceKnob& knob (int i) { return knobs[i]; }
    void showHints();
    void tickHints();

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    void timerCallback() override;
    void applyLook();
    void paintBackground (juce::Graphics&);
    float value (const char* id) const { return proc.state.getRawParameterValue (id)->load(); }

    MareProcessor& proc;
    MareLook look;
    juce::Image background;
    LookBar lookBar;
    PresetMenu menu;
    PresetSign sign;
    int lastModes = -1, ticks = 0;
    Sea sea;
    FaceKnob knobs[6];
    std::unique_ptr<APVTS::SliderAttachment> knobAtt[6];
    LeverSwitch matrix, sync;
    Stomp bypass;
    BarsKnob division;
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
