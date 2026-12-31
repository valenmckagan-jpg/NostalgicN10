#include "AppEngine.h"

AppEngine::AppEngine() : capture ([this] (const float* s, int n, double r, bool gap) { bridge.write (s, n, r, gap); }) { if (! Loopback::supported()) modeNow = inputs; prepare (48000, 512); }
AppEngine::~AppEngine() { stopTimer(); devices.removeAudioCallback (this); devices.closeAudioDevice(); capture.stop(); }

void AppEngine::open (juce::PropertiesFile* p)
{
    std::unique_ptr<juce::XmlElement> xml;
    if (p != nullptr)
    {
        xml = p->getXmlValue ("audio"); channel = p->getIntValue ("canal", 0); stereo = p->getBoolValue ("estereo", true); source = p->getValue ("origen"); modeNow = juce::jlimit (0, 2, p->getIntValue ("modo", modeNow));
        juce::MemoryBlock mb; if (mb.fromBase64Encoding (p->getValue ("sonido"))) proc.setStateInformation (mb.getData(), (int) mb.getSize());
    }
    if (p != nullptr) { gainWindows = (float) p->getDoubleValue ("volumenWindows", 1); gainInput = (float) p->getDoubleValue ("volumenEntrada", 1); }
    proc.app = true; const auto e = devices.initialise (maxChannels, 2, xml.get(), true); if (e.isNotEmpty()) audioDeviceError (e);
    setMode (modeNow); devices.addAudioCallback (this); startTimer (2000);
}
void AppEngine::save (juce::PropertiesFile& p)
{
    if (auto x = devices.createStateXml()) p.setValue ("audio", x.get());
    juce::MemoryBlock mb; proc.getStateInformation (mb); p.setValue ("sonido", mb.toBase64Encoding());
    p.setValue ("volumenWindows", gainWindows.load()); p.setValue ("volumenEntrada", gainInput.load()); p.setValue ("modo", modeNow.load()); p.setValue ("canal", channel.load()); p.setValue ("estereo", stereo.load()); p.setValue ("origen", source); p.saveIfNeeded();
}
void AppEngine::setMode (int m)
{
    if (! Loopback::supported()) m = inputs;
    // con una entrada abierta arranca en silencio, para que un microfono no acople de golpe
    modeNow = m; monitor = m == windows; bridge.restart(); if (m == inputs) capture.stop(); else capture.start (source.toStdString()); checkLoop (devices.getCurrentAudioDevice());
}
void AppEngine::setSource (const juce::String& id) { source = id; if (modeNow != inputs) setMode (modeNow); }
void AppEngine::checkLoop (juce::AudioIODevice* d)
{
    bool same = false;
    if (modeNow != inputs && d != nullptr && d->getTypeName() != "ASIO")
        for (auto& o : Loopback::outputs()) if (source.isEmpty() ? o.isDefault : source == juce::String::fromUTF8 (o.id.c_str())) same = d->getName().startsWith (juce::String::fromUTF8 (o.name.c_str()));
    loop = same;
}

void AppEngine::play (std::vector<float> s, double extra)
{
    playing = false; juce::Thread::sleep (60); sent = std::move (s); got.assign (sent.size() + (size_t) (extra * fs), 0.0f); position = 0; playing = live.load();
}

void AppEngine::prepare (double rate, int block)
{
    fs = rate; work.setSize (2, juce::jmax (1, block)); work.clear(); bridge.prepare (fs); limiter.prepare (fs); gW = gI = gOut = 0;
    proc.setRateAndBufferSizeDetails (rate, block); proc.prepareToPlay (rate, block); lastTicks = 0;
}
void AppEngine::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    playing = false; prepare (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples()); proc.deviceBits = d->getCurrentBitDepth(); resetGlitches(); for (auto& v : inPeak) v = 0;
    { const juce::ScopedLock sl (errorLock); error.clear(); } checkLoop (d); live = true;
}

void AppEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&)
{
    const auto t0 = juce::Time::getHighResolutionTicks(); const double period = n / fs;
    if (lastTicks != 0 && juce::Time::highResolutionTicksToSeconds (t0 - lastTicks) > juce::jmax (2.5 * period, period + 0.012)) ++glitches;
    lastTicks = t0; const float fall = (float) std::exp (-n / (0.35 * fs));
    for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
    for (int c = 0; c < juce::jmin (numIn, maxChannels); ++c) if (in[c] != nullptr) { const auto r = juce::FloatVectorOperations::findMinAndMax (in[c], n); inPeak[(size_t) c] = juce::jmax (-r.getStart(), r.getEnd(), inPeak[(size_t) c].load() * fall); }
    const int ch = juce::jlimit (0, juce::jmax (0, numIn - 1), channel.load()); const auto input = [&] (int c) -> const float* { return c < numIn ? in[c] : nullptr; };

    if (playing)
    {
        int p = position; const float* a = input (ch); const int len = (int) got.size();
        for (int i = 0; i < n && p < len; ++i, ++p) { const float s = p < (int) sent.size() ? sent[(size_t) p] : 0.0f; for (int c = 0; c < juce::jmin (2, numOut); ++c) if (out[c] != nullptr) out[c][i] = s; got[(size_t) p] = a != nullptr ? a[i] : 0.0f; }
        position = p; if (p >= len) playing = false;
        return;
    }
    const int m = modeNow; const float toW = m == inputs ? 0.0f : (m == windows ? 1.0f : gainWindows.load()), toI = m == windows ? 0.0f : (m == inputs ? 1.0f : gainInput.load()), toOut = monitor && ! loop ? 1.0f : 0.0f, k1 = (float) (1 - std::exp (-1 / (0.008 * fs)));
    for (int start = 0; start < n; start += work.getNumSamples())
    {
        const int k = juce::jmin (work.getNumSamples(), n - start); auto *l = work.getWritePointer (0), *r = work.getWritePointer (1); const float *a = input (ch), *b = stereo ? input (ch + 1) : a;
        bridge.read (l, r, k);
        for (int i = 0; i < k; ++i) { gW += (toW - gW) * k1; gI += (toI - gI) * k1; l[i] = l[i] * gW + (a != nullptr ? a[start + i] * gI : 0.0f); r[i] = r[i] * gW + (b != nullptr ? b[start + i] * gI : 0.0f); }
        for (int c = 0; c < 2; ++c)
        {
            const auto* d = work.getReadPointer (c); float pk = 0, sq = 0; for (int i = 0; i < k; ++i) { pk = juce::jmax (pk, std::abs (d[i])); sq += d[i] * d[i]; }
            const float w = (float) (1.0 - std::exp (-k / (0.3 * fs))), old = rms[c]; peak[c] = juce::jmax (pk, peak[c].load() * fall); rms[c] = old + (sq / (float) k - old) * w;
        }
        float* chans[2] = { l, r }; juce::AudioBuffer<float> buffer (chans, 2, k); juce::MidiBuffer midi; proc.processBlock (buffer, midi); limiter.process (l, r, k);
        for (int i = 0; i < k; ++i)
        {
            gOut += (toOut - gOut) * k1; const float x = l[i] * gOut, y = r[i] * gOut;
            if (numOut == 1) { if (out[0] != nullptr) out[0][start + i] = 0.5f * (x + y); } else { if (numOut > 0 && out[0] != nullptr) out[0][start + i] = x; if (numOut > 1 && out[1] != nullptr) out[1][start + i] = y; }
        }
    }
    const float used = (float) (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / period); load = juce::jmax (used, load * 0.995f); if (used > 0.95f) ++glitches;
}
