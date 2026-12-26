#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Motor do flanger. Nao depende do JUCE.
//
// entrada -> corte de graves -> +-> seco ---------------------------+-> soma -> devolve graves -> saida
//                               |                                   |
//                               +-> (+) -> saturacao -> LP -> delay -> LP -+
//                                    ^                                     |
//                                    +------ Color (passa-alta) -----------+
namespace mare
{
constexpr double kPi = 3.14159265358979323846;

// ===== VALORES PARA AJUSTAR DE OUVIDO =====
constexpr double kDelayMinMs  = 0.20;   // medicao de forum, Deluxe vintage com SAD1024
constexpr double kDelayMaxMs  = 8.83;   // idem
constexpr double kLowCutHz    = 150.0;  // estimativa: graves reduzidos antes do delay
constexpr double kLowCutDb    = -9.0;   // estimativa: quanto reduz (e devolve no fim)
constexpr double kFeedbackMax = 0.92;   // Color no maximo, sempre abaixo de 1
constexpr double kFeedbackHpHz = 60.0;  // estimativa: capacitor de acoplamento
constexpr double kLfoCurve    = 0.25;   // 0 = triangulo puro, 1 = bem arredondado (RC)
// ==========================================

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    void lowpass (double fs, double hz)
    {
        const double w = 2.0 * kPi * std::min (hz, fs * 0.45) / fs;
        const double c = std::cos (w), alpha = std::sin (w) / std::sqrt (2.0);
        const double a0 = 1.0 + alpha;
        b0 = b2 = (1.0 - c) * 0.5 / a0;
        b1 = (1.0 - c) / a0;
        a1 = -2.0 * c / a0;
        a2 = (1.0 - alpha) / a0;
    }

    struct State { double z1 = 0, z2 = 0; };

    double process (double x, State& s) const
    {
        const double y = b0 * x + s.z1;
        s.z1 = b1 * x - a1 * y + s.z2;
        s.z2 = b2 * x - a2 * y;
        return y;
    }
};

struct Params
{
    double rateHz = 0.3;     // ciclos por segundo
    double range = 0.7;      // 0..1
    double color = 0.5;      // 0..1
    bool   matrix = false;   // Filter Matrix: LFO parado, Range escolhe o delay
    double toneHz = 10000.0; // filtro do caminho com delay
    double mix = 0.5;        // 0 seco, 0.5 cortes mais fundos, 1 so delay
    double outGain = 1.0;
    double syncPhase = -1.0; // >= 0: fase travada no host no inicio do bloco
};

class Flanger
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        size = 1;
        while (size < (int) (fs * 0.012) + 8) size <<= 1;
        ch.assign ((size_t) numChannels, {});
        for (auto& c : ch) c.buf.assign ((size_t) size, 0.0);

        // Shelf de graves de 1a ordem e o inverso exato dela
        const double g = std::pow (10.0, kLowCutDb / 20.0);
        const double t = std::tan (kPi * kLowCutHz / fs);
        preB0 = (1.0 + t * g) / (1.0 + t);
        preB1 = (t * g - 1.0) / (1.0 + t);
        preA1 = (t - 1.0) / (1.0 + t);
        fbHp = 1.0 - std::exp (-2.0 * kPi * kFeedbackHpHz / fs);
        smooth = 1.0 - std::exp (-1.0 / (0.020 * fs));
        delaySmooth = 1.0 - std::exp (-1.0 / (0.004 * fs));
        lastTone = -1.0;
        write = 0;
        primed = false;
    }

    static double lfoShape (double phase)
    {
        const double tri = phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0;
        const double round = 0.5 - 0.5 * std::cos (kPi * tri);
        return tri + kLfoCurve * (round - tri);
    }

    // No circuito a tensao do LFO acompanha o tempo de delay, entao a varredura e linear em ms.
    static double targetDelayMs (double range, bool matrix, double phase)
    {
        const double ratio = kDelayMaxMs / kDelayMinMs;
        if (matrix)
            return kDelayMinMs * std::pow (ratio, range);
        const double centre = std::sqrt (kDelayMinMs * kDelayMaxMs);
        const double spread = std::pow (ratio, 0.5 * range);
        const double lo = centre / spread, hi = centre * spread;
        return lo + (hi - lo) * lfoShape (phase);
    }

    void process (float* const* data, int numCh, int numSamples, const Params& p)
    {
        numCh = std::min (numCh, (int) ch.size());
        if (p.toneHz != lastTone) { lp.lowpass (fs, p.toneHz); lastTone = p.toneHz; }
        if (p.syncPhase >= 0.0) phase = p.syncPhase - std::floor (p.syncPhase);

        if (! primed)
        {
            range = p.range; fb = p.color * kFeedbackMax; mix = p.mix; out = p.outGain;
            delayMs = targetDelayMs (range, p.matrix, phase);
            primed = true;
        }

        const double inc = p.rateHz / fs;
        const int mask = size - 1;

        for (int n = 0; n < numSamples; ++n)
        {
            range += smooth * (p.range - range);
            fb    += smooth * (p.color * kFeedbackMax - fb);
            mix   += smooth * (p.mix - mix);
            out   += smooth * (p.outGain - out);
            delayMs += delaySmooth * (targetDelayMs (range, p.matrix, phase) - delayMs);

            phase += inc;
            phase -= std::floor (phase);

            const double d = std::max (2.0, delayMs * 0.001 * fs);
            const int    di = (int) d;
            const double f = d - di;

            for (int c = 0; c < numCh; ++c)
            {
                auto& s = ch[(size_t) c];
                double x = data[c][n];
                if (! std::isfinite (x)) x = 0.0;

                const double dry = preB0 * x + preB1 * s.preX - preA1 * s.preY;
                s.preX = x; s.preY = dry;

                // Saturacao suave: segura a realimentacao
                const double in = dry + fb * s.fbSample;
                s.buf[(size_t) write] = lp.process (2.0 * std::tanh (0.5 * in), s.lpIn);

                // Interpolacao Hermite cubica
                const auto at = [&] (int k) { return s.buf[(size_t) ((write - k) & mask)]; };
                const double ym = at (di - 1), y0 = at (di), y1 = at (di + 1), y2 = at (di + 2);
                const double c1 = 0.5 * (y1 - ym);
                const double c2 = ym - 2.5 * y0 + 2.0 * y1 - 0.5 * y2;
                const double c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
                const double wet = lp.process (((c3 * f + c2) * f + c1) * f + y0, s.lpOut);

                s.hp += fbHp * (wet - s.hp);
                s.fbSample = wet - s.hp;

                const double sum = (1.0 - mix) * dry + mix * wet;
                const double y = (sum + preA1 * s.postX - preB1 * s.postY) / preB0;
                s.postX = sum; s.postY = y;
                data[c][n] = (float) (y * out);
            }
            write = (write + 1) & mask;
        }
    }

    double currentPhase() const { return phase; }
    double currentDelayMs() const { return delayMs; }

private:
    struct Channel
    {
        std::vector<double> buf;
        Biquad::State lpIn, lpOut;
        double preX = 0, preY = 0, postX = 0, postY = 0, hp = 0, fbSample = 0;
    };
    std::vector<Channel> ch;
    Biquad lp;
    double fs = 48000, preB0 = 1, preB1 = 0, preA1 = 0, fbHp = 0, smooth = 1, delaySmooth = 1;
    double lastTone = -1, phase = 0, range = 0, fb = 0, mix = 0.5, out = 1, delayMs = 1;
    int size = 0, write = 0;
    bool primed = false;
};
} // namespace mare
