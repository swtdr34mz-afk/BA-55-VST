/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 swtdr34mz (BA-55) */
#include "LxrGroove.h"
#include "lxr_host.h"
#include "Parameters.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace {
std::mutex &lxrLock() { static std::mutex m; return m; }
LxrGroove *owner = nullptr;                       /* whose state the engine's globals hold now */
std::vector<char> &blankState() { static std::vector<char> b; return b; }   /* the engine just started, no kit */
int clamp127(float v) { return std::max(0, std::min(127, (int)std::lround(v))); }
}

LxrGroove::LxrGroove()
{
    std::lock_guard<std::mutex> l(lxrLock());
    if (blankState().empty()) {                       /* (the first instance: the engine as it starts, kept) */
        lxr_init();
        blankState().resize(lxr_state_size());
        lxr_save(blankState().data());
    }
    if (owner != nullptr) lxr_save(owner->state.data());
    lxr_load(blankState().data());
    owner = this;
    state.resize(blankState().size());
    pending.reserve(32);
    applyKit(true);
    lxr_save(state.data());
}

LxrGroove::~LxrGroove()
{
    std::lock_guard<std::mutex> l(lxrLock());
    if (owner == this) owner = nullptr;
}

void LxrGroove::attach(ba_engine *e, const ba_groove *g)
{
    gv = g;
    e->drum_hit = &LxrGroove::hit;
    e->drum_render = &LxrGroove::render;
    e->drum_user = this;
}

void LxrGroove::lockIn()
{
    if (owner == this) return;
    if (owner != nullptr) lxr_save(owner->state.data());
    lxr_load(state.data());
    owner = this;
}

/* the kit: the LXR's init kit, then the GROOVE's style and knobs on its kick, snare, hats and perc */
void LxrGroove::applyKit(bool all)
{
    const int style = gv ? gv->style : 0, kick = gv ? gv->kick : 64, tune = gv ? gv->tune : 64, hats = gv ? gv->hats : 90;
    if (all) {
        for (int p = 0; p < lxr_param_count(); ++p) lxr_param(p, lxr_init_kit(p));
        for (int v = 0; v < 6; ++v) {
            /* velocity: the voice's level (ghost notes quieter, accents louder); the LFOs on but silent */
            lxr_velocity_target(v, PAR_VOL1 + v);
            lxr_param(PAR_VELO_MOD_AMT_1 + v, 90);
            lxr_lfo_target(v, PAR_VOL1 + v);
            lxr_param(PAR_AMOUNT_LFO1 + v, 0);
        }
        kitStyle = kitKick = kitTune = kitHats = -1;
    }
    if (style == kitStyle && kick == kitKick && tune == kitTune && hats == kitHats) return;
    float ktune, kdec, kclick, kdrive;
    int snare, perc;
    ba_groove_style_info(style, &ktune, &kdec, &kclick, &kdrive, &snare, &perc);
    const float km = (float)kick / 127.0f, tn = ((float)tune - 64.0f) / 64.0f;
    /* the kick: its pitch from the style and TUNE; KICK short and punchy .. long and boomy */
    lxr_param(PAR_COARSE1, clamp127(31.0f + 12.0f * std::log2(ktune / 50.0f) + 7.0f * tn));
    lxr_param(PAR_VELOD1, clamp127(21.0f * std::pow(kdec / 0.35f, 0.6f) * std::pow(2.0f, (km - 0.5f) * 1.6f)));
    lxr_param(PAR_MODAMNT1, clamp127(40.0f + 14.0f * (1.0f - km) + 20.0f * kclick));
    lxr_param(PAR_DRIVE1, clamp127(40.0f + 60.0f * kdrive * (0.6f + 0.8f * km)));
    /* clap or snare */
    lxr_param(PAR_COARSE4, clamp127(45.0f + 6.0f * tn));
    lxr_param(PAR_REPEAT4, snare ? 0 : 34);
    lxr_param(PAR_MIX1, snare ? 61 : 112);
    lxr_param(PAR_VELOD4, snare ? 10 : 16);
    /* the hats' level */
    lxr_param(PAR_VOL6, clamp127((float)hats));
    /* the perc: a tom lower, a blip higher, by TUNE */
    lxr_param(PAR_COARSE2, clamp127((perc == 2 ? 36.0f : 52.0f) + 6.0f * tn));
    kitStyle = style; kitKick = kick; kitTune = tune; kitHats = hats;
}

void LxrGroove::hit(void *self, int lane, float vel, int extra)
{
    auto *g = static_cast<LxrGroove *>(self);
    const int v = std::max(1, std::min(127, (int)std::lround(vel * 127.0f)));
    switch (lane) {
    case 0: g->pending.push_back({ 0, v, 60 }); break;
    case 1: g->pending.push_back({ 3, v, 60 }); break;
    case 2:
        g->pending.push_back({ 5, v, 60 });
        if (extra) g->pending.push_back({ 5, std::max(1, v * 2 / 3), 60 });   /* (a roll: the second hit in the next block) */
        break;
    case 3: g->pending.push_back({ 6, v, 60 }); break;
    default:
        if (extra == 0) g->pending.push_back({ 2, v, 60 });                    /* rim: Drum 3 */
        else if (extra == 2) g->pending.push_back({ 1, v, 48 + (int)(g->rnd % 7u) });
        else {
            g->rnd = g->rnd * 1664525u + 1013904223u;
            g->pending.push_back({ 1, v, 60 + (int)((g->rnd >> 24) % 25u) });   /* blip: a random pitch */
        }
        break;
    }
}

void LxrGroove::render(void *self, float *l, float *r, int n)
{
    auto *g = static_cast<LxrGroove *>(self);
    /* nothing to play and the drums have rung out (half a second of silence): no work at all */
    if (g->pending.empty() && g->fifoN == 0 && g->quiet > 22050) {
        std::memset(l, 0, sizeof(float) * (size_t)n);
        std::memset(r, 0, sizeof(float) * (size_t)n);
        return;
    }
    std::lock_guard<std::mutex> lk(lxrLock());
    g->lockIn();
    g->applyKit(false);
    const int B = lxr_block();
    while (g->fifoN < n) {
        /* the hits waiting go into the next block (a roll's second hit one block later) */
        bool hatDone = false;
        size_t keep = 0;
        for (size_t i = 0; i < g->pending.size(); ++i) {
            const auto h = g->pending[i];
            if (h.track == 5 && hatDone) { g->pending[keep++] = h; continue; }
            if (h.track == 5) hatDone = true;
            lxr_trigger(h.track, h.vel, h.note);
        }
        g->pending.resize(keep);
        lxr_render(g->fifoL + g->fifoN, g->fifoR + g->fifoN);
        g->fifoN += B;
    }
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max(peak, std::max(std::abs(g->fifoL[i]), std::abs(g->fifoR[i])));
    g->quiet = peak < 1.0e-5f ? g->quiet + n : 0;
    std::memcpy(l, g->fifoL, sizeof(float) * (size_t)n);
    std::memcpy(r, g->fifoR, sizeof(float) * (size_t)n);
    g->fifoN -= n;
    std::memmove(g->fifoL, g->fifoL + n, sizeof(float) * (size_t)g->fifoN);
    std::memmove(g->fifoR, g->fifoR + n, sizeof(float) * (size_t)g->fifoN);
}
