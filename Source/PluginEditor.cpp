#include "PluginEditor.h"

using namespace v2m::ui;

namespace
{
juce::Font font (float h, bool bold = false)
{
    auto o = juce::FontOptions (h);
    return juce::Font (bold ? o.withStyle ("Bold") : o);
}

juce::String noteName (int m)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((m % 12) + 12) % 12]) + juce::String (m / 12 - 2);
}

juce::Colour statusColour (int s)
{
    switch (s) { case 1: return sListen; case 2: return sTrack; case 3: return sHold; default: return sSilent; }
}

const char* statusText (int s)
{
    switch (s) { case 1: return "LISTENING"; case 2: return "TRACKING"; case 3: return "HOLD"; default: return "SILENT"; }
}
} // namespace

// ------------------------------------------------------------------ look and feel
LookAndFeel::LookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, ink);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, panel);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::arrowColourId, mute);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, ink);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start,
                                    float end, juce::Slider&)
{
    const auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
    const auto c = b.getCentre();
    const float angle = start + pos * (end - start);

    juce::Path track, value;
    track.addCentredArc (c.x, c.y, r, r, 0, start, end, true);
    value.addCentredArc (c.x, c.y, r, r, 0, start, angle, true);
    g.setColour (line);
    g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (value, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (panel.brighter (0.08f));
    g.fillEllipse (juce::Rectangle<float> (r * 1.4f, r * 1.4f).withCentre (c));
    const auto tip = c.getPointOnCircumference (r * 0.62f, angle);
    g.setColour (ink);
    g.drawLine ({ c.getPointOnCircumference (r * 0.2f, angle), tip }, 2.5f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? accent : (over ? panel.brighter (0.15f) : panel));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (down ? accent : line);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

// ------------------------------------------------------------------ history view
void History::push (const Vocal2MidiProcessor::DisplayPoint& p)
{
    pts[(size_t) head] = p;
    head = (head + 1) % capacity;
}

void History::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (area, 8.0f);

    const float stripH = 8.0f, labelW = 34.0f;
    const auto plot = area.reduced (8.0f).withTrimmedLeft (labelW).withTrimmedBottom (stripH + 6.0f);

    // follow what is being sung: range of recent pitches and notes, at least 14 semitones
    float lo = 1e9f, hi = -1e9f;
    for (const auto& p : pts)
    {
        if (p.pitch > 0) { lo = juce::jmin (lo, p.pitch); hi = juce::jmax (hi, p.pitch); }
        if (p.note > 0) { lo = juce::jmin (lo, (float) p.note); hi = juce::jmax (hi, (float) p.note); }
    }
    if (lo <= hi)
    {
        lo = std::floor (lo) - 3; hi = std::ceil (hi) + 3;
        if (hi - lo < 14) { const float c = (hi + lo) / 2; lo = std::floor (c - 7); hi = lo + 14; }
        viewLo += (lo - viewLo) * 0.15f;   // glide, so the view does not jump
        viewHi += (hi - viewHi) * 0.15f;
    }
    const float span = juce::jmax (1.0f, viewHi - viewLo);
    auto Y = [&] (float m) { return plot.getBottom() - (m - viewLo) / span * plot.getHeight(); };
    auto X = [&] (int k) { return plot.getX() + plot.getWidth() * (float) k / (float) (capacity - 1); };
    const float rowH = plot.getHeight() / span;

    // semitone rows, C labelled
    g.setFont (font (11.0f));
    for (int m = (int) std::floor (viewLo); m <= (int) std::ceil (viewHi); ++m)
    {
        const int pc = ((m % 12) + 12) % 12;
        const float y = Y ((float) m);
        if (y < plot.getY() - rowH || y > plot.getBottom() + rowH) continue;
        if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10)
        {
            g.setColour (bg.withAlpha (0.55f));
            g.fillRect (juce::Rectangle<float> (plot.getX(), y - rowH / 2, plot.getWidth(), rowH).getIntersection (plot));
        }
        if (pc == 0 && y > plot.getY() && y < plot.getBottom())
        {
            g.setColour (mute);
            g.drawText (noteName (m), juce::Rectangle<float> (area.getX() + 6, y - 7, labelW, 14), juce::Justification::centredLeft);
            g.setColour (line);
            g.drawHorizontalLine ((int) (y + rowH / 2), plot.getX(), plot.getRight());
        }
    }

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());

    // MIDI notes as bars
    for (int k = 0; k < capacity;)
    {
        const int n = pts[(size_t) ((head + k) % capacity)].note;
        int j = k;
        while (j < capacity && pts[(size_t) ((head + j) % capacity)].note == n) ++j;
        if (n > 0)
        {
            const auto bar = juce::Rectangle<float> (X (k), Y ((float) n) - rowH / 2 + 1, X (j - 1) - X (k) + 1, juce::jmax (3.0f, rowH - 2));
            g.setColour (accent.withAlpha (0.9f));
            g.fillRoundedRectangle (bar, 3.0f);
            if (bar.getWidth() > 34 && rowH > 11)
            {
                g.setColour (juce::Colours::white);
                g.drawText (noteName (n), bar.reduced (4, 0), juce::Justification::centredLeft);
            }
        }
        k = j;
    }

    // pitch curve
    juce::Path curve;
    bool pen = false;
    for (int k = 0; k < capacity; ++k)
    {
        const float p = pts[(size_t) ((head + k) % capacity)].pitch;
        if (p <= 0) { pen = false; continue; }
        if (pen) curve.lineTo (X (k), Y (p)); else curve.startNewSubPath (X (k), Y (p));
        pen = true;
    }
    g.setColour (ink);
    g.strokePath (curve, juce::PathStrokeType (1.8f));
    g.restoreState();

    // status strip
    const float sy = plot.getBottom() + 6;
    for (int k = 0; k < capacity;)
    {
        const int s = pts[(size_t) ((head + k) % capacity)].status;
        int j = k;
        while (j < capacity && pts[(size_t) ((head + j) % capacity)].status == s) ++j;
        g.setColour (statusColour (s));
        g.fillRect (juce::Rectangle<float> (X (k), sy, X (j - 1) - X (k) + 1.5f, stripH));
        k = j;
    }
}

// ------------------------------------------------------------------ knob
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& id, const juce::String& lbl, const juce::String& tip)
    : label (lbl)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    slider.setTooltip (tip);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxTextColourId, ink);
    slider.setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.4f));
    addAndMakeVisible (slider);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
}

void Knob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (18)); }

void Knob::paint (juce::Graphics& g)
{
    g.setColour (mute);
    g.setFont (font (13.0f, true));
    g.drawText (label, getLocalBounds().removeFromTop (18), juce::Justification::centred);
}

// ------------------------------------------------------------------ editor
Vocal2MidiEditor::Vocal2MidiEditor (Vocal2MidiProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    const std::pair<const char*, const char*> ids[] = {
        { "speed", "Higher reacts faster; lower smooths vibrato and scoops." },
        { "transition", "How far the pitch must move before the note changes." },
        { "low", "Lowest note tracked. A higher Low also shortens the analysis window." },
        { "high", "Highest note tracked." },
        { "start", "How long a pitch must hold steady before a note starts or changes." },
        { "gate", "Input level that opens tracking. It closes 6 dB lower." },
        { "release", "How long a note is held after the level or pitch is lost." } };
    const char* labels[] = { "Speed", "Transition", "Low", "High", "Start", "Gate", "Release" };
    for (int i = 0; i < 7; ++i)
        addAndMakeVisible (knobs.add (new Knob (p.apvts, ids[i].first, labels[i], ids[i].second)));

    panic.setTooltip ("Send note-off and All Notes Off now.");
    panic.onClick = [this] { proc.panicRequested = true; };
    addAndMakeVisible (panic);

    for (int c = 1; c <= 16; ++c) channel.addItem ("MIDI ch " + juce::String (c), c);
    channel.setTooltip ("MIDI channel the notes are sent on.");
    addAndMakeVisible (channel);
    channelAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "channel", channel);

    virtualPort.setTooltip ("Also send the notes to a virtual MIDI port named Vocal2MIDI. In Logic, set the instrument track's MIDI input to it.");
    virtualPort.setColour (juce::ToggleButton::textColourId, ink);
    virtualPort.setColour (juce::ToggleButton::tickColourId, accent);
    virtualPort.setColour (juce::ToggleButton::tickDisabledColourId, mute);
    addAndMakeVisible (virtualPort);
    virtualAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "virtualport", virtualPort);

    addAndMakeVisible (history);
    setSize (780, 430);
    startTimerHz (30);
}

Vocal2MidiEditor::~Vocal2MidiEditor() { setLookAndFeel (nullptr); }

void Vocal2MidiEditor::timerCallback()
{
    const auto scope = proc.displayFifo.read (proc.displayFifo.getNumReady());
    for (int i = 0; i < scope.blockSize1; ++i) history.push (proc.displayData[(size_t) (scope.startIndex1 + i)]);
    for (int i = 0; i < scope.blockSize2; ++i) history.push (proc.displayData[(size_t) (scope.startIndex2 + i)]);

    status = proc.uiStatus.load();
    note = proc.uiNote.load();
    lastNote = proc.uiLastNote.load();
    cents = proc.uiCents.load();
    level = proc.uiLevel.load();
    gate = proc.apvts.getRawParameterValue ("gate")->load();
    virtualPort.setButtonText (proc.virtualPortOk.load() ? "Virtual MIDI port" : "Virtual port unavailable");
    history.repaint();
    repaint (header);
    repaint (readout);
}

void Vocal2MidiEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // header: name and status light
    auto h = header;
    g.setColour (ink);
    g.setFont (font (22.0f, true));
    g.drawText ("Vocal2MIDI", h.removeFromLeft (150), juce::Justification::centredLeft);
    auto light = h.removeFromLeft (150);
    g.setColour (statusColour (status));
    g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre ({ (float) light.getX() + 9, (float) light.getCentreY() }));
    g.setColour (ink);
    g.setFont (font (14.0f, true));
    g.drawText (statusText (status), light.withTrimmedLeft (24), juce::Justification::centredLeft);

    // readout: held note, cents meter, input level against the gate
    auto r = readout;
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    r.reduce (14, 10);
    g.setColour (mute);
    g.setFont (font (12.0f, true));
    g.drawText ("NOTE", r.removeFromTop (16), juce::Justification::centredLeft);
    g.setColour (note > 0 ? ink : mute);
    g.setFont (font (48.0f, true));
    g.drawText (lastNote > 0 ? noteName (lastNote) : "--", r.removeFromTop (58), juce::Justification::centredLeft);

    g.setColour (mute);
    g.setFont (font (12.0f, true));
    auto centsRow = r.removeFromTop (16);
    g.drawText ("CENTS", centsRow, juce::Justification::centredLeft);
    g.drawText (note > 0 ? juce::String::formatted ("%+.0f", cents) : "", centsRow, juce::Justification::centredRight);
    auto meter = r.removeFromTop (14).toFloat();
    g.setColour (line);
    g.fillRoundedRectangle (meter, 4.0f);
    g.setColour (mute);
    g.fillRect (juce::Rectangle<float> (1.5f, meter.getHeight() + 4).withCentre (meter.getCentre()));
    if (note > 0)
    {
        const float x = meter.getCentreX() + juce::jlimit (-50.0f, 50.0f, cents) / 50.0f * meter.getWidth() / 2;
        g.setColour (std::abs (cents) < 15 ? sTrack : accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (6, meter.getHeight() + 6).withCentre ({ x, meter.getCentreY() }), 3.0f);
    }

    r.removeFromTop (14);
    g.setColour (mute);
    auto levRow = r.removeFromTop (16);
    g.drawText ("INPUT", levRow, juce::Justification::centredLeft);
    g.drawText (juce::String::formatted ("%.0f dB", level), levRow, juce::Justification::centredRight);
    auto lm = r.removeFromTop (14).toFloat();
    auto toX = [&] (float db) { return lm.getX() + lm.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f); };
    g.setColour (line);
    g.fillRoundedRectangle (lm, 4.0f);
    g.setColour (level >= gate ? sTrack : mute);
    g.fillRoundedRectangle (lm.withRight (toX (level)), 4.0f);
    g.setColour (accent);
    g.fillRect (juce::Rectangle<float> (2.0f, lm.getHeight() + 6).withCentre ({ toX (gate), lm.getCentreY() }));
    g.setFont (font (11.0f));
    g.drawText ("gate", juce::Rectangle<float> (40, 14).withCentre ({ toX (gate), lm.getBottom() + 10 }), juce::Justification::centred);

    // knob panel
    g.setColour (panel);
    g.fillRoundedRectangle (knobArea.toFloat(), 8.0f);
}

void Vocal2MidiEditor::resized()
{
    auto b = getLocalBounds().reduced (14);
    header = b.removeFromTop (40);
    auto hdr = header;
    panic.setBounds (hdr.removeFromRight (90).reduced (0, 4));
    hdr.removeFromRight (10);
    channel.setBounds (hdr.removeFromRight (120).reduced (0, 6));
    hdr.removeFromRight (10);
    virtualPort.setBounds (hdr.removeFromRight (170).reduced (0, 6));

    b.removeFromTop (8);
    auto mid = b.removeFromTop (220);
    readout = mid.removeFromRight (200);
    mid.removeFromRight (12);
    history.setBounds (mid);

    b.removeFromTop (12);
    knobArea = b;
    auto k = knobArea.reduced (8, 8);
    const int w = k.getWidth() / 7;
    for (auto* knob : knobs) knob->setBounds (k.removeFromLeft (w));
}
