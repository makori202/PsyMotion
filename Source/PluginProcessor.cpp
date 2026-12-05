#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static StringArray targetNames()
{
    StringArray s;
    for (int i = 0; i < (int) pm::Target::Count; ++i) s.add (pm::targetName ((pm::Target) i));
    return s;
}
static StringArray fillNames()
{
    StringArray s;
    for (int i = 0; i < (int) pm::FillType::Count; ++i) s.add (pm::fillName ((pm::FillType) i));
    return s;
}

AudioProcessorValueTreeState::ParameterLayout PsyMotionProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; };

    // ---- global ----
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "intensity", 1 }, "Intensity", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "filterMode", 1 }, "Filter Mode", StringArray { "Low-pass", "Band-pass", "High-pass" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "baseCutoff", 1 }, "Base Cutoff", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (pm::cutoffHz (v))) + " Hz"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "baseReso", 1 }, "Base Resonance", NormalisableRange<float> (0.0f, 1.0f), 0.1f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    StringArray delays; for (int i = 0; i < 8; ++i) delays.add (pm::delayName (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "delayTime", 1 }, "Delay Time", delays, 2));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "delayFeedback", 1 }, "Delay Feedback", NormalisableRange<float> (0.0f, 0.9f), 0.4f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "delayReturn", 1 }, "Delay Return", NormalisableRange<float> (0.0f, 1.0f), 0.7f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "subMono", 1 }, "Sub Mono", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "subMonoHz", 1 }, "Sub Mono Freq", NormalisableRange<float> (40.0f, 300.0f, 1.0f, 0.5f), 120.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "freeRun", 1 }, "Run When Stopped", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "safety", 1 }, "Safety Clip", true));

    // ---- lanes ----
    StringArray lengths; for (int i = 0; i < 9; ++i) lengths.add (pm::lengthName (i));
    StringArray every { "Off", "Every repeat", "Every 2", "Every 4", "Every 8", "Every 16" };
    StringArray fillLen { "1/16 note", "1/8 note", "1 beat", "2 beats", "1 bar" };
    StringArray follow { "Own shape" }; for (int i = 0; i < pm::kNumLanes; ++i) follow.add ("Lane " + String (i + 1));

    for (int i = 0; i < pm::kNumLanes; ++i)
    {
        const String n = "L" + String (i + 1) + " ";
        auto f = [&] (const char* id, const char* name, float lo, float hi, float def, std::function<String (float, int)> fmt = nullptr, float skew = 1.0f)
        {
            auto attrs = AudioParameterFloatAttributes();
            if (fmt) attrs = attrs.withStringFromValueFunction (fmt);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::lane (i, id), 1 }, n + name, NormalisableRange<float> (lo, hi, 0.0f, skew), def, attrs));
        };
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::lane (i, "on"), 1 }, n + "On", i == 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::lane (i, "target"), 1 }, n + "Target", targetNames(), i == 0 ? (int) pm::Target::Cutoff : 0));
        f ("min", "Min", 0.0f, 1.0f, 0.3f, pct);
        f ("max", "Max", 0.0f, 1.0f, 1.0f, pct);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::lane (i, "len"), 1 }, n + "Length", lengths, 2));
        f ("phase", "Phase", 0.0f, 1.0f, 0.0f, pct);
        f ("smooth", "Smooth", 0.3f, 300.0f, 2.0f, [] (float v, int) { return String (v, v < 10 ? 1 : 0) + " ms"; }, 0.3f);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::lane (i, "inv"), 1 }, n + "Invert", false));
        f ("evolve", "Evolve", 0.0f, 1.0f, 0.0f, pct);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::lane (i, "fillEvery"), 1 }, n + "Fill Every", every, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::lane (i, "fillType"), 1 }, n + "Fill Type", fillNames(), 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::lane (i, "fillLen"), 1 }, n + "Fill Length", fillLen, 2));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { ids::lane (i, "cc"), 1 }, n + "MIDI CC", 0, 119, 0,
                                                         AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("Off") : "CC " + String (v); })));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::lane (i, "follow"), 1 }, n + "Follow", follow, 0));
    }
    return layout;
}

PsyMotionProcessor::PsyMotionProcessor()
    : AudioProcessor (BusesProperties()
                     #if PSYMOTION_MIDI
                       .withOutput ("Output", AudioChannelSet::stereo(), true)
                     #else
                       .withInput ("Input", AudioChannelSet::stereo(), true)
                       .withOutput ("Output", AudioChannelSet::stereo(), true)
                     #endif
                       ),
      apvts (*this, nullptr, "PsyMotion", createLayout())
{
    for (int i = 0; i < pm::kNumLanes; ++i)
    {
        auto g = [&] (const char* id) { return apvts.getRawParameterValue (ids::lane (i, id)); };
        lp[(size_t) i] = { g ("on"), g ("target"), g ("min"), g ("max"), g ("len"), g ("phase"), g ("smooth"), g ("inv"),
                           g ("evolve"), g ("fillEvery"), g ("fillType"), g ("fillLen"), g ("cc"), g ("follow") };
    }
    auto g = [&] (const char* id) { return apvts.getRawParameterValue (id); };
    pIntensity = g ("intensity"); pMix = g ("mix"); pOut = g ("output"); pFilterMode = g ("filterMode");
    pCutoff = g ("baseCutoff"); pReso = g ("baseReso"); pDelay = g ("delayTime"); pFeedback = g ("delayFeedback");
    pReturn = g ("delayReturn"); pSubMono = g ("subMono"); pSubHz = g ("subMonoHz"); pFreeRun = g ("freeRun"); pSafety = g ("safety");

    // Start with a useful kit so the plugin does something the moment it is loaded.
   #if PSYMOTION_MIDI
    loadKit (pm::Channel::Lead, pm::Style::FullOn, 1);
   #else
    loadKit (pm::Channel::Lead, pm::Style::FullOn, 1);
   #endif
}

bool PsyMotionProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
   #if ! PSYMOTION_MIDI
    if (layouts.getMainInputChannelSet() != out) return false;
   #endif
    return true;
}

void PsyMotionProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    scratch.setSize (2, jmax (1, samplesPerBlock), false, true, true);
    pushAllShapes();
}

pm::LaneConfig PsyMotionProcessor::laneConfigFromParams (int i) const
{
    const auto& p = lp[(size_t) i];
    pm::LaneConfig c;
    c.enabled = p.on->load() > 0.5f;
    c.target = (pm::Target) jlimit (0, (int) pm::Target::Count - 1, (int) p.target->load());
    c.minV = p.mn->load();
    c.maxV = p.mx->load();
    c.lengthIdx = jlimit (0, 8, (int) p.len->load());
    c.phase = p.phase->load();
    c.smoothMs = p.smooth->load();
    c.invert = p.inv->load() > 0.5f;
    c.evolve = p.evolve->load();
    c.fillEvery = kFillEvery[jlimit (0, 5, (int) p.fillEvery->load())];
    c.fillType = (pm::FillType) jlimit (0, (int) pm::FillType::Count - 1, (int) p.fillType->load());
    c.cc = (int) p.cc->load();
    c.follow = (int) p.follow->load() - 1;
    // fill length is chosen in beats, the engine wants a fraction of the (source) lane
    const int src = (c.follow >= 0 && c.follow < pm::kNumLanes && c.follow != i) ? c.follow : i;
    const float laneBeats = 4.0f * pm::kLengthBars[(size_t) jlimit (0, 8, (int) lp[(size_t) src].len->load())];
    c.fillFrac = jlimit (0.01f, 1.0f, kFillBeats[jlimit (0, 4, (int) p.fillLen->load())] / laneBeats);
    c.gen = gens[(size_t) i];
    return c;
}

pm::GlobalConfig PsyMotionProcessor::globalFromParams() const
{
    pm::GlobalConfig g;
    g.intensity = pIntensity->load();
    g.mix = pMix->load();
    g.outputDb = pOut->load();
    g.filterMode = (pm::FilterMode) jlimit (0, 2, (int) pFilterMode->load());
    g.baseCutoff = pCutoff->load();
    g.baseReso = pReso->load();
    g.delayIdx = (int) pDelay->load();
    g.delayFeedback = pFeedback->load();
    g.delayMix = pReturn->load();
    g.subMono = pSubMono->load() > 0.5f;
    g.subMonoHz = pSubHz->load();
    g.freeRun = pFreeRun->load() > 0.5f;
    g.safetyClip = pSafety->load() > 0.5f;
    return g;
}

void PsyMotionProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;

    pm::Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) t.ppq = *ppq;
            t.playing = pos->getIsPlaying();
        }
    lastBpm.store (t.bpm);

    for (int i = 0; i < pm::kNumLanes; ++i) engine.setLaneConfig (i, laneConfigFromParams (i));
    engine.setGlobal (globalFromParams());

    if (scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);  // only if the host lied about the block size

   #if PSYMOTION_MIDI
    // Instrument version: no audio in, we only need the lane values for CC. Keep incoming notes.
    scratch.clear();
    engine.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n, t);
    buffer.clear();
    for (int i = 0; i < engine.getNumCc(); ++i)
    {
        const auto& e = engine.getCc (i);
        midi.addEvent (MidiMessage::controllerEvent (1, e.cc, e.value), e.sampleOffset);
    }
   #else
    midi.clear();
    const int chans = buffer.getNumChannels();
    if (chans >= 2)
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, t);
    else if (chans == 1)
    {
        scratch.copyFrom (0, 0, buffer, 0, 0, n);
        scratch.copyFrom (1, 0, buffer, 0, 0, n);
        engine.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n, t);
        buffer.copyFrom (0, 0, scratch, 0, 0, n);
        buffer.addFrom (0, 0, scratch, 1, 0, n);
        buffer.applyGain (0, 0, n, 0.5f);
    }
   #endif
}

// ---------------- shapes, generators, kits ----------------

void PsyMotionProcessor::pushAllShapes()
{
    for (int i = 0; i < pm::kNumLanes; ++i) engine.setLaneShape (i, shapes[(size_t) i]);
}

void PsyMotionProcessor::pushUndo (int lane)
{
    auto& st = undoStack[(size_t) lane];
    st.push_back (shapes[(size_t) lane]);
    if (st.size() > 24) st.erase (st.begin());
}

bool PsyMotionProcessor::undo (int lane)
{
    auto& st = undoStack[(size_t) lane];
    if (st.empty()) return false;
    shapes[(size_t) lane] = st.back();
    st.pop_back();
    engine.setLaneShape (lane, shapes[(size_t) lane]);
    return true;
}

void PsyMotionProcessor::setShape (int lane, const pm::Shape& s, bool undoable)
{
    if (undoable) pushUndo (lane);
    shapes[(size_t) lane] = s;
    shapes[(size_t) lane].normalise();
    engine.setLaneShape (lane, shapes[(size_t) lane]);
}

void PsyMotionProcessor::generateLane (int lane, bool undoable)
{
    pm::Shape s;
    const float bars = pm::kLengthBars[(size_t) jlimit (0, 8, (int) lp[(size_t) lane].len->load())];
    pm::generate (gens[(size_t) lane], bars, s);
    setShape (lane, s, undoable);
}

void PsyMotionProcessor::mutateLane (int lane, float amount)
{
    pm::Shape s = shapes[(size_t) lane];
    pm::mutate (s, amount, (uint32_t) Random::getSystemRandom().nextInt());
    setShape (lane, s);
}

void PsyMotionProcessor::newSeed (int lane)
{
    gens[(size_t) lane].seed = (uint32_t) Random::getSystemRandom().nextInt (1 << 30) + 1u;
    generateLane (lane);
}

void PsyMotionProcessor::setParamPlain (const String& id, float plain)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
}

void PsyMotionProcessor::loadKit (pm::Channel ch, pm::Style st, uint32_t newSeed)
{
    kitCh = ch; kitSt = st; seed = newSeed;
    pm::Kit k;
    pm::makeKit (ch, st, newSeed, k);
    for (int i = 0; i < pm::kNumLanes; ++i)
    {
        const auto& c = k.lanes[(size_t) i];
        setParamPlain (ids::lane (i, "on"), c.enabled ? 1.0f : 0.0f);
        setParamPlain (ids::lane (i, "target"), (float) c.target);
        setParamPlain (ids::lane (i, "min"), c.minV);
        setParamPlain (ids::lane (i, "max"), c.maxV);
        setParamPlain (ids::lane (i, "len"), (float) c.lengthIdx);
        setParamPlain (ids::lane (i, "phase"), c.phase);
        setParamPlain (ids::lane (i, "smooth"), jlimit (0.3f, 300.0f, c.smoothMs));
        setParamPlain (ids::lane (i, "inv"), c.invert ? 1.0f : 0.0f);
        setParamPlain (ids::lane (i, "evolve"), c.evolve);
        int everyIdx = 0; for (int e = 0; e < 6; ++e) if (kFillEvery[e] == c.fillEvery) everyIdx = e;
        setParamPlain (ids::lane (i, "fillEvery"), (float) everyIdx);
        setParamPlain (ids::lane (i, "fillType"), (float) c.fillType);
        // fraction of the lane -> nearest beat choice
        const float laneBeats = 4.0f * pm::kLengthBars[(size_t) (c.follow >= 0 ? k.lanes[(size_t) c.follow].lengthIdx : c.lengthIdx)];
        const float beats = c.fillFrac * laneBeats;
        int lenIdx = 0; float best = 1e9f;
        for (int b = 0; b < 5; ++b) if (std::abs (kFillBeats[b] - beats) < best) { best = std::abs (kFillBeats[b] - beats); lenIdx = b; }
        setParamPlain (ids::lane (i, "fillLen"), (float) lenIdx);
        setParamPlain (ids::lane (i, "cc"), (float) c.cc);
        setParamPlain (ids::lane (i, "follow"), (float) (c.follow + 1));
        gens[(size_t) i] = c.gen;
        undoStack[(size_t) i].clear();
        shapes[(size_t) i] = k.shapes[(size_t) i];
    }
    const auto& g = k.global;
    setParamPlain ("filterMode", (float) g.filterMode);
    setParamPlain ("baseCutoff", g.baseCutoff);
    setParamPlain ("baseReso", g.baseReso);
    setParamPlain ("delayTime", (float) g.delayIdx);
    setParamPlain ("delayFeedback", g.delayFeedback);
    setParamPlain ("delayReturn", g.delayMix);
    setParamPlain ("subMono", g.subMono ? 1.0f : 0.0f);
   #if PSYMOTION_MIDI
    // The MIDI version has no audio, so every lane sends its own CC (lane 1 = CC21 ... lane 8 = CC28).
    // "Copy" lanes from the FX kits would only duplicate another lane, so they are switched off here.
    for (int i = 0; i < pm::kNumLanes; ++i)
    {
        const auto& c = k.lanes[(size_t) i];
        if (c.target == pm::Target::None && c.follow >= 0) setParamPlain (ids::lane (i, "on"), 0.0f);
        setParamPlain (ids::lane (i, "cc"), (float) (21 + i));
    }
   #endif
    pushAllShapes();
}

void PsyMotionProcessor::diceKit()
{
    loadKit (kitCh, kitSt, (uint32_t) Random::getSystemRandom().nextInt (1 << 30) + 1u);
}

// ---------------- MIDI export ----------------

File PsyMotionProcessor::exportMidiFile (double bars, double startBar, String& message)
{
    std::array<pm::LaneConfig, pm::kNumLanes> cfg;
    std::array<const pm::Shape*, pm::kNumLanes> ptrs;
    for (int i = 0; i < pm::kNumLanes; ++i) { cfg[(size_t) i] = laneConfigFromParams (i); ptrs[(size_t) i] = &shapes[(size_t) i]; }
    const auto res = pm::exportCcMidi (cfg, ptrs, globalFromParams(), bars, startBar);
    if (res.numLanes == 0)
    {
        message = "No lane has a MIDI CC number. Set CC on a lane first.";
        return {};
    }
    // Fixed folder (not the OS temp folder): some hosts reject drops from temp folders.
    auto dir = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("SHAMAN APE").getChildFile ("PsyMotion MIDI");
    dir.createDirectory();
    const String name = String ("PsyMotion ") + pm::channelName (kitCh) + " " + String ((int) bars) + " bars.mid";
    auto f = dir.getChildFile (File::createLegalFileName (name));
    f.replaceWithData (res.bytes.data(), res.bytes.size());
    message = String (res.numLanes) + " CC lane(s), " + String ((int) bars) + " bars";
    return f;
}

// ---------------- state ----------------

static String shapeToString (const pm::Shape& s)
{
    String out;
    for (int i = 0; i < s.size(); ++i)
        out << String (s[i].x, 5) << "," << String (s[i].y, 4) << "," << String (s[i].curve, 3) << "," << (s[i].step ? 1 : 0) << ";";
    return out;
}

static void shapeFromString (const String& str, pm::Shape& s)
{
    s.clear();
    for (auto& p : StringArray::fromTokens (str, ";", ""))
    {
        auto v = StringArray::fromTokens (p, ",", "");
        if (v.size() >= 4) s.add ({ v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue(), v[3].getIntValue() != 0 });
    }
    if (s.size() == 0) s.setFlat (1.0f);
    s.normalise();
}

void PsyMotionProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("LANES"), nullptr);
    ValueTree lanes ("LANES");
    lanes.setProperty ("kitCh", (int) kitCh, nullptr);
    lanes.setProperty ("kitSt", (int) kitSt, nullptr);
    lanes.setProperty ("seed", (int) seed, nullptr);
    lanes.setProperty ("selected", selectedLane, nullptr);
    for (int i = 0; i < pm::kNumLanes; ++i)
    {
        ValueTree l ("LANE");
        l.setProperty ("shape", shapeToString (shapes[(size_t) i]), nullptr);
        const auto& g = gens[(size_t) i];
        l.setProperty ("genType", (int) g.type, nullptr);
        l.setProperty ("genRate", g.rate, nullptr);
        l.setProperty ("genDensity", g.density, nullptr);
        l.setProperty ("genVariation", g.variation, nullptr);
        l.setProperty ("genSeed", (int) g.seed, nullptr);
        lanes.appendChild (l, nullptr);
    }
    state.appendChild (lanes, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void PsyMotionProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto state = ValueTree::fromXml (*xml);
    if (! state.isValid()) return;
    auto lanes = state.getChildWithName ("LANES");
    apvts.replaceState (state);
    if (lanes.isValid())
    {
        kitCh = (pm::Channel) jlimit (0, (int) pm::Channel::Count - 1, (int) lanes.getProperty ("kitCh", 2));
        kitSt = (pm::Style) jlimit (0, (int) pm::Style::Count - 1, (int) lanes.getProperty ("kitSt", 0));
        seed = (uint32_t) (int) lanes.getProperty ("seed", 1);
        selectedLane = jlimit (0, pm::kNumLanes - 1, (int) lanes.getProperty ("selected", 0));
        for (int i = 0; i < pm::kNumLanes && i < lanes.getNumChildren(); ++i)
        {
            auto l = lanes.getChild (i);
            shapeFromString (l.getProperty ("shape").toString(), shapes[(size_t) i]);
            auto& g = gens[(size_t) i];
            g.type = (pm::GenType) jlimit (0, (int) pm::GenType::Count - 1, (int) l.getProperty ("genType", 0));
            g.rate = (float) l.getProperty ("genRate", 1.0f);
            g.density = (float) l.getProperty ("genDensity", 0.5f);
            g.variation = (float) l.getProperty ("genVariation", 0.5f);
            g.seed = (uint32_t) (int) l.getProperty ("genSeed", 1);
            undoStack[(size_t) i].clear();
        }
    }
    pushAllShapes();
}

AudioProcessorEditor* PsyMotionProcessor::createEditor() { return new PsyMotionEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PsyMotionProcessor(); }
