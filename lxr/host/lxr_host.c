/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 swtdr34mz (BA-55)
 *
 * The LXR sound engine of OpenElixir-02 v1.4 (Erica Synths LXR-02 firmware, modified by tunefish777; GPL-3.0) for a
 * computer, as BA-55's GROOVE sound: the engine's own C files (lxr/src) unchanged but for the hardware, driven only
 * through its stable entry points (as OpenElixir-02's test/engine harness does): the kit's parameters as the front
 * panel sends them (midiParser_ccHandler), voiceControl_noteOn, mixer_calcNextSampleBlock.
 *
 * The engine keeps its state in globals (one LXR per process on the hardware). A plugin may run several times in one
 * host, so every instance keeps its own copy of that state (lxr_save / lxr_load, about 13 KB) and the plugin swaps it
 * in under a lock before it plays - see src/LxrGroove.h.
 *
 * Below: the hardware's other half (sequencer, UI, UART, USB, codec) as no-op stand-ins, as in test/engine/stubs.c. */
#include "lxr_host.h"
#include "stm32f7xx_hal.h"
#include "Soundengine/config.h"
#include "Soundengine/datatypes.h"
#include "Soundengine/FxBus.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/DSPAudio/VoiceSlot.h"
#include "Soundengine/DSPAudio/modulationNode.h"
#include "Soundengine/DSPAudio/DjFilter.h"
#include "Soundengine/MIDI/MidiParser.h"
#include "Soundengine/MIDI/MidiVoiceControl.h"
#include "Soundengine/MIDI/ParameterArray.h"
#include "Soundengine/MIDI/MidiMessages.h"
#include "Soundengine/Sequencer/sequencer.h"
#include "Preset/InitKit.h"
#include "Parameters.h"
#include "Soundengine/Sequencer/EuklidGenerator.h"
#include "Soundengine/MIDI/CortexParser.h"
#include <string.h>

/* ---------------------------------------------------------------- the hardware's other half --- */
DWT_Type lxr_host_dwt;
CoreDebug_Type lxr_host_coredebug;
FPU_Type lxr_host_fpu;
GPIO_TypeDef lxr_host_gpio;
uint32_t SystemCoreClock = 216000000u;
uint32_t HAL_GetTick(void) { return 0; }
uint32_t HAL_RCC_GetHCLKFreq(void) { return 216000000u; }
static uint32_t rngState = 0x2545F491u;
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h)
{
    (void)h;
    rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5;
    return rngState;
}
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *v) { *v = HAL_RNG_GetRandomNumber(h); return HAL_OK; }
RNG_HandleTypeDef hrng;
volatile uint32_t systick_ticks;
uint8_t activeParameters[NUM_PARAMS];
uint8_t menu_activePage;
PatternSet seq_patternSet;
INDTCMZ FxBus fxBus;
float adc_getFaderVolume(uint8_t idx) { (void)idx; return 1.0f; }   /* (the faders all the way up) */
/* the FX bus: BA-55 has its own effects; the LXR's stay off */
void FxBus_init(void) {}
void FxBus_process(int16_t *fx, int32_t *oL, int32_t *oR, int32_t *oL2, int32_t *oR2, uint32_t n) { (void)fx; (void)oL; (void)oR; (void)oL2; (void)oR2; (void)n; }
void FxBus_setParameter(uint8_t idx, float value) { (void)idx; (void)value; }
void FxBus_updateParameter(void) {}
void FxBus_prepareFxChange(void) {}
void Compressor_setRatio(Compressor *c, uint8_t r) { (void)c; (void)r; }
void Ringmod_setWave(Ringmod *r, uint8_t w) { (void)r; (void)w; }
uint8_t menu_getActiveVoice(void) { return 0; }
uint8_t menu_getSubPage(void) { return 0; }
uint8_t menu_getViewedPattern(void) { return 0; }
void menu_repaint(void) {}
void menu_switchSubPage(uint8_t subPageNr, uint8_t toggle) { (void)subPageNr; (void)toggle; }
void seq_addNote(uint8_t trackNr, uint8_t vel, uint8_t note) { (void)trackNr; (void)vel; (void)note; }
uint16_t seq_getBpm(void) { return 120; }
uint8_t seq_getExtSync(void) { return 0; }
uint8_t seq_isRunning(void) { return 0; }
uint8_t seq_isTrackMuted(uint8_t trackNr) { (void)trackNr; return 0; }
void seq_midiNoteOff(uint8_t chan) { (void)chan; }
void seq_recordAutomation(uint8_t voice, uint8_t dest, uint8_t value) { (void)voice; (void)dest; (void)value; }
void seq_sendMidiNoteOn(const uint8_t channel, const uint8_t note, const uint8_t veloc) { (void)channel; (void)note; (void)veloc; }
void seq_setMute(uint8_t trackNr, uint8_t isMuted) { (void)trackNr; (void)isMuted; }
void seq_setNextPattern(const uint8_t patNr) { (void)patNr; }
void seq_setRunning(uint8_t isRunning) { (void)isRunning; }
void seq_sync(void) {}
void sync_midiResetPosition(void) {}
void sync_midiStartStop(uint8_t isStart) { (void)isStart; }
void uart_sendFrontpanelByte(uint8_t data) { (void)data; }
void uart_sendMidi(MidiMsg msg) { (void)msg; }
void usb_sendMidi(MidiMsg msg) { (void)msg; }
uint8_t euklid_getLength(uint8_t t) { (void)t; return 0; }
uint8_t euklid_getRotation(uint8_t t) { (void)t; return 0; }
uint8_t euklid_getSteps(uint8_t t) { (void)t; return 0; }
void euklid_setLength(uint8_t t, uint8_t v) { (void)t; (void)v; }
void euklid_setRotation(uint8_t t, uint8_t v, uint8_t p) { (void)t; (void)v; (void)p; }
void euklid_setSteps(uint8_t t, uint8_t v, uint8_t p) { (void)t; (void)v; (void)p; }
void led_updateSeqLeds(void) {}
void seq_armAutomationStep(uint8_t s, uint8_t t, uint8_t a) { (void)s; (void)t; (void)a; }
void seq_clearAutomation(uint8_t t, uint8_t p, uint8_t a) { (void)t; (void)p; (void)a; }
void seq_clearTrack(uint8_t t, uint8_t p) { (void)t; (void)p; }
void seq_copyPattern(uint8_t s, uint8_t d) { (void)s; (void)d; }
void seq_copyTrack(uint8_t s, uint8_t d, uint8_t p) { (void)s; (void)d; (void)p; }
uint8_t seq_isAutomationStepArmed(void) { return 0; }
uint8_t seq_resetBarOnPatternChange;
uint8_t seq_selectedStep;
void seq_resetPosition(void) {}
void seq_sendStepInfoToFront(uint16_t s) { (void)s; }
void seq_setActiveAutomationTrack(uint8_t t) { (void)t; }
void seq_setBpm(uint16_t b) { (void)b; }
void seq_setErasingMode(uint8_t a) { (void)a; }
void seq_setExtSync(uint8_t e) { (void)e; }
void seq_setQuantisation(uint8_t v) { (void)v; }
void seq_setRecordingMode(uint8_t a) { (void)a; }
void seq_setRoll(uint8_t v, uint8_t o) { (void)v; (void)o; }
void seq_setRollRate(uint8_t r) { (void)r; }
void seq_setShuffle(float s) { (void)s; }
void seq_setTrackLength(uint8_t t, uint8_t l) { (void)t; (void)l; }
uint8_t trigger_dividerClockOut1;
uint8_t trigger_prescalerClockInput;
void uart_clearFrontFifo(void) {}
void uart_sendFrontpanelSysExByte(uint8_t d) { (void)d; }

/* ------------------------------------------------------------------------------ the state --- */
/* everything the engine changes while it plays or takes a parameter (the rest is set once and the same for all) */
extern uint8_t midiParser_originalCcValues[0xff];
extern uint8_t midiParser_selectedLfoVoice[];
extern uint8_t voiceStatus[];
extern ModulationNode velocityModulators[6];
extern float mixer_decimation_cnt[];
extern uint16_t mixer_voice_samples[];
extern float mixer_limiterGain[2];
typedef struct { void *p; size_t n; } Part;
static Part parts[16];
static int nParts = 0;
static size_t total = 0;
static void part(void *p, size_t n) { parts[nParts].p = p; parts[nParts].n = n; nParts++; total += n; }

static int inited = 0;
void lxr_init(void)
{
    if (inited) return;
    inited = 1;
    mixer_init();
    parameterArray_init();
    for (int i = 0; i < 6; i++) modNode_init(&velocityModulators[i]);
    slot_init();
    lxr_host_gpio.IDR = 0xffffu;   /* (no jack in the individual outputs: everything on the main mix) */
    part(voiceSlots, sizeof(voiceSlots));
    part(midiParser_originalCcValues, sizeof(midiParser_originalCcValues));
    part(midiParser_selectedLfoVoice, 6);
    part(voiceStatus, 3);
    part(velocityModulators, sizeof(velocityModulators));
    part(activeParameters, sizeof(activeParameters));
    part(mixer_decimation_cnt, 6 * sizeof(float));
    part(mixer_voice_samples, 6 * sizeof(uint16_t));   /* (the decimator holds a sample per voice) */
    part(mixer_decimation_rate, 7 * sizeof(float));
    part(mixer_audioRouting, 6);
    part(mixer_limiterGain, 2 * sizeof(float));
    part(&mixer_limiterOn, 1);
    part(&rngState, sizeof(rngState));
}
size_t lxr_state_size(void) { lxr_init(); return total; }
void lxr_save(void *blob)
{
    char *b = (char *)blob;
    for (int i = 0; i < nParts; i++) { memcpy(b, parts[i].p, parts[i].n); b += parts[i].n; }
}
void lxr_load(const void *blob)
{
    const char *b = (const char *)blob;
    for (int i = 0; i < nParts; i++) { memcpy(parts[i].p, b, parts[i].n); b += parts[i].n; }
}

/* ------------------------------------------------------------------------------ the engine --- */
/* a kit parameter, as the front panel sends it: through the UI's byte stream (as OpenElixir-02's test/engine does) */
static void sendFront(uint8_t status, uint8_t d1, uint8_t d2)
{
    frontParser_parseUartData(status);
    frontParser_parseUartData(d1);
    frontParser_parseUartData(d2);
}
static int skipParam(int par)
{
    return par == PAR_NONE || par == PAR_NRPN_DATA_ENTRY_COARSE || par == PAR_NRPN_FINE || par == PAR_NRPN_COARSE
        || par == PAR_BANK_CHANGE || (par >= PAR_VEL_DEST_1 && par <= PAR_VEL_DEST_6)
        || (par >= PAR_TARGET_LFO1 && par <= PAR_TARGET_LFO6) || (par >= PAR_VOICE_LFO1 && par <= PAR_VOICE_LFO6);
}
void lxr_param(int par, int value)
{
    if (par < 0 || par >= END_OF_SOUND_PARAMETERS || skipParam(par)) return;
    activeParameters[par] = (uint8_t)value;
    if (par < 128) sendFront(MIDI_CC, (uint8_t)par, (uint8_t)(value & 0x7f));
    else sendFront(FRONT_CC_2, (uint8_t)(par - 128), (uint8_t)(value & 0x7f));
}
/* where a voice's velocity and its LFO go (a parameter number with a pointer in parameterArray) */
static void sendTarget(uint8_t status, uint8_t voice, int param)
{
    sendFront(status, (uint8_t)(((param & 0x80) >> 7) | (voice << 1)), (uint8_t)(param & 0x7f));
}
void lxr_velocity_target(int voice, int param) { sendTarget(FRONT_CC_VELO_TARGET, (uint8_t)voice, param); }
void lxr_lfo_target(int voice, int param) { sendTarget(FRONT_CC_LFO_TARGET, (uint8_t)voice, param); }
int lxr_init_kit(int par) { return par >= 0 && par < INIT_KIT_SIZE - 8 ? initKit[8 + par] : 0; }
int lxr_param_count(void) { return END_OF_SOUND_PARAMETERS; }
void lxr_trigger(int track, int vel, int note) { voiceControl_noteOn((uint8_t)track, (uint8_t)note, (uint8_t)vel); }
int lxr_block(void) { return OUTPUT_DMA_SIZE; }
/* a block of the stereo mix (OUTPUT_DMA_SIZE frames, -1..1) */
void lxr_render(float *l, float *r)
{
    int16_t out[OUTPUT_DMA_SIZE * 2], out2[OUTPUT_DMA_SIZE * 2];
    mixer_calcNextSampleBlock(out, out2);
    for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
        l[i] = (float)(out[2 * i] + out2[2 * i]) * (1.0f / 32768.0f);
        r[i] = (float)(out[2 * i + 1] + out2[2 * i + 1]) * (1.0f / 32768.0f);
    }
}
