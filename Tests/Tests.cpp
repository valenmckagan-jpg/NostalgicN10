// Pruebas del plugin: curva, distorsion, continuidad, exportacion, estado
#include <iostream>
#include "PluginProcessor.h"
#include "PluginEditor.h"
static int fails = 0;
static void check (bool ok, const juce::String& t) { std::cout << (ok ? "ok    " : "FALLA ") << t << std::endl; if (! ok) ++fails; }
using Buf = juce::AudioBuffer<float>; static const double pi = juce::MathConstants<double>::pi;
static void put (N10Processor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static void run (N10Processor& p, Buf& b, int block, int from = 0, int len = -1) { juce::MidiBuffer m; const int end = len < 0 ? b.getNumSamples() : from + len; for (int i = from; i < end; i += block) { const int n = juce::jmin (block, end - i); float* c[2] = { b.getWritePointer (0, i), b.getWritePointer (juce::jmin (1, b.getNumChannels() - 1), i) }; Buf x (c, b.getNumChannels(), n); p.processBlock (x, m); } }
static void music (Buf& b, double fs, int seed = 3) { juce::Random r (seed); double lp[2] {}; for (int i = 0; i < b.getNumSamples(); ++i) { const double t = i / fs, k = std::exp (-std::fmod (t, 0.5) * 9); for (int c = 0; c < b.getNumChannels(); ++c) { lp[c] += 0.25 * (r.nextFloat() - 0.5 - lp[c]); b.setSample (c, i, (float) (0.3 * k * std::sin (2 * pi * 58 * t) + 0.1 * std::sin (2 * pi * (220 + 110 * c) * t) + 0.35 * lp[c])); } } }
static double rms (const Buf& b, int from) { double s = 0; int n = 0; for (int c = 0; c < b.getNumChannels(); ++c) for (int i = from; i < b.getNumSamples(); ++i, ++n) s += b.getSample (c, i) * (double) b.getSample (c, i); return std::sqrt (s / n); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    for (double fs : { 44100.0, 48000.0, 96000.0 }) for (int c = 0; c < 2; ++c)
    {
        N10Processor p; put (p, "curve", (float) c); put (p, "match", 0); put (p, "level", 60); p.setPlayConfigDetails (2, 2, fs, 512); p.prepareToPlay (fs, 512); Buf b (2, (int) fs); b.clear(); b.setSample (0, 0, 1.0e-3f); b.setSample (1, 0, 1.0e-3f); run (p, b, 333);
        double w = 0; for (double f = 25; f < 20000; f *= 1.03) { double re = 0, im = 0; for (int i = 0; i < b.getNumSamples(); ++i) { re += b.getSample (0, i) * std::cos (2 * pi * f * i / fs); im += b.getSample (0, i) * std::sin (2 * pi * f * i / fs); } if (f > 40) w = juce::jmax (w, std::abs (20 * std::log10 (std::hypot (re, im) * 1000) - n10::measuredDb (c, f))); }
        check (w < (c == 0 ? 0.05 : 0.3), "curva " + juce::String (c + 1) + " a " + juce::String (fs) + " Hz: error maximo desde 40 Hz " + juce::String (w, 3) + " dB");
    }
    {   // cada tipo de control tiene que oirse: diferencia entre opciones, en dB
        const auto spread = [] (const char* id, float a, float z) { Buf out[2]; for (int k = 0; k < 2; ++k) { N10Processor p; put (p, id, k == 0 ? a : z); p.setPlayConfigDetails (2, 2, 48000, 256); p.prepareToPlay (48000, 256); out[k].setSize (2, 96000); music (out[k], 48000); run (p, out[k], 256); }
            double e = 0, s = 0; for (int c = 0; c < 2; ++c) for (int i = 9600; i < 96000; ++i) { e += juce::square ((double) out[0].getSample (c, i) - out[1].getSample (c, i)); s += juce::square ((double) out[0].getSample (c, i)); } return 10 * std::log10 (e / s); };
        const std::tuple<const char*, float, float> all[] = { { "curve", 0, 1 }, { "paper", 0, 1 }, { "paper", 1, 2 }, { "place", 0, 1 }, { "place", 0, 2 }, { "lying", 0, 1 }, { "amp", 0, 1 }, { "amp", 0, 2 }, { "level", 70, 100 }, { "distance", 1, 3 }, { "cross", 0, 100 }, { "mix", 100, 50 }, { "mono", 0, 1 } };
        for (auto [id, a, z] : all) { const double d = spread (id, a, z); check (d > (juce::String (id) == "lying" ? -45 : -32), juce::String (id) + " " + juce::String (a) + " a " + juce::String (z) + ": cambia " + juce::String (d, 1) + " dB"); }
    }
    {   // mover todo mientras suena no debe hacer saltos
        for (int block : { 32, 256, 1024 })
        {
            N10Processor p; p.setPlayConfigDetails (2, 2, 48000, block); p.prepareToPlay (48000, block); Buf b (2, 48000 * 8); for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (0.2 * std::sin (2 * pi * 150 * i / 48000.0))); juce::Random r (9);
            const char* ids[] = { "curve", "paper", "place", "lying", "amp", "level", "distance", "cross", "mix", "out", "match", "mono", "on" }; int at = 0; while (at + 2048 < b.getNumSamples()) { run (p, b, block, at, 2048); at += 2048; const auto* id = ids[r.nextInt (13)]; p.apvts.getParameter (id)->setValueNotifyingHost (juce::String (id) == "out" ? 0.4f + 0.2f * r.nextFloat() : r.nextFloat()); juce::Thread::sleep (18); }
            float w = 0, pk = 0; for (int i = 4801; i < at; ++i) { w = juce::jmax (w, std::abs (b.getSample (0, i) - 2 * b.getSample (0, i - 1) + b.getSample (0, i - 2))); pk = juce::jmax (pk, std::abs (b.getSample (0, i))); }
            check (w < 0.004f && pk < 1, "mover controles con buffer " + juce::String (block) + ": salto " + juce::String (w, 5));
        }
    }
    {   // igualar volumen, original, exportar, mono, bloques, estado
        for (int c = 0; c < 2; ++c) { N10Processor p; put (p, "curve", (float) c); p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512); Buf a (2, 240000), b; juce::Random r (1); double z[3] {}; for (int i = 0; i < a.getNumSamples(); ++i) { const double w = r.nextFloat() - 0.5; z[0] = 0.99765 * z[0] + w * 0.0990460; z[1] = 0.963 * z[1] + w * 0.2965164; z[2] = 0.57 * z[2] + w * 1.0526913; const auto v = (float) (0.1 * (z[0] + z[1] + z[2] + w * 0.1848)); a.setSample (0, i, v); a.setSample (1, i, v); } b.makeCopyOf (a); run (p, b, 512); const double d = 20 * std::log10 (rms (b, 24000) / rms (a, 24000)); check (std::abs (d) < 3.5, "ruido rosa, curva " + juce::String (c + 1) + ": diferencia de nivel sin ponderar " + juce::String (d, 2) + " dB"); }
        N10Processor p; put (p, "on", 0); p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512); Buf a (2, 48000), b; music (a, 48000); b.makeCopyOf (a); run (p, b, 512); float e = 0; for (int i = 0; i < 48000; ++i) e = juce::jmax (e, std::abs (a.getSample (0, i) - b.getSample (0, i))); check (e < 1.0e-6f, "Original no toca el sonido"); check (p.getLatencySamples() == 0, "sin demora");
        put (p, "on", 1); p.setNonRealtime (true); b.makeCopyOf (a); run (p, b, 512); e = 0; for (int i = 0; i < 48000; ++i) e = juce::jmax (e, std::abs (a.getSample (0, i) - b.getSample (0, i))); check (e < 1.0e-9f, "la exportacion sale intacta"); put (p, "export", 0); b.makeCopyOf (a); run (p, b, 512); e = 0; for (int i = 0; i < 48000; ++i) e = juce::jmax (e, std::abs (a.getSample (0, i) - b.getSample (0, i))); check (e > 0.05f, "y con el boton apagado sale con la emulacion");
        Buf one (2, 48000), two (2, 48000); music (one, 48000); two.makeCopyOf (one); N10Processor q1, q2; for (auto* q : { &q1, &q2 }) { put (*q, "distance", 2.5f); put (*q, "cross", 60); q->setPlayConfigDetails (2, 2, 48000, 2048); q->prepareToPlay (48000, 2048); } run (q1, one, 2048); run (q2, two, 37); e = 0; for (int i = 0; i < 48000; ++i) e = juce::jmax (e, std::abs (one.getSample (1, i) - two.getSample (1, i))); check (e < 1.0e-6f, "da igual el tamano del buffer");
        N10Processor m; m.setPlayConfigDetails (1, 1, 48000, 512); m.prepareToPlay (48000, 512); Buf mono (1, 48000); music (mono, 48000); run (m, mono, 512); check (rms (mono, 4800) > 0.02 && mono.getMagnitude (0, 48000) < 1, "funciona en mono");
        Buf loud (2, 48000); for (int i = 0; i < 48000; ++i) for (int c = 0; c < 2; ++c) loud.setSample (c, i, (i / 200) % 2 ? 4.0f : -4.0f); N10Processor x; put (x, "level", 105); put (x, "amp", 1); x.setPlayConfigDetails (2, 2, 48000, 512); x.prepareToPlay (48000, 512); run (x, loud, 512); check (loud.getMagnitude (0, 48000) < 25, "aguanta niveles absurdos: " + juce::String (loud.getMagnitude (0, 48000), 1)); Buf nan (2, 512); for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) nan.setSample (c, i, NAN); run (x, nan, 512); check (std::isfinite (nan.getMagnitude (0, 512)), "ignora valores invalidos");
        put (x, "paper", 2); put (x, "distance", 2.1f); juce::MemoryBlock mb; x.getStateInformation (mb); N10Processor y; y.setStateInformation (mb.getData(), (int) mb.getSize()); check (y.settings() == x.settings(), "guarda y recupera los ajustes");
    }
    {   // costo
        N10Processor p; put (p, "distance", 2); p.setPlayConfigDetails (2, 2, 48000, 128); p.prepareToPlay (48000, 128); Buf b (2, 48000 * 10); music (b, 48000); const auto t = juce::Time::getMillisecondCounterHiRes(); run (p, b, 128); std::cout << "      procesador: " << (juce::Time::getMillisecondCounterHiRes() - t) / 100 << " %" << std::endl;
    }
    if (argc > 1)
    {
        const auto shot = [&] (const char* name, std::function<void (N10Processor&, Panel*)> f, float scale = 1)
        {
            N10Processor p; p.setPlayConfigDetails (2, 2, 48000, 256); p.prepareToPlay (48000, 256); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); e->setVisible (true); f (p, dynamic_cast<Panel*> (e->getChildComponent (0))); Buf b (2, 48000 * 4); music (b, 48000);
            for (int i = 0; i < 90; ++i) { run (p, b, 256, i * 1600, 1600); juce::MessageManager::getInstance()->runDispatchLoopUntil (33); }
            auto im = e->createComponentSnapshot (e->getLocalBounds(), true, scale); juce::FileOutputStream o (juce::File (argv[1]).getChildFile (name)); o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (im, o);
        };
        shot ("a.png", [] (auto&, auto*) {}); shot ("b.png", [] (auto& p, auto* q) { put (p, "lying", 0); put (p, "paper", 1); put (p, "curve", 1); put (p, "amp", 1); put (p, "level", 95); put (p, "out", -3); q->showDistortion (true); }); shot ("c.png", [] (auto& p, auto*) { put (p, "on", 0); put (p, "paper", 2); }); shot ("d.png", [] (auto&, auto*) {}, 2);
    }
    std::cout << (fails == 0 ? "TODO BIEN" : juce::String (fails) + " fallas") << std::endl; return fails;
}
