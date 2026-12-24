/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* BA-55's panel: the bassline as it stands on the desk - a matte black anodised case, its print in off-white, glossy
 * black seven-lobed knobs on their printed scales, two chrome toggles (WAVE, LP/BP), a red 14-segment display, the
 * SHIFT / transport / BAR / OCT buttons and 16 silicone step buttons lit from inside. Under it the EXTRA strip holds
 * what the FM-1 mod adds and the hardware hides: the patch (display, < > SAVE LOAD), the LFO / glide / shuffle /
 * volume, the GROOVE (kick, drums, pump) and the FX (filterbank, reverb). Drawn at 1622 x 1240, scaled to the window. */
#pragma once
#include "PluginProcessor.h"
#include "SectionZoom.h"
#include "SwtdHelp.h"
#include "../common/SwtdGrip.h"
#include "../common/SwtdToggle.h"
#include "TipsText.h"
#include "../common/SwtdPicture.h"

namespace ba_ui {
/* (tools) wait until every picture made in the background is there */
void waitForPictures();

struct Fonts {
    juce::Typeface::Ptr wide, semi, neon;
    static Fonts &get();
    static void release();
    juce::Font print(float h) const;            /* the panel's wide print (Michroma) */
    juce::Font small(float h) const;            /* the EXTRA strip's (Fira Sans SemiBold) */
};
struct UiResources {
    UiResources() = default;
    ~UiResources();
};

class Panel;
class Studio;

/* a control bound to a parameter; a right click opens the host's menu for it (MIDI learn ...) */
class Control : public juce::Component
{
public:
    Control(Panel &p, int param) : panel(p), param(param) {}
    int index() const { return param; }
    float value() const;
    float norm() const;
    void setValue(float v);
    void begin();
    void end();
    bool changed();
protected:
    bool hostMenu(const juce::MouseEvent &e);
    bool menuClick = false;
    Panel &panel;
    int param;
    float drawn = -100.0f;
};

/* the glossy black seven-lobed knob, lit by the lamp (top left); its body turns with its value */
void paintKnob(juce::Graphics &g, juce::Point<float> c, float d, float angle, juce::uint32 variant);
float knobLineAngle(float rot);   /* where the knob's line is drawn for a turn (radians): always within half a step */

class Knob : public Control
{
public:
    Knob(Panel &p, int param, float d, juce::uint32 variant) : Control(p, param), d(d), variant(variant) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    float d;
    juce::uint32 variant;
private:
    float startV = 0;
};

/* SELECT/GATE and BACK/NOTE: endless; turned they step, pushed (a click) they confirm */
class Encoder : public juce::Component
{
public:
    Encoder(float d, juce::uint32 variant) : d(d), variant(variant) {}
    std::function<void(int)> onTurn;
    std::function<void()> onPush;
    std::function<juce::RangedAudioParameter *()> param;   /* (what it turns right now; null: the chosen step's own value) */
    std::function<float()> position;   /* (0..1: where what it sets stands - it turns like the other knobs, end to end) */
    void refresh();
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    float d;
    juce::uint32 variant;
private:
    float angle = 0.0f, wheelRest = 0.0f, shown = -1.0f;
    int lastY = 0;
    bool dragged = false, menuClick = false;
    swtd::Grip grip;
    void turn(int n);
};

/* the chrome toggles: WAVE (three ways) and LP/BP */
class Toggle : public Control
{
public:
    Toggle(Panel &p, int param, int ways, juce::uint32 variant) : Control(p, param), ways(ways), variant(variant) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    /* the switch itself, and the names printed beside it (WAVE: the shapes on the left, LP/BP: on the right) */
    bool hitTest(int x, int y) override
    {
        const int dx = x - getWidth() / 2, dy = y - getHeight() / 2;
        if (std::abs(dy) > 60) return false;
        return std::abs(dx) < 34 || (ways == 3 ? (dx < 0 && dx > -86) : (dx > 0 && dx < 86));
    }
private:
    juce::SharedResourcePointer<swtd::ToggleSheet> sheet;
    int ways;
    juce::uint32 variant;
    int position() const;                        /* 0 up .. ways-1 down */
    void setPosition(int pos);
};

/* a silicone button lit from inside: the step buttons (in their printed frames) and the small round ones */
class Pad : public juce::Component
{
public:
    Pad(float capD, juce::uint32 variant) : capD(capD), variant(variant) {}
    std::function<void(const juce::MouseEvent &)> onPress;
    std::function<float()> lit;                 /* 0 .. 1 */
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    float shown = -1.0f;
    float capD;
    juce::uint32 variant;
private:
    bool down = false;
};

class Led : public juce::Component
{
public:
    explicit Led(juce::Colour c) : col(c) {}
    std::function<float()> level;
    void paint(juce::Graphics &) override;
    float shown = -1.0f;
    juce::Colour col;
};

/* the red 14-segment display: three characters behind smoked glass */
class Seg14 : public juce::Component
{
public:
    void paint(juce::Graphics &) override;
    juce::String text;
};

/* the EXTRA strip's dot-matrix display: two lines of 20 characters */
class DotDisplay : public juce::Component
{
public:
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override { if (onClick) onClick(); }
    juce::String line1, line2;
    std::function<void()> onClick;
};

struct Box { juce::String name; juce::Rectangle<float> area, tab; };
struct Print { juce::String text; juce::Rectangle<float> r; float h; bool strip; };
struct Scale { juce::Point<float> c; float r; bool mini; int ticks = 11; };   /* ticks: one per position of a list knob */
/* what the static picture is made of (a copy: it is made in the background) */
struct BgData {
    std::vector<Print> prints;
    std::vector<Scale> scales;
    std::vector<Box> boxes;
    std::vector<juce::Rectangle<float>> parts;     /* (where the parts sit: no dust on them) */
    juce::Image tag;
};

class Panel : public juce::Component, private juce::Timer
{
public:
    explicit Panel(BaProcessor &p);
    ~Panel() override;
    void paint(juce::Graphics &) override;
    void touched(int index);
    void message(const juce::String &dots, const juce::String &seg = {});
    void refresh() { timerCallback(); }
    std::vector<szoom::Section> zoomSections() const;
    swtd::ParamWatch watch;
    BaProcessor &proc;
    static constexpr int W = 1622, H = 1240, HW_H = 950;

    /* the sequencer's panel state (DB-01 style: SHIFT + a step button picks a function) */
    enum Mode { NORMAL, ACC, SLIDE, MOD, PENV, LAST, PLAYMODE, TRANSP, SCALE, ARP, LFO, RND, CLEAR, COPY, PASTE, BANK, PATTERN };
    Mode mode = NORMAL;
    Encoder *enc[2] = { nullptr, nullptr };
    float encPosition(int k);
    int encParam(int k);
    int transp = 0;                      /* TRANSP: semitones moved since the mode was picked */
    bool shift = false, rec = false;
    int page = 0, selected = -1;                 /* the bar shown (0..3), the step chosen (0..63) */
    juce::uint32 blink = 0;

    /* (for the tests and the pictures) */
    void showStudio(bool on);                     /* the STUDIO view over the panel, or the panel again */
    Studio *getStudio() { return studio.get(); }
    void pressStep(int i, bool right = false);
    void pressShift();
    void turnSelect(int n);
    void turnBack(int n);

private:
    void timerCallback() override;
    void build();
    static void paintBackground(juce::Graphics &g, const BgData &D);
    void startBackground();
    int seenGeneration = -1, pictureTicks = 0;
    bool seenBackground = false;
    Knob *knob(int param, juce::Point<float> c, float d, const juce::String &label, float ring);
    Pad *pad(juce::Point<float> c, float d, float margin);
    void setMode(Mode m);
    float stepLed(int i) const;
    juce::String segText();
    void updateDisplays();
    void midiRecord();
    void editSel(std::function<void(ba_step &)> f);
    juce::String noteName(int n) const;

    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Control *> controls;
    std::vector<Pad *> pads;
    std::vector<Led *> leds;
    std::vector<Box> boxes;
    std::vector<Print> prints;
    std::vector<Scale> scales;
    Seg14 seg;
    DotDisplay dots;
    juce::String msgDots, msgSeg;
    juce::uint32 msgAt = 0, touchedAt = 0;
    int lastTouched = -1;
    juce::uint32 midiSeen = 0;
    std::array<ba_step, 16> clip{};
    bool clipFull = false;
    juce::Image tag;
    std::unique_ptr<Studio> studio;
};

} // namespace ba_ui

class BaEditor : public juce::AudioProcessorEditor
{
public:
    explicit BaEditor(BaProcessor &);
    ~BaEditor() override;
    void resized() override;
    void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xff08080a)); }
    ba_ui::Panel &getPanel() { return panel; }
private:
    BaProcessor &proc;
    juce::SharedResourcePointer<ba_ui::UiResources> resources;
    ba_ui::Panel panel;
    szoom::Driver zoom{ *this, panel, (float)ba_ui::Panel::W, (float)ba_ui::Panel::H, juce::Colour(0xffff3b2e), juce::Colour(0xffe9e6e0) };
    bool ready = false;
    swtd::Tips tips { this, "ba-55-vst", kTips };
    swtd::ValueEntry values { this, tips };
    swtd::HelpButton help { "ba-55-vst" };
    swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BaEditor)
};
