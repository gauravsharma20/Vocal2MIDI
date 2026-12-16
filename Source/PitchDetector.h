#pragma once
// Streaming YIN pitch detector for a monophonic voice.
// Decimates to about 12 kHz, analyses every 128 input samples over a window
// holding 2 periods of the Low note (512..4096 input samples, as the Max
// device sized fzero~), searching Low-2 .. High+2 semitones.
// All memory is allocated in prepare(); process() is real-time safe.

#include <algorithm>
#include <cmath>
#include <vector>

namespace v2m
{

class PitchDetector
{
public:
    static constexpr int hop = 128;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::lround (sr / 12000.0));
        srd = sr / decim;
        ring.assign (ringSize, 0.0f);
        win.assign (ringSize, 0.0f);
        diff.assign (ringSize + 2, 0.0f);
        pos = 0; acc = 0; accN = 0; hopCount = 0; filled = 0;
        configure (low, high);
    }

    void configure (float lowNote, float highNote)
    {
        low = lowNote; high = highNote;
        const double fLow = mtof (low);
        const double size = std::clamp (std::pow (2.0, std::ceil (std::log2 (2.0 * sr / fLow))), 512.0, 4096.0);
        W = std::min ((int) (size / decim), ringSize - 1);
        const double fmin = mtof (low - 2.0f), fmax = mtof (std::max (high, low + 1.0f) + 2.0f);
        tmin = std::max (2, (int) std::floor (srd / fmax));
        tmax = std::min ((int) std::ceil (srd / fmin), W - 16);
        tmin = std::min (tmin, tmax - 1);
    }

    /** Feeds one input sample. Returns true when a hop completes and a pitch was
        found (hz set); returns false otherwise, as fzero~ reports nothing in silence. */
    bool process (float x, float& hz)
    {
        acc += x;
        if (++accN == decim)
        {
            ring[(size_t) pos] = acc / (float) decim;
            pos = (pos + 1) % ringSize;
            acc = 0; accN = 0;
            filled = std::min (filled + 1, ringSize);
        }
        if (++hopCount < hop) return false;
        hopCount = 0;
        if (filled < W) return false;
        hz = analyse();
        return hz > 0;
    }

private:
    static double mtof (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

    float analyse()
    {
        float peak = 0;
        for (int i = 0; i < W; ++i)
        {
            const float v = ring[(size_t) ((pos - W + i + ringSize) % ringSize)];
            win[(size_t) i] = v;
            peak = std::max (peak, std::abs (v));
        }
        if (peak < 0.001f) return 0;

        const int L = W - tmax;
        double cum = 0;
        diff[0] = 1;
        for (int t = 1; t <= tmax + 1 && t < W; ++t)
        {
            double a = 0;
            for (int j = 0; j < L; ++j) { const double v = win[(size_t) j] - win[(size_t) (j + t)]; a += v * v; }
            cum += a;
            diff[(size_t) t] = cum > 0 ? (float) (a * t / cum) : 1.0f;
        }

        int best = -1;
        float bv = 1e9f;
        for (int t = tmin; t <= tmax; ++t)
        {
            if (diff[(size_t) t] < 0.15f)
            {
                while (t + 1 <= tmax && diff[(size_t) (t + 1)] < diff[(size_t) t]) ++t;
                best = t;
                break;
            }
            if (diff[(size_t) t] < bv) { bv = diff[(size_t) t]; best = t; }
        }
        if (best < 1) return 0;

        const double a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
        const double den = a - 2 * b + c;
        const double tau = best + ((den != 0 && best > tmin) ? 0.5 * (a - c) / den : 0.0);
        return (float) (srd / tau);
    }

    static constexpr int ringSize = 4096;
    double sr = 48000, srd = 12000;
    int decim = 4, W = 512, tmin = 2, tmax = 200;
    float low = 40, high = 79;
    std::vector<float> ring, win, diff;
    int pos = 0, accN = 0, hopCount = 0, filled = 0;
    float acc = 0;
};

} // namespace v2m
