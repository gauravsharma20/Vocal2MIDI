// Offline test of the plugin's DSP: synthesised sung phrases -> PitchDetector
// -> NoteCore, exactly as processBlock runs them. Prints the notes produced and
// checks them against the notes sung.
#include "../Source/NoteCore.h"
#include "../Source/PitchDetector.h"
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace v2m;
static const double SR = 48000;

struct Seg { double d; std::function<double (double)> p; double a = -1; bool noise = false; };
static double mtof (double m) { return 440 * std::pow (2.0, (m - 69) / 12); }
static auto vib = [] (double m, double d) { return [=] (double t) { return m + d * std::sin (2 * M_PI * 5.5 * t); }; };
static auto glide = [] (double a, double b, double d, double v = 0) {
    return [=] (double t) { return t < d ? a + (b - a) * t / d : b + v * std::sin (2 * M_PI * 5.5 * (t - d)); }; };
static auto steady = [] (double m) { return [=] (double) { return m; }; };
static Seg rest (double d) { return { d, nullptr, 0 }; }

static std::vector<float> synth (const std::vector<Seg>& segs)
{
    std::vector<float> x;
    const double H[] = { 1, .55, .38, .22, .14, .09, .05 };
    double phase = 0, env = 0; unsigned seed = 7;
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 8388608.0 - 1.0; };
    const double k = 1 - std::exp (-1 / (0.008 * SR));
    for (auto& g : segs)
    {
        const int m = (int) std::lround (g.d * SR);
        const double target = g.a >= 0 ? g.a : (g.p ? 0.25 : 0);
        for (int j = 0; j < m; ++j)
        {
            env += (target - env) * k;
            double s = 0;
            if (g.p) { phase += 2 * M_PI * mtof (g.p (j / SR)) / SR; for (int h = 0; h < 7; ++h) s += H[h] * std::sin ((h + 1) * phase); s = s * 0.45 + 0.02 * rnd(); }
            else s = rnd();
            x.push_back ((float) (env * s + 0.0005 * rnd()));
        }
    }
    return x;
}

struct Note { double start, end; int note, vel; };

static std::vector<Note> run (const std::vector<float>& x, NoteParams p, int blockSize = 256)
{
    PitchDetector det; NoteCore core;
    det.prepare (SR); det.configure (p.low, p.high);
    core.prepare (SR); core.setParams (p);
    std::vector<Note> out; int sent = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i % (size_t) blockSize == 0) core.setParams (p);   // as processBlock does per block
        float hz = 0;
        const bool frame = det.process (x[i], hz);
        core.process (x[i], frame, hz);
        const int n = core.getNote();
        if (n != sent)
        {
            if (sent > 0) out.back().end = i / SR;
            if (n > 0) out.push_back ({ i / SR, -1, n, core.getVelocity() });
            sent = n;
        }
    }
    if (sent > 0) out.back().end = -1;  // still held
    return out;
}

static std::string nn (int m)
{
    static const char* N[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return std::string (N[m % 12]) + std::to_string (m / 12 - 2);
}

int failures = 0;
static void check (const char* name, const std::vector<Seg>& segs, std::vector<int> expected, NoteParams p = {})
{
    auto notes = run (synth (segs), p);
    std::vector<int> got; bool held = false;
    for (auto& n : notes) { got.push_back (n.note); if (n.end < 0) held = true; }
    const bool ok = got == expected && ! held;
    if (! ok) ++failures;
    std::printf ("%s  %-34s", ok ? "PASS" : "FAIL", name);
    for (auto& n : notes) std::printf (" %s@%.3f", nn (n.note).c_str(), n.start);
    if (held) std::printf (" (STILL HELD)");
    std::printf ("\n");
}

int main()
{
    check ("Held note with vibrato", { rest (.25), { 1.6, vib (57, .45) }, rest (.4) }, { 57 });
    check ("Legato scale", { rest (.25), { .45, vib (57, .2) }, { .45, glide (57, 59, .03, .2) }, { .45, glide (59, 60, .03, .2) },
                             { .45, glide (60, 62, .03, .2) }, { .7, glide (62, 64, .03, .3) }, rest (.4) }, { 57, 59, 60, 62, 64 });
    { NoteParams p; p.startMs = 60;
      check ("Scoop into a note (Start 60 ms)", { rest (.25), { 1.2, glide (58, 60, .07, .25) }, rest (.4) }, { 60 }, p); }
    check ("Wide vibrato", { rest (.25), { 2, vib (60, .9) }, rest (.4) }, { 60 });
    check ("Octave leap", { rest (.25), { .6, vib (55, .2) }, { .8, glide (55, 67, .025, .3) }, rest (.4) }, { 55, 67 });
    check ("Repeated syllables, Release 80", { rest (.25), { .35, steady (60) }, rest (.06), { .35, steady (60) }, rest (.06), { .5, steady (60) }, rest (.4) }, { 60 });
    { NoteParams p; p.releaseMs = 20;
      check ("Repeated syllables, Release 20", { rest (.25), { .35, steady (60) }, rest (.06), { .35, steady (60) }, rest (.06), { .5, steady (60) }, rest (.4) }, { 60, 60, 60 }, p); }
    check ("Short melody", { rest (.25), { .3, steady (60) }, { .3, glide (60, 62, .03) }, { .3, glide (62, 64, .03) }, { .3, glide (64, 65, .03) },
                             { .8, glide (65, 67, .04, .35) }, rest (.12), { .3, steady (65) }, { .3, glide (65, 64, .03) }, { .3, glide (64, 62, .03) },
                             { 1, glide (62, 60, .04, .3) }, rest (.4) }, { 60, 62, 64, 65, 67, 65, 64, 62, 60 });
    check ("Breath and room noise", { rest (.25), { .8, nullptr, .04, true }, rest (.2), { .8, nullptr, .004, true }, rest (.3) }, {});
    { NoteParams p; p.low = 52;
      check ("Below Low limit", { rest (.25), { .8, steady (45) }, rest (.3) }, {}, p); }
    // block size must not change the result
    {
        auto x = synth ({ rest (.25), { .45, vib (57, .2) }, { .45, glide (57, 59, .03, .2) }, rest (.4) });
        auto a = run (x, {}, 64), b = run (x, {}, 1024);
        bool same = a.size() == b.size();
        for (size_t i = 0; same && i < a.size(); ++i) same = a[i].note == b[i].note && a[i].start == b[i].start;
        if (! same) ++failures;
        std::printf ("%s  Same notes at block size 64 and 1024\n", same ? "PASS" : "FAIL");
    }
    // 44.1 kHz detector sanity
    {
        PitchDetector det; det.prepare (44100); det.configure (40, 79);
        double ph = 0; float hz = 0, last = 0;
        for (int i = 0; i < 44100; ++i) { ph += 2 * M_PI * 220 / 44100; float v; if (det.process ((float) (0.3 * std::sin (ph)), v)) last = v; }
        hz = last;
        const bool ok = std::abs (hz - 220) < 1.5;
        if (! ok) ++failures;
        std::printf ("%s  44.1 kHz sine 220 Hz detected as %.2f Hz\n", ok ? "PASS" : "FAIL", hz);
    }
    std::printf (failures ? "\n%d FAILURE(S)\n" : "\nALL CHECKS PASSED\n", failures);
    return failures ? 1 : 0;
}
