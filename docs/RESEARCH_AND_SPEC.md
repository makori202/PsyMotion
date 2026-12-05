# PsyMotion (SHAMAN APE) - research notes and spec v1

## What the research showed (sources opened or read in search results)

| Finding | Source | Design decision |
|---|---|---|
| Stride hosts VST3 plugins inside itself and moves their knobs; its export/freeze renders offline so they need INJECT or resampling. | stridehub.io | Do NOT host plugins (crash risk, huge scope). Instead: built-in effects + MIDI CC + drag-out clip. |
| LFOTool (Xfer): drawable curves, built-in volume/cutoff/reso/pan, MIDI CC out, drag-export of MIDI CC clips, smooth control against clicks, anchor to song position. | MusicRadar review, KVR, Xfer | Same proven shape: internal effects + CC out + drag clip. Smooth per lane. Locked to song position. |
| ShaperBox 3: separate "shapers" (Time, Drive, Noise, Filter, Liquid, Crush, Volume, Pan, Width). | Sound On Sound review | Our targets: Volume, Cutoff, Resonance, Pan, Width, Drive, Delay send, Crush, CC only. |
| Bitwig modulators: LFO, Random, Sample&Hold, Steps, Segments, ramps. | Bitwig user guide | Generator families: shapes, steps, S&H, chaos, ramps. |
| In Ableton a JUCE MIDI plugin is seen as an audio effect; workaround is loading it as an instrument on a MIDI track and routing its MIDI to another track. | JUCE forum, Ableton help | Two builds: PsyMotion (audio FX) and PsyMotion MIDI (instrument that passes notes through and adds CC). |
| Ableton: second MIDI track, MIDI From = plugin track, lower chooser = plugin, Monitor = In. Live merges MIDI channels into one. AU does not support MIDI out. | Ableton help article 209070189 | Use different CC numbers per lane (not channels). MIDI version is VST3 only. |
| Serum 2: MIDI Learn on any knob, saved with the patch; no default CC map except CC1. | Xfer Serum 2 manual + Xfer forum | Default CC numbers 21-28; user MIDI-learns in Serum. |
| CC data in Live clips shows as clip envelopes (MIDI Ctrl). | Sound On Sound, Spitfire support, Ableton help | Drag-out .mid with CC works as a clip with envelopes. |
| JUCE performExternalDragDropOfFiles works in Ableton (one report of a dialog error, one crash case after FileBrowser). | JUCE forum threads | Drag from a temp file in a fixed folder, no FileBrowser in the plugin. Also "Save .mid" fallback. |
| Cytomic trapezoidal SVF is stable under fast modulation. | Simper paper via hollance gist + synthlet docs | Filter = TPT SVF, LP/BP/HP. |
| Psy practice: filter automation on lead, HP/LP automation on kick+bass before drops, long delays on leads, fractal sounds via HP modulation, 303 accent/resonance movement. | bonedo.de psytrance workshop, Beat magazine (Suduaya), Roland 303 article | Channel kits: Kick, Bass, Lead, Arp, Acid, Pad, FX, Perc, Build. |

## Architecture
- `core/` pure C++17, no JUCE, unit-tested on Linux.
- 8 lanes. Each lane: points (x 0..1, y 0..1, curve, step flag), length 1/4..32 bars, target, min/max, smooth, phase, invert, evolve, phrase fill, CC number, follow-lane.
- Lanes locked to host song position (ppq). Free-run when transport stops (toggle).
- Lanes on the same target add their offsets around the neutral value (volume multiplies).
- Global Intensity scales every lane toward its neutral value.
- Effects chain: Drive -> Crush -> SVF filter -> [delay send tap] -> Volume -> Pan -> + ping-pong delay return -> Width (optional sub mono) -> Mix -> Output.
- MIDI CC: per lane, throttled (change of 1 step and at least ~2.5 ms apart).
- Drag-out: SMF type 0, 960 PPQ, CC every 1/64 note on change.

## Generators (all original code, generic ideas)
Sine, Triangle, Saw up, Saw down, Square, Trance gate, S&H, Chaos, Glitch, Build ramp, Pluck, Duck, Euclid, Acid accent, Accelerating gate, Flat.
Tools: Mutate, Evolve (different every repeat), Phrase fill (Stutter, Drop, Rise, Reverse, Hold, Random, On) every N repeats.

## Channel kits x styles
Kick, Bass, Lead, Arp, Acid, Pad, FX, Perc, Build  x  Full-on, Progressive, Goa, Dark. Dice = same kit with a new seed.
