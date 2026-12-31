// Une la captura de Windows con la placa: cambia de muestreo, absorbe la deriva entre los dos relojes y nunca corta de golpe.
// Un hilo escribe y otro lee sin esperarse: la placa jamas se queda sin su bloque por culpa de la captura.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

class ClockBridge
{
public:
    // antes de abrir la placa, o con la placa detenida
    void prepare (double targetRate) { dst = targetRate; primed = false; gain = 0; extra = 0; dry = 1; ramp = (float) (1.0 / (0.006 * dst)); tailK = (float) std::exp (-1.0 / (0.003 * dst)); lastL = lastR = 0; }
    // desde cualquier hilo: descarta lo pendiente y vuelve a empezar, con desvanecimiento
    void restart() { ++epoch; }

    void write (const float* s, int n, double rate, bool gap)                                   // hilo de captura
    {
        auto p = w.load (std::memory_order_relaxed);
        if (std::abs (rate - src.load (std::memory_order_relaxed)) > 0.5) { start.store (p); src.store (rate); ++epoch; stepL = stepR = 0; decay = (float) std::exp (-1.0 / (0.002 * rate)); }
        else if (gap && n > 0) { stepL += prevL - s[0]; stepR += prevR - s[1]; }                // la union entre dos pedazos se suaviza
        for (int i = 0; i < n; ++i, ++p)
        {
            prevL = s[2 * i] + stepL; prevR = s[2 * i + 1] + stepR; stepL *= decay; stepR *= decay; auto& q = ring[(size_t) (p & mask)]; q.l = prevL; q.r = prevR;
        }
        if (std::abs (stepL) < 1.0e-7f) stepL = 0;
        if (std::abs (stepR) < 1.0e-7f) stepR = 0;
        w.store (p, std::memory_order_release);
    }

    void read (float* l, float* rr, int n)                                                      // hilo de la placa
    {
        const auto e = epoch.load(); if (e != seen) { seen = e; primed = false; extra = 0; dry = 1; }
        const auto end = w.load (std::memory_order_acquire); const double rate = src.load(); int i = 0;
        if (rate > 0)
        {
            const double base = rate / dst, target = std::max ((0.038 + extra) * rate, 1.5 * n * base + 0.022 * rate); const auto from = start.load();
            if (! primed && (double) (end - from) >= target + taps)
            {
                r = (double) end - target; primed = true; gain = 0; smooth = target; drain = false; if (std::abs (base - tableFor) > 1.0e-9) makeTable (base);
                if (dry > 0 && dry < 0.15) { extra = std::min (0.12, extra + 0.015); ++drops; }
                dry = 0;
            }
            if (primed)
            {
                const double fill = (double) end - r; smooth += (fill - smooth) * (1 - std::exp (-n / (1.2 * dst))); if (fill > target + 0.35 * rate) drain = true;
                const double goal = base * (1 + std::clamp ((smooth - target) / rate * 0.06, -0.003, 0.003)); if (ratio <= 0 || std::abs (ratio / base - 1) > 0.01) ratio = goal; const double step = (goal - ratio) / n;
                for (; i < n; ++i)
                {
                    const auto k = (int64_t) r; const auto room = end - k - taps / 2 - 1; if (room <= 0) { primed = false; break; }
                    // si quedan pocos datos o hay que saltar, baja de a poco en lugar de cortar
                    gain = std::min ((float) ((double) room * dst / rate * ramp), drain ? gain - ramp : std::min (1.0f, gain + ramp)); if (drain && gain <= 0) { primed = false; break; }
                    const double fr = (r - (double) k) * phases; const int p = (int) fr; const float t = (float) (fr - p); const float *a = &table[(size_t) (p * taps)], *b = a + taps; float x = 0, y = 0;
                    for (int j = 0; j < taps; ++j) { const float c = a[j] + (b[j] - a[j]) * t; const auto& s = ring[(size_t) ((k + j - taps / 2 + 1) & mask)]; x += c * s.l; y += c * s.r; }
                    lastL = x * gain; lastR = y * gain; l[i] = lastL; rr[i] = lastR; ratio += step; r += ratio;
                }
            }
        }
        if (i < n) dry += (n - i) / dst;
        for (; i < n; ++i) { lastL *= tailK; lastR *= tailK; if (std::abs (lastL) + std::abs (lastR) < 1.0e-7f) lastL = lastR = 0; l[i] = lastL; rr[i] = lastR; }
    }
    double delayMs() const { const double q = src.load(); return primed && q > 0 ? 1000 * smooth / q : 0; }
    int dropCount() const { return drops; }

private:
    void makeTable (double base)
    {
        constexpr double pi = 3.14159265358979323846; tableFor = base; const double fc = std::min (1.0, 1.0 / base) * 0.97;
        for (int p = 0; p <= phases; ++p)
        {
            double sum = 0; for (int j = 0; j < taps; ++j) { const double x = j - taps / 2 + 1 - (double) p / phases, u = x / (taps * 0.5), win = std::abs (u) >= 1 ? 0 : 0.42 + 0.5 * std::cos (pi * u) + 0.08 * std::cos (2 * pi * u), a = pi * x * fc; const double v = (std::abs (a) < 1e-9 ? 1.0 : std::sin (a) / a) * win; table[(size_t) (p * taps + j)] = (float) v; sum += v; }
            for (int j = 0; j < taps; ++j) table[(size_t) (p * taps + j)] /= (float) sum;
        }
    }
    struct Frame { std::atomic<float> l { 0 }, r { 0 }; };
    static constexpr int64_t size = 1 << 18, mask = size - 1; static constexpr int taps = 48, phases = 256;
    std::vector<Frame> ring = std::vector<Frame> ((size_t) size); std::vector<float> table = std::vector<float> ((size_t) ((phases + 1) * taps));
    std::atomic<int64_t> w { taps }, start { taps }; std::atomic<double> src { 0 }; std::atomic<int> epoch { 0 }, drops { 0 };
    float prevL = 0, prevR = 0, stepL = 0, stepR = 0, decay = 0.99f;                            // captura
    double dst = 48000, r = 0, smooth = 0, ratio = 0, extra = 0, dry = 0, tableFor = 0; float gain = 0, ramp = 0.003f, tailK = 0.99f, lastL = 0, lastR = 0; int seen = 0; bool primed = false, drain = false;   // placa
};

// Limitador con anticipacion para la salida de la aplicacion: evita el chasquido de pasarse de 0 dBFS
class Limiter
{
public:
    static constexpr int look = 64;
    void prepare (double fs) { for (auto& d : delay) for (auto& v : d) v = 0; for (auto& v : need) v = 1; for (auto& v : box) v = 1; sum = look; held = 1; pos = 0; up = (float) (1 - std::exp (-1 / (0.08 * fs))); }
    void process (float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float p = std::max (std::abs (l[i]), std::abs (r[i])); need[pos] = p > ceiling ? ceiling / p : 1.0f; float m = 1; for (float v : need) m = std::min (m, v);
            held = m < held ? m : held + (m - held) * up; sum += (double) held - box[pos]; box[pos] = held; const float g = std::min (1.0f, (float) (sum / look));
            const float a = delay[0][pos], b = delay[1][pos]; delay[0][pos] = l[i]; delay[1][pos] = r[i]; l[i] = std::clamp (a * g, -1.0f, 1.0f); r[i] = std::clamp (b * g, -1.0f, 1.0f); pos = (pos + 1) % look;
        }
    }
private:
    static constexpr float ceiling = 0.985f; float delay[2][look] {}, need[look] {}, box[look] {}, held = 1, up = 0.001f; double sum = look; int pos = 0;
};
