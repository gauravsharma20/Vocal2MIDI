#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <vector>

namespace v2m::ui
{
const juce::Colour bg { 0xff17191c }, panel { 0xff1f2226 }, line { 0xff2d3137 }, ink { 0xffecebe6 },
    mute { 0xff9ba2ab }, accent { 0xffff5a36 }, sSilent { 0xff6b7078 }, sListen { 0xfff0a92a },
    sTrack { 0xff2fbf66 }, sHold { 0xff4d8df2 };

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                           juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
};

/** Scrolling view of the last few seconds: pitch curve, MIDI notes, status strip. */
class History : public juce::Component
{
public:
    void push (const Vocal2MidiProcessor::DisplayPoint& p);
    void paint (juce::Graphics&) override;
private:
    static constexpr int capacity = 800;   // 4 s at 5 ms per point
    std::vector<Vocal2MidiProcessor::DisplayPoint> pts = std::vector<Vocal2MidiProcessor::DisplayPoint> (capacity, { 0, 0, 0 });
    int head = 0;
    float viewLo = 52, viewHi = 68;
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, const juce::String& tip);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    juce::Slider slider;
    juce::String label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
};
} // namespace v2m::ui

class Vocal2MidiEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Vocal2MidiEditor (Vocal2MidiProcessor&);
    ~Vocal2MidiEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Vocal2MidiProcessor& proc;
    v2m::ui::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    v2m::ui::History history;
    juce::OwnedArray<v2m::ui::Knob> knobs;
    juce::TextButton panic { "Panic" };
    juce::ComboBox channel;
    juce::ToggleButton virtualPort { "Virtual MIDI port" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> virtualAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> channelAttach;

    int status = 0, note = 0, lastNote = 0;
    float cents = 0, level = -120, gate = -45;
    juce::Rectangle<int> header, readout, knobArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Vocal2MidiEditor)
};
