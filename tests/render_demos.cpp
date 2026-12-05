// Renders listening demos: 4 bars dry, then 8 bars through a PsyMotion kit.
// The source sounds are simple test synths made here, not real productions.
#include "Kits.h"
#include "Engine.h"
#include <cstdio>
#include <string>
#include <vector>

using namespace pm;

static const double SR = 44100.0, BPM = 145.0;
static const double SPB = SR * 60.0 / BPM;        // samples per beat

struct Saw
{
    double ph = 0;
    float tick (double hz)
    {   // PolyBLEP saw
        const double dt = hz / SR;
        ph += dt; if (ph >= 1.0) ph -= 1.0;
        double v = 2.0 * ph - 1.0;
        auto blep = [dt] (double t)
        {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
            return 0.0;
        };
        v -= blep (ph);
        return (float) v;
    }
};

static double mtof (int n) { return 440.0 * std::pow (2.0, (n - 69) / 12.0); }

struct Out { std::vector<float> l, r; };

// one-pole low-pass for taming the raw saws a bit
struct LP { float z = 0, a = 0; void set (float hz) { a = (float) std::exp (-2 * 3.14159265 * hz / SR); } float p (float x) { z = x + a * (z - x); return z; } };

static void kick (Out& o, size_t at, float amp)
{
    for (size_t i = 0; i < (size_t) (SR * 0.25) && at + i < o.l.size(); ++i)
    {
        const double t = i / SR;
        const double f = 48.0 + 180.0 * std::exp (-t * 38.0);
        static double ph = 0; if (i == 0) ph = 0;
        ph += f / SR;
        const float v = amp * (float) (std::sin (2 * 3.14159265 * ph) * std::exp (-t * 9.0));
        o.l[at + i] += v; o.r[at + i] += v;
    }
}

// --- sources (12 bars) ---
static Out makeLead (int bars)
{
    Out o; const size_t n = (size_t) (bars * 4 * SPB); o.l.assign (n, 0); o.r.assign (n, 0);
    const int scale[] = { 52, 53, 55, 57, 59, 60, 62, 64, 65, 67 };   // E phrygian-ish
    const int pat[] = { 0, 2, 4, 7, 4, 2, 5, 4, 0, 2, 4, 7, 9, 7, 5, 4 };
    Saw a, b, c; LP lp; lp.set (6000);
    for (size_t s = 0; s < n; ++s)
    {
        const int step = (int) (s / (SPB / 4.0));
        const int note = scale[pat[step % 16]] + 12;
        const double pos = std::fmod ((double) s, SPB / 4.0) / (SPB / 4.0);
        const float env = (float) (pos < 0.85 ? 1.0 : (1.0 - pos) / 0.15);
        const double hz = mtof (note);
        const float v = 0.12f * env * lp.p (a.tick (hz) + b.tick (hz * 1.007) + c.tick (hz * 0.993));
        o.l[s] = v; o.r[s] = v;
    }
    return o;
}

static Out makeBass (int bars)
{
    Out o; const size_t n = (size_t) (bars * 4 * SPB); o.l.assign (n, 0); o.r.assign (n, 0);
    Saw a; LP lp;
    for (size_t s = 0; s < n; ++s)
    {
        const int six = (int) (s / (SPB / 4.0));
        const double pos = std::fmod ((double) s, SPB / 4.0) / (SPB / 4.0);
        const bool on = (six % 4) != 0;                       // KBBB: bass on the 3 off-16ths
        const float env = on ? (float) std::exp (-pos * 5.0) : 0.0f;
        lp.set (400.0f + 2600.0f * env);
        const float v = 0.35f * env * lp.p (a.tick (mtof (28)));
        o.l[s] = v; o.r[s] = v;
    }
    for (int b = 0; b < bars * 4; ++b) kick (o, (size_t) (b * SPB), 0.6f);
    return o;
}

static Out makeAcid (int bars)
{
    Out o; const size_t n = (size_t) (bars * 4 * SPB); o.l.assign (n, 0); o.r.assign (n, 0);
    const int notes[] = { 40, 40, 52, 40, 43, 40, 55, 40, 40, 47, 40, 52, 41, 40, 52, 43 };
    Saw a;
    for (size_t s = 0; s < n; ++s)
    {
        const int step = (int) (s / (SPB / 4.0));
        const double pos = std::fmod ((double) s, SPB / 4.0) / (SPB / 4.0);
        const float env = (float) (pos < 0.7 ? 1.0 : std::max (0.0, 1.0 - (pos - 0.7) / 0.3));
        const float v = 0.3f * env * a.tick (mtof (notes[step % 16] + 12));
        o.l[s] = v; o.r[s] = v;
    }
    return o;
}

static Out makePad (int bars)
{
    Out o; const size_t n = (size_t) (bars * 4 * SPB); o.l.assign (n, 0); o.r.assign (n, 0);
    const int chords[2][3] = { { 52, 55, 59 }, { 53, 57, 60 } };
    Saw sL[3], sR[3]; LP lpl, lpr; lpl.set (3000); lpr.set (3000);
    for (size_t s = 0; s < n; ++s)
    {
        const int bar = (int) (s / (4 * SPB));
        const int* ch = chords[(bar / 2) % 2];
        float l = 0, r = 0;
        for (int k = 0; k < 3; ++k) { l += sL[k].tick (mtof (ch[k]) * 1.004); r += sR[k].tick (mtof (ch[k]) * 0.996); }
        o.l[s] = 0.09f * lpl.p (l); o.r[s] = 0.09f * lpr.p (r);
    }
    return o;
}

static Out makeArp (int bars)
{
    Out o; const size_t n = (size_t) (bars * 4 * SPB); o.l.assign (n, 0); o.r.assign (n, 0);
    const int arp[] = { 64, 67, 71, 76, 71, 67, 64, 59 };
    Saw a; LP lp; lp.set (5000);
    for (size_t s = 0; s < n; ++s)
    {
        const int step = (int) (s / (SPB / 4.0));
        const double pos = std::fmod ((double) s, SPB / 4.0) / (SPB / 4.0);
        const float env = (float) std::exp (-pos * 3.0);
        const float v = 0.22f * env * lp.p (a.tick (mtof (arp[step % 8])));
        o.l[s] = v; o.r[s] = v;
    }
    return o;
}

static void writeWav (const std::string& path, const Out& o)
{
    FILE* f = std::fopen (path.c_str(), "wb"); if (! f) return;
    const uint32_t n = (uint32_t) o.l.size(), dataBytes = n * 4;
    auto w32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) SR); w32 ((uint32_t) SR * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        const int16_t a = (int16_t) std::lround (clampf (o.l[i], -1, 1) * 32000.0f), b = (int16_t) std::lround (clampf (o.r[i], -1, 1) * 32000.0f);
        std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f);
    }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    struct Demo { const char* name; Channel ch; Style st; Out (*src) (int); uint32_t seed; };
    const Demo demos[] = {
        { "1_lead_fullon",  Channel::Lead, Style::FullOn,      makeLead, 3 },
        { "2_bass_fullon",  Channel::Bass, Style::FullOn,      makeBass, 5 },
        { "3_acid_goa",     Channel::Acid, Style::Goa,         makeAcid, 7 },
        { "4_pad_prog",     Channel::Pad,  Style::Progressive, makePad,  2 },
        { "5_arp_dark",     Channel::Arp,  Style::Dark,        makeArp,  4 },
    };
    const int dryBars = 4, wetBars = 8;
    for (const auto& d : demos)
    {
        Out src = d.src (dryBars + wetBars);
        Kit k; makeKit (d.ch, d.st, d.seed, k);
        Engine e; e.prepare (SR, 512);
        for (int i = 0; i < kNumLanes; ++i) { e.setLaneConfig (i, k.lanes[(size_t) i]); e.setLaneShape (i, k.shapes[(size_t) i]); }
        e.setGlobal (k.global);
        const size_t wetStart = (size_t) (dryBars * 4 * SPB);
        Out out = src;
        // processed part: song position starts at bar 1 when the wet part starts
        double ppq = 0;
        for (size_t s = wetStart; s < out.l.size(); s += 512)
        {
            const int len = (int) std::min<size_t> (512, out.l.size() - s);
            Transport t; t.playing = true; t.bpm = BPM; t.ppq = ppq;
            e.process (out.l.data() + s, out.r.data() + s, len, t);
            ppq += len / SPB;
        }
        float peak = 0; for (size_t i = 0; i < out.l.size(); ++i) peak = std::max (peak, std::max (std::fabs (out.l[i]), std::fabs (out.r[i])));
        writeWav (dir + "/" + d.name + ".wav", out);
        std::printf ("%s: %s %s, peak %.2f\n", d.name, channelName (d.ch), styleName (d.st), peak);
    }
}
