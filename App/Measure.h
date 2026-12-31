// Medicion de la demora real de la placa.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace measure
{
inline std::vector<float> sweep (double fs, double f0, double f1, double seconds, float level)
{
    const int n = (int) (fs * seconds); std::vector<float> s ((size_t) n); const double k = std::log (f1 / f0);
    for (int i = 0; i < n; ++i) { const double t = (double) i / n, fade = juce::jmin (1.0, i / (0.02 * fs), (n - 1 - i) / (0.005 * fs)); s[(size_t) i] = (float) (level * fade * std::sin (2 * juce::MathConstants<double>::pi * f0 * seconds / k * (std::exp (k * t) - 1))); }
    return s;
}
using Cx = juce::dsp::Complex<float>;
inline std::vector<Cx> spectrum (const std::vector<float>& x, int order) { const size_t N = (size_t) 1 << order; std::vector<Cx> a (N), b (N); for (size_t i = 0; i < juce::jmin (N, x.size()); ++i) a[i] = x[i]; juce::dsp::FFT (order).perform (a.data(), b.data(), false); return b; }

// Muestras entre lo que se envio y lo que volvio; -1 si no se reconoce la senal
inline int delay (const std::vector<float>& sent, const std::vector<float>& got)
{
    int order = 1; while (((size_t) 1 << order) < sent.size() + got.size()) ++order;
    auto a = spectrum (sent, order), b = spectrum (got, order), c = a; for (size_t i = 0; i < a.size(); ++i) c[i] = b[i] * std::conj (a[i]);
    juce::dsp::FFT (order).perform (c.data(), a.data(), true);
    const int n = (int) got.size(); int best = 0; double pk = 0, sum = 0; for (int i = 0; i < n; ++i) { const double v = std::abs (a[(size_t) i].real()); sum += v; if (v > pk) { pk = v; best = i; } }
    double e = 0, g = 0; for (auto v : sent) e += v * v; for (size_t i = 0; i < sent.size() && (size_t) best + i < got.size(); ++i) g += got[(size_t) best + i] * got[(size_t) best + i];
    if (pk < 25.0 * sum / n || pk < 0.35 * std::sqrt (e * g) || g < 1.0e-6 * e) return -1;
    return best;
}
}
