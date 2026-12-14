/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The panel as a picture (README, homepage, checking the look without a DAW):
 *   ba_render out.png [patch] [scale] [lit]     lit 1: the pattern running, some steps chosen, the groove on */
#include "../src/PluginEditor.h"
#include <iostream>
#include <cstdlib>

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String out = argc > 1 ? argv[1] : "panel.png";
    int prog = argc > 2 ? juce::String(argv[2]).getIntValue() : 0;
    float scale = argc > 3 ? juce::String(argv[3]).getFloatValue() : 1.0f;
    bool lit = argc > 4 && juce::String(argv[4]).getIntValue() != 0;
    if (out.endsWithIgnoreCase(".wav")) {             /* ba_render demo.wav [patch] [seconds] [groove style]: the sound */
        BaProcessor proc;
        proc.setCurrentProgram(prog);
        if (argc > 4) { proc.setValue(ba::G_ON, 1.0f); proc.setValue(ba::G_STYLE, juce::String(argv[4]).getFloatValue());
                      if (auto *d = std::getenv("BA_DRUMS")) proc.setValue(ba::G_DRUMS, (float)std::atof(d)); }
    if (auto *s = std::getenv("BA_SET")) {   /* (BA_SET="param=value,...": any knob) */
        for (auto &kv : juce::StringArray::fromTokens(s, ",", "")) proc.setValue(kv.upToFirstOccurrenceOf("=", false, false).getIntValue(), kv.fromFirstOccurrenceOf("=", false, false).getFloatValue());
    }   /* (BA_DRUMS=0: the drums silent) */
        proc.prepareToPlay(44100.0, 512);
        proc.play();
        const int blocks = (int)(scale * 44100.0f / 512.0f);
        juce::AudioBuffer<float> all(2, blocks * 512), buf(2, 512);
        juce::MidiBuffer midi;
        for (int b = 0; b < blocks; ++b) { buf.clear(); proc.processBlock(buf, midi); for (int c = 0; c < 2; ++c) all.copyFrom(c, b * 512, buf, c, 0, 512); }
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(new juce::FileOutputStream(f), 44100.0, 2, 16, {}, 0));
        if (w) w->writeFromAudioSampleBuffer(all, 0, all.getNumSamples());
        std::cout << "wrote " << out << "\n";
        return 0;
    }
    {
        BaProcessor proc;
        proc.setCurrentProgram(prog);
        if (lit) {
            proc.setValue(ba::G_ON, 1.0f);
            proc.prepareToPlay(44100.0, 512);
            proc.play();
            juce::AudioBuffer<float> buf(2, 512);
            juce::MidiBuffer midi;
            for (int i = 0; i < 40; ++i) { buf.clear(); proc.processBlock(buf, midi); }
        }
        BaEditor ed(proc);
        auto &panel = ed.getPanel();
        panel.setTransform({});
        if (lit) panel.pressStep(5, true);
        panel.refresh();
        for (int pass = 0; pass < 3; ++pass) {      /* the pictures come from the background: ask, wait, again */
            panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
            ba_ui::waitForPictures();
        }
        auto img = panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat png;
        if (!png.writeImageToStream(img, os)) { std::cerr << "could not write " << out << "\n"; return 1; }
        std::cout << "wrote " << out << " (" << img.getWidth() << " x " << img.getHeight() << ")\n";
    }
    return 0;
}
