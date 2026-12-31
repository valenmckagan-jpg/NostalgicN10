#include "PluginEditor.h"
#include "BinaryData.h"
#include "Scene.h"
#include <utility>

using juce::Colour; using namespace ui;
juce::String es (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

namespace
{
const auto left = juce::Justification::centredLeft, right = juce::Justification::centredRight, middle = juce::Justification::centred;
struct RowText { const char *id, *title; int n; const char* names[3]; };
const RowText rowText[5] = { { "curve", "Curva", 2, { "Medición 1", "Medición 2", nullptr } }, { "paper", "Tweeter", 3, { "Sin papel", "Una hoja", "Dos hojas" } }, { "place", "Ubicación", 3, { "Libre", "Consola", "Pared" } },
                             { "lying", "Orientación", 2, { "Parados", "Acostados", nullptr } }, { "amp", "Amplificador", 3, { "Transistor", "Válvulas", "Moderno" } } };
struct KnobText { const char *id, *title, *tip; };
const KnobText knobText[5] = { { "level", "Nivel de escucha", "No sube el sonido: define cuánto se exige al parlante" }, { "distance", "Distancia", "A 1 metro suena la medición tal cual; más lejos entra la sala" }, { "cross", "Cruce de auriculares", "Hace que cada oído escuche los dos parlantes. Solo para auriculares" },
                               { "mix", "Mezcla", "Cuánto del parlante se aplica" }, { "out", "Salida", "Volumen final" } };
const std::pair<const char*, const char*> toggleText[3] = { { "export", "Apagar al exportar" }, { "match", "Igualar volumen" }, { "mono", "Mono" } };
constexpr float gx = 70, gw = 644, gy = 482, gh = 158;
constexpr double bands[10] = { 63, 125, 250, 500, 0, 0, 1000, 2000, 4000, 8000 };      // el quinto y el sexto son L y R
float yOf (float d, bool dist) { return dist ? gy + -juce::jlimit (-80.0f, 0.0f, d) / 80 * gh : gy + (10 - juce::jlimit (-35.0f, 10.0f, d)) / 45 * gh; }
float yLevel (float d) { return gy + (-6 - juce::jlimit (-66.0f, -6.0f, d)) / 60 * gh; }
}

//==============================================================================
Look::Look()
{
    const auto f = [] (const void* d, int n) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) n); };
    regular = f (BinaryData::GeistRegular_ttf, BinaryData::GeistRegular_ttfSize); medium = f (BinaryData::GeistMedium_ttf, BinaryData::GeistMedium_ttfSize); semi = f (BinaryData::GeistSemiBold_ttf, BinaryData::GeistSemiBold_ttfSize); michroma = f (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
    setColour (juce::PopupMenu::backgroundColourId, card); setColour (juce::PopupMenu::textColourId, ink); setColour (juce::PopupMenu::highlightedBackgroundColourId, raised); setColour (juce::PopupMenu::highlightedTextColourId, white);
    setColour (juce::TooltipWindow::backgroundColourId, card); setColour (juce::TooltipWindow::textColourId, ink); setColour (juce::TooltipWindow::outlineColourId, line);
    setColour (juce::Label::textColourId, white); setColour (juce::Label::textWhenEditingColourId, white); setColour (juce::Label::backgroundWhenEditingColourId, deep); setColour (juce::Label::outlineWhenEditingColourId, blue);
    setColour (juce::TextEditor::highlightColourId, blueLine); setColour (juce::TextEditor::highlightedTextColourId, white); setColour (juce::CaretComponent::caretColourId, white);
    setColour (juce::ComboBox::textColourId, ink); setColour (juce::ComboBox::backgroundColourId, ground); setColour (juce::ComboBox::outlineColourId, line); setColour (juce::ComboBox::arrowColourId, softer);
    setColour (juce::ScrollBar::thumbColourId, Colour (0xff59616a)); setColour (juce::ResizableWindow::backgroundColourId, ground);
}
juce::Font Look::font (float px, int w) const { return juce::Font (juce::FontOptions (w >= 600 ? semi : (w >= 500 ? medium : regular)).withPointHeight (px)); }
void Look::drawTitle (juce::Graphics& g) const
{
    g.setColour (white); g.setFont (brand (15.5f)); g.drawText ("NostalgicN10", 28, 13, 190, 24, left); g.setColour (soft); g.setFont (brand (5.6f).withExtraKerningFactor (0.34f)); g.drawText ("NOSTALGIC PLUGINS", 29, 38, 190, 10, left);
}
void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h * 0.5f, a = (float) x, b = (float) (x + w); g.setColour (line); g.fillRoundedRectangle (a, cy - 3, b - a, 6, 3);
    const bool centre = s.getMinimum() < 0; const float zero = centre ? a + (b - a) * (float) s.valueToProportionOfLength (0) : a; g.setColour (blue); g.fillRoundedRectangle (juce::jmin (zero, pos), cy - 3, std::abs (pos - zero), 6, 3); g.fillEllipse (pos - 9, cy - 9, 18, 18);
    if (s.hasKeyboardFocus (true)) { g.setColour (white); g.drawEllipse (pos - 11, cy - 11, 22, 22, 2); }
}
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f); g.setColour (ground); g.fillRoundedRectangle (r, 8); g.setColour (b.hasKeyboardFocus (true) ? white : line); g.drawRoundedRectangle (r, 8, 1);
    juce::Path q; const float x = (float) w - 20, y = (float) h * 0.5f; q.startNewSubPath (x - 5, y - 2.5f); q.lineTo (x, y + 2.5f); q.lineTo (x + 5, y - 2.5f); g.setColour (b.isEnabled() ? softer : line); g.strokePath (q, juce::PathStrokeType (1.8f));
}

//==============================================================================
FlatButton::FlatButton (Look& l, Kind k, const juce::String& t, const juce::String& d) : juce::Button (t), look (l), kind (k), head (t), sub (d) { setTitle (t + (d.isEmpty() ? "" : ", " + d)); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
void FlatButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto b = getLocalBounds().toFloat(); const float dim = isEnabled() ? 1.0f : 0.45f;
    if (kind == Kind::segment)
    {
        if (on || over) { g.setColour (on ? raised : raised.withAlpha (0.4f)); g.fillRoundedRectangle (b, 6); }
        g.setColour (on ? white : softer); g.setFont (look.font (13, 500)); g.drawText (head, b, middle);
    }
    else if (kind == Kind::toggle)
    {
        b = b.reduced (0.5f); if (on || over) { g.setColour (on ? blueFill : raised.withAlpha (0.5f)); g.fillRoundedRectangle (b, 8); }
        g.setColour ((on ? blueLine : line).withMultipliedAlpha (dim)); g.drawRoundedRectangle (b, 8, 1); g.setColour ((on ? blueText : ink).withMultipliedAlpha (dim)); g.setFont (look.font (13, 500)); g.drawText (head, b, middle);
    }
    else if (kind == Kind::option)
    {
        b = b.reduced (1); g.setColour (on ? blueFill : (over ? raised.withAlpha (0.6f) : deep)); g.fillRoundedRectangle (b, 8); g.setColour (on ? blue : line); g.drawRoundedRectangle (b, 8, on ? 2.0f : 1.0f);
        auto r = b.reduced (14, 8); g.setColour (white.withMultipliedAlpha (dim)); g.setFont (look.font (15, 600)); g.drawText (head, r.removeFromTop (r.getHeight() * 0.5f), left); g.setColour (softer.withMultipliedAlpha (dim)); g.setFont (look.font (12.5f)); g.drawText (sub, r, left);
    }
    else { g.setColour (isEnabled() ? (over ? blue.brighter (0.15f) : blue) : raised); g.fillRoundedRectangle (b, 10); g.setColour (isEnabled() ? Colour (0xff06121d) : softer); g.setFont (look.font (15, 600)); g.drawText (head, b, middle); }
    if (hasKeyboardFocus (false)) { g.setColour (white); g.drawRoundedRectangle (b.reduced (1.5f), 6, 1.5f); }
}

//==============================================================================
Panel::Panel (N10Processor& proc, Look& l, std::function<void()> openAudio) : p (proc), look (l), toMonitors (l, FlatButton::Kind::segment, "Monitores"), toAudio (l, FlatButton::Kind::segment, "Audio"), onAudio (std::move (openAudio))
{
    using K = FlatButton::Kind; int x = 236;
    if (onAudio) { addAndMakeVisible (toMonitors); addAndMakeVisible (toAudio); toMonitors.setBounds (x + 3, 18, 92, 28); toAudio.setBounds (x + 95, 18, 70, 28); toMonitors.setOn (true); toAudio.onClick = onAudio; x += 180; }
    for (int i = 0; i < 2; ++i) { auto* b = modes.add (new FlatButton (look, K::segment, es (i == 0 ? "Emulación" : "Original"))); addAndMakeVisible (b); b->setBounds (x + 3 + i * 92, 18, i == 0 ? 92 : 80, 28); b->onClick = [this, i] { set ("on", i == 0 ? 1.0f : 0.0f); }; }
    x += 188; const int wide[3] = { 142, 126, 64 };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = toggles.add (new FlatButton (look, K::toggle, toggleText[i].second)); if (i == 0 && onAudio) continue;     // en la aplicacion no hay exportacion
        addAndMakeVisible (b); b->setBounds (x, 15, wide[i], 34); x += wide[i] + 10; const auto* id = toggleText[i].first; b->onClick = [this, id] { set (id, index (id) != 0 ? 0.0f : 1.0f); };
    }
    toggles[0]->setTooltip (es ("Al exportar, tu mezcla sale sin la emulación")); toggles[1]->setTooltip (es ("Emulación y Original quedan al mismo volumen")); toggles[2]->setTooltip (es ("Suma los dos canales"));
    for (int i = 0; i < 2; ++i) { auto* b = views.add (new FlatButton (look, K::segment, es (i == 0 ? "Respuesta" : "Distorsión"))); addAndMakeVisible (b); b->setBounds (38 + i * 92, 441, 90, 30); b->onClick = [this, i] { showDistortion (i == 1); }; }
    for (int q = 0; q < 5; ++q)
    {
        rows[q].id = rowText[q].id; const int n = rowText[q].n; const float w = 318.0f / (float) n;
        for (int i = 0; i < n; ++i) { auto* b = rows[q].buttons.add (new FlatButton (look, K::segment, es (rowText[q].names[i]))); b->setTitle (es (rowText[q].title) + ", " + es (rowText[q].names[i])); addAndMakeVisible (b); b->setBounds (juce::Rectangle<float> (851 + (float) i * w, 437 + (float) q * 46, w, 32).toNearestInt()); b->onClick = [this, q, i] { set (rows[q].id, (float) i); }; }
    }
    for (int i = 0; i < 5; ++i)
    {
        auto& k = knobs[i]; k.id = knobText[i].id; auto* q = p.apvts.getParameter (k.id); const auto& range = p.apvts.getParameterRange (k.id); const int at = 28 + (int) std::lround (i * 234.4), w = 206; auto& s = k.slider; const auto* id = k.id;
        s.setLookAndFeel (&look); s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); s.setRange (range.start, range.end, range.interval); s.setTitle (es (knobText[i].title)); s.setTooltip (es (knobText[i].tip)); s.setWantsKeyboardFocus (true); s.setDoubleClickReturnValue (true, q->convertFrom0to1 (q->getDefaultValue()));
        s.onDragStart = [q] { q->beginChangeGesture(); }; s.onDragEnd = [q] { q->endChangeGesture(); }; s.onValueChange = [q, &s] { q->setValueNotifyingHost (q->convertTo0to1 ((float) s.getValue())); }; addAndMakeVisible (s); s.setBounds (at - 9, 748, w + 18, 34);
        auto& t = k.text; t.setLookAndFeel (&look); t.setEditable (false, true); t.setJustificationType (right); t.setTooltip (es ("Doble clic para escribir el valor")); addAndMakeVisible (t); t.setBounds (at + w - 96, 722, 96, 26); t.setBorderSize ({ 0, 2, 0, 0 });
        t.onTextChange = [this, &t, id] { const auto v = t.getText().replaceCharacter (',', '.').retainCharacters ("0123456789.-"); if (v.isNotEmpty()) set (id, v.getFloatValue()); refresh (true); };
    }
    for (int i = 0; i < points; ++i) { freq[(size_t) i] = 20.0f * std::pow (10.0f, (float) i / (points - 1) * 3.0f); levelIn[(size_t) i] = levelOut[(size_t) i] = -100.0f; }
    setSize (W, H); refresh (true); startTimerHz (30);
}
Panel::~Panel() { stopTimer(); for (auto& k : knobs) { k.slider.setLookAndFeel (nullptr); k.text.setLookAndFeel (nullptr); } }

void Panel::set (const char* id, float plain) { if (auto* q = p.apvts.getParameter (id)) { q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (q->getNormalisableRange().snapToLegalValue (plain))); q->endChangeGesture(); } }
void Panel::mouseDown (const juce::MouseEvent& m) { if (meter.contains (m.getPosition())) peakTop = -90; }

void Panel::refresh (bool force)
{
    const auto s = p.settings(); const bool on = p.emulating(); const double sr = p.rate;
    for (int i = 0; i < 3; ++i) toggles[i]->setOn (index (toggleText[i].first) != 0);
    for (auto& k : knobs) { const float v = p.apvts.getRawParameterValue (k.id)->load(); if (! k.slider.isMouseButtonDown()) k.slider.setValue (v, juce::dontSendNotification); if (! k.text.isBeingEdited()) k.text.setText (p.apvts.getParameter (k.id)->getCurrentValueAsText(), juce::dontSendNotification); }
    if (! force && ! first && s == shown && on == shownOn && juce::approximatelyEqual (sr, shownRate)) return;
    const int want = s.lying * 3 + s.paper;
    if (want != sceneShown)
    {
        const std::pair<const char*, int> files[6] = { { BinaryData::w00_jpg, BinaryData::w00_jpgSize }, { BinaryData::w01_jpg, BinaryData::w01_jpgSize }, { BinaryData::w02_jpg, BinaryData::w02_jpgSize }, { BinaryData::w10_jpg, BinaryData::w10_jpgSize }, { BinaryData::w11_jpg, BinaryData::w11_jpgSize }, { BinaryData::w12_jpg, BinaryData::w12_jpgSize } };
        scene = juce::ImageFileFormat::loadFrom (files[want].first, (size_t) files[want].second); sceneShown = want;
    }
    shown = s; shownOn = on; shownRate = sr; first = false; modes[0]->setOn (on); modes[1]->setOn (! on); views[0]->setOn (! distortion); views[1]->setOn (distortion);
    const int sel[5] = { s.curve, s.paper, s.place, s.lying, s.amp }; for (int q = 0; q < 5; ++q) for (int i = 0; i < rows[q].buttons.size(); ++i) rows[q].buttons[i]->setOn (i == sel[q]);
    for (int i = 0; i < points; ++i) { const double f = freq[(size_t) i]; response[(size_t) i] = on ? (float) n10::responseDb (s, f) : 0.0f; second[(size_t) i] = on ? (float) n10::shownHarmonicDb (s, 2, f) : -200.0f; third[(size_t) i] = on ? (float) n10::shownHarmonicDb (s, 3, f) : -200.0f; }
    repaint();
}

void Panel::updateSpectrum()
{
    const double sr = p.rate; const int order = sr > 100000.0 ? 15 : (sr > 50000.0 ? 14 : 13), n = 1 << order;
    if (order != fftOrder) { fftOrder = order; fft = std::make_unique<juce::dsp::FFT> (order); fftA.assign ((size_t) n * 2, 0.0f); window.resize ((size_t) n); for (int i = 0; i < n; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n); }
    const int end = p.ringPos.load (std::memory_order_acquire); const float bin = (float) (sr / n), k = std::pow (2.0f, 1.0f / 22.0f), scale = 1.0f / (1.5f * (float) (n / 4) * (float) (n / 4));
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto& src = ch == 0 ? p.ringIn : p.ringOut; auto& lev = ch == 0 ? levelIn : levelOut; for (int i = 0; i < n; ++i) fftA[(size_t) i] = src[(size_t) ((end - n + i) & (N10Processor::ringSize - 1))] * window[(size_t) i];
        std::fill (fftA.begin() + n, fftA.end(), 0.0f); fft->performFrequencyOnlyForwardTransform (fftA.data(), true); double run = 0; auto& cum = fftA;     // potencia acumulada
        for (int i = 0; i <= n / 2; ++i) { run += (double) (fftA[(size_t) i] * fftA[(size_t) i]) * scale; cum[(size_t) i] = (float) run; }
        const auto at = [&] (float f) { const float q = juce::jlimit (0.0f, (float) (n / 2) - 1.0f, f / bin - 0.5f); const int i = (int) q; return cum[(size_t) i] + (cum[(size_t) i + 1] - cum[(size_t) i]) * (q - (float) i); };
        for (int i = 0; i < points; ++i) { const float f = freq[(size_t) i], half = juce::jmax (f * (k - 1.0f / k) * 0.5f, bin * 1.5f), pw = f + half > (float) sr * 0.5f ? 0.0f : juce::jmax (0.0f, at (f + half) - at (f - half)), d = 10.0f * std::log10 (pw + 1.0e-10f); auto& v = lev[(size_t) i]; v += (d - v) * (d > v ? 0.6f : 0.2f); }
        if (ch == 1) for (int i = 0; i < vus; ++i) if (bands[i] > 0) { const auto f = (float) bands[i]; bandDb[i] = 10 * std::log10 (juce::jmax (0.0f, at (f * 1.4142f) - at (f * 0.7071f)) + 1.0e-10f); }
    }
}
void Panel::updateMeters()
{
    float top = 0;
    for (int c = 0; c < 2; ++c)
    {
        const float pk = juce::Decibels::gainToDecibels (p.meters[c].peak.exchange (0), -90.0f), m = 10 * std::log10 (juce::jmax (1.0e-9f, p.meters[c].mean.load())); top = c == 0 ? pk : juce::jmax (top, pk); peakBar[c] = juce::jmax (pk, peakBar[c] - 0.9f); rmsDb[c] = juce::jmax (-90.0f, m); bandDb[4 + c] = m;
    }
    peakTop = juce::jmax (peakTop, top);
    // agujas con el movimiento de un vumetro real: 300 ms para llegar, con un sobrepaso minimo. 0 VU son -14 dBFS RMS en L y R, y -22 en cada banda
    for (int i = 0; i < vus; ++i)
    {
        const double vu = bandDb[i] + (bands[i] > 0 ? 22 : 14); const float goal = (float) juce::jlimit (0.0, 1.06, vu < -45 ? 0.0 : std::pow (10.0, (vu - 3) / 20)); constexpr int steps = 8; constexpr float dt = 1.0f / 30 / steps, w = 13.5f;
        for (int k = 0; k < steps; ++k) { speed[i] += (w * w * (goal - needle[i]) - 2 * 0.81f * w * speed[i]) * dt; needle[i] += speed[i] * dt; }
        if (needle[i] < 0) { needle[i] = 0; speed[i] = 0; } if (needle[i] > 1.07f) { needle[i] = 1.07f; speed[i] = 0; }
    }
}
void Panel::timerCallback()
{
    if (! isVisible()) return;
    refresh (false); updateSpectrum(); updateMeters(); repaint (graph.withTrimmedTop (40)); repaint (meter); repaint (photo.withTrimmedTop (juce::roundToInt (sceneTop[shown.lying] * 360))); repaint (740, 12, 440, 40);
}

void Panel::paintScene (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState ss (g); juce::Path clip; clip.addRoundedRectangle (photo.toFloat(), 12); g.reduceClipRegion (clip); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.setOpacity (shownOn ? 1.0f : 0.4f); g.drawImage (scene, photo.toFloat()); if (! shownOn) g.setOpacity (0.5f);
    for (int i = 0; i < vus; ++i)
    {
        const auto& q = scenePoints[shown.lying][i]; const auto t = juce::AffineTransform::fromTargetPoints (0, 0, 28 + q[0] * 1144, 62 + q[1] * 360, 1, 0, 28 + q[2] * 1144, 62 + q[3] * 360, 0, 1, 28 + q[4] * 1144, 62 + q[5] * 360);
        const auto at = [&] (float a, float rad) { float x = 0.5f + rad * std::sin (a) * 720.0f / 1040.0f, y = 1.02f - rad * std::cos (a); t.transformPoint (x, y); return juce::Point<float> (x, y); };
        juce::Graphics::ScopedSaveState s2 (g); juce::Path face; face.addRectangle (0.0f, 0.0f, 1.0f, 1.0f); g.reduceClipRegion (face, t); const float a = juce::degreesToRadians (-46.0f + 92.0f * needle[i]);
        g.setColour (juce::Colours::black.withAlpha (0.20f)); g.drawLine ({ at (a, 0.05f).translated (1.1f, 1.1f), at (a, 0.76f).translated (1.1f, 1.1f) }, 1.0f); g.setColour (Colour (0xff17120d)); g.drawLine ({ at (a, 0.05f), at (a, 0.77f) }, 1.15f);
    }
}
void Panel::paintGraph (juce::Graphics& g)
{
    g.setColour (deep); g.fillRoundedRectangle (graph.toFloat(), 12); const auto x = [] (double f) { return gx + (float) (std::log10 (f / 20.0) / 3.0) * gw; }; g.setFont (look.font (12)); float at = 712;
    const std::pair<const char*, Colour> k0[] = { { "Respuesta", white }, { "Tu mezcla", Colour (0xff7d868f) }, { "Lo que suena", blue } }, k1[] = { { "Armónico 3, impar", orange }, { "Armónico 2, par", blue } };
    const auto key = [&] (const char* t, Colour c) { const auto s = es (t); const float w = juce::GlyphArrangement::getStringWidth (look.font (12), s); g.setColour (Colour (0xffc3cad1)); g.drawText (s, juce::Rectangle<float> (at - w - 2, 444, w + 4, 24), right); g.setColour (c); g.fillRoundedRectangle (at - w - 24, 455, 16, 3, 1.5f); at -= w + 40; };
    if (distortion) for (auto& [t, c] : k1) key (t, c); else for (auto& [t, c] : k0) key (t, c);
    g.setFont (look.font (11)); for (int i = 0; i < 5; ++i) { const int d = distortion ? -20 * i : 10 - 10 * i; const float y = yOf ((float) d, distortion); g.setColour (grid); g.fillRect (gx, y, gw, 1.0f); g.setColour (soft); g.drawText ((d > 0 ? "+" : "") + juce::String (d), juce::Rectangle<float> (28, y - 8, 36, 16), right); }
    const std::pair<double, const char*> fr[] = { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } };
    for (const auto& [f, t] : fr) { g.setColour (grid); g.fillRect (x (f), gy, 1.0f, gh); g.setColour (soft); g.drawText (t, juce::Rectangle<float> (x (f) - (f > 15000 ? 26.0f : 20.0f), 646, 40, 14), middle); }
    const auto path = [] (const std::array<float, points>& v, auto&& y) { juce::Path q; for (int i = 0; i < points; ++i) { const float px = gx + (float) i / (points - 1) * gw, py = y (v[(size_t) i]); if (i == 0) q.startNewSubPath (px, py); else q.lineTo (px, py); } return q; };
    {
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (juce::Rectangle<float> (gx, gy - 2, gw, gh + 3).toNearestInt()); const juce::PathStrokeType thick (2.2f, juce::PathStrokeType::curved);
        if (distortion) { if (shownOn) { const auto y = [] (float d) { return yOf (d, true); }; g.setColour (orange); g.strokePath (path (third, y), juce::PathStrokeType (1.8f, juce::PathStrokeType::curved)); g.setColour (blue); g.strokePath (path (second, y), thick); } }
        else
        {
            auto fill = path (levelOut, yLevel); const auto edge = fill; fill.lineTo (gx + gw, gy + gh); fill.lineTo (gx, gy + gh); fill.closeSubPath(); g.setColour (blue.withAlpha (0.20f)); g.fillPath (fill); g.setColour (blue.withAlpha (0.55f)); g.strokePath (edge, juce::PathStrokeType (1));
            g.setColour (Colour (0xff7d868f)); g.strokePath (path (levelIn, yLevel), juce::PathStrokeType (1.1f)); g.setColour (white); g.strokePath (path (response, [] (float d) { return yOf (d, false); }), thick);
        }
    }
    juce::String v[5]; if (! shownOn) for (int i = 0; i < 4; ++i) v[i] = "n/d";
    else
    {
        const auto r = [&] (double f) { return n10::responseDb (shown, f); }; const double ref = (r (150) + r (200) + r (300)) / 3; double lo = 20; while (lo < 400 && r (lo) < ref - 3) lo *= 1.01; double best = -99, bf = 0; for (double f = 900; f < 2600; f *= 1.01) if (r (f) > best) { best = r (f); bf = f; }
        const auto pc = [] (double d) { const double q = 100 * std::pow (10.0, d / 20); return juce::String (q, q < 1 ? 2 : 1) + " %"; }; v[0] = lo <= 20 ? "<20 Hz" : juce::String (juce::roundToInt (lo)) + " Hz"; v[1] = (best > 0 ? "+" : "") + juce::String (best, 1) + " dB en " + juce::String (bf / 1000, 1) + " kHz"; v[2] = pc (n10::shownHarmonicDb (shown, 2, 85)); v[3] = pc (juce::jmax (n10::shownHarmonicDb (shown, 2, 1100), n10::shownHarmonicDb (shown, 3, 1100)));
    }
    v[4] = "Sellada"; const std::pair<const char*, int> head[5] = { { "Graves desde, a -3 dB", 46 }, { "Pico de medios", 200 }, { "Distorsión en graves", 366 }, { "Distorsión en medios", 510 }, { "Caja", 656 } };
    for (int i = 0; i < 5; ++i) { g.setColour (soft); g.setFont (look.font (12)); g.drawText (es (head[i].first), head[i].second, 666, 150, 16, left); g.setColour (ink); g.setFont (look.font (15, 600)); g.drawText (v[i], head[i].second, 683, 160, 21, left); }
}
void Panel::paintMeter (juce::Graphics& g)
{
    g.setColour (deep); g.fillRoundedRectangle (meter.toFloat(), 10); const auto w = [] (float d) { return juce::jlimit (0.0f, 1.0f, (d + 60) / 60) * 220; };
    for (int c = 0; c < 2; ++c)
    {
        const float y = 676.0f + (float) c * 20; g.setColour (soft); g.setFont (look.font (12)); g.drawText (c == 0 ? "L" : "R", juce::Rectangle<float> (760, y - 4, 14, 16), left); g.setColour (grid); g.fillRoundedRectangle (776, y, 220, 8, 2);
        g.setColour (peakBar[c] > -0.1f ? red : Colour (0xff285f8c)); g.fillRoundedRectangle (776, y, w (peakBar[c]), 8, 2); g.setColour (blue); g.fillRoundedRectangle (776, y, w (rmsDb[c]), 8, 2);
    }
    const auto text = [] (float d) { return d <= -89 ? juce::String ("-inf") : juce::String (d, 1); }; const std::pair<const char*, float> q[] = { { "RMS dBFS", juce::jmax (rmsDb[0], rmsDb[1]) }, { "Peak", peakTop } };
    for (int i = 0; i < 2; ++i) { const int x = 1010 + i * 84; g.setColour (soft); g.setFont (look.font (12)); g.drawText (q[i].first, x, 671, 80, 15, left); g.setColour (i == 1 && peakTop > 0 ? red : white); g.setFont (look.font (15, 600)); g.drawText (text (q[i].second), x, 688, 80, 20, left); }
}

void Panel::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds(); g.fillAll (ground);
    if (clip.getY() < 60)
    {
        look.drawTitle (g); g.setColour (deep); if (onAudio) g.fillRoundedRectangle (236, 15, 168, 34, 8); g.fillRoundedRectangle (onAudio ? 416.0f : 236.0f, 15, 178, 34, 8);
        if (header) header (g);
        else
        {
            const double sr = p.rate; const std::pair<juce::String, juce::String> info[] = { { "Buffer", p.getBlockSize() > 0 ? juce::String (p.getBlockSize()) : "-" }, { "Bits", "32 float" }, { "Muestreo", juce::String (sr / 1000.0, std::fmod (sr, 1000.0) > 0.5 ? 1 : 0) + " kHz" } }; float x = 1172;
            for (const auto& [a, b] : info) { const auto f1 = look.font (13), f2 = look.font (13, 600); const float w1 = juce::GlyphArrangement::getStringWidth (f1, a), w2 = juce::GlyphArrangement::getStringWidth (f2, b); g.setColour (white); g.setFont (f2); g.drawText (b, juce::Rectangle<float> (x - w2 - 2, 14, w2 + 4, 36), right); g.setColour (soft); g.setFont (f1); g.drawText (a, juce::Rectangle<float> (x - w2 - w1 - 9, 14, w1 + 4, 36), right); x -= w1 + w2 + 21; }
        }
    }
    if (clip.intersects (photo)) paintScene (g);
    if (clip.intersects (graph)) paintGraph (g);
    if (clip.intersects (meter)) paintMeter (g);
    if (clip.getRight() > 748 && clip.getBottom() > 430) for (int q = 0; q < 5; ++q) { const float y = 434.0f + (float) q * 46; g.setColour (Colour (0xffc3cad1)); g.setFont (look.font (13)); g.drawText (es (rowText[q].title), juce::Rectangle<float> (748, y, 98, 38), left); g.setColour (deep); g.fillRoundedRectangle (848, y, 324, 38, 8); }
    if (clip.getBottom() > 720) for (int i = 0; i < 5; ++i) { g.setColour (ink); g.setFont (look.font (13)); g.drawText (es (knobText[i].title), 28 + (int) std::lround (i * 234.4), 722, 150, 26, left); }
}

//==============================================================================
N10Editor::N10Editor (N10Processor& q) : AudioProcessorEditor (q), proc (q), panel (q, look)
{
    const int w = proc.editorW.get(); setLookAndFeel (&look); addAndMakeVisible (panel); setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) Panel::W / Panel::H); setResizeLimits (720, 480, 2400, 1600); setSize (w, juce::roundToInt (w * (double) Panel::H / Panel::W));
}
N10Editor::~N10Editor() { setLookAndFeel (nullptr); }
void N10Editor::resized() { panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / Panel::W)); proc.editorW = getWidth(); }
