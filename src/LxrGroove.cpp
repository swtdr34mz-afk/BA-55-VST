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
    eng = e;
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

/* the kits: one per style, on top of the LXR's init kit. Kick on Drum 1, clap / snare on the Snare (repeats > 0: a
 * clap), hats on the HiHat, perc on Drum 2 (conga, blip, tom) or Drum 3 (rim). Waves: 0 sine, 1 tri, 2 saw, 3 square,
 * 4 noise (silent on the hats: they are square oscillators, as on the 808/909); filter 0 LP, 1 HP, 2 BP; decimation 127 = clean, lower = crushed. */
struct Kit {
    float kHz, kLen;                       /* kick: pitch, length (s) with RELEASE in the middle */
    int kEg, kAmt, kDrive, kClick, kWave, kFm, kDec;
    int sCoarse, sWave, sNoise, sNoiseF, sLen, sRep, sFilt, sReso, sType, sDist, sDec;
    int hCoarse, hW1, hW2, hW3, hF1, hF2, hClosed, hOpen, hFilt, hReso, hDist, hDec;
    int pCoarse, pLen, pEg, pAmt, pFm, pDec;   /* Drum 2 (conga / blip / tom) */
    int rCoarse;                               /* Drum 3 (rim) */
    float gain;                                /* (the styles about equally loud) */
};
static const Kit KITS[BA_NSTYLES] = {
    /* HOUSE: round warm kick, short clap, soft 909-ish hats */
    { 54, .38f, 30, 40, 55, 20, 0, 0, 127, 45, 1, 110, 110, 10, 30, 105, 0, 0, 63, 127, 44, 3, 3, 3, 60, 110, 6, 24, 108, 10, 63, 127, 62, 12, 20, 30, 0, 127, 60, 1.2f },
    /* TECHHOUSE: tight punchy kick, snappy dry clap, bright short hats */
    { 51, .27f, 22, 52, 75, 45, 0, 0, 127, 47, 1, 108, 127, 9, 28, 115, 0, 0, 66, 127, 56, 3, 3, 3, 70, 120, 4, 10, 112, 0, 70, 127, 58, 10, 18, 34, 0, 127, 64, 1.1f },
    /* TECHNO: long, distorted, rumbling kick, dark short clap, metallic ride-like hats */
    { 47, .55f, 34, 48, 110, 30, 0, 0, 127, 43, 1, 112, 100, 10, 30, 95, 10, 0, 70, 127, 70, 3, 3, 2, 80, 120, 5, 30, 100, 40, 90, 127, 36, 22, 40, 40, 30, 100, 56, 0.62f },
    /* TRANCE: clean punchy kick, bright clap, airy rolling hats */
    { 50, .30f, 24, 60, 60, 55, 0, 0, 127, 50, 1, 108, 127, 10, 30, 120, 0, 0, 63, 127, 64, 3, 3, 3, 60, 110, 4, 22, 108, 0, 63, 127, 60, 10, 20, 30, 0, 127, 66, 1.2f },
    /* ACID: 909-style kick with its click, 909 clap, crisp 909 hats and rimshot */
    { 52, .35f, 28, 50, 80, 60, 0, 0, 127, 46, 1, 108, 120, 10, 32, 112, 0, 0, 70, 127, 58, 3, 3, 3, 70, 115, 5, 20, 108, 0, 70, 127, 60, 10, 20, 30, 0, 127, 70, 1.0f },
    /* DNB: short clicky kick, a tight clap, crisp fast hats */
    { 58, .20f, 16, 70, 70, 80, 0, 0, 127, 52, 1, 105, 127, 8, 26, 120, 0, 0, 70, 127, 66, 3, 3, 3, 70, 120, 3, 14, 120, 0, 70, 127, 62, 8, 16, 30, 0, 127, 80, 1.25f },
    /* DUBSTEP: deep punchy kick, a big clean snare with body, plain metal hats */
    { 46, .42f, 30, 50, 80, 45, 0, 0, 127, 50, 1, 95, 120, 14, 0, 115, 0, 0, 75, 127, 60, 3, 3, 3, 65, 115, 4, 18, 110, 0, 80, 127, 32, 20, 40, 44, 0, 127, 60, 0.9f },
    /* GLITCHPOP: tiny clicky kick, a crushed clap, square hats - bitcrushed */
    { 60, .18f, 12, 80, 60, 90, 0, 0, 70, 54, 1, 105, 127, 8, 26, 118, 0, 0, 66, 100, 72, 3, 3, 3, 90, 100, 3, 12, 110, 0, 80, 45, 70, 6, 10, 60, 50, 60, 84, 1.3f },
    /* EDM: huge driven kick with a big click, wide clap, bright open hats */
    { 48, .45f, 30, 70, 120, 100, 0, 0, 127, 47, 1, 110, 127, 11, 32, 122, 0, 0, 70, 127, 66, 3, 3, 3, 70, 115, 4, 26, 108, 0, 75, 127, 60, 10, 20, 30, 0, 127, 66, 0.58f },
    /* IDM: short tonal FM kick, a tight dry snare, FM metal hats - lightly crushed */
    { 65, .16f, 10, 90, 50, 70, 1, 40, 90, 58, 1, 100, 127, 7, 0, 118, 0, 0, 66, 110, 80, 0, 3, 2, 100, 40, 3, 16, 90, 70, 63, 85, 70, 7, 12, 50, 80, 90, 90, 1.3f },
};

void LxrGroove::applyKit(bool all)
{
    const int style = gv ? std::max(0, std::min(BA_NSTYLES - 1, (int)gv->style)) : 0;
    const int kick = gv ? gv->kick : 64, tune = gv ? gv->tune : 64, hats = gv ? gv->hats : 90, rel = gv ? gv->rel : 60;
    if (all) {
        for (int p = 0; p < lxr_param_count(); ++p) lxr_param(p, lxr_init_kit(p));
        for (int v = 0; v < 6; ++v) {
            /* velocity: the voice's level (ghost notes quieter, accents louder); the LFOs on but silent */
            lxr_velocity_target(v, PAR_VOL1 + v);
            lxr_param(PAR_VELO_MOD_AMT_1 + v, 127);   /* (ghost, normal and accent clearly apart) */
            lxr_lfo_target(v, PAR_VOL1 + v);
            lxr_param(PAR_AMOUNT_LFO1 + v, 0);
        }
        kitStyle = kitKick = kitTune = kitHats = kitRel = -1;
    }
    if (style == kitStyle && kick == kitKick && tune == kitTune && hats == kitHats && rel == kitRel) return;
    const Kit &k = KITS[style];
    const float km = (float)kick / 127.0f, rm = (float)rel / 127.0f, tn = ((float)tune - 64.0f) / 64.0f;
    if (style != kitStyle) {               /* the style's sound (the knobs below only move parts of it) */
        lxr_param(PAR_OSC_WAVE_DRUM1, k.kWave);
        lxr_param(PAR_FMAMNT1, k.kFm);
        lxr_param(PAR_FM_FREQ1, k.kFm ? 90 : 0);
        lxr_param(PAR_MOD_EG1, k.kEg);
        lxr_param(PAR_TRANS1_WAVE, 1);
        lxr_param(PAR_TRANS1_FREQ, 40);
        lxr_param(PAR_VOICE_DECIMATION1, k.kDec);
        lxr_param(PAR_OSC_WAVE_SNARE, k.sWave);
        lxr_param(PAR_MIX1, k.sNoise);
        lxr_param(PAR_NOISE_FREQ1, k.sNoiseF);
        lxr_param(PAR_VELOD4, k.sLen);
        lxr_param(PAR_REPEAT4, k.sRep);
        lxr_param(PAR_FILTER_FREQ_4, k.sFilt);
        lxr_param(PAR_RESO_4, k.sReso);
        lxr_param(PAR_FILTER_TYPE_4, k.sType);
        lxr_param(PAR_SNARE_DISTORTION, k.sDist);
        lxr_param(PAR_VOL4, k.sRep ? 96 : 118);   /* (a clap a bit back in the mix, the dubstep snare up front) */
        lxr_param(PAR_VOICE_DECIMATION4, k.sDec);
        lxr_param(PAR_WAVE1_HH, k.hW1);
        lxr_param(PAR_WAVE2_HH, k.hW2);
        lxr_param(PAR_WAVE3_HH, k.hW3);
        lxr_param(PAR_MOD_OSC_F1, k.hF1);
        lxr_param(PAR_MOD_OSC_F2, k.hF2);
        lxr_param(PAR_VELOD6_CLOSED, k.hClosed);
        lxr_param(PAR_VELOD6_OPEN, k.hOpen);
        lxr_param(PAR_FILTER_FREQ_6, k.hFilt);
        lxr_param(PAR_RESO_6, k.hReso);
        lxr_param(PAR_HAT_DISTORTION, k.hDist);
        lxr_param(PAR_VOICE_DECIMATION6, k.hDec);
        lxr_param(PAR_VOICE_DECIMATION5, k.hDec);
        lxr_param(PAR_VELOD2, k.pLen);
        lxr_param(PAR_MOD_EG2, k.pEg);
        lxr_param(PAR_MODAMNT2, k.pAmt);
        lxr_param(PAR_FMAMNT2, k.pFm);
        lxr_param(PAR_FM_FREQ2, k.pFm ? 70 : 0);
        lxr_param(PAR_VOICE_DECIMATION2, k.pDec);
        lxr_param(PAR_VOICE_DECIMATION3, k.pDec);
    }
    /* the kick: its pitch from the style and TUNE; RELEASE how long it rings (and how slowly the bass comes back);
       KICK how hard it hits - soft and round .. clicky, driven, a deep pitch drop */
    const float len = k.kLen * std::pow(2.0f, (rm - 0.5f) * 3.0f) * std::pow(2.0f, (km - 0.5f) * 0.5f);
    lxr_param(PAR_COARSE1, clamp127(31.0f + 12.0f * std::log2(k.kHz / 50.0f) + 7.0f * tn));
    lxr_param(PAR_VELOD1, clamp127(10.0f + len / 0.024f));   /* (its decay rings about 24 ms per step) */
    lxr_param(PAR_MODAMNT1, clamp127((float)k.kAmt * (0.6f + 0.8f * km)));
    lxr_param(PAR_DRIVE1, clamp127((float)k.kDrive * (0.5f + km)));
    lxr_param(PAR_TRANS1_VOL, clamp127((float)k.kClick * (0.4f + 1.2f * km)));
    /* clap / snare, perc, rim and hats follow TUNE too */
    lxr_param(PAR_COARSE4, clamp127((float)k.sCoarse + 6.0f * tn));
    lxr_param(PAR_COARSE2, clamp127((float)k.pCoarse + 6.0f * tn));
    lxr_param(PAR_COARSE3, clamp127((float)k.rCoarse + 6.0f * tn));
    lxr_param(PAR_COARSE6, clamp127((float)k.hCoarse + 4.0f * tn));
    /* the hats' level */
    lxr_param(PAR_VOL6, clamp127((float)hats));
    kitStyle = style; kitKick = kick; kitTune = tune; kitHats = hats; kitRel = rel;
}

void LxrGroove::hit(void *self, int lane, float vel, int extra)
{
    auto *g = static_cast<LxrGroove *>(self);
    const int v = std::max(1, std::min(127, (int)std::lround(std::pow(vel, 1.5f) * 127.0f)));   /* (ghost -14 dB, accent +3.7 dB) */
    const int at = g->eng ? std::max(0, g->eng->drum_at) : 0;     /* (where in this block the step falls) */
    switch (lane) {
    case 0: g->pending.push_back({ 0, v, 60, at }); break;
    case 1: g->pending.push_back({ 3, v, 60, at }); break;
    case 2:
        g->pending.push_back({ 5, v, 60, at });
        if (extra) g->pending.push_back({ 5, std::max(1, v * 2 / 3), 60, at + 3 * lxr_block() });   /* (a roll) */
        break;
    case 3: g->pending.push_back({ 6, v, 60, at }); break;
    default:
        if (extra == 0) g->pending.push_back({ 2, v, 60, at });                /* rim: Drum 3 */
        else if (extra == 2) g->pending.push_back({ 1, v, 48 + (int)(g->rnd % 7u), at });   /* tom */
        else {                                                                  /* conga / blip: a pitch around */
            g->rnd = g->rnd * 1664525u + 1013904223u;
            g->pending.push_back({ 1, v, 60 + (int)((g->rnd >> 24) % 25u), at });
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
        /* each hit in the block of its place (the blocks are 64 samples, as on the hardware); a hit for later waits */
        bool hatDone = false;
        size_t keep = 0;
        for (size_t i = 0; i < g->pending.size(); ++i) {
            const auto h = g->pending[i];
            if (h.at >= g->fifoN + B / 2 || (h.track == 5 && hatDone)) { g->pending[keep++] = h; continue; }
            if (h.track == 5) hatDone = true;
            lxr_trigger(h.track, h.vel, h.note);
        }
        g->pending.resize(keep);
        lxr_render(g->fifoL + g->fifoN, g->fifoR + g->fifoN);
        g->fifoN += B;
    }
    for (auto &h : g->pending) h.at = std::max(0, h.at - n);   /* (still waiting: their place in the next call) */
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max(peak, std::max(std::abs(g->fifoL[i]), std::abs(g->fifoR[i])));
    g->quiet = peak < 1.0e-5f ? g->quiet + n : 0;
    const float gn = KITS[std::max(0, std::min(BA_NSTYLES - 1, g->kitStyle))].gain;
    for (int i = 0; i < n; ++i) { l[i] = g->fifoL[i] * gn; r[i] = g->fifoR[i] * gn; }
    g->fifoN -= n;
    std::memmove(g->fifoL, g->fifoL + n, sizeof(float) * (size_t)g->fifoN);
    std::memmove(g->fifoR, g->fifoR + n, sizeof(float) * (size_t)g->fifoN);
}
