#include "PluginEditor.h"
#include <iostream>

static int falhas = 0;
static void checa (bool ok, const juce::String& nome, const juce::String& info = {})
{
    std::cout << (ok ? "ok     " : "FALHOU ") << nome << "  " << info << std::endl;
    if (! ok) ++falhas;
}

struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (true); return i;
    }
};

static void set (MareProcessor& p, const char* id, float v)
{
    auto* par = p.state.getParameter (id);
    par->setValueNotifyingHost (par->convertTo0to1 (v));
}

// Ganho em regime numa frequencia, com o delay parado (Filter Matrix)
static double ganhoDb (double fs, double hz, mare::Params p)
{
    mare::Flanger f; f.prepare (fs, 1);
    double re = 0, im = 0; const int n = (int) fs, skip = n / 2;
    for (int i = 0; i < n; ++i)
    {
        const double w = 2 * mare::kPi * hz * i / fs;
        float x = (float) (0.01 * std::sin (w)); float* d[] = { &x };
        f.process (d, 1, 1, p);
        if (i >= skip) { re += x * std::sin (w); im += x * std::cos (w); }
    }
    return 20 * std::log10 (2 * std::hypot (re, im) / (n - skip) / 0.01 + 1e-9);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    using juce::String;
    juce::Random rnd (1);

    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        {   // Mix 0 tem que devolver o sinal original
            mare::Flanger f; f.prepare (fs, 1); mare::Params p; p.mix = 0; double err = 0;
            for (int i = 0; i < 48000; ++i)
            {
                const float in = rnd.nextFloat() - 0.5f; float x = in; float* d[] = { &x };
                f.process (d, 1, 1, p); err = std::max (err, (double) std::abs (x - in));
            }
            checa (err < 1e-5, "mix 0 transparente " + String (fs), "erro " + String (err, 9));
        }
        {   // Delay medido por impulso
            for (double r : { 0.0, 0.5, 1.0 })
            {
                mare::Flanger f; f.prepare (fs, 1); mare::Params p;
                p.matrix = true; p.range = r; p.mix = 1; p.color = 0; p.toneHz = 18000;
                double best = 0; int at = 0;
                for (int i = 0; i < 2000; ++i)
                {
                    float x = i == 0 ? 0.1f : 0.0f; float* d[] = { &x };
                    f.process (d, 1, 1, p);
                    if (std::abs (x) > best) { best = std::abs (x); at = i; }
                }
                const double want = mare::Flanger::targetDelayMs (r, true, 0), got = at * 1000.0 / fs;
                checa (std::abs (got - want) < 0.07, "delay " + String (want, 2) + " ms " + String (fs), "medido " + String (got, 3));
            }
        }
        {   // Color no maximo com sinal alto nao pode disparar
            mare::Flanger f; f.prepare (fs, 2); mare::Params p; p.color = 1; p.range = 1; p.rateHz = 10; p.toneHz = 18000;
            double peak = 0, tail = 0; const int n = (int) fs * 6;
            for (int i = 0; i < n; ++i)
            {
                float a = i < n / 2 ? rnd.nextFloat() * 2 - 1 : 0.0f, b = a; float* d[] = { &a, &b };
                f.process (d, 2, 1, p); peak = std::max (peak, (double) std::abs (a));
                if (i > n - 4800) tail = std::max (tail, (double) std::abs (a));
            }
            checa (std::isfinite (peak) && peak < 16 && tail < 1e-3, "Color maximo estavel " + String (fs), "pico " + String (peak, 2) + " cauda " + String (tail, 9));
        }
    }

    {   // Cortes fundos e picos com Color, como no circuito (a realimentacao sai depois da soma)
        mare::Params p; p.matrix = true; p.range = 0.25;
        const auto mede = [&] (double cor, double& corte, double& pico)
        {
            p.color = cor; corte = 99; pico = -99;
            for (double hz = 300; hz < 1500; hz += 4) { const double g = ganhoDb (48000, hz, p); corte = std::min (corte, g); pico = std::max (pico, g); }
        };
        double c0, p0, c1, p1;
        mede (0, c0, p0); mede (1, c1, p1);
        checa (c0 < -35 && c1 < -35, "cortes fundos com qualquer Color", String (c0, 1) + " e " + String (c1, 1) + " dB");
        checa (p1 > p0 + 7, "Color aumenta ressonancia", String (p0, 1) + " -> " + String (p1, 1) + " dB");
    }
    {   // Varredura do circuito: 1.34 a 10.45 V com Range no maximo, 1.66 a 3.30 V no minimo
        const auto v = [] (double r, double ph) { return mare::Flanger::sweepVolts (r, false, ph); };
        checa (std::abs (v (1, 0) - 1.34) < 0.02 && std::abs (v (1, 0.5) - 10.45) < 0.03 && std::abs (v (0, 0) - 1.655) < 0.01 && std::abs (v (0, 0.5) - 3.297) < 0.01,
               "tensoes da varredura", String (v (1, 0), 2) + " a " + String (v (1, 0.5), 2) + " V");
    }

    {   // Mono, stereo e ping com a mesma entrada nos dois lados
        const auto diferenca = [&] (int modo, bool entradaDiferente)
        {
            mare::Flanger f; f.prepare (48000, 2); mare::Params p; p.stereo = modo; p.color = 1; p.range = 1; p.rateHz = 2;
            double dif = 0, soma = 0, pico = 0;
            for (int i = 0; i < 48000 * 4; ++i)
            {
                float a = rnd.nextFloat() - 0.5f, b = entradaDiferente ? rnd.nextFloat() - 0.5f : a; float* d[] = { &a, &b };
                f.process (d, 2, 1, p); dif += (a - b) * (a - b); soma += a * a + b * b; pico = std::max (pico, (double) std::abs (a) + std::abs (b));
            }
            return pico < 40 && std::isfinite (pico) ? dif / soma : -1.0;
        };
        const double m = diferenca (0, true), s = diferenca (1, false), g = diferenca (2, false);
        checa (m >= 0 && m < 1e-9, "mono igual nos dois lados", String (m, 12));
        checa (s > 0.05 && g > 0.05, "stereo e ping abrem o som", String (s, 2) + " / " + String (g, 2));
        checa (std::abs (mare::Flanger::sweepVolts (1, false, 0, true) - 1.26) < 0.01 && std::abs (mare::Flanger::sweepVolts (1, false, 0.5, true) - 10.31) < 0.01
               && std::abs (mare::Flanger::sweepVolts (1, true, 0, true) - 9.24) < 0.01, "tensoes medidas no pedal real");
    }

    MareProcessor proc; Head head; proc.setPlayHead (&head);
    juce::MidiBuffer midi;
    const auto roda = [&] (int blocks, int bs, bool ruido)
    {
        juce::AudioBuffer<float> b (2, bs);
        double maxErr = 0;
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) b.setSample (c, i, ruido ? rnd.nextFloat() - 0.5f : 0.3f);
            juce::AudioBuffer<float> in (b);
            proc.processBlock (b, midi);
            head.ppq += bs / 48000.0 * head.bpm / 60.0;
            if (k == blocks - 1) for (int i = 0; i < bs; ++i) maxErr = std::max (maxErr, (double) std::abs (b.getSample (0, i) - in.getSample (0, i)));
        }
        return maxErr;
    };
    proc.prepareToPlay (48000, 256);
    {   // Sync: mesmo ponto da musica, mesmo ponto da varredura
        set (proc, "sync", 1); set (proc, "division", 3);
        head.ppq = 0; roda (200, 256, true); const double a = proc.delayMsForUi;
        head.ppq = 400; roda (200, 256, true); const double b = proc.delayMsForUi;
        checa (std::abs (a - b) < 0.01, "sync repete a varredura", String (a, 4) + " / " + String (b, 4));
        set (proc, "sync", 0);
    }
    checa (roda (4, 1000, true) > 0.001, "bloco maior que o combinado");
    set (proc, "bypass", 1);
    checa (roda (20, 256, true) == 0.0, "bypass identico a entrada");
    set (proc, "bypass", 0);
    {
        set (proc, "color", 0.8f); juce::MemoryBlock m; proc.getStateInformation (m);
        MareProcessor outro; outro.setStateInformation (m.getData(), (int) m.getSize());
        checa (std::abs (outro.state.getRawParameterValue ("color")->load() - 0.8f) < 1e-4, "salva e recupera estado");
    }
    {
        const double t0 = juce::Time::getMillisecondCounterHiRes(); roda (48000 * 20 / 256, 256, true);
        const double pct = (juce::Time::getMillisecondCounterHiRes() - t0) / 20000.0 * 100.0;
        checa (pct < 10, "uso de CPU", String (pct, 2) + " % de um nucleo");
    }

    {   // Presets: salvar, trocar, carregar, regravar, apagar e voltar com o projeto
        Presets::testFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("mare_presets", "");
        MareProcessor a; auto& p = a.presets; p.refresh();
        const int fabrica = (int) p.items().size();
        checa (fabrica == 10 && p.current() == 0 && ! p.modified(), "abre no Default");
        set (a, "color", 0.33f); set (a, "tone", 4321); set (a, "width", 2); set (a, "rate", 0.77f);
        checa (p.modified(), "percebe que mexeu");
        checa (p.saveAs ("Meu / teste: 1") && (int) p.items().size() == fabrica + 1 && ! p.modified(), "salva preset novo", p.currentName());
        const auto meu = p.currentName();
        p.load (3); checa (p.currentName() == "Eight Bar Rise" && a.state.getRawParameterValue ("sync")->load() > 0.5f, "carrega preset de fabrica");
        p.step (-1); checa (p.currentName() == "Slow Jet", "seta volta um");
        p.load (fabrica);
        checa (p.currentName() == meu && std::abs (a.state.getRawParameterValue ("color")->load() - 0.33f) < 0.001f && std::abs (a.state.getRawParameterValue ("tone")->load() - 4321) < 5
               && a.state.getRawParameterValue ("width")->load() > 1.5f && std::abs (a.state.getRawParameterValue ("rate")->load() - 0.77f) < 0.01f, "recupera todos os valores");
        set (a, "color", 0.9f); checa (p.modified() && p.save() && ! p.modified(), "regrava por cima");
        checa (p.freeName ("Default") == "Default 2", "sugere nome livre");
        juce::MemoryBlock m; a.getStateInformation (m);
        MareProcessor b; b.setStateInformation (m.getData(), (int) m.getSize());
        checa (b.presets.currentName() == meu && ! b.presets.modified(), "projeto lembra o preset");
        Presets::folder().getChildFile ("quebrado.mare").replaceWithText ("<lixo");
        p.refresh(); checa ((int) p.items().size() == fabrica + 1, "ignora arquivo quebrado");
        p.load (0); checa (! p.save() && ! p.removeCurrent(), "fabrica nao regrava nem apaga");
        p.load (fabrica); checa (p.removeCurrent() && (int) p.items().size() == fabrica, "apaga preset");
        {   // o menu, clicando nos lugares de verdade
            std::unique_ptr<juce::AudioProcessorEditor> ed (a.createEditor()); auto& menu = dynamic_cast<MareEditor*> (ed.get())->pedal().presetMenu();
            menu.open(); menu.tap ({ 200, 76 + 29 * 6 + 14 });
            checa (p.currentName() == "Ping Tide" && menu.isVisible(), "menu: clicar carrega e fica aberto");
            set (a, "color", 0.2f); menu.tap ({ 270, 399 }); menu.nameBox().setText ("Clicado"); menu.tap ({ 490, 399 });
            checa (p.currentName() == "Clicado" && ! p.modified(), "menu: save as");
            set (a, "color", 0.4f); menu.tap ({ 170, 399 }); checa (! p.modified(), "menu: save");
            menu.tap ({ 200, 90 }); menu.tap ({ 500, 90 }); checa (p.currentName() == "Clicado" && std::abs (a.state.getRawParameterValue ("color")->load() - 0.4f) < 0.01f, "menu: volta pro meu preset");
            menu.tap ({ 470, 399 }); const bool ainda = (int) p.items().size() == fabrica + 1; menu.tap ({ 470, 399 });
            checa (ainda && (int) p.items().size() == fabrica, "menu: apagar pede confirmacao");
            menu.tap ({ 20, 500 }); checa (! menu.isVisible(), "menu: clicar fora fecha");
        }
        // nivel dos presets de fabrica em relacao a entrada
        for (int i = 0; i < fabrica; ++i)
        {
            p.load (i); a.prepareToPlay (48000, 512); juce::AudioBuffer<float> buf (2, 512); double ein = 0, eout = 0, lp = 0; juce::Random r2 (3); juce::MidiBuffer mb;
            for (int k = 0; k < 900; ++k)
            {
                for (int n = 0; n < 512; ++n) { lp += 0.12 * (r2.nextFloat() - 0.5 - lp); buf.setSample (0, n, (float) lp); buf.setSample (1, n, (float) lp); ein += 2 * lp * lp; }
                a.processBlock (buf, mb); for (int c = 0; c < 2; ++c) for (int n = 0; n < 512; ++n) eout += buf.getSample (c, n) * buf.getSample (c, n);
            }
            const double db = 10 * std::log10 (eout / ein);
            checa (std::abs (db + 1) < 1.5, "nivel de " + p.items()[(size_t) i].name, String (db, 1) + " dB");
        }
    }
    if (argc > 1)
    {   // Imagens da interface
        const juce::File dir { String (argv[1]) };
        const auto foto = [&] (const char* nome, int largura)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            ed->setSize (largura, largura * MareFace::H / MareFace::W);
            juce::PNGImageFormat png; const auto img = dir.getChildFile (nome); img.deleteFile();
            juce::FileOutputStream s (img);
            png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), s);
        };
        const auto vai = [&] (double ppq) { head.ppq = ppq; roda (1, 256, true); };
        set (proc, "color", 0.6f); set (proc, "sync", 1); set (proc, "division", 2);
        vai (5.2); foto ("sync2.png", 880);
        set (proc, "division", 0); vai (9); foto ("sync8.png", 528);
        const auto veste = [&] (int tema) { proc.state.state.setProperty ("theme", tema, nullptr); };
        set (proc, "division", 2); vai (5.2);
        for (int i = 0; i < 5; ++i)
        {
            veste (i); foto (("massinha" + String (i) + ".png").toRawUTF8(), 880);
        }
        veste (4); set (proc, "sync", 1); 
        for (auto* q : { "rate", "range", "color", "tone", "mix", "output" }) printf ("V %s %f\n", q, proc.state.getParameter (q)->getValue());
{ int e = 0; FaceKnob::plain = true; for (juce::uint32 c : { 0xff26343fu, 0xff2f5a72u, 0xffc4513fu, 0xff7f8c45u }) { ClayCache::knobColour = c; foto (("aeon" + String (e++) + ".png").toRawUTF8(), 880); } }
        FaceKnob::plain = false;
        for (auto* n : { "Lagoa", "Verso limpo", "Refrao aberto" }) { set (proc, "color", proc.state.getRawParameterValue ("color")->load() + 0.03f); proc.presets.saveAs (n); }
        for (int c = 0; c < 1; ++c)
            for (int modo = 0; modo < 2; ++modo)
            {
                veste (0); proc.presets.load (modo ? 2 : 11); set (proc, "mix", 0.45f);
                std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor()); auto& menu = dynamic_cast<MareEditor*> (ed.get())->pedal().presetMenu();
                menu.open(); if (modo) menu.askName();
                juce::PNGImageFormat png; const auto f = dir.getChildFile ("menu" + String (c) + String (modo) + ".png"); f.deleteFile(); juce::FileOutputStream s (f);
                png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), s);
            }
        proc.presets.load (0); set (proc, "sync", 1); set (proc, "color", 0.6f);
        set (proc, "width", 2); set (proc, "voltage", 1);
        veste (0); foto ("ping_m.png", 880);
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor()); auto& pedal = dynamic_cast<MareEditor*> (ed.get())->pedal(); auto& k = pedal.knob (2).hint;
            checa (k.alpha() == 0.0f, "textos comecam escondidos");
            pedal.showHints(); checa (k.alpha() == 1.0f, "texto aparece ao mexer");
            juce::PNGImageFormat png; const auto f = dir.getChildFile ("mexendo.png"); f.deleteFile(); juce::FileOutputStream s (f);
            png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), s);
            for (int i = 0; i < 38; ++i) pedal.tickHints();
            checa (k.alpha() > 0.3f && k.alpha() < 0.7f, "texto some aos poucos");
            for (int i = 0; i < 20; ++i) pedal.tickHints();
            checa (k.alpha() == 0.0f, "texto escondido de novo");
            k.hold(); for (int i = 0; i < 200; ++i) pedal.tickHints();
            checa (k.alpha() == 1.0f, "texto fica enquanto segura");
        }
        veste (4);
        set (proc, "sync", 0); set (proc, "range", 0.3f); set (proc, "rate", 6); set (proc, "color", 0.95f); set (proc, "mix", 0.2f); set (proc, "output", -14); set (proc, "tone", 3000); roda (1, 256, true); foto ("m_livre.png", 880);
        set (proc, "matrix", 1); set (proc, "range", 0.7f); roda (1, 256, true); foto ("m_matrix.png", 880);
        set (proc, "matrix", 0); set (proc, "bypass", 1); foto ("m_bypass.png", 880);
    }
    {   // O visual volta com o projeto
        proc.state.state.setProperty ("theme", 4, nullptr);
        juce::MemoryBlock m; proc.getStateInformation (m);
        MareProcessor outro; outro.setStateInformation (m.getData(), (int) m.getSize());
        checa ((int) outro.state.state.getProperty ("theme") == 4, "paleta salva no projeto");
    }
    std::cout << (falhas == 0 ? "TUDO OK" : "HOUVE FALHAS") << std::endl;
    return falhas == 0 ? 0 : 1;
}
