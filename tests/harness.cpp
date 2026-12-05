// Integration harness: runs the real plugin processor + editor without a DAW.
// - processes audio with a fake play head (all kits, both transport states)
// - checks save/load of the full state (params + drawn shapes)
// - renders the editor to PNG files so the UI can be looked at
// - checks the MIDI file export
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>

using namespace juce;

static int fails = 0, passes = 0;
#define CHECK(c, m) do { if (c) ++passes; else { ++fails; std::printf ("FAIL: %s\n", m); } } while (0)

struct FakeHead : public AudioPlayHead
{
    double ppq = 0, bpm = 145; bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setPpqPosition (ppq); p.setBpm (bpm); p.setIsPlaying (playing);
        return p;
    }
};

static void snapshot (PsyMotionProcessor& p, const String& file)
{
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    ed->setBounds (0, 0, ed->getWidth(), ed->getHeight());
    // let the timer-driven parts paint once
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    File f (file); f.deleteFile();
    FileOutputStream os (f);
    PNGImageFormat png; png.writeImageToStream (img, os);
    std::printf ("  wrote %s (%dx%d)\n", file.toRawUTF8(), img.getWidth(), img.getHeight());
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    const String outDir = argc > 1 ? String (argv[1]) : String (".");

    PsyMotionProcessor proc;
    FakeHead head;
    proc.setPlayHead (&head);
    const double sr = 48000; const int block = 480;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    // ---- process every kit/style through the real processor ----
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    Random rnd (3);
    int ccTotal = 0; bool finite = true; float peak = 0;
    for (int ch = 0; ch < (int) pm::Channel::Count; ++ch)
        for (int st = 0; st < (int) pm::Style::Count; ++st)
        {
            proc.loadKit ((pm::Channel) ch, (pm::Style) st, 77);
            head.ppq = 0;
            for (int b = 0; b < 200; ++b)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) buf.setSample (c, i, rnd.nextFloat() * 0.6f - 0.3f);
                midi.clear();
                proc.processBlock (buf, midi);
                ccTotal += midi.getNumEvents();
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const float v = buf.getSample (c, i); if (! std::isfinite (v)) finite = false; peak = jmax (peak, std::abs (v)); }
                head.ppq += block * head.bpm / 60.0 / sr;
            }
        }
    std::printf ("  36 kit/style runs through the processor: peak %.2f, MIDI events %d\n", peak, ccTotal);
    CHECK (finite, "processor output finite for all kits");
    CHECK (peak <= 1.0f, "processor output under 0 dBFS with safety on");
   #if PSYMOTION_MIDI
    CHECK (ccTotal > 1000, "MIDI version sends CC");
   #else
    CHECK (ccTotal == 0, "FX version sends no MIDI");
   #endif

    // ---- stopped transport still moves (run when stopped) ----
    head.playing = false;
    const double before = proc.uiBeat();
    for (int b = 0; b < 50; ++b) { midi.clear(); proc.processBlock (buf, midi); }
    CHECK (proc.uiBeat() > before + 1.0, "lanes keep moving when the DAW is stopped");
    head.playing = true;

    // ---- state round trip with a hand-drawn shape ----
    proc.loadKit (pm::Channel::Acid, pm::Style::Goa, 5);
    pm::Shape drawn; drawn.clear();
    drawn.add ({ 0.0f, 0.1f, 0.3f, false }); drawn.add ({ 0.33f, 0.9f, 0.0f, true }); drawn.add ({ 0.7f, 0.4f, -0.5f, false });
    proc.setShape (3, drawn);
    proc.apvts.getParameter (ids::lane (3, "max"))->setValueNotifyingHost (0.42f);
    MemoryBlock state; proc.getStateInformation (state);

    PsyMotionProcessor proc2;
    proc2.setStateInformation (state.getData(), (int) state.getSize());
    bool shapeSame = proc2.getShape (3).size() == 3;
    for (int i = 0; i < 3 && shapeSame; ++i)
        shapeSame = std::abs (proc2.getShape (3)[i].x - drawn[i].x) < 1e-4f && std::abs (proc2.getShape (3)[i].y - drawn[i].y) < 1e-3f
                    && proc2.getShape (3)[i].step == drawn[i].step;
    CHECK (shapeSame, "drawn shape survives save/load");
    CHECK (std::abs (proc2.apvts.getRawParameterValue (ids::lane (3, "max"))->load() - 0.42f) < 1e-3f, "parameters survive save/load");
    CHECK (proc2.kitChannel() == pm::Channel::Acid && proc2.kitStyle() == pm::Style::Goa, "kit selection survives save/load");

    // ---- MIDI export ----
    String msg;
    auto f = proc.exportMidiFile (8.0, 0.0, msg);
    std::printf ("  export: %s -> %s (%lld bytes)\n", msg.toRawUTF8(), f.getFullPathName().toRawUTF8(), (long long) f.getSize());
    CHECK (f.existsAsFile() && f.getSize() > 100, "MIDI file written");
    {
        FileInputStream in (f);
        MidiFile mf;
        const bool ok = mf.readFrom (in);
        int ccs = 0;
        if (ok && mf.getNumTracks() > 0)
            for (auto* e : *mf.getTrack (0)) if (e->message.isController()) ++ccs;
        std::printf ("  JUCE MidiFile reads it back: %s, %d CC events, time format %d\n", ok ? "yes" : "no", ccs, mf.getTimeFormat());
        CHECK (ok && ccs > 50, "exported file parses with JUCE's own MIDI reader");
    }

    // ---- editor snapshots ----
    proc.loadKit (pm::Channel::Lead, pm::Style::FullOn, 1);
    head.ppq = 2.3; midi.clear(); proc.processBlock (buf, midi);
    snapshot (proc, outDir + "/ui_lead.png");
    proc.loadKit (pm::Channel::Acid, pm::Style::Goa, 9);
    proc.selectedLane = 0;
    head.ppq = 5.1; midi.clear(); proc.processBlock (buf, midi);
    snapshot (proc, outDir + "/ui_acid.png");
    proc.loadKit (pm::Channel::Bass, pm::Style::Progressive, 4);
    proc.selectedLane = 1;
    snapshot (proc, outDir + "/ui_bass.png");

    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
