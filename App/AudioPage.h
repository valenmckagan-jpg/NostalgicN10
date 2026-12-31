#pragma once
#include "../Source/PluginEditor.h"
#include "AppEngine.h"

class AudioPage final : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    AudioPage (AppEngine&, Look&, std::function<void()> goHome);
    ~AudioPage() override;
    void paint (juce::Graphics&) override;

private:
    struct Channels final : juce::Component
    {
        Channels (AudioPage& o) : page (o) {}
        void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; int rows() const; juce::String name (int row) const;
        AudioPage& page;
    };
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { fill(); }
    void fill();
    void fillOutputs();
    void change (std::function<void (juce::AudioDeviceManager::AudioDeviceSetup&)>);
    void startLatency();
    void latencyStep();
    juce::String windowsWarning() const;

    AppEngine& e; Look& look;
    FlatButton home, here, stereo, mono, monitor, panel, fixLatency, soundSettings; struct Volume { juce::Slider slider; } volumes[2]; juce::OwnedArray<FlatButton> modes;
    juce::ComboBox type, output, input, rate, buffer, windowsOut; Channels channels { *this }; juce::Viewport view;
    std::vector<WindowsOutput> outs; juce::String latencyText, defaultOut; bool filling = false; int ticks = 0;
    enum class Job { none, settle, watch, ping } job = Job::none; juce::Array<int> tryList; int tryIndex = 0; bool warmed = false; juce::uint32 due = 0; double measuredMs = -1; int lastWidthRows = -1, lastMode = -1;
};
