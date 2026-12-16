#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "NoteCore.h"
#include "PitchDetector.h"
#include "VirtualMidiOut.h"
#include <array>
#include <atomic>

class Vocal2MidiProcessor : public juce::AudioProcessor,
                            private juce::AudioProcessorValueTreeState::Listener,
                            private juce::AsyncUpdater
{
public:
    Vocal2MidiProcessor();
    ~Vocal2MidiProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- read by the editor (written on the audio thread) ----
    struct DisplayPoint { float pitch; int note; int status; };
    juce::AbstractFifo displayFifo { 2048 };
    std::array<DisplayPoint, 2048> displayData {};
    std::atomic<int> uiStatus { 0 }, uiNote { 0 }, uiLastNote { 0 };
    std::atomic<float> uiCents { 0 }, uiLevel { -120 };
    std::atomic<bool> panicRequested { false };
    std::atomic<bool> virtualPortOk { true };   // false if the port could not be created

    static constexpr int displayStep = 240;   // one display point every 240 samples (5 ms at 48 kHz)

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (bool virtualPortDefault);
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;
    void emit (juce::MidiBuffer&, const juce::MidiMessage&, int sample);
    v2m::NoteParams readParams() const;
    void noteOffNow (juce::MidiBuffer&, int sample);

    v2m::NoteCore core;
    v2m::PitchDetector detector;
    float detLow = -1, detHigh = -1;

    int sentNote = 0, sentChannel = 1;
    std::atomic<bool> flushPending { false };
    int displayCounter = 0;

    std::atomic<float>* pSpeed = nullptr;
    std::atomic<float>* pTrans = nullptr;
    std::atomic<float>* pLow = nullptr;
    std::atomic<float>* pHigh = nullptr;
    std::atomic<float>* pStart = nullptr;
    std::atomic<float>* pGate = nullptr;
    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pChannel = nullptr;
    std::atomic<float>* pVirtual = nullptr;
    VirtualMidiOut virtualOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Vocal2MidiProcessor)
};
