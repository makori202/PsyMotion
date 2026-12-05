#include "PluginEditor.h"

using namespace juce;

static int followOf (PsyMotionProcessor& p, int lane)
{
    const int f = (int) p.apvts.getRawParameterValue (ids::lane (lane, "follow"))->load() - 1;
    return (f >= 0 && f < pm::kNumLanes && f != lane) ? f : -1;
}

static bool laneInverted (PsyMotionProcessor& p, int lane)
{
    return p.apvts.getRawParameterValue (ids::lane (lane, "inv"))->load() > 0.5f;
}

// Fill region of a lane as a fraction (start..1) and how often, for drawing. Returns false if no fill.
static bool laneFill (PsyMotionProcessor& p, int lane, float& start, int& every)
{
    const auto c = p.laneConfigFromParams (lane);
    if (c.fillEvery <= 0 || c.fillType == pm::FillType::Off) return false;
    start = 1.0f - c.fillFrac; every = c.fillEvery;
    return true;
}

static float laneBars (PsyMotionProcessor& p, int lane)
{
    const int src = followOf (p, lane) >= 0 ? followOf (p, lane) : lane;
    const int idx = jlimit (0, 8, (int) p.apvts.getRawParameterValue (ids::lane (src, "len"))->load());
    return pm::kLengthBars[(size_t) idx];
}

// =====================================================================
// LaneEditor
// =====================================================================

float LaneEditor::bars() const { return laneBars (proc, lane); }
int LaneEditor::followSource() const { return followOf (proc, lane); }

float LaneEditor::snapX (float x) const
{
    if (! snap) return x;
    const float cells = jmax (1.0f, bars() * (float) gridPerBar);
    return jlimit (0.0f, 0.999999f, std::round (x * cells) / cells);
}

int LaneEditor::hit (Point<float> p) const
{
    const auto& s = proc.getShape (lane);
    int best = -1; float bestD = 9.0f;
    for (int i = 0; i < s.size(); ++i)
    {
        const float d = p.getDistanceFrom ({ toPx (s[i].x), toPy (s[i].y) });
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void LaneEditor::paint (Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    g.setColour (ui::panel()); g.fillRoundedRectangle (full, 8.0f);
    auto r = plot();
    const auto col = ui::laneColour (lane);
    const int src = followSource();
    const auto& shape = proc.getShape (src >= 0 ? src : lane);
    const float nb = bars();

    // grid
    const float cells = nb * (float) gridPerBar;
    if (cells <= 256.0f)
        for (int c = 0; c <= (int) cells; ++c)
        {
            const float x = r.getX() + r.getWidth() * (float) c / cells;
            const bool beat = (c % jmax (1, gridPerBar / 4)) == 0;
            g.setColour (ui::line().withAlpha (beat ? 0.7f : 0.3f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        }
    const int barLines = (int) std::ceil (nb);
    for (int b = 0; b <= barLines; ++b)
    {
        const float x = r.getX() + r.getWidth() * jmin (1.0f, (float) b / nb);
        g.setColour (ui::dim().withAlpha (0.6f));
        g.drawVerticalLine ((int) x, r.getY() - 4, r.getBottom());
        if (b < barLines && (nb <= 16.0f || b % 4 == 0))
        {
            g.setFont (ui::font (10.0f));
            g.drawText (String (b + 1), (int) x + 3, (int) r.getY() - 15, 30, 12, Justification::left);
        }
    }
    for (float y : { 0.25f, 0.5f, 0.75f })
    { g.setColour (ui::line().withAlpha (0.35f)); g.drawHorizontalLine ((int) toPy (y), r.getX(), r.getRight()); }

    // phrase-fill region
    float fillStart = 1.0f; int fillEvery = 0;
    if (laneFill (proc, lane, fillStart, fillEvery))
    {
        auto fr = Rectangle<float> (toPx (fillStart), r.getY(), r.getRight() - toPx (fillStart), r.getHeight());
        g.setColour (Colours::white.withAlpha (0.06f)); g.fillRect (fr);
        g.setColour (ui::dim()); g.setFont (ui::font (10.0f, true));
        g.drawText ("FILL " + String (pm::fillName (proc.laneConfigFromParams (lane).fillType)).toUpperCase()
                    + (fillEvery == 1 ? String (" every repeat") : " every " + String (fillEvery)),
                    fr.toNearestInt().withHeight (14).translated (0, (int) r.getHeight() - 14), Justification::centred);
    }
    const bool inv = laneInverted (proc, lane);

    // shape
    Path p, fill;
    const int N = jmax (2, (int) r.getWidth());
    for (int i = 0; i <= N; ++i)
    {
        const float x = (float) i / (float) N;
        float y = shape.eval (jmin (x, 0.999999f));
        if (inv) y = 1.0f - y;
        const float px = toPx (x), py = toPy (y);
        if (i == 0) { p.startNewSubPath (px, py); fill.startNewSubPath (px, r.getBottom()); fill.lineTo (px, py); }
        else { p.lineTo (px, py); fill.lineTo (px, py); }
    }
    fill.lineTo (r.getRight(), r.getBottom()); fill.closeSubPath();
    const auto c = src >= 0 ? col.withAlpha (0.45f) : col;
    g.setGradientFill (ColourGradient (c.withAlpha (0.35f), 0, r.getY(), c.withAlpha (0.02f), 0, r.getBottom(), false));
    g.fillPath (fill);
    g.setColour (c); g.strokePath (p, PathStrokeType (2.0f));

    if (inv)
    {
        g.setColour (ui::dim()); g.setFont (ui::font (10.0f, true));
        g.drawText ("INVERTED (points show the raw shape)", r.toNearestInt().removeFromTop (14), Justification::right);
    }
    if (src < 0 && ! drawMode && shape.size() <= 64)
        for (int i = 0; i < shape.size(); ++i)
        {
            const float px = toPx (shape[i].x), py = toPy (shape[i].y);
            g.setColour (i == dragIdx ? Colours::white : col);
            if (shape[i].step) g.fillRect (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
            else g.fillEllipse (px - 4.0f, py - 4.0f, 8.0f, 8.0f);
        }

    // playhead
    const float pos = proc.uiLanePos (lane);
    g.setColour (Colours::white.withAlpha (0.8f));
    g.drawVerticalLine ((int) toPx (pos), r.getY(), r.getBottom());

    // title
    g.setColour (ui::text()); g.setFont (ui::font (12.0f, true));
    String t = "LANE " + String (lane + 1) + "  -  " + String (nb < 1.0f ? String (nb, 2) : String ((int) nb)) + (nb == 1.0f ? " bar" : " bars");
    if (src >= 0) t << "   (follows lane " << (src + 1) << " - set Follow to 'Own shape' to draw)";
    else t << (drawMode ? "   DRAW: drag to paint steps" : "   click = add, drag = move, shift+drag = bend, double-click = delete");
    g.drawText (t, (int) full.getX() + 12, (int) full.getY() + 4, (int) full.getWidth() - 24, 14, Justification::left);
}

void LaneEditor::commit()
{
    proc.setShape (lane, work, false);
    if (onEdited) onEdited();
    repaint();
}

void LaneEditor::paintStep (const MouseEvent& e)
{
    const float cells = jmax (1.0f, bars() * (float) gridPerBar);
    const float x = fromPx (e.position.x);
    const int cell = jlimit (0, (int) cells - 1, (int) std::floor (x * cells));
    const float x0 = (float) cell / cells, x1 = (float) (cell + 1) / cells;
    const float yv = fromPy (e.position.y);
    const float after = work.eval (x1 < 1.0f ? x1 : 0.0f);
    bool hasX1 = x1 >= 0.999f;
    for (int i = work.size() - 1; i >= 0; --i)
    {
        if (work[i].x >= x0 - 1e-6f && work[i].x < x1 - 1e-6f) work.removeAt (i);
        else if (std::abs (work[i].x - x1) < 1e-6f) hasX1 = true;
    }
    if (work.size() == 1 && work[0].x >= x0 - 1e-6f && work[0].x < x1 - 1e-6f) work.clear();
    work.add ({ x0, yv, 0.0f, true });
    if (! hasX1) work.add ({ x1, after, 0.0f, true });
    work.normalise();
    commit();
}

void LaneEditor::mouseDown (const MouseEvent& e)
{
    if (followSource() >= 0) return;
    work = proc.getShape (lane);
    curveMode = false;
    if (drawMode) { proc.pushUndo (lane); paintStep (e); return; }

    const int idx = hit (e.position);
    if ((e.mods.isRightButtonDown() || e.mods.isCommandDown()) && idx >= 0)
    {
        if (work.size() > 1) { proc.pushUndo (lane); work.removeAt (idx); commit(); }
        return;
    }
    proc.pushUndo (lane);
    if (idx >= 0)
    {
        dragIdx = idx;
        if (e.mods.isShiftDown()) { curveMode = true; startCurve = work[idx].curve; startY = e.position.y; }
    }
    else
    {
        const pm::Point np { snapX (fromPx (e.position.x)), fromPy (e.position.y), 0.0f, false };
        work.add (np);
        work.normalise();
        dragIdx = -1;
        for (int i = 0; i < work.size(); ++i)
            if (work[i].x == np.x && std::abs (work[i].y - np.y) < 1e-6f) { dragIdx = i; break; }
        commit();
    }
}

void LaneEditor::mouseDrag (const MouseEvent& e)
{
    if (followSource() >= 0) return;
    if (drawMode) { paintStep (e); return; }
    if (dragIdx < 0 || dragIdx >= work.size()) return;
    auto& pt = work[dragIdx];
    if (curveMode)
    {
        pt.curve = jlimit (-1.0f, 1.0f, startCurve + (startY - e.position.y) / 120.0f);
        pt.step = false;
    }
    else
    {
        float x = snapX (fromPx (e.position.x));
        const float lo = dragIdx > 0 ? work[dragIdx - 1].x + 1e-4f : 0.0f;
        const float hi = dragIdx < work.size() - 1 ? work[dragIdx + 1].x - 1e-4f : 0.999999f;
        pt.x = jlimit (lo, jmax (lo, hi), x);
        pt.y = fromPy (e.position.y);
    }
    commit();
}

void LaneEditor::mouseUp (const MouseEvent&) { dragIdx = -1; curveMode = false; repaint(); }

void LaneEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (followSource() >= 0 || drawMode) return;
    work = proc.getShape (lane);
    const int idx = hit (e.position);
    if (idx >= 0 && work.size() > 1)
    {
        work.removeAt (idx);
        commit();
    }
}

// =====================================================================
// LaneRow
// =====================================================================

LaneRow::LaneRow (PsyMotionProcessor& p, int index) : proc (p), idx (index)
{
    onBtn.setTooltip ("Lane on/off");
    addAndMakeVisible (onBtn);
    onAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ids::lane (idx, "on"), onBtn);
}

void LaneRow::resized() { onBtn.setBounds (4, (getHeight() - 22) / 2, 24, 22); }

void LaneRow::mouseDown (const MouseEvent&) { if (onSelect) onSelect (idx); }

void LaneRow::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto col = ui::laneColour (idx);
    const bool on = proc.apvts.getRawParameterValue (ids::lane (idx, "on"))->load() > 0.5f;
    g.setColour (selected ? ui::panel2().brighter (0.08f) : ui::panel()); g.fillRoundedRectangle (r, 6.0f);
    if (selected) { g.setColour (col); g.drawRoundedRectangle (r, 6.0f, 1.5f); }

    const auto tgt = (pm::Target) (int) proc.apvts.getRawParameterValue (ids::lane (idx, "target"))->load();
    const int cc = (int) proc.apvts.getRawParameterValue (ids::lane (idx, "cc"))->load();
    const int fol = followOf (proc, idx);
    g.setColour (on ? col : ui::dim()); g.setFont (ui::font (13.0f, true));
    g.drawText (String (idx + 1) + "  " + pm::targetName (tgt), 32, 4, 140, 16, Justification::left);
    g.setColour (ui::dim()); g.setFont (ui::font (10.5f));
    String sub = pm::lengthName (jlimit (0, 8, (int) proc.apvts.getRawParameterValue (ids::lane (fol >= 0 ? fol : idx, "len"))->load()));
    if (fol >= 0) sub << "  copy of " << (fol + 1);
    if (cc > 0) sub << "  CC" << cc;
    g.drawText (sub, 32, 21, 160, 14, Justification::left);

    // mini curve
    auto m = Rectangle<float> (150.0f, 6.0f, r.getWidth() - 156.0f, r.getHeight() - 12.0f);
    g.setColour (ui::bg()); g.fillRoundedRectangle (m, 3.0f);
    const auto& s = proc.getShape (fol >= 0 ? fol : idx);
    Path p;
    for (int i = 0; i <= 60; ++i)
    {
        const float x = (float) i / 60.0f;
        float y = s.eval (jmin (x, 0.9999f));
        if (laneInverted (proc, idx)) y = 1.0f - y;
        const float px = m.getX() + x * m.getWidth(), py = m.getBottom() - 2 - y * (m.getHeight() - 4);
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    float fs = 1.0f; int fe = 0;
    if (laneFill (proc, idx, fs, fe))
    { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect (m.withTrimmedLeft (fs * m.getWidth())); }
    g.setColour ((on ? col : ui::dim()).withAlpha (0.9f)); g.strokePath (p, PathStrokeType (1.4f));
    if (on)
    {
        const float pos = proc.uiLanePos (idx);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.drawVerticalLine ((int) (m.getX() + pos * m.getWidth()), m.getY(), m.getBottom());
        // value meter
        const float v = proc.uiLaneValue (idx);
        g.setColour (col.withAlpha (0.8f));
        g.fillRect (r.getRight() - 4.0f, r.getBottom() - 4.0f - v * (r.getHeight() - 8.0f), 2.5f, v * (r.getHeight() - 8.0f));
    }
}

// =====================================================================
// DragMidi
// =====================================================================

void DragMidi::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (ui::accent().withAlpha (isMouseOver() ? 0.3f : 0.18f)); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (ui::accent()); g.drawRoundedRectangle (r, 6.0f, 1.2f);
    g.setFont (ui::font (13.0f, true));
    g.drawText ("DRAG MIDI CC CLIP  >>", getLocalBounds(), Justification::centred);
}

void DragMidi::mouseDrag (const MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 6) return;
    started = true;
    String msg;
    auto f = proc.exportMidiFile (bars, 0.0, msg);
    if (onStatus) onStatus (msg);
    if (f.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

// =====================================================================
// Editor
// =====================================================================

void PsyMotionEditor::setupKnob (Knob& k, const String& name, const String& tip)
{
    k.s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
    k.s.setTooltip (tip);
    addAndMakeVisible (k.s);
    k.l.setText (name, dontSendNotification);
    k.l.setJustificationType (Justification::centred);
    k.l.setColour (Label::textColourId, ui::dim());
    addAndMakeVisible (k.l);
}

void PsyMotionEditor::setupCombo (ComboBox& c, const StringArray& items)
{
    c.addItemList (items, 1);
    addAndMakeVisible (c);
}

PsyMotionEditor::PsyMotionEditor (PsyMotionProcessor& p)
    : AudioProcessorEditor (&p), proc (p), laneEditor (p), dragMidi (p)
{
    setLookAndFeel (&look);
    using SA = APVTS::SliderAttachment; using CA = APVTS::ComboBoxAttachment; using BA = APVTS::ButtonAttachment;

    // ---- header ----
    StringArray chans, styles;
    for (int i = 0; i < (int) pm::Channel::Count; ++i) chans.add (pm::channelName ((pm::Channel) i));
    for (int i = 0; i < (int) pm::Style::Count; ++i) styles.add (pm::styleName ((pm::Style) i));
    setupCombo (channelBox, chans); setupCombo (styleBox, styles);
    channelBox.setSelectedItemIndex ((int) proc.kitChannel(), dontSendNotification);
    styleBox.setSelectedItemIndex ((int) proc.kitStyle(), dontSendNotification);
    channelBox.setTooltip ("Which channel this plugin sits on");
    styleBox.setTooltip ("Style of the movement");
    addAndMakeVisible (loadKitBtn); addAndMakeVisible (diceBtn); addAndMakeVisible (undoBtn);
    loadKitBtn.setTooltip ("Load the kit for this channel and style (replaces all 8 lanes)");
    diceBtn.setTooltip ("Same kit, new random patterns");
    undoBtn.setTooltip ("Undo the last change on the selected lane");
    loadKitBtn.onClick = [this] { proc.loadKit ((pm::Channel) channelBox.getSelectedItemIndex(), (pm::Style) styleBox.getSelectedItemIndex(), proc.kitSeed()); selectLane (proc.selectedLane); };
    diceBtn.onClick = [this] { proc.loadKit ((pm::Channel) channelBox.getSelectedItemIndex(), (pm::Style) styleBox.getSelectedItemIndex(), (uint32_t) Random::getSystemRandom().nextInt (1 << 30) + 1u); selectLane (proc.selectedLane); };
    undoBtn.onClick = [this] { proc.undo (proc.selectedLane); laneEditor.repaint(); };

    setupKnob (intensityK, "INTENSITY", "Scales every lane toward 'no effect'. 0% = dry movement off");
    setupKnob (mixK, "MIX", "Dry/wet of the whole plugin");
    setupKnob (outputK, "OUTPUT");
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "intensity", intensityK.s));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "mix", mixK.s));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "output", outputK.s));

    // ---- lane rows ----
    for (int i = 0; i < pm::kNumLanes; ++i)
    {
        rows[(size_t) i] = std::make_unique<LaneRow> (proc, i);
        rows[(size_t) i]->onSelect = [this] (int l) { selectLane (l); };
        addAndMakeVisible (*rows[(size_t) i]);
    }

    // ---- lane editor ----
    addAndMakeVisible (laneEditor);
    laneEditor.onEdited = [this] { rows[(size_t) proc.selectedLane]->repaint(); };
    setupCombo (gridBox, { "Grid 1/4", "Grid 1/8", "Grid 1/16", "Grid 1/32" });
    gridBox.setSelectedItemIndex (2, dontSendNotification);
    gridBox.onChange = [this] { static const int g[] = { 4, 8, 16, 32 }; laneEditor.setGrid (g[jlimit (0, 3, gridBox.getSelectedItemIndex())]); };
    addAndMakeVisible (snapBtn); addAndMakeVisible (drawBtn);
    snapBtn.setToggleState (true, dontSendNotification);
    snapBtn.onClick = [this] { laneEditor.setSnap (snapBtn.getToggleState()); };
    drawBtn.onClick = [this] { laneEditor.setDrawMode (drawBtn.getToggleState()); laneEditor.repaint(); };

    // ---- generators ----
    for (int g = 0; g < (int) pm::GenType::Count; ++g)
    {
        auto& b = genBtns[(size_t) g];
        b.setButtonText (pm::genName ((pm::GenType) g));
        b.setClickingTogglesState (false);
        b.onClick = [this, g]
        {
            auto& gp = proc.genFor (proc.selectedLane);
            const bool same = gp.type == (pm::GenType) g;
            gp.type = (pm::GenType) g;
            if (! same)
            {
                // sensible default rate per generator
                if (g <= (int) pm::GenType::Square) gp.rate = 1;
                else if (g == (int) pm::GenType::Duck) gp.rate = 4;
                else if (g == (int) pm::GenType::SampleHold) gp.rate = 8;
                else if (g == (int) pm::GenType::Chaos || g == (int) pm::GenType::Build || g == (int) pm::GenType::Accel || g == (int) pm::GenType::Flat) gp.rate = 1;
                else gp.rate = 16;
            }
            else gp.seed += 1;   // clicking the same generator again = new variation
            proc.generateLane (proc.selectedLane);
            refreshGenControls();
            laneEditor.repaint();
        };
        addAndMakeVisible (b);
    }
    setupKnob (rateK, "RATE", "Shapes: cycles per lane. Step types: steps per bar (4, 8, 16, 32). Chaos: speed");
    setupKnob (densK, "DENSITY", "How busy: more hits, more jumps, more accents");
    setupKnob (varK, "VARIATION", "Generator-specific: curve, gate length, smoothness, decay");
    rateK.s.setRange (1.0, 32.0, 1.0);
    densK.s.setRange (0.0, 1.0, 0.01);
    varK.s.setRange (0.0, 1.0, 0.01);
    for (auto* k : { &rateK, &densK, &varK })
    {
        k->s.onDragStart = [this] { proc.pushUndo (proc.selectedLane); genDragging = true; };
        k->s.onDragEnd = [this] { genDragging = false; };
        k->s.onValueChange = [this]
        {
            auto& gp = proc.genFor (proc.selectedLane);
            gp.rate = (float) rateK.s.getValue();
            gp.density = (float) densK.s.getValue();
            gp.variation = (float) varK.s.getValue();
            proc.generateLane (proc.selectedLane, ! genDragging);
            laneEditor.repaint();
        };
    }
    addAndMakeVisible (mutateBtn); addAndMakeVisible (seedBtn);
    mutateBtn.setTooltip ("Nudge every point a little (keeps the timing)");
    seedBtn.setTooltip ("Same generator, new random pattern");
    mutateBtn.onClick = [this] { proc.mutateLane (proc.selectedLane, 0.25f); laneEditor.repaint(); };
    seedBtn.onClick = [this] { proc.newSeed (proc.selectedLane); laneEditor.repaint(); };
    genInfo.setColour (Label::textColourId, ui::dim());
    genInfo.setFont (ui::font (11.5f));
    addAndMakeVisible (genInfo);

    // ---- lane settings ----
    laneTitle.setFont (ui::font (15.0f, true));
    addAndMakeVisible (laneTitle);
    addAndMakeVisible (laneOnBtn); addAndMakeVisible (invBtn);
    StringArray tg; for (int i = 0; i < (int) pm::Target::Count; ++i) tg.add (pm::targetName ((pm::Target) i));
    setupCombo (targetBox, tg);
    StringArray lens; for (int i = 0; i < 9; ++i) lens.add (pm::lengthName (i));
    setupCombo (lenBox, lens);
    lenBox.setTooltip ("Lane length. The shape stretches; click the generator again to re-fit its step grid");
    setupCombo (fillEveryBox, { "Fill: off", "Fill every repeat", "Fill every 2", "Fill every 4", "Fill every 8", "Fill every 16" });
    StringArray ft; for (int i = 0; i < (int) pm::FillType::Count; ++i) ft.add (pm::fillName ((pm::FillType) i));
    setupCombo (fillTypeBox, ft);
    setupCombo (fillLenBox, { "1/16 note", "1/8 note", "1 beat", "2 beats", "1 bar" });
    StringArray fol { "Own shape" }; for (int i = 0; i < pm::kNumLanes; ++i) fol.add ("Copy lane " + String (i + 1));
    setupCombo (followBox, fol);
    fillEveryBox.setTooltip ("Phrase fill: changes the end of the lane every N repeats (kick roll, delay throw, drop...)");
    followBox.setTooltip ("Use another lane's shape (e.g. send the cutoff movement as MIDI CC too)");
    for (auto* s : { &minS, &maxS })
    {
        s->setRange (0.0, 1.0);
        addAndMakeVisible (*s);
        s->setColour (Slider::trackColourId, ui::laneColour (0));
    }
    for (auto* l : { &minInfo, &maxInfo, &targetL, &lenL, &fillL, &followL, &ccL })
    {
        l->setColour (Label::textColourId, ui::dim());
        addAndMakeVisible (*l);
    }
    targetL.setText ("Target", dontSendNotification);
    lenL.setText ("Length", dontSendNotification);
    fillL.setText ("Phrase fill", dontSendNotification);
    followL.setText ("Shape", dontSendNotification);
    ccL.setText ("MIDI CC", dontSendNotification);
    setupKnob (phaseK, "PHASE", "Shift the lane in time");
    setupKnob (smoothK, "SMOOTH", "Glide between values. Low = snappy (gates), high = soft (pads)");
    setupKnob (evolveK, "EVOLVE", "Every repeat is a little different");
    ccS.setRange (0, 119, 1);
    ccS.setTextBoxStyle (Slider::TextBoxLeft, false, 50, 22);
    ccS.setTooltip ("MIDI CC number for this lane (drag-out clip and the MIDI version). 0 = off");
    addAndMakeVisible (ccS);

    // ---- global ----
    setupCombo (filterModeBox, { "Low-pass", "Band-pass", "High-pass" });
    StringArray dl; for (int i = 0; i < 8; ++i) dl.add (pm::delayName (i));
    setupCombo (delayBox, dl);
    filterL.setText ("FILTER", dontSendNotification); delayL.setText ("DELAY", dontSendNotification);
    for (auto* l : { &filterL, &delayL }) { l->setFont (ui::font (12.0f, true)); l->setColour (Label::textColourId, ui::dim()); addAndMakeVisible (*l); }
    setupKnob (cutoffK, "CUTOFF", "Base cutoff when only Resonance is moving");
    setupKnob (resoK, "RESO", "Base resonance when no lane moves it");
    setupKnob (fbK, "FEEDBACK");
    setupKnob (retK, "RETURN", "Delay level");
    setupKnob (subHzK, "SUB HZ", "Below this, stereo width is removed");
    addAndMakeVisible (subMonoBtn); addAndMakeVisible (freeRunBtn); addAndMakeVisible (safetyBtn);
    subMonoBtn.setTooltip ("Keep the low end mono (recommended on bass, pads and groups)");
    freeRunBtn.setTooltip ("Keep moving when the song is stopped (to audition)");
    safetyBtn.setTooltip ("Soft-clip only above -1 dBFS so a resonant sweep cannot blow up");
    globalCombos.push_back (std::make_unique<CA> (proc.apvts, "filterMode", filterModeBox));
    globalCombos.push_back (std::make_unique<CA> (proc.apvts, "delayTime", delayBox));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "baseCutoff", cutoffK.s));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "baseReso", resoK.s));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "delayFeedback", fbK.s));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "delayReturn", retK.s));
    globalSliders.push_back (std::make_unique<SA> (proc.apvts, "subMonoHz", subHzK.s));
    globalButtons.push_back (std::make_unique<BA> (proc.apvts, "subMono", subMonoBtn));
    globalButtons.push_back (std::make_unique<BA> (proc.apvts, "freeRun", freeRunBtn));
    globalButtons.push_back (std::make_unique<BA> (proc.apvts, "safety", safetyBtn));

    // ---- export ----
    addAndMakeVisible (dragMidi);
    setupCombo (barsBox, { "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars", "64 bars" });
    barsBox.setSelectedItemIndex (3, dontSendNotification);
    barsBox.onChange = [this] { static const double b[] = { 1, 2, 4, 8, 16, 32, 64 }; dragMidi.bars = b[jlimit (0, 6, barsBox.getSelectedItemIndex())]; };
    dragMidi.onStatus = [this] (const String& s) { status.setText (s, dontSendNotification); };
    addAndMakeVisible (saveBtn);
    saveBtn.setTooltip ("Save the CC clip to Documents/SHAMAN APE/PsyMotion MIDI and show it");
    saveBtn.onClick = [this]
    {
        String msg;
        auto f = proc.exportMidiFile (dragMidi.bars, 0.0, msg);
        status.setText (f.existsAsFile() ? "Saved: " + f.getFileName() : msg, dontSendNotification);
        if (f.existsAsFile()) f.revealToUser();
    };
    status.setColour (Label::textColourId, ui::dim());
    status.setFont (ui::font (11.5f));
    addAndMakeVisible (status);

    setSize (1180, 760);
    selectLane (proc.selectedLane);
    startTimerHz (30);
}

PsyMotionEditor::~PsyMotionEditor()
{
    laneSliders.clear(); laneCombos.clear(); laneButtons.clear();
    globalSliders.clear(); globalCombos.clear(); globalButtons.clear();
    setLookAndFeel (nullptr);
}

void PsyMotionEditor::selectLane (int l)
{
    proc.selectedLane = jlimit (0, pm::kNumLanes - 1, l);
    for (int i = 0; i < pm::kNumLanes; ++i) { rows[(size_t) i]->selected = (i == proc.selectedLane); rows[(size_t) i]->repaint(); }
    laneEditor.setLane (proc.selectedLane);
    attachLane();
    refreshGenControls();
    const auto col = ui::laneColour (proc.selectedLane);
    laneTitle.setText ("LANE " + String (proc.selectedLane + 1), dontSendNotification);
    laneTitle.setColour (Label::textColourId, col);
    for (auto* s : { &minS, &maxS }) s->setColour (Slider::trackColourId, col);
    for (auto* k : { &phaseK, &smoothK, &evolveK }) k->s.setColour (Slider::rotarySliderFillColourId, col);
    timerCallback();
}

void PsyMotionEditor::attachLane()
{
    using SA = APVTS::SliderAttachment; using CA = APVTS::ComboBoxAttachment; using BA = APVTS::ButtonAttachment;
    laneSliders.clear(); laneCombos.clear(); laneButtons.clear();
    const int i = proc.selectedLane;
    laneButtons.push_back (std::make_unique<BA> (proc.apvts, ids::lane (i, "on"), laneOnBtn));
    laneButtons.push_back (std::make_unique<BA> (proc.apvts, ids::lane (i, "inv"), invBtn));
    laneCombos.push_back (std::make_unique<CA> (proc.apvts, ids::lane (i, "target"), targetBox));
    laneCombos.push_back (std::make_unique<CA> (proc.apvts, ids::lane (i, "len"), lenBox));
    laneCombos.push_back (std::make_unique<CA> (proc.apvts, ids::lane (i, "fillEvery"), fillEveryBox));
    laneCombos.push_back (std::make_unique<CA> (proc.apvts, ids::lane (i, "fillType"), fillTypeBox));
    laneCombos.push_back (std::make_unique<CA> (proc.apvts, ids::lane (i, "fillLen"), fillLenBox));
    laneCombos.push_back (std::make_unique<CA> (proc.apvts, ids::lane (i, "follow"), followBox));
    laneSliders.push_back (std::make_unique<SA> (proc.apvts, ids::lane (i, "min"), minS));
    laneSliders.push_back (std::make_unique<SA> (proc.apvts, ids::lane (i, "max"), maxS));
    laneSliders.push_back (std::make_unique<SA> (proc.apvts, ids::lane (i, "phase"), phaseK.s));
    laneSliders.push_back (std::make_unique<SA> (proc.apvts, ids::lane (i, "smooth"), smoothK.s));
    laneSliders.push_back (std::make_unique<SA> (proc.apvts, ids::lane (i, "evolve"), evolveK.s));
    laneSliders.push_back (std::make_unique<SA> (proc.apvts, ids::lane (i, "cc"), ccS));
    ccS.updateText();
}

void PsyMotionEditor::refreshGenControls()
{
    const auto& gp = proc.genFor (proc.selectedLane);
    rateK.s.setValue (gp.rate, dontSendNotification);
    densK.s.setValue (gp.density, dontSendNotification);
    varK.s.setValue (gp.variation, dontSendNotification);
    for (int g = 0; g < (int) pm::GenType::Count; ++g) genBtns[(size_t) g].setToggleState (g == (int) gp.type, dontSendNotification);
    genInfo.setText ("Generator: " + String (pm::genName (gp.type)) + "  (seed " + String ((int) gp.seed) + ")  -  click it again for a new variation",
                     dontSendNotification);
}

String PsyMotionEditor::physicalText (pm::Target t, float v) const
{
    switch (t)
    {
        case pm::Target::Volume:    return v <= 0.0001f ? String ("-inf dB") : String (Decibels::gainToDecibels (v), 1) + " dB";
        case pm::Target::Cutoff:    { const float hz = pm::cutoffHz (v); return hz >= 1000.0f ? String (hz / 1000.0f, 2) + " kHz" : String (roundToInt (hz)) + " Hz"; }
        case pm::Target::Resonance: return "Q " + String (pm::resoQ (v), 1);
        case pm::Target::Pan:       { const float p = pm::panPos (v); return std::abs (p) < 0.02f ? String ("C") : String (roundToInt (std::abs (p) * 100)) + (p < 0 ? " L" : " R"); }
        case pm::Target::Width:     return String (roundToInt (pm::widthAmount (v) * 100)) + "% width";
        case pm::Target::Drive:     return "+" + String (pm::driveDb (v), 1) + " dB drive";
        case pm::Target::DelaySend: return String (roundToInt (v * 100)) + "% send";
        case pm::Target::Crush:     return String (roundToInt (v * 100)) + "% crush";
        default:                    return "CC " + String (roundToInt (v * 127));
    }
}

void PsyMotionEditor::timerCallback()
{
    for (auto& r : rows) r->repaint();
    laneEditor.repaint();
    const int i = proc.selectedLane;
    const auto t = (pm::Target) targetBox.getSelectedItemIndex();
    minInfo.setText ("Min  " + physicalText (t, (float) minS.getValue()), dontSendNotification);
    maxInfo.setText ("Max  " + physicalText (t, (float) maxS.getValue()), dontSendNotification);
    ignoreUnused (i);
}

void PsyMotionEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg());
    // header
    auto h = getLocalBounds().removeFromTop (64);
    g.setGradientFill (ColourGradient (ui::panel2(), 0, 0, ui::bg(), 0, 64, false));
    g.fillRect (h);
    g.setColour (ui::accent()); g.setFont (ui::font (26.0f, true));
    g.drawText ("PsyMotion", 16, 8, 200, 30, Justification::left);
    g.setColour (ui::dim()); g.setFont (ui::font (11.0f, true));
    g.drawText (String ("SHAMAN APE  /  ") + (PSYMOTION_MIDI ? "MIDI CC version" : "Audio FX version"), 18, 38, 260, 14, Justification::left);

    // panels
    g.setColour (ui::panel());
    g.fillRoundedRectangle (Rectangle<float> (898.0f, 74.0f, 272.0f, 494.0f), 8.0f);
    g.fillRoundedRectangle (Rectangle<float> (270.0f, 416.0f, 620.0f, 152.0f), 8.0f);
    g.fillRoundedRectangle (Rectangle<float> (10.0f, 578.0f, 1160.0f, 172.0f), 8.0f);
    g.setColour (ui::dim()); g.setFont (ui::font (12.0f, true));
    g.drawText ("GENERATE", 282, 420, 100, 14, Justification::left);
    g.drawText ("EXPORT TO DAW", 880, 584, 200, 14, Justification::left);
}

void PsyMotionEditor::layoutKnob (Knob& k, Rectangle<int> r)
{
    k.l.setBounds (r.removeFromTop (14));
    k.s.setBounds (r);
}

void PsyMotionEditor::resized()
{
    // header
    channelBox.setBounds (290, 18, 150, 28);
    styleBox.setBounds (446, 18, 120, 28);
    loadKitBtn.setBounds (572, 18, 86, 28);
    diceBtn.setBounds (664, 18, 64, 28);
    undoBtn.setBounds (734, 18, 64, 28);
    layoutKnob (intensityK, { 930, 2, 74, 60 });
    layoutKnob (mixK, { 1010, 2, 74, 60 });
    layoutKnob (outputK, { 1090, 2, 74, 60 });

    // lane rows
    for (int i = 0; i < pm::kNumLanes; ++i) rows[(size_t) i]->setBounds (10, 74 + i * 62, 252, 58);

    // lane editor + tools
    laneEditor.setBounds (270, 74, 620, 304);
    gridBox.setBounds (270, 384, 110, 26);
    snapBtn.setBounds (388, 384, 70, 26);
    drawBtn.setBounds (462, 384, 110, 26);

    // generators: 2 rows of 8
    for (int g = 0; g < (int) pm::GenType::Count; ++g)
        genBtns[(size_t) g].setBounds (280 + (g % 8) * 75, 438 + (g / 8) * 30, 72, 26);
    layoutKnob (rateK, { 280, 500, 70, 62 });
    layoutKnob (densK, { 352, 500, 70, 62 });
    layoutKnob (varK, { 424, 500, 70, 62 });
    mutateBtn.setBounds (504, 514, 90, 26);
    seedBtn.setBounds (600, 514, 90, 26);
    genInfo.setBounds (504, 542, 380, 20);

    // lane settings (right)
    int x = 910, y = 82, w = 248;
    laneTitle.setBounds (x, y, 100, 22); laneOnBtn.setBounds (x + 100, y, 80, 22); invBtn.setBounds (x + 180, y, 70, 22); y += 30;
    targetL.setBounds (x, y, 60, 24); targetBox.setBounds (x + 62, y, w - 62, 24); y += 30;
    minInfo.setBounds (x, y, w, 16); y += 16; minS.setBounds (x, y, w, 20); y += 24;
    maxInfo.setBounds (x, y, w, 16); y += 16; maxS.setBounds (x, y, w, 20); y += 28;
    lenL.setBounds (x, y, 60, 24); lenBox.setBounds (x + 62, y, w - 62, 24); y += 30;
    followL.setBounds (x, y, 60, 24); followBox.setBounds (x + 62, y, w - 62, 24); y += 32;
    layoutKnob (phaseK, { x, y, 78, 66 }); layoutKnob (smoothK, { x + 84, y, 78, 66 }); layoutKnob (evolveK, { x + 168, y, 78, 66 }); y += 72;
    fillL.setBounds (x, y, w, 16); y += 18;
    fillEveryBox.setBounds (x, y, w, 24); y += 28;
    fillTypeBox.setBounds (x, y, 120, 24); fillLenBox.setBounds (x + 126, y, w - 126, 24); y += 32;
    ccL.setBounds (x, y, 60, 24); ccS.setBounds (x + 62, y, 140, 24);

    // global strip
    filterL.setBounds (24, 586, 80, 16);
    filterModeBox.setBounds (24, 606, 120, 26);
    layoutKnob (cutoffK, { 150, 588, 74, 64 });
    layoutKnob (resoK, { 228, 588, 74, 64 });
    delayL.setBounds (320, 586, 80, 16);
    delayBox.setBounds (320, 606, 90, 26);
    layoutKnob (fbK, { 416, 588, 74, 64 });
    layoutKnob (retK, { 494, 588, 74, 64 });
    subMonoBtn.setBounds (590, 600, 100, 24);
    layoutKnob (subHzK, { 690, 588, 74, 64 });
    freeRunBtn.setBounds (24, 670, 160, 24);
    safetyBtn.setBounds (190, 670, 120, 24);

    dragMidi.setBounds (880, 606, 280, 44);
    barsBox.setBounds (880, 656, 110, 26);
    saveBtn.setBounds (996, 656, 164, 26);
    status.setBounds (880, 690, 280, 40);
}
