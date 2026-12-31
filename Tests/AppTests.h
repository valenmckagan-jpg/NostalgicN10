// Pruebas de la aplicacion con una placa simulada (se incluye desde App/Main.cpp)
#include <iostream>
static int fails = 0;
static void check (bool ok, const juce::String& t) { std::cout << (ok ? "ok    " : "FALLA ") << t << std::endl; if (! ok) ++fails; }
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; const double pi = juce::MathConstants<double>::pi; std::mt19937 g (3); const auto rnd = [&] { return std::uniform_real_distribution<double> (0, 1) (g); };
    for (auto [src, dst, drift, N] : { std::tuple (48000.0, 48000.0, 1.0002, 128), std::tuple (44100.0, 48000.0, 0.9997, 256), std::tuple (48000.0, 44100.0, 1.0003, 64), std::tuple (48000.0, 96000.0, 0.9998, 512), std::tuple (48000.0, 48000.0, 1.0001, 1024) }) for (int kind = 0; kind < 3; ++kind)
    {   // paquetes de 10 ms con deriva; con pausas del navegador; con trabas de 55 ms y pedazos perdidos
        ClockBridge b; b.prepare (dst); double need = 0, hold = 0, jump = 0; juce::int64 si = 0; std::vector<float> l ((size_t) N), r ((size_t) N), pk; float last = 0; bool lost = false; const int blocks = (int) (dst * 20 / N);
        for (int k = 0; k < blocks; ++k)
        {
            need += N / dst * src * drift; const bool pause = kind == 1 && std::fmod (k * N / dst, 5.0) > 4.6; if (kind == 2 && rnd() < 0.002) hold = 0.055; hold -= N / dst;
            while (need >= 480 && hold <= 0) { need -= 480; if (pause) { si += 480; lost = true; continue; } if (kind == 2 && rnd() < 0.002) { si += 137; lost = true; } pk.resize (960); for (size_t i = 0; i < 480; ++i, ++si) pk[2 * i] = pk[2 * i + 1] = (float) (0.5 * std::sin (2 * pi * 200 * (double) si / src)); b.write (pk.data(), 480, src, lost); lost = false; }
            b.read (l.data(), r.data(), N); for (auto v : l) { if (k * N > dst) jump = juce::jmax (jump, std::abs (v - last) / (0.5 * 2 * pi * 200 / dst)); last = v; }
        }
        check (jump < (kind == 0 ? 1.01 : 1.8), juce::String (kind == 0 ? "captura normal " : kind == 1 ? "captura con pausas " : "captura con trabas ") + juce::String (src) + " a " + juce::String (dst) + ": salto maximo " + juce::String (jump, 2) + " (1 es un tono limpio)"); if (kind == 0) check (b.dropCount() == 0, "sin huecos");
    }
    { Limiter q; q.prepare (48000); std::vector<float> l (48000), r (48000); for (size_t i = 0; i < 48000; ++i) l[i] = r[i] = (float) ((i > 20000 && i < 30000 ? 2.4 : 0.5) * std::sin (2 * pi * 200 * (double) i / 48000)); q.process (l.data(), r.data(), 48000); float m = 0; for (auto v : l) m = juce::jmax (m, std::abs (v)); check (m < 0.99f, "la salida no se pasa de 0 dBFS: " + juce::String (m, 3)); }
    AppEngine e; const int N = 256; const double fs = 48000; e.prepare (fs, N); e.live = true; const int cable = 731; std::vector<float> wire ((size_t) cable, 0.0f); size_t wp = 0; juce::AudioBuffer<float> in (4, N), out (2, N); juce::AudioIODeviceCallbackContext ctx; float gain = 0.5f; long si = 0;
    const auto pump = [&] (int blocks, bool loop, bool windows = false) { for (int k = 0; k < blocks; ++k) { in.clear(); if (loop) for (int i = 0; i < N; ++i) in.setSample (2, i, wire[(wp + (size_t) i) % wire.size()] * gain); else for (int i = 0; i < N; ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.25f * (float) std::sin (2 * pi * 1000 * (k * N + i) / fs));
        if (windows) { std::vector<float> w (2 * N); for (size_t i = 0; i < (size_t) N; ++i, ++si) w[2 * i] = w[2 * i + 1] = 0.2f * (float) std::sin (2 * pi * 400 * (double) si / fs); e.bridge.write (w.data(), N, fs, false); }
        e.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 4, out.getArrayOfWritePointers(), 2, N, ctx); if (loop) { for (int i = 0; i < N; ++i) wire[(wp + (size_t) i) % wire.size()] = out.getSample (0, i); wp = (wp + N) % wire.size(); } } };
    e.setMode (AppEngine::inputs); e.channel = 0; pump (400, false); check (std::abs (e.peak[0] - 0.25f) < 0.003f, "nivel de las entradas: " + juce::String (e.peak[0].load(), 3)); check (out.getMagnitude (0, N) < 1.0e-6f, "la entrada arranca en silencio"); e.monitor = true; pump (400, false); check (out.getMagnitude (0, N) > 0.1f, "con la salida activada se escucha"); e.loop = true; pump (400, false); check (out.getMagnitude (0, N) < 1.0e-6f, "misma salida que Windows: se silencia"); e.loop = false; e.monitor = false;
    e.channel = 2; e.stereo = false; e.play (measure::sweep (fs, 300, 9000, 0.25, 0.25f), 0.6); while (e.busy()) pump (1, true); const int d = measure::delay (e.sent, e.got); check (d == cable, "latencia medida: " + juce::String (d) + " de " + juce::String (cable)); gain = 0; e.play (measure::sweep (fs, 300, 9000, 0.25, 0.25f), 0.6); while (e.busy()) pump (1, true); check (measure::delay (e.sent, e.got) == -1, "sin cable lo reconoce");
    if (argc > 1)
    {
        const auto shot = [&] (juce::Component& c, const char* n) { for (int i = 0; i < 40; ++i) { pump (6, false, true); juce::MessageManager::getInstance()->runDispatchLoopUntil (32); } auto im = c.createComponentSnapshot (c.getLocalBounds()); juce::FileOutputStream f (juce::File (argv[1]).getChildFile (n)); f.setPosition (0); f.truncate(); juce::PNGImageFormat().writeImageToStream (im, f); };
        e.channel = 0; e.stereo = true; e.simulatedInputs = 4; e.monitor = true; Shell s (e); s.setVisible (true); shot (s, "app0.png"); s.show (true); shot (s, "app1.png"); e.forceMode (AppEngine::windows); shot (s, "app2.png"); e.forceMode (AppEngine::both); shot (s, "app3.png");
    }
    std::cout << (fails == 0 ? "TODO BIEN" : juce::String (fails) + " fallas") << std::endl; return fails;
}
