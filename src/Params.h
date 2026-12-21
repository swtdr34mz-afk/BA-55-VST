/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* BA-55's parameters for the host: the core's (dsp/ba55_core.h, BA_PARAMS: the same list the FM-1 reads), then the
 * GROOVE's and the plugin's own. A knob holds 0..127 as the core does; a list or a switch holds its entry. */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ba55_core.h"

namespace ba {

enum {
    G_ON = BA_NP, G_STYLE, G_KICK, G_DRUMS, G_PUMP, G_REL, G_HATS, G_TUNE, G_VAR,
    X_BPM, X_VOLUME, X_WEIGHT, X_EXCITE, X_SEQ,
    NPARAM
};

inline bool isList(int p) { return p < BA_NP && (BA_PARAMS[p].kind == MK_LIST || BA_PARAMS[p].kind == MK_SW); }
inline int listCount(int p) { return p == P_LAST ? BA_STEPS : BA_PARAMS[p].n; }

/* the host's value range of a parameter */
inline float maxOf(int p)
{
    if (p < BA_NP) return isList(p) ? (float)(listCount(p) - 1) : 127.0f;
    switch (p) {
    case G_ON: return 1.0f;
    case X_SEQ: return 1.0f;
    case G_STYLE: return (float)(BA_NSTYLES - 1);
    case X_BPM: return 300.0f;
    default: return 127.0f;
    }
}
inline float minOf(int p) { return p == X_BPM ? 30.0f : 0.0f; }

juce::String paramId(int p);
juce::String paramName(int p);
float defaultOf(int p);
juce::String valueText(int p, float v, bool synced = false);   /* as the display shows it (synced: LFO SYNC on) */
/* a core parameter's host value (0..127 or the entry) as the core's byte, and back */
int toCore(int p, float v);
float fromCore(int p, int byte);

juce::AudioProcessorValueTreeState::ParameterLayout layout();

} // namespace ba
