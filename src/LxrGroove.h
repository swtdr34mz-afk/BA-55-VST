/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The GROOVE's drums played by the LXR engine of OpenElixir-02 v1.4 (lxr/): the core picks the hits (style, VAR) and
 * pumps the bass, this plays them - kick on the LXR's Drum 1, clap / snare on its Snare (a clap: the snare's repeats
 * and more noise), the hats on its HiHat (closed and open), the perc on Drum 2 (blip, tom) or Drum 3 (rim). The kit
 * is the LXR's init kit with a sound of its own per style, shaped by KICK, RELEASE, TUNE and HATS.
 *
 * The LXR engine keeps its state in globals: every BA-55 in a host has its own copy of it and swaps it in under one
 * lock (only when another instance played last). Its blocks are 64 samples, as on the hardware: a hit sounds at the
 * next block, as it does there. */
#pragma once
#include <cstddef>
#include <vector>
#include "ba55_core.h"

class LxrGroove
{
public:
    LxrGroove();
    ~LxrGroove();
    /* the core's hooks (ba_engine's drum_hit / drum_render), and what the knobs are now */
    static void hit(void *self, int lane, float vel, int extra);
    static void render(void *self, float *l, float *r, int n);
    void attach(ba_engine *e, const ba_groove *g);
private:
    void lockIn();
    void applyKit(bool all);
    const ba_groove *gv = nullptr;
    std::vector<char> state;
    struct Hit { int track, vel, note, at; };   /* at: the sample in this call where it starts */
    std::vector<Hit> pending;
    float fifoL[320] = {}, fifoR[320] = {};   /* (up to 256 asked for, plus a block) */
    int quiet = 0;                  /* samples of silence in a row (none: the engine rests) */
    int fifoN = 0;
    int kitStyle = -1, kitKick = -1, kitTune = -1, kitHats = -1, kitRel = -1;
    ba_engine *eng = nullptr;
    unsigned rnd = 0x1234567u;
};
