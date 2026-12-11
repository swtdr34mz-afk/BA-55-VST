# BA-55

A bassline plugin in the spirit of the Erica Synths Bassline DB-01, by **swtdr34mz** – the sound core of the
BA-55 FM-1 mod (the very same C files, in `dsp/`) as a VST3 / AU / LV2 plugin and a standalone app.

- **The voice**: one VCO (triangle, saw, square) with sub and noise, BBD detune, overdrive, an aggressive 12 dB
  LP/BP filter that self-oscillates, a VCA that can drone, an LFO with ten shapes.
- **The sequencer**: 64 steps (four bars of 16) with note, gate, accent, slide, a mod track to the cutoff, a pitch
  envelope and a chance per step; last step, play modes, shuffle, scales, random patterns, an arpeggiator.
  It follows the DAW's transport while the DAW plays, and runs on its own (PLAY) while it is stopped.
- **On top**: GROOVE (kick, drums and a pumping sidechain in ten styles) - its drums played by the LXR sound engine of
  [OpenElixir-02](https://github.com/tunefish777/openelixir-02) v1.4 (Erica Synths LXR-02 firmware, modified) - 12 filterbank effects and a reverb.

Formats: Windows VST3 · Mac VST3, AU, Standalone with installer · Linux VST3, LV2, Standalone.

Unofficial and independent – not affiliated with Erica Synths.

## Build

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

The panel's picture and the tests: `-DBA_TOOLS=ON`, then `ba_render out.png` and `ba_ui_test`.

Licence: GPL-3.0 (the LXR engine in `lxr/` is GPL-3.0; see `lxr/NOTICE.md`). BA-55's own files in `dsp/` and
`src/` were MPL-2.0 and are used here under the GPL-3.0 (MPL-2.0 allows that).

"Erica Synths" and "LXR" are names of Erica Synths; this plugin is not affiliated with or approved by them.

Fonts: Michroma, Fira Sans and Monoton (SIL Open Font License, see fonts/).
