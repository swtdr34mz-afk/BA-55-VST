/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
#include "PluginProcessor.h"
#include "SwtdGesture.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr double ER = 44100.0;                  /* the engine's rate */
/* the engine runs this far ahead of what the host hears (engine samples): a clock tick or a note lands on its sample */
constexpr int LAT = ba::Resampler::HALF + 1 + 32;
constexpr float CEIL = 0.7079f;                 /* -3 dBFS: the output never goes louder */
}

BaProcessor::BaProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "BA55", ba::layout())
{
    for (int p = 0; p < ba::NPARAM; ++p)
        params[(size_t)p] = apvts.getParameter(ba::paramId(p));
    eng = std::make_unique<ba_engine>();
    lxr = std::make_unique<LxrGroove>();
    rvMem.assign(BA_RV_FLOATS, 0.0f);
    ba_patch_init(&pt);
    ba_groove_init(&groove);
    resetEngine();
    setCurrentProgram(0);
}

void BaProcessor::resetEngine()
{
    std::memset(eng.get(), 0, sizeof(ba_engine));
    std::fill(rvMem.begin(), rvMem.end(), 0.0f);
    ba_init(eng.get(), (float)ER, &pt);
    ba_fx_memory(eng.get(), rvMem.data());
    ba_groove_use(eng.get(), &groove);
    lxr->attach(eng.get(), &groove);
    for (int p = 0; p < BA_NP; ++p) coreNow[(size_t)p] = -1;
}

bool BaProcessor::isBusesLayoutSupported(const BusesLayout &l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void BaProcessor::prepareToPlay(double sampleRate, int)
{
    rs.prepare(sampleRate, 2);
    rendered = 0;
    pos = (double)LAT;                           /* (the read sits LAT behind what is rendered) */
    tickAt.reserve(256);
    setLatencySamples(juce::roundToInt((LAT + ba::Resampler::HALF) * sampleRate / ER));   /* (the read is centred HALF behind pos) */
    limGain = 1.0f;
    volNow = vol = value(ba::X_VOLUME) / 100.0f;
    volK = 1.0f - std::exp(-1.0f / (0.015f * (float)sampleRate));
}

void BaProcessor::setValue(int p, float v)
{
    auto *pr = param(p);
    swtd::gestureBegin(pr);
    pr->setValueNotifyingHost(pr->convertTo0to1(juce::jlimit(ba::minOf(p), ba::maxOf(p), v)));
    swtd::gestureEnd(pr);
}

/* ------------------------------------------------------------------------------------------ patches --- */
juce::String BaProcessor::patchName() const
{
    const juce::SpinLock::ScopedLockType l(nameLock);
    return juce::String(pt.name, BA_NAMELEN - 1).trimEnd();
}

void BaProcessor::setPatchName(const juce::String &n)
{
    const juce::SpinLock::ScopedLockType l(nameLock);
    std::memset(pt.name, 0, sizeof pt.name);
    auto s = n.toUpperCase().substring(0, BA_NAMELEN - 1);
    std::strncpy(pt.name, s.toRawUTF8(), BA_NAMELEN - 1);
}

void BaProcessor::loadPatch(const ba_patch &p, int prog)
{
    std::memcpy(pt.seq, p.seq, sizeof pt.seq);
    {
        const juce::SpinLock::ScopedLockType l(nameLock);
        std::memcpy(pt.name, p.name, sizeof pt.name);
    }
    for (int i = 0; i < BA_NP; ++i)
        setValue(i, ba::fromCore(i, p.p[i]));
    setValue(ba::X_BPM, (float)juce::jlimit(30, 300, (int)p.bpm));
    program.store(prog);
}

void BaProcessor::setCurrentProgram(int index)
{
    index = juce::jlimit(0, BA_NPRESETS - 1, index);
    ba_patch p;
    ba_patch_init(&p);
    ba_preset(&p, index);
    loadPatch(p, index);
}

juce::File BaProcessor::patchFolder()
{
    auto d = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("BA-55").getChildFile("Patches");
    d.createDirectory();
    return d;
}

/* a patch file: "BA55", a version, the patch as the FM-1 keeps it, the GROOVE */
bool BaProcessor::savePatchFile(const juce::File &f)
{
    ba_patch p = pt;
    for (int i = 0; i < BA_NP; ++i) p.p[i] = (uint8_t)ba::toCore(i, value(i));
    p.bpm = (uint16_t)juce::roundToInt(value(ba::X_BPM));
    juce::MemoryOutputStream m;
    m.write("BA55", 4);
    m.writeByte(1);
    m.write(&p, sizeof p);
    for (int g = ba::G_ON; g <= ba::G_VAR; ++g) m.writeByte((char)juce::roundToInt(value(g)));
    return f.replaceWithData(m.getData(), m.getDataSize());
}

bool BaProcessor::loadPatchFile(const juce::File &f)
{
    juce::MemoryBlock mb;
    if (!f.loadFileAsData(mb) || mb.getSize() < 5 + sizeof(ba_patch) || std::memcmp(mb.getData(), "BA55", 4) != 0)
        return false;
    ba_patch p;
    std::memcpy(&p, (const char *)mb.getData() + 5, sizeof p);
    p.name[BA_NAMELEN - 1] = 0;
    loadPatch(p, program.load());
    const auto *g = (const juce::uint8 *)mb.getData() + 5 + sizeof p;
    const size_t left = mb.getSize() - 5 - sizeof p;
    for (int i = 0; i <= ba::G_VAR - ba::G_ON && (size_t)i < left; ++i)
        setValue(ba::G_ON + i, (float)g[i]);
    return true;
}

/* ----------------------------------------------------------------------------------------- transport --- */
void BaProcessor::play() { playReq.store(1); }
void BaProcessor::stop() { playReq.store(2); }
void BaProcessor::pause() { playReq.store(3); }

void BaProcessor::randomize(juce::uint32 seed)
{
    ba_patch p = pt;
    for (int i = 0; i < BA_NP; ++i) p.p[i] = (uint8_t)ba::toCore(i, value(i));
    ba_randomize(&p, seed);
    std::memcpy(pt.seq, p.seq, sizeof pt.seq);
}

void BaProcessor::previewNote(int note) { previewReq.store(juce::jlimit(12, 108, note)); }

/* the beat of clock tick k (24 a beat): six to a sixteenth, every second sixteenth later by SHUFFLE */
double BaProcessor::tickBeat(int64_t k, float sw) const
{
    auto start = [sw](int64_t s) { return (double)s * 0.25 + ((s & 1) ? (double)sw * 0.25 : 0.0); };
    const int64_t s = k >= 0 ? k / 6 : (k - 5) / 6;
    const int sub = (int)(k - s * 6);
    const double a = start(s), b = start(s + 1);
    return a + (b - a) * (double)sub / 6.0;
}

/* ------------------------------------------------------------------------------------------- audio --- */
void BaProcessor::applyParams()
{
    bool dirty = false;
    for (int p = 0; p < BA_NP; ++p) {
        const int b = ba::toCore(p, value(p));
        if (b != coreNow[(size_t)p]) {
            coreNow[(size_t)p] = b;
            pt.p[p] = (uint8_t)b;
            dirty = true;
        }
    }
    pt.bpm = (uint16_t)juce::roundToInt(value(ba::X_BPM));
    if (dirty)
        ba_changed(eng.get());
    groove.on = value(ba::G_ON) > 0.5f ? 1 : 0;
    groove.style = (uint8_t)juce::roundToInt(value(ba::G_STYLE));
    groove.kick = (uint8_t)juce::roundToInt(value(ba::G_KICK));
    groove.drums = (uint8_t)juce::roundToInt(value(ba::G_DRUMS));
    groove.pump = (uint8_t)juce::roundToInt(value(ba::G_PUMP));
    groove.rel = (uint8_t)juce::roundToInt(value(ba::G_REL));
    groove.hats = (uint8_t)juce::roundToInt(value(ba::G_HATS));
    groove.tune = (uint8_t)juce::roundToInt(value(ba::G_TUNE));
    groove.var = (uint8_t)juce::roundToInt(value(ba::G_VAR));
    vol = value(ba::X_VOLUME) / 100.0f;
    {
        ba_engine *e = eng.get();
        const float sr = e->sr > 0.0f ? e->sr : 44100.0f, tp = 6.2831853f;
        e->weight = value(ba::X_WEIGHT) / 127.0f;
        e->excite = value(ba::X_EXCITE) / 127.0f;
        e->wt_g = 1.0f - std::exp(-tp * 90.0f / sr);
        e->ex_g1 = 1.0f - std::exp(-tp * 120.0f / sr);
        e->ex_g2 = 1.0f - std::exp(-tp * 1400.0f / sr);
        e->ex_hpc = std::exp(-tp * 180.0f / sr);
    }
}

void BaProcessor::renderTo(int64_t upto)
{
    size_t ti = 0;
    while (rendered < upto) {
        while (ti < tickAt.size() && tickAt[ti] <= rendered) {
            if (startAtTick) {                   /* (the start goes with the first tick: no step on the own clock before it) */
                ba_play(eng.get(), 1);
                startAtTick = false;
                if (!keys.empty())               /* a key held (a clip's note, there with the start): it transposes */
                    ba_note_on(eng.get(), keys.back(), 100);
            }
            ba_midi_clock(eng.get());
            ++ti;
        }
        int n = (int)juce::jmin<int64_t>(BLOCK, upto - rendered);
        if (ti < tickAt.size())
            n = (int)juce::jmax<int64_t>(1, juce::jmin<int64_t>(n, tickAt[ti] - rendered));
        n = juce::jmin(n, ba::Resampler::room(rendered));
        ba_render(eng.get(), bl.data(), br.data(), n);
        float *L = rs.writePtr(0, rendered), *R = rs.writePtr(1, rendered);
        bool bad = false;
        for (int i = 0; i < n; ++i)
            if (!std::isfinite(bl[(size_t)i]) || !std::isfinite(br[(size_t)i])) bad = true;
        if (bad) {                               /* broken numbers: silence, and the engine starts clean */
            const bool run = eng->running != 0;
            resetEngine();
            applyParams();
            if (run) ba_play(eng.get(), 1);
            std::memset(L, 0, sizeof(float) * (size_t)n);
            std::memset(R, 0, sizeof(float) * (size_t)n);
        } else {
            std::memcpy(L, bl.data(), sizeof(float) * (size_t)n);
            std::memcpy(R, br.data(), sizeof(float) * (size_t)n);
        }
        rendered += n;
    }
    tickAt.erase(tickAt.begin(), tickAt.begin() + (long)ti);   /* (the later ones wait for their sample) */
}

void BaProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int N = buffer.getNumSamples();
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : ER;
    const double r = rs.step();
    applyParams();
    ba_engine *e = eng.get();

    /* the host's transport */
    bool hp = false;
    double ppq = 0.0, bpm = 120.0;
    bool tells = false;
    if (auto *ph = getPlayHead())
        if (auto info = ph->getPosition()) {
            hp = info->getIsPlaying();
            if (auto b = info->getBpm()) bpm = juce::jlimit(20.0, 400.0, *b);
            if (auto q = info->getPpqPosition()) ppq = *q, tells = true;
        }
    if (value(ba::X_SEQ) < 0.5f) hp = false;     /* SEQ off: the DAW's start leaves the sequencer alone, MIDI plays the voice */
    e->host_bpm = hp ? (float)bpm : 0.0f;    /* the sequencer's tempo: the host's own, from the first step on */
    /* nothing playing, nothing coming and a second of silence behind: the engine rests (no CPU while idle); it picks up
       where it stopped with the next note, the host's start or the sequencer */
    if (!hp && midi.isEmpty() && e->running == 0 && previewNoteOn < 0 && previewReq.load() < 0 && playReq.load() == 0 && arpWanted.load() < 0 && quietSamples > (int64_t)fs) {
        buffer.clear();
        level.store(level.load() * 0.85f);
        return;
    }
    auto at = [&](double h) { return (int64_t)std::floor(pos + r * h) + LAT; };   /* host sample -> engine sample */
    if (hp) {
        const float sw = value(P_SHUFFLE) / 127.0f * 0.5f;
        clock.block(tells, ppq, bpm / 60.0 / fs * N, N / (0.05 * fs));
        ppq = clock.from;
        const double q1 = clock.to, dq = juce::jmax(1.0e-12, (q1 - ppq) / juce::jmax(1, N));
        bool start = !wasHostPlaying || clock.jumped;
        if (wasHostPlaying && clock.lap > 0.0) {
            /* the DAW's loop went round inside the last block, and that block played the loop's first step already: it
               does not start again (a double hit); the pattern and the GROOVE count on from there */
            const double s16 = std::floor(ppq * 4.0 + 1e-6), laps = clock.lap * 4.0;
            const int64_t nt = nextTick - (int64_t)std::llround(laps * 6.0), first = (int64_t)s16 * 6;
            const int len = ba_seq_len(e), done = nt > first ? (int)((nt - first + 5) / 6) : 0;   /* its steps played */
            if (done > 0 && std::abs(laps - std::round(laps)) < 1e-6 && e->running && !startAtTick
                && ba_list_index(P_PMODE, pt.p[P_PMODE]) == PM_FWD && e->cur == (done - 1) % len) {
                nextTick = nt;
                e->loops = 0;
                e->g_step = done - 1;
                start = false;
            }
        }
        if (start) {                             /* (started, or the host jumped: the pattern from its start) */
            ba_play(e, 0);
            startAtTick = true;
            tickAt.clear();                      /* (ticks still waiting from before the jump: gone, or they ran early) */
            /* from the sixteenth the host is at: one just passed (a loop's start, seen a block late) starts now;
               otherwise the next one */
            const double s16 = std::floor(ppq * 4.0 + 1e-9);
            const bool justPassed = (ppq * 4.0 - s16) / 4.0 < juce::jmax(dq * N, 0.03 * bpm / 60.0);
            nextTick = (int64_t)(justPassed ? s16 : std::ceil(ppq * 4.0 - 1e-9)) * 6;
            paused.store(false);
        }
        for (double tb = tickBeat(nextTick, sw); tb < q1; tb = tickBeat(nextTick, sw)) {
            tickAt.push_back(at(juce::jmax(0.0, (tb - ppq) / dq)));
            if (std::getenv("TICKDBG") && nextTick % 6 == 0) std::fprintf(stderr, "tick %lld at %lld (pos %.1f rendered %lld, ppq %.4f tb %.4f)\n", (long long)nextTick, (long long)tickAt.back(), pos, (long long)rendered, ppq, tb);
            ++nextTick;
        }
        bpmNow.store((float)bpm);
    } else {
        clock.stop();
        if (wasHostPlaying)
            ba_play(e, 0);
        switch (playReq.exchange(0)) {
        case 1:
            if (paused.load()) ba_continue(e);
            else ba_play(e, 1);
            paused.store(false);
            break;
        case 2: ba_play(e, 0); paused.store(false); break;
        case 3:                                  /* pause: it stays on its step, PLAY goes on from there */
            if (e->running) { e->running = 0; e->tie_hold = e->slide_next = 0; ba_all_off(e); paused.store(true); }
            break;
        default: break;
        }
        bpmNow.store(ba_bpm(e));
    }
    wasHostPlaying = hp;
    hostPlaying.store(hp);
    if (int a = arpWanted.exchange(-1); a >= 0) ba_arp(e, a);

    /* the panel's note (step entry): heard for a moment */
    if (int pn = previewReq.exchange(-1); pn >= 0) {
        if (previewNoteOn >= 0) ba_note_off(e, previewNoteOn);
        ba_note_on_play(e, pn, 100);
        previewNoteOn = pn;
        previewLeft = (int)(0.25 * fs);
    } else if (previewNoteOn >= 0 && (previewLeft -= N) <= 0) {
        ba_note_off(e, previewNoteOn);
        previewNoteOn = -1;
    }

    /* MIDI: notes (while the sequencer runs they transpose it), the bend; each in the chunk of its sample */
    int64_t lastAt = rendered;
    for (const auto m : midi) {
        const auto msg = m.getMessage();
        if (midiLearn.handle(msg, *this, false))   /* a learned CC comes first */
            continue;
        const int64_t t = at(m.samplePosition);
        if (t > lastAt) { renderTo(t); lastAt = t; }
        if (msg.isNoteOn()) {
            const int k = msg.getNoteNumber();
            keys.erase(std::remove(keys.begin(), keys.end(), k), keys.end());
            if (keys.size() < 16) keys.push_back(k);
            /* the host is starting the pattern (it starts with the next clock tick): the key waits for the start and
               transposes it, instead of playing on its own and holding over the first bar */
            if (!startAtTick)
                ba_note_on(e, k, msg.getVelocity());
            lastMidiNote.store(k);
            midiNoteCount.fetch_add(1);
        } else if (msg.isNoteOff()) {
            keys.erase(std::remove(keys.begin(), keys.end(), msg.getNoteNumber()), keys.end());
            ba_note_off(e, msg.getNoteNumber());
        } else if (msg.isPitchWheel()) {
            ba_bend(e, msg.getPitchWheelValue());
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            keys.clear();
            ba_all_off(e);
        }
    }
    midi.clear();
    /* (ticks before the notes: renderTo above took the ones due) */
    renderTo(at(N) + ba::Resampler::HALF + 2);

    /* read at the host's rate; the output's guard: no DC, never above -3 dBFS */
    const float rel = 1.0f - std::exp(-1.0f / (0.08f * (float)fs));
    const float hfK = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * 5000.0f / (float)fs);
    const float hfAtt = 1.0f - std::exp(-1.0f / (0.001f * (float)fs)), hfRel = 1.0f - std::exp(-1.0f / (0.15f * (float)fs));
    const float dcR = 1.0f - (float)(2.0 * juce::MathConstants<double>::pi * 5.0 / fs);
    float *outL = buffer.getWritePointer(0), *outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    float pk = 0.0f;
    for (int i = 0; i < N; ++i) {
        volNow += (vol - volNow) * volK;                 /* (VOLUME glides: no steps) */
        float x[2] = { rs.read(0, pos) * volNow, rs.read(1, pos) * volNow };
        for (int c = 0; c < 2; ++c) {
            const float y = x[c] - dcX[c] + dcR * dcY[c];
            dcX[c] = x[c];
            dcY[c] = y;
            x[c] = y;
        }
        {   /* ear guard: the part above ~5 kHz may not get loud (a screaming resonance, noise, drive) - above about
               -20 dBFS it is turned down smoothly, the rest of the sound stays as it is */
            float hf[2];
            for (int c = 0; c < 2; ++c) { hfLp[c] += (x[c] - hfLp[c]) * hfK; hf[c] = x[c] - hfLp[c]; }
            const float lvl = juce::jmax(std::abs(hf[0]), std::abs(hf[1]));
            hfEnv += (lvl - hfEnv) * (lvl > hfEnv ? hfAtt : hfRel);
            const float g = hfEnv > 0.1f ? 0.1f / hfEnv : 1.0f;
            hfGain += (g - hfGain) * (g < hfGain ? hfAtt : hfRel);
            for (int c = 0; c < 2; ++c) x[c] = hfLp[c] + hf[c] * hfGain;
        }
        const float a = juce::jmax(std::abs(x[0]), std::abs(x[1]));
        const float want = a > CEIL ? CEIL / a : 1.0f;
        limGain = want < limGain ? want : limGain + (want - limGain) * rel;
        x[0] *= limGain;
        x[1] *= limGain;
        if (outR) { outL[i] = x[0]; outR[i] = x[1]; }
        else outL[i] = 0.5f * (x[0] + x[1]);
        pk = juce::jmax(pk, a * limGain);
        pos += r;
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, N);
    quietSamples = pk < 1.0e-5f ? quietSamples + N : 0;

    /* what the panel shows */
    level.store(juce::jmax(pk, level.load() * 0.85f));
    stepNow.store(ba_step_now(e));
    running.store(e->running != 0);
    arpOn.store(e->arp != 0);
    lfoNow.store(ba_lfo_out(e));
    vcaNow.store(e->venv);
    vcfNow.store(e->fenv);
    duckNow.store(1.0f - e->sc_now);
    grooveStep.store(ba_groove_step(e));
}

/* --------------------------------------------------------------------------------------------- state --- */
void BaProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    midiLearn.save(state, *this);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("seq", juce::Base64::toBase64(pt.seq, sizeof pt.seq));
    xml->setAttribute("name", patchName());
    xml->setAttribute("program", program.load());
    if (uiScale.load() > 0.0f) xml->setAttribute("uiScale", (double)uiScale.load());
    if (eng->gu_style >= 0) {   /* the GROOVE built by hand: its style and the five lanes */
        juce::String g;
        for (auto &l : eng->gu) g << juce::String(l, 32);
        xml->setAttribute("grooveStyle", eng->gu_style);
        xml->setAttribute("groove", g);
    }
    copyXmlToBinary(*xml, destData);
}

void BaProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return;
    juce::MemoryOutputStream seq;
    if (juce::Base64::convertFromBase64(seq, xml->getStringAttribute("seq")) && seq.getDataSize() == sizeof pt.seq)
        std::memcpy(pt.seq, seq.getData(), sizeof pt.seq);
    setPatchName(xml->getStringAttribute("name"));
    program.store(juce::jlimit(0, BA_NPRESETS - 1, xml->getIntAttribute("program", 0)));
    uiScale.store((float)xml->getDoubleAttribute("uiScale", 0.0));
    {
        const auto g = xml->getStringAttribute("groove");
        const int gs = xml->getIntAttribute("grooveStyle", -1);
        if (g.length() == 5 * 32 && gs >= 0 && gs < BA_NSTYLES) {
            for (int l = 0; l < 5; ++l) {
                for (int i = 0; i < 32; ++i) {
                    const auto c = (char)g[l * 32 + i];
                    eng->gu[l][i] = (c == 'g' || c == 'x' || c == 'X' || c == 'r') ? c : '.';
                }
                eng->gu[l][32] = 0;
            }
            eng->gu_style = gs;
        } else
            eng->gu_style = -1;
    }
    for (auto *a : { "seq", "name", "program", "uiScale", "groove", "grooveStyle" }) xml->removeAttribute(a);
    auto mlState = juce::ValueTree::fromXml(*xml);
    midiLearn.load(mlState, *this);
    apvts.replaceState(mlState);
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new BaProcessor(); }
