/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The panel as a picture (README, homepage, checking the look without a DAW):
 *   ba_render out.png [patch] [scale] [lit]     lit 1: the pattern running, some steps chosen, the groove on */
#include "../src/PluginEditor.h"
#include <iostream>

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String out = argc > 1 ? argv[1] : "panel.png";
    int prog = argc > 2 ? juce::String(argv[2]).getIntValue() : 0;
    float scale = argc > 3 ? juce::String(argv[3]).getFloatValue() : 1.0f;
    bool lit = argc > 4 && juce::String(argv[4]).getIntValue() != 0;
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
