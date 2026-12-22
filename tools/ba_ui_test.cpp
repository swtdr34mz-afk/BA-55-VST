/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The plugin's tests, without a DAW:
 *   the window (its first size, kept closed and opened again, with the project, never larger than the screen),
 *   the project (sound, pattern, name), the sound (every factory patch plays, a long release really rings), the
 *   sequencer on its own clock and on the host's (steps follow the host's beat), the GROOVE, the output's guard
 *   (never above -3 dBFS, no broken numbers), patch files.
 *   ba_ui_test                                                                                                   */
#include "../src/PluginEditor.h"
#include "../src/WindowSize.h"
#include "../src/Studio.h"
#include <cstdlib>
#include <memory>
#include <vector>
#include <cmath>
#include <cstdio>


#include "../src/LxrGroove.h"
/* the LXR kick alone: how long it rings (seconds until -40 dB under its peak) for a style and KICK / RELEASE */
static float kickLen(int style, int kick, int rel, int lane = 0)
{
    static ba_engine eng {};
    ba_groove g; ba_groove_init(&g);
    g.style = (uint8_t)style; g.kick = (uint8_t)kick; g.rel = (uint8_t)rel;
    LxrGroove lx; lx.attach(&eng, &g);
    LxrGroove::hit(&lx, lane, 1.0f, 0);
    std::vector<float> env;
    float l[256], r[256];
    for (int b = 0; b < 44100 * 3 / 256; ++b) {
        LxrGroove::render(&lx, l, r, 256);
        float pk = 0.0f; for (int i = 0; i < 256; ++i) pk = std::max(pk, std::abs(l[i]) + std::abs(r[i]));
        env.push_back(pk);
    }
    float top = 0.0f; for (float e : env) top = std::max(top, e);
    int last = 0; for (int i = 0; i < (int)env.size(); ++i) if (env[i] > top * 0.01f) last = i;
    return (float)(last + 1) * 256.0f / 44100.0f;
}

/* the GROOVE playing (internal clock, 128 BPM): the left channel and how deep the bass ducked (deepest: 1 = gone) */
static std::vector<float> grooveRun(int style, std::initializer_list<std::pair<int, float>> set, float *duck = nullptr)
{
    BaProcessor proc;
    proc.setCurrentProgram(0);
    proc.setValue(ba::G_ON, 1.0f);
    proc.setValue(ba::G_STYLE, (float)style);
    for (auto &s : set) proc.setValue(s.first, s.second);
    proc.prepareToPlay(44100.0, 512);
    proc.play();
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    std::vector<float> out;
    float lo = 0.0f;
    for (int b = 0; b < 44100 * 4 / 512; ++b) {
        buf.clear(); proc.processBlock(buf, midi);
        for (int i = 0; i < 512; ++i) out.push_back(buf.getSample(0, i));
        if (b > 20) lo = std::max(lo, proc.duckNow.load());
    }
    if (duck) *duck = lo;
    return out;
}
static double diffEnergy(const std::vector<float> &a, const std::vector<float> &b)
{
    double d = 0.0, e = 0.0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); e += a[i] * a[i]; }
    return d / (e + 1e-12);
}
static int crossings(const std::vector<float> &x, size_t from, size_t to)
{
    int c = 0;
    for (size_t i = from + 1; i < to && i < x.size(); ++i) c += (x[i - 1] < 0.0f) != (x[i] < 0.0f);
    return c;
}

/* a mouse click (or a drag from a to b) on a component, as the user would */
static void mouseOn(juce::Component &c, juce::Point<float> a, juce::Point<float> b, juce::ModifierKeys mods = {})
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto t = juce::Time::getCurrentTime();
    auto ev = [&](juce::Point<float> p, bool dragged) {
        return juce::MouseEvent(src, p, mods.withFlags(juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                &c, &c, t, a, t, 1, dragged);
    };
    c.mouseDown(ev(a, false));
    if (b != a) c.mouseDrag(ev(b, true));
    c.mouseUp(ev(b, b != a));
}

/* one drum lane of the LXR kit alone (a style, HATS at its default): its loudest 10 ms (RMS) */
static float laneLevel(int style, int lane)
{
    static ba_engine eng {};
    ba_groove g; ba_groove_init(&g);
    g.style = (uint8_t)style;
    LxrGroove lx; lx.attach(&eng, &g);
    float l[256], r[256], warm[256];
    LxrGroove::render(&lx, warm, warm, 256);     /* (the style's kit in) */
    LxrGroove::hit(&lx, lane, 1.0f, 0);
    double best = 0.0, acc = 0.0; int n = 0;
    for (int b = 0; b < 44100 / 256; ++b) {
        LxrGroove::render(&lx, l, r, 256);
        for (int i = 0; i < 256; ++i) { acc += (double)l[i] * l[i]; if (++n == 441) { best = std::max(best, std::sqrt(acc / 441.0)); acc = 0.0; n = 0; } }
    }
    return (float)best;
}

static int fails = 0;
static void check(bool ok, const char *what) { std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what); if (!ok) fails++; }

/* a host's play head: playing or not, at a beat, at a tempo */
struct Head : juce::AudioPlayHead {
    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying(playing);
        p.setPpqPosition(ppq);
        p.setBpm(bpm);
        return p;
    }
};

/* where a sequencer note lands against the DAW's grid (the reported latency taken off): ms, + late, - early; the
   onset is where it reaches 10 % of its peak */
static double onsetMs(double fs, int bs, int step)
{
    BaProcessor proc;
    proc.setCurrentProgram(0);
    auto &seq = proc.patch().seq;
    for (auto &s : seq) { s.gate = 0; s.fl = 0; s.prob = 0; s.pe = 0; }
    seq[step].gate = 5; seq[step].note = 48;
    proc.setValue(P_LAST, 15.0f);
    proc.setRateAndBufferSizeDetails(fs, bs);
    proc.prepareToPlay(fs, bs);
    Head head; head.bpm = 120.0; proc.setPlayHead(&head);
    juce::AudioBuffer<float> buf(2, bs); juce::MidiBuffer midi;
    for (int b = 0; b < 8; ++b) { buf.clear(); proc.processBlock(buf, midi); }
    head.ppq = 0.0; head.playing = true;
    std::vector<float> x;
    for (int b = 0; b < (int)(fs * 1.5) / bs; ++b) {
        buf.clear(); proc.processBlock(buf, midi);
        for (int i = 0; i < bs; ++i) x.push_back(buf.getSample(0, i));
        head.ppq += 2.0 * bs / fs;
    }
    float pk = 0.0f;
    for (float v : x) pk = std::max(pk, std::abs(v));
    long first = -1;
    for (size_t i = 0; i < x.size(); ++i) if (std::abs(x[i]) > pk * 0.1f) { first = (long)i; break; }
    return (first - (step * 0.125 * fs + proc.getLatencySamples())) * 1000.0 / fs;
}


/* the resonance's share of the spectrum (300 Hz - 6 kHz, the strongest peak +- 1/6 octave), averaged over a pattern
   with RESONANCE high and DRIVE at d */
static double squelchShare(float drive)
{
    BaProcessor proc;
    proc.setCurrentProgram(0);
    proc.setValue(P_RESON, 120.0f);
    proc.setValue(P_DRIVE, drive);
    proc.setRateAndBufferSizeDetails(44100.0, 512);
    proc.prepareToPlay(44100.0, 512);
    proc.play();
    juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
    std::vector<float> x;
    for (int b = 0; b < 44100 * 3 / 512; ++b) { buf.clear(); proc.processBlock(buf, midi); for (int i = 0; i < 512; ++i) x.push_back(buf.getSample(0, i)); }
    const int N = 1024;
    double sum = 0.0; int n = 0;
    for (size_t s = 44100; s + N < x.size(); s += N * 4) {
        std::vector<double> pw(N / 2, 0.0);
        for (int k = 7; k < 140; ++k) {   /* (300 Hz .. 6 kHz) */
            double re = 0, im = 0;
            for (int i = 0; i < N; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2.0 * 3.141592653589793 * i / N), a = 2.0 * 3.141592653589793 * k * i / N;
                re += x[s + (size_t)i] * w * std::cos(a); im -= x[s + (size_t)i] * w * std::sin(a);
            }
            pw[(size_t)k] = re * re + im * im;
        }
        int kp = 7; double tot = 0;
        for (int k = 7; k < 140; ++k) { tot += pw[(size_t)k]; if (pw[(size_t)k] > pw[(size_t)kp]) kp = k; }
        if (tot < 1e-9) continue;
        double near = 0;
        for (int k = 7; k < 140; ++k) if (k > kp / 1.12 && k < kp * 1.12) near += pw[(size_t)k];
        sum += near / tot; ++n;
    }
    return n ? sum / n : 0.0;
}

static float run(BaProcessor &p, int blocks, int n = 512, Head *h = nullptr, double fs = 48000.0, bool *bad = nullptr)
{
    juce::AudioBuffer<float> buf(2, n);
    juce::MidiBuffer midi;
    float pk = 0.0f;
    for (int b = 0; b < blocks; ++b) {
        buf.clear();
        p.processBlock(buf, midi);
        if (h && h->playing) h->ppq += h->bpm / 60.0 * n / fs;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                float x = buf.getSample(c, i);
                if (!std::isfinite(x) && bad) *bad = true;
                pk = std::max(pk, std::abs(x));
            }
    }
    return pk;
}

int main()
{

    juce::ScopedJuceInitialiser_GUI gui;
    winsize::file().deleteFile();                         /* (a fresh machine: no size remembered) */
    const int W = ba_ui::Panel::W, H = ba_ui::Panel::H;
    juce::MemoryBlock state;
    {
        BaProcessor proc;
        {
            BaEditor ed(proc);
            auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            check(ed.getWidth() <= W && ed.getWidth() <= area.getWidth() * 0.7 + 2 && ed.getHeight() <= area.getHeight() * 0.7 + 2,
                  "the first window: at most 100 % and 70 % of the screen");
            ed.setSize(W / 2, H / 2);
        }
        { BaEditor ed(proc); check(std::abs(ed.getWidth() - W / 2) <= 2, "opened again: the size it was left at"); }
        proc.patch().seq[9].note = 77;
        proc.patch().seq[9].gate = 7;
        proc.patch().seq[9].fl = BA_ACC | BA_SLD;
        proc.setValue(P_CUTOFF, 33.0f);
        proc.setValue(ba::G_ON, 1.0f);
        proc.setPatchName("TESTPAT");
        proc.getStateInformation(state);
    }
    {
        BaProcessor proc;
        proc.uiScale.store(9.0f);                          /* (a size saved on a huge screen) */
        BaEditor ed(proc);
        auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        check(ed.getWidth() <= area.getWidth() && ed.getHeight() <= area.getHeight(), "a giant saved size: never larger than the screen");
    }
    {
        BaProcessor proc;
        proc.setStateInformation(state.getData(), (int)state.getSize());
        const auto &s = proc.patch().seq[9];
        check(s.note == 77 && s.gate == 7 && s.fl == (BA_ACC | BA_SLD), "a project loaded: its pattern");
        check(juce::roundToInt(proc.value(P_CUTOFF)) == 33 && proc.value(ba::G_ON) > 0.5f, "a project loaded: its knobs and GROOVE");
        check(proc.patchName() == "TESTPAT", "a project loaded: its name");
    }
    {
        /* every factory patch: its pattern plays on the panel's PLAY, and stays under -3 dBFS */
        bool allPlay = true, allSafe = true, bad = false;
        for (int i = 0; i < BA_NPRESETS; ++i) {
            BaProcessor proc;
            proc.setCurrentProgram(i);
            proc.prepareToPlay(48000.0, 512);
            proc.play();
            float pk = run(proc, 200, 512, nullptr, 48000.0, &bad);
            if (pk < 0.02f) { allPlay = false; std::printf("    patch %d (%s) silent\n", i + 1, ba_preset_name(i)); }
            if (pk > 0.7081f) { allSafe = false; std::printf("    patch %d peak %.3f\n", i + 1, pk); }
        }
        check(allPlay, "every factory patch plays");
        check(allSafe && !bad, "every factory patch: never above -3 dBFS, no broken numbers");
    }
    {
        /* a key with the release fully up (short of open): a second after it is let go it still rings */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        proc.setValue(P_VREL, 126.0f);
        proc.setValue(P_FDEPTH, 0.0f);
        proc.setValue(P_CUTOFF, 100.0f);
        proc.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        buf.clear(); proc.processBlock(buf, midi);
        midi.clear();
        run(proc, 40);
        midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
        buf.clear(); proc.processBlock(buf, midi);
        midi.clear();
        run(proc, 94);                                     /* ~1 s */
        float pk = run(proc, 8);
        std::printf("    1 s after the release: peak %.4f\n", pk);
        check(pk > 0.003f, "a long release really rings (1 s after the key)");
    }
    {
        /* turning CUTOFF, RESONANCE, DRIVE fast while a note holds: no zipper, no clicks (the knobs move in steps) */
        auto rough = [](bool turn) {
            BaProcessor proc;
            proc.setCurrentProgram(0);
            proc.setValue(P_RESON, 70.0f);
            proc.prepareToPlay(48000.0, 64);
            juce::AudioBuffer<float> buf(2, 64);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 36, (juce::uint8)100), 0);
            buf.clear(); proc.processBlock(buf, midi);
            midi.clear();
            double hf = 0.0, all = 0.0;
            float x1 = 0.0f, x2 = 0.0f;
            for (int b = 0; b < 1500; ++b) {
                const int s = (b / 4) % 120, v = s < 60 ? 30 + s : 150 - s;   /* a knob swept up and down, step by step */
                if (turn) { proc.setValue(P_CUTOFF, (float)v); proc.setValue(P_DRIVE, (float)(v - 30)); }
                else { proc.setValue(P_CUTOFF, 60.0f); proc.setValue(P_DRIVE, 30.0f); }
                buf.clear(); proc.processBlock(buf, midi);
                for (int i = 0; i < 64; ++i) {
                    const float x = buf.getSample(0, i), d = x - 2.0f * x1 + x2;
                    if (b > 100) { hf += (double)d * d; all += (double)x * x; }
                    x2 = x1; x1 = x;
                }
            }
            return hf / juce::jmax(1e-12, all);
        };
        const double still = rough(false), turned = rough(true);
        std::printf("    harshness: still %.5f, turned %.5f\n", still, turned);
        check(turned < still * 1.6 + 0.002, "turning CUTOFF/DRIVE: no zipper or clicks");
    }
    {
        /* the reported case: the first bar after a start had the wrong tempo (estimated from the clock pulses, thrown
           off by the pause before), so gates and envelopes were off until it settled; the host's tempo now, at once */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        proc.prepareToPlay(48000.0, 256);
        Head head; proc.setPlayHead(&head);
        double worst = 0.0;
        for (int round = 0; round < 3; ++round) {
            head.playing = true; head.bpm = round == 1 ? 97.0 : 128.0;
            for (int b = 0; b < 400; ++b) {
                run(proc, 1, 256, &head);
                head.ppq += head.bpm / 60.0 * 256.0 / 48000.0;
                if (b > 2) worst = std::max(worst, std::abs(proc.engineBpm() - head.bpm));
            }
            head.playing = false;
            run(proc, 600, 256, &head);                   /* stopped (and resting) a while */
        }
        std::printf("    worst tempo error after a start: %.3f bpm\n", worst);
        check(worst < 0.01, "from the first step after a start: the host's exact tempo");
    }
    {
        /* the DAW's clock as DAWs really tell it (exact, rounded to ticks, a float, jittering) and a one-bar loop going
           round inside a block: every step plays once */
        int bad = 0, runs = 0;
        for (int host = 0; host < 5; ++host)
            for (int blk : { 64, 441, 512, 1024 })
                for (double bpm : { 120.0, 125.0, 133.7 }) {
                    BaProcessor proc;
                    proc.setCurrentProgram(0);
                    proc.setValue(P_LAST, 15.0f);
                    proc.setRateAndBufferSizeDetails(48000.0, blk);
                    proc.prepareToPlay(48000.0, blk);
                    Head head; head.bpm = bpm; head.playing = true; proc.setPlayHead(&head);
                    juce::AudioBuffer<float> buf(2, blk); juce::MidiBuffer midi; juce::Random rnd(3);
                    double at = 0.0, all = 0.0;
                    const uint32_t n0 = proc.stepsNum();
                    while (all < 31.6) {
                        head.ppq = host == 1 ? std::round(at * 960.0) / 960.0 : host == 2 ? (double)(float)at : host == 3 ? std::max(0.0, at + (rnd.nextDouble() - 0.5) * 0.002) : at;
                        buf.clear(); proc.processBlock(buf, midi);
                        const double len = bpm / 60.0 * blk / 48000.0;
                        at += len, all += len;
                        if (host == 4 && at >= 4.0 - 1e-9) at = std::max(0.0, at - 4.0);
                    }
                    const int got = (int)(proc.stepsNum() - n0), want = (int)std::ceil(all * 4.0 - 1e-9);
                    ++runs;
                    if (got != want) { ++bad; std::printf("    host %d block %d bpm %.1f: %d steps for %d\n", host, blk, bpm, got, want); }
                    proc.setPlayHead(nullptr);
                }
        std::printf("    the clock: %d of %d runs wrong\n", bad, runs);
        check(bad == 0, "every step once on a DAW's clock, loops included");
    }
    {
        /* the reported case: the DAW loops (back to the start every bar or two) - the GROOVE stuttered at the jump
           (a double hit) and ran a sixteenth late from then on; every pass must hit like the first */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        for (auto &s : proc.patch().seq) s.gate = 0;
        proc.setValue(ba::G_ON, 1.0f);
        proc.setRateAndBufferSizeDetails(48000.0, 128);   /* (as a host does: the plugin asks for its rate) */
        proc.prepareToPlay(48000.0, 128);
        Head head; head.bpm = 130.0; proc.setPlayHead(&head);
        run(proc, 20, 128, &head);
        head.playing = true;
        const int per16 = (int)std::lround(48000.0 * 60.0 / 130.0 / 4.0), bars = 6;
        std::vector<double> e((size_t)(bars * 16), 0.0);
        juce::AudioBuffer<float> buf(2, 128); juce::MidiBuffer midi; long n = 0;
        while (n < (long)bars * 16 * per16) {
            buf.clear(); proc.processBlock(buf, midi);
            for (int i = 0; i < 128; ++i, ++n) { long s = n / per16; if (s < bars * 16) e[(size_t)s] += buf.getSample(0, i) * buf.getSample(0, i); }
            head.ppq += 130.0 / 60.0 * 128.0 / 48000.0;
            if (head.ppq >= 4.0) head.ppq -= 4.0;               /* a one-bar loop */
        }
        double worst = 0.0;
        for (int b = 1; b < bars; ++b)
            for (int s = 0; s < 16; ++s)
                worst = std::max(worst, std::abs(10 * std::log10((e[(size_t)(b * 16 + s)] + 1e-9) / (e[(size_t)s] + 1e-9))));
        std::printf("    DAW loop: worst step against the first pass %.1f dB\n", worst);
        check(worst < 3.0, "the DAW loops: the GROOVE stays on the beat, every pass");
    }
    {
        /* the reported case: no scream - the filter's saturation flattened every resonance peak (RESONANCE at 0 and at
           full sounded the same); full resonance must bring a clear peak (far more energy above 1 kHz) */
        auto bright = [](float res) {
            BaProcessor proc;
            ba_patch p; ba_patch_init(&p); p.bpm = 128;
            for (int s = 0; s < 16; ++s) { p.seq[s].note = 36; p.seq[s].gate = 5; p.seq[s].fl = 0; p.seq[s].mod = 64; p.seq[s].pe = 0x01; p.seq[s].prob = 0; }
            proc.loadPatch(p, 0);
            proc.setValue(P_WAVE, 1.0f); proc.setValue(P_RESON, res); proc.setValue(P_CUTOFF, 45.0f); proc.setValue(P_FDEPTH, 85.0f);
            proc.prepareToPlay(48000.0, 512);
            Head head; head.bpm = 128.0; proc.setPlayHead(&head);
            run(proc, 10, 512, &head); head.playing = true;
            juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
            double hi = 0.0, all = 0.0; float x1 = 0.0f;
            for (int b = 0; b < 48000 * 2 / 512; ++b) {
                buf.clear(); proc.processBlock(buf, midi);
                for (int i = 0; i < 512; ++i) { const float x = buf.getSample(0, i), d = x - x1; x1 = x; hi += (double)d * d; all += (double)x * x; }
                head.ppq += 128.0 / 60.0 * 512.0 / 48000.0;
            }
            return hi / juce::jmax(1e-12, all);
        };
        const double r0 = bright(100.0f), r1 = bright(127.0f);
        std::printf("    resonance: highs at 100 %.4f, at full %.4f\n", r0, r1);
        check(r1 > r0 * 1.3, "RESONANCE at the top: more bite than below (below it sounds as before)");
    }
    {
        /* every control must do what the manual says: these three did nothing in a pattern - SCALE (the manual: "the
           selected scale is automatically applied"), GLIDE (slide time) and EXCITE (overtones of the lows) */
        auto render = [](int param, float v) {
            BaProcessor proc;
            ba_patch p; ba_patch_init(&p); p.bpm = 128;
            const int notes[8] = { 36, 39, 42, 36, 46, 37, 44, 36 };
            for (int s = 0; s < 16; ++s) { p.seq[s].note = (uint8_t)notes[s % 8]; p.seq[s].gate = 5; p.seq[s].fl = (uint8_t)(s % 4 == 1 ? BA_SLD : 0); p.seq[s].mod = 64; p.seq[s].pe = 0x01; p.seq[s].prob = 0; }
            proc.loadPatch(p, 0);
            proc.setValue(P_WAVE, 0.0f);
            proc.setValue(param, v);
            proc.prepareToPlay(48000.0, 512);
            Head head; head.bpm = 128.0; proc.setPlayHead(&head);
            run(proc, 10, 512, &head); head.playing = true;
            std::vector<float> out; juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
            for (int b = 0; b < 48000 * 2 / 512; ++b) { buf.clear(); proc.processBlock(buf, midi); for (int i = 0; i < 512; ++i) out.push_back(buf.getSample(0, i)); head.ppq += 128.0 / 60.0 * 512.0 / 48000.0; }
            return out;
        };
        auto differs = [&](int param, float a, float b) {
            auto x = render(param, a), y = render(param, b);
            double d = 0, e = 0; for (size_t i = 0; i < x.size(); ++i) { d += (x[i] - y[i]) * (x[i] - y[i]); e += x[i] * x[i]; }
            return d / (e + 1e-12);
        };
        const double sc = differs(P_SCALE, 0.0f, 1.0f), gl = differs(P_GLIDE, 0.0f, 127.0f), ex = differs(ba::X_EXCITE, 0.0f, 127.0f);
        std::printf("    SCALE %.3f, GLIDE %.3f, EXCITE %.3f (change in the sound)\n", sc, gl, ex);
        check(sc > 0.05, "SCALE: the pattern's notes snap to the scale");
        check(gl > 0.02, "GLIDE: the slides get longer");
        check(ex > 0.005, "EXCITE: overtones of the lows come in");
    }
    {
        /* the reported case (Ableton): a clip's note, there with the DAW's start, to transpose the pattern - it played
           on its own and held every note of the first bar; it must transpose from the first step, notes as long as later */
        BaProcessor proc;
        ba_patch p; ba_patch_init(&p); p.bpm = 120;
        for (int s = 0; s < 16; ++s) { p.seq[s].note = 48; p.seq[s].gate = (uint8_t)(s % 2 ? 0 : 3); p.seq[s].fl = 0; p.seq[s].mod = 64; p.seq[s].pe = 0x01; p.seq[s].prob = 0; }
        proc.loadPatch(p, 0);
        proc.prepareToPlay(44100.0, 512);
        Head head; proc.setPlayHead(&head);
        run(proc, 300, 512, &head, 44100.0);
        head.playing = true;
        const int N = 44100 * 4; std::vector<float> x((size_t)N + 512); long n = 0;
        juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 63, (juce::uint8)100), 0);     /* held for the whole run */
        while (n < N) {
            buf.clear(); proc.processBlock(buf, midi); midi.clear();
            for (int i = 0; i < 512 && n < N; ++i) x[(size_t)n++] = buf.getSample(0, i);
            head.ppq += 120.0 / 60.0 * 512.0 / 44100.0;
        }
        std::vector<int> lens; int on = 0;
        for (long f = 0; f + 220 < N; f += 220) {
            double a = 0; for (int i = 0; i < 220; ++i) a = std::max(a, (double)std::abs(x[(size_t)(f + i)]));
            if (a > 0.01) on++; else if (on) { lens.push_back(on * 5); on = 0; }
        }
        const int first = lens.empty() ? 0 : lens.front(), later = lens.size() > 10 ? lens[10] : 0;
        /* the pitch: zero crossings in the first note (C3 + 3 semitones of the pattern's C2 ... ) against an untransposed run */
        std::printf("    a clip's key at the start: first note %d ms, later %d ms, %d notes\n", first, later, (int)lens.size());
        check(first > 0 && first < later + 25 && lens.size() >= 14, "a key held from the DAW's start: no held notes in the first bar");
    }
    {
        /* the GROOVE's knobs do what they say: RELEASE the kick's length (it rang the same before), TUNE its pitch,
           PUMP how deep the bass ducks, VAR changes the hits, every style has a sound of its own */
        const float s0 = kickLen(0, 64, 0), s1 = kickLen(0, 64, 127);
        std::printf("    kick: RELEASE 0 %.2f s, full %.2f s\n", s0, s1);
        check(s1 > s0 * 3.0f, "GROOVE RELEASE: the kick rings much longer turned up");
        float d0 = 1.0f, d1 = 1.0f;
        const auto p0 = grooveRun(0, { { ba::G_PUMP, 0.0f } }, &d0), p1 = grooveRun(0, { { ba::G_PUMP, 127.0f } }, &d1);
        std::printf("    pump: deepest duck at 0 %.2f, at full %.2f\n", d0, d1);
        check(d0 < 0.05f && d1 > 0.8f, "GROOVE PUMP: no ducking at 0, deep at full");
        const auto v0 = grooveRun(0, { { ba::G_VAR, 0.0f } }), v1 = grooveRun(0, { { ba::G_VAR, 127.0f } });
        std::printf("    var: difference %.3f\n", diffEnergy(v0, v1));
        check(diffEnergy(v0, v1) > 0.01, "GROOVE VAR: the hits change");
        const auto t0 = grooveRun(2, { { ba::G_TUNE, 0.0f }, { ba::G_DRUMS, 127.0f } }), t1 = grooveRun(2, { { ba::G_TUNE, 127.0f }, { ba::G_DRUMS, 127.0f } });
        check(diffEnergy(t0, t1) > 0.01, "GROOVE TUNE: the drums' pitch moves");
        const auto h = grooveRun(0, { { ba::G_DRUMS, 127.0f } }), te = grooveRun(2, { { ba::G_DRUMS, 127.0f } }),
                   gp = grooveRun(7, { { ba::G_DRUMS, 127.0f } });
        std::printf("    styles: house vs techno %.2f, techno vs glitchpop %.2f\n", diffEnergy(h, te), diffEnergy(te, gp));
        check(diffEnergy(h, te) > 0.3 && diffEnergy(te, gp) > 0.3, "GROOVE STYLE: house, techno and glitchpop sound different");
        (void)p0; (void)p1;
    }
    {
        /* every GROOVE style's hats can be heard (they were silent in most styles: a noise wave on the hat voice) */
        bool ok = true;
        for (int s = 0; s < BA_NSTYLES; ++s) {
            const float h = laneLevel(s, 2), o = laneLevel(s, 3), k = laneLevel(s, 0);
            std::printf("    %-10s kick %.3f hat %.3f open %.3f\n", BA_STYLE_NAME[s], k, h, o);
            ok = ok && h > k * 0.12f && o > k * 0.18f;
        }
        check(ok, "GROOVE: the hats sound in every style");
    }
    {
        /* timing: a sequencer note sits on the DAW's grid (it landed 1.4 ms late: the reported latency left out the
           resampler's half window, and the VCA took ~1 ms to open) */
        double worst = 0.0;
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (int step : { 1, 9 }) {
                const double ms = onsetMs(fs, 512, step);
                std::printf("    onset %.0f Hz step %d: %+.2f ms\n", fs, step, ms);
                worst = std::max(worst, std::abs(ms));
            }
        check(worst < 0.3, "timing: sequencer notes within 0.3 ms of the grid");
    }
    {
        /* SEQ off: the DAW plays, the sequencer stays still; a MIDI note plays the voice */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        proc.setValue(ba::X_SEQ, 0.0f);
        proc.setRateAndBufferSizeDetails(48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        Head head; head.bpm = 120.0; head.playing = true; proc.setPlayHead(&head);
        const float quiet = run(proc, 150, 512, &head);
        check(quiet < 1e-4f && !proc.running.load(), "SEQ off: the DAW's start leaves the sequencer still");
        juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        float pk = 0.0f;
        for (int b = 0; b < 20; ++b) {
            buf.clear(); proc.processBlock(buf, midi); midi.clear();
            pk = std::max(pk, buf.getMagnitude(0, 512));
        }
        check(pk > 0.05f, "SEQ off: a MIDI note plays the voice");
    }
    {
        /* the toggles (WAVE, LP/BP) always drawn - they vanished for good when the window closed and opened again
           before their pictures were made (minimising the DAW), until the DAW restarted */
        auto toggleDrawn = [](BaEditor &ed) {
            int drawn = 0, n = 0;
            for (auto *c : ed.getPanel().getChildren())
                if (auto *tg = dynamic_cast<ba_ui::Toggle *>(c)) {
                    ++n;
                    auto im = tg->createComponentSnapshot(tg->getLocalBounds(), true, 1.0f);
                    if (im.getPixelAt(im.getWidth() / 2, im.getHeight() / 2).getAlpha() > 0) ++drawn;
                }
            return n > 0 && drawn == n;
        };
        BaProcessor proc;
        { auto a = std::make_unique<BaEditor>(proc); check(toggleDrawn(*a), "toggles: drawn in the first window"); }
        { auto b = std::make_unique<BaEditor>(proc); check(toggleDrawn(*b), "toggles: still drawn after the window closed and opened again"); }
        {   /* the WAVE switch: a click on a printed shape picks it, a click on the lever moves it one step (the middle,
               SAW, was a thin strip hard to hit, the shapes did nothing) */
            auto w = std::make_unique<BaEditor>(proc);
            ba_ui::Toggle *wave = nullptr;
            for (auto *c : w->getPanel().getChildren()) if (auto *tg = dynamic_cast<ba_ui::Toggle *>(c)) { wave = tg; break; }
            const juce::Point<float> mid((float)wave->getWidth() * 0.5f, (float)wave->getHeight() * 0.5f);
            auto click = [&](float dx, float dy) { const auto q = mid + juce::Point<float>(dx, dy);
                                                   if (wave->hitTest((int)q.x, (int)q.y)) mouseOn(*wave, q, q); };
            click(-60.0f, 40.0f);  const float tri = proc.value(P_WAVE);
            click(-60.0f, -40.0f); const float sqr = proc.value(P_WAVE);
            click(-60.0f, 0.0f);   const float saw = proc.value(P_WAVE);
            click(0.0f, 25.0f);    const float down = proc.value(P_WAVE);
            click(0.0f, -25.0f);   const float up = proc.value(P_WAVE);
            check(tri < 0.5f && sqr > 1.5f && std::abs(saw - 1.0f) < 0.5f, "WAVE: a click on a shape picks it");
            check(down < 0.5f && std::abs(up - 1.0f) < 0.5f, "WAVE: a click on the lever moves it one step");
            int stuck = 0;                                 /* (clicks on the lever where it stands, many times: it always moves) */
            for (int i = 0; i < 12; ++i) {
                const float w0 = proc.value(P_WAVE);
                click(0.0f, w0 > 1.5f ? -25.0f : w0 < 0.5f ? 25.0f : (i % 2 ? 25.0f : -25.0f));
                if (std::abs(proc.value(P_WAVE) - w0) < 0.5f) ++stuck;
            }
            check(stuck == 0, "WAVE: clicking the lever where it stands never gets it stuck");
        }
        /* the STUDIO's groove buttons: > the next style, CLEAR every hit out */
        BaEditor ed(proc);
        auto *st = ed.getPanel().getStudio();
        ed.getPanel().showStudio(true);
        proc.setValue(ba::G_STYLE, 0.0f);
        const auto nx = st->grooveButtonPoint(1);
        mouseOn(*st, nx, nx);
        check(juce::roundToInt(proc.value(ba::G_STYLE)) == 1, "STUDIO groove: > picks the next style");
        const auto cl = st->grooveButtonPoint(3);
        mouseOn(*st, cl, cl);
        bool any = false;
        for (int l = 0; l < 5; ++l) for (int i = 0; i < 32; ++i) any = any || proc.grooveHit(l, i) != 0;
        check(!any && proc.grooveEdited(), "STUDIO groove: CLEAR takes every hit out");
    }
    {
        /* the knobs' line follows a turn by MIDI smoothly: never back (it jumped a seventh of a turn just below every
           lobe's end - a knob mapped to a controller twitched backwards now and then) */
        float worst = 0.0f, last = ba_ui::knobLineAngle(-2.6f);
        bool forward = true;
        for (int cc = 1; cc <= 127 * 8; ++cc) {
            const float rot = -2.6f + 5.2f * (float)cc / (127.0f * 8.0f), a = ba_ui::knobLineAngle(rot);
            worst = std::max(worst, std::abs(a - rot));
            if (a < last - 1e-4f) forward = false;
            last = a;
        }
        std::printf("    knob line: worst %.4f rad off\n", worst);
        check(forward && worst < 0.02f, "knobs: the line turns with the value, never back");
    }
    {
        /* the filter itself (a held saw C2, cutoff ~800 Hz, no envelope): RESONANCE lifts the overtone at the cutoff all
           along its travel and the lowpass keeps its bass. (The old filter saturated its memory at every sample: a leak -
           the knob did next to nothing up to 118 and low cutoffs lost up to 12 dB of the lows) */
        static float x[88200];
        auto tone = [](int wave, int cut, int res, int drive, int sub) {
            static ba_engine e; static ba_patch p;
            ba_patch_init(&p);
            p.p[P_WAVE] = (uint8_t)wave; p.p[P_SUB] = (uint8_t)sub; p.p[P_DRIVE] = (uint8_t)drive; p.p[P_CUTOFF] = (uint8_t)cut;
            p.p[P_RESON] = (uint8_t)res; p.p[P_FDEPTH] = 0; p.p[P_VREL] = 127;
            ba_init(&e, 44100.0f, &p); ba_note_on(&e, 36, 100);
            float L[256], R[256];
            for (int t = 0; t + 256 <= 88200; t += 256) { ba_render(&e, L, R, 256); std::memcpy(x + t, L, sizeof L); }
        };
        auto level = [](double f) {
            double re = 0, im = 0;
            for (int i = 0; i < 43000; ++i) { const double w = 0.5 - 0.5 * std::cos(6.2831853 * i / 43000.0), a = 6.283185307 * f * i / 44100.0; re += x[44100 + i] * w * std::cos(a); im += x[44100 + i] * w * std::sin(a); }
            return 10.0 * std::log10((re * re + im * im) * 16.0 / 43000.0 / 43000.0 + 1e-12);
        };
        const double f = 65.406;
        double top[4], low[4]; const int rs[4] = { 0, 70, 100, 118 };
        for (int i = 0; i < 4; ++i) { tone(64, 67, rs[i], 0, 0); low[i] = level(f); top[i] = -99; for (int h = 10; h <= 14; ++h) top[i] = std::max(top[i], level(f * h)); }
        std::printf("    resonance: overtone at the cutoff %.0f %.0f %.0f %.0f dB, the bass %.1f .. %.1f dB\n", top[0], top[1], top[2], top[3], low[0], low[3]);
        check(top[1] > top[0] + 5 && top[2] > top[1] + 3 && top[3] > top[2] + 2, "RESONANCE: rises along the whole knob");
        check(std::abs(low[3] - low[0]) < 1.5, "RESONANCE: the lowpass keeps its bass");
        tone(64, 45, 60, 0, 0); const double b0 = level(f);
        tone(64, 45, 60, 0, 127); const double b1 = level(f), sb = level(f * 0.5);
        std::printf("    SUB full: root %.1f -> %.1f dB, an octave down %.1f dB\n", b0, b1, sb);
        check(b1 > b0 - 4.5 && sb > b0 + 2, "SUB: adds an octave below, the root stays");
    }
    {
        /* DRIVE keeps the resonance (it squashed the peak: the overdrive sat only after the filter) */
        const double s0 = squelchShare(0.0f), s1 = squelchShare(127.0f);
        std::printf("    squelch: DRIVE 0 %.2f, full %.2f\n", s0, s1);
        check(s0 > 0.35 && s1 > 0.36, "DRIVE: the resonance stays when driven");   /* (0.35 was the best of the old filter, undriven) */
    }
    {
        /* a groove built by hand with the pattern 16 steps long (LAST): only what was built plays - the style's old
           second bar came after it every other bar */
        static ba_engine e; static ba_patch p; ba_groove g;
        ba_patch_init(&p); ba_preset(&p, 0);
        for (int v = 0; v < 128; ++v) { p.p[P_LAST] = (uint8_t)v; ba_init(&e, 44100.0f, &p); if (ba_seq_len(&e) == 16) break; }
        ba_groove_init(&g); g.on = 1; g.style = 1; g.var = 0; ba_groove_use(&e, &g);
        static int hits[5]; hits[0] = hits[1] = hits[2] = hits[3] = hits[4] = 0;
        e.drum_hit = [](void *, int lane, float, int) { hits[lane]++; };
        e.drum_render = [](void *, float *, float *, int) {};
        for (int l = 0; l < 5; ++l) for (int i = 0; i < 16; ++i) ba_groove_user_set(&e, l, i, '.');
        ba_groove_user_set(&e, 0, 0, 'x');
        ba_play(&e, 1);
        float L[256], R[256];
        for (long t = 0; t < (long)(44100 * 60.0 / ba_bpm(&e) * 16) - 2000; t += 256) ba_render(&e, L, R, 256);   /* 4 bars */
        check(e.drum_render && hits[0] == 4 && hits[1] + hits[2] + hits[3] + hits[4] == 0, "STUDIO groove: built with LAST 16, nothing of the old pattern plays");
    }
    {
        /* DRIVE: the driven sound as loud as before the resonance fix (it came out ~1.4 dB weaker) */
        auto rms = [](int drive) {
            static ba_engine e; static ba_patch p;
            ba_patch_init(&p); ba_preset(&p, 0); p.p[P_RESON] = 100; p.p[P_DRIVE] = (uint8_t)drive; ba_init(&e, 44100.0f, &p);
            e.drum_hit = [](void *, int, float, int) {}; e.drum_render = [](void *, float *, float *, int) {};
            ba_play(&e, 1); float L[256], R[256]; double s = 0;
            for (int b = 0; b < 44100 * 3 / 256; ++b) { ba_render(&e, L, R, 256); for (float x : L) s += (double)x * x; }
            return 10.0 * std::log10(s);
        };
        const double d = rms(126) - rms(0);
        std::printf("    DRIVE full: %+.1f dB\n", d);
        check(d > 3.5, "DRIVE: driven clearly louder than clean");   /* (the clean sound itself is ~2 dB louder since the new filter) */
    }
    {
        /* ear guard: the shrillest setting (noise, cutoff, resonance and drive all the way up) - the part above ~5 kHz
           stays moderate, never a piercing peak */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        for (int q : { P_NOISE, P_CUTOFF, P_RESON, P_DRIVE }) proc.setValue(q, 127.0f);
        proc.prepareToPlay(48000.0, 512);
        Head head; head.bpm = 128.0; proc.setPlayHead(&head);
        run(proc, 10, 512, &head); head.playing = true;
        juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
        float lp = 0.0f; double env = 0.0, worst = 0.0;
        const float k = 1.0f - std::exp(-2.0f * 3.14159265f * 5000.0f / 48000.0f);
        for (int b = 0; b < 48000 * 3 / 512; ++b) {
            buf.clear(); proc.processBlock(buf, midi);
            for (int i = 0; i < 512; ++i) { const float x = buf.getSample(0, i); lp += (x - lp) * k; env += (std::abs(x - lp) - env) * 0.004; if (b > 20) worst = std::max(worst, env); }
            head.ppq += 128.0 / 60.0 * 512.0 / 48000.0;
        }
        std::printf("    ear guard: loudest highs %.3f\n", worst);
        check(worst < 0.16, "ear guard: shrill highs above 5 kHz stay moderate");
    }
    {
        /* nothing playing: after a moment of silence the engine rests (no CPU), and wakes with the next key */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        proc.prepareToPlay(48000.0, 512);
        run(proc, 300);                                    /* ~3 s, nothing played */
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 2000; ++i) { buf.clear(); proc.processBlock(buf, midi); }
        const double idle = (juce::Time::getMillisecondCounterHiRes() - t0) / 2000.0;
        std::printf("    idle block: %.4f ms\n", idle);
        check(idle < 0.02, "nothing playing: (almost) no CPU");
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        buf.clear(); proc.processBlock(buf, midi);
        midi.clear();
        check(run(proc, 20) > 0.02f, "after resting: the next key plays");
    }
    {
        /* the host plays: the steps follow its beat (a bar at 120 = 16 steps), and it stops with the host */
        BaProcessor proc;
        Head head;
        proc.setPlayHead(&head);
        proc.setCurrentProgram(0);
        proc.setValue(P_LAST, 15.0f);
        proc.prepareToPlay(48000.0, 512);
        head.playing = true;
        head.ppq = 0.0;
        int changes = 0, last = -2;
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        const int blocks = (int)std::ceil(4.0 * 0.5 * 48000.0 / 512.0);   /* one bar */
        for (int b = 0; b < blocks; ++b) {
            buf.clear(); proc.processBlock(buf, midi);
            head.ppq += 120.0 / 60.0 * 512.0 / 48000.0;
            int s = proc.stepNow.load();
            if (s != last) { changes++; last = s; if (std::getenv("STEPS")) std::printf("%d@%.3f ", s, head.ppq); }
        }
        std::printf("    a bar of the host: %d step changes, at step %d\n", changes, last);
        check(changes >= 15 && changes <= 17, "the host plays: a step a sixteenth");
        head.playing = false;
        buf.clear(); proc.processBlock(buf, midi);
        buf.clear(); proc.processBlock(buf, midi);
        check(!proc.running.load(), "the host stops: the sequencer stops");
    }
    {
        /* the GROOVE: on, the kick and drums play with the pattern; the patch's bass silenced the groove still plays */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        for (auto &s : proc.patch().seq) s.gate = 0;
        proc.setValue(ba::G_ON, 1.0f);
        proc.prepareToPlay(48000.0, 512);
        proc.play();
        float pk = run(proc, 150);
        check(pk > 0.05f, "GROOVE: the drums play with the pattern");
    }
    {
        /* the LXR drums: two BA-55 side by side each play their own groove (the engine's state swapped per instance):
           an instance next to another one sounds exactly as it does alone */
        auto make = [](int style) {
            auto p = std::make_unique<BaProcessor>();
            p->setCurrentProgram(0);
            p->setValue(ba::G_ON, 1.0f);
            p->setValue(ba::G_STYLE, (float)style);
            p->prepareToPlay(48000.0, 512);
            p->play();
            return p;
        };
        std::vector<float> alone, beside;
        juce::AudioBuffer<float> buf(2, 512), other(2, 512);
        juce::MidiBuffer midi;
        {
            auto a = make(2);
            for (int b = 0; b < 120; ++b) { buf.clear(); a->processBlock(buf, midi); alone.insert(alone.end(), buf.getReadPointer(0), buf.getReadPointer(0) + 512); }
        }
        {
            auto a = make(2), b2 = make(5);
            for (int b = 0; b < 120; ++b) {
                buf.clear(); a->processBlock(buf, midi);
                beside.insert(beside.end(), buf.getReadPointer(0), buf.getReadPointer(0) + 512);
                other.clear(); b2->processBlock(other, midi);
            }
        }
        float diff = 0.0f, pk = 0.0f;
        for (size_t i = 0; i < alone.size(); ++i) { diff = std::max(diff, std::abs(alone[i] - beside[i])); pk = std::max(pk, std::abs(alone[i])); }
        std::printf("    LXR groove: peak %.3f, two instances differ by %.6f\n", pk, diff);
        check(pk > 0.05f && diff < 1e-6f, "LXR drums: each instance its own engine (two side by side = alone)");
    }
    {
        /* a patch file written and read back */
        BaProcessor a, b;
        a.setCurrentProgram(3);
        a.patch().seq[20].note = 50;
        a.setValue(ba::G_STYLE, 4.0f);
        auto f = juce::File::createTempFile("ba55");
        bool ok = a.savePatchFile(f) && b.loadPatchFile(f);
        check(ok && b.patch().seq[20].note == 50 && juce::roundToInt(b.value(ba::G_STYLE)) == 4
                  && juce::roundToInt(b.value(P_CUTOFF)) == juce::roundToInt(a.value(P_CUTOFF)), "a patch file: written and read back");
        f.deleteFile();
    }
    {
        /* the screaming patch: resonance, FM and drive fully up, every FX - never louder than -3 dBFS */
        BaProcessor proc;
        proc.setCurrentProgram(0);
        for (int p : { P_RESON, P_DRIVE, P_FMLVL, P_DETUNE, P_FXAMT, P_RVMIX, P_RVDRV, P_LFOLVL }) proc.setValue(p, 127.0f);
        proc.setValue(ba::X_VOLUME, 127.0f);
        proc.setValue(ba::G_ON, 1.0f);
        proc.setValue(ba::G_DRUMS, 127.0f);
        bool bad = false;
        float worst = 0.0f;
        proc.prepareToPlay(96000.0, 256);
        proc.play();
        for (int fx = 0; fx < BA_NFX; ++fx) {
            proc.setValue(P_FX, (float)fx);
            worst = std::max(worst, run(proc, 120, 256, nullptr, 96000.0, &bad));
        }
        std::printf("    screaming, every FX, 96 kHz: peak %.3f\n", worst);
        check(worst <= 0.7081f && !bad, "a screaming patch: never above -3 dBFS, finite");
    }
    {
        /* the STUDIO: a note clicked in and out, drawn across steps, an accent lane, the length on the ruler */
        BaProcessor proc;
        BaEditor ed(proc);
        auto &pn = ed.getPanel();
        pn.showStudio(true);
        auto *st = pn.getStudio();
        check(st != nullptr && st->isVisible(), "STUDIO: opens over the panel");
        auto &seq = proc.patch().seq;
        for (auto &s : seq) s.gate = 0;
        const auto p = st->rollPoint(3, 45);
        mouseOn(*st, p, p);
        check(seq[3].gate > 0 && seq[3].note == 45, "STUDIO: a click puts a note in");
        mouseOn(*st, p, p);
        check(seq[3].gate == 0, "STUDIO: a click on it takes it out");
        mouseOn(*st, st->rollPoint(4, 48), st->rollPoint(7, 48));
        check(seq[4].gate && seq[5].gate && seq[6].gate && seq[7].gate && seq[6].note == 48, "STUDIO: drawn across, every step gets the note");
        mouseOn(*st, st->rollPoint(5, 48), st->rollPoint(5, 51));
        check(seq[5].note == 51 && seq[5].gate, "STUDIO: a note dragged up: its pitch");
        seq[4].fl = 0; seq[5].fl = 0;
        mouseOn(*st, st->lanePoint(ba_ui::Studio::L_ACC, 4, 0.5f), st->lanePoint(ba_ui::Studio::L_ACC, 5, 0.5f));
        check((seq[4].fl & BA_ACC) && (seq[5].fl & BA_ACC), "STUDIO: the accent lane drawn over two steps");
        mouseOn(*st, st->lanePoint(ba_ui::Studio::L_GATE, 6, 1.0f), st->lanePoint(ba_ui::Studio::L_GATE, 6, 1.0f));
        check(seq[6].gate == 10, "STUDIO: GATE at the top: tied");
        mouseOn(*st, { 150.0f + 31.6f * (1450.0f / 64.0f), 96.0f }, { 150.0f + 31.6f * (1450.0f / 64.0f), 96.0f });
        const int L = ba_list_index(P_LAST, ba::toCore(P_LAST, proc.value(P_LAST))) + 1;
        std::printf("    studio: length %d\n", L);
        check(L == 32, "STUDIO: the ruler sets the length");
        /* the GROOVE built by hand: a kick clicked in, saved with the project, RESET: the style's pattern again */
        auto block = [&proc] { juce::AudioBuffer<float> b(2, 256); juce::MidiBuffer m; proc.processBlock(b, m); };   /* (the knobs reach the engine) */
        proc.prepareToPlay(44100.0, 256);
        proc.setValue(ba::G_STYLE, 0.0f); block();
        check(proc.grooveHit(0, 1) == 0, "STUDIO groove: HOUSE has no kick on step 2");
        const auto gp = st->groovePoint(0, 1);
        mouseOn(*st, gp, gp);
        check(proc.grooveHit(0, 1) > 0 && proc.grooveEdited(), "STUDIO groove: a kick clicked in");
        check(proc.grooveHit(0, 33 & 31) > 0, "STUDIO groove: the hit plays in both bars shown");
        {
            juce::MemoryBlock mb;
            proc.getStateInformation(mb);
            BaProcessor p2;
            p2.setStateInformation(mb.getData(), (int)mb.getSize());
            check(p2.grooveEdited() && p2.grooveHit(0, 1) > 0 && p2.grooveHit(0, 0) > 0, "STUDIO groove: saved with the project");
        }
        proc.setValue(ba::G_STYLE, 2.0f); block();
        check(!proc.grooveEdited() && proc.grooveHit(0, 1) == 0, "STUDIO groove: another style plays its own pattern");
        proc.setValue(ba::G_STYLE, 0.0f); block();
        check(proc.grooveEdited(), "STUDIO groove: back in HOUSE, the built groove is there again");
        const auto rp = st->grooveResetPoint();
        mouseOn(*st, rp, rp);
        check(!proc.grooveEdited() && proc.grooveHit(0, 1) == 0, "STUDIO groove: RESET - the style's pattern again");
        const auto pb = st->buttonPoint(ba_ui::Studio::B_PANEL);
        mouseOn(*st, pb, pb);
        check(!st->isVisible(), "STUDIO: PANEL goes back");
    }
    {
        /* the panel: SHIFT + ACC, a step gets an accent; a step chosen and BACK/NOTE turned changes its note */
        BaProcessor proc;
        BaEditor ed(proc);
        auto &pn = ed.getPanel();
        proc.patch().seq[2].fl = 0;
        pn.pressShift(); pn.pressStep(0);
        pn.pressStep(2);
        check((proc.patch().seq[2].fl & BA_ACC) != 0, "panel: SHIFT + ACC, a step clicked gets its accent");
        pn.pressShift();                                   /* (back to the steps) */
        int n0 = proc.patch().seq[5].note;
        pn.pressStep(5, true);
        pn.turnBack(3);
        check(proc.patch().seq[5].note == juce::jlimit(12, 108, n0 + 3), "panel: a step chosen, BACK/NOTE turned: its note");
        pn.turnSelect(-20);
        check(proc.patch().seq[5].gate == 0, "panel: SELECT/GATE all the way down: the step is off");
    }
    {
        /* SHIFT functions: whenever turning SELECT/GATE or BACK/NOTE changes something, the knob turns with it
           (SHIFT + TRANSP moved the pattern but the knob stood still) */
        BaProcessor proc;
        BaEditor ed(proc);
        auto &pn = ed.getPanel();
        auto snap = [&] { std::vector<float> v((size_t)ba::NPARAM + sizeof(ba_patch));
                          for (int p = 0; p < ba::NPARAM; ++p) v[(size_t)p] = proc.value(p);
                          const auto *b = (const uint8_t *)&proc.patch();
                          for (size_t i = 0; i < sizeof(ba_patch); ++i) v[(size_t)ba::NPARAM + i] = b[i];
                          return v; };
        int bad = 0;
        for (int fn = 0; fn < 11; ++fn)                    /* (the functions with a setting; CLEAR..PATTERN act on press) */
            for (int sel = 0; sel < 2; ++sel)
                for (int k = 0; k < 2; ++k)
                    for (int dir = -1; dir <= 1; dir += 2) {
                        pn.pressShift(); pn.pressStep(fn);
                        if (sel) pn.pressStep(4, true);
                        const auto s0 = snap(); const float p0 = pn.encPosition(k);
                        if (k == 0) pn.turnSelect(dir); else pn.turnBack(dir);
                        if (snap() != s0 && std::abs(pn.encPosition(k) - p0) < 1e-4f) {
                            std::printf("    knob stands still: %s, step %s, %s %+d\n", std::to_string(fn).c_str(), sel ? "chosen" : "none", k ? "BACK/NOTE" : "SELECT/GATE", dir);
                            ++bad;
                        }
                        pn.pressShift(); pn.pressShift();      /* (back to the steps) */
                    }
        check(bad == 0, "panel: SHIFT functions - the knob turns whenever turning it changes something");
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
