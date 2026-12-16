#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String noteName (int m)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    // Live's convention: MIDI 60 = C3
    return juce::String (names[((m % 12) + 12) % 12]) + juce::String (m / 12 - 2);
}
}

Vocal2MidiProcessor::Vocal2MidiProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // in Logic (Audio Unit) the virtual port is on by default: Logic cannot route plug-in MIDI out
      apvts (*this, nullptr, "Vocal2MIDI", createLayout (wrapperType == wrapperType_AudioUnit))
{
    pSpeed = apvts.getRawParameterValue ("speed");
    pTrans = apvts.getRawParameterValue ("transition");
    pLow = apvts.getRawParameterValue ("low");
    pHigh = apvts.getRawParameterValue ("high");
    pStart = apvts.getRawParameterValue ("start");
    pGate = apvts.getRawParameterValue ("gate");
    pRelease = apvts.getRawParameterValue ("release");
    pChannel = apvts.getRawParameterValue ("channel");
    pVirtual = apvts.getRawParameterValue ("virtualport");
    apvts.addParameterListener ("virtualport", this);
    triggerAsyncUpdate();
}

Vocal2MidiProcessor::~Vocal2MidiProcessor()
{
    apvts.removeParameterListener ("virtualport", this);
    cancelPendingUpdate();
    virtualOut.close();
}

void Vocal2MidiProcessor::handleAsyncUpdate()
{
    if (pVirtual->load() > 0.5f) virtualPortOk = virtualOut.open ("Vocal2MIDI");
    else { virtualOut.close(); virtualPortOk = true; }
}

void Vocal2MidiProcessor::emit (juce::MidiBuffer& midi, const juce::MidiMessage& m, int sample)
{
    midi.addEvent (m, sample);
    virtualOut.push (m);
}

juce::AudioProcessorValueTreeState::ParameterLayout Vocal2MidiProcessor::createLayout (bool virtualPortDefault)
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto fmt = [] (const char* f) {
        return AudioParameterFloatAttributes().withStringFromValueFunction (
            [f] (float v, int) { return String::formatted (f, v); });
    };
    auto noteAttr = AudioParameterIntAttributes().withStringFromValueFunction (
        [] (int v, int) { return noteName (v); });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Speed",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f, fmt ("%.0f %%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "transition", 1 }, "Transition",
        NormalisableRange<float> (0.5f, 2.0f, 0.05f), 0.8f, fmt ("%.2f st")));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "low", 1 }, "Low", 24, 96, 40, noteAttr));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "high", 1 }, "High", 36, 108, 79, noteAttr));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "start", 1 }, "Start",
        NormalisableRange<float> (0.0f, 150.0f, 1.0f), 30.0f, fmt ("%.0f ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gate", 1 }, "Gate",
        NormalisableRange<float> (-70.0f, -10.0f, 1.0f), -45.0f, fmt ("%.0f dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
        NormalisableRange<float> (0.0f, 500.0f, 5.0f, 0.5f), 80.0f, fmt ("%.0f ms")));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "channel", 1 }, "MIDI Channel", 1, 16, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "virtualport", 1 }, "Virtual MIDI Port", virtualPortDefault,
        AudioParameterBoolAttributes().withAutomatable (false)));
    return layout;
}

v2m::NoteParams Vocal2MidiProcessor::readParams() const
{
    v2m::NoteParams p;
    p.speed = pSpeed->load();
    p.transition = pTrans->load();
    p.low = pLow->load();
    p.high = pHigh->load();
    p.startMs = pStart->load();
    p.gateDb = pGate->load();
    p.releaseMs = pRelease->load();
    return p;
}

void Vocal2MidiProcessor::prepareToPlay (double sampleRate, int)
{
    detector.prepare (sampleRate);
    core.prepare (sampleRate);
    detLow = detHigh = -1;
    displayCounter = 0;
    // a note may still be sounding on the instrument from before: release it in the next block
    if (sentNote > 0) flushPending = true;
}

void Vocal2MidiProcessor::releaseResources()
{
    if (sentNote > 0) flushPending = true;
}

bool Vocal2MidiProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

void Vocal2MidiProcessor::noteOffNow (juce::MidiBuffer& midi, int sample)
{
    if (sentNote > 0) emit (midi, juce::MidiMessage::noteOff (sentChannel, sentNote), sample);
    sentNote = 0;
}

void Vocal2MidiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();   // this plugin only sends; Live gives an audio effect no MIDI anyway

    const int numIn = getTotalNumInputChannels();
    for (int ch = numIn; ch < getTotalNumOutputChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    if (numIn == 0) return;

    const auto params = readParams();
    core.setParams (params);
    if (params.low != detLow || params.high != detHigh)
    {
        detector.configure (params.low, params.high);
        detLow = params.low; detHigh = params.high;
    }

    const int channel = juce::jlimit (1, 16, (int) pChannel->load());
    if (flushPending.exchange (false) || channel != sentChannel)
        noteOffNow (midi, 0);
    sentChannel = channel;

    if (panicRequested.exchange (false))
    {
        noteOffNow (midi, 0);
        emit (midi, juce::MidiMessage::allNotesOff (channel), 0);
        core.panic();
    }

    const float* l = buffer.getReadPointer (0);
    const float* r = numIn > 1 ? buffer.getReadPointer (1) : l;
    const float scale = numIn > 1 ? 0.5f : 1.0f;

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float x = (l[i] + (numIn > 1 ? r[i] : 0.0f)) * scale;
        float hz = 0;
        const bool frame = detector.process (x, hz);
        core.process (x, frame, hz);

        // note-off for the previous note always goes out before the next note-on
        const int n = core.getNote();
        if (n != sentNote)
        {
            noteOffNow (midi, i);
            if (n > 0)
            {
                emit (midi, juce::MidiMessage::noteOn (channel, n, (juce::uint8) core.getVelocity()), i);
                sentNote = n;
            }
        }

        if (++displayCounter >= displayStep)
        {
            displayCounter = 0;
            const auto scope = displayFifo.write (1);
            if (scope.blockSize1 > 0)
                displayData[(size_t) scope.startIndex1] = { core.getPitch(), core.getNote(), core.getStatus() };
        }
    }

    uiStatus = core.getStatus();
    uiNote = core.getNote();
    if (core.getNote() > 0) uiLastNote = core.getNote();
    uiCents = core.getCents();
    uiLevel = core.getLevelDb();
    // the vocal passes through unchanged
}

void Vocal2MidiProcessor::processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer& midi)
{
    // device switched off: release the note and forget it; audio passes through
    midi.clear();
    noteOffNow (midi, 0);
    core.panic();
    uiStatus = 0;
    uiNote = 0;
}

void Vocal2MidiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void Vocal2MidiProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* Vocal2MidiProcessor::createEditor()
{
    return new Vocal2MidiEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Vocal2MidiProcessor();
}
