#include "PluginProcessor.h"
#include "PluginEditor.h"
using namespace juce;

static AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l; const auto u = [] (const char* s) { return String (CharPointer_UTF8 (s)); };
    const auto choice = [&] (const char* id, const char* name, std::initializer_list<const char*> o, int def) { StringArray a; for (auto* s : o) a.add (u (s)); l.add (std::make_unique<AudioParameterChoice> (ParameterID (id, 1), u (name), a, def)); };
    const auto toggle = [&] (const char* id, const char* name, bool def) { l.add (std::make_unique<AudioParameterBool> (ParameterID (id, 1), u (name), def)); };
    const auto number = [&] (const char* id, const char* name, float a, float b, float step, float def, std::function<String (float)> text)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), u (name), NormalisableRange<float> (a, b, step), def, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([text] (float v, int) { return text (v); }).withValueFromStringFunction ([] (const String& t) { return t.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getFloatValue(); })));
    };
    toggle ("on", "Emulación", true);
    choice ("curve", "Curva", { "Medición 1", "Medición 2" }, 0); choice ("paper", "Tweeter", { "Sin papel", "Una hoja", "Dos hojas" }, 0); choice ("place", "Ubicación", { "Libre", "Consola", "Pared" }, 0);
    choice ("lying", "Orientación", { "Parados", "Acostados" }, 1); choice ("amp", "Amplificador", { "Transistor", "Válvulas", "Moderno" }, 0);
    number ("level", "Nivel de escucha", 60, 105, 1, 85, [] (float v) { return String (roundToInt (v)) + " dB SPL"; });
    number ("distance", "Distancia", 0.5f, 3, 0.1f, 1, [] (float v) { return String (v, 1) + " m"; });
    number ("cross", "Cruce de auriculares", 0, 100, 1, 0, [] (float v) { return v < 0.5f ? String ("Apagado") : String (roundToInt (v)) + " %"; });
    number ("mix", "Mezcla", 0, 100, 1, 100, [] (float v) { return String (roundToInt (v)) + " %"; });
    number ("out", "Salida", -12, 12, 0.5f, 0, [] (float v) { return (v > 0.04f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; });
    toggle ("export", "Apagar al exportar", true); toggle ("match", "Igualar volumen", true); toggle ("mono", "Mono", false);
    return l;
}

N10Processor::N10Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "NostalgicN10", makeLayout()), ringIn ((size_t) ringSize), ringOut ((size_t) ringSize)
{
    const auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pOn = p ("on"); pCurve = p ("curve"); pPaper = p ("paper"); pPlace = p ("place"); pLying = p ("lying"); pAmp = p ("amp"); pLevel = p ("level"); pDist = p ("distance"); pCross = p ("cross"); pMix = p ("mix"); pOut = p ("out"); pExport = p ("export"); pMatch = p ("match"); pMono = p ("mono");
    worker->addTimeSliceClient (this);
}
N10Processor::~N10Processor() { worker->removeTimeSliceClient (this); }

// Otro hilo calcula los filtros cuando se mueve un control: el de audio nunca espera
int N10Processor::useTimeSlice() { const ScopedLock sl (designLock); if (ready && ! isNonRealtime()) engine.refresh (settings()); return 15; }

bool N10Processor::isBusesLayoutSupported (const BusesLayout& l) const { const auto o = l.getMainOutputChannelSet(); return o == l.getMainInputChannelSet() && (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo()); }

n10::Settings N10Processor::settings() const
{
    const auto i = [] (std::atomic<float>* p, int top) { return jlimit (0, top, roundToInt (p->load())); };
    n10::Settings s; s.curve = i (pCurve, 1); s.paper = i (pPaper, 2); s.place = i (pPlace, 2); s.lying = i (pLying, 1); s.amp = i (pAmp, 2); s.level = pLevel->load(); s.distance = pDist->load(); s.mix = pMix->load(); s.match = pMatch->load() > 0.5f; return s;
}

void N10Processor::prepareToPlay (double fs, int block)
{
    const ScopedLock sl (designLock); rate = fs; work.setSize (2, jmax (1, block)); mean[0] = mean[1] = 0; const auto s = settings(); engine.prepare (fs, s);
    engine.controls (emulating(), pCross->load() / 100, pMono->load() > 0.5f, pOut->load()); engine.reset(); setLatencySamples (0); ready = true;
}

void N10Processor::processBlock (AudioBuffer<float>& b, MidiBuffer&)
{
    ScopedNoDenormals nd; const int n = b.getNumSamples(), chans = jmin (getTotalNumInputChannels(), b.getNumChannels()); if (n == 0 || chans == 0 || ! ready) return;
    const auto s = settings(); const bool rendering = isNonRealtime();
    if (rendering && pExport->load() > 0.5f) { meters[0].mean = meters[1].mean = 0; return; }              // la exportacion sale intacta
    if (rendering) { const ScopedLock sl (designLock); engine.refresh (s); }
    engine.set (s); engine.controls (emulating(), pCross->load() / 100, pMono->load() > 0.5f, pOut->load());
    const double a = 1 - std::exp (-1 / (0.3 * rate.load())); int at = ringPos.load (std::memory_order_relaxed);
    for (int from = 0; from < n; from += work.getNumSamples())
    {
        const int m = jmin (work.getNumSamples(), n - from); for (int c = 0; c < 2; ++c) work.copyFrom (c, 0, b, jmin (c, chans - 1), from, m);
        auto *l = work.getWritePointer (0), *r = work.getWritePointer (1);
        for (int i = 0; i < m; ++i) { if (! std::isfinite (l[i])) l[i] = 0; if (! std::isfinite (r[i])) r[i] = 0; ringIn[(size_t) ((at + i) & (ringSize - 1))] = 0.5f * (l[i] + r[i]); }
        engine.process (l, r, m); float pk[2] {}; double q[2] { mean[0], mean[1] };
        for (int i = 0; i < m; ++i)
        {
            pk[0] = jmax (pk[0], std::abs (l[i])); pk[1] = jmax (pk[1], std::abs (r[i])); q[0] += a * ((double) l[i] * l[i] - q[0]); q[1] += a * ((double) r[i] * r[i] - q[1]); ringOut[(size_t) ((at + i) & (ringSize - 1))] = 0.5f * (l[i] + r[i]);
        }
        at = (at + m) & (ringSize - 1);
        for (int c = 0; c < 2; ++c) { mean[c] = q[c]; if (pk[c] > meters[c].peak.load()) meters[c].peak = pk[c]; meters[c].mean = (float) q[c]; }
        for (int c = 0; c < chans; ++c) b.copyFrom (c, from, work, c, 0, m);
    }
    ringPos.store (at, std::memory_order_release);
}

void N10Processor::getStateInformation (MemoryBlock& m) { auto t = apvts.copyState(); t.setProperty ("ancho", editorW.get(), nullptr); if (auto x = t.createXml()) copyXmlToBinary (*x, m); }
void N10Processor::setStateInformation (const void* d, int n) { if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (apvts.state.getType())) { auto t = ValueTree::fromXml (*x); editorW = jlimit (720, 2400, (int) t.getProperty ("ancho", 1200)); apvts.replaceState (t); } }
AudioProcessorEditor* N10Processor::createEditor() { return new N10Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new N10Processor(); }
