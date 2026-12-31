#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "Loopback.h"
#include "Bridge.h"
#include "Measure.h"

// Audio de la aplicacion: sonido de Windows, entradas de la placa o las dos cosas juntas.
class AppEngine final : public juce::AudioIODeviceCallback, private juce::Timer
{
public:
    enum Mode { windows = 0, inputs = 1, both = 2 };
    static constexpr int maxChannels = 64;

    AppEngine();
    ~AppEngine() override;
    void open (juce::PropertiesFile*);
    void save (juce::PropertiesFile&);
    void setMode (int);
    void setSource (const juce::String& id);          // salida de Windows que se captura
    int mode() const { return modeNow; }

    // medicion por la placa: reproduce y graba a la vez
    void play (std::vector<float> signal, double extraSeconds);
    void cancel() { playing = false; }
    bool busy() const { return playing; }
    void resetGlitches() { glitches = 0; load = 0; }

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override { live = false; }
    void audioDeviceError (const juce::String& e) override { const juce::ScopedLock sl (errorLock); error = e; }
    void prepare (double fs, int block);

    juce::AudioDeviceManager devices;
    N10Processor proc;
    ClockBridge bridge;
    Loopback capture;
    juce::String source;
    std::atomic<int> channel { 0 }, glitches { 0 };
    std::atomic<bool> loop { false };                 // Windows y la aplicacion salen por la misma placa: se silencia para no realimentar
    std::atomic<float> gainWindows { 1 }, gainInput { 1 };
    std::atomic<bool> stereo { true }, monitor { true }, live { false }, playing { false };
    std::atomic<float> load { 0 }, peak[2] {}, rms[2] {};
    std::array<std::atomic<float>, maxChannels> inPeak {};
    std::vector<float> sent, got;                      // validos cuando busy() es falso
    int simulatedInputs = 0; void forceMode (int m) { modeNow = m; }     // solo para las pruebas
    juce::CriticalSection errorLock; juce::String error;

private:
    std::atomic<int> modeNow { windows }; std::atomic<int> position { 0 };
    void timerCallback() override { checkLoop (devices.getCurrentAudioDevice()); }
    void checkLoop (juce::AudioIODevice*);
    Limiter limiter; float gW = 0, gI = 0, gOut = 0;
    juce::AudioBuffer<float> work; double fs = 48000; juce::int64 lastTicks = 0;
};
