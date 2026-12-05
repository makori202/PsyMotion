#pragma once
// The PsyMotion engine: 8 lanes locked to the song position, driving built-in
// effects and MIDI CC. No allocation in process().
#include "Generators.h"
#include "Dsp.h"
#include <atomic>
#include <mutex>

namespace pm {

struct CcEvent { int sampleOffset; int cc; int value; };

struct Transport
{
    bool playing = false;
    double ppq = 0.0;   // song position in quarter notes at the start of the block
    double bpm = 120.0;
};

// ---------- lane evaluation (shared by the audio engine and the MIDI export) ----------

// Which lane's shape/length is used by lane i (follow feature).
inline int sourceLane (const std::array<LaneConfig, kNumLanes>& cfg, int i)
{
    const int f = cfg[(size_t) i].follow;
    return (f >= 0 && f < kNumLanes && f != i) ? f : i;
}

inline float laneLengthBeats (const LaneConfig& c) { return 4.0f * kLengthBars[(size_t) clampf ((float) c.lengthIdx, 0.0f, 8.0f)]; }

// Normalized output (0..1) of lane i at song position `beat` (quarter notes).
inline float evalLane (const std::array<LaneConfig, kNumLanes>& cfg,
                       const std::array<const Shape*, kNumLanes>& shapes,
                       const GlobalConfig& g, int i, double beat)
{
    const LaneConfig& c = cfg[(size_t) i];
    const int src = sourceLane (cfg, i);
    const Shape& shape = *shapes[(size_t) src];
    const double len = (double) laneLengthBeats (cfg[(size_t) src]);

    const double pos = beat / len + (double) c.phase;
    const double repD = std::floor (pos);
    const int64_t rep = (int64_t) repD;
    const float x = (float) (pos - repD);

    float v = shape.eval (x);

    if (c.evolve > 0.0f)
    {
        const double seg = (pos) * 8.0;
        const double segF = std::floor (seg);
        const int64_t idx = (int64_t) segF;
        float t = (float) (seg - segF);
        t = t * t * (3.0f - 2.0f * t);
        const float n0 = hash01 ((uint32_t) (idx & 0xFFFFFFFF), (uint32_t) i + 17u);
        const float n1 = hash01 ((uint32_t) ((idx + 1) & 0xFFFFFFFF), (uint32_t) i + 17u);
        v += c.evolve * 0.8f * ((n0 + (n1 - n0) * t) - 0.5f);
    }

    if (c.invert) v = 1.0f - v;

    if (c.fillEvery > 0 && c.fillType != FillType::Off)
    {
        const int64_t every = c.fillEvery;
        const int64_t m = ((rep % every) + every) % every;
        const float f = clampf (c.fillFrac, 0.01f, 1.0f);
        const float start = 1.0f - f;
        if (m == every - 1 && x >= start)
        {
            const float t = (x - start) / f;
            const float localBeats = (x - start) * (float) len;
            switch (c.fillType)
            {
                case FillType::Stutter: if (std::fmod (localBeats / 0.125f, 1.0f) >= 0.5f) v = 0.0f; break;
                case FillType::Drop:    v = 0.0f; break;
                case FillType::Rise:    v = t; break;
                case FillType::Reverse: v = shape.eval (start + (1.0f - t) * f); if (c.invert) v = 1.0f - v; break;
                case FillType::Hold:    v = shape.eval (start); if (c.invert) v = 1.0f - v; break;
                case FillType::Random:  v = hash01 ((uint32_t) (rep & 0xFFFFFFFF), (uint32_t) (localBeats / 0.25f) + 101u); break;
                case FillType::On:      v = 1.0f; break;
                default: break;
            }
        }
    }

    v = clamp01 (v);
    float o = c.minV + (c.maxV - c.minV) * v;
    if (c.target != Target::None)
    {
        const float n = neutralFor (c.target, g.filterMode);
        o = n + (o - n) * g.intensity;
    }
    return clamp01 (o);
}

// ---------- engine ----------

class Engine
{
public:
    static constexpr int kCtrl = 16;          // control-rate interval in samples
    static constexpr int kMaxCc = 2048;

    Engine()
    {
        for (int i = 0; i < kNumLanes; ++i) { active[(size_t) i].setFlat (1.0f); pending[(size_t) i].setFlat (1.0f); }
    }

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate;
        delay.prepare (sr, 4.0f);
        for (auto& s : laneSmooth) s.reset (0.0f);
        filterL.reset(); filterR.reset(); sideHp.reset();
        resetSmoothers = true;
        ctrlCounter = 0;
        ccMinGap = (int) (0.0025 * sr);
    }

    void reset()
    {
        delay.reset(); filterL.reset(); filterR.reset(); sideHp.reset();
        resetSmoothers = true;
    }

    // ---- called from the message thread ----
    void setLaneShape (int lane, const Shape& s)
    {
        if (lane < 0 || lane >= kNumLanes) return;
        std::lock_guard<std::mutex> lock (shapeMutex);
        pending[(size_t) lane] = s;
        dirty[(size_t) lane].store (true);
    }

    // ---- called from the audio thread (before process) ----
    void setLaneConfig (int lane, const LaneConfig& c) { cfg[(size_t) lane] = c; }
    void setGlobal (const GlobalConfig& g) { glob = g; }
    const std::array<LaneConfig, kNumLanes>& configs() const { return cfg; }

    // Process a stereo block in place.
    void process (float* L, float* R, int n, const Transport& tIn)
    {
        pullShapes();
        numCc = 0;

        Transport t = tIn;
        if (! t.playing)
        {
            if (glob.freeRun) t.ppq = freePpq;
            else t.ppq = lastPpq;
        }
        const bool frozen = ! tIn.playing && ! glob.freeRun;
        const double beatsPerSample = frozen ? 0.0 : (t.bpm > 1.0 ? t.bpm : 120.0) / 60.0 / sr;

        // which targets are active
        bool any[(int) Target::Count] = {};
        for (int i = 0; i < kNumLanes; ++i)
            if (cfg[(size_t) i].enabled) any[(int) cfg[(size_t) i].target] = true;

        bool anyLane = false;
        for (int i = 0; i < kNumLanes; ++i) anyLane |= cfg[(size_t) i].enabled;
        const bool useFilter = any[(int) Target::Cutoff] || any[(int) Target::Resonance];
        const bool useWidth = any[(int) Target::Width] || glob.subMono;

        for (int i = 0; i < kNumLanes; ++i) laneSmooth[(size_t) i].setTime (std::max (0.3f, cfg[(size_t) i].smoothMs), sr);

        const float outGain = dbToGain (glob.outputDb);
        const float delaySamples = kDelayBeats[(size_t) clampf ((float) glob.delayIdx, 0.0f, 7.0f)] * (float) (60.0 / (t.bpm > 1.0 ? t.bpm : 120.0) * sr);
        delay.setTimeSamples (delaySamples);
        if (useWidth && glob.subMono) sideHp.set (glob.subMonoHz, 0.7071f, sr);

        std::array<const Shape*, kNumLanes> shp;
        for (int i = 0; i < kNumLanes; ++i) shp[(size_t) i] = &active[(size_t) i];

        float laneTarget[kNumLanes] = {};

        for (int s = 0; s < n; ++s)
        {
            const double beat = t.ppq + (double) s * beatsPerSample;

            const bool tick = (ctrlCounter++ % kCtrl) == 0;
            if (tick || s == 0)
            {
                for (int i = 0; i < kNumLanes; ++i)
                {
                    const LaneConfig& c = cfg[(size_t) i];
                    if (! c.enabled) continue;
                    if (! tick && ! resetSmoothers) { laneTarget[i] = heldTarget[(size_t) i]; continue; }
                    laneTarget[i] = evalLane (cfg, shp, glob, i, beat);
                    heldTarget[(size_t) i] = laneTarget[i];
                    if (resetSmoothers) laneSmooth[(size_t) i].reset (laneTarget[i]);

                    if (c.cc > 0 && c.cc < 120)
                    {
                        const int v7 = (int) std::lround (laneTarget[i] * 127.0f);
                        ccSince[(size_t) i] += kCtrl;   // approximate: one control period
                        if (v7 != lastCc[(size_t) i] && ccSince[(size_t) i] >= ccMinGap && numCc < kMaxCc)
                        {
                            ccEvents[(size_t) numCc++] = { s, c.cc, v7 };
                            lastCc[(size_t) i] = v7;
                            ccSince[(size_t) i] = 0;
                        }
                    }
                }
                resetSmoothers = false;
                if (s == 0)
                    for (int i = 0; i < kNumLanes; ++i)
                    {
                        uiValue[(size_t) i].store (laneTarget[i]);
                        const int src = sourceLane (cfg, i);
                        const double pos = beat / (double) laneLengthBeats (cfg[(size_t) src]) + (double) cfg[(size_t) i].phase;
                        uiPos[(size_t) i].store ((float) (pos - std::floor (pos)));
                    }
            }

            // smoothed lane values -> per-target values
            float vol = 1.0f;
            float sum[(int) Target::Count] = {};
            for (int i = 0; i < kNumLanes; ++i)
            {
                const LaneConfig& c = cfg[(size_t) i];
                if (! c.enabled) continue;
                const float v = laneSmooth[(size_t) i].process (laneTarget[i]);
                if (c.target == Target::Volume) vol *= v;
                else if (c.target != Target::None) sum[(int) c.target] += v - neutralFor (c.target, glob.filterMode);
            }
            auto val = [&] (Target tg, float base) { return clamp01 (base + sum[(int) tg]); };

            const float dryL = L[s], dryR = R[s];
            float l = dryL, r = dryR;

            if (any[(int) Target::Drive])
            {
                const float db = driveDb (val (Target::Drive, 0.0f));
                const float gn = dbToGain (db);
                l = drive (l, db, gn); r = drive (r, db, gn);
            }
            if (any[(int) Target::Crush]) crusher.process (l, r, val (Target::Crush, 0.0f));

            if (useFilter)
            {
                const float cut = any[(int) Target::Cutoff] ? val (Target::Cutoff, neutralFor (Target::Cutoff, glob.filterMode)) : glob.baseCutoff;
                const float res = any[(int) Target::Resonance] ? val (Target::Resonance, glob.baseReso) : glob.baseReso;
                if ((s & 1) == 0)
                {
                    filterL.set (cutoffHz (cut), resoQ (res), sr);
                    filterR.a1 = filterL.a1; filterR.a2 = filterL.a2; filterR.a3 = filterL.a3; filterR.k = filterL.k; filterR.g = filterL.g;
                }
                l = filterL.process (l, glob.filterMode);
                r = filterR.process (r, glob.filterMode);
            }

            const float send = any[(int) Target::DelaySend] ? val (Target::DelaySend, 0.0f) : 0.0f;
            float dl, dr;
            delay.process (l * send, r * send, glob.delayFeedback, dl, dr);

            l *= vol; r *= vol;

            if (any[(int) Target::Pan])
            {
                const float p = panPos (val (Target::Pan, 0.5f));
                const float gl = std::cos (std::max (0.0f, p) * 1.5707963f);
                const float gr = std::cos (std::max (0.0f, -p) * 1.5707963f);
                l *= gl; r *= gr;
            }

            l += dl * glob.delayMix;
            r += dr * glob.delayMix;

            if (useWidth)
            {
                const float w = any[(int) Target::Width] ? widthAmount (val (Target::Width, 0.5f)) : 1.0f;
                const float m = 0.5f * (l + r);
                float sd = 0.5f * (l - r);
                if (glob.subMono)
                {
                    float lo, bp, hi;
                    sideHp.tick (sd, lo, bp, hi);
                    sd = hi * w;
                }
                else sd *= w;
                l = m + sd; r = m - sd;
            }

            const float mx = clamp01 (glob.mix);
            float oL = (dryL + (l - dryL) * mx) * outGain;
            float oR = (dryR + (r - dryR) * mx) * outGain;
            if (glob.safetyClip && anyLane) { oL = safetyClip (oL); oR = safetyClip (oR); }
            L[s] = oL; R[s] = oR;
        }

        const double endPpq = t.ppq + (double) n * beatsPerSample;
        lastPpq = endPpq;
        freePpq = endPpq;
        uiBeat.store (endPpq);
    }

    int getNumCc() const { return numCc; }
    const CcEvent& getCc (int i) const { return ccEvents[(size_t) i]; }

    // UI feedback
    std::array<std::atomic<float>, kNumLanes> uiValue {};
    std::array<std::atomic<float>, kNumLanes> uiPos {};
    std::atomic<double> uiBeat { 0.0 };

private:
    void pullShapes()
    {
        bool anyDirty = false;
        for (auto& d : dirty) anyDirty |= d.load();
        if (! anyDirty) return;
        std::unique_lock<std::mutex> lock (shapeMutex, std::try_to_lock);
        if (! lock.owns_lock()) return;   // try again next block, never wait on the audio thread
        for (int i = 0; i < kNumLanes; ++i)
            if (dirty[(size_t) i].exchange (false)) active[(size_t) i] = pending[(size_t) i];
    }

    double sr = 44100.0;
    std::array<LaneConfig, kNumLanes> cfg {};
    GlobalConfig glob;
    std::array<Shape, kNumLanes> active, pending;
    std::array<std::atomic<bool>, kNumLanes> dirty {};
    std::mutex shapeMutex;

    std::array<Smoother, kNumLanes> laneSmooth {};
    bool resetSmoothers = true;
    Svf filterL, filterR, sideHp;
    PingPongDelay delay;
    Crusher crusher;

    double lastPpq = 0.0, freePpq = 0.0;

    std::array<CcEvent, kMaxCc> ccEvents {};
    int numCc = 0;
    std::array<int, kNumLanes> lastCc { -1, -1, -1, -1, -1, -1, -1, -1 };
    std::array<int, kNumLanes> ccSince {};
    int ccMinGap = 110;
    uint64_t ctrlCounter = 0;
    std::array<float, kNumLanes> heldTarget {};
};

} // namespace pm
