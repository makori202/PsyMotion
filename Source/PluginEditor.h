#pragma once
#include "PluginProcessor.h"
#include "Look.h"

// ---------------- big lane editor ----------------
class LaneEditor : public juce::Component
{
public:
    explicit LaneEditor (PsyMotionProcessor& p) : proc (p) {}

    void setLane (int l) { lane = l; repaint(); }
    void setGrid (int perBar) { gridPerBar = perBar; repaint(); }
    void setSnap (bool s) { snap = s; }
    void setDrawMode (bool d) { drawMode = d; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    std::function<void()> onEdited;

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedTop (16.0f); }
    float bars() const;
    int followSource() const;
    float toPx (float x) const { auto r = plot(); return r.getX() + x * r.getWidth(); }
    float toPy (float y) const { auto r = plot(); return r.getBottom() - y * r.getHeight(); }
    float fromPx (float px) const { auto r = plot(); return juce::jlimit (0.0f, 0.999999f, (px - r.getX()) / r.getWidth()); }
    float fromPy (float py) const { auto r = plot(); return juce::jlimit (0.0f, 1.0f, (r.getBottom() - py) / r.getHeight()); }
    float snapX (float x) const;
    int hit (juce::Point<float> p) const;
    void paintStep (const juce::MouseEvent&);
    void commit();

    PsyMotionProcessor& proc;
    int lane = 0;
    int gridPerBar = 16;
    bool snap = true, drawMode = false;
    pm::Shape work;
    int dragIdx = -1;
    bool curveMode = false;
    float startCurve = 0.0f, startY = 0.0f;
};

// ---------------- lane list row ----------------
class LaneRow : public juce::Component
{
public:
    LaneRow (PsyMotionProcessor& p, int index);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int)> onSelect;
    bool selected = false;

private:
    PsyMotionProcessor& proc;
    int idx;
    juce::ToggleButton onBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;
};

// ---------------- drag-out MIDI ----------------
class DragMidi : public juce::Component
{
public:
    explicit DragMidi (PsyMotionProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { started = false; }
    void mouseDrag (const juce::MouseEvent&) override;
    double bars = 8.0;
    std::function<void (const juce::String&)> onStatus;

private:
    PsyMotionProcessor& proc;
    bool started = false;
};

// ---------------- main editor ----------------
class PsyMotionEditor : public juce::AudioProcessorEditor,
                        public juce::DragAndDropContainer,
                        private juce::Timer
{
public:
    explicit PsyMotionEditor (PsyMotionProcessor&);
    ~PsyMotionEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Knob
    {
        juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label l;
    };

    void timerCallback() override;
    void selectLane (int l);
    void attachLane();
    void setupKnob (Knob& k, const juce::String& name, const juce::String& tip = {});
    void setupCombo (juce::ComboBox& c, const juce::StringArray& items);
    void refreshGenControls();
    void layoutKnob (Knob& k, juce::Rectangle<int> r);
    juce::String physicalText (pm::Target t, float v) const;

    PsyMotionProcessor& proc;
    ui::Look look;
    juce::TooltipWindow tooltips { this, 600 };

    // header
    juce::ComboBox channelBox, styleBox;
    juce::TextButton loadKitBtn { "LOAD KIT" }, diceBtn { "DICE" }, undoBtn { "UNDO" };
    Knob intensityK, mixK, outputK;

    // lanes
    std::array<std::unique_ptr<LaneRow>, pm::kNumLanes> rows;
    LaneEditor laneEditor;
    juce::ComboBox gridBox;
    juce::ToggleButton snapBtn { "Snap" }, drawBtn { "Draw steps" };

    // generators
    std::array<juce::TextButton, (size_t) pm::GenType::Count> genBtns;
    Knob rateK, densK, varK;
    juce::TextButton mutateBtn { "MUTATE" }, seedBtn { "NEW SEED" };
    juce::Label genInfo;

    // lane settings
    juce::Label laneTitle;
    juce::ToggleButton laneOnBtn { "Lane on" }, invBtn { "Invert" };
    juce::ComboBox targetBox, lenBox, fillEveryBox, fillTypeBox, fillLenBox, followBox;
    juce::Slider minS { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox }, maxS { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label minInfo, maxInfo, targetL, lenL, fillL, followL, ccL;
    Knob phaseK, smoothK, evolveK;
    juce::Slider ccS { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };

    // global
    juce::ComboBox filterModeBox, delayBox;
    Knob cutoffK, resoK, fbK, retK, subHzK;
    juce::ToggleButton subMonoBtn { "Sub mono" }, freeRunBtn { "Run when stopped" }, safetyBtn { "Safety clip" };
    juce::Label filterL, delayL;

    // export
    DragMidi dragMidi;
    juce::ComboBox barsBox;
    juce::TextButton saveBtn { "SAVE .MID" };
    juce::Label status;

    std::vector<std::unique_ptr<APVTS::SliderAttachment>> globalSliders, laneSliders;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> globalCombos, laneCombos;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> globalButtons, laneButtons;

    bool genDragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyMotionEditor)
};
