// 1) Loads the built Vocal2MIDI.vst3 through JUCE's VST3 host, plays a sung
//    melody through it and prints the MIDI it sends.
// 2) Renders the editor (compiled in directly) to editor.png.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cmath>
#include <functional>

static std::vector<float> melody (double sr)
{
    struct S { double d; std::function<double (double)> p; };
    auto st = [] (double m) { return std::function<double (double)> ([m] (double) { return m; }); };
    auto gl = [] (double a, double b) { return std::function<double (double)> ([a, b] (double t) { return t < .03 ? a + (b - a) * t / .03 : b + .3 * std::sin (2 * M_PI * 5.5 * (t - .03)); }); };
    std::vector<S> segs { { .25, nullptr }, { .3, st (60) }, { .3, gl (60, 62) }, { .3, gl (62, 64) }, { .3, gl (64, 65) },
                          { .8, gl (65, 67) }, { .12, nullptr }, { .3, st (65) }, { .3, gl (65, 64) }, { .3, gl (64, 62) }, { 1, gl (62, 60) }, { .4, nullptr } };
    std::vector<float> x; double ph = 0, env = 0; const double H[] = { 1, .55, .38, .22, .14, .09, .05 };
    for (auto& s : segs)
        for (int j = 0; j < (int) (s.d * sr); ++j)
        {
            env += ((s.p ? .25 : 0) - env) * (1 - std::exp (-1 / (0.008 * sr)));
            double v = 0;
            if (s.p) { ph += 2 * M_PI * 440 * std::pow (2, (s.p (j / sr) - 69) / 12) / sr; for (int h = 0; h < 7; ++h) v += H[h] * std::sin ((h + 1) * ph); v *= .45; }
            x.push_back ((float) (env * v));
        }
    return x;
}

static juce::String nn (int m) { static const char* N[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }; return juce::String (N[m % 12]) + juce::String (m / 12 - 2); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000; const int bs = 256;
    int failures = 0;

    // ---------- 1. hosted VST3 ----------
    {
        juce::VST3PluginFormat fmt;
        juce::OwnedArray<juce::PluginDescription> found;
        fmt.findAllTypesForFile (found, argv[1]);
        if (found.isEmpty()) { std::printf ("FAIL  could not scan %s\n", argv[1]); return 1; }
        auto& d = *found[0];
        std::printf ("Scanned: %s by %s, category %s, isInstrument %d, MIDI out %s\n", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(),
                     d.category.toRawUTF8(), (int) d.isInstrument, "?");
        juce::String err;
        auto inst = fmt.createInstanceFromDescription (d, sr, bs, err);
        if (! inst) { std::printf ("FAIL  could not load: %s\n", err.toRawUTF8()); return 1; }
        std::printf ("Loaded: producesMidi=%d acceptsMidi=%d inputs=%d outputs=%d params=%d\n", (int) inst->producesMidi(), (int) inst->acceptsMidi(),
                     inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels(), (int) inst->getParameters().size());
        for (auto* p : inst->getParameters()) std::printf ("   param %-14s default %s\n", p->getName (32).toRawUTF8(), p->getCurrentValueAsText().toRawUTF8());
        for (auto* p : inst->getParameters())
            if (p->getName (32) == "Virtual MIDI Port") p->setValueNotifyingHost (1.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        juce::String ins;
        for (auto& d2 : juce::MidiInput::getAvailableDevices()) ins << d2.name << "; ";
        std::printf ("MIDI inputs visible to other apps after enabling the virtual port: %s\n", ins.isEmpty() ? "(none)" : ins.toRawUTF8());
        inst->prepareToPlay (sr, bs);
        auto x = melody (sr);
        juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
        juce::String seq; int ons = 0, offs = 0, held = 0; double maxAbsDiff = 0;
        for (size_t pos = 0; pos + bs <= x.size(); pos += bs)
        {
            for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, x.data() + pos, bs);
            midi.clear();
            inst->processBlock (buf, midi);
            for (int i = 0; i < bs; ++i) maxAbsDiff = std::max (maxAbsDiff, (double) std::abs (buf.getSample (0, i) - x[pos + (size_t) i]));
            for (const auto m : midi)
            {
                auto msg = m.getMessage();
                if (msg.isNoteOn()) { ++ons; ++held; seq << nn (msg.getNoteNumber()) << "(v" << msg.getVelocity() << ") @" << juce::String ((pos + (size_t) m.samplePosition) / sr, 3) << "  "; }
                else if (msg.isNoteOff()) { ++offs; --held; }
            }
        }
        std::printf ("MIDI from the plugin: %s\n", seq.toRawUTF8());
        const bool ok = ons == 9 && offs == 9 && held == 0;
        std::printf ("%s  9 note-ons, 9 note-offs, nothing left held (got %d on, %d off)\n", ok ? "PASS" : "FAIL", ons, offs);
        std::printf ("%s  audio passes through unchanged (max difference %.2g)\n", maxAbsDiff < 1e-6 ? "PASS" : "FAIL", maxAbsDiff);
        failures += ! ok + (maxAbsDiff >= 1e-6);
        inst->releaseResources();
    }

    // ---------- 2. editor snapshot ----------
    {
        Vocal2MidiProcessor proc;
        proc.prepareToPlay (sr, bs);
        auto x = melody (sr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
        const size_t stopAt = (size_t) (3.95 * sr);   // stop while the last note is sounding
        for (size_t pos = 0; pos + bs <= stopAt; pos += bs)
        {
            for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, x.data() + pos, bs);
            proc.processBlock (buf, midi);
            if ((pos / bs) % 6 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File out (argc > 2 ? argv[2] : "editor.png");
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("editor snapshot: %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    }
    std::printf (failures ? "\n%d FAILURE(S)\n" : "\nALL HOST CHECKS PASSED\n", failures);
    return failures;
}
