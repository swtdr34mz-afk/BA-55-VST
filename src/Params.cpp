/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
#include "Params.h"

namespace ba {

static const char *const EXTRA_NAME[NPARAM - BA_NP] = { "Groove On", "Groove Style", "Groove Kick", "Groove Drums",
                                                         "Groove Pump", "Groove Release", "Groove Hats", "Groove Tune",
                                                         "Groove Variation", "Tempo", "Volume", "Weight", "Excite", "Sequencer" };
static const char *const EXTRA_ID[NPARAM - BA_NP] = { "groove_on", "groove_style", "groove_kick", "groove_drums",
                                                       "groove_pump", "groove_release", "groove_hats", "groove_tune",
                                                       "groove_var", "tempo", "volume", "weight", "excite", "sequencer" };

juce::String paramName(int p) { return p < BA_NP ? juce::String(BA_PARAMS[p].name) : juce::String(EXTRA_NAME[p - BA_NP]); }

juce::String paramId(int p)
{
    if (p >= BA_NP) return EXTRA_ID[p - BA_NP];
    juce::String s = juce::String(BA_PARAMS[p].name).toLowerCase();
    return s.replaceCharacter(' ', '_');
}

float defaultOf(int p)
{
    if (p < BA_NP) {
        const int d = BA_PARAMS[p].def;
        return isList(p) ? (float)juce::jlimit(0, listCount(p) - 1, d) : (float)d;
    }
    ba_groove g;
    ba_groove_init(&g);
    switch (p) {
    case G_ON: return 0.0f;
    case G_STYLE: return (float)g.style;
    case G_KICK: return g.kick;
    case G_DRUMS: return g.drums;
    case G_PUMP: return g.pump;
    case G_REL: return g.rel;
    case G_HATS: return g.hats;
    case G_TUNE: return g.tune;
    case G_VAR: return g.var;
    case X_BPM: return 120.0f;
    case X_WEIGHT: return 48.0f;
    case X_EXCITE: return 0.0f;
    case X_SEQ: return 1.0f;   /* (the sequencer runs with the DAW; off: MIDI notes play the voice) */
    default: return 100.0f;   /* volume */
    }
}

int toCore(int p, float v)
{
    const int i = juce::roundToInt(v);
    if (isList(p)) return ba_list_value(p, i);
    return juce::jlimit(0, 127, i);
}

float fromCore(int p, int byte)
{
    if (isList(p)) return (float)ba_list_index(p, byte);
    return (float)juce::jlimit(0, 127, byte);
}

static juce::String ms(float m) { return m >= 1000.0f ? juce::String(m / 1000.0f, 2) + " s" : juce::String(juce::roundToInt(m)) + " ms"; }

juce::String valueText(int p, float v, bool synced)
{
    const int i = juce::roundToInt(v);
    if (p < BA_NP) {
        if (p == P_LAST) return juce::String(i + 1);
        if (isList(p)) {
            auto *names = BA_PARAMS[p].names;
            return names ? juce::String(names[juce::jlimit(0, BA_PARAMS[p].n - 1, i)]) : juce::String(i + 1);
        }
        switch (p) {
        case P_CUTOFF: { float hz = ba_cutoff_hz(i); return hz >= 1000.0f ? juce::String(hz / 1000.0f, 1) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz"; }
        case P_FDECAY: return ms(ba_fdecay_ms(i));
        case P_VREL: { float m = ba_vrel_ms(i); return m < 0.0f ? juce::String("OPEN") : ms(m); }
        case P_LRATE:
            if (synced) return juce::String(BA_SYNC_NAME[(i * (BA_NSYNC - 1) + 63) / 127]);   /* as the engine picks it */
            { float hz = ba_lfo_hz(i); return juce::String(hz, hz < 10.0f ? 2 : 0) + " Hz"; }
        case P_GLIDE: return i == 0 ? juce::String("OFF") : ms(ba_glide_ms(i));
        case P_SHUFFLE: return juce::String(50 + juce::roundToInt((float)i / 127.0f * 25.0f)) + " %";
        case P_RVFILT: return i == 64 ? juce::String("0") : juce::String(i - 64);
        default: return juce::String(juce::roundToInt((float)i / 127.0f * 100.0f)) + " %";
        }
    }
    switch (p) {
    case G_ON: return i ? "ON" : "OFF";
    case X_SEQ: return i ? "WITH THE DAW" : "OFF - MIDI ONLY";
    case G_STYLE: return BA_STYLE_NAME[juce::jlimit(0, BA_NSTYLES - 1, i)];
    case G_TUNE: return i == 64 ? juce::String("0") : juce::String(i - 64);
    case X_BPM: return juce::String(i) + " BPM";
    case X_VOLUME: return juce::String(juce::Decibels::gainToDecibels(juce::jmax(1e-4f, (float)i / 100.0f)), 1) + " dB";
    default: return juce::String(juce::roundToInt((float)i / 127.0f * 100.0f)) + " %";
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int p = 0; p < NPARAM; ++p) {
        const int lo = (int)minOf(p), hi = (int)maxOf(p);
        auto attr = juce::AudioParameterIntAttributes().withStringFromValueFunction([p](int v, int) { return valueText(p, (float)v); });
        l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID(paramId(p), 1), paramName(p), lo, hi,
                                                        (int)defaultOf(p), attr));
    }
    return l;
}

} // namespace ba
