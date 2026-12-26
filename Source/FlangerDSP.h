#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Motor do flanger, calculado a partir dos valores do circuito do Deluxe com SAD1024.
// Nao depende do JUCE.
//
// entrada -> (+) -> enfase de agudos -> +-> seco -------------+-> soma -> de-enfase -> saida
//             ^                         +-> BBD (delay) ------+                    |
//             +---------------- Color (menos grave) <------------------------------+
//
// A realimentacao sai DEPOIS da soma, ja com seco e delay juntos. Por isso os cortes
// continuam fundos mesmo com Color alto.
namespace mare
{
constexpr double kPi = 3.14159265358979323846;

// ===== TENSOES DO LFO E DO CLOCK (calculadas do circuito) =====
struct Supply { double ref, low, high, gain; };

// Calculado do esquema: varre de 1.34 a 10.45 V com Range no maximo (Matrix: 1.73 a 9.58 V)
constexpr Supply kSchematic { 15.0 * 820.0 / (3900.0 + 2400.0 + 820.0), // R22/R23/R24
                              4.54 * 27.0 / 74.0, 9.04 * 27.0 / 74.0,   // triangulo depois de R29/R30
                              100.0 / 22.0 };                           // R32/R41
// Medido num pedal real: 1.26 a 10.31 V (Matrix: 1.69 a 9.24 V)
constexpr Supply kMeasured { 1.69, 1.6113, 3.2667, 4.4675 };
constexpr double kMsPerVolt = 0.9536, kClockOffsetVolts = 1.05;           // ajustado na medicao: 0.20 ms a 1.26 V, 8.83 ms a 10.31 V
constexpr double kSweepLagSeconds = 33.0e3 * 1.0e-6;                      // R33/C16: arredonda o triangulo
constexpr double kDelayMinMs = 0.20, kDelayMaxMs = 9.0;
// ===== AJUSTES INTERNOS DO PEDAL (cada unidade sai diferente) =====
constexpr double kLoopMax = 0.87;       // trimpot de feedback com Color no maximo; 1.0 seria oscilacao
constexpr double kFeedbackPot = 10.0e3, kFeedbackTrim = 18.7e3;           // R4 e R5
// ===================================================================

// Filtro de ate 3a ordem a partir da funcao de transferencia analogica
struct Filter
{
    std::array<double, 4> b {}, a {};
    struct State { double z[3] {}; };

    // n e d: coeficientes em s, do termo constante ao s^3
    void design (std::array<double, 4> n, std::array<double, 4> d, double fs)
    {
        const double k = 2.0 * fs;
        const auto expand = [k] (const std::array<double, 4>& c)
        {   // soma c[i] * k^i * (1 - z)^i * (1 + z)^(3 - i)
            std::array<double, 4> r {};
            for (int i = 0; i < 4; ++i)
            {
                std::array<double, 4> p { c[(size_t) i] * std::pow (k, i), 0, 0, 0 };
                for (int j = 0; j < 3; ++j)
                {
                    const double sign = j < i ? -1.0 : 1.0;
                    for (int m = 3; m > 0; --m) p[(size_t) m] += sign * p[(size_t) m - 1];
                }
                for (size_t m = 0; m < 4; ++m) r[m] += p[m];
            }
            return r;
        };
        b = expand (n); a = expand (d);
        const double norm = 1.0 / a[0];
        for (size_t m = 0; m < 4; ++m) { b[m] *= norm; a[m] *= norm; }
    }

    // saida = b[0] * entrada + s.z[0]
    void push (double x, double y, State& s) const
    {
        s.z[0] = b[1] * x - a[1] * y + s.z[1];
        s.z[1] = b[2] * x - a[2] * y + s.z[2];
        s.z[2] = b[3] * x - a[3] * y;
    }
};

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
    double toneHz = 18000.0; // extra do plugin: escurece o delay. 18 kHz = como no pedal
    double mix = 0.5;        // extra do plugin: 0 limpo, 0.5 como no pedal, 1 so delay
    double outGain = 1.0;
    bool   measured = false; // tensoes do pedal medido em vez das do esquema
    int    stereo = 1;       // 0 mono, 1 stereo, 2 ping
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

        {   // IC2a: C2, R8, R10, C5 e a realimentacao positiva R9, R11, C6
            const double c2 = 33e-9, r8 = 100e3, r10 = 100e3, c5 = 56e-12, r9 = 100e3, r11 = 240e3, c6 = 300e-12;
            const double p = r8 * c2, q = c6 * r11, r = r10 * c5;
            pre.design ({ 0, r10 * c2, r10 * c2 * c6 * (r9 + r11), 0 },
                        { 1, p + q + r, p * q + p * r + q * r - c2 * c6 * r9 * r10, p * q * r }, fs);
        }
        {   // IC2b: R16 em paralelo com R17 + C8 e com C9
            const double r16 = 100e3, r17 = 68e3, c8 = 1e-9, c9 = 180e-12;
            post.design ({ 1, r17 * c8, 0, 0 },
                         { 1, r17 * c8 + r16 * (c8 + c9), r16 * c9 * r17 * c8, 0 }, fs);
        }
        {   // Color: R39 com C3 em paralelo tira grave da realimentacao
            const double r = kFeedbackPot + kFeedbackTrim, r39 = 68e3, t = r39 * 33e-9;
            loop.design ({ r, r * t, 0, 0 }, { r + r39, r * t, 0, 0 }, fs);
        }
        smooth = 1.0 - std::exp (-1.0 / (0.020 * fs));
        lag = 1.0 - std::exp (-1.0 / (kSweepLagSeconds * fs));
        lastTone = -1.0;
        write = 0;
        primed = false;
    }

    static double triangle (double phase) { return phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0; }

    // Tensao que controla o clock. O minimo quase nao muda: Range abre a varredura pra cima.
    static double sweepVolts (double range, bool matrix, double phase, bool measured = false)
    {
        const auto& v = measured ? kMeasured : kSchematic;
        const double gain = 1.0 + v.gain * range;
        if (matrix) return v.ref * gain;
        return v.ref + (v.low + (v.high - v.low) * triangle (phase) - v.ref) * gain;
    }

    // Quanto a varredura da direita anda na frente da esquerda, em ciclos
    static double rightOffset (int stereo) { return stereo == 0 ? 0.0 : (stereo == 1 ? 0.25 : 0.5); }

    static double voltsToMs (double v) { return std::clamp (kMsPerVolt * (v - kClockOffsetVolts), kDelayMinMs, kDelayMaxMs); }
    static double targetDelayMs (double range, bool matrix, double phase) { return voltsToMs (sweepVolts (range, matrix, phase)); }

    void process (float* const* data, int numCh, int numSamples, const Params& p)
    {
        numCh = std::min ({ numCh, (int) ch.size(), 2 });
        if (p.toneHz != lastTone) { lp.lowpass (fs, p.toneHz); lastTone = p.toneHz; }
        if (p.syncPhase >= 0.0) phase = p.syncPhase - std::floor (p.syncPhase);

        const double offset = numCh > 1 ? rightOffset (p.stereo) : 0.0;
        const double monoTo = p.stereo == 0 ? 1.0 : 0.0, crossTo = p.stereo == 2 && numCh > 1 ? 1.0 : 0.0;
        // Com a varredura parada (Matrix), um lado fica um pouco mais longo que o outro
        const double spread = p.matrix && numCh > 1 ? (p.stereo == 1 ? 1.05 : (p.stereo == 2 ? 1.12 : 1.0)) : 1.0;
        const auto target = [&] (int c, double r)
        {
            double ph = phase + (c == 1 ? offset : 0.0);
            ph -= std::floor (ph);
            const double v = sweepVolts (r, p.matrix, ph, p.measured);
            return c == 1 ? kClockOffsetVolts + (v - kClockOffsetVolts) * spread : v;
        };

        if (! primed)
        {
            range = p.range; color = p.color; mix = p.mix; out = p.outGain; mono = monoTo; cross = crossTo;
            for (int c = 0; c < numCh; ++c) ch[(size_t) c].volts = target (c, range);
            primed = true;
        }

        const double inc = p.rateHz / fs;
        const int mask = size - 1;

        for (int n = 0; n < numSamples; ++n)
        {
            range += smooth * (p.range - range);
            color += smooth * (p.color - color);
            mix   += smooth * (p.mix - mix);
            out   += smooth * (p.outGain - out);
            mono  += smooth * (monoTo - mono);
            cross += smooth * (crossTo - cross);
            const bool updateClock = --clockCount <= 0;
            if (updateClock) clockCount = 16;

            // Metade de baixo do Mix mistura com o som limpo; metade de cima tira o seco
            const double pedal = std::min (1.0, 2.0 * mix);
            const double wetGain = std::max (0.5, mix), dryGain = 1.0 - wetGain;
            const double fb = kLoopMax * color;
            const double g = post.b[0] * dryGain * pre.b[0], q = g * fb * loop.b[0];

            double x[2] {}, wet[2] {}, known[2] {}, y[2] {}, back[2] {};
            for (int c = 0; c < numCh; ++c)
            {
                x[c] = data[c][n];
                if (! std::isfinite (x[c])) x[c] = 0.0;
            }
            if (numCh > 1)
            {
                const double middle = 0.5 * (x[0] + x[1]);
                for (auto& v : x) v += mono * (middle - v);
            }

            for (int c = 0; c < numCh; ++c)
            {
                auto& s = ch[(size_t) c];
                s.volts += lag * (target (c, range) - s.volts);
                const double ms = voltsToMs (s.volts);
                if (c == 0) delayMs = ms;
                if (updateClock)
                {   // com delay longo o clock do BBD fica lento e o agudo some
                    const double clockHz = 256.0 / (ms * 0.001);
                    s.bbdCut = 1.0 - std::exp (-2.0 * kPi * std::min (0.45 * clockHz, 0.49 * fs) / fs);
                }

                // Saida do BBD, interpolacao Hermite cubica
                const double d = std::max (3.0, ms * 0.001 * fs);
                const int    di = (int) d;
                const double f = d - di;
                const auto at = [&] (int k) { return s.buf[(size_t) ((write - k) & mask)]; };
                const double ym = at (di - 1), y0 = at (di), y1 = at (di + 1), y2 = at (di + 2);
                const double c1 = 0.5 * (y1 - ym);
                const double c2 = ym - 2.5 * y0 + 2.0 * y1 - 0.5 * y2;
                const double c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
                s.bbd += s.bbdCut * ((((c3 * f + c2) * f + c1) * f + y0) - s.bbd);
                wet[c] = p.toneHz < 17900.0 ? lp.process (s.bbd, s.lpOut) : s.bbd;
            }

            // O seco volta pela realimentacao sem atraso nenhum, entao a malha e resolvida exata.
            // No ping cada lado realimenta o outro, por isso as duas saidas saem juntas.
            const auto returned = [&] (double own, double other) { return (1.0 - cross) * own + cross * other; };
            for (int c = 0; c < numCh; ++c)
            {
                const auto& s = ch[(size_t) c];
                const auto& o = ch[(size_t) (numCh > 1 ? 1 - c : c)];
                known[c] = g * (x[c] + fb * returned (s.loop.z[0], o.loop.z[0]))
                         + post.b[0] * (dryGain * s.pre.z[0] + wetGain * wet[c]) + s.post.z[0];
            }
            if (numCh > 1)
            {
                const double own = 1.0 - q * (1.0 - cross), other = q * cross, det = own * own - other * other;
                y[0] = (own * known[0] + other * known[1]) / det;
                y[1] = (own * known[1] + other * known[0]) / det;
            }
            else y[0] = known[0] / (1.0 - q);

            for (int c = 0; c < numCh; ++c) back[c] = loop.b[0] * y[c] + ch[(size_t) c].loop.z[0];
            for (int c = 0; c < numCh; ++c)
            {
                auto& s = ch[(size_t) c];
                const double in = x[c] + fb * returned (back[c], back[numCh > 1 ? 1 - c : c]);
                const double hot = pre.b[0] * in + s.pre.z[0];
                pre.push (in, hot, s.pre);
                post.push (dryGain * hot + wetGain * wet[c], y[c], s.post);
                loop.push (y[c], back[c], s.loop);
                s.buf[(size_t) write] = 2.0 * std::tanh (0.5 * hot); // o BBD satura suave
                data[c][n] = (float) ((x[c] + pedal * (y[c] - x[c])) * out);
            }
            write = (write + 1) & mask;
            phase += inc;
            phase -= std::floor (phase);
        }
    }

    double currentPhase() const { return phase; }
    double currentDelayMs() const { return delayMs; }

private:
    struct Channel
    {
        std::vector<double> buf;
        Filter::State pre, post, loop;
        Biquad::State lpOut;
        double bbd = 0, bbdCut = 1, volts = 2;
    };
    std::vector<Channel> ch;
    Filter pre, post, loop;
    Biquad lp;
    double fs = 48000, smooth = 1, lag = 1, lastTone = -1;
    double phase = 0, range = 0, color = 0, mix = 0.5, out = 1, mono = 0, cross = 0, delayMs = 1;
    int size = 0, write = 0, clockCount = 0;
    bool primed = false;
};
} // namespace mare
