#pragma once
// Vocal2MIDI note core: the same logic as vocal2midi_core.genexpr (the Max
// for Live device), run sample by sample on the audio thread.
//
// Per sample: level follower and gate, onset wait, pitch-frame history
// (median of 3, continuity check, snap on jumps), Speed smoothing, and the
// Start / Transition / Release state machine.

#include <algorithm>
#include <cmath>

namespace v2m
{

struct NoteParams
{
    float speed = 70.0f;      // 0..100 %
    float transition = 0.8f;  // 0.5..2 semitones
    float low = 40.0f;        // MIDI note
    float high = 79.0f;       // MIDI note
    float startMs = 30.0f;    // 0..150 ms
    float gateDb = -45.0f;    // dBFS
    float releaseMs = 80.0f;  // 0..500 ms
    bool active = true;
};

class NoteCore
{
public:
    enum Status { silent = 0, listening = 1, tracking = 2, holding = 3 };

    void prepare (double sampleRate) { sr = sampleRate; reset(); setParams (params); }

    void reset()
    {
        env = 0; holdc = 0; open = false; since = 0; waiting = false; prime = false;
        lastf = 0; m1 = m2 = m3 = 0; cont = 0; sm = 0;
        note = 0; vel = 0; ctime = 0; csum = 0; ptime = 0; psum = 0; lost = 0; gap = 0;
        lev = -180; valid = false;
    }

    /** Drops any held note at once (Panic, bypass). */
    void panic() { note = 0; ctime = 0; csum = 0; ptime = 0; psum = 0; lost = 0; }

    void setParams (const NoteParams& p)
    {
        params = p;
        const double speed = std::clamp ((double) p.speed, 0.0, 100.0) / 100.0;
        trans = std::clamp ((double) p.transition, 0.5, 2.0);
        lo = std::clamp ((double) p.low, 0.0, 127.0);
        hi = std::max (std::clamp ((double) p.high, 0.0, 127.0), lo + 1.0);
        startN = std::clamp ((double) p.startMs, 0.0, 500.0) * sr / 1000.0;
        relN = std::clamp ((double) p.releaseMs, 0.0, 2000.0) * sr / 1000.0;
        gapN = 5.0 * sr / 1000.0;
        const double tauMs = 1.0 + 149.0 * (1.0 - speed) * (1.0 - speed);
        coef = 1.0 - std::exp (-1000.0 / (tauMs * sr));
        relc = std::exp (-1000.0 / (3.0 * sr));
        holdN = sr / (440.0 * std::pow (2.0, (lo - 69.0) / 12.0));
        winN = std::clamp (std::pow (2.0, std::ceil (std::log2 (2.0 * holdN))), 512.0, 4096.0);
        gateDb = p.gateDb;
        active = p.active;
    }

    /** Advances one sample. hasFrame/hz: a new pitch estimate arrived at this sample. */
    void process (float x, bool hasFrame, float hz)
    {
        // level follower: peak hold for one period of Low, then 3 ms release
        const double amp = std::abs ((double) x);
        if (amp >= env) { env = amp; holdc = holdN; }
        else if (holdc > 0) holdc -= 1;
        else env *= relc;
        lev = 20.0 * std::log10 (env + 1e-9);

        // gate with 6 dB hysteresis; onset wait until the window is half full
        if (open) { if (lev < gateDb - 6.0) open = false; }
        else if (lev >= gateDb) { open = true; since = 0; waiting = true; }
        if (open)
        {
            since += 1;
            if (waiting && since >= winN * 0.5) { waiting = false; prime = true; }
        }

        // pitch frames
        if (hasFrame && hz > 0 && hz != lastf)
        {
            lastf = hz;
            const double m = 69.0 + 12.0 * std::log2 (hz / 440.0);
            if (prime)
            {
                m1 = m2 = m3 = m; sm = m; cont = 0; prime = false;
            }
            else
            {
                const double prev = med3 (m1, m2, m3);
                m3 = m2; m2 = m1; m1 = m;
                const double r = med3 (m1, m2, m3);
                if (std::abs (r - prev) < 1.0) cont = std::min (cont + 1, 1000);
                else { cont = 0; sm = r; }   // a jump: restart smoothing at the new pitch
            }
        }
        const double raw = med3 (m1, m2, m3);

        // Speed
        sm += (raw - sm) * coef;

        valid = open && ! waiting && ! prime && cont >= 2 && lastf > 0
                && raw >= lo - 0.5 && raw <= hi + 0.5 && active;
        const int newVel = (int) std::clamp (std::floor (40.0 + (lev - gateDb) * 2.5), 1.0, 127.0);

        if (! active)
        {
            note = 0; ctime = 0; csum = 0; ptime = 0; psum = 0; lost = 0;
        }
        else if (note <= 0)
        {
            if (gap > 0) gap -= 1;
            if (valid)
            {
                const double mean = ctime > 0 ? csum / ctime : sm;
                if (ctime <= 0 || std::abs (sm - mean) > tol) { csum = sm; ctime = 1; }
                else { csum += sm; ctime += 1; }
                // Note Start: stable for the Start time and no longer sliding
                if (ctime >= startN && gap <= 0 && std::abs (sm - csum / ctime) <= 0.3)
                {
                    note = (int) std::floor (csum / ctime + 0.5);
                    vel = newVel;
                    ctime = 0; csum = 0; ptime = 0; psum = 0; lost = 0;
                }
            }
            else { ctime = 0; csum = 0; }
        }
        else if (valid)
        {
            lost = 0;
            if (std::abs (sm - note) >= trans)
            {
                // Note Transition: far enough from the held note, and stable
                const double mean = ptime > 0 ? psum / ptime : sm;
                if (ptime <= 0 || std::abs (sm - mean) > tol) { psum = sm; ptime = 1; }
                else { psum += sm; ptime += 1; }
                const int target = (int) std::floor (psum / ptime + 0.5);
                if (ptime >= startN && target != note && target == (int) std::floor (sm + 0.5))
                {
                    note = target; vel = newVel; psum = 0; ptime = 0;
                }
            }
            else { psum = 0; ptime = 0; }
        }
        else
        {
            // Note Release: level or pitch lost; hold for the Release time
            psum = 0; ptime = 0;
            lost += 1;
            if (lost >= relN) { note = 0; lost = 0; ctime = 0; csum = 0; gap = gapN; }
        }
    }

    int getNote() const noexcept { return note; }          // 0 = no note
    int getVelocity() const noexcept { return vel; }
    int getStatus() const noexcept
    {
        if (note > 0) return lost > 0 ? holding : tracking;
        return open ? listening : silent;
    }
    float getPitch() const noexcept { return valid ? (float) sm : 0.0f; }
    float getLevelDb() const noexcept { return (float) lev; }
    float getCents() const noexcept { return (note > 0 && valid) ? (float) ((sm - note) * 100.0) : 0.0f; }

private:
    static double med3 (double a, double b, double c) { return std::max (std::min (a, b), std::min (std::max (a, b), c)); }

    static constexpr double tol = 0.6;
    double sr = 48000;
    NoteParams params;
    double trans = 0.8, lo = 40, hi = 79, startN = 0, relN = 0, gapN = 0, coef = 0, relc = 0,
           holdN = 0, winN = 2048, gateDb = -45;
    bool active = true;

    double env = 0, holdc = 0, since = 0, lastf = 0, m1 = 0, m2 = 0, m3 = 0, sm = 0, lev = -180;
    double ctime = 0, csum = 0, ptime = 0, psum = 0, lost = 0, gap = 0;
    bool open = false, waiting = false, prime = false, valid = false;
    int cont = 0, note = 0, vel = 0;
};

} // namespace v2m
