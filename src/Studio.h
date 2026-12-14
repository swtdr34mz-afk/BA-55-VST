/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The STUDIO view: the whole pattern in the open, for a mouse in a DAW (the panel hides it behind SHIFT + a step).
 *  - a piano roll over all 64 steps: click a note in, click it again: off; drag sideways: draw notes, drag a note up
 *    or down: its pitch; right click: accent, Shift-click: slide; the mouse wheel scrolls the octaves
 *  - lanes under it, drawn like automation: ACCENT, SLIDE, GATE (100 % ties into the next step), MOD (to the cutoff),
 *    PITCH ENV depth, CHANCE
 *  - the ruler: drag the cyan mark - the pattern's length (LAST)
 *  - the GROOVE's drums under it all, flashing as they play - click a hit in or out (Shift: an accent, right click: a
 *    ghost), drag to draw; RESET: the style's own pattern again (the built one is saved with the project)
 *  - on top: CLEAR, RANDOM, SHIFT (the whole pattern a step earlier or later), OCT -/+, DOUBLE (the length twice, the
 *    steps copied); PANEL (or ESC) goes back */
#pragma once
#include "PluginProcessor.h"

namespace ba_ui
{
class Studio : public juce::Component, private juce::Timer
{
public:
    explicit Studio(BaProcessor &p);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    bool keyPressed(const juce::KeyPress &k) override;
    void visibilityChanged() override { if (isVisible()) { fitRoll(); startTimerHz(30); } else stopTimer(); }
    std::function<void()> onClose;
    /* (for the tests) */
    juce::Point<float> rollPoint(int step, int note) const;
    juce::Point<float> lanePoint(int lane, int step, float value) const;   /* value 0 (bottom) .. 1 (top) */
    juce::Point<float> buttonPoint(int b) const;
    juce::Point<float> groovePoint(int drum, int step) const;
    juce::Point<float> grooveResetPoint() const;
    juce::Point<float> grooveButtonPoint(int b) const;   /* 0 <, 1 >, 2 ON, 3 CLEAR, 4 RESET */
    enum { L_ACC, L_SLD, L_GATE, L_MOD, L_PENV, L_PROB, NLANES };
    enum { B_CLEAR, B_RANDOM, B_LEFT, B_RIGHT, B_OCTDN, B_OCTUP, B_DOUBLE, B_PANEL, NB };

private:
    BaProcessor &proc;
    int low = 36;                            /* the roll's lowest note */
    enum Drag { D_NONE, D_DRAW, D_MOVE, D_LANE, D_LAST, D_BUTTON, D_GROOVE };
    Drag drag = D_NONE;
    int dragStep = -1, dragLane = -1, dragNote = -1, lastPaint = -1;
    float laneSet = 0.0f;
    char grooveSet = '.';                     /* (a drum lane: the hit drawn) */                     /* (a toggle lane: the value drawn) */
    bool moved = false;
    juce::Point<float> downAt;
    int pressed = -1, shown = -2;
    int lastGroove = -1, seen = -1;
    int len() const;
    int stepAt(float x) const;
    int noteAt(float y) const;
    int laneAt(float y) const;
    float laneValue(int lane, const ba_step &s) const;   /* 0..1 */
    void laneWrite(int lane, ba_step &s, float v);
    void button(int b);
    void fitRoll();
    void timerCallback() override;
};
} // namespace ba_ui
