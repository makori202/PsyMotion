#pragma once
// Pattern generators. Every generator is deterministic for a given seed,
// so a lane can be regenerated exactly and "Dice" just changes the seed.
#include "Shape.h"
#include <vector>

namespace pm {

struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    uint64_t next() noexcept
    {   // splitmix64
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float uni() noexcept { return (float) ((next() >> 40) * (1.0 / 16777216.0)); } // 0..1
    float range (float a, float b) noexcept { return a + (b - a) * uni(); }
    int below (int n) noexcept { return n <= 0 ? 0 : (int) (next() % (uint64_t) n); }
    bool chance (float p) noexcept { return uni() < p; }
};

// Hash two ints to 0..1 (used for evolve / random fills on the audio thread).
inline float hash01 (uint32_t a, uint32_t b) noexcept
{
    uint32_t h = a * 0x8DA6B343u ^ b * 0xD8163841u ^ 0xCB1AB31Fu;
    h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15;
    return (float) (h & 0xFFFFFFu) / 16777215.0f;
}

namespace detail {

inline int stepsFor (float lengthBars, float perBar, int maxSteps)
{
    int n = (int) std::lround (lengthBars * perBar);
    if (n < 1) n = 1;
    if (n > maxSteps) n = maxSteps;
    return n;
}

// Classic trance-gate rhythms (16 steps, 1 = open). Written for this plugin.
static const char* const kGatePatterns[] = {
    "x.x.x.x.x.x.x.x.",
    "xx.xx.xx.xx.x.x.",
    "x.xx.x.xx.xx.x.x",
    "xxx.xx.xxxx.xx.x",
    "x..xx..xx..xx.x.",
    "xx.x.xx.xx.x.xxx",
    "x.x.xx.x.x.xx.xx",
    "xxxx.xx.x.xxx.x.",
    "x.xxx.x.x.xxx.xx",
    "xx..xx..xx.xxx.x",
    "x.x.x.xxx.x.x.xx",
    "xxx.xxx.xx.xx.xx",
};
constexpr int kNumGatePatterns = (int) (sizeof (kGatePatterns) / sizeof (kGatePatterns[0]));

inline void euclid (int k, int n, int rot, std::vector<bool>& out)
{
    out.assign ((size_t) n, false);
    if (n <= 0) return;
    k = std::max (0, std::min (k, n));
    for (int i = 0; i < n; ++i)
    {
        // Bresenham-style even spread
        const bool hit = ((i * k) % n) < k;
        out[(size_t) ((i + rot) % n)] = hit;
    }
}

// smooth value noise in 0..1
inline float valueNoise (Rng& r, std::vector<float>& table, float x)
{
    (void) r;
    const int n = (int) table.size();
    const float fx = x * (float) n;
    const int i0 = ((int) std::floor (fx)) % n;
    const int i1 = (i0 + 1) % n;
    float t = fx - std::floor (fx);
    t = t * t * (3.0f - 2.0f * t);
    return table[(size_t) i0] + (table[(size_t) i1] - table[(size_t) i0]) * t;
}

} // namespace detail

// Fill `out` with a new shape. lengthBars = lane length (so step grids line up with bars).
inline void generate (const GenParams& p, float lengthBars, Shape& out)
{
    using namespace detail;
    Rng rng (p.seed);
    out.clear();
    const float dens = clamp01 (p.density);
    const float var = clamp01 (p.variation);

    auto addStep = [&out] (float x, float y) { out.add ({ x, y, 0.0f, true }); };
    auto addLine = [&out] (float x, float y, float c = 0.0f) { out.add ({ x, y, c, false }); };

    switch (p.type)
    {
        case GenType::Flat:
            out.setFlat (1.0f);
            return;

        case GenType::Sine:
        case GenType::Triangle:
        case GenType::SawUp:
        case GenType::SawDown:
        case GenType::Square:
        {
            const int cycles = std::max (1, std::min (64, (int) std::lround (p.rate)));
            const float cw = 1.0f / (float) cycles;
            for (int c = 0; c < cycles; ++c)
            {
                const float x0 = c * cw;
                switch (p.type)
                {
                    case GenType::Sine:
                        for (int k = 0; k < 16; ++k)
                        {
                            const float ph = (float) k / 16.0f;
                            addLine (x0 + ph * cw, 0.5f - 0.5f * std::cos (6.2831853f * ph));
                        }
                        break;
                    case GenType::Triangle:
                        addLine (x0, 0.0f); addLine (x0 + 0.5f * cw, 1.0f);
                        break;
                    case GenType::SawUp:
                        // ramp up, then a short (1% of the cycle) fall to avoid a click
                        addLine (x0, 0.0f, (var - 0.5f) * 1.6f);
                        addLine (x0 + 0.99f * cw, 1.0f);
                        break;
                    case GenType::SawDown:
                        addLine (x0, 1.0f, (0.5f - var) * 1.6f);
                        addLine (x0 + 0.99f * cw, 0.0f);
                        break;
                    case GenType::Square:
                    {
                        const float duty = 0.1f + 0.8f * var;
                        addStep (x0, 1.0f); addStep (x0 + duty * cw, 0.0f);
                        break;
                    }
                    default: break;
                }
            }
            break;
        }

        case GenType::Gate:
        {
            // rate = steps per bar (16 default). Pattern chosen by seed, density adds/removes hits.
            const float perBar = p.rate >= 2.0f ? p.rate : 16.0f;
            const int n = stepsFor (lengthBars, perBar, kMaxPoints / 2);
            const char* pat = kGatePatterns[rng.below (kNumGatePatterns)];
            const float gateLen = 0.35f + 0.6f * var;   // fraction of each step that is open
            const float sw = 1.0f / (float) n;
            for (int i = 0; i < n; ++i)
            {
                bool on = pat[i % 16] == 'x';
                if (dens > 0.5f && ! on && rng.chance ((dens - 0.5f) * 1.2f)) on = true;
                if (dens < 0.5f && on && rng.chance ((0.5f - dens) * 1.2f)) on = false;
                const float x = i * sw;
                if (on)
                {
                    addStep (x, 1.0f);
                    if (gateLen < 0.98f) addStep (x + gateLen * sw, 0.0f);
                }
                else addStep (x, 0.0f);
            }
            break;
        }

        case GenType::SampleHold:
        {
            const float perBar = p.rate >= 1.0f ? p.rate : 8.0f;
            const int n = stepsFor (lengthBars, perBar, kMaxPoints);
            const float sw = 1.0f / (float) n;
            const bool smooth = var > 0.5f;        // variation > 50% = glide between values
            float prev = rng.uni();
            for (int i = 0; i < n; ++i)
            {
                // density = how far each new value may jump from the previous
                float v = rng.uni();
                v = prev + (v - prev) * (0.25f + 0.75f * dens);
                prev = v;
                if (smooth) addLine (i * sw, v);
                else addStep (i * sw, v);
            }
            break;
        }

        case GenType::Chaos:
        {
            // 3 octaves of smooth value noise. rate = speed (base points per bar), density = roughness.
            const float speed = std::max (0.25f, p.rate);
            const int n = stepsFor (lengthBars, 32.0f, kMaxPoints);
            const int base = std::max (2, (int) std::lround (lengthBars * speed * 2.0f));
            std::vector<float> t1 ((size_t) base), t2 ((size_t) base * 3), t3 ((size_t) base * 7);
            for (auto& v : t1) v = rng.uni();
            for (auto& v : t2) v = rng.uni();
            for (auto& v : t3) v = rng.uni();
            const float a2 = 0.15f + 0.45f * dens, a3 = 0.05f + 0.35f * dens * dens;
            for (int i = 0; i < n; ++i)
            {
                const float x = (float) i / (float) n;
                float v = valueNoise (rng, t1, x) + a2 * (valueNoise (rng, t2, x) - 0.5f) * 2.0f
                        + a3 * (valueNoise (rng, t3, x) - 0.5f) * 2.0f;
                v = 0.5f + (v - 0.5f) * (0.8f + 0.6f * var);   // variation = contrast
                addLine (x, clamp01 (v));
            }
            break;
        }

        case GenType::Glitch:
        {
            // Chunks of 1..4 grid steps, each with its own little shape.
            const float perBar = p.rate >= 2.0f ? p.rate : 16.0f;
            const int n = stepsFor (lengthBars, perBar, kMaxPoints / 3);
            const float sw = 1.0f / (float) n;
            int i = 0;
            float last = rng.uni();
            while (i < n)
            {
                int len = 1 + rng.below (dens > 0.6f ? 2 : 4);
                if (i + len > n) len = n - i;
                const float x0 = i * sw, x1 = (i + len) * sw;
                const int kind = rng.below (7);
                const float a = rng.uni(), b = rng.uni();
                switch (kind)
                {
                    case 0: addStep (x0, a); break;                                         // hold
                    case 1: addLine (x0, 0.0f, (var - 0.5f) * 1.6f); addStep (x1 - 0.02f * sw, 1.0f); break; // ramp up
                    case 2: addLine (x0, 1.0f, (0.5f - var) * 1.6f); addStep (x1 - 0.02f * sw, 0.0f); break; // ramp down
                    case 3: addStep (x0, 1.0f); addLine (x0 + 0.2f * (x1 - x0), 1.0f, -0.6f); addStep (x1 - 0.02f * sw, 0.0f); break; // spike
                    case 4: addStep (x0, 0.0f); break;                                      // silence
                    case 5: addStep (x0, last); break;                                      // repeat
                    default:                                                                // stutter
                    {
                        const int sub = 2 + rng.below (3);
                        const float s = (x1 - x0) / (float) sub;
                        for (int k = 0; k < sub; ++k) { addStep (x0 + k * s, std::max (a, b)); addStep (x0 + (k + 0.5f) * s, std::min (a, b) * 0.3f); }
                        break;
                    }
                }
                last = a;
                i += len;
            }
            break;
        }

        case GenType::Build:
        {
            // Ramp 0 -> 1 over the whole lane. variation = curve, density > 0.5 = stairs per bar.
            const float c = (var - 0.5f) * 2.0f;   // 0.5 = straight
            if (dens > 0.5f && lengthBars >= 2.0f)
            {
                const int stairs = std::max (2, std::min (64, (int) lengthBars));
                for (int k = 0; k < stairs; ++k)
                {
                    const float t = (float) k / (float) (stairs - 1);
                    addStep ((float) k / (float) stairs, bend (t, c));
                }
                addLine (0.995f, 1.0f);
            }
            else
            {
                addLine (0.0f, 0.0f, c);
                addLine (0.995f, 1.0f);
            }
            break;
        }

        case GenType::Pluck:
        case GenType::Duck:
        {
            // One envelope per grid step: pluck = jump up then decay, duck = dip then recover.
            const float perBar = p.rate >= 1.0f ? p.rate : (p.type == GenType::Duck ? 4.0f : 16.0f);
            const int n = stepsFor (lengthBars, perBar, kMaxPoints / 3);
            const float sw = 1.0f / (float) n;
            const float decay = 0.25f + 0.7f * var;          // fraction of the step the movement takes
            const float curve = -0.4f - 0.5f * dens;          // fast start, slow tail
            for (int i = 0; i < n; ++i)
            {
                const float x = i * sw;
                const float accent = (p.type == GenType::Pluck && rng.chance (0.25f)) ? 1.0f : 0.8f + 0.2f * rng.uni() * (1.0f - dens);
                if (p.type == GenType::Pluck)
                {
                    addLine (x, accent, curve);
                    addStep (x + decay * sw, 0.0f);
                }
                else
                {
                    addLine (x, 0.0f, curve);
                    addStep (x + decay * sw, 1.0f);
                }
            }
            break;
        }

        case GenType::Euclid:
        {
            const float perBar = p.rate >= 2.0f ? p.rate : 16.0f;
            const int stepsPerCycle = std::max (2, std::min (32, (int) std::lround (perBar)));
            const int k = std::max (1, (int) std::lround (1.0f + dens * (stepsPerCycle * 0.75f - 1.0f)));
            std::vector<bool> hits;
            euclid (k, stepsPerCycle, rng.below (stepsPerCycle), hits);
            const int n = stepsFor (lengthBars, perBar, kMaxPoints / 2);
            const float sw = 1.0f / (float) n;
            const float decay = 0.3f + 0.65f * var;
            for (int i = 0; i < n; ++i)
            {
                const float x = i * sw;
                if (hits[(size_t) (i % stepsPerCycle)])
                {
                    addLine (x, 1.0f, -0.5f);
                    addStep (x + decay * sw, 0.0f);
                }
                else addStep (x, 0.0f);
            }
            break;
        }

        case GenType::Acid:
        {
            // 303-style: every 16th a filter "squelch"; accents peak higher and decay slower,
            // some steps slide (no reset). density = accent amount, variation = decay length.
            const float perBar = p.rate >= 2.0f ? p.rate : 16.0f;
            const int n = stepsFor (lengthBars, perBar, kMaxPoints / 3);
            const float sw = 1.0f / (float) n;
            float level = 0.3f;
            for (int i = 0; i < n; ++i)
            {
                const float x = i * sw;
                const bool accent = rng.chance (0.15f + 0.45f * dens);
                const bool slide = ! accent && rng.chance (0.2f);
                const float peak = accent ? 0.9f + 0.1f * rng.uni() : 0.45f + 0.25f * rng.uni();
                const float dec = (accent ? 0.85f : 0.45f) * (0.4f + 0.6f * var);
                if (slide)
                {
                    addLine (x, level, 0.0f);   // glide from the current level
                    level = peak * 0.8f;
                    continue;
                }
                addLine (x, peak, -0.7f);
                level = 0.15f + 0.1f * rng.uni();
                addStep (x + std::min (0.97f, dec) * sw, level);
            }
            break;
        }

        case GenType::Accel:
        {
            // Gate that speeds up: first half 1/8, then 1/16, last quarter 1/32 (snare-roll style build).
            const float total = std::max (0.25f, lengthBars);
            auto section = [&] (float from, float to, float perBar)
            {
                const int steps = std::max (1, (int) std::lround ((to - from) * total * perBar));
                const float sw = (to - from) / (float) steps;
                const float open = 0.4f + 0.5f * var;
                for (int k = 0; k < steps && out.size() < kMaxPoints - 2; ++k)
                {
                    addStep (from + k * sw, 1.0f);
                    addStep (from + (k + open) * sw, 0.0f);
                }
            };
            section (0.0f, 0.5f, 8.0f);
            section (0.5f, 0.75f, 16.0f);
            section (0.75f, 1.0f, 32.0f);
            break;
        }

        default:
            out.setFlat (1.0f);
            break;
    }
    out.normalise();
}

// Randomly move every point's value by up to +-amount/2 (keeps timing).
inline void mutate (Shape& s, float amount, uint32_t seed)
{
    Rng rng (seed ^ 0xA5A5A5u);
    for (int i = 0; i < s.size(); ++i)
        s[i].y = clamp01 (s[i].y + (rng.uni() - 0.5f) * amount);
}

} // namespace pm
