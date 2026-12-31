#include "AudioPage.h"

class Shell final : public juce::Component
{
public:
    explicit Shell (AppEngine& e) : home (e.proc, look, [this] { show (true); }), audio (e, look, [this] { show (false); }) { setLookAndFeel (&look); home.header = [this, &e] (juce::Graphics& g) { status (g, e); }; addAndMakeVisible (home); addChildComponent (audio); setSize (Panel::W, Panel::H); }
    ~Shell() override { setLookAndFeel (nullptr); }
    void show (bool a) { audio.setVisible (a); home.setVisible (! a); }
    void status (juce::Graphics& g, AppEngine& e) const
    {
        auto* d = e.devices.getCurrentAudioDevice(); juce::String t = es ("Elegí una placa en Audio"); auto c = ui::amber;
        if (e.loop) t = es ("Silenciado: misma salida que Windows"); else if (d != nullptr && ! e.monitor) t = "Salida en silencio"; else if (d != nullptr) { const double fs = d->getCurrentSampleRate(); t = juce::String (fs / 1000.0, std::fmod (fs, 1000.0) > 0.5 ? 1 : 0) + " kHz   " + juce::String (d->getCurrentBitDepth()) + " bits   buffer " + juce::String (d->getCurrentBufferSizeSamples()); c = ui::white; }
        g.setColour (c); g.setFont (look.font (13, 600)); g.drawText (t, 830, 14, 342, 36, juce::Justification::centredRight);
    }
    void resized() override { const float s = juce::jmin ((float) getWidth() / Panel::W, (float) getHeight() / Panel::H); const auto t = juce::AffineTransform::scale (s).translated (((float) getWidth() - s * Panel::W) * 0.5f, ((float) getHeight() - s * Panel::H) * 0.5f); home.setTransform (t); audio.setTransform (t); }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1a1d21)); }
private:
    Look look; Panel home; AudioPage audio;
};

#ifndef N10_APP_TESTS
class N10App final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "NostalgicN10"; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void anotherInstanceStarted (const juce::String&) override { if (window != nullptr) { window->setMinimised (false); window->toFront (true); } }
    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options o; o.applicationName = "NostalgicN10"; o.folderName = "Nostalgic Plugins"; o.filenameSuffix = "settings"; o.osxLibrarySubFolder = "Application Support"; props.setStorageParameters (o);
        engine = std::make_unique<AppEngine>(); engine->open (props.getUserSettings()); window = std::make_unique<Window> (*engine, props.getUserSettings()->getValue ("ventana"));
    }
    void shutdown() override { if (window != nullptr) props.getUserSettings()->setValue ("ventana", window->getWindowStateAsString()); window.reset(); if (engine != nullptr) engine->save (*props.getUserSettings()); engine.reset(); props.closeFiles(); }
    void systemRequestedQuit() override { quit(); }
private:
    struct Window final : juce::DocumentWindow
    {
        Window (AppEngine& e, const juce::String& state) : DocumentWindow ("NostalgicN10", juce::Colour (0xff1a1d21), allButtons)
        {
            setUsingNativeTitleBar (true); setContentOwned (new Shell (e), true); setResizable (true, false); setResizeLimits (720, 510, 4000, 2700);
            const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds; const float s = juce::jmin (1.0f, (float) area.getWidth() * 0.94f / Panel::W, (float) area.getHeight() * 0.9f / Panel::H); centreWithSize (juce::roundToInt (Panel::W * s), juce::roundToInt (Panel::H * s)); if (state.isNotEmpty()) restoreWindowStateFromString (state); setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    juce::ApplicationProperties props; std::unique_ptr<AppEngine> engine; std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION (N10App)
#else
#include <random>
#include <tuple>
#include "../Tests/AppTests.h"
#endif
