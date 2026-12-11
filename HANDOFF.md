# HANDOFF – BA-55 (plugin)

## State (11.12.2026)
- First version on the branch `first-version` (draft PR, label `hold` until the look is approved).
- Sound: the FM-1 mod's core (dsp/, v0.3.1) at 44.1 kHz, resampled to the host's rate; output guard (DC, -3 dBFS
  limiter, broken numbers -> clean restart).
- Sequencer: host transport -> a MIDI clock from the host's beat (with SHUFFLE); host stopped -> PLAY/STOP/pause.
  A host start or a jump starts the pattern from step 1 at the next sixteenth.
- Panel: after the DB-01 photo (1622 x 1240): lobed knobs, toggles (WAVE, LP/BP), 14-seg display, SHIFT functions on
  the 16 step buttons (ACC, SLIDE, MOD, PITCH ENV, LAST STEP, PLAY MODE (+ chance), TRANSP, SCALE, ARPEGG, LFO,
  RND PATT, CLEAR, COPY, PASTE, BANK (load a file), PATTERN (factory 1-16)); REC: MIDI keys into the chosen step.
  The EXTRA strip: PATCH (display, < > SAVE LOAD INIT), LFO + PLAY, GROOVE, FX.
- Tests: tools/ba_ui_test.cpp all green (window, state, every patch, release, host clock, groove, guard, panel).

## Since then (11.12.2026, evening)
- Look: F1VE's powder coat (lamp upper right), knobs traced after the photos (skirt, lobed cap, studio window in
  the gloss), glossy silicone buttons, SOLARIUM toggles, one light colour: cyan. Pictures at 2 or 3 px a unit.
- GROOVE's drums now on the LXR engine of OpenElixir-02 v1.4 (lxr/, GPL-3.0 -> the plugin is GPL-3.0): kick Drum1,
  clap/snare Snare (clap = repeats + noise), hats HiHat, perc Drum2/Drum3; kit = LXR init kit shaped per style.
  State swapped per instance (test: two instances = alone). 16 factory patches stay (decided).

## Open
- Tom's verdict on the look after the facelift, and on the LXR groove sound (WAVs sent).
- Windows (MSVC) build of lxr/ untested (repo private: Linux only); check when it goes public.
- Manual on the homepage (tools/manuals/content.py, slug ba-55-vst) -> TipsText.h / ManualText.h from it; homepage card.
- Presets: the 16 factory patches of the mod for now (Init + 3 SIGNATURE concept not decided for this one).
- When the repo goes public: Windows and Mac builds come on (the workflow builds only Linux while private).
- Not done yet: CPU check in a DAW, pluginval locally, HF guard (> 5 kHz) beyond the limiter.

## Next step
Show Tom the panel; then the manual, homepage card and release.

## GUI CPU (11.12.2026)
- Knob, toggle and case pictures are made on a 2-thread pool (`picturePool`, made with the first window, ended in
  ~UiResources). Knobs show the nearest made angle meanwhile; the panel repaints the parts twice a second while pictures
  come in. First paint on the message thread: ~60 ms (was ~4.5 s).
- Idle: processor rests after 1 s of silence with nothing playing; LXR skips its render after 0.5 s of silence.

## Bass (11.12.2026, plugin only; the FM-1 mod stays as it is)
- WEIGHT (low shelf ~90 Hz, default 48) and EXCITE (overtones of the lows, 180–900 Hz, default 0) in LFO + OUT;
  in dsp/ba55_voice.c under BA_EXTERNAL_DRUMS, coefficients set in applyParams.
- SUB less normalised away, ACCENT stronger (cutoff/res/env), GROOVE drums 0.8 instead of 1.1 into the mix.
