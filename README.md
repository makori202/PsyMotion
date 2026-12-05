# PsyMotion (SHAMAN APE)

Musical movement for psytrance / Goa / progressive: 8 song-locked lanes drive built-in
Volume, Filter, Resonance, Pan, Width, Drive, Delay send and Crush, plus MIDI CC.
Channel kits (Kick, Bass, Lead, Arp, Acid, Pad, FX, Perc, Build) x styles (Full-on, Progressive, Goa, Dark).

- `PsyMotion` = audio effect (VST3, AU on macOS)
- `PsyMotion MIDI` = instrument that passes notes through and sends CC (VST3)

Hebrew guide: `GUIDE_HE.md`. Research notes and spec: `docs/RESEARCH_AND_SPEC.md`.

## Build
GitHub Actions: `.github/workflows/main.yml` (Windows + macOS + core tests).
Local: `cmake -B build && cmake --build build --config Release --target PsyMotion_VST3 PsyMotionMidi_VST3`

## Tests
`g++ -std=c++17 -O2 -Icore tests/test_core.cpp -o test_core && ./test_core`
