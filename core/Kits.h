#pragma once
// Channel kits: ready-made lane setups per channel type and style.
// Each kit is a recipe (targets, ranges, generators). Dice = same recipe, new seed.
#include "Generators.h"

namespace pm {

enum class Channel : int { Kick = 0, Bass, Lead, Arp, Acid, Pad, Fx, Perc, Build, Count };
enum class Style : int { FullOn = 0, Progressive, Goa, Dark, Count };

inline const char* channelName (Channel c)
{
    static const char* n[] = { "Kick", "Bass", "Lead", "Arp", "Acid", "Pad", "FX / Atmos", "Perc / Hats", "Build / Riser" };
    return n[(int) c];
}
inline const char* styleName (Style s)
{
    static const char* n[] = { "Full-on", "Progressive", "Goa", "Dark" };
    return n[(int) s];
}

struct Kit
{
    std::array<LaneConfig, kNumLanes> lanes {};
    std::array<Shape, kNumLanes> shapes {};
    GlobalConfig global {};
};

namespace kitdetail {

// length index helpers (see kLengthBars)
constexpr int Q = 0, H = 1, B1 = 2, B2 = 3, B4 = 4, B8 = 5, B16 = 6, B32 = 7;

inline LaneConfig lane (Target t, float mn, float mx, int len, GenType g, float rate, float dens, float var, float smooth = 2.0f)
{
    LaneConfig c;
    c.enabled = true; c.target = t; c.minV = mn; c.maxV = mx; c.lengthIdx = len; c.smoothMs = smooth;
    c.gen.type = g; c.gen.rate = rate; c.gen.density = dens; c.gen.variation = var;
    return c;
}

inline LaneConfig follower (int src, int cc, float mn = 0.0f, float mx = 1.0f)
{
    LaneConfig c;
    c.enabled = true; c.target = Target::None; c.follow = src; c.cc = cc; c.minV = mn; c.maxV = mx;
    c.gen.type = GenType::Flat;
    return c;
}

inline LaneConfig off()
{
    LaneConfig c; c.enabled = false; c.target = Target::None; c.gen.type = GenType::Flat; return c;
}

} // namespace kitdetail

inline void buildRecipe (Channel ch, Kit& k)
{
    using namespace kitdetail;
    auto& L = k.lanes;
    auto& G = k.global;
    for (auto& l : L) l = off();
    G = GlobalConfig {};

    switch (ch)
    {
        case Channel::Kick:
            // Kick should stay solid: only phrase-end effects are on by default.
            G.filterMode = FilterMode::HighPass;
            L[0] = lane (Target::Volume, 0.0f, 1.0f, B1, GenType::Flat, 1, 0.5f, 0.5f, 1.0f);
            L[0].fillEvery = 16; L[0].fillType = FillType::Stutter; L[0].fillFrac = 0.25f;     // kick roll every 16 bars, last beat
            L[1] = lane (Target::Cutoff, 0.0f, 0.4f, B16, GenType::Build, 1, 0.0f, 0.75f, 20.0f);  // HP build for breakdowns
            L[1].enabled = false;
            L[2] = lane (Target::Drive, 0.0f, 0.35f, B8, GenType::Flat, 1, 0.5f, 0.5f, 10.0f);
            L[2].invert = true; L[2].fillEvery = 1; L[2].fillType = FillType::Rise; L[2].fillFrac = 0.125f;   // drive rises on the last bar of 8
            L[2].enabled = false;
            L[3] = lane (Target::Volume, 0.0f, 1.0f, B8, GenType::Flat, 1, 0.5f, 0.5f, 1.0f);
            L[3].fillEvery = 1; L[3].fillType = FillType::Drop; L[3].fillFrac = 0.125f / 2.0f;   // drop last half-beat of 8 bars
            L[3].enabled = false;
            break;

        case Channel::Bass:
            G.filterMode = FilterMode::LowPass; G.baseReso = 0.12f;
            L[0] = lane (Target::Volume, 0.35f, 1.0f, B1, GenType::Duck, 4, 0.6f, 0.35f, 1.0f);   // dips on every kick
            L[1] = lane (Target::Cutoff, 0.55f, 0.85f, B1, GenType::Pluck, 16, 0.5f, 0.45f, 1.0f); // per-note brightness
            L[1].evolve = 0.15f;
            L[2] = lane (Target::Cutoff, 0.85f, 1.0f, B8, GenType::Chaos, 1, 0.4f, 0.5f, 30.0f);  // slow movement (offset)
            L[3] = lane (Target::Resonance, 0.0f, 0.3f, B2, GenType::SampleHold, 8, 0.5f, 0.7f, 20.0f);
            L[4] = lane (Target::Drive, 0.0f, 0.3f, B16, GenType::Build, 1, 0.0f, 0.6f, 50.0f);
            L[5] = lane (Target::Volume, 0.0f, 1.0f, B1, GenType::Flat, 1, 0.5f, 0.5f, 2.0f);
            L[5].fillEvery = 8; L[5].fillType = FillType::Drop; L[5].fillFrac = 0.25f;          // bass drops out on the last beat of 8 bars
            L[6] = follower (1, 21);
            L[7] = follower (2, 22);
            break;

        case Channel::Lead:
            G.filterMode = FilterMode::LowPass; G.delayIdx = 2; G.delayFeedback = 0.45f; G.baseReso = 0.15f;
            L[0] = lane (Target::Cutoff, 0.5f, 0.92f, B4, GenType::Chaos, 1, 0.45f, 0.6f, 15.0f);
            L[1] = lane (Target::Resonance, 0.1f, 0.45f, B2, GenType::SampleHold, 8, 0.5f, 0.8f, 25.0f);
            L[2] = lane (Target::DelaySend, 0.0f, 0.0f, B1, GenType::Flat, 1, 0.5f, 0.5f, 5.0f);
            L[2].maxV = 0.85f; L[2].invert = true;   // flat shape inverted = 0, the fill opens it
            L[2].fillEvery = 2; L[2].fillType = FillType::On; L[2].fillFrac = 0.25f;  // throw on the last beat of each 2-bar phrase
            L[3] = lane (Target::Pan, 0.32f, 0.68f, B1, GenType::SampleHold, 8, 0.6f, 0.8f, 30.0f);
            L[4] = lane (Target::Width, 0.45f, 0.75f, B8, GenType::Sine, 1, 0.5f, 0.5f, 50.0f);
            L[5] = lane (Target::Drive, 0.0f, 0.25f, B16, GenType::Build, 1, 0.0f, 0.6f, 50.0f);
            L[5].enabled = false;
            L[6] = follower (0, 21);
            L[7] = follower (1, 22);
            break;

        case Channel::Arp:
            G.filterMode = FilterMode::LowPass; G.delayIdx = 2; G.delayFeedback = 0.35f;
            L[0] = lane (Target::Volume, 0.12f, 1.0f, B1, GenType::Gate, 16, 0.5f, 0.55f, 1.5f);
            L[1] = lane (Target::Cutoff, 0.45f, 0.85f, B4, GenType::Triangle, 1, 0.5f, 0.5f, 10.0f);
            L[2] = lane (Target::Pan, 0.25f, 0.75f, B1, GenType::Sine, 2, 0.5f, 0.5f, 10.0f);
            L[3] = lane (Target::DelaySend, 0.0f, 0.6f, B1, GenType::Euclid, 16, 0.2f, 0.4f, 3.0f);
            L[4] = lane (Target::Resonance, 0.05f, 0.35f, B4, GenType::SampleHold, 4, 0.5f, 0.8f, 30.0f);
            L[6] = follower (1, 21);
            break;

        case Channel::Acid:
            G.filterMode = FilterMode::LowPass; G.baseReso = 0.5f; G.delayIdx = 2; G.delayFeedback = 0.4f;
            L[0] = lane (Target::Cutoff, 0.35f, 0.85f, B1, GenType::Acid, 16, 0.5f, 0.5f, 2.0f);
            L[0].evolve = 0.25f;
            L[1] = lane (Target::Resonance, 0.35f, 0.8f, B8, GenType::Build, 1, 0.0f, 0.4f, 40.0f);
            L[2] = lane (Target::Drive, 0.1f, 0.45f, B1, GenType::Flat, 1, 0.5f, 0.5f, 2.0f);
            L[2].follow = 0;
            L[3] = lane (Target::DelaySend, 0.0f, 0.5f, B1, GenType::Euclid, 16, 0.3f, 0.3f, 3.0f);
            L[4] = lane (Target::Cutoff, 0.94f, 1.0f, B16, GenType::Chaos, 1, 0.3f, 0.5f, 60.0f);
            L[6] = follower (0, 21);
            L[7] = follower (1, 22);
            break;

        case Channel::Pad:
            G.filterMode = FilterMode::LowPass; G.subMono = true;
            L[0] = lane (Target::Volume, 0.2f, 1.0f, B1, GenType::Gate, 16, 0.5f, 0.7f, 3.0f);
            L[1] = lane (Target::Cutoff, 0.4f, 0.8f, B8, GenType::Sine, 1, 0.5f, 0.5f, 30.0f);
            L[2] = lane (Target::Width, 0.55f, 0.9f, B16, GenType::Sine, 1, 0.5f, 0.5f, 60.0f);
            L[3] = lane (Target::Pan, 0.4f, 0.6f, B4, GenType::Chaos, 1, 0.3f, 0.5f, 60.0f);
            L[4] = lane (Target::Volume, 0.6f, 1.0f, B1, GenType::Duck, 4, 0.5f, 0.6f, 2.0f);
            L[4].enabled = false;
            L[6] = follower (1, 21);
            break;

        case Channel::Fx:
            G.filterMode = FilterMode::BandPass; G.delayIdx = 2; G.delayFeedback = 0.55f;
            L[0] = lane (Target::Pan, 0.1f, 0.9f, B1, GenType::SampleHold, 16, 0.8f, 0.2f, 5.0f);
            L[1] = lane (Target::Cutoff, 0.3f, 0.95f, B2, GenType::Glitch, 16, 0.5f, 0.5f, 2.0f);
            L[2] = lane (Target::Crush, 0.0f, 0.5f, B4, GenType::Glitch, 16, 0.3f, 0.5f, 1.0f);
            L[3] = lane (Target::DelaySend, 0.0f, 0.7f, B2, GenType::SampleHold, 8, 0.9f, 0.2f, 5.0f);
            L[4] = lane (Target::Width, 0.3f, 1.0f, B8, GenType::Chaos, 1, 0.6f, 0.5f, 20.0f);
            L[5] = lane (Target::Resonance, 0.2f, 0.7f, B4, GenType::Chaos, 2, 0.6f, 0.5f, 10.0f);
            L[6] = follower (1, 21);
            break;

        case Channel::Perc:
            G.filterMode = FilterMode::HighPass;
            L[0] = lane (Target::Volume, 0.25f, 1.0f, B1, GenType::Euclid, 16, 0.55f, 0.5f, 1.0f);
            L[1] = lane (Target::Pan, 0.3f, 0.7f, B1, GenType::Sine, 4, 0.5f, 0.5f, 5.0f);
            L[2] = lane (Target::Cutoff, 0.2f, 0.5f, B4, GenType::Chaos, 1, 0.5f, 0.5f, 20.0f);
            L[3] = lane (Target::DelaySend, 0.0f, 0.4f, B2, GenType::Euclid, 16, 0.1f, 0.3f, 3.0f);
            break;

        case Channel::Build:
            // Put on a group/return during a build. Lanes are 16 bars and start on bar 1 of each 16.
            G.filterMode = FilterMode::HighPass; G.subMono = true;
            L[0] = lane (Target::Cutoff, 0.0f, 0.55f, B16, GenType::Build, 1, 0.0f, 0.8f, 20.0f);
            L[1] = lane (Target::Width, 0.5f, 0.9f, B16, GenType::Build, 1, 0.0f, 0.5f, 50.0f);
            L[2] = lane (Target::Resonance, 0.1f, 0.6f, B16, GenType::Build, 1, 0.0f, 0.7f, 50.0f);
            L[3] = lane (Target::DelaySend, 0.0f, 0.5f, B16, GenType::Build, 1, 0.0f, 0.8f, 50.0f);
            L[4] = lane (Target::Volume, 0.0f, 1.0f, B4, GenType::Accel, 1, 0.5f, 0.5f, 1.0f);
            L[4].enabled = false;
            L[6] = follower (0, 21);
            break;

        default: break;
    }
}

// Style changes the recipe: speed, depth, smoothing and some generator swaps.
inline void applyStyle (Style st, Channel ch, Kit& k)
{
    for (int i = 0; i < kNumLanes; ++i)
    {
        LaneConfig& c = k.lanes[(size_t) i];
        if (c.target == Target::None) continue;
        const float centre = neutralFor (c.target, k.global.filterMode);
        auto scaleDepth = [&] (float s)
        {
            // move the end further from neutral toward/away from it
            const bool minIsFar = std::fabs (c.minV - centre) > std::fabs (c.maxV - centre);
            float& far = minIsFar ? c.minV : c.maxV;
            const float near = minIsFar ? c.maxV : c.minV;
            far = clamp01 (near + (far - near) * s);
        };

        switch (st)
        {
            case Style::FullOn: break;

            case Style::Progressive:
                // slower, smoother, less deep; longer lanes for chaos/sine; gates softer
                scaleDepth (0.7f);
                c.smoothMs *= 1.8f;
                if ((c.gen.type == GenType::Chaos || c.gen.type == GenType::Sine || c.gen.type == GenType::Triangle) && c.lengthIdx < 7) c.lengthIdx += 1;
                if (c.gen.type == GenType::Gate) c.gen.variation = std::min (1.0f, c.gen.variation + 0.2f);
                if (c.gen.type == GenType::SampleHold) c.gen.variation = 0.9f;
                c.evolve *= 0.6f;
                break;

            case Style::Goa:
                // classic: resonant, stepped S&H, more delay, acid flavour
                if (c.target == Target::Resonance) { c.maxV = std::min (1.0f, c.maxV + 0.15f); }
                if (c.gen.type == GenType::Chaos && ch != Channel::Pad) { c.gen.type = GenType::SampleHold; c.gen.rate = 8; c.gen.variation = 0.3f; }
                if (c.target == Target::DelaySend) c.maxV = std::min (1.0f, c.maxV + 0.1f);
                break;

            case Style::Dark:
                // faster, glitchier, more drive and crush
                scaleDepth (1.15f);
                c.smoothMs *= 0.6f;
                if (c.gen.type == GenType::Chaos) { c.gen.rate *= 2.0f; c.gen.density = std::min (1.0f, c.gen.density + 0.3f); }
                if (c.gen.type == GenType::SampleHold) c.gen.rate = std::max (c.gen.rate, 16.0f);
                if (c.gen.type == GenType::Glitch) c.gen.density = std::min (1.0f, c.gen.density + 0.3f);
                if (c.target == Target::Drive) c.maxV = std::min (1.0f, c.maxV + 0.15f);
                c.evolve = std::min (1.0f, c.evolve + 0.1f);
                break;

            default: break;
        }
    }
    // global (once, not per lane)
    if (st == Style::Goa) { k.global.baseReso = std::min (1.0f, k.global.baseReso + 0.1f); k.global.delayIdx = 2; }
    if (st == Style::Dark) k.global.delayFeedback = std::min (0.7f, k.global.delayFeedback + 0.1f);
    if (st == Style::Dark && ch == Channel::Fx) k.global.filterMode = FilterMode::HighPass;
}

inline void makeKit (Channel ch, Style st, uint32_t seed, Kit& k)
{
    buildRecipe (ch, k);
    applyStyle (st, ch, k);
    for (int i = 0; i < kNumLanes; ++i)
    {
        LaneConfig& c = k.lanes[(size_t) i];
        c.gen.seed = seed * 7919u + (uint32_t) i * 104729u + (uint32_t) ch * 31u + (uint32_t) st;
        generate (c.gen, kLengthBars[(size_t) c.lengthIdx], k.shapes[(size_t) i]);
    }
}

} // namespace pm
