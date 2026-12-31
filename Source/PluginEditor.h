#pragma once
#include <functional>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

juce::String es (const char* utf8);
namespace ui
{
const juce::Colour ground (0xff1a1d21), deep (0xff111316), card (0xff24282d), raised (0xff3a4047), white (0xffffffff), ink (0xffe9ecef), soft (0xffa7b0b9), softer (0xffb4bcc4), line (0xff434a52), grid (0xff2a2f35),
                   blue (0xff3fa9ff), blueText (0xff8fcbff), blueFill (0xff1c3042), blueLine (0xff2f6fa3), orange (0xffff9d5c), red (0xffff7a6b), amber (0xffffc24d);
}

struct Look : juce::LookAndFeel_V4
{
    Look();
    juce::Font font (float px, int weight = 400) const;
    juce::Font brand (float px) const { return juce::Font (juce::FontOptions (michroma).withPointHeight (px)); }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return regular; }
    juce::Font getPopupMenuFont() override { return font (15.0f, 500); }
    juce::Font getLabelFont (juce::Label&) override { return font (15.0f, 600); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14.0f, 500); }
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 9; }
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override { l.setBounds (10, 1, b.getWidth() - 38, b.getHeight() - 2); l.setFont (getComboBoxFont (b)); }
    void drawTitle (juce::Graphics&) const;                       // nombre del plugin con el logotipo de la marca
    juce::Typeface::Ptr regular, medium, semi, michroma;
};

struct FlatButton final : juce::Button
{
    enum class Kind { segment, toggle, option, primary };
    FlatButton (Look&, Kind, const juce::String& title, const juce::String& detail = {});
    void paintButton (juce::Graphics&, bool, bool) override;
    void setOn (bool b) { if (b != on) { on = b; setToggleState (b, juce::dontSendNotification); repaint(); } }
    void setHead (const juce::String& t) { if (t != head) { head = t; setTitle (t); repaint(); } }
    Look& look; Kind kind; juce::String head, sub; bool on = false;
};

class Panel final : public juce::Component, private juce::Timer
{
public:
    Panel (N10Processor&, Look&, std::function<void()> openAudio = {});
    ~Panel() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    static constexpr int W = 1200, H = 800;
    void showDistortion (bool d) { distortion = d; refresh (true); }
    std::function<void (juce::Graphics&)> header;                 // la aplicacion dibuja el estado de la placa

private:
    void timerCallback() override;
    void refresh (bool force);
    void updateSpectrum();
    void updateMeters();
    void paintScene (juce::Graphics&); void paintGraph (juce::Graphics&); void paintMeter (juce::Graphics&);
    void set (const char* id, float plain);
    int index (const char* id) const { return juce::roundToInt (p.apvts.getRawParameterValue (id)->load()); }

    N10Processor& p; Look& look;
    juce::OwnedArray<FlatButton> modes, toggles, views; struct Row { const char* id; juce::OwnedArray<FlatButton> buttons; }; Row rows[5];
    struct Knob { const char* id; juce::Slider slider; juce::Label text; }; Knob knobs[5];
    FlatButton toMonitors, toAudio; std::function<void()> onAudio;
    juce::Image scene; int sceneShown = -1; bool distortion = false, first = true, shownOn = true; n10::Settings shown; double shownRate = 0;

    static constexpr int points = 260, vus = 10;
    std::array<float, points> freq {}, response {}, levelIn {}, levelOut {}, second {}, third {};
    std::vector<float> fftA, window; std::unique_ptr<juce::dsp::FFT> fft; int fftOrder = 0; double bandDb[vus] {};
    float needle[vus] {}, speed[vus] {}, rmsDb[2] { -90, -90 }, peakBar[2] { -90, -90 }, peakTop = -90;
    juce::TooltipWindow tips { this, 600 };
    juce::Rectangle<int> photo { 28, 62, 1144, 360 }, graph { 28, 434, 700, 280 }, meter { 748, 666, 424, 48 };
};

class N10Editor final : public juce::AudioProcessorEditor
{
public:
    explicit N10Editor (N10Processor&);
    ~N10Editor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (ui::ground); }
private:
    N10Processor& proc; Look look; Panel panel;
};
