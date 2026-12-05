#pragma once
// Writes the CC lanes as a Standard MIDI File (type 0) so it can be dragged into the DAW.
// Live shows the CC data as clip envelopes ("MIDI Ctrl").
#include "Engine.h"
#include <vector>
#include <string>

namespace pm {

namespace midi_detail {
inline void be32 (std::vector<uint8_t>& v, uint32_t x) { v.push_back ((uint8_t) (x >> 24)); v.push_back ((uint8_t) (x >> 16)); v.push_back ((uint8_t) (x >> 8)); v.push_back ((uint8_t) x); }
inline void be16 (std::vector<uint8_t>& v, uint16_t x) { v.push_back ((uint8_t) (x >> 8)); v.push_back ((uint8_t) x); }
inline void vlq (std::vector<uint8_t>& v, uint32_t x)
{
    uint8_t buf[5]; int n = 0;
    buf[n++] = (uint8_t) (x & 0x7F);
    while ((x >>= 7) != 0) buf[n++] = (uint8_t) ((x & 0x7F) | 0x80);
    while (n > 0) v.push_back (buf[--n]);
}
} // namespace midi_detail

struct ExportResult
{
    std::vector<uint8_t> bytes;
    int numEvents = 0;
    int numLanes = 0;
};

// bars: clip length. startBar lets you export a later part of long lanes (e.g. bar 17-32).
// Notes (optional) are copied into the file too, so one clip can hold notes + CC.
struct ExportNote { double startBeat; double lengthBeats; int note; int velocity; };

inline ExportResult exportCcMidi (const std::array<LaneConfig, kNumLanes>& cfg,
                                  const std::array<const Shape*, kNumLanes>& shapes,
                                  const GlobalConfig& g, double bars, double startBar = 0.0,
                                  const std::vector<ExportNote>* notes = nullptr)
{
    using namespace midi_detail;
    const int ppq = 960;
    const int step = ppq / 16;    // 1/64 note
    const double totalBeats = bars * 4.0;
    const int totalTicks = (int) std::lround (totalBeats * ppq);
    const double startBeat = startBar * 4.0;

    struct Ev { int tick; uint8_t a, b, c; int order; };
    std::vector<Ev> evs;

    ExportResult res;
    for (int i = 0; i < kNumLanes; ++i)
    {
        const LaneConfig& c = cfg[(size_t) i];
        if (! c.enabled || c.cc <= 0 || c.cc >= 120) continue;
        ++res.numLanes;
        int last = -1;
        for (int tk = 0; tk < totalTicks; tk += step)
        {
            const double beat = startBeat + (double) tk / ppq;
            const int v = (int) std::lround (evalLane (cfg, shapes, g, i, beat) * 127.0f);
            if (v != last) { evs.push_back ({ tk, (uint8_t) 0xB0, (uint8_t) c.cc, (uint8_t) clampf ((float) v, 0, 127), 1 }); last = v; }
        }
    }
    if (notes != nullptr)
        for (const auto& n : *notes)
        {
            const int on = (int) std::lround (n.startBeat * ppq);
            const int offT = (int) std::lround ((n.startBeat + n.lengthBeats) * ppq);
            if (on < 0 || on >= totalTicks) continue;
            evs.push_back ({ on, (uint8_t) 0x90, (uint8_t) (n.note & 0x7F), (uint8_t) std::max (1, std::min (127, n.velocity)), 2 });
            evs.push_back ({ std::min (offT, totalTicks), (uint8_t) 0x80, (uint8_t) (n.note & 0x7F), (uint8_t) 0, 0 });
        }

    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });

    std::vector<uint8_t> trk;
    // track name
    const std::string name = "PsyMotion CC";
    vlq (trk, 0); trk.push_back (0xFF); trk.push_back (0x03); vlq (trk, (uint32_t) name.size());
    trk.insert (trk.end(), name.begin(), name.end());
    // time signature 4/4
    vlq (trk, 0); trk.push_back (0xFF); trk.push_back (0x58); trk.push_back (4);
    trk.push_back (4); trk.push_back (2); trk.push_back (24); trk.push_back (8);

    int prev = 0;
    for (const auto& e : evs)
    {
        vlq (trk, (uint32_t) (e.tick - prev)); prev = e.tick;
        trk.push_back (e.a); trk.push_back (e.b); trk.push_back (e.c);
        ++res.numEvents;
    }
    // end of track at the clip end so the clip length is exact
    vlq (trk, (uint32_t) std::max (0, totalTicks - prev));
    trk.push_back (0xFF); trk.push_back (0x2F); trk.push_back (0x00);

    auto& out = res.bytes;
    out.insert (out.end(), { 'M', 'T', 'h', 'd' });
    be32 (out, 6); be16 (out, 0); be16 (out, 1); be16 (out, (uint16_t) ppq);
    out.insert (out.end(), { 'M', 'T', 'r', 'k' });
    be32 (out, (uint32_t) trk.size());
    out.insert (out.end(), trk.begin(), trk.end());
    return res;
}

} // namespace pm
