/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
#include "Studio.h"
#include "PluginEditor.h"

namespace ba_ui
{
namespace
{
/* the layout (panel units, 1622 x 1240) */
constexpr float GX = 150.0f, GR = 1600.0f, CW = (GR - GX) / (float)BA_STEPS;
constexpr float RULER_Y = 84.0f, RULER_H = 26.0f;
constexpr int ROWS = 36;
constexpr float ROLL_Y = 114.0f, ROW_H = 14.6f, ROLL_B = ROLL_Y + ROWS * ROW_H;
constexpr float LANE_Y = ROLL_B + 18.0f, LANE_H = 42.0f, LANE_GAP = 8.0f;
constexpr float GROOVE_Y = LANE_Y + 6 * (LANE_H + LANE_GAP) + 20.0f, GROW_H = 28.0f;
const juce::Colour BG(0xff0b0c0f), PANEL_BG(0xff121318), LINE(0xff22252c), LINE2(0xff2e323b), TXT(0xffe6ecef),
    DIM(0xff7c8590), CY(0xff19e3ff), CY_HI(0xffbff8ff), AMB(0xffffb43c), MAG(0xffff5ad2);
const char *const LANE_NAME[Studio::NLANES] = { "ACCENT", "SLIDE", "GATE", "MOD", "P.ENV", "CHANCE" };
const char *const BTN[Studio::NB] = { "CLEAR", "RANDOM", "< SHIFT", "SHIFT >", "OCT -", "OCT +", "DOUBLE", "PANEL" };
const char *const DRUM[5] = { "KICK", "CLAP / SNARE", "HAT", "OPEN HAT", "PERC" };

juce::Rectangle<float> btnR(int b)
{
    if (b == Studio::B_PANEL) return { 1470.0f, 18.0f, 130.0f, 46.0f };
    return { 430.0f + (float)b * 122.0f, 18.0f, 112.0f, 46.0f };
}
juce::Rectangle<float> laneR(int l) { return { GX, LANE_Y + (float)l * (LANE_H + LANE_GAP), GR - GX, LANE_H }; }
/* the GROOVE's own buttons: < STYLE >, ON, CLEAR, RESET */
enum { G_PREV, G_NEXT, G_ONOFF, G_CLEAR, G_RESET, G_NB };
juce::Rectangle<float> gBtnR(int b)
{
    switch (b) {
    case G_PREV: return { GX, GROOVE_Y - 1.0f, 30.0f, 24.0f };
    case G_NEXT: return { GX + 196.0f, GROOVE_Y - 1.0f, 30.0f, 24.0f };
    case G_ONOFF: return { GR - 520.0f, GROOVE_Y - 1.0f, 150.0f, 24.0f };
    case G_CLEAR: return { GR - 350.0f, GROOVE_Y - 1.0f, 170.0f, 24.0f };
    default: return { GR - 170.0f, GROOVE_Y - 1.0f, 170.0f, 24.0f };
    }
}
juce::Rectangle<float> resetR() { return gBtnR(G_RESET); }
juce::Rectangle<float> grooveR(int d) { return { GX, GROOVE_Y + 26.0f + (float)d * GROW_H, GR - GX, GROW_H - 4.0f }; }
float stepX(int i) { return GX + (float)i * CW; }
bool black(int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
juce::String noteName(int n)
{
    static const char *const N[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String(N[n % 12]) + juce::String(n / 12 - 1);
}
juce::Font font(float h) { return Fonts::get().small(h); }
} // namespace

Studio::Studio(BaProcessor &p) : proc(p)
{
    setSize(Panel::W, Panel::H);
    setWantsKeyboardFocus(true);
}

int Studio::len() const { return ba_list_index(P_LAST, ba::toCore(P_LAST, proc.value(P_LAST))) + 1; }
int Studio::stepAt(float x) const { return juce::jlimit(0, BA_STEPS - 1, (int)std::floor((x - GX) / CW)); }
int Studio::noteAt(float y) const { return low + juce::jlimit(0, ROWS - 1, ROWS - 1 - (int)std::floor((y - ROLL_Y) / ROW_H)); }
int Studio::laneAt(float y) const
{
    for (int l = 0; l < NLANES; ++l)
        if (y >= laneR(l).getY() - LANE_GAP * 0.5f && y < laneR(l).getBottom() + LANE_GAP * 0.5f) return l;
    return -1;
}
juce::Point<float> Studio::rollPoint(int step, int note) const
{
    return { stepX(step) + CW * 0.5f, ROLL_Y + (float)(ROWS - 1 - (note - low)) * ROW_H + ROW_H * 0.5f };
}
juce::Point<float> Studio::lanePoint(int lane, int step, float v) const
{
    auto r = laneR(lane);
    return { stepX(step) + CW * 0.5f, r.getBottom() - 3.0f - v * (r.getHeight() - 6.0f) };
}
juce::Point<float> Studio::buttonPoint(int b) const { return btnR(b).getCentre(); }
juce::Point<float> Studio::groovePoint(int d, int step) const { return { stepX(step) + CW * 0.5f, grooveR(d).getCentreY() }; }
juce::Point<float> Studio::grooveResetPoint() const { return resetR().getCentre(); }
juce::Point<float> Studio::grooveButtonPoint(int b) const { return gBtnR(b).getCentre(); }

/* the roll shows the pattern: its lowest note, down to a C */
void Studio::fitRoll()
{
    const auto &pt = proc.patch();
    int lo = 127, hi = 0;
    for (int i = 0; i < len(); ++i)
        if (pt.seq[i].gate) { lo = std::min(lo, (int)pt.seq[i].note); hi = std::max(hi, (int)pt.seq[i].note); }
    if (lo > hi) { low = 36; return; }
    low = juce::jlimit(12, 108 - ROWS + 1, lo - lo % 12);
    if (hi >= low + ROWS) low = juce::jlimit(12, 108 - ROWS + 1, hi - ROWS + 1);
}

float Studio::laneValue(int lane, const ba_step &s) const
{
    switch (lane) {
    case L_ACC: return (s.fl & BA_ACC) ? 1.0f : 0.0f;
    case L_SLD: return (s.fl & BA_SLD) ? 1.0f : 0.0f;
    case L_GATE: return (float)s.gate / 10.0f;
    case L_MOD: return (float)s.mod / 127.0f;
    case L_PENV: return (float)BA_PE_DEPTH(s.pe) / 9.0f;
    default: return 1.0f - (float)s.prob / (float)(BA_NPROB - 1);
    }
}
void Studio::laneWrite(int lane, ba_step &s, float v)
{
    v = juce::jlimit(0.0f, 1.0f, v);
    switch (lane) {
    case L_ACC: s.fl = (uint8_t)(v > 0.5f ? (s.fl | BA_ACC) : (s.fl & ~BA_ACC)); break;
    case L_SLD: s.fl = (uint8_t)(v > 0.5f ? (s.fl | BA_SLD) : (s.fl & ~BA_SLD)); break;
    case L_GATE: s.gate = (uint8_t)juce::roundToInt(v * 10.0f); break;   /* (all the way down: the step off) */
    case L_MOD: s.mod = (uint8_t)juce::roundToInt(v * 127.0f); break;
    case L_PENV: {
        int d = juce::roundToInt(v * 9.0f), dec = BA_PE_DECAY(s.pe);
        s.pe = (uint8_t)((d << 4) | (dec ? dec : 5));
        break;
    }
    default: s.prob = (uint8_t)juce::roundToInt((1.0f - v) * (float)(BA_NPROB - 1)); break;
    }
}

void Studio::paint(juce::Graphics &g)
{
    const auto &pt = proc.patch();
    const int L = len(), now = proc.running.load() ? proc.stepNow.load() : -1;
    g.fillAll(BG);
    /* the top: the name and the tools */
    g.setColour(CY);
    g.setFont(Fonts::get().print(30.0f));
    g.drawText("BA-55", juce::Rectangle<float>(22.0f, 18.0f, 170.0f, 46.0f), juce::Justification::centredLeft);
    g.setColour(DIM);
    g.setFont(Fonts::get().print(17.0f));
    g.drawText("STUDIO", juce::Rectangle<float>(186.0f, 18.0f, 120.0f, 46.0f), juce::Justification::centredLeft);
    g.setFont(font(15.0f));
    g.drawText(juce::String(L) + " STEPS", juce::Rectangle<float>(300.0f, 18.0f, 120.0f, 46.0f), juce::Justification::centredLeft);
    for (int b = 0; b < NB; ++b) {
        auto r = btnR(b);
        const bool on = pressed == b;
        g.setColour(on ? CY.withAlpha(0.35f) : PANEL_BG);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(b == B_PANEL ? CY : LINE2);
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.5f);
        g.setColour(b == B_PANEL ? CY : TXT);
        g.setFont(font(16.0f));
        g.drawText(BTN[b], r, juce::Justification::centred);
    }

    /* the ruler: step numbers, the bars, LAST as a cyan mark */
    g.setFont(font(13.0f));
    for (int i = 0; i < BA_STEPS; ++i) {
        auto r = juce::Rectangle<float>(stepX(i), RULER_Y, CW, RULER_H);
        if (i % 16 == 0) { g.setColour(TXT); g.drawText("BAR " + juce::String(i / 16 + 1), r.withWidth(CW * 4.0f).translated(3.0f, 0.0f), juce::Justification::centredLeft); }
        else if (i % 4 == 0) { g.setColour(DIM); g.drawText(juce::String(i + 1), r, juce::Justification::centred); }
    }
    {
        const float x = stepX(L);
        g.setColour(CY);
        g.fillRect(juce::Rectangle<float>(x - 2.0f, RULER_Y, 4.0f, ROLL_B - RULER_Y));
        juce::Path tri;
        tri.addTriangle(x - 9.0f, RULER_Y, x + 9.0f, RULER_Y, x, RULER_Y + 14.0f);
        g.fillPath(tri);
    }

    /* the keys and the rows */
    for (int r = 0; r < ROWS; ++r) {
        const int n = low + ROWS - 1 - r;
        auto row = juce::Rectangle<float>(GX, ROLL_Y + (float)r * ROW_H, GR - GX, ROW_H);
        g.setColour(black(n) ? juce::Colour(0xff0e0f13) : juce::Colour(0xff15171c));
        g.fillRect(row);
        auto key = juce::Rectangle<float>(40.0f, row.getY(), GX - 46.0f, ROW_H);
        g.setColour(juce::Colour(0xffc9ccd1));                    /* (a keyboard: white keys, the black ones on top) */
        g.fillRect(key);
        if (black(n)) { g.setColour(juce::Colour(0xff17191e)); g.fillRect(key.withWidth(key.getWidth() * 0.62f).reduced(0.0f, 0.5f)); }
        else if (n % 12 == 0 || n % 12 == 5) { g.setColour(juce::Colour(0xff8d9198)); g.drawHorizontalLine((int)key.getBottom() - 1, key.getX(), key.getRight()); }
        if (n % 12 == 0) {
            g.setColour(juce::Colour(0xff15171c));
            g.setFont(font(12.0f));
            g.drawText(noteName(n), key.reduced(6.0f, 0.0f), juce::Justification::centredRight);
            g.setColour(LINE2);
            g.drawHorizontalLine((int)row.getBottom(), GX, GR);
        }
    }
    /* the columns: beats, bars, the end, the play head */
    for (int i = 0; i <= BA_STEPS; ++i) {
        g.setColour(i % 16 == 0 ? LINE2.brighter(0.3f) : i % 4 == 0 ? LINE2 : LINE);
        g.drawVerticalLine((int)stepX(i), ROLL_Y, ROLL_B);
    }
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRect(juce::Rectangle<float>(stepX(L), ROLL_Y, GR - stepX(L), ROLL_B - ROLL_Y));
    if (now >= 0) {
        g.setColour(CY.withAlpha(0.12f));
        g.fillRect(juce::Rectangle<float>(stepX(now), ROLL_Y, CW, ROLL_B - ROLL_Y));
    }
    /* the notes: length = gate (100 % ties on), accent brighter with a ring, slide a line to the next note */
    for (int i = 0; i < BA_STEPS; ++i) {
        const auto &s = pt.seq[i];
        if (!s.gate || s.note < low || s.note >= low + ROWS) continue;
        const auto c = rollPoint(i, s.note);
        const float w = s.gate >= 10 ? CW : std::max(CW * 0.5f, CW * (float)s.gate / 10.0f - 1.0f);   /* (short gates still easy to hit) */
        auto r = juce::Rectangle<float>(stepX(i) + 1.0f, c.y - ROW_H * 0.5f + 1.0f, w, ROW_H - 2.0f);
        const float a = i < L ? 1.0f : 0.3f;
        const juce::Colour col = (s.fl & BA_ACC) ? AMB : CY;
        if (now == i) { g.setColour(col.withAlpha(0.35f * a)); g.fillRoundedRectangle(r.expanded(3.0f), 4.0f); }
        g.setColour(col.withAlpha((s.prob ? 0.55f : 0.95f) * a));
        g.fillRoundedRectangle(r, 2.5f);
        g.setColour(CY_HI.withAlpha(0.6f * a));
        g.drawRoundedRectangle(r, 2.5f, 1.0f);
        if (s.fl & BA_SLD) {
            const int j = (i + 1) % std::max(1, L);
            const auto &t = pt.seq[j];
            if (t.gate && t.note >= low && t.note < low + ROWS) {
                const auto d = rollPoint(j, t.note);
                g.setColour(MAG.withAlpha(0.9f * a));
                g.drawLine(r.getRight(), c.y, j > i ? stepX(j) + 2.0f : r.getRight() + 6.0f, j > i ? d.y : c.y, 2.5f);
            }
        }
    }
    /* steps with notes outside the roll: a small arrow at the edge */
    for (int i = 0; i < BA_STEPS; ++i) {
        const auto &s = pt.seq[i];
        if (!s.gate || (s.note >= low && s.note < low + ROWS)) continue;
        const bool up = s.note >= low + ROWS;
        const float y = up ? ROLL_Y + 2.0f : ROLL_B - 8.0f, x = stepX(i) + CW * 0.5f;
        juce::Path p;
        p.addTriangle(x - 5.0f, up ? y + 6.0f : y, x + 5.0f, up ? y + 6.0f : y, x, up ? y : y + 6.0f);
        g.setColour(CY.withAlpha(0.7f));
        g.fillPath(p);
    }

    /* the lanes */
    for (int l = 0; l < NLANES; ++l) {
        auto r = laneR(l);
        g.setColour(PANEL_BG);
        g.fillRect(r);
        g.setColour(TXT);
        g.setFont(font(15.0f));
        g.drawText(LANE_NAME[l], juce::Rectangle<float>(40.0f, r.getY(), GX - 52.0f, r.getHeight()), juce::Justification::centredRight);
        if (l == L_MOD) { g.setColour(LINE2); g.drawHorizontalLine((int)r.getCentreY(), GX, GR); }
        for (int i = 0; i < BA_STEPS; ++i) {
            const auto &s = pt.seq[i];
            const float a = (i < L ? 1.0f : 0.3f) * (s.gate || l == L_GATE ? 1.0f : 0.35f);
            auto c = juce::Rectangle<float>(stepX(i) + 2.0f, r.getY() + 3.0f, CW - 4.0f, r.getHeight() - 6.0f);
            const float v = laneValue(l, s);
            juce::Colour col = l == L_ACC ? AMB : l == L_SLD ? MAG : CY;
            if (l == L_ACC || l == L_SLD) {
                g.setColour(v > 0.5f ? col.withAlpha(a) : LINE.withAlpha(a));
                g.fillRoundedRectangle(c.reduced(1.0f, 6.0f), 3.0f);
            } else if (l == L_MOD) {
                const float mid = c.getCentreY(), y = c.getBottom() - v * c.getHeight();
                g.setColour(col.withAlpha(0.8f * a));
                g.fillRect(juce::Rectangle<float>::leftTopRightBottom(c.getX(), std::min(mid, y), c.getRight(), std::max(mid, y) + 1.0f));
            } else {
                g.setColour(col.withAlpha(0.8f * a));
                g.fillRect(c.withTop(c.getBottom() - v * c.getHeight()));
                if (l == L_PROB && s.gate && s.prob && i < L) {
                    g.setColour(TXT);
                    g.setFont(font(10.5f));
                    g.drawText(juce::String(BA_PROB_NAME[s.prob]).removeCharacters(" "), c.withHeight(14.0f), juce::Justification::centred);
                }
            }
        }
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillRect(r.withLeft(stepX(L)));
        if (now >= 0) { g.setColour(CY.withAlpha(0.12f)); g.fillRect(juce::Rectangle<float>(stepX(now), r.getY(), CW, r.getHeight())); }
    }

    /* the GROOVE: its style's drums over the steps (two bars, repeated) */
    const bool gOn = proc.value(ba::G_ON) > 0.5f;
    const int style = juce::jlimit(0, BA_NSTYLES - 1, juce::roundToInt(proc.value(ba::G_STYLE)));
    g.setColour(TXT);
    g.setFont(font(15.0f));
    g.drawText("GROOVE", juce::Rectangle<float>(40.0f, GROOVE_Y, GX - 52.0f, 22.0f), juce::Justification::centredRight);
    const bool edited = proc.grooveEdited();
    g.setColour(gOn ? CY : DIM);
    g.drawText(BA_STYLE_NAME[style], juce::Rectangle<float>(GX + 34.0f, GROOVE_Y, 158.0f, 22.0f), juce::Justification::centred);
    g.setColour(DIM);
    g.drawText(edited ? "BUILT BY HAND" : "", juce::Rectangle<float>(GX + 240.0f, GROOVE_Y, 300.0f, 22.0f), juce::Justification::centredLeft);
    for (int b = 0; b < G_NB; ++b) {
        if (b == G_RESET && !edited) continue;
        auto r = gBtnR(b);
        const bool lit = b == G_ONOFF && gOn;
        g.setColour(pressed == 100 + b ? CY.withAlpha(0.35f) : lit ? CY.withAlpha(0.18f) : PANEL_BG);
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(b == G_ONOFF && !gOn ? DIM : CY);
        g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.2f);
        g.setFont(font(13.0f));
        const char *const T[G_NB] = { "<", ">", gOn ? "GROOVE ON" : "GROOVE OFF", "CLEAR GROOVE", "RESET GROOVE" };
        g.drawText(T[b], r, juce::Justification::centred);
    }
    const int gNow = proc.grooveStep.load();
    for (int d = 0; d < 5; ++d) {
        auto r = grooveR(d);
        g.setColour(PANEL_BG);
        g.fillRect(r);
        g.setColour(DIM);
        g.setFont(font(13.0f));
        g.drawText(DRUM[d], juce::Rectangle<float>(20.0f, r.getY(), GX - 32.0f, r.getHeight()), juce::Justification::centredRight);
        for (int i = 0; i <= BA_STEPS; ++i) {
            g.setColour(i % 4 == 0 ? LINE2 : LINE);
            g.drawVerticalLine((int)stepX(i), r.getY(), r.getBottom());
        }
        for (int i = 0; i < BA_STEPS; ++i) {
            const int v = proc.grooveHit(d, i & 31);
            if (!v) continue;
            const float sz = 6.0f + 3.0f * (float)v;
            auto c = juce::Rectangle<float>(sz, sz).withCentre({ stepX(i) + CW * 0.5f, r.getCentreY() });
            const bool hot = gOn && gNow >= 0 && (gNow & 31) == (i & 31);
            g.setColour((hot ? CY_HI : d == 0 ? CY : TXT).withAlpha(gOn ? (i < L ? 0.95f : 0.35f) : 0.25f));
            g.fillEllipse(c);
        }
    }
    /* the hints */
    g.setColour(DIM);
    g.setFont(font(13.5f));
    g.drawFittedText("Roll: click a note in, click it again: off - drag sideways: draw, drag a note up/down: its pitch - right click: accent, "
                     "Shift-click: slide - mouse wheel: octaves. Lanes: draw over the steps (GATE all the way down: the step off, "
                     "100 %: tied to the next). Groove: < > the style, click a hit in or out, Shift-click: accent (big dot), right click: ghost (small dot). Ruler: drag the cyan mark - the length. SPACE: play / stop, ESC: the panel.",
                     juce::Rectangle<float>(GX, (float)Panel::H - 52.0f, GR - GX, 44.0f).toNearestInt(), juce::Justification::centredLeft, 2);
}

void Studio::mouseDown(const juce::MouseEvent &e)
{
    auto &pt = proc.patch();
    const auto p = e.position;
    downAt = p;
    moved = false;
    drag = D_NONE;
    for (int b = 0; b < NB; ++b)
        if (btnR(b).contains(p)) { drag = D_BUTTON; pressed = b; repaint(); return; }
    for (int b = 0; b < G_NB; ++b)
        if ((b != G_RESET || proc.grooveEdited()) && gBtnR(b).contains(p)) { drag = D_BUTTON; pressed = 100 + b; repaint(); return; }
    if (p.x < GX || p.x >= GR) return;
    for (int d = 0; d < 5; ++d)
        if (grooveR(d).expanded(0.0f, 2.0f).contains(p)) {   /* a drum lane: a hit in or out */
            const int i = stepAt(p.x), v = proc.grooveHit(d, i & 31);
            grooveSet = e.mods.isPopupMenu() ? (v == 1 ? '.' : 'g') : e.mods.isShiftDown() ? (v == 3 ? '.' : 'X') : (v ? '.' : 'x');
            drag = D_GROOVE;
            dragLane = d;
            lastPaint = -1;
            mouseDrag(e);
            return;
        }
    if (p.y >= RULER_Y && p.y < RULER_Y + RULER_H) {   /* LAST */
        drag = D_LAST;
        mouseDrag(e);
        return;
    }
    const int i = stepAt(p.x);
    if (p.y >= ROLL_Y && p.y < ROLL_B) {
        const int n = noteAt(p.y);
        auto &s = pt.seq[i];
        if (e.mods.isPopupMenu()) { if (s.gate) s.fl ^= BA_ACC; repaint(); return; }
        if (e.mods.isShiftDown()) { if (s.gate) s.fl ^= BA_SLD; repaint(); return; }
        dragStep = i;
        dragNote = n;
        if (s.gate && s.note == n) drag = D_MOVE;            /* (a click alone: off; dragged: its pitch) */
        else {
            drag = D_DRAW;
            s.note = (uint8_t)n;
            if (!s.gate) s.gate = 5;
            lastPaint = i;
            if (!proc.running.load()) proc.previewNote(n);
        }
        repaint();
        return;
    }
    const int l = laneAt(p.y);
    if (l >= 0) {
        drag = D_LANE;
        dragLane = l;
        auto r = laneR(l);
        const float v = (r.getBottom() - 3.0f - p.y) / (r.getHeight() - 6.0f);
        laneSet = (l == L_ACC || l == L_SLD) ? (laneValue(l, pt.seq[i]) > 0.5f ? 0.0f : 1.0f) : v;
        lastPaint = -1;
        mouseDrag(e);
    }
}

void Studio::mouseDrag(const juce::MouseEvent &e)
{
    auto &pt = proc.patch();
    const auto p = e.position;
    if (p.getDistanceFrom(downAt) > 3.0f) moved = true;
    switch (drag) {
    case D_LAST: {
        const int n = juce::jlimit(1, BA_STEPS, juce::roundToInt((p.x - GX) / CW));
        if (n != len()) proc.setValue(P_LAST, (float)(n - 1));
        break;
    }
    case D_MOVE: {
        const int n = juce::jlimit(12, 108, noteAt(p.y));
        if (moved && n != pt.seq[dragStep].note) {
            pt.seq[dragStep].note = (uint8_t)n;
            if (!proc.running.load()) proc.previewNote(n);
        }
        break;
    }
    case D_DRAW: {   /* each step passed gets the row's note */
        const int i = stepAt(p.x), n = noteAt(p.y);
        const int a = std::min(lastPaint, i), b = std::max(lastPaint, i);
        for (int k = a; k <= b; ++k) { pt.seq[k].note = (uint8_t)n; if (!pt.seq[k].gate) pt.seq[k].gate = 5; }
        lastPaint = i;
        break;
    }
    case D_GROOVE: {
        const int i = stepAt(p.x);
        const int a = lastPaint < 0 ? i : std::min(lastPaint, i), b = lastPaint < 0 ? i : std::max(lastPaint, i);
        for (int k = a; k <= b; ++k) proc.grooveSet(dragLane, k & 31, grooveSet);
        lastPaint = i;
        break;
    }
    case D_LANE: {
        auto r = laneR(dragLane);
        const int i = stepAt(p.x);
        float v = (r.getBottom() - 3.0f - p.y) / (r.getHeight() - 6.0f);
        if (dragLane == L_ACC || dragLane == L_SLD) v = laneSet;
        const int a = lastPaint < 0 ? i : std::min(lastPaint, i), b = lastPaint < 0 ? i : std::max(lastPaint, i);
        for (int k = a; k <= b; ++k) laneWrite(dragLane, pt.seq[k], v);
        lastPaint = i;
        break;
    }
    default: break;
    }
    repaint();
}

void Studio::mouseUp(const juce::MouseEvent &e)
{
    if (drag == D_MOVE && !moved) proc.patch().seq[dragStep].gate = 0;   /* (clicked on its note: off) */
    if (drag == D_BUTTON && pressed >= 100 && gBtnR(pressed - 100).contains(e.position)) {
        const int style = juce::jlimit(0, BA_NSTYLES - 1, juce::roundToInt(proc.value(ba::G_STYLE)));
        switch (pressed - 100) {
        case G_PREV: proc.setValue(ba::G_STYLE, (float)((style + BA_NSTYLES - 1) % BA_NSTYLES)); break;
        case G_NEXT: proc.setValue(ba::G_STYLE, (float)((style + 1) % BA_NSTYLES)); break;
        case G_ONOFF: proc.setValue(ba::G_ON, proc.value(ba::G_ON) > 0.5f ? 0.0f : 1.0f); break;
        case G_CLEAR:   /* every hit out (a built groove of its own, RESET brings the style back) */
            for (int l = 0; l < 5; ++l) for (int i = 0; i < 32; ++i) proc.grooveSet(l, i, '.');
            break;
        default: proc.grooveReset(); break;
        }
    }
    else if (drag == D_BUTTON && pressed >= 0 && pressed < NB && btnR(pressed).contains(e.position)) button(pressed);
    pressed = -1;
    drag = D_NONE;
    repaint();
}

void Studio::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    if (std::abs(w.deltaY) < 0.01f) return;
    low = juce::jlimit(12, 108 - ROWS + 1, low + (w.deltaY > 0.0f ? 12 : -12));
    repaint();
}

void Studio::button(int b)
{
    auto &pt = proc.patch();
    const int L = len();
    switch (b) {
    case B_CLEAR:
        for (auto &s : pt.seq) { s.gate = 0; s.fl = 0; s.mod = 64; s.pe = 0; s.prob = 0; }
        break;
    case B_RANDOM: proc.randomize(juce::Random::getSystemRandom().nextInt() & 0x7fffffff); fitRoll(); break;
    case B_LEFT:
    case B_RIGHT: {   /* the steps 1..LAST rotated by one */
        std::vector<ba_step> c(pt.seq, pt.seq + L);
        for (int i = 0; i < L; ++i) pt.seq[i] = c[(size_t)((b == B_LEFT ? i + 1 : i - 1 + L) % L)];
        break;
    }
    case B_OCTDN:
    case B_OCTUP:
        for (int i = 0; i < BA_STEPS; ++i) {
            const int n = pt.seq[i].note + (b == B_OCTUP ? 12 : -12);
            if (n >= 12 && n <= 108) pt.seq[i].note = (uint8_t)n;
        }
        fitRoll();
        break;
    case B_DOUBLE:
        if (L * 2 <= BA_STEPS) {
            for (int i = 0; i < L; ++i) pt.seq[L + i] = pt.seq[i];
            proc.setValue(P_LAST, (float)(L * 2 - 1));
        }
        break;
    case B_PANEL: if (onClose) onClose(); break;
    default: break;
    }
}

bool Studio::keyPressed(const juce::KeyPress &k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    if (k == juce::KeyPress::spaceKey) { if (proc.running.load()) proc.stop(); else proc.play(); return true; }
    return false;
}

void Studio::timerCallback()
{
    /* only when something moved: the play head, the groove's step, the knobs behind it (LAST, the style) */
    const int gs = proc.grooveStep.load(), now = proc.running.load() ? proc.stepNow.load() : -1;
    const int look = len() * 64 + juce::roundToInt(proc.value(ba::G_STYLE)) * 2 + (proc.value(ba::G_ON) > 0.5f ? 1 : 0) + (proc.grooveEdited() ? 100000 : 0);
    if (now != shown || gs != lastGroove || look != seen) repaint();
    shown = now;
    lastGroove = gs;
    seen = look;
}
} // namespace ba_ui
