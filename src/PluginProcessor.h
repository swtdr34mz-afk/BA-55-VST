/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* BA-55 as a plugin (VST3, AU on the Mac, LV2 on Linux) and a standalone app: the FM-1 mod's sound core
 * (dsp/ba55_core.c, the very same files) at 44.1 kHz - the rate it was tuned at - brought to the host's rate
 * (dsp/Resampler.h). Its knobs are the host's parameters; the pattern (64 steps) is saved with the project.
 * The sequencer runs on the host's transport while the host plays (a MIDI clock made from the host's beat, with
 * SHUFFLE), on its own clock (PLAY on the panel) while the host is stopped. MIDI notes play the voice; while the
 * sequencer runs they transpose the pattern, as on the hardware. */
#pragma once
#include "HostClock.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include "Params.h"
#include "SwtdMidiLearn.h"
#include "Resampler.h"
#include "LxrGroove.h"

class BaProcessor : public juce::AudioProcessor, public swtd::MidiLearnHost
{
public:
    std::shared_ptr<void> uiKeep;   /* (the editor's drawn parts, see createEditor) */
private:
public:
    swtd::MidiLearn midiLearn;                   /* the plugin's own MIDI learn (saved with the project) */
    swtd::MidiLearn &getMidiLearn() override { return midiLearn; }
    float engineBpm() const { return ba_bpm(eng.get()); }   /* (tests: the sequencer's tempo right now) */
    BaProcessor();
    ~BaProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BA-55"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    /* the 16 factory patches (sound and pattern) as the host's programs */
    int getNumPrograms() override { return BA_NPRESETS; }
    int getCurrentProgram() override { return program.load(); }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override { return ba_preset_name(index); }
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::RangedAudioParameter *param(int p) const { return params[(size_t)p]; }
    float value(int p) const { return params[(size_t)p]->convertFrom0to1(params[(size_t)p]->getValue()); }
    void setValue(int p, float v);              /* (as a gesture: the host records it) */

    /* the patch the panel edits: its steps are read by the engine directly (a byte at a time, as on the FM-1) */
    ba_patch &patch() { return pt; }
    juce::String patchName() const;
    void setPatchName(const juce::String &n);
    /* a whole patch in (a factory one, a file): its sound into the knobs, its pattern into the steps */
    void loadPatch(const ba_patch &p, int prog);
    /* patch files (Documents/BA-55/Patches): the sound, the pattern and the GROOVE */
    static juce::File patchFolder();
    bool savePatchFile(const juce::File &f);
    bool loadPatchFile(const juce::File &f);

    /* the panel's transport, used while the host is stopped */
    void play();                                 /* start, or on again from where it stopped (PLAY on a pause) */
    void stop();                                 /* stop and back to the first step */
    void pause();
    void setArp(bool on) { arpWanted.store(on ? 1 : 0); }
    void randomize(juce::uint32 seed);           /* RND PATT: the steps 1..LAST new, by the patch's target and amount */
    void previewNote(int note);
    int grooveHit(int lane, int step) const { return ba_groove_hit(eng.get(), lane, step); }   /* (the STUDIO's drum lanes) */
    /* the GROOVE built by hand (in the STUDIO): a hit ('.', 'g', 'x', 'X') on a step; it holds for the style it was
       built in, saved with the project; reset: the style's own pattern again */
    void grooveSet(int lane, int step, char c) { ba_groove_user_set(eng.get(), lane, step, c); }
    bool grooveEdited() const { return ba_groove_user_on(eng.get()) != 0; }
    void grooveReset() { ba_groove_user_reset(eng.get()); }                  /* a note heard (the panel's step entry); off after a short while */

    /* what the panel shows */
    std::atomic<int> stepNow{-1};
    std::atomic<bool> running{false}, paused{false}, hostPlaying{false}, arpOn{false};
    std::atomic<float> bpmNow{120.0f}, level{0.0f}, lfoNow{0.0f}, vcaNow{0.0f}, vcfNow{0.0f}, duckNow{0.0f};
    std::atomic<int> grooveStep{-1};
    std::atomic<int> program{0};
    std::atomic<int> lastMidiNote{-1};           /* (REC: a key played lands on the step chosen) */
    std::atomic<juce::uint32> midiNoteCount{0};
    std::atomic<float> uiScale{0.0f};            /* 0: not set yet */

    uint32_t stepsNum() const { return eng->steps; }   /* the steps played so far (for the clock's test) */

private:
    std::unique_ptr<ba_engine> eng;
    std::unique_ptr<LxrGroove> lxr;   /* (the GROOVE's drums: the LXR engine) */
    ba_patch pt{};
    ba_groove groove{};
    std::vector<float> rvMem;
    ba::Resampler rs;
    std::array<juce::RangedAudioParameter *, ba::NPARAM> params{};
    std::array<int, BA_NP> coreNow{};
    juce::SpinLock nameLock;

    int64_t rendered = 0;
    double pos = 0.0;
    static constexpr int BLOCK = 32;             /* the engine's chunk (a clock tick lands within it) */
    std::array<float, BLOCK> bl{}, br{};
    void renderTo(int64_t upto);

    /* the host's clock: its sixteenths shuffled, six ticks each */
    HostClock clock;                             /* (the DAW's position without its rounding) */
    bool wasHostPlaying = false, startAtTick = false;
    std::vector<int> keys;                       /* (the host's MIDI keys held: they transpose the pattern from its first step) */
    int64_t nextTick = 0;                        /* the next tick to send (24 a beat) */
    struct Tick { int64_t at; };
    std::vector<int64_t> tickAt;                 /* engine samples of the ticks this block */
    double tickBeat(int64_t k, float shuffle) const;

    std::atomic<int> playReq{0};                 /* 1 play, 2 stop, 3 pause */
    std::atomic<int> arpWanted{-1};
    std::atomic<int> previewReq{-1};
    int previewNoteOn = -1;
    int64_t quietSamples = 0;                    /* samples of silence in a row (a second: the engine rests) */
    int previewLeft = 0;
    float limGain = 1.0f, dcX[2] = {}, dcY[2] = {};
    float hfLp[2] = {}, hfEnv = 0.0f, hfGain = 1.0f;   /* (ear guard: loud shrill highs above ~5 kHz are turned down) */
    float vol = 1.0f, volNow = 1.0f, volK = 1.0f;
    void applyParams();
    void resetEngine();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BaProcessor)
};
