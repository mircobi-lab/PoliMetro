#include "PluginEditor.h"
#include "MBStudioAccess.h"

#include <cmath>

namespace ui = mbstudio::ui;
namespace C = mbstudio::ui::colours;
using namespace pm;

namespace
{
juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

juce::String lenText (int steps)
{
    // in battiti, con la virgola per i sedicesimi che avanzano (21 passi = 5,25 battiti)
    if (steps % 4 == 0) return juce::String (steps / 4) + (steps == 4 ? " BATTITO" : " BATTITI");
    return juce::String ((double) steps / 4.0, 2).trimCharactersAtEnd ("0").replaceCharacter ('.', ',') + " BATTITI";
}

// gruppi di voci per le corsie: cassa, colpi (clap rim tom perc), metalli (hat e ride)
int laneOf (int v) { return v == Kick ? 0 : (v == HatC || v == HatO || v == Ride) ? 2 : 1; }
}

//==============================================================================
void PolyDisplay::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    ui::paintRecess (g, area, 4.f);
    const auto& pt = proc.editPattern();
    const int dLen = proc.drumLen(), bLen = proc.bassLen();
    const int cycle = juce::jmax (1, lcm (dLen, bLen));
    const bool running = proc.isRunning();
    const long long k = proc.currentStep();
    const int posInCycle = running && k >= 0 ? Engine::wrap (k, cycle) : -1;

    // finestra: tutto il ciclo se sta in 128 sedicesimi (32 battiti), altrimenti 128 alla volta
    const int win = juce::jmin (cycle, 128);
    const int winStart = posInCycle >= 0 ? (posInCycle / win) * win : 0;
    const float x0 = 118.f, x1 = area.getRight() - 16.f;
    const float sw = (x1 - x0) / (float) win;

    // titoli
    ui::paintPrinted (g, { 14.f, 8.f, 100.f, 20.f }, "BATTERIA", 20.f, juce::Justification::centredLeft, C::ledBlue);
    ui::paintPrinted (g, { 14.f, 88.f, 100.f, 20.f }, "BASSO", 20.f, juce::Justification::centredLeft, C::ledGreen);
    g.setFont (ui::Fonts::label (14.f));
    g.setColour (C::printDim);
    g.drawText (juce::String (dLen) + " PASSI", 14, 28, 100, 16, juce::Justification::centredLeft);
    g.drawText (lenText (bLen), 14, 108, 100, 16, juce::Justification::centredLeft);
    // in alto a destra: quanto manca al riallineo e posizione battuta.battito
    g.setFont (ui::Fonts::bold (15.f));
    g.setColour (running ? C::ledGreen : C::printDim);
    juce::String where = running ? "RIALLINEO TRA " + lenText (proc.stepsToRealign()) : juce::String ("FERMO");
    if (running && k >= 0) where += "      " + juce::String (k / 16 + 1) + "." + juce::String ((k / 4) % 4 + 1);
    g.drawText (where, (int) x1 - 420, 4, 420, 18, juce::Justification::centredRight);

    const float dTop = 30.f, laneH = 12.f, bTop = 92.f, bH = 40.f;
    // griglia dei battiti e delle battute
    for (int s = 0; s <= win; ++s)
    {
        const int abs = winStart + s;
        if (abs % 4 != 0) continue;
        const float x = x0 + (float) s * sw;
        g.setColour (abs % 16 == 0 ? C::recessEdge.brighter (0.4f) : C::recessEdge);
        g.drawVerticalLine ((int) x, dTop - 4.f, bTop + bH + 2.f);
    }
    // batteria: tre corsie
    for (int s = 0; s < win; ++s)
    {
        const int abs = winStart + s;
        const int di = Engine::wrap (abs, dLen);
        const bool past = posInCycle < 0 || abs <= posInCycle;
        for (int v = 0; v < NumVoices; ++v)
        {
            const int val = pt.drum[v][di].load();
            if (val == 0 || proc.param (pmid::voice (v, "mute")) > 0.5f) continue;
            const float y = dTop + (float) laneOf (v) * (laneH + 6.f);
            auto col = C::ledBlue.withMultipliedBrightness (laneOf (v) == 0 ? 1.f : 0.85f);
            if (! past) col = col.withMultipliedAlpha (0.45f);
            if (val == 2) col = col.brighter (0.3f);
            g.setColour (col);
            g.fillRoundedRectangle (x0 + (float) s * sw + 1.f, y, juce::jmax (2.f, sw - 2.f), laneH, 2.f);
        }
        if (di == 0)
        {
            g.setColour (C::ledBlue.withAlpha (0.6f));
            g.drawVerticalLine ((int) (x0 + (float) s * sw), dTop - 6.f, dTop + 3 * (laneH + 6.f));
        }
    }
    // basso: blocchi alti secondo la nota, START all'inizio di ogni giro
    bool startLabelled = false;
    for (int s = 0; s < win; ++s)
    {
        const int abs = winStart + s;
        const int bi = Engine::wrap (abs, bLen);
        const bool past = posInCycle < 0 || abs <= posInCycle;
        if (pt.bassOn[bi].load() && proc.param ("b_mute") < 0.5f)
        {
            const int deg = pt.bassDeg[bi].load();
            const float y = bTop + bH - 8.f - (float) deg / (float) MaxDegree * (bH - 12.f);
            int len = 1;
            if (pt.bassSlide[bi].load() && pt.bassOn[Engine::wrap (abs + 1, bLen)].load()) len = 2;
            auto col = C::ledGreen;
            if (! past) col = col.withMultipliedAlpha (0.4f);
            if (pt.bassAcc[bi].load()) col = col.brighter (0.35f);
            g.setColour (col);
            g.fillRoundedRectangle (x0 + (float) s * sw + 1.f, y, juce::jmax (2.f, sw * (float) len - 2.f), 7.f, 2.f);
        }
        if (bi == 0)
        {
            const float x = x0 + (float) s * sw;
            g.setColour (C::ledAmber.withAlpha (abs == posInCycle || ! startLabelled ? 0.9f : 0.45f));
            g.drawVerticalLine ((int) x, bTop - 2.f, bTop + bH + 4.f);
            juce::Path tri;
            tri.addTriangle (x - 4.f, bTop - 8.f, x + 4.f, bTop - 8.f, x, bTop - 2.f);
            g.fillPath (tri);
            if (! startLabelled && (posInCycle < 0 || abs > posInCycle))
            {
                g.setFont (ui::Fonts::label (13.f));
                g.drawText ("START", (int) x + 4, (int) bTop + (int) bH + 2, 50, 14, juce::Justification::centredLeft);
                startLabelled = true;
            }
        }
    }
    // testina
    if (posInCycle >= 0)
    {
        const float x = x0 + (float) (posInCycle - winStart) * sw + sw * 0.5f;
        g.setColour (C::print);
        g.drawLine (x, dTop - 8.f, x, bTop + bH + 2.f, 1.5f);
    }

    // contatori come nell'idea di partenza: 4/4 contro il loop del basso
    const float cy = area.getBottom() - 32.f;
    auto counter = [&] (float x, const juce::String& label, int beats, int current, juce::Colour col) -> float
    {
        g.setColour (col);
        g.setFont (ui::Fonts::display (20.f));
        g.drawText (label, (int) x, (int) cy, 90, 24, juce::Justification::centredLeft);
        x += 92.f;
        const float bw = juce::jmin (30.f, 380.f / (float) juce::jmax (1, beats));
        for (int b = 0; b < beats; ++b)
        {
            const juce::Rectangle<float> r (x + (float) b * bw, cy, bw - 4.f, 24.f);
            if (b == current) { g.setColour (col); g.fillRoundedRectangle (r, 3.f); g.setColour (C::chipText); }
            else { g.setColour (C::key); g.fillRoundedRectangle (r, 3.f); g.setColour (C::printDim); }
            g.setFont (ui::Fonts::bold (14.f));
            g.drawText (juce::String (b + 1), r, juce::Justification::centred);
        }
        return x + (float) beats * bw + 24.f;
    };
    const int dBeats = (dLen + 3) / 4, bBeats = (bLen + 3) / 4;
    float cx = counter (14.f, dLen == 16 ? "4/4" : "BATT. " + juce::String (dBeats), dBeats, posInCycle >= 0 ? Engine::wrap (k, dLen) / 4 : -1, C::ledBlue);
    cx = counter (juce::jmax (cx, 260.f), "LOOP " + juce::String (bBeats), bBeats, posInCycle >= 0 ? Engine::wrap (k, bLen) / 4 : -1, C::ledGreen);
    g.setColour (C::print);
    g.setFont (ui::Fonts::display (22.f));
    const float tx = juce::jmax (cx, area.getRight() - 400.f);
    g.drawFittedText ("STESSO ALLINEAMENTO OGNI " + lenText (cycle), (int) tx, (int) cy, (int) (area.getRight() - tx - 14.f), 24, juce::Justification::centredRight, 1, 0.7f);
}

//==============================================================================
juce::Rectangle<float> StepGrid::cell (int row, int col) const
{
    const float w = (float) (getWidth() - labelW - 4) / (float) columns;
    const float gap = (col % 4 == 0) ? 3.f : 1.f;
    return { (float) labelW + (float) col * w + gap, (float) rowY (row) + 1.f, w - gap - 1.f, (float) rowHeight (row) - 2.f };
}

int StepGrid::rowAt (int y) const
{
    for (int r = 0; r <= NumVoices; ++r) if (y >= rowY (r) && y < rowY (r) + rowHeight (r)) return r;
    return -1;
}

int StepGrid::colAt (int x) const
{
    if (x < labelW) return -1;
    const float w = (float) (getWidth() - labelW - 4) / (float) columns;
    return juce::jlimit (0, columns - 1, (int) ((float) (x - labelW) / w));
}

void StepGrid::paint (juce::Graphics& g)
{
    const auto& pt = proc.editPattern();
    const int dLen = proc.drumLen(), bLen = proc.bassLen();
    const bool running = proc.isRunning();
    const long long k = proc.currentStep();
    const int di = running && k >= 0 ? Engine::wrap (k, dLen) : -1;
    const int bi = running && k >= 0 ? Engine::wrap (k, bLen) : -1;
    for (int r = 0; r <= NumVoices; ++r)
    {
        const bool bassRow = r == NumVoices;
        const juce::Rectangle<float> lab (2.f, (float) rowY (r) + 1.f, (float) labelW - 8.f, (float) rowHeight (r) - 2.f);
        const bool selected = ! bassRow && r == proc.selectedVoice;
        const bool muted = bassRow ? proc.param ("b_mute") > 0.5f : proc.param (pmid::voice (r, "mute")) > 0.5f;
        if (selected) ui::paintChip (g, lab.reduced (0, 2), U (voiceName (r)), 14.f);
        else
        {
            g.setColour (muted ? C::printDim.withAlpha (0.6f) : (bassRow ? C::ledGreen : C::print));
            g.setFont (bassRow ? ui::Fonts::display (20.f) : ui::Fonts::label (14.f));
            g.drawText (bassRow ? juce::String ("BASSO") : U (voiceName (r)), lab.reduced (4, 0), juce::Justification::centredLeft);
        }
        if (muted) ui::paintLed (g, { lab.getRight() - 4.f, lab.getCentreY() }, 3.f, C::ledRed, 1.f);
        const int len = bassRow ? bLen : dLen;
        const int head = bassRow ? bi : di;
        for (int c = 0; c < columns; ++c)
        {
            const int s = view + c;
            const auto rc = cell (r, c);
            if (s >= len)
            {
                g.setColour (C::recess);
                g.fillRect (rc);
                continue;
            }
            const bool on = bassRow ? pt.bassOn[s].load() != 0 : pt.drum[r][s].load() != 0;
            const bool acc = bassRow ? pt.bassAcc[s].load() != 0 : pt.drum[r][s].load() == 2;
            const auto ledCol = bassRow ? C::ledGreen : C::ledBlue;
            if (on)
            {
                g.setColour (acc ? ledCol.brighter (0.45f) : ledCol.withMultipliedBrightness (0.85f));
                g.fillRoundedRectangle (rc, 2.f);
                if (acc) { g.setColour (C::ledAmber); g.fillRect (rc.withHeight (3.f)); }
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (C::keyTop, 0, rc.getY(), C::key, 0, rc.getBottom(), false));
                g.fillRoundedRectangle (rc, 2.f);
                g.setColour (C::keyEdge.withAlpha (0.6f));
                g.drawRoundedRectangle (rc, 2.f, 1.f);
            }
            if (s == head) { g.setColour (C::print); g.drawRoundedRectangle (rc.expanded (0.5f), 2.f, 2.f); }
            if (bassRow && on)
            {
                const int note = proc.engine.bassNoteFor (pt.bassDeg[s].load());
                g.setColour (C::chipText);
                g.setFont (ui::Fonts::bold (13.f));
                g.drawFittedText (U (noteName (note)), rc.toNearestInt().withTrimmedTop (4), juce::Justification::centred, 1, 0.6f);
                g.setFont (ui::Fonts::label (13.f));
                g.drawFittedText (juce::String (note / 12 - 1), rc.toNearestInt().withTrimmedTop (22), juce::Justification::centred, 1, 0.6f);
                if (pt.bassSlide[s].load())
                {
                    g.setColour (C::print);
                    g.drawLine (rc.getRight() - 6.f, rc.getBottom() - 4.f, rc.getRight() + 4.f, rc.getBottom() - 10.f, 2.f);
                }
            }
            if (bassRow && s == proc.selectedBassStep && ! running)
            {
                g.setColour (C::ledRed);
                g.drawRoundedRectangle (rc.reduced (1.f), 2.f, 1.5f);
            }
        }
    }
    // numeri dei battiti sopra la riga del basso
    g.setColour (C::printDim);
    g.setFont (ui::Fonts::label (13.f));
    for (int c = 0; c < columns; c += 4)
    {
        const auto rc = cell (NumVoices, c);
        g.drawText (juce::String ((view + c) / 4 + 1), (int) rc.getX(), rowY (NumVoices) + rowHeight (NumVoices) + 2, 30, 14, juce::Justification::centredLeft);
    }
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    dragged = false;
    dragStep = -1;
    const int r = rowAt (e.y), c = colAt (e.x);
    if (r < 0) return;
    if (c < 0)
    {
        // clic sul nome: sceglie la voce e la suona
        if (r < NumVoices) { proc.selectedVoice = r; proc.previewDrum (r); proc.editCounter++; }
        return;
    }
    const int s = view + c;
    if (r < NumVoices)
    {
        if (s >= proc.drumLen()) return;
        if (e.mods.isShiftDown()) proc.cycleDrumAccent (r, s);
        else proc.toggleDrum (r, s);
        proc.selectedVoice = r;
    }
    else
    {
        if (s >= proc.bassLen()) return;
        if (e.mods.isPopupMenu()) { bassMenu (s); return; }
        dragStep = s;
        dragStartY = e.y;
        dragStartDeg = proc.editPattern().bassDeg[s].load();
    }
    repaint();
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStep < 0) return;
    const int d = (dragStartY - e.y) / 8;
    if (d == 0 && ! dragged) return;
    dragged = true;
    proc.setBassDegree (dragStep, juce::jlimit (0, MaxDegree, dragStartDeg + d), true);
    proc.previewBass (proc.editPattern().bassDeg[dragStep].load());
    repaint();
}

void StepGrid::mouseUp (const juce::MouseEvent& e)
{
    if (dragStep >= 0 && ! dragged)
    {
        if (e.mods.isShiftDown()) proc.toggleBassAccent (dragStep);
        else if (e.mods.isAltDown()) proc.toggleBassSlide (dragStep);
        else
        {
            proc.toggleBass (dragStep);
            if (proc.editPattern().bassOn[dragStep].load()) proc.previewBass (proc.editPattern().bassDeg[dragStep].load());
        }
    }
    dragStep = -1;
    repaint();
}

void StepGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int r = rowAt (e.y), c = colAt (e.x);
    if (r != NumVoices || c < 0) return;
    const int s = view + c;
    if (s >= proc.bassLen()) return;
    wheelAcc += w.deltaY * 8.f;
    const int d = (int) wheelAcc;
    if (d == 0) return;
    wheelAcc -= (float) d;
    proc.setBassDegree (s, juce::jlimit (0, MaxDegree, proc.editPattern().bassDeg[s].load() + d), true);
    proc.previewBass (proc.editPattern().bassDeg[s].load());
    repaint();
}

void StepGrid::bassMenu (int step)
{
    auto& pt = proc.editPattern();
    juce::PopupMenu m, notes;
    m.addItem (1, pt.bassOn[step].load() ? "SPEGNI" : "ACCENDI");
    m.addItem (2, "ACCENTO", true, pt.bassAcc[step].load() != 0);
    m.addItem (3, "SLIDE", true, pt.bassSlide[step].load() != 0);
    for (int d = 0; d <= MaxDegree; ++d)
    {
        const int n = proc.engine.bassNoteFor (d);
        notes.addItem (100 + d, U (noteName (n)) + " " + juce::String (n / 12 - 1) + "   GRADO " + juce::String (d + 1), true, pt.bassDeg[step].load() == d);
    }
    m.addSubMenu ("NOTA", notes);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, step] (int r)
    {
        if (r == 1) proc.toggleBass (step);
        else if (r == 2) proc.toggleBassAccent (step);
        else if (r == 3) proc.toggleBassSlide (step);
        else if (r >= 100) { proc.setBassDegree (step, r - 100, true); proc.previewBass (r - 100); }
        repaint();
    });
}

//==============================================================================
PoliMetroEditor::PoliMetroEditor (PoliMetroProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (display);
    addAndMakeVisible (grid);

    auto led = [] (juce::Button& b, const char* colour) { b.getProperties().set ("led", true); b.getProperties().set ("ledColour", colour); };
    for (auto* b : { &playBtn, &metroBtn, &recBtn, &followBtn, &accentBtn, &slideBtn, &soloBtn, &voiceMute })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    led (playBtn, "ff3ee05c"); led (recBtn, "ffff3b30"); led (accentBtn, "ffffb020"); led (slideBtn, "ff3d8bff");
    led (followBtn, "ff3ee05c"); led (soloBtn, "ff3d8bff"); led (voiceMute, "ffff3b30"); led (metroBtn, "ff3ee05c");
    led (panicBtn, "ffff3b30");
    metroA = ui::attach<APVTS::ButtonAttachment> (proc.params, "metro", metroBtn);
    mbstudio::midi::tag (metroBtn, "metro");

    playBtn.onClick = [this] { proc.setRunning (playBtn.getToggleState()); };
    restartBtn.onClick = [this] { proc.restart(); };
    recBtn.onClick = [this] { proc.recordArmed = recBtn.getToggleState(); };
    for (int i = 0; i < NumPatterns; ++i)
    {
        patBtn[i].setButtonText (juce::String (i + 1));
        patBtn[i].setTooltip (proc.patternName (i));
        patBtn[i].getProperties().set ("led", true);
        patBtn[i].onClick = [this, i] { proc.selectPattern (i); };
        addAndMakeVisible (patBtn[i]);
    }
    copyBtn.onClick = [this] { proc.copyPattern(); };
    pasteBtn.onClick = [this] { proc.pastePattern(); };
    undoBtn.onClick = [this] { proc.undo(); };
    viewPrev.onClick = [this] { proc.follow = false; grid.view = 0; proc.drumView = 0; proc.bassView = 0; grid.repaint(); };
    viewNext.onClick = [this] { proc.follow = false; grid.view = 32; proc.drumView = 32; proc.bassView = 32; grid.repaint(); };
    followBtn.onClick = [this] { proc.follow = followBtn.getToggleState(); };
    drumLenDown.onClick = [this] { proc.setDrumLen (proc.drumLen() - (juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? 1 : 4)); };
    drumLenUp.onClick = [this] { proc.setDrumLen (proc.drumLen() + (juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? 1 : 4)); };
    bassLenDown.onClick = [this] { proc.setBassLen (proc.bassLen() - (juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? 1 : 4)); };
    bassLenUp.onClick = [this] { proc.setBassLen (proc.bassLen() + (juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? 1 : 4)); };
    bassDouble.onClick = [this] { proc.doubleBassLoop(); };
    rotLeft.onClick = [this] { proc.rotateBass (-1); };
    rotRight.onClick = [this] { proc.rotateBass (1); };
    for (auto* b : { &drumLenDown, &drumLenUp, &bassLenDown, &bassLenUp })
        b->setTooltip (U ("UN BATTITO (CON SHIFT UN SEDICESIMO)"));
    rotLeft.setTooltip ("SPOSTA IL BASSO DI UN SEDICESIMO A SINISTRA");
    rotRight.setTooltip ("SPOSTA IL BASSO DI UN SEDICESIMO A DESTRA");
    accentBtn.onClick = [this] { proc.accentMode = accentBtn.getToggleState(); if (proc.accentMode) proc.slideMode = false; };
    slideBtn.onClick = [this] { proc.slideMode = slideBtn.getToggleState(); if (proc.slideMode) proc.accentMode = false; };
    randBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "VOCE " + U (voiceName (proc.selectedVoice)));
        m.addItem (2, "BASSO");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&randBtn), [this] (int r)
        {
            if (r == 1) proc.randomiseVoice (proc.selectedVoice);
            if (r == 2) proc.randomiseBass();
        });
    };
    clearBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "VOCE " + U (voiceName (proc.selectedVoice)));
        m.addItem (2, "BASSO");
        m.addItem (3, "TUTTO IL PATTERN");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&clearBtn), [this] (int r)
        {
            if (r == 1) proc.clearVoice (proc.selectedVoice);
            if (r == 2) proc.clearBass();
            if (r == 3) proc.clearPattern();
        });
    };
    panicBtn.onClick = [this] { proc.requestPanic(); proc.keyboardState.allNotesOff (0); panicFlash = 15; };
    soloBtn.onClick = [this] { proc.soloVoice = soloBtn.getToggleState() ? proc.selectedVoice : -1; };
    for (auto* b : { &restartBtn, &copyBtn, &pasteBtn, &undoBtn, &viewPrev, &viewNext, &drumLenDown, &drumLenUp, &bassLenDown, &bassLenUp,
                     &bassDouble, &rotLeft, &rotRight, &randBtn, &clearBtn, &panicBtn })
        addAndMakeVisible (*b);

    for (int v = 0; v < NumVoices; ++v) voiceBox.addItem (U (voiceName (v)), v + 1);
    voiceBox.onChange = [this] { proc.selectedVoice = voiceBox.getSelectedId() - 1; bindVoice (proc.selectedVoice); proc.editCounter++; };
    addAndMakeVisible (voiceBox);

    static const char* drumF[5][2] = { { "tune", "INTONAZIONE" }, { "decay", "DECADIMENTO" }, { "tone", "TONO" }, { "level", "LIVELLO" }, { "pan", "PANORAMA" } };
    for (auto& f : drumF) knob (drumKnobs, pmid::voice (0, f[0]), f[1]);
    static const char* bassF[10][2] = { { "b_cutoff", "TAGLIO" }, { "b_reso", "RISONANZA" }, { "b_envmod", "INVILUPPO" }, { "b_decay", "DECADIMENTO" }, { "b_accent", "ACCENTO" },
                                        { "b_wave", "FORMA" }, { "b_sub", "SUB" }, { "b_slide", "SLIDE" }, { "b_drive", "DRIVE" }, { "b_level", "LIVELLO" } };
    for (auto& f : bassF) knob (bassKnobs, f[0], f[1]);
    static const char* loopF[8][2] = { { "tempo", "TEMPO" }, { "swing", "SWING" }, { "root", "TONICA" }, { "scale", "SCALA" },
                                       { "octave", "OTTAVA" }, { "drumvol", "BATTERIA" }, { "bassvol", "BASSO" }, { "master", "GENERALE" } };
    for (auto& f : loopF) knob (loopKnobs, f[0], f[1]);
    bindVoice (proc.selectedVoice);

    addAndMakeVisible (midiButtons);
    addAndMakeVisible (midiOverlay);    // per ultimo: copre tutto il pannello in MIDI Learn

    setSize (1120, 832);
    ui::makeAccessible (*this);
    ui::installStandaloneMenu ("https://github.com/mircobi-lab/polimetro#readme");
    refreshButtons();
    startTimerHz (30);
}

PoliMetroEditor::~PoliMetroEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

PoliMetroEditor::Knob& PoliMetroEditor::knob (juce::OwnedArray<Knob>& list, const juce::String& id, const juce::String& label)
{
    auto* k = list.add (new Knob());
    k->label = label;
    k->id = id;
    k->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
    k->a = ui::attach<APVTS::SliderAttachment> (proc.params, id, k->s);
    mbstudio::midi::tag (k->s, id);
    addAndMakeVisible (k->s);
    return *k;
}

void PoliMetroEditor::bindVoice (int v)
{
    v = juce::jlimit (0, NumVoices - 1, v);
    if (v == shownVoice) return;
    shownVoice = v;
    static const char* f[5] = { "tune", "decay", "tone", "level", "pan" };
    for (int i = 0; i < 5; ++i)
    {
        auto* k = drumKnobs[i];
        k->a.reset();
        k->id = pmid::voice (v, f[i]);
        k->s.setName ({});
        k->a = ui::attach<APVTS::SliderAttachment> (proc.params, k->id, k->s);
        mbstudio::midi::tag (k->s, k->id);
    }
    voiceMuteA.reset();
    voiceMuteA = ui::attach<APVTS::ButtonAttachment> (proc.params, pmid::voice (v, "mute"), voiceMute);
    mbstudio::midi::tag (voiceMute, pmid::voice (v, "mute"));
    voiceBox.setSelectedId (v + 1, juce::dontSendNotification);
}

void PoliMetroEditor::refreshButtons()
{
    playBtn.setToggleState (proc.isRunning() || proc.engine.internalRun.load(), juce::dontSendNotification);
    recBtn.setToggleState (proc.recordArmed, juce::dontSendNotification);
    followBtn.setToggleState (proc.follow, juce::dontSendNotification);
    accentBtn.setToggleState (proc.accentMode, juce::dontSendNotification);
    slideBtn.setToggleState (proc.slideMode, juce::dontSendNotification);
    soloBtn.setToggleState (proc.soloVoice >= 0 && proc.soloVoice == proc.selectedVoice, juce::dontSendNotification);
    const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
    for (int i = 0; i < NumPatterns; ++i)
    {
        const bool cur = i == proc.pattern(), queued = i == proc.queuedPattern();
        patBtn[i].getProperties().set ("ledColour", queued ? "ffffb020" : "ff3ee05c");
        patBtn[i].setToggleState (cur || (queued && blink), juce::dontSendNotification);
        patBtn[i].setTooltip (proc.patternName (i));
    }
    pasteBtn.setEnabled (proc.hasClipboard());
    bassDouble.setEnabled (proc.bassLen() * 2 <= MaxSteps);
}

void PoliMetroEditor::timerCallback()
{
    if (proc.selectedVoice != shownVoice) bindVoice (proc.selectedVoice);
    if (proc.follow && proc.isRunning())
    {
        const long long k = proc.currentStep();
        const int far = juce::jmax (Engine::wrap (k, proc.drumLen()), Engine::wrap (k, proc.bassLen()));
        const int v = far >= 32 ? 32 : 0;
        if (v != grid.view) grid.view = v;
    }
    const long long step = proc.currentStep();
    const int edits = proc.editCounter.load();
    if (step != lastStep || edits != lastEdit)
    {
        lastStep = step;
        lastEdit = edits;
        display.repaint();
        grid.repaint();
        repaint (drumLenArea.getUnion (bassLenArea));
    }
    if (panicFlash > 0) { --panicFlash; panicBtn.setToggleState (panicFlash > 0, juce::dontSendNotification); }
    const auto ps = proc.pad != nullptr ? proc.pad->displayState() : juce::String ("PUSH 2: SPENTO");
    if (ps != pushState) { pushState = ps; repaint (pushArea); }
    refreshButtons();
}

void PoliMetroEditor::paint (juce::Graphics& g)
{
    ui::paintChassis (g, getLocalBounds());
    ui::paintBrand (g, { 16.f, 12.f, 330.f, 36.f }, "POLIMETRO");
    // stato del Push
    const bool ok = pushState.contains ("COLLEGATO");
    ui::paintLed (g, { (float) pushArea.getX() + 8.f, (float) pushArea.getCentreY() }, 4.f, ok ? C::ledGreen : (pushState.contains ("OCCUPATO") ? C::ledAmber : C::ledOff), 1.f);
    g.setColour (C::printDim);
    g.setFont (ui::Fonts::label (14.f));
    g.drawText (pushState, pushArea.withTrimmedLeft (18), juce::Justification::centredLeft);

    ui::paintEngravedLine (g, { 12.f, 60.f }, { (float) getWidth() - 12.f, 60.f });
    // lunghezze
    auto lenBox = [&] (juce::Rectangle<int> r, const juce::String& chip, int steps, juce::Colour col)
    {
        ui::paintChip (g, r.removeFromLeft (84).toFloat().reduced (0, 6), chip, 15.f);
        g.setColour (col);
        g.setFont (ui::Fonts::bold (15.f));
        g.drawFittedText (juce::String (steps) + " PASSI  " + (steps % 4 == 0 ? "(" + juce::String (steps / 4) + " BATT.)" : juce::String()),
                          r.reduced (34, 0), juce::Justification::centred, 1, 0.7f);
    };
    lenBox (drumLenArea, "BATTERIA", proc.drumLen(), C::ledBlue);
    lenBox (bassLenArea, "BASSO", proc.bassLen(), C::ledGreen);
    ui::paintChip (g, rotArea.removeFromLeft (76).toFloat().reduced (0, 6), "SPOSTA", 15.f);

    // sezioni in basso
    auto section = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        ui::paintEngravedLine (g, { (float) r.getX(), (float) r.getY() }, { (float) r.getRight(), (float) r.getY() });
        ui::paintChip (g, juce::Rectangle<float> ((float) r.getX(), (float) r.getY() + 6.f, ui::chipWidth (title, 16.f) + 18.f, 20.f), title, 16.f);
    };
    section (drumSec, "BATTERIA");
    section (bassSec, "BASSO");
    section (loopSec, U ("TEMPO, SCALA, MIX"));
    for (auto* list : { &drumKnobs, &bassKnobs, &loopKnobs })
        for (auto* k : *list)
            ui::paintPrinted (g, k->s.getBounds().toFloat().withHeight (18).translated (0, -19), k->label, 14.f, juce::Justification::centred);

    ui::paintLogo (g, { (float) getWidth() - 190.f, (float) getHeight() - 26.f, 176.f, 18.f }, false, ui::Imprint::debossed, juce::Justification::right);
}

void PoliMetroEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 0);
    // intestazione
    auto h = r.removeFromTop (60).withTrimmedTop (14).withTrimmedBottom (12);
    panicBtn.setBounds (h.removeFromRight (88));
    h.removeFromRight (10);
    midiButtons.setBounds (h.removeFromRight (210));
    h.removeFromRight (16);
    pushArea = h.removeFromRight (250);

    // riga dei comandi
    auto row = r.removeFromTop (42).withTrimmedTop (6).withTrimmedBottom (4);
    playBtn.setBounds (row.removeFromLeft (84)); row.removeFromLeft (6);
    restartBtn.setBounds (row.removeFromLeft (84)); row.removeFromLeft (6);
    recBtn.setBounds (row.removeFromLeft (66)); row.removeFromLeft (6);
    metroBtn.setBounds (row.removeFromLeft (116)); row.removeFromLeft (20);
    for (auto& b : patBtn) { b.setBounds (row.removeFromLeft (46)); row.removeFromLeft (4); }
    row.removeFromLeft (16);
    const int cw = (row.getWidth() - 12) / 3;
    undoBtn.setBounds (row.removeFromRight (cw)); row.removeFromRight (6);
    pasteBtn.setBounds (row.removeFromRight (cw)); row.removeFromRight (6);
    copyBtn.setBounds (row.removeFromRight (cw));

    r.removeFromTop (6);
    display.setBounds (r.removeFromTop (178));

    // riga della griglia: viste, lunghezze, modi
    auto g = r.removeFromTop (44).withTrimmedTop (8).withTrimmedBottom (4);
    viewPrev.setBounds (g.removeFromLeft (80)); g.removeFromLeft (4);
    viewNext.setBounds (g.removeFromLeft (80)); g.removeFromLeft (4);
    followBtn.setBounds (g.removeFromLeft (80)); g.removeFromLeft (18);
    drumLenArea = g.removeFromLeft (270);
    { auto a = drumLenArea.withTrimmedLeft (84); drumLenDown.setBounds (a.removeFromLeft (30)); drumLenUp.setBounds (a.removeFromRight (30)); }
    g.removeFromLeft (12);
    bassLenArea = g.removeFromLeft (270);
    { auto a = bassLenArea.withTrimmedLeft (84); bassLenDown.setBounds (a.removeFromLeft (30)); bassLenUp.setBounds (a.removeFromRight (30)); }
    g.removeFromLeft (4);
    bassDouble.setBounds (g.removeFromLeft (40)); g.removeFromLeft (12);
    rotArea = g.removeFromLeft (76 + 64);
    { auto a = rotArea.withTrimmedLeft (78); rotLeft.setBounds (a.removeFromLeft (30)); rotRight.setBounds (a.removeFromLeft (30).translated (2, 0)); }
    clearBtn.setBounds (g.removeFromRight (90)); g.removeFromRight (4);
    randBtn.setBounds (g.removeFromRight (90)); g.removeFromRight (4);
    slideBtn.setBounds (g.removeFromRight (80)); g.removeFromRight (4);
    accentBtn.setBounds (g.removeFromRight (96));

    r.removeFromTop (4);
    grid.setBounds (r.removeFromTop (NumVoices * 22 + 6 + 44 + 18));

    // suoni
    r.removeFromTop (8);
    auto bottom = r.withTrimmedBottom (24);
    drumSec = bottom.removeFromLeft (5 * 74);
    bottom.removeFromLeft (14);
    bassSec = bottom.removeFromLeft (5 * 74);
    bottom.removeFromLeft (14);
    loopSec = bottom;
    auto place = [] (juce::OwnedArray<Knob>& ks, juce::Rectangle<int> area, int perRow, int first, int count)
    {
        auto a = area.withTrimmedTop (48);
        const int w = 74;
        for (int i = 0; i < count; ++i)
        {
            const int rowI = i / perRow, colI = i % perRow;
            ks[first + i]->s.setBounds (a.getX() + colI * w, a.getY() + rowI * 98, w - 4, 74);
        }
    };
    place (drumKnobs, drumSec, 5, 0, 5);
    {
        auto vr = drumSec.withTrimmedTop (48 + 98 + 16).withHeight (30);
        voiceBox.setBounds (vr.removeFromLeft (170)); vr.removeFromLeft (8);
        voiceMute.setBounds (vr.removeFromLeft (86)); vr.removeFromLeft (6);
        soloBtn.setBounds (vr.removeFromLeft (86));
    }
    place (bassKnobs, bassSec, 5, 0, 10);
    place (loopKnobs, loopSec, 4, 0, 8);
    midiOverlay.setBounds (getLocalBounds());
}
