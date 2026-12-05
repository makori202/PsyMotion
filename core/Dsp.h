#pragma once
// Small DSP building blocks used by the engine.
#include "Types.h"
#include <vector>

namespace pm {

inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }

// Flush tiny values to zero (avoids denormal CPU spikes in feedback paths).
inline float undenorm (float v) { return std::fabs (v) < 1.0e-20f ? 0.0f : v; }

// One-pole smoother with a time constant in ms.
struct Smoother
{
    float y = 0.0f, a = 0.0f;
    void setTime (float ms, double sr)
    {
        ms = std::max (0.05f, ms);
        a = (float) std::exp (-1.0 / (0.001 * ms * sr));
    }
    void reset (float v) { y = v; }
    float process (float x) { y = x + a * (y - x); return y; }
};

// Cytomic / Simper trapezoidal state variable filter (stable under fast modulation).
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f, g = 0.0f;

    void reset() { ic1 = ic2 = 0.0f; }

    void set (float hz, float q, double sr)
    {
        hz = clampf (hz, 10.0f, (float) (sr * 0.49));
        g = (float) std::tan (3.14159265358979 * hz / sr);
        k = 1.0f / std::max (0.3f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    // returns low, band, high
    inline void tick (float v0, float& low, float& band, float& high)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = undenorm (2.0f * v1 - ic1);
        ic2 = undenorm (2.0f * v2 - ic2);
        low = v2; band = v1; high = v0 - k * v1 - v2;
    }

    // Resonance compensation: the resonant peak grows with Q, so the whole output is
    // turned down by 1/sqrt(Q) above Q = 1 (keeps level roughly steady when sweeping).
    inline float process (float x, FilterMode m)
    {
        float l, b, h;
        tick (x, l, b, h);
        const float comp = k < 1.0f ? std::sqrt (k) : 1.0f;   // k = 1/Q
        switch (m)
        {
            case FilterMode::LowPass:  return l * comp;
            case FilterMode::BandPass: return b * k;  // unity gain at centre
            case FilterMode::HighPass: return h * comp;
        }
        return l;
    }
};

// One-pole filter used inside the delay feedback loop.
struct OnePole
{
    float z = 0.0f, a = 0.0f;
    void setLowpass (float hz, double sr) { a = (float) std::exp (-2.0 * 3.14159265358979 * hz / sr); }
    float lp (float x) { z = undenorm (x + a * (z - x)); return z; }
    float hp (float x) { return x - lp (x); }
    void reset() { z = 0.0f; }
};

// Stereo ping-pong delay with a fractional, smoothed delay time.
class PingPongDelay
{
public:
    void prepare (double sampleRate, float maxSeconds)
    {
        sr = sampleRate;
        size = (int) (sampleRate * maxSeconds) + 4;
        bufL.assign ((size_t) size, 0.0f);
        bufR.assign ((size_t) size, 0.0f);
        write = 0;
        hpL.setLowpass (150.0f, sr); hpR.setLowpass (150.0f, sr);
        lpL.setLowpass (7000.0f, sr); lpR.setLowpass (7000.0f, sr);
        timeSmooth.setTime (80.0f, sr);
        timeSmooth.reset (0.0f);
        primed = false;
    }

    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset();
    }

    void setTimeSamples (float samples)
    {
        target = clampf (samples, 1.0f, (float) (size - 3));
        if (! primed) { timeSmooth.reset (target); primed = true; }
    }

    // in = mono send signal; out = stereo return
    inline void process (float inL, float inR, float feedback, float& outL, float& outR)
    {
        const float d = timeSmooth.process (target);
        const float rl = read (bufL, d);
        const float rr = read (bufR, d);
        // ping-pong: the left line feeds the right line and vice versa
        const float fb = clampf (feedback, 0.0f, 0.95f);
        const float toL = 0.5f * (inL + inR) + fb * lpR.lp (hpR.hp (rr));
        const float toR = fb * lpL.lp (hpL.hp (rl));
        bufL[(size_t) write] = undenorm (toL);
        bufR[(size_t) write] = undenorm (toR);
        if (++write >= size) write = 0;
        outL = rl; outR = rr;
    }

private:
    inline float read (const std::vector<float>& b, float d) const
    {
        float pos = (float) write - d;
        while (pos < 0.0f) pos += (float) size;
        const int i0 = (int) pos;
        const int i1 = (i0 + 1) % size;
        const float f = pos - (float) i0;
        return b[(size_t) i0] + (b[(size_t) i1] - b[(size_t) i0]) * f;
    }

    double sr = 44100.0;
    int size = 1, write = 0;
    std::vector<float> bufL, bufR;
    OnePole hpL, hpR, lpL, lpR;
    Smoother timeSmooth;
    float target = 1.0f;
    bool primed = false;
};

// Sample-rate and bit-depth reduction.
struct Crusher
{
    float holdL = 0.0f, holdR = 0.0f, counter = 0.0f;
    inline void process (float& l, float& r, float amount)
    {
        if (amount < 0.001f) { counter = 0.0f; return; }
        const float factor = 1.0f + amount * 31.0f;
        const float bits = 16.0f - amount * 12.0f;
        const float q = std::pow (2.0f, bits - 1.0f);
        counter += 1.0f;
        if (counter >= factor)
        {
            counter -= factor;
            holdL = std::round (l * q) / q;
            holdR = std::round (r * q) / q;
        }
        l = holdL; r = holdR;
    }
};

// Drive: tanh saturation with rough loudness compensation.
// Blends in from 0 dB so moving the amount never jumps.
inline float drive (float x, float db, float gain)
{
    if (db <= 0.01f) return x;
    const float w = clamp01 (db / 6.0f);
    return x + w * (std::tanh (gain * x) / std::sqrt (gain) - x);
}

// Transparent below the threshold, smooth soft clip above it (ceiling 1.0).
inline float safetyClip (float x)
{
    constexpr float t = 0.89f;  // about -1 dBFS
    const float a = std::fabs (x);
    if (a <= t) return x;
    const float y = t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t));
    return x < 0.0f ? -y : y;
}

} // namespace pm
