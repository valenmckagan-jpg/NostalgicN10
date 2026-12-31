// NostalgicN10 - Nostalgic Plugins
// Motor de audio: respuesta medida como filtro FIR de fase minima, distorsion por frecuencia, sala y auriculares.
// Sin demora: la primera parte del filtro se calcula muestra a muestra y el resto por bloques.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <memory>
#include <vector>
#include "Data.h"

namespace n10
{
constexpr double pi = 3.14159265358979323846;
using Cx = std::complex<float>;

struct Settings
{
    int curve = 0, paper = 0, place = 0, lying = 1, amp = 0;
    float level = 85, distance = 1, mix = 100;
    bool match = true;
    bool operator== (const Settings&) const = default;
};

// FFT compleja de base 2
struct Fft
{
    int n = 0; std::vector<Cx> w; std::vector<int> rev;
    void make (int size)
    {
        n = size; w.resize ((size_t) n / 2); rev.resize ((size_t) n); int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n / 2; ++i) w[(size_t) i] = Cx ((float) std::cos (2 * pi * i / n), (float) -std::sin (2 * pi * i / n));
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) r |= ((i >> b) & 1) << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void run (Cx* a, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (const int r = rev[(size_t) i]; r > i) std::swap (a[i], a[r]);
        for (int len = 2; len <= n; len *= 2)
        {
            const int h = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < h; ++j)
                {
                    const Cx t = w[(size_t) (j * step)]; const float wr = t.real(), wi = inverse ? -t.imag() : t.imag();
                    const Cx u = a[i + j], q = a[i + j + h]; const float r = q.real() * wr - q.imag() * wi, m = q.real() * wi + q.imag() * wr;
                    a[i + j] = Cx (u.real() + r, u.imag() + m); a[i + j + h] = Cx (u.real() - r, u.imag() - m);
                }
        }
        if (inverse) { const float k = 1.0f / (float) n; for (int i = 0; i < n; ++i) a[i] *= k; }
    }
};

inline double bell (double f, double c, double g, double k) { const double x = std::log10 (f / c) / k; return g * std::exp (-x * x); }
inline double table (const Point* t, int n, double f)
{
    int i = 0; while (i < n - 2 && f > t[i + 1].f) ++i;
    const double x = std::clamp (std::log (f / t[i].f) / std::log (t[i + 1].f / t[i].f), 0.0, 1.0); return t[i].dB + (t[i + 1].dB - t[i].dB) * x;
}

// dB de la medicion, con cubica entre puntos. Debajo de 20 Hz sigue la pendiente de una caja sellada
inline double measuredDb (int c, double f)
{
    const auto* m = measured[std::clamp (c, 0, 1)];
    if (f <= 20) return std::max (-72.0, m[0] + 40 * std::log10 (std::max (1.0, f) / 20.0));
    if (f >= 20000) return m[curvePoints - 1] - 40 * std::log10 (f / 20000);
    const double x = std::log10 (f / 20) / 3 * (curvePoints - 1); const int i = std::min ((int) x, curvePoints - 2); const double t = x - i;
    const double a = m[std::max (0, i - 1)], b = m[i], d = m[i + 1], e = m[std::min (curvePoints - 1, i + 2)];
    return b + 0.5 * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a)));
}

// Respuesta completa, tal como se dibuja y como suena
inline double responseDb (const Settings& s, double f)
{
    double d = measuredDb (s.curve, f); const double g = std::min (f, 20000.0);
    if (s.paper > 0) { const bool one = s.paper == 1; d -= (one ? 3.0 : 5.5) / (1 + std::pow (4800 / g, 3)) + (one ? 1.0 : 1.7) * std::sin (g / 780) / (1 + std::pow (4000 / g, 4)); }
    if (s.place == 1) d += bell (g, 165, 3.4, .26) - bell (g, 620, 1.8, .1) + bell (g, 1150, 1.1, .07);
    if (s.place == 2) d += 5.0 / (1 + std::pow (g / 190, 2));
    if (s.lying == 0) d += bell (g, 2050, .8, .08) - bell (g, 3000, .5, .08);
    if (s.amp == 1) d += bell (g, 85, 2.4, .16) + bell (g, 1700, .7, .3) - 1.8 / (1 + std::pow (9000 / g, 2));
    if (s.amp == 2) d += -bell (g, 85, 1.0, .16) + .8 / (1 + std::pow (9000 / g, 2));
    d -= 2.4 * std::log10 (std::max (0.5f, s.distance)) * g / 9000;                          // el aire y la sala comen agudos
    d -= std::max (0.0, s.level - 88.0) * .22 / (1 + std::pow (g / 130, 3));                 // a mucho volumen el woofer ya no crece
    return d * s.mix / 100.0;
}
// Armonicos respecto de la fundamental de 90 dB SPL
inline double harmonicDb (int h, int amp, double f)
{
    const double v = h == 2 ? table (harm2, (int) std::size (harm2), f) : table (harm3, (int) std::size (harm3), f);
    const double extra = amp == 1 ? (h == 2 ? 10.0 : 3.0) : amp == 2 ? -5.0 : 0.0; return v - 90 + extra;
}
// Nivel de cada armonico en pantalla: relativo a la fundamental que sale del parlante, con el nivel de escucha elegido
inline double shownHarmonicDb (const Settings& s, int h, double f) { return harmonicDb (h, s.amp, f) - measuredDb (s.curve, f) + (h - 1) * (s.level - 90.0) + 20 * std::log10 (std::max (0.001, s.mix / 100.0)); }

inline float softClip (float x, float lim) { const float a = x / lim, q = a * a; return x / std::sqrt (std::sqrt (1 + q * q)); }

constexpr int filters = 3;                     // respuesta, y los dos que alimentan la distorsion
struct Design
{
    int block = 0, parts[filters] {}; std::vector<float> head[filters]; std::vector<Cx> tail[filters];   // tail: espectros de las particiones 1..n
    float gain = 1; Settings s;
};

// Impulso de fase minima a partir de una respuesta en dB
template <typename F>
std::vector<float> minimumPhase (F&& dB, double fs, int length, int fftSize)
{
    Fft fft; fft.make (fftSize); const int n = fftSize; std::vector<Cx> a ((size_t) n);
    for (int i = 0; i <= n / 2; ++i) { const double f = std::max (1.0, i * fs / n); const auto v = (float) (std::clamp (dB (f), -110.0, 40.0) * 0.11512925464970228); a[(size_t) i] = v; if (i > 0 && i < n / 2) a[(size_t) (n - i)] = v; }
    fft.run (a.data(), true);
    for (int i = 1; i < n / 2; ++i) a[(size_t) i] *= 2.0f;
    for (int i = n / 2 + 1; i < n; ++i) a[(size_t) i] = 0;
    fft.run (a.data(), false); for (auto& v : a) v = std::exp (v); fft.run (a.data(), true);
    std::vector<float> h ((size_t) length); const int from = length / 2;
    for (int i = 0; i < length; ++i) { const double w = i < from ? 1.0 : 0.5 + 0.5 * std::cos (pi * (i - from) / (length - from)); h[(size_t) i] = (float) (a[(size_t) i].real() * w); }
    return h;
}

struct Format { double fs = 48000; int scale = 1, block = 128, longLen = 8192, shortLen = 2048, fft = 32768; };
inline Format formatFor (double fs)
{
    Format f; f.fs = fs; while (fs > 50000.0 * f.scale) f.scale *= 2;
    f.block *= f.scale; f.longLen *= f.scale; f.shortLen *= f.scale; f.fft *= f.scale; return f;
}

inline double loudness (const Settings& s)                     // energia de ruido rosa con la curva de sensibilidad K
{
    double sum = 0; int n = 0;
    for (double f = 30; f < 16000; f *= 1.06, ++n) { const double k = 4.0 / (1 + std::pow (1500 / f, 4)) - 10 * std::log10 (1 + std::pow (38 / f, 4)); sum += std::pow (10.0, (responseDb (s, f) + k) / 10) ; }
    double ref = 0; for (double f = 30; f < 16000; f *= 1.06) ref += std::pow (10.0, (4.0 / (1 + std::pow (1500 / f, 4)) - 10 * std::log10 (1 + std::pow (38 / f, 4))) / 10);
    return 10 * std::log10 (sum / ref);
}

inline std::unique_ptr<Design> makeDesign (const Settings& s, const Format& fm)
{
    auto d = std::make_unique<Design>(); d->block = fm.block; d->s = s; Fft fft; fft.make (fm.block * 2);
    const auto put = [&] (int k, const std::vector<float>& h)
    {
        const int B = fm.block, P = (int) h.size() / B; d->head[k].assign (h.begin(), h.begin() + B); d->parts[k] = P - 1; d->tail[k].assign ((size_t) ((P - 1) * 2 * B), Cx());
        for (int p = 1; p < P; ++p) { auto* t = d->tail[k].data() + (size_t) (p - 1) * 2 * (size_t) B; for (int i = 0; i < B; ++i) t[i] = h[(size_t) (p * B + i)]; fft.run (t, false); }
    };
    put (0, minimumPhase ([&] (double f) { return responseDb (s, f); }, fm.fs, fm.longLen, fm.fft));
    // un tono de amplitud 1 equivale a 90 dB SPL: (P2 u)^2 / 2 y (P3 u)^3 / 4 dan justo el nivel medido de cada armonico
    const auto top = [] (double f, double c) { return -10 * std::log10 (1 + std::pow (f / c, 12)); };
    put (1, minimumPhase ([&] (double f) { const double g = std::clamp (f, 25.0, 20000.0); return 0.5 * (harmonicDb (2, s.amp, g) + 6.0206) + top (f, 9500) - 10 * std::log10 (1 + std::pow (18 / f, 4)); }, fm.fs, fm.shortLen, fm.fft));
    put (2, minimumPhase ([&] (double f) { const double g = std::clamp (f, 25.0, 20000.0); return (harmonicDb (3, s.amp, g) + 12.0412) / 3 + top (f, 6300) - 10 * std::log10 (1 + std::pow (18 / f, 4)); }, fm.fs, fm.shortLen, fm.fft));
    d->gain = (float) std::pow (10.0, (s.match ? -loudness (s) : 0.0) / 20); return d;
}

struct Smooth
{
    float v = 0, to = 0, k = 1;
    void time (double fs, double sec) { k = (float) (1 - std::exp (-1 / (fs * sec))); }
    float next() { v += (to - v) * k; if (std::abs (to - v) < 1.0e-6f) v = to; return v; }
    void snap() { v = to; }
};

class Engine
{
public:
    void prepare (double fs, const Settings& s)
    {
        fm = formatFor (fs); const int B = fm.block; fft.make (2 * B);
        maxParts = fm.longLen / B; spectra.assign ((size_t) maxParts * 2 * (size_t) B, Cx()); history.assign ((size_t) B * 2, Cx()); frame.assign ((size_t) B * 2, Cx()); acc.assign ((size_t) B * 2, Cx());
        for (auto& a : tails) for (auto& t : a) t.assign ((size_t) B, Cx());
        delete pending.exchange (nullptr); delete trash.exchange (nullptr); now = makeDesign (s, fm); next.reset(); asked = s;
        fadeBlocks = std::max (1, (int) std::lround (0.03 * fs / B)); drive.time (fs, .02); mixS.time (fs, .02); wet.time (fs, .012); cross.time (fs, .02); mono.time (fs, .012); out.time (fs, .015); roomS.time (fs, .03);
        dcK = (float) std::exp (-2 * pi * 12 / fs); lpK = (float) (1 - std::exp (-2 * pi * 140 / fs)); crK = (float) (1 - std::exp (-2 * pi * 700 / fs));
        const double ms = fs / 1000; static constexpr double early[4] = { 7.3, 11.9, 17.1, 23.7 }, late[4] = { 29.7, 37.1, 41.3, 47.9 };
        int longest = 0; for (int i = 0; i < 4; ++i) { earlyAt[i] = (int) (early[i] * ms); lateAt[i] = (int) (late[i] * ms); longest = std::max ({ longest, earlyAt[i], lateAt[i] }); fdnG[i] = (float) std::pow (10.0, -3.0 * late[i] / 1000 / 0.28); }
        int size = 1; while (size < longest + 8) size *= 2; roomMask = size - 1; send.assign ((size_t) size, Cx()); for (auto& l : lines) l.assign ((size_t) size, 0.0f); roomLp = (float) (1 - std::exp (-2 * pi * 4200 / fs)); roomHp = (float) (1 - std::exp (-2 * pi * 180 / fs));
        set (s); reset();
    }
    void reset()
    {
        std::fill (spectra.begin(), spectra.end(), Cx()); std::fill (history.begin(), history.end(), Cx()); for (auto& a : tails) for (auto& t : a) std::fill (t.begin(), t.end(), Cx());
        pos = 0; newest = 0; if (next) { now = std::move (next); } fade = 0; std::fill (send.begin(), send.end(), Cx()); for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
        for (auto* z : { dcX, dcY, lowZ, crZ, fdnZ }) for (int i = 0; i < 4; ++i) z[i] = 0;
        sendLow = Cx(); roomPos = 0; for (auto* s : { &drive, &mixS, &wet, &cross, &mono, &out, &roomS }) s->snap();
    }
    // --- desde otro hilo (o desde el de audio al exportar): recalcula el filtro si cambio algo
    bool refresh (const Settings& s) { delete trash.exchange (nullptr); if (s == asked) return false; asked = s; delete pending.exchange (makeDesign (s, fm).release()); return true; }

    void set (const Settings& s) { drive.to = (float) std::pow (10.0, (s.level - 90) / 20) / ref; mixS.to = s.mix / 100; const float d = std::max (0.0f, s.distance - 1) / 2; roomS.to = 0.42f * std::sqrt (d) * s.mix / 100; }
    void controls (bool on, float crossfeed, bool monoOn, float outDb) { wet.to = on ? 1.0f : 0.0f; cross.to = 0.45f * crossfeed; mono.to = monoOn ? 1.0f : 0.0f; out.to = std::pow (10.0f, outDb / 20); }

    void process (float* l, float* r, int n)
    {
        const int B = fm.block;
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0 && fade == 0 && trash.load (std::memory_order_acquire) == nullptr) if (auto* p = pending.exchange (nullptr)) { next.reset (p); fade = fadeBlocks; tail (*next, tails[1]); }
            float x0 = l[i], x1 = r[i]; const float m = mono.next(); if (m > 0) { const float c = 0.5f * (x0 + x1); x0 += (c - x0) * m; x1 += (c - x1) * m; }
            history[(size_t) (B + pos)] = Cx (x0, x1);
            Cx y[filters]; for (int k = 0; k < filters; ++k) y[k] = tails[0][k][(size_t) pos] + head (*now, k);
            float gain = now->gain;
            if (fade > 0)
            {
                const float t = ((float) (fadeBlocks - fade) + (float) (pos + 1) / (float) B) / (float) fadeBlocks;
                for (int k = 0; k < filters; ++k) y[k] += (tails[1][k][(size_t) pos] + head (*next, k) - y[k]) * t;
                gain += (next->gain - gain) * t;
            }
            const float u = drive.next(), mx = mixS.next(), w = wet.next(), cf = cross.next(), g = out.next(), rm = roomS.next(); float o[2];
            const float a[2] = { y[0].real(), y[0].imag() }, p2[2] = { y[1].real(), y[1].imag() }, p3[2] = { y[2].real(), y[2].imag() }, back = 1 / u;
            for (int c = 0; c < 2; ++c)
            {
                const float v2 = softClip (p2[c] * u, 1.2f), v3 = softClip (p3[c] * u, 1.2f), h = v2 * v2 - v3 * v3 * v3;    // armonicos 2 y 3
                const float dc = h - dcX[c] + dcK * dcY[c]; dcX[c] = h; dcY[c] = dc;
                lowZ[c] += lpK * (a[c] - lowZ[c]); const float limited = softClip (lowZ[c] * u, 8.0f) * back;                        // recorrido maximo del woofer
                o[c] = a[c] + (limited - lowZ[c]) * mx + dc * back * mx;
            }
            if (rm > 1.0e-5f) room (o[0], o[1], rm);
            if (++pos == B) nextBlock();
            for (int c = 0; c < 2; ++c) o[c] *= gain;
            x0 += (o[0] - x0) * w; x1 += (o[1] - x1) * w;
            crZ[0] += crK * (x0 - crZ[0]); crZ[1] += crK * (x1 - crZ[1]); const float q = cf * (crZ[1] - crZ[0]);              // solo cruza lo que es distinto: el centro no se toca
            l[i] = (x0 + q) * g; r[i] = (x1 - q) * g;
        }
    }
    bool settled() const { return fade == 0 && pending.load() == nullptr; }
    ~Engine() { delete pending.exchange (nullptr); delete trash.exchange (nullptr); }
    static constexpr float ref = 0.1778279f;   // pico de un tono de -18 dBFS RMS: equivale al nivel de escucha elegido

private:
    Cx head (const Design& d, int k) const
    {
        const float* h = d.head[k].data(); const Cx* x = history.data() + fm.block + pos; float re = 0, im = 0;
        for (int j = 0; j < fm.block; ++j) { re += h[j] * x[-j].real(); im += h[j] * x[-j].imag(); }
        return { re, im };
    }
    void tail (const Design& d, std::vector<Cx>* dest)
    {
        const int B = fm.block, N = 2 * B;
        for (int k = 0; k < filters; ++k)
        {
            std::fill (acc.begin(), acc.end(), Cx()); auto* a = reinterpret_cast<float*> (acc.data());
            for (int p = 0; p < d.parts[k]; ++p)
            {
                const auto* x = reinterpret_cast<const float*> (spectra.data() + (size_t) ((newest - p + maxParts) % maxParts) * (size_t) N); const auto* h = reinterpret_cast<const float*> (d.tail[k].data() + (size_t) p * (size_t) N);
                for (int i = 0; i < 2 * N; i += 2) { a[i] += x[i] * h[i] - x[i + 1] * h[i + 1]; a[i + 1] += x[i] * h[i + 1] + x[i + 1] * h[i]; }
            }
            fft.run (acc.data(), true); std::copy (acc.begin() + B, acc.end(), dest[k].begin());
        }
    }
    void nextBlock()
    {
        const int B = fm.block, N = 2 * B; pos = 0; newest = (newest + 1) % maxParts; auto* s = spectra.data() + (size_t) newest * (size_t) N;
        std::copy (history.begin(), history.end(), s); fft.run (s, false); std::copy (history.begin() + B, history.end(), history.begin());
        if (fade > 0 && --fade == 0) { trash.store (now.release(), std::memory_order_release); now = std::move (next); }
        tail (*now, tails[0]); if (fade > 0) tail (*next, tails[1]);
    }
    void room (float& l, float& r, float amount)
    {   // primeras reflexiones y una cola corta: recien aparecen a mas de un metro
        sendLow += (Cx (l, r) - sendLow) * roomHp; send[(size_t) roomPos] = Cx (l, r) - sendLow; const auto at = [&] (int d) { return send[(size_t) ((roomPos - d) & roomMask)]; };
        const Cx e0 = at (earlyAt[0]), e1 = at (earlyAt[1]), e2 = at (earlyAt[2]), e3 = at (earlyAt[3]); float eL = 0.50f * e0.imag() + 0.42f * e1.real() - 0.34f * e2.imag() + 0.26f * e3.real(), eR = 0.46f * e0.real() + 0.40f * e1.imag() + 0.33f * e2.real() - 0.28f * e3.imag();
        float q[4]; for (int i = 0; i < 4; ++i) { const float v = lines[i][(size_t) ((roomPos - lateAt[i]) & roomMask)]; fdnZ[i] += roomLp * (v - fdnZ[i]); q[i] = fdnZ[i] * fdnG[i]; }
        const float half = 0.5f * (q[0] + q[1] + q[2] + q[3]); const float in[4] = { e0.real(), e0.imag(), e1.imag(), e1.real() }; for (int i = 0; i < 4; ++i) lines[i][(size_t) roomPos] = q[i] - half + 0.35f * in[i];
        eL += q[0] - q[2]; eR += q[1] - q[3]; roomPos = (roomPos + 1) & roomMask; l += eL * amount; r += eR * amount;
    }

    Format fm; Fft fft; int maxParts = 0, pos = 0, newest = 0, fade = 0, fadeBlocks = 1; Settings asked;
    std::vector<Cx> spectra, history, frame, acc; std::vector<Cx> tails[2][filters]; std::unique_ptr<Design> now, next; std::atomic<Design*> pending { nullptr }, trash { nullptr };
    Smooth drive, mixS, wet, cross, mono, out, roomS; float dcK = 0, lpK = 0, crK = 0, roomLp = 0, roomHp = 0; float dcX[4] {}, dcY[4] {}, lowZ[4] {}, crZ[4] {}, fdnZ[4] {}, fdnG[4] {};
    std::vector<Cx> send; std::vector<float> lines[4]; Cx sendLow; int earlyAt[4] {}, lateAt[4] {}, roomPos = 0, roomMask = 0;
};
} // namespace n10
