// Unit tests for the PsyMotion core. Build: g++ -std=c++17 -O2 -I../core test_core.cpp -o test_core
#include "Kits.h"
#include "MidiExport.h"
#include <cstdio>
#include <chrono>
#include <random>
#include <string>

using namespace pm;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, msg) do { if (cond) ++g_pass; else { ++g_fail; std::printf ("FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)

static std::array<const Shape*, kNumLanes> ptrs (const std::array<Shape, kNumLanes>& s)
{
    std::array<const Shape*, kNumLanes> p;
    for (int i = 0; i < kNumLanes; ++i) p[(size_t) i] = &s[(size_t) i];
    return p;
}

static void testShape()
{
    Shape s; s.clear();
    s.add ({ 0.0f, 0.0f, 0.0f, false });
    s.add ({ 0.5f, 1.0f, 0.0f, false });
    s.normalise();
    CHECK (std::fabs (s.eval (0.25f) - 0.5f) < 1e-5f, "linear rise mid value");
    CHECK (std::fabs (s.eval (0.75f) - 0.5f) < 1e-5f, "wrap segment back to first point");
    CHECK (std::fabs (s.eval (1.25f) - 0.5f) < 1e-5f, "x wraps beyond 1");

    Shape st; st.clear();
    st.add ({ 0.0f, 0.2f, 0.0f, true });
    st.add ({ 0.5f, 0.9f, 0.0f, true });
    st.normalise();
    CHECK (std::fabs (st.eval (0.49f) - 0.2f) < 1e-6f, "step holds value");
    CHECK (std::fabs (st.eval (0.51f) - 0.9f) < 1e-6f, "step jumps at point");

    CHECK (bend (0.5f, 0.0f) == 0.5f, "bend 0 is linear");
    CHECK (bend (0.5f, 1.0f) < 0.1f, "bend +1 starts slow");
    CHECK (bend (0.5f, -1.0f) > 0.8f, "bend -1 starts fast");

    Shape one; one.setFlat (0.7f);
    CHECK (std::fabs (one.eval (0.3f) - 0.7f) < 1e-6f, "flat shape");
}

static void testGenerators()
{
    int checked = 0;
    for (int g = 0; g < (int) GenType::Count; ++g)
        for (int li = 0; li < 9; ++li)
            for (float d : { 0.0f, 0.5f, 1.0f })
            {
                GenParams p; p.type = (GenType) g; p.density = d; p.variation = 1.0f - d; p.seed = 1234;
                p.rate = (g <= (int) GenType::Square) ? 4.0f : 16.0f;
                Shape a, b;
                generate (p, kLengthBars[(size_t) li], a);
                generate (p, kLengthBars[(size_t) li], b);
                bool ok = a.size() >= 1 && a.size() <= kMaxPoints;
                bool same = a.size() == b.size();
                bool sorted = true, inRange = true;
                for (int i = 0; i < a.size(); ++i)
                {
                    if (a[i].y < 0.0f || a[i].y > 1.0f || a[i].x < 0.0f || a[i].x >= 1.0f) inRange = false;
                    if (i > 0 && a[i].x < a[i - 1].x) sorted = false;
                    if (same && (a[i].x != b[i].x || a[i].y != b[i].y)) same = false;
                }
                // eval over the whole cycle stays in range
                for (int k = 0; k < 997; ++k) { const float v = a.eval ((float) k / 997.0f); if (! (v >= 0.0f && v <= 1.0f)) inRange = false; }
                char msg[160];
                std::snprintf (msg, sizeof msg, "generator %s len %s dens %.1f valid", genName ((GenType) g), lengthName (li), d);
                CHECK (ok && sorted && inRange, msg);
                std::snprintf (msg, sizeof msg, "generator %s deterministic", genName ((GenType) g));
                CHECK (same, msg);
                ++checked;
            }
    std::printf ("  generators checked: %d combinations\n", checked);

    // different seeds give different random patterns
    for (GenType g : { GenType::SampleHold, GenType::Chaos, GenType::Glitch, GenType::Acid, GenType::Gate })
    {
        GenParams p; p.type = g; p.rate = 16; p.seed = 1; Shape a, b;
        generate (p, 1.0f, a); p.seed = 2; generate (p, 1.0f, b);
        float diff = 0; for (int k = 0; k < 256; ++k) diff += std::fabs (a.eval (k / 256.0f) - b.eval (k / 256.0f));
        CHECK (diff > 1.0f, (std::string ("new seed changes ") + genName (g)).c_str());
    }

    // gate is only 0 or 1
    { GenParams p; p.type = GenType::Gate; p.rate = 16; Shape s; generate (p, 2.0f, s);
      bool bin = true; for (int k = 0; k < 2000; ++k) { float v = s.eval (k / 2000.0f); if (v != 0.0f && v != 1.0f) bin = false; }
      CHECK (bin, "trance gate is binary"); }

    // euclid hit count
    for (int n : { 8, 16, 13 })
        for (int k = 1; k <= n; ++k)
        { std::vector<bool> h; detail::euclid (k, n, 3, h); int c = 0; for (bool x : h) c += x; CHECK (c == k, "euclid hit count"); }

    // build ramp rises
    { GenParams p; p.type = GenType::Build; p.density = 0.0f; p.variation = 0.5f; Shape s; generate (p, 16.0f, s);
      CHECK (s.eval (0.0f) < 0.05f && s.eval (0.5f) > 0.4f && s.eval (0.5f) < 0.6f && s.eval (0.99f) > 0.95f, "build ramp 0->1"); }

    // mutate keeps range
    { GenParams p; p.type = GenType::Gate; Shape s; generate (p, 1.0f, s); mutate (s, 1.0f, 5);
      bool r = true; for (int i = 0; i < s.size(); ++i) if (s[i].y < 0 || s[i].y > 1) r = false; CHECK (r, "mutate keeps 0..1"); }
}

static void testEvalLane()
{
    std::array<LaneConfig, kNumLanes> cfg {};
    std::array<Shape, kNumLanes> shapes {};
    GlobalConfig g;
    GenParams saw; saw.type = GenType::SawUp; saw.rate = 1; saw.variation = 0.5f;
    generate (saw, 1.0f, shapes[0]);
    cfg[0].enabled = true; cfg[0].target = Target::None; cfg[0].lengthIdx = 2; // 1 bar = 4 beats
    auto P = ptrs (shapes);
    CHECK (evalLane (cfg, P, g, 0, 0.0) < 0.02f, "saw at bar start ~0");
    CHECK (std::fabs (evalLane (cfg, P, g, 0, 2.0) - 0.505f) < 0.02f, "saw at half bar ~0.5");
    CHECK (std::fabs (evalLane (cfg, P, g, 0, 6.0) - 0.505f) < 0.02f, "saw repeats every bar");
    CHECK (std::fabs (evalLane (cfg, P, g, 0, -2.0) - 0.505f) < 0.02f, "negative song position (pre-roll)");

    cfg[0].phase = 0.5f;
    CHECK (evalLane (cfg, P, g, 0, 0.0) > 0.48f, "phase offset");
    cfg[0].phase = 0.0f;

    cfg[0].lengthIdx = 3; // 2 bars
    CHECK (std::fabs (evalLane (cfg, P, g, 0, 4.0) - 0.505f) < 0.02f, "2-bar lane at bar 2 is half way");

    // follow uses the source lane's shape and length
    cfg[1].enabled = true; cfg[1].follow = 0; cfg[1].lengthIdx = 2; cfg[1].target = Target::None;
    shapes[1].setFlat (0.0f);
    CHECK (std::fabs (evalLane (cfg, P, g, 1, 4.0) - evalLane (cfg, P, g, 0, 4.0)) < 1e-6f, "follow copies source");
    cfg[1].invert = true;
    CHECK (std::fabs (evalLane (cfg, P, g, 1, 4.0) - (1.0f - evalLane (cfg, P, g, 0, 4.0))) < 1e-5f, "follow + invert");

    // fills
    cfg[0].lengthIdx = 2; shapes[0].setFlat (1.0f);
    cfg[0].fillEvery = 2; cfg[0].fillType = FillType::Drop; cfg[0].fillFrac = 0.25f;
    CHECK (evalLane (cfg, P, g, 0, 3.5) > 0.99f, "no fill on bar 1");
    CHECK (evalLane (cfg, P, g, 0, 7.5) < 0.01f, "drop fill on last beat of bar 2");
    CHECK (evalLane (cfg, P, g, 0, 6.5) > 0.99f, "fill only in last quarter");
    cfg[0].fillType = FillType::Stutter;
    CHECK (evalLane (cfg, P, g, 0, 7.0 + 0.03) > 0.99f && evalLane (cfg, P, g, 0, 7.0 + 0.09) < 0.01f, "stutter chops 1/32");
    cfg[0].fillType = FillType::Off;

    // min/max and intensity toward neutral
    cfg[0].target = Target::Volume; cfg[0].minV = 0.2f; cfg[0].maxV = 0.6f; shapes[0].setFlat (0.0f);
    CHECK (std::fabs (evalLane (cfg, P, g, 0, 1.0) - 0.2f) < 1e-5f, "min mapping");
    g.intensity = 0.0f;
    CHECK (std::fabs (evalLane (cfg, P, g, 0, 1.0) - 1.0f) < 1e-5f, "intensity 0 = neutral (volume 1)");
    g.intensity = 0.5f;
    CHECK (std::fabs (evalLane (cfg, P, g, 0, 1.0) - 0.6f) < 1e-5f, "intensity 0.5 halfway");

    // evolve: stays in range, differs between repeats, but is continuous
    g.intensity = 1.0f; cfg[0].target = Target::None; cfg[0].minV = 0; cfg[0].maxV = 1; shapes[0].setFlat (0.5f); cfg[0].evolve = 1.0f;
    float a = evalLane (cfg, P, g, 0, 0.5), b = evalLane (cfg, P, g, 0, 4.5);
    CHECK (std::fabs (a - b) > 1e-4f, "evolve differs per repeat");
    float maxJump = 0, prev = evalLane (cfg, P, g, 0, 0.0);
    for (int k = 1; k < 4000; ++k) { float v = evalLane (cfg, P, g, 0, k * 0.004); maxJump = std::max (maxJump, std::fabs (v - prev)); prev = v; }
    CHECK (maxJump < 0.05f, "evolve has no jumps");
}

// --- audio helpers ---
struct Buf { std::vector<float> l, r; };
static Buf noise (int n, uint32_t seed = 7, float amp = 0.3f)
{
    std::mt19937 rng (seed); std::uniform_real_distribution<float> d (-amp, amp);
    Buf b; b.l.resize ((size_t) n); b.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) { b.l[(size_t) i] = d (rng); b.r[(size_t) i] = d (rng); }
    return b;
}
static Buf sine (int n, float hz, double sr, float amp = 0.5f)
{
    Buf b; b.l.resize ((size_t) n); b.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) b.l[(size_t) i] = b.r[(size_t) i] = amp * (float) std::sin (2 * 3.14159265358979 * hz * i / sr);
    return b;
}

static void run (Engine& e, Buf& b, double sr, double bpm, int block, bool playing = true, double startPpq = 0.0)
{
    const int n = (int) b.l.size();
    double ppq = startPpq;
    for (int s = 0; s < n; s += block)
    {
        const int len = std::min (block, n - s);
        Transport t; t.playing = playing; t.bpm = bpm; t.ppq = ppq;
        e.process (b.l.data() + s, b.r.data() + s, len, t);
        ppq += len * bpm / 60.0 / sr;
    }
}

static void loadKit (Engine& e, const Kit& k)
{
    for (int i = 0; i < kNumLanes; ++i) { e.setLaneConfig (i, k.lanes[(size_t) i]); e.setLaneShape (i, k.shapes[(size_t) i]); }
    e.setGlobal (k.global);
}

static float rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return (float) std::sqrt (s / std::max<size_t> (1, b - a));
}

static float bandEnergyDb (const std::vector<float>& x, double sr, float lo, float hi)
{
    // crude DFT over a 4096 window in the middle of the signal
    const int N = 4096; const size_t off = x.size() / 2;
    double e = 0;
    for (int k = (int) (lo * N / sr); k <= (int) (hi * N / sr); k += 3)
    {
        double re = 0, im = 0;
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * i / (N - 1));
            re += w * x[off + (size_t) i] * std::cos (2 * 3.14159265358979 * k * i / N);
            im -= w * x[off + (size_t) i] * std::sin (2 * 3.14159265358979 * k * i / N);
        }
        e += re * re + im * im;
    }
    return (float) (10.0 * std::log10 (e + 1e-20));
}

static void testEngineBypass()
{
    const double sr = 48000;
    Engine e; e.prepare (sr, 512);
    for (int i = 0; i < kNumLanes; ++i) { LaneConfig c; e.setLaneConfig (i, c); }
    GlobalConfig g; e.setGlobal (g);
    Buf in = noise (48000), b = in;
    run (e, b, sr, 145, 512);
    bool exact = true;
    for (size_t i = 0; i < b.l.size(); ++i) if (b.l[i] != in.l[i] || b.r[i] != in.r[i]) { exact = false; break; }
    CHECK (exact, "no lanes enabled = bit-exact pass-through");
}

static void testGateRhythm()
{
    const double sr = 48000, bpm = 145;
    Engine e; e.prepare (sr, 256);
    LaneConfig c; c.enabled = true; c.target = Target::Volume; c.minV = 0.0f; c.maxV = 1.0f; c.lengthIdx = 2; c.smoothMs = 1.0f;
    c.gen.type = GenType::Gate; c.gen.rate = 16; c.gen.variation = 1.0f; c.gen.seed = 3;
    Shape s; generate (c.gen, 1.0f, s);
    e.setLaneConfig (0, c); e.setLaneShape (0, s);
    for (int i = 1; i < kNumLanes; ++i) e.setLaneConfig (i, LaneConfig {});
    e.setGlobal (GlobalConfig {});
    const int n = (int) (sr * 60.0 / bpm * 4); // one bar
    Buf b = sine (n, 330.0f, sr);
    run (e, b, sr, bpm, 256);
    const double stepSamples = sr * 60.0 / bpm / 4.0;
    int agree = 0;
    for (int k = 0; k < 16; ++k)
    {
        const float expected = s.eval ((k + 0.5f) / 16.0f);
        const size_t a = (size_t) (k * stepSamples + stepSamples * 0.3), z = (size_t) (k * stepSamples + stepSamples * 0.7);
        const float r = rms (b.l, a, z);
        const bool open = r > 0.2f;   // sine rms 0.35 when open
        if (open == (expected > 0.5f)) ++agree;
    }
    CHECK (agree == 16, "gate opens/closes exactly on the 16th grid");
    // click check: smoothing keeps sample-to-sample jumps small
    float maxd = 0; for (size_t i = 1; i < b.l.size(); ++i) maxd = std::max (maxd, std::fabs (b.l[i] - b.l[i - 1]));
    CHECK (maxd < 0.05f, "gate edges are smoothed (no clicks)");
    std::printf ("  gate: max sample jump %.4f (sine alone ~0.022)\n", maxd);
}

static void testFilter()
{
    const double sr = 48000;
    Engine e; e.prepare (sr, 512);
    LaneConfig c; c.enabled = true; c.target = Target::Cutoff; c.minV = 0.3f; c.maxV = 0.3f; c.lengthIdx = 2;
    Shape s; s.setFlat (1.0f);
    e.setLaneConfig (0, c); e.setLaneShape (0, s);
    for (int i = 1; i < kNumLanes; ++i) e.setLaneConfig (i, LaneConfig {});
    GlobalConfig g; g.baseReso = 0.0f; e.setGlobal (g);
    Buf in = noise (48000), b = in;
    run (e, b, sr, 145, 512);
    const float hiIn = bandEnergyDb (in.l, sr, 4000, 8000), hiOut = bandEnergyDb (b.l, sr, 4000, 8000);
    const float loIn = bandEnergyDb (in.l, sr, 40, 100), loOut = bandEnergyDb (b.l, sr, 40, 100);
    std::printf ("  LP at %.0f Hz: 4-8 kHz change %.1f dB, 40-100 Hz change %.1f dB\n", cutoffHz (0.3f), hiOut - hiIn, loOut - loIn);
    CHECK (hiOut - hiIn < -40.0f, "low-pass removes highs");
    CHECK (std::fabs (loOut - loIn) < 3.0f, "low-pass keeps lows");
}

static void testStabilityAllKits()
{
    int combos = 0; bool allOk = true; float worstPeak = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int ch = 0; ch < (int) Channel::Count; ++ch)
            for (int st = 0; st < (int) Style::Count; ++st)
            {
                Kit k; makeKit ((Channel) ch, (Style) st, 99, k);
                for (auto& l : k.lanes) l.enabled = true;    // worst case: everything on, even default-off lanes
                Engine e; e.prepare (sr, 1024); loadKit (e, k);
                Buf b = noise ((int) (sr * 4), 11, 0.9f);
                run (e, b, sr, 150, 333);
                float peak = 0; bool finite = true;
                for (size_t i = 0; i < b.l.size(); ++i)
                {
                    if (! std::isfinite (b.l[i]) || ! std::isfinite (b.r[i])) finite = false;
                    peak = std::max (peak, std::max (std::fabs (b.l[i]), std::fabs (b.r[i])));
                }
                worstPeak = std::max (worstPeak, peak);
                if (! finite || peak > 8.0f) { allOk = false; std::printf ("  unstable: %s %s sr %.0f peak %.2f\n", channelName ((Channel) ch), styleName ((Style) st), sr, peak); }
                ++combos;
            }
    std::printf ("  kits x styles x sample rates: %d runs, worst peak %.2f (input peak 0.9)\n", combos, worstPeak);
    CHECK (allOk, "all kits stable, finite, bounded");
}

static void testBlockSizeIndependence()
{
    const double sr = 48000;
    Kit k; makeKit (Channel::Acid, Style::Goa, 5, k);
    Buf in = noise (48000 * 2), a = in, b = in;
    Engine e1; e1.prepare (sr, 64); loadKit (e1, k); run (e1, a, sr, 145, 64);
    Engine e2; e2.prepare (sr, 1000); loadKit (e2, k); run (e2, b, sr, 145, 1000);
    float maxd = 0; for (size_t i = 0; i < a.l.size(); ++i) maxd = std::max (maxd, std::fabs (a.l[i] - b.l[i]));
    std::printf ("  block 64 vs 1000: max difference %.2e\n", maxd);
    CHECK (maxd < 1e-3f, "output does not depend on host buffer size");
}

static void testCc()
{
    const double sr = 48000;
    Kit k; makeKit (Channel::Lead, Style::FullOn, 1, k);
    Engine e; e.prepare (sr, 512); loadKit (e, k);
    Buf b = noise (512);
    int total = 0; bool ok = true; int lastOff[128]; for (int& x : lastOff) x = -100000;
    double ppq = 0; int abs = 0;
    for (int blk = 0; blk < 400; ++blk)
    {
        Buf x = b; Transport t; t.playing = true; t.bpm = 145; t.ppq = ppq;
        e.process (x.l.data(), x.r.data(), 512, t);
        for (int i = 0; i < e.getNumCc(); ++i)
        {
            const auto& ev = e.getCc (i);
            if (ev.value < 0 || ev.value > 127 || ev.sampleOffset < 0 || ev.sampleOffset >= 512) ok = false;
            const int at = abs + ev.sampleOffset;
            if (at - lastOff[ev.cc] < 100) ok = false;
            lastOff[ev.cc] = at;
            ++total;
        }
        ppq += 512 * 145 / 60.0 / sr; abs += 512;
    }
    std::printf ("  CC events in %.1f s: %d (lanes 7+8 -> CC21/22)\n", 400 * 512 / sr, total);
    CHECK (total > 100, "CC events are produced");
    CHECK (ok, "CC values/offsets valid and throttled");
}

static void testDelay()
{
    const double sr = 48000, bpm = 120;
    Engine e; e.prepare (sr, 512);
    LaneConfig c; c.enabled = true; c.target = Target::DelaySend; c.minV = 1; c.maxV = 1; c.smoothMs = 0.3f;
    Shape s; s.setFlat (1.0f);
    e.setLaneConfig (0, c); e.setLaneShape (0, s);
    for (int i = 1; i < kNumLanes; ++i) e.setLaneConfig (i, LaneConfig {});
    GlobalConfig g; g.delayIdx = 2; g.delayFeedback = 0.5f; e.setGlobal (g);   // 3/16 at 120 bpm = 0.375 s
    Buf b; b.l.assign (48000, 0.0f); b.r.assign (48000, 0.0f); b.l[100] = 1.0f; b.r[100] = 1.0f;
    run (e, b, sr, bpm, 512);
    size_t pl = 0, pr = 0; float ml = 0, mr = 0;
    for (size_t i = 200; i < b.l.size(); ++i) { if (std::fabs (b.l[i]) > ml) { ml = std::fabs (b.l[i]); pl = i; } }
    for (size_t i = 200; i < b.r.size(); ++i) { if (std::fabs (b.r[i]) > mr) { mr = std::fabs (b.r[i]); pr = i; } }
    std::printf ("  delay: first echo L at %zu (expected %d), R at %zu (expected %d)\n", pl, 100 + 18000, pr, 100 + 36000);
    CHECK (std::labs ((long) pl - 18100) < 4, "3/16 echo time on the left");
    CHECK (std::labs ((long) pr - 36100) < 4, "ping-pong second echo on the right");
}

static void testFreeRun()
{
    const double sr = 48000;
    LaneConfig c; c.enabled = true; c.target = Target::None; c.lengthIdx = 2;
    GenParams p; p.type = GenType::SawUp; p.rate = 1; Shape s; generate (p, 1, s);
    for (bool fr : { true, false })
    {
        Engine e; e.prepare (sr, 512); e.setLaneConfig (0, c); e.setLaneShape (0, s);
        for (int i = 1; i < kNumLanes; ++i) e.setLaneConfig (i, LaneConfig {});
        GlobalConfig g; g.freeRun = fr; e.setGlobal (g);
        Buf b = noise (512);
        Transport t; t.playing = false; t.bpm = 120;
        e.process (b.l.data(), b.r.data(), 512, t);
        const double b1 = e.uiBeat.load();
        for (int k = 0; k < 50; ++k) e.process (b.l.data(), b.r.data(), 512, t);
        const double b2 = e.uiBeat.load();
        if (fr) CHECK (b2 > b1 + 0.5, "free-run advances when transport stopped");
        else CHECK (std::fabs (b2 - b1) < 1e-9, "no free-run = hold when stopped");
    }
}

static void testMidiExport()
{
    Kit k; makeKit (Channel::Bass, Style::FullOn, 4, k);
    auto P = ptrs (k.shapes);
    std::vector<ExportNote> notes { { 0.25, 0.25, 40, 100 }, { 0.5, 0.25, 40, 100 } };
    ExportResult r = exportCcMidi (k.lanes, P, k.global, 8.0, 0.0, &notes);
    const auto& v = r.bytes;
    bool hdr = v.size() > 22 && v[0] == 'M' && v[1] == 'T' && v[2] == 'h' && v[3] == 'd' && v[14] == 'M' && v[17] == 'k';
    CHECK (hdr, "SMF header and track chunk");
    const uint32_t trkLen = ((uint32_t) v[18] << 24) | ((uint32_t) v[19] << 16) | ((uint32_t) v[20] << 8) | v[21];
    CHECK (trkLen + 22 == v.size(), "track length field matches");
    // walk the track and add up delta times
    size_t i = 22; uint64_t ticks = 0; int ccCount = 0, noteOn = 0; bool endFound = false, parseOk = true;
    while (i < v.size())
    {
        uint32_t d = 0; uint8_t byte;
        do { byte = v[i++]; d = (d << 7) | (byte & 0x7F); } while (byte & 0x80);
        ticks += d;
        const uint8_t st = v[i++];
        if (st == 0xFF) { const uint8_t type = v[i++]; uint32_t len = 0; do { byte = v[i++]; len = (len << 7) | (byte & 0x7F); } while (byte & 0x80); if (type == 0x2F) endFound = true; i += len; }
        else if ((st & 0xF0) == 0xB0) { if (v[i] != 21 && v[i] != 22) parseOk = false; if (v[i + 1] > 127) parseOk = false; i += 2; ++ccCount; }
        else if ((st & 0xF0) == 0x90 || (st & 0xF0) == 0x80) { if ((st & 0xF0) == 0x90) ++noteOn; i += 2; }
        else { parseOk = false; break; }
    }
    std::printf ("  export 8 bars: %zu bytes, %d CC events, %d notes, %llu ticks\n", v.size(), ccCount, noteOn, (unsigned long long) ticks);
    CHECK (parseOk && endFound, "track parses cleanly");
    CHECK (ticks == 8ull * 4 * 960, "clip is exactly 8 bars long");
    CHECK (ccCount > 50 && noteOn == 2, "CC lanes and notes exported");

    FILE* f = std::fopen ("export_test.mid", "wb");
    if (f) { std::fwrite (v.data(), 1, v.size(), f); std::fclose (f); }
}

static void testCpu()
{
    const double sr = 48000;
    Kit k; makeKit (Channel::Fx, Style::Dark, 3, k);
    for (auto& l : k.lanes) l.enabled = true;
    k.global.subMono = true;
    Engine e; e.prepare (sr, 512); loadKit (e, k);
    Buf b = noise ((int) sr * 20);
    const auto t0 = std::chrono::steady_clock::now();
    run (e, b, sr, 145, 512);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("  CPU: 20 s of stereo audio (all 8 lanes, all effects) in %.3f s = %.1f%% of one core\n", secs, 100.0 * secs / 20.0);
    CHECK (secs < 2.0, "CPU under 10% of one core with everything on");
}

int main()
{
    std::printf ("Shape...\n"); testShape();
    std::printf ("Generators...\n"); testGenerators();
    std::printf ("Lane evaluation...\n"); testEvalLane();
    std::printf ("Engine bypass...\n"); testEngineBypass();
    std::printf ("Gate rhythm...\n"); testGateRhythm();
    std::printf ("Filter...\n"); testFilter();
    std::printf ("Stability...\n"); testStabilityAllKits();
    std::printf ("Block size...\n"); testBlockSizeIndependence();
    std::printf ("MIDI CC...\n"); testCc();
    std::printf ("Delay...\n"); testDelay();
    std::printf ("Free run...\n"); testFreeRun();
    std::printf ("MIDI export...\n"); testMidiExport();
    std::printf ("CPU...\n"); testCpu();
    std::printf ("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
