#pragma once
// PsyMotion core types - pure C++17, no JUCE.
#include <cstdint>
#include <cmath>
#include <array>
#include <algorithm>

namespace pm {

constexpr int kNumLanes = 8;
constexpr int kMaxPoints = 1024;

inline float clamp01 (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

enum class Target : int
{
    None = 0,      // MIDI CC only
    Volume,
    Cutoff,
    Resonance,
    Pan,
    Width,
    Drive,
    DelaySend,
    Crush,
    Count
};

inline const char* targetName (Target t)
{
    switch (t)
    {
        case Target::None:      return "CC only";
        case Target::Volume:    return "Volume";
        case Target::Cutoff:    return "Cutoff";
        case Target::Resonance: return "Resonance";
        case Target::Pan:       return "Pan";
        case Target::Width:     return "Width";
        case Target::Drive:     return "Drive";
        case Target::DelaySend: return "Delay Send";
        case Target::Crush:     return "Crush";
        default:                return "?";
    }
}

enum class FilterMode : int { LowPass = 0, BandPass, HighPass };

enum class FillType : int
{
    Off = 0,
    Stutter,   // 1/32 on-off chops
    Drop,      // value goes to 0
    Rise,      // ramp 0 -> 1
    Reverse,   // play the shape backwards
    Hold,      // freeze the value at fill start
    Random,    // random 1/16 steps
    On,        // value goes to 1 (e.g. delay throw)
    Count
};

inline const char* fillName (FillType f)
{
    switch (f)
    {
        case FillType::Off:     return "Off";
        case FillType::Stutter: return "Stutter";
        case FillType::Drop:    return "Drop";
        case FillType::Rise:    return "Rise";
        case FillType::Reverse: return "Reverse";
        case FillType::Hold:    return "Hold";
        case FillType::Random:  return "Random";
        case FillType::On:      return "On";
        default:                return "?";
    }
}

enum class GenType : int
{
    Sine = 0, Triangle, SawUp, SawDown, Square,
    Gate, SampleHold, Chaos, Glitch, Build, Pluck, Duck, Euclid, Acid, Accel, Flat,
    Count
};

inline const char* genName (GenType g)
{
    switch (g)
    {
        case GenType::Sine:       return "Sine";
        case GenType::Triangle:   return "Triangle";
        case GenType::SawUp:      return "Saw Up";
        case GenType::SawDown:    return "Saw Down";
        case GenType::Square:     return "Square";
        case GenType::Gate:       return "Trance Gate";
        case GenType::SampleHold: return "S&H";
        case GenType::Chaos:      return "Chaos";
        case GenType::Glitch:     return "Glitch";
        case GenType::Build:      return "Build";
        case GenType::Pluck:      return "Pluck";
        case GenType::Duck:       return "Duck";
        case GenType::Euclid:     return "Euclid";
        case GenType::Acid:       return "Acid";
        case GenType::Accel:      return "Accel Gate";
        case GenType::Flat:       return "Flat";
        default:                  return "?";
    }
}

// Lane lengths in bars (4/4).
constexpr std::array<float, 9> kLengthBars { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f, 64.0f };
inline const char* lengthName (int idx)
{
    static const char* names[] = { "1/4 bar", "1/2 bar", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars", "64 bars" };
    return (idx >= 0 && idx < 9) ? names[idx] : "?";
}

// Delay times in beats (quarter notes).
constexpr std::array<float, 8> kDelayBeats { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 1.0f / 3.0f, 2.0f / 3.0f };
inline const char* delayName (int idx)
{
    static const char* names[] = { "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1/8T", "1/4T" };
    return (idx >= 0 && idx < 8) ? names[idx] : "?";
}

struct GenParams
{
    GenType type = GenType::Sine;
    float rate = 1.0f;      // cycles per lane (shapes) or grid steps per bar (step types)
    float density = 0.5f;   // 0..1 how busy
    float variation = 0.5f; // 0..1 type-specific (curve, gate length, smoothness...)
    uint32_t seed = 1;
};

struct LaneConfig
{
    bool enabled = false;
    Target target = Target::None;
    float minV = 0.0f;       // normalized 0..1
    float maxV = 1.0f;
    int lengthIdx = 2;       // index into kLengthBars
    float phase = 0.0f;      // 0..1 of lane length
    float smoothMs = 2.0f;
    bool invert = false;
    float evolve = 0.0f;     // 0..1 per-repeat variation
    int fillEvery = 0;       // 0 = off, else every N repeats
    FillType fillType = FillType::Off;
    float fillFrac = 0.25f;  // last fraction of the lane used by the fill
    int cc = 0;              // 0 = no CC, else 1..119
    int follow = -1;         // -1 = own shape, else index of lane whose shape (and length) is used
    GenParams gen;           // last generator used (for Dice / regenerate)
};

struct GlobalConfig
{
    FilterMode filterMode = FilterMode::LowPass;
    float baseCutoff = 1.0f;   // normalized, used when only resonance is modulated
    float baseReso = 0.1f;     // normalized
    int delayIdx = 2;          // 3/16
    float delayFeedback = 0.4f;
    float delayMix = 0.7f;     // return level
    bool subMono = false;
    float subMonoHz = 120.0f;
    float mix = 1.0f;
    float outputDb = 0.0f;
    float intensity = 1.0f;
    bool freeRun = true;
    bool safetyClip = true;    // soft-clip only above -1 dBFS
};

// Neutral normalized value of each target ("does nothing" position).
inline float neutralFor (Target t, FilterMode mode)
{
    switch (t)
    {
        case Target::Volume:    return 1.0f;
        case Target::Cutoff:    return mode == FilterMode::HighPass ? 0.0f : (mode == FilterMode::LowPass ? 1.0f : 0.5f);
        case Target::Resonance: return 0.0f;
        case Target::Pan:       return 0.5f;
        case Target::Width:     return 0.5f;
        case Target::Drive:     return 0.0f;
        case Target::DelaySend: return 0.0f;
        case Target::Crush:     return 0.0f;
        default:                return 0.0f;
    }
}

// Mapping normalized -> physical values.
inline float cutoffHz (float v)   { return 20.0f * std::pow (1000.0f, clamp01 (v)); }      // 20 Hz .. 20 kHz
inline float resoQ (float v)      { return 0.6f * std::pow (20.0f, clamp01 (v)); }         // 0.6 .. 12
inline float widthAmount (float v){ return 2.0f * clamp01 (v); }                           // 0 .. 200 %
inline float driveDb (float v)    { return 36.0f * clamp01 (v); }                          // 0 .. 36 dB
inline float panPos (float v)     { return 2.0f * clamp01 (v) - 1.0f; }                    // -1 .. 1

} // namespace pm
