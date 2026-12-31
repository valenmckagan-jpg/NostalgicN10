#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

class N10Processor final : public juce::AudioProcessor, private juce::TimeSliceClient
{
public:
    N10Processor();
    ~N10Processor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "NostalgicN10"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.4; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    n10::Settings settings() const;
    bool emulating() const { return pOn->load() > 0.5f; }

    juce::AudioProcessorValueTreeState apvts;
    struct Meter { std::atomic<float> peak { 0 }, mean { 0 }; } meters[2];     // salida, L y R
    static constexpr int ringSize = 1 << 17;
    std::vector<float> ringIn, ringOut; std::atomic<int> ringPos { 0 };           // para el analizador
    std::atomic<double> rate { 48000 }; std::atomic<int> deviceBits { 0 }; std::atomic<bool> app { false }; juce::Atomic<int> editorW { 1200 };

private:
    int useTimeSlice() override;
    struct Worker : juce::TimeSliceThread { Worker() : TimeSliceThread ("NostalgicN10") { startThread (Priority::normal); } ~Worker() override { stopThread (3000); } };
    juce::SharedResourcePointer<Worker> worker; juce::CriticalSection designLock; bool ready = false;
    std::atomic<float> *pOn, *pCurve, *pPaper, *pPlace, *pLying, *pAmp, *pLevel, *pDist, *pCross, *pMix, *pOut, *pExport, *pMatch, *pMono;
    n10::Engine engine; juce::AudioBuffer<float> work; double mean[2] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (N10Processor)
};
