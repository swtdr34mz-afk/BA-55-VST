# HANDOFF – BA-55 (plugin)

## State (13.12.2026)
- Released up to 1.0.8; the GROOVE rework (PR #10) is merged: a kit and pattern per style on the LXR (src/LxrGroove.cpp
  `KITS`, dsp/ba55_groove.c plugin-only `STYLES`), only kick, clap and hats (acid keeps rimshots, dubstep a heavy
  snare), swing on the drums, hits at their sample position, RELEASE = kick length + pump release.
- STUDIO view (PR #11, src/Studio.cpp): piano roll over 64 steps, lanes ACCENT/SLIDE/GATE/MOD/P.ENV/CHANCE, length
  ruler, the GROOVE's drums; opened by STUDIO in the PATCH section. Tests in tools/ba_ui_test.cpp.
- Resonance: bite only at the top of the knob, factory patches as before; ear guard above ~5 kHz (1.0.7/1.0.8).
- 22.12.2026: the DAW's position goes through `src/HostClock.h` (every block starts where the last one ended; loops followed).

- 22.12.2026: the plugin has its own voice, `dsp/ba55_db01.c` (included by ba55_voice.c under BA_EXTERNAL_DRUMS; the
  FM-1 keeps `voice_render`). Why: the old `svf_run` saturated the filter's STORED state every sample - a leak that cost
  25 dB of resonance and up to 12 dB of bass. Never saturate the state; the new filter saturates the integrators' input
  (slew limit), 4x oversampled. The FM-1 firmware still has the old filter.

## Open
- The new voice was built from the manual, reviews and measurements, not against recordings of a real DB-01.
- The homepage manual does not describe the STUDIO view yet.
- Grooves and the new claps were measured, not listened to: wait for feedback.

## Next
- Feedback on the STUDIO view and the grooves.
