#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../core/Kits.h"
#include "../core/MidiExport.h"

#ifndef PSYMOTION_MIDI
 #define PSYMOTION_MIDI 0
#endif

namespace ids {
inline juce::String lane (int i, const char* name) { return "l" + juce::String (i + 1) + "_" + name; }
}

// Fill-length choices in beats and fill-every choices.
static constexpr float kFillBeats[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
static constexpr int kFillEvery[] = { 0, 1, 2, 4, 8, 16 };

class PsyMotionProcessor : public juce::AudioProcessor
{
public:
    PsyMotionProcessor();
    ~PsyMotionProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return PSYMOTION_MIDI != 0; }
    bool producesMidi() const override { return PSYMOTION_MIDI != 0; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- message-thread API used by the editor ----
    juce::AudioProcessorValueTreeState apvts;

    const pm::Shape& getShape (int lane) const { return shapes[(size_t) lane]; }
    void setShape (int lane, const pm::Shape& s, bool undoable = true);
    void pushUndo (int lane);
    bool undo (int lane);

    pm::GenParams& genFor (int lane) { return gens[(size_t) lane]; }
    void generateLane (int lane, bool undoable = true);   // uses gens[lane]
    void mutateLane (int lane, float amount);
    void newSeed (int lane);

    void loadKit (pm::Channel ch, pm::Style st, uint32_t seed);
    void diceKit();                               // same kit, new seed for all lanes
    pm::Channel kitChannel() const { return kitCh; }
    pm::Style kitStyle() const { return kitSt; }
    uint32_t kitSeed() const { return seed; }

    pm::LaneConfig laneConfigFromParams (int lane) const;
    pm::GlobalConfig globalFromParams() const;

    // Writes a .mid file of the CC lanes and returns it (empty File if no CC lane is on).
    juce::File exportMidiFile (double bars, double startBar, juce::String& message);

    float uiLaneValue (int lane) const { return engine.uiValue[(size_t) lane].load(); }
    float uiLanePos (int lane) const { return engine.uiPos[(size_t) lane].load(); }
    double uiBeat() const { return engine.uiBeat.load(); }
    double uiBpm() const { return lastBpm.load(); }

    int selectedLane = 0;   // editor state, saved with the project

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void pushAllShapes();
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParamPlain (const juce::String& id, float plain);

    pm::Engine engine;
    std::array<pm::Shape, pm::kNumLanes> shapes;
    std::array<pm::GenParams, pm::kNumLanes> gens;
    std::array<std::vector<pm::Shape>, pm::kNumLanes> undoStack;
    pm::Channel kitCh = pm::Channel::Lead;
    pm::Style kitSt = pm::Style::FullOn;
    uint32_t seed = 1;

    juce::AudioBuffer<float> scratch;
    std::atomic<double> lastBpm { 120.0 };

    // cached raw parameter pointers (audio thread)
    struct LanePtrs { std::atomic<float> *on, *target, *mn, *mx, *len, *phase, *smooth, *inv, *evolve, *fillEvery, *fillType, *fillLen, *cc, *follow; };
    std::array<LanePtrs, pm::kNumLanes> lp {};
    std::atomic<float> *pIntensity, *pMix, *pOut, *pFilterMode, *pCutoff, *pReso, *pDelay, *pFeedback, *pReturn, *pSubMono, *pSubHz, *pFreeRun, *pSafety;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyMotionProcessor)
};
