# Changes

## Unreleased

## 2.4
- VOLUME is smooth now while you turn or automate it, no more small steps <!-- no-announce -->

## 2.3
- Windows: dragging the window's corner is smooth again. One picture is stretched, and drawn sharp the moment you stop. <!-- no-announce -->

## 2.2
- Windows: the open window needs less CPU while knobs move, by automation or MIDI. It looks the same as before. <!-- no-announce -->
- While you drag the window's corner the panel is only stretched, and drawn sharp again the moment you stop. <!-- no-announce -->

## 2.1
- The toggle switches are rebuilt as real 3D models: up, down and middle now read at a glance. <!-- no-announce -->

## 2.0
- Fix: right click on the two encoders opens the MIDI learn / DAW menu for what they turn right now, instead of moving it. <!-- no-announce -->
- Fix: turning an encoder writes one clean automation move. <!-- no-announce -->

## 1.9
- MIDI Learn keeps the channel: the same CC on two channels can drive two controls (CH1 CC45 and CH2 CC45); CCs learned before still answer on every channel <!-- no-announce -->
- Fix: a knob turned with the mouse wheel just before the window closes no longer loses its automation in the DAW <!-- no-announce -->

## 1.8
- New sound engine: the whole voice is rebuilt after the original's signal path - far more bass, bite and squelch. Patches and projects sound fatter and more resonant than before, so check your levels
- RESONANCE works along the whole knob now, from creamy to screaming to self-oscillation, and the lowpass keeps its bass (the old filter leaked: the knob did next to nothing until the very top and low cutoffs lost up to 12 dB of the lows)
- SUB adds weight below instead of pushing the root note away, and opens up in tone as you turn it
- DETUNE: two analog-style delay lines moving against each other, from a slow swarm to FM madness
- DRIVE: a fader into a hot, uneven clipping stage that leaves the lows solid

## 1.7
- Fix: when the DAW loops, the first step no longer plays twice. <!-- no-announce -->

## 1.6
- With LFO SYNC on BPM, the LFO RATE shows its note value (1/4, 1/8 ...) instead of Hz. <!-- no-announce -->

## 1.5
- Windows: far less GPU load while the lights blink and knobs move - the panel's pictures now go to the graphics card once instead of at every redraw (could make the sound stutter at small buffers)

## 1.4
- FX knob: its scale shows one line for each of the 12 effects (the list knobs all show their positions)

## 1.3
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 1.2
- Fix: the window opens again at once - the drawn panel stays ready while the plugin is loaded instead of being drawn anew every time <!-- no-announce -->

## 1.1
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 1.0.24
- Look: the Ko-fi cup has a rim now. <!-- no-announce -->

## 1.0.23
- Fix: with DRIVE up the RESONANCE stays audible. The driven signal used to fill the filter and press the resonance flat; it now goes in with headroom and is made up after the filter. The overdrive after the filter keeps most of its bite; the level is the same as before.

## 1.0.22
- New: a small Ko-fi button beside the ? (and "Support me on Ko-fi" in its menu). <!-- no-announce -->
- New: the Mac app has its own icon. <!-- no-announce -->
- Fix: built with JUCE 8.0.15 (window under Wine). <!-- no-announce -->

## 1.0.21
- WAVE switch: no longer gets stuck - clicking the lever at the top or bottom now flicks it back toward the middle

## 1.0.20
- SHIFT + TRANSP: the BACK/NOTE knob now turns along while you transpose the pattern (it stood still)

## 1.0.19
- Fix: MIDI Learn now writes clean automation (no host calls from the audio thread). <!-- no-announce -->

## 1.0.18
- STUDIO groove: a groove built by hand now plays exactly what you see - with the pattern shorter than 32 steps (LAST), the style's old second bar no longer sneaks in every other bar
- WAVE switch: click a printed shape to pick that wave, a click on the switch moves it one step - the middle (SAW) was hard to hit and the shapes did nothing
- DRIVE: the driven sound is as loud and full as before 1.0.16 again (it came out about 1.4 dB weaker), the resonance still stays

## 1.0.17
- Knobs turned by a MIDI controller no longer twitch backwards now and then (a rounding slip in drawing the line, just below each lobe of the knob)

## 1.0.16
- The WAVE and LP/BP switches could vanish for good (closing and opening the window quickly, e.g. minimising the DAW) and then felt stuck - they are always drawn now
- DRIVE no longer squashes the resonance: half of it now drives the filter's input, so the squelch stays and bites
- STUDIO groove: < > picks the style, GROOVE ON/OFF, CLEAR GROOVE takes every hit out; accents and ghost notes are clearly louder and quieter now

## 1.0.15
- Windows: the download is the VST3 plugin only, no separate standalone app any more <!-- no-announce -->

## 1.0.14
- MIDI Learn in the plugin itself: right click on a control, "MIDI Learn", move a knob on your controller - works in every DAW (Ableton too) and the Standalone; "Forget MIDI" removes it; saved with the project <!-- no-announce -->

## 1.0.13
- Timing: sequencer notes now sit on the DAW's grid (they landed about 1 ms late: the reported latency missed part of the resampler, and the amp took ~1 ms to open)
- SEQ (PATCH section): turn it off and the DAW's start leaves the sequencer still - MIDI notes play the voice like a mono synth

## 1.0.12
- Build the GROOVE yourself: in the STUDIO view, click drum hits in or out (Shift: accent, right click: ghost), drag to draw; it is saved with the project, RESET GROOVE brings the style's pattern back

## 1.0.11
- GROOVE: the hats were silent in most styles (house, tech house, trance, acid, DnB, dubstep, EDM) - now they play everywhere, EDM gets closed hats on the beats
- GROOVE: DUBSTEP rebuilt as a classic half-time groove (kick on 1, a big clean snare on 3, straight hats), IDM as a chopped breakbeat with snare ratchets and stuttering hats

## 1.0.10
- New STUDIO view (STUDIO in the PATCH section): the whole pattern as a piano roll over all 64 steps, lanes for accent, slide, gate, mod, pitch env and chance drawn like automation, the length on the ruler, the GROOVE's drums under it; CLEAR, RANDOM, SHIFT, OCT, DOUBLE

## 1.0.9
- GROOVE: every style now has its own kit and feel, kept to kick, clap and hats (short and punchy) - house swings, techno drives with a rumbling distorted kick and metallic hats, DnB rolls a two-step, dubstep goes half-time with a heavy snare, acid adds rimshots, glitchpop and IDM come bitcrushed and broken, EDM hits big
- GROOVE: the drums now swing (in the styles that do), and every hit lands on its place instead of the start of the audio block
- GROOVE RELEASE now also sets how long the kick rings (it was always the same length)

## 1.0.8
- SCALE is applied to the pattern (only notes of the scale play, as in the manual)
- GLIDE also sets the slide time of the sequencer's slides (all the way left: the box's fixed time)
- EXCITE really adds the overtones of the lows (before, it did almost nothing)
- More bite at the top of RESONANCE (the last part of the knob); everything below sounds as before, factory patches included
- Ear guard: loud shrill highs above about 5 kHz are turned down smoothly

## 1.0.7
- Fixed: old hover-tip texts could stay on screen over the panel after the tip faded out (Windows, e.g. Studio One) until the window was resized. <!-- no-announce -->

## 1.0.6
- HiDPI screens (Cubase on Windows at 150 % or 200 %): the window fits the screen, resize corner included <!-- no-announce -->

## 1.0.5
- Fixed: a MIDI note held from the DAW's start (a clip that transposes the pattern) played on its own and held every note of the first bar; it now transposes the pattern from the first step

## 1.0.4
- Smoother filter knobs (two smoothing stages, so DAW automation and the knob's steps glide without stairs) <!-- no-announce -->

## 1.0.3
- Fixed: when the DAW loops, the GROOVE stuttered at the loop point and then ran a sixteenth late; it now stays on the beat
- SELECT/GATE and BACK/NOTE turn from end to end like the other knobs and show where the value they set stands
- BACK/NOTE no longer changes the tempo while the DAW plays (the DAW sets it)

## 1.0.2
- Windows: a standalone version as its own download (BA-55-…-Windows-Standalone.zip); the main Windows download stays VST3 only

## 1.0.1
- Fixed: after pressing play, the first bar ran at a wrong tempo (gates and envelopes off) until it settled; the sequencer now takes the host's tempo from the first step

## 1.0.0
- CUTOFF, RESONANCE and DRIVE glide instead of stepping: smooth sweeps without zipper noise
- The name as a neon logo, lit in the panel's cyan
- WEIGHT: more low end under the bass; EXCITE: overtones so the bass reads on laptop and phone speakers
- A fuller bass: SUB keeps more of the fundamental, ACCENT bites harder, the GROOVE's drums leave room for the bass
- BA-55 as a plugin: the FM-1 mod's bassline with its 64-step sequencer, GROOVE drums, filterbank FX and reverb.
- A panel after the hardware: seven-lobed knobs, chrome toggles, a 14-segment display, 16 step buttons lit from inside.
- The sequencer follows the DAW's transport (with shuffle) and runs on its own clock while the DAW is stopped.
- 16 factory patches, patch files (sound, pattern, groove), the window's size kept.
- GROOVE's drums played by the LXR sound engine of OpenElixir-02 v1.4 (licence: GPL-3.0).

