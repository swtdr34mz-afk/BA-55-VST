/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
#include "PluginEditor.h"
#include "SwtdGesture.h"
#include "SwtdMidiLearn.h"
#include "Studio.h"
#include "BinaryData.h"
#include "WindowSize.h"
#include "Art.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <atomic>
#include "Toggle.h"

using namespace ba_ui;
using juce::Colour;
using P2 = juce::Point<float>;

namespace {
constexpr float PI = 3.14159265f;
constexpr float ART = 2.0f;                       /* the background's pixels per unit */
constexpr float SWEEP = 145.0f * PI / 180.0f;     /* a knob turns +-145 degrees from straight up */
/* the colours: a matte black case with a hint of blue in it, warm off-white print, everything that lights up red */
const Colour FACE(0xff141619), STRIP(0xff191b1f), INK(0xffe9e6df), LIT(0xff19e3ff), AMBER(0xff19e3ff);
const Colour SEG_ON(0xff7ef3ff), SEG_OFF(0x2419d8ff), DOT_OFF(0xff06232a);

/* the layout is measured on the hardware's photo seen from above (the face from x 125 to 2385, y 85 to 1400) and scaled
   onto the panel: 0.7 units a pixel, the face at x 20, y 14 */
constexpr float S = 0.7f;
inline float PX(float x) { return 20.0f + (x - 125.0f) * S; }
inline float PY(float y) { return 14.0f + (y - 85.0f) * S; }
inline P2 PP(float x, float y) { return { PX(x), PY(y) }; }
constexpr float FACE_X = 20.0f, FACE_Y = 14.0f, FACE_W = 1582.0f, FACE_H = 920.5f;
constexpr float EY = (float)Panel::HW_H;           /* the EXTRA strip's top */
inline float stepX(int i) { return PX(230.0f + (float)i * (2282.0f - 230.0f) / 15.0f); }
const float STEP_Y = PY(1172.0f), SMALL_Y = PY(1035.0f);

inline juce::uint32 hashU(juce::uint32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
inline float hashF(juce::uint32 x) { return (float)(hashU(x) & 0xffffff) / 16777216.0f; }

/* ---- the 14-segment characters: a top, b c right, d bottom, e f left, g G middle halves, h i j upper diagonals and
   middle, k l m lower ---- */
struct Seg { char c; const char *s; };
const Seg SEGS[] = {
    { '0', "abcdefjk" }, { '1', "bcj" }, { '2', "abdegG" }, { '3', "abcdG" }, { '4', "bcfgG" }, { '5', "acdfgG" },
    { '6', "acdefgG" }, { '7', "abc" }, { '8', "abcdefgG" }, { '9', "abcdfgG" }, { 'A', "abcefgG" }, { 'B', "abcdGil" },
    { 'C', "adef" }, { 'D', "abcdil" }, { 'E', "adefg" }, { 'F', "aefg" }, { 'G', "acdefG" }, { 'H', "bcefgG" },
    { 'I', "adil" }, { 'J', "bcde" }, { 'K', "efgjm" }, { 'L', "def" }, { 'M', "bcefhj" }, { 'N', "bcefhm" },
    { 'O', "abcdef" }, { 'P', "abefgG" }, { 'Q', "abcdefm" }, { 'R', "abefgGm" }, { 'S', "acdfgG" }, { 'T', "ail" },
    { 'U', "bcdef" }, { 'V', "efkj" }, { 'W', "bcefkm" }, { 'X', "hjkm" }, { 'Y', "hjl" }, { 'Z', "adjk" },
    { '-', "gG" }, { '#', "bcgGil" }, { '+', "gGil" }, { '_', "d" }, { '\'', "i" }, { '/', "jk" }, { '*', "gGhijklm" },
};
const char *segsOf(char c)
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    for (auto &s : SEGS) if (s.c == c) return s.s;
    return "";
}

/* ---- the dot matrix (5 x 7) ---- */
struct Glyph { char c; juce::uint8 rows[7]; };
const Glyph GLYPHS[] = {
    { '0', { 14, 17, 19, 21, 25, 17, 14 } }, { '1', { 4, 12, 4, 4, 4, 4, 14 } }, { '2', { 14, 17, 1, 2, 4, 8, 31 } },
    { '3', { 31, 2, 4, 2, 1, 17, 14 } }, { '4', { 2, 6, 10, 18, 31, 2, 2 } }, { '5', { 31, 16, 30, 1, 1, 17, 14 } },
    { '6', { 6, 8, 16, 30, 17, 17, 14 } }, { '7', { 31, 1, 2, 4, 8, 8, 8 } }, { '8', { 14, 17, 17, 14, 17, 17, 14 } },
    { '9', { 14, 17, 17, 15, 1, 2, 12 } }, { 'A', { 14, 17, 17, 31, 17, 17, 17 } }, { 'B', { 30, 17, 17, 30, 17, 17, 30 } },
    { 'C', { 14, 17, 16, 16, 16, 17, 14 } }, { 'D', { 28, 18, 17, 17, 17, 18, 28 } }, { 'E', { 31, 16, 16, 30, 16, 16, 31 } },
    { 'F', { 31, 16, 16, 30, 16, 16, 16 } }, { 'G', { 14, 17, 16, 23, 17, 17, 15 } }, { 'H', { 17, 17, 17, 31, 17, 17, 17 } },
    { 'I', { 14, 4, 4, 4, 4, 4, 14 } }, { 'J', { 7, 2, 2, 2, 2, 18, 12 } }, { 'K', { 17, 18, 20, 24, 20, 18, 17 } },
    { 'L', { 16, 16, 16, 16, 16, 16, 31 } }, { 'M', { 17, 27, 21, 21, 17, 17, 17 } }, { 'N', { 17, 17, 25, 21, 19, 17, 17 } },
    { 'O', { 14, 17, 17, 17, 17, 17, 14 } }, { 'P', { 30, 17, 17, 30, 16, 16, 16 } }, { 'Q', { 14, 17, 17, 17, 21, 18, 13 } },
    { 'R', { 30, 17, 17, 30, 20, 18, 17 } }, { 'S', { 15, 16, 16, 14, 1, 1, 30 } }, { 'T', { 31, 4, 4, 4, 4, 4, 4 } },
    { 'U', { 17, 17, 17, 17, 17, 17, 14 } }, { 'V', { 17, 17, 17, 17, 17, 10, 4 } }, { 'W', { 17, 17, 17, 21, 21, 21, 10 } },
    { 'X', { 17, 17, 10, 4, 10, 17, 17 } }, { 'Y', { 17, 17, 17, 10, 4, 4, 4 } }, { 'Z', { 31, 1, 2, 4, 8, 16, 31 } },
    { '-', { 0, 0, 0, 31, 0, 0, 0 } }, { '.', { 0, 0, 0, 0, 0, 12, 12 } }, { ':', { 0, 12, 12, 0, 12, 12, 0 } },
    { '/', { 0, 1, 2, 4, 8, 16, 0 } }, { '%', { 24, 25, 2, 4, 8, 19, 3 } }, { '+', { 0, 4, 4, 31, 4, 4, 0 } },
    { '#', { 10, 10, 31, 10, 31, 10, 10 } }, { '>', { 8, 4, 2, 1, 2, 4, 8 } }, { '<', { 2, 4, 8, 16, 8, 4, 2 } },
    { '!', { 4, 4, 4, 4, 4, 0, 4 } }, { '?', { 14, 17, 1, 2, 4, 0, 4 } }, { '\'', { 12, 4, 8, 0, 0, 0, 0 } },
    { '(', { 2, 4, 8, 8, 8, 4, 2 } }, { ')', { 8, 4, 2, 2, 2, 4, 8 } }, { '*', { 0, 4, 21, 14, 21, 4, 0 } },
    { '=', { 0, 0, 31, 0, 31, 0, 0 } }, { '_', { 0, 0, 0, 0, 0, 0, 31 } }, { '&', { 12, 18, 20, 8, 21, 18, 13 } },
};
const juce::uint8 *glyph(char c)
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    for (auto &g : GLYPHS) if (g.c == c) return g.rows;
    return nullptr;
}

const char *const STEP_FN[16] = { "ACC", "SLIDE", "MOD", "PITCH ENV", "LAST STEP", "PLAY MODE", "TRANSP", "SCALE",
                                  "ARPEGG", "LFO", "RND PATT", "CLEAR", "COPY", "PASTE", "BANK", "PATTERN" };
const char *const STEP_SEG[16] = { "ACC", "SLD", "MOD", "PE", "LST", "PLM", "TRN", "SCL", "ARP", "LFO", "RND", "CLR",
                                   "CPY", "PST", "BNK", "PAT" };
} // namespace

/* ------------------------------------------------------------------------------------------ fonts --- */
static Fonts *fonts = nullptr;
Fonts &Fonts::get()
{
    if (fonts == nullptr) {
        fonts = new Fonts();
        fonts->wide = juce::Typeface::createSystemTypefaceFor(BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
        fonts->semi = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        fonts->neon = juce::Typeface::createSystemTypefaceFor(BinaryData::MonotonRegular_ttf, BinaryData::MonotonRegular_ttfSize);
    }
    return *fonts;
}
void Fonts::release() { delete fonts; fonts = nullptr; }
juce::Font Fonts::print(float h) const { return juce::Font(juce::FontOptions(wide).withHeight(h)); }
juce::Font Fonts::small(float h) const { return juce::Font(juce::FontOptions(semi).withHeight(h)); }
static void releaseBackground();
static void releasePictures();
namespace { void releasePool(); }
UiResources::~UiResources() { releasePool(); Fonts::release(); fb_art::releaseCaches(); releaseBackground(); releasePictures(); }

/* ---------------------------------------------------------------------------------------- control --- */
float Control::value() const { return panel.proc.value(param); }
float Control::norm() const { return (value() - ba::minOf(param)) / juce::jmax(1.0f, ba::maxOf(param) - ba::minOf(param)); }
void Control::setValue(float v)
{
    auto *p = panel.proc.param(param);
    p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(ba::minOf(param), ba::maxOf(param), v)));
    panel.touched(param);
}
bool Control::hostMenu(const juce::MouseEvent &e)
{
    menuClick = e.mods.isPopupMenu();
    if (!menuClick) return false;
    swtd::MidiLearn::showMenuFor(*this, panel.proc.param(param));   /* MIDI Learn / Forget MIDI, then the host's menu */
    return true;
}
void Control::begin() { swtd::gestureBegin(panel.proc.param(param)); panel.touched(param); }
void Control::end() { swtd::gestureEnd(panel.proc.param(param)); }
bool Control::changed()
{
    float v = value();
    if (v == drawn) return false;
    drawn = v;
    return true;
}

/* -------------------------------------------------------------------------------------- the knob --- */
/* The glossy black seven-lobed knob, traced from above: a heightfield (the skirt, the lobed body tapering to its flat,
   slightly domed top, the fillet between), its normal at every pixel, glossy black plastic (a little diffuse, the room
   in its gloss by Fresnel: the steep sides mirror the room brightly, the flat top only the soft box), the lamp upper
   right as a sharp highlight, its soft shadow on the panel down and to the left. Four samples a pixel. The shape
   repeats every seventh of a turn, so a few dozen pictures per size serve every angle; each knob's own wear (polish,
   dust, the line's paint) is drawn on top. */
namespace {
struct V3 { float x, y, z; };
inline V3 nrm(V3 v) { float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); return l > 0 ? V3{ v.x / l, v.y / l, v.z / l } : V3{ 0, 0, 1 }; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float sstep(float a, float b, float x) { float t = juce::jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
const V3 LAMP = nrm({ 0.62f, -0.5f, 0.75f });          /* the lamp, upper right (as the toggles see it) */
const V3 VIEW = nrm({ 0.0f, 0.35f, 1.0f });            /* the eye: above, a little in front (as in a photo) */
constexpr float TILT = 0.35f;                           /* a height z shows this much higher on the screen */

/* the studio the gloss mirrors (sharp edges: gloss shows them as they are): a big window upper right behind the lamp
   with its cross bar, a soft box overhead, a pale wall to the left, the dark desk below */
float room(V3 r)
{
    if (r.z < 0.0f) return 0.025f + 0.05f * (1.0f + r.z);
    const float az = std::atan2(r.y, r.x), el = std::asin(juce::jlimit(-1.0f, 1.0f, r.z));
    float v = 0.05f + 0.08f * (1.0f - r.z);
    auto band = [](float x, float lo, float hi, float w) { return sstep(lo - w, lo + w, x) * (1.0f - sstep(hi - w, hi + w, x)); };
    float da = std::remainder(az - (-0.8f), 6.2831853f);
    float win = band(da, -0.6f, 0.6f, 0.012f) * band(el, 0.08f, 1.05f, 0.012f);
    float bar = band(da, -0.03f, 0.03f, 0.006f) + band(el, 0.55f, 0.6f, 0.006f);
    v += 4.5f * win * (1.0f - juce::jmin(1.0f, bar)) * (0.75f + 0.25f * sstep(0.1f, 1.0f, el));
    v += 3.2f * band(r.x, -0.3f, 0.12f, 0.01f) * band(r.y, -0.62f, -0.12f, 0.01f) * sstep(0.6f, 0.62f, r.z);   /* the soft box */
    float dw = std::remainder(az - 2.9f, 6.2831853f);                                             /* a second window, left */
    v += 2.2f * band(dw, -0.35f, 0.35f, 0.012f) * band(el, 0.12f, 0.6f, 0.012f);
    float dl = std::remainder(az - 2.5f, 6.2831853f);
    v += 0.22f * band(dl, -0.8f, 0.8f, 0.15f) * band(el, 0.0f, 0.6f, 0.1f);
    v += 7.0f * sstep(0.985f, 0.995f, dot(r, LAMP));
    return v;
}

/* the knob: a glossy conical skirt, the seven-lobed cap on it (short, nearly upright sides, a flat top with a small
   rounded edge). Heights in units, R the lobes' tips. */
struct KnobShape {
    float R, Rs, rot;
    float lobe(float phi) const                         /* (from a table: the picture is made fast) */
    {
        static const std::vector<float> T = [] {
            std::vector<float> t(4096);
            for (int i = 0; i < 4096; ++i) {
                float c = 0.5f + 0.5f * std::cos(7.0f * (float)i / 4096.0f * 6.2831853f);
                t[(size_t)i] = 0.79f + 0.21f * std::pow(c, 1.5f);
            }
            return t;
        }();
        int i = (int)((phi - rot) * (4096.0f / 6.2831853f)) & 4095;
        return T[(size_t)i];
    }
    float zSkirtTop() const { return 0.22f * R; }
    float zTop() const { return 0.47f * R; }
    float height(float x, float y, int &mat) const
    {
        const float r = std::sqrt(x * x + y * y), phi = std::atan2(x, -y);
        float z = -1.0f;
        mat = 0;
        const float fe = 0.06f * R;
        if (r < Rs) {                                         /* the skirt: a low cone, its edge rounded */
            float zc = 0.22f * R - 0.17f * R * sstep(0.8f * R, Rs - fe, r);
            if (r > Rs - fe) zc *= std::sqrt(juce::jmax(0.0f, 1.0f - std::pow((r - (Rs - fe)) / fe, 2.0f)));
            z = zc;
            mat = 1;
        }
        const float rho = R * lobe(phi), top = 0.97f * rho, zt = zTop(), zs = zSkirtTop(), f = 0.09f * R;
        if (r < rho) {
            float zb;
            auto dome = [&](float rr) { float q = rr / (0.9f * R); return 0.07f * R * (1.0f - q * q); };
            const float zEdge = zt + dome(top - f);              /* (the top's height where its rounded edge begins) */
            if (r <= top - f) zb = zt + dome(r);
            else if (r <= top) {                          /* the rounded top edge */
                float u = (r - (top - f)) / f;
                zb = zEdge - f * (1.0f - std::sqrt(juce::jmax(0.0f, 1.0f - u * u)));
            } else zb = zs + (zEdge - f - zs) * (rho - r) / (rho - top);
            if (zb > z) { z = zb; mat = 2; }
        }
        return z;
    }
};

/* the picture: one sample a pixel - the height seen at each pixel (the eye's ray found in a few steps, the knob being
   low and seen nearly from above), the slope from the neighbours' heights, the edge smoothed by its distance */
juce::Image renderKnob(float d, float rot, float px)
{
    const float S = d * 1.32f + 18.0f;                    /* (the component's size: the picture fills it) */
    const int N = juce::jmax(8, (int)std::ceil(S * px));
    juce::Image img(juce::Image::ARGB, N, N, true, juce::SoftwareImageType());
    KnobShape k{ d * 0.5f, d * 0.59f, rot };
    const float R = k.R, c = (float)N / px * 0.5f, step = 1.0f / px;
    std::vector<float> H((size_t)(N * N), -1.0f);
    std::vector<unsigned char> M((size_t)(N * N), 0);
    for (int py = 0; py < N; ++py)
        for (int pxl = 0; pxl < N; ++pxl) {
            const float X = ((float)pxl + 0.5f) * step - c, Y = ((float)py + 0.5f) * step - c;
            if (X * X + (Y + 0.1f * R) * (Y + 0.1f * R) > k.Rs * k.Rs * 1.06f) continue;   /* (nothing there) */
            int m;
            float z = k.height(X, Y, m);
            for (int it = 0; it < 3 && m != 0; ++it) {    /* the eye's ray: a point z high shows TILT z higher */
                int m2;
                float z2 = k.height(X, Y + TILT * z, m2);
                if (m2 == 0) break;
                z = z2; m = m2;
            }
            H[(size_t)(py * N + pxl)] = m ? z : -1.0f;
            M[(size_t)(py * N + pxl)] = (unsigned char)m;
        }
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    for (int py = 0; py < N; ++py)
        for (int pxl = 0; pxl < N; ++pxl) {
            const float X = ((float)pxl + 0.5f) * step - c, Y = ((float)py + 0.5f) * step - c;
            /* the shadow on the panel, down and to the left */
            float qx = X + 0.14f * R, qy = Y - 0.1f * R;
            float dd = std::sqrt(qx * qx + qy * qy) - k.Rs * 0.98f;
            float edge = c - juce::jmax(std::abs(X), std::abs(Y));
            float sh = 0.7f * std::exp(-juce::jmax(0.0f, dd) / (0.12f * R)) * sstep(0.0f, 7.0f, edge);
            const size_t i = (size_t)(py * N + pxl);
            const int m = M[i];
            if (m == 0) {
                if (sh > 0.004f) bd.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(0, 0, 0, sh));
                continue;
            }
            auto at = [&](int x, int y) {
                x = juce::jlimit(0, N - 1, x); y = juce::jlimit(0, N - 1, y);
                float h = H[(size_t)(y * N + x)];
                return h < 0.0f ? H[i] : h;
            };
            float gx = (at(pxl + 1, py) - at(pxl - 1, py)) / (2.0f * step);
            float gs = (at(pxl, py + 1) - at(pxl, py - 1)) / (2.0f * step);
            float gy = gs / juce::jmax(0.2f, 1.0f + TILT * gs);   /* (the slope along the panel, not the screen) */
            gx = juce::jlimit(-12.0f, 12.0f, gx); gy = juce::jlimit(-12.0f, 12.0f, gy);
            V3 n = nrm({ -gx, -gy, 1.0f });
            float nv = juce::jmax(0.0f, dot(n, VIEW));
            V3 rr{ 2.0f * nv * n.x - VIEW.x, 2.0f * nv * n.y - VIEW.y, 2.0f * nv * n.z - VIEW.z };
            float F = 0.045f + 0.955f * std::pow(1.0f - nv, 5.0f);
            float diff = juce::jmax(0.0f, dot(n, LAMP));
            const float wy = Y + TILT * H[i];
            float ao = m == 1 ? 0.35f + 0.65f * sstep(0.0f, 0.12f * R, std::sqrt(X * X + wy * wy) - R * 0.8f) : 1.0f;
            float v = (0.008f + 0.025f * diff + (m == 1 ? 0.85f : 1.0f) * F * room(rr)) * ao;
            auto tone = [](float x) { return juce::jlimit(0.0f, 1.0f, x / (1.0f + 0.6f * x) * 1.3f); };
            /* the outline against the panel: smoothed by its distance (the skirt's circle, seen TILT higher) */
            const float ys = Y + TILT * 0.05f * R;
            float a = juce::jlimit(0.0f, 1.0f, (k.Rs - std::sqrt(X * X + ys * ys)) * px + 0.5f);
            float alpha = a + (1.0f - a) * sh, wr = a / juce::jmax(1e-4f, alpha);
            bd.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(tone(v * 0.97f) * wr, tone(v * 0.98f) * wr, tone(v * 1.02f) * wr, alpha));
        }
    return img;
}

std::map<juce::String, juce::Image> &pictureCache() { static std::map<juce::String, juce::Image> m; return m; }

/* the pictures made in the background (two threads, shared by every window), and a count the panel watches to show
   them when they are there */
static juce::ThreadPool *pool = nullptr;      /* (made with the first window, ended with the last: no threads in statics) */
static juce::ThreadPool &picturePool() { if (pool == nullptr) pool = new juce::ThreadPool(2); return *pool; }
static juce::CriticalSection &toggleLock() { static juce::CriticalSection c; return c; }
static std::set<juce::String> &togglesQueued() { static std::set<juce::String> s; return s; }
void releasePool()
{
    if (pool != nullptr) { pool->removeAllJobs(true, 10000); delete pool; pool = nullptr; }
    /* (jobs not run yet are gone with the pool: the toggles queue theirs again with the next window - they vanished
       for good after the window was closed and opened quickly, e.g. on minimising the DAW) */
    const juce::ScopedLock sl(toggleLock());
    togglesQueued().clear();
}
static juce::Image *backgroundCache = nullptr;
static std::atomic<bool> backgroundReady{ false }, backgroundStarted{ false };
static std::atomic<int> &pictureGeneration() { static std::atomic<int> g{ 0 }; return g; }

/* the knobs' pictures: made in the background (all 36 angles of a size, two threads), shared by every window; until
   an angle is there, the nearest one made stands in (the first of a size is made at once) */
struct KnobPictures {
    juce::CriticalSection lock;
    std::map<juce::String, juce::Image> made;
    std::set<juce::String> sizesQueued;
    static KnobPictures *&get() { static KnobPictures *k = nullptr; return k; }
    static KnobPictures &instance() { auto *&k = get(); if (k == nullptr) k = new KnobPictures(); return *k; }
    static void release() { auto *&k = get(); if (k) { delete k; k = nullptr; } }
    static juce::String key(float d, float px, int q) { return juce::String(d, 1) + "/" + juce::String(px, 2) + "/" + juce::String(q); }
};
/* Windows draws on the graphics card (Direct2D, JUCE 8): a picture kept in plain memory was copied up to the card
   at every repaint - the whole case behind every blinking LED and every knob turned (high GPU load, the sound
   stuttered at small buffers). Each picture goes up once, on the message thread, and stays there. */
static juce::Image onCard(const juce::Image &im)
{
#if JUCE_WINDOWS
    if (im.isValid() && juce::MessageManager::existsAndIsCurrentThread()
        && dynamic_cast<juce::SoftwareImageType *>(im.getPixelData()->createType().get()) != nullptr)
        return juce::NativeImageType().convert(im);
#endif
    return im;
}

constexpr int KNOB_STEPS = 36;
juce::Image knobPicture(float d, float px, int q)
{
    auto &K = KnobPictures::instance();
    const float period = 2.0f * PI / 7.0f;
    juce::Image found;
    bool queue = false;
    {
        const juce::ScopedLock sl(K.lock);
        auto it = K.made.find(KnobPictures::key(d, px, q));
        if (it != K.made.end()) return it->second = onCard(it->second);
        for (int o = 1; o <= KNOB_STEPS / 2 && !found.isValid(); ++o)
            for (int sgn : { -1, 1 }) {
                auto j = K.made.find(KnobPictures::key(d, px, ((q + sgn * o) % KNOB_STEPS + KNOB_STEPS) % KNOB_STEPS));
                if (j != K.made.end()) { found = j->second; break; }
            }
        const juce::String sizeKey = juce::String(d, 1) + "/" + juce::String(px, 2);
        if (!K.sizesQueued.count(sizeKey)) { K.sizesQueued.insert(sizeKey); queue = true; }
    }
    if (!found.isValid()) {                               /* (the first of its size: made now) */
        found = renderKnob(d, (float)q * period / (float)KNOB_STEPS, px);
        const juce::ScopedLock sl(K.lock);
        K.made[KnobPictures::key(d, px, q)] = found;
    }
    if (queue)
        for (int a = 0; a < KNOB_STEPS; ++a)
            picturePool().addJob([d, px, a, period] {
                auto &KK = KnobPictures::instance();
                {
                    const juce::ScopedLock sl(KK.lock);
                    if (KK.made.count(KnobPictures::key(d, px, a))) return;
                }
                auto im = renderKnob(d, (float)a * period / (float)KNOB_STEPS, px);
                const juce::ScopedLock sl(KK.lock);
                KK.made[KnobPictures::key(d, px, a)] = im;
                pictureGeneration().fetch_add(1);
            });
    return found;
}

/* the pictures' pixels a unit */
float pixelsPerUnit(juce::Graphics &g)
{
    /* (three sizes only: 1.5, 2 or 3 pixels a unit - resizing seldom makes new pictures) */
    float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    return s > 2.05f ? 3.0f : s > 1.45f ? 2.0f : 1.5f;
}
} // namespace

float ba_ui::knobLineAngle(float rot)
{
    const float period = 2.0f * PI / 7.0f;
    const int STEPS = 36;
    float m = std::fmod(rot, period);
    if (m < 0) m += period;
    const int qi = juce::roundToInt(m / period * STEPS);
    return rot - m + (float)qi * period / (float)STEPS;
}
void ba_ui::paintKnob(juce::Graphics &g, P2 c, float d, float angle, juce::uint32 v)
{
    const float R = d * 0.5f;
    const float rot = angle + (hashF(v * 3u + 1u) - 0.5f) * 0.05f;
    const float period = 2.0f * PI / 7.0f;
    const int STEPS = 36;
    float m = std::fmod(rot, period);
    if (m < 0) m += period;
    const int qi = juce::roundToInt(m / period * STEPS);     /* (0..STEPS: at the top end it is the next lobe's 0) */
    const int q = qi % STEPS;
    const float qrot = (float)qi * period / (float)STEPS;    /* (qi, not q: with q the line jumped a seventh of a turn back
                                                                just below every lobe's end - a knob turned by MIDI landed
                                                                there now and then and twitched backwards) */
    const float px = pixelsPerUnit(g);
    const juce::Image pic = knobPicture(d, px, q);
    const float S = d * 1.32f + 18.0f;
    g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
    g.drawImage(pic, juce::Rectangle<float>(c.x - S * 0.5f, c.y - S * 0.5f, S, S));
    /* the line lies on the flat top (0.47 R up: seen that much higher); the dot on the skirt below it */
    const float ar = rot - m + qrot;                          /* (= knobLineAngle(rot)) */                          /* (the picture's own angle: the line sits on its lobe) */
    const float sx = std::sin(ar), sy = -std::cos(ar);
    const float lift = TILT * 0.52f * R, liftS = TILT * 0.12f * R;
    float wear = hashF(v + 5u);
    Colour paint = Colour(0xfff3f2ee).interpolatedWith(Colour(0xffd8d2c6), wear * 0.5f);
    const float w = R * 0.085f;
    juce::Path ptr;
    ptr.startNewSubPath(c.x + sx * R * 0.12f, c.y + sy * R * 0.12f - lift);
    ptr.lineTo(c.x + sx * R * 0.74f, c.y + sy * R * 0.74f - lift);
    g.setColour(Colour(0x50000000));
    g.strokePath(ptr, juce::PathStrokeType(w + 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation(0.4f, 0.8f));
    g.setColour(paint);
    g.strokePath(ptr, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    /* the dot on the skirt: a short white bar where the skirt meets the panel's scale */
    juce::Path dot;
    dot.startNewSubPath(c.x + sx * R * 1.0f, c.y + sy * R * 1.0f - liftS);
    dot.lineTo(c.x + sx * R * 1.11f, c.y + sy * R * 1.11f - liftS * 0.7f);
    g.setColour(paint.withAlpha(0.92f));
    g.strokePath(dot, juce::PathStrokeType(w * 0.95f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    /* this knob's own: a thumb's smear on the gloss, dust at the foot of the lobes */
    if (hashF(v + 11u) > 0.45f) {
        P2 tc(c.x - R * 0.15f + R * 0.3f * hashF(v + 2u), c.y + R * 0.1f - lift);
        juce::ColourGradient tp(Colour(0x0cffffff), tc.x, tc.y, Colour(0x00ffffff), tc.x + R * 0.28f, tc.y, true);
        g.setGradientFill(tp);
        g.fillEllipse(tc.x - R * 0.28f, tc.y - R * 0.28f, R * 0.56f, R * 0.56f);
    }
    for (int k = 0; k < 7; ++k) {
        if ((hashU(v * 7u + (juce::uint32)k) & 3u) != 0u) continue;
        float va = ar + ((float)k + 0.5f) * period, vr = R * 0.86f;
        g.setColour(Colour(0x40a7a29a));
        g.fillEllipse(c.x + std::sin(va) * vr - 0.6f, c.y - std::cos(va) * vr - liftS - 0.5f, 1.2f, 1.1f);
    }
}

void Knob::paint(juce::Graphics &g)
{
    float a = -SWEEP + 2.0f * SWEEP * norm();
    paintKnob(g, getLocalBounds().toFloat().getCentre(), d, a, variant);
}
void Knob::mouseDown(const juce::MouseEvent &e) { if (hostMenu(e)) return; startV = value(); begin(); }
void Knob::mouseDrag(const juce::MouseEvent &e)
{
    if (menuClick || e.mods.isPopupMenu()) return;
    float range = ba::maxOf(param) - ba::minOf(param);
    float sens = e.mods.isShiftDown() ? 900.0f : 220.0f;
    if (ba::isList(param) || param == ba::G_STYLE || param == ba::G_ON) sens = juce::jmax(60.0f, 30.0f * range);
    setValue(startV - (float)e.getDistanceFromDragStartY() / sens * range);
}
void Knob::mouseUp(const juce::MouseEvent &) { if (!menuClick) end(); menuClick = false; }
void Knob::mouseDoubleClick(const juce::MouseEvent &e)
{
    if (e.mods.isPopupMenu()) return;
    begin(); setValue(ba::defaultOf(param)); end();
}
void Knob::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    float range = ba::maxOf(param) - ba::minOf(param);
    float step = ba::isList(param) || param == ba::G_STYLE ? ((float) swtd::wheelSteps(this, w)) : w.deltaY * 0.05f * range;
    begin(); setValue(value() + step); end();
}

/* -------------------------------------------------------------------------------------- encoders --- */
void Encoder::paint(juce::Graphics &g)
{
    const float a = position ? -SWEEP + 2.0f * SWEEP * (shown = juce::jlimit(0.0f, 1.0f, position())) : angle;
    paintKnob(g, getLocalBounds().toFloat().getCentre(), d, a, variant);
}
void Encoder::refresh()
{
    if (position && std::abs(juce::jlimit(0.0f, 1.0f, position()) - shown) > 0.002f) repaint();
}
void Encoder::turn(int n)
{
    if (n == 0) return;
    if (!position) angle += (float)n * 2.0f * PI / 24.0f;
    if (onTurn) onTurn(n);
    repaint();
}
void Encoder::mouseDown(const juce::MouseEvent &e)
{
    lastY = e.getPosition().y;
    dragged = false;
    menuClick = e.mods.isPopupMenu();
    auto *p = param ? param() : nullptr;
    if (!menuClick) { grip.take(p); return; }          /* (one gesture from the press to the release) */
    if (p != nullptr) swtd::MidiLearn::showMenuFor(*this, p);
}
void Encoder::mouseDrag(const juce::MouseEvent &e)
{
    if (menuClick) return;
    const int px = e.mods.isShiftDown() ? 24 : 10;
    int dy = lastY - e.getPosition().y;
    if (std::abs(dy) >= px) {
        dragged = true;
        turn(dy / px);
        lastY -= (dy / px) * px;
    }
}
void Encoder::mouseUp(const juce::MouseEvent &e)
{
    grip.letGo();
    if (!dragged && !menuClick && !e.mods.isPopupMenu() && onPush) onPush();
    menuClick = false;
}
void Encoder::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    if (auto *p = param ? param() : nullptr) swtd::gestureTouch(this, p);
    wheelRest += w.deltaY * 8.0f;
    int n = (int)wheelRest;
    if (n == 0 && std::abs(w.deltaY) > 0.0f) n = swtd::wheelSteps(this, w), wheelRest = 0.0f;
    else wheelRest -= (float)n;
    turn(n);
}

/* ---------------------------------------------------------------------------------------- toggles --- */
int Toggle::position() const
{
    int i = juce::roundToInt(value());
    /* WAVE: up the square, the middle the saw, down the triangle; LP/BP: up BP, down LP */
    return ways == 3 ? 2 - juce::jlimit(0, 2, i) : (i ? 0 : 1);
}
void Toggle::setPosition(int pos)
{
    begin();
    setValue(ways == 3 ? (float)(2 - pos) : (pos == 0 ? 1.0f : 0.0f));
    end();
    repaint();
}
void Toggle::paint(juce::Graphics &g)
{
    /* SOLARIUM-23A's toggles (the standard): traced chrome, 40 x 54 units, drawn at 4.4; traced in the background (every
       position at once), the one shown until the new position is there */
    const float u = 4.4f, px = pixelsPerUnit(g);
    const int q = juce::jmax(1, (int)std::lround(u * px * 256.0f));
    const int pos = position(), var = (int)(variant % 3u);
    auto &lock = toggleLock();
    auto &queued = togglesQueued();
    auto key = [&](int p) { return "t/" + juce::String(q) + "/" + juce::String(p) + "/" + juce::String(ways) + "/" + juce::String(var); };
    juce::Image pic;
    {
        const juce::ScopedLock sl(lock);
        auto &cache = pictureCache();
        auto it = cache.find(key(pos));
        if (it != cache.end()) pic = it->second = onCard(it->second);
        const juce::String base = key(-1);
        if (!queued.count(base)) {
            queued.insert(base);
            for (int p = 0; p < ways; ++p) {
                const juce::String k = key(p);
                if (cache.count(k)) continue;
                const int w = ways, qq = q, vv = var;
                picturePool().addJob([k, p, w, qq, vv] {
                    auto im = tg::renderToggle((float)qq / 256.0f, p, w, vv, FACE);
                    const juce::ScopedLock sl2(toggleLock());
                    pictureCache()[k] = im;
                    pictureGeneration().fetch_add(1);
                });
            }
        }
    }
    if (!pic.isValid()) {   /* (its position not made yet: made now - a switch always shows where it is) */
        pic = tg::renderToggle((float)q / 256.0f, pos, ways, var, FACE);
        const juce::ScopedLock sl(lock);
        pictureCache()[key(pos)] = pic;
    }
    if (!pic.isValid()) return;
    auto c = getLocalBounds().toFloat().getCentre();
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(pic, juce::Rectangle<float>(c.x - 20.0f * u, c.y - 27.0f * u, 40.0f * u, 54.0f * u));
}
void Toggle::mouseDown(const juce::MouseEvent &e)
{
    if (hostMenu(e)) return;
    const float dx = e.position.x - (float)getWidth() * 0.5f, dy = e.position.y - (float)getHeight() * 0.5f;
    if (ways != 3) { setPosition(position() == 0 ? 1 : 0); return; }
    if (dx < -34.0f)                             /* on a printed shape: that wave */
        setPosition(dy < -20.0f ? 0 : dy > 20.0f ? 2 : 1);
    else {                                       /* on the switch: one step up or down, like flicking the lever -
                                                    at an end it goes back (it got stuck when the lever itself was
                                                    clicked, which sits on that side) */
        int d = dy < 0.0f ? -1 : 1;
        if (position() + d < 0 || position() + d > 2) d = -d;
        setPosition(position() + d);
    }
}

/* ------------------------------------------------------------------------------------------- pads --- */
/* The silicone buttons, traced like the knobs: a cap with straight sides and a soft dome, frosted (the lamp spreads
   over it instead of glinting), sitting in its hole with a dark gap round it. Lit, the light comes from inside: a
   second picture - the cap's own glow, white-hot in the middle, cyan to the rim - laid over it as bright as the LED
   is, and its spill on the panel round the hole. */
namespace {
struct PadPics { juce::Image body, glow, gloss; };
PadPics renderPad(float capD, float margin, float px)
{
    const float S = capD + margin * 2.0f;
    const int N = juce::jmax(8, (int)std::ceil(S * px));
    PadPics p{ juce::Image(juce::Image::ARGB, N, N, true), juce::Image(juce::Image::ARGB, N, N, true), juce::Image(juce::Image::ARGB, N, N, true) };
    juce::Image::BitmapData bb(p.body, juce::Image::BitmapData::writeOnly), gb(p.glow, juce::Image::BitmapData::writeOnly), sb(p.gloss, juce::Image::BitmapData::writeOnly);
    const float Rc = capD * 0.5f, Rh = Rc + 0.9f, c = (float)N / px * 0.5f, eps = 0.3f / px;
    auto height = [&](float x, float y) {
        float r = std::sqrt(x * x + y * y);
        if (r >= Rc) return -1.0f;
        float e = r / Rc;                                     /* the dome, and a rounded shoulder at the rim */
        float dome = 0.28f * Rc * (1.0f - e * e);
        float shoulder = e > 0.82f ? 0.12f * Rc * (1.0f - std::sqrt(juce::jmax(0.0f, 1.0f - std::pow((e - 0.82f) / 0.18f, 2.0f)))) : 0.0f;
        return 0.35f * Rc + dome - shoulder;
    };
    for (int py = 0; py < N; ++py)
        for (int pxl = 0; pxl < N; ++pxl) {
            float col = 0, cov = 0, hole = 0, gl = 0, ga = 0, spk = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx) {
                    const float x = ((float)pxl + 0.25f + 0.5f * (float)sx) / px - c, y = ((float)py + 0.25f + 0.5f * (float)sy) / px - c;
                    const float r = std::sqrt(x * x + y * y);
                    float z = height(x, y);
                    if (z < 0.0f) {
                        if (r < Rh) hole += 1.0f;                 /* the gap: dark */
                        continue;
                    }
                    V3 n = nrm({ -(height(x + eps, y) - height(x - eps, y)) / (2.0f * eps), -(height(x, y + eps) - height(x, y - eps)) / (2.0f * eps), 1.0f });
                    /* translucent silicone, glossy on top: milky inside, the studio's window crisp in the gloss */
                    float diff = juce::jmax(0.0f, dot(n, LAMP));
                    float nv = juce::jmax(0.0f, dot(n, VIEW));
                    V3 rr{ 2.0f * nv * n.x - VIEW.x, 2.0f * nv * n.y - VIEW.y, 2.0f * nv * n.z - VIEW.z };
                    float F = 0.05f + 0.95f * std::pow(1.0f - nv, 5.0f);
                    float ao = 0.7f + 0.3f * n.z;
                    float refl = 0.55f * F * room(rr);
                    col += (0.42f + 0.28f * diff) * ao + refl;
                    spk += juce::jmax(0.0f, refl - 0.08f);
                    cov += 1.0f;
                    /* the light inside: brightest in the middle, a little lower toward the lamp's side */
                    float e = r / Rc;
                    gl += 1.0f - 0.55f * e * e;
                    ga += 1.0f;
                }
            if (cov > 0.0f) {
                float v = juce::jlimit(0.0f, 1.0f, col / cov), a = cov / 4.0f;
                /* frosted silicone: a cool, slightly milky grey */
                bb.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(v * 0.80f, v * 0.80f, v * 0.81f, juce::jmin(1.0f, a + hole / 4.0f)));
                float sp = juce::jlimit(0.0f, 1.0f, spk / cov * 2.2f);
                sb.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(1.0f, 1.0f, 1.0f, sp * a));
                float g = gl / ga;
                juce::Colour gc = Colour(0xff19e3ff).interpolatedWith(Colour(0xffeafdff), juce::jlimit(0.0f, 1.0f, (g - 0.5f) * 1.8f));
                gb.setPixelColour(pxl, py, gc.withAlpha(a * juce::jlimit(0.0f, 1.0f, 0.55f + 0.45f * g)));
            } else if (hole > 0.0f)
                bb.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(0.0f, 0.0f, 0.0f, 0.55f * hole / 4.0f));
        }
    return p;
}
std::map<juce::String, PadPics> &padCache() { static std::map<juce::String, PadPics> m; return m; }
} // namespace

void Pad::paint(juce::Graphics &g)
{
    auto b = getLocalBounds().toFloat();
    const float L = juce::jlimit(0.0f, 1.0f, shown);
    const float margin = (juce::jmin(b.getWidth(), b.getHeight()) - capD) * 0.5f;
    const float px = pixelsPerUnit(g);
    const juce::String key = juce::String(capD, 1) + "/" + juce::String(margin, 1) + "/" + juce::String(px, 3);
    auto &cache = padCache();
    auto it = cache.find(key);
    if (it == cache.end()) it = cache.emplace(key, renderPad(capD, margin, px)).first;
    auto c = b.getCentre();
    /* each one sits a hair differently in its hole */
    c.x += (hashF(variant + 3u) - 0.5f) * 0.6f;
    c.y += (hashF(variant + 5u) - 0.5f) * 0.4f + (down ? 0.7f : 0.0f);
    const float S = capD + margin * 2.0f;
    auto r = juce::Rectangle<float>(c.x - S * 0.5f, c.y - S * 0.5f, S, S);
    if (L > 0.0f) {                                           /* the spill on the panel round the hole */
        float gr = S * 0.5f - 1.0f;
        juce::ColourGradient gl(LIT.withAlpha(0.38f * L), c.x, c.y, LIT.withAlpha(0.0f), c.x + gr, c.y, true);
        gl.addColour(capD * 0.5f / gr, LIT.withAlpha(0.24f * L));
        g.setGradientFill(gl);
        g.fillEllipse(c.x - gr, c.y - gr, gr * 2.0f, gr * 2.0f);
    }
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.setOpacity(1.0f);
    g.drawImage(it->second.body, r);
    if (L > 0.0f) {
        g.setOpacity(juce::jmin(0.88f, 0.2f + 0.75f * L));
        g.drawImage(it->second.glow, r);
        g.setOpacity(1.0f);
        g.drawImage(it->second.gloss, r);
    }
}
void Pad::mouseDown(const juce::MouseEvent &e)
{
    down = true;
    repaint();
    if (onPress) onPress(e);
}
void Pad::mouseUp(const juce::MouseEvent &) { down = false; repaint(); }

void Led::paint(juce::Graphics &g)
{
    auto b = getLocalBounds().toFloat();
    auto c = b.getCentre();
    const float on = juce::jlimit(0.0f, 1.0f, shown), r = 4.2f, gr = b.getWidth() * 0.5f - 0.5f;
    if (on > 0.0f) {
        juce::ColourGradient gl(col.withAlpha(0.45f * on), c.x, c.y, col.withAlpha(0.0f), c.x + gr, c.y, true);
        g.setGradientFill(gl); g.fillEllipse(c.x - gr, c.y - gr, gr * 2.0f, gr * 2.0f);
    }
    g.setColour(Colour(0xff050607)); g.fillEllipse(c.x - r - 1.0f, c.y - r - 1.0f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);
    Colour lens = Colour(0xff15282c).interpolatedWith(col, on);
    juce::ColourGradient lg(lens.interpolatedWith(Colour(0xffeafdff), on * 0.7f), c.x, c.y, lens.withMultipliedBrightness(0.6f), c.x + r, c.y, true);
    g.setGradientFill(lg); g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour(Colour(0x70ffffff)); g.fillEllipse(c.x + r * 0.15f, c.y - r * 0.6f, r * 0.55f, r * 0.35f);   /* (the lamp in the lens) */
}

/* ----------------------------------------------------------------------------------- 14 segments --- */
static void segPath(juce::Path &p, char s, juce::Rectangle<float> r, float t)
{
    const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), xm = r.getCentreX(), ym = r.getCentreY();
    const float sl = 0.1f * r.getWidth();                    /* (a slant: italic digits) */
    auto X = [&](float x, float y) { return x + sl * (ym - y) / (r.getHeight() * 0.5f); };
    auto bar = [&](float ax, float ay, float bx, float by) {
        P2 a(X(ax, ay), ay), b(X(bx, by), by);
        P2 d = b - a;
        float len = std::sqrt(d.x * d.x + d.y * d.y);
        if (len < 1e-3f) return;
        P2 u = d / len, n(-u.y, u.x);
        float h = t * 0.5f;
        a += u * (h * 1.1f); b -= u * (h * 1.1f);
        p.startNewSubPath(a);
        p.lineTo(a + u * h + n * h); p.lineTo(b - u * h + n * h); p.lineTo(b); p.lineTo(b - u * h - n * h); p.lineTo(a + u * h - n * h);
        p.closeSubPath();
    };
    switch (s) {
    case 'a': bar(x0, y0, x1, y0); break;
    case 'b': bar(x1, y0, x1, ym); break;
    case 'c': bar(x1, ym, x1, y1); break;
    case 'd': bar(x0, y1, x1, y1); break;
    case 'e': bar(x0, ym, x0, y1); break;
    case 'f': bar(x0, y0, x0, ym); break;
    case 'g': bar(x0, ym, xm, ym); break;
    case 'G': bar(xm, ym, x1, ym); break;
    case 'h': bar(x0 + t, y0 + t, xm - t * 0.3f, ym - t * 0.6f); break;
    case 'i': bar(xm, y0, xm, ym); break;
    case 'j': bar(x1 - t, y0 + t, xm + t * 0.3f, ym - t * 0.6f); break;
    case 'k': bar(x0 + t, y1 - t, xm - t * 0.3f, ym + t * 0.6f); break;
    case 'l': bar(xm, ym, xm, y1); break;
    case 'm': bar(x1 - t, y1 - t, xm + t * 0.3f, ym + t * 0.6f); break;
    default: break;
    }
}
void Seg14::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat();
    /* the window: a black bezel, behind it red smoked glass */
    g.setColour(Colour(0xff000000)); g.fillRoundedRectangle(r, 3.0f);
    auto in = r.reduced(4.0f);
    juce::ColourGradient gl(Colour(0xff061a20), in.getX(), in.getY(), Colour(0xff020b0e), in.getX(), in.getBottom(), false);
    g.setGradientFill(gl); g.fillRoundedRectangle(in, 2.0f);
    const float cw = (in.getWidth() - 18.0f) / 3.0f, chh = in.getHeight() - 22.0f, t = cw * 0.13f;
    const juce::String all = "abcdefgGhijklm";
    for (int ch = 0; ch < 3; ++ch) {
        auto cell = juce::Rectangle<float>(in.getX() + 9.0f + cw * (float)ch + cw * 0.14f, in.getY() + 11.0f, cw * 0.72f, chh);
        /* the dark segments shine through a little */
        juce::Path off;
        for (int i = 0; i < all.length(); ++i) segPath(off, (char)all[i], cell, t);
        g.setColour(SEG_OFF); g.fillPath(off);
        char c = ch < text.length() ? (char)text[ch] : ' ';
        juce::Path on;
        for (const char *s = segsOf(c); *s; ++s) segPath(on, *s, cell, t);
        if (on.isEmpty()) continue;
        for (int k = 3; k >= 1; --k) {                          /* the glow, soft and round */
            g.setColour(LIT.withAlpha(0.09f));
            g.strokePath(on, juce::PathStrokeType(t * 0.55f * (float)k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(SEG_ON); g.fillPath(on);
        g.setColour(Colour(0x90e6fdff));
        g.strokePath(on, juce::PathStrokeType(t * 0.18f));
    }
    /* the glass: a soft wide reflection of the lamp, brighter at the top, the bezel's shadow at the bottom */
    juce::ColourGradient rf(Colour(0x26ffffff), in.getX(), in.getY(), Colour(0x00ffffff), in.getX(), in.getY() + in.getHeight() * 0.45f, false);
    g.setGradientFill(rf); g.fillRoundedRectangle(in.withHeight(in.getHeight() * 0.45f), 2.0f);
    juce::ColourGradient lamp(Colour(0x14ffffff), in.getX() + in.getWidth() * 0.25f, in.getY(), Colour(0x00ffffff), in.getX() + in.getWidth() * 0.6f, in.getBottom(), false);
    g.setGradientFill(lamp); g.fillRoundedRectangle(in, 2.0f);
    juce::ColourGradient bs(Colour(0x00000000), in.getX(), in.getBottom() - 8.0f, Colour(0x90000000), in.getX(), in.getBottom(), false);
    g.setGradientFill(bs); g.fillRoundedRectangle(in, 2.0f);
}

/* ---------------------------------------------------------------------------------- dot matrix --- */
void DotDisplay::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(Colour(0x50ffffff)); g.fillRoundedRectangle(r.translated(0, 1.0f), 4.0f);
    g.setColour(Colour(0xff020202)); g.fillRoundedRectangle(r, 4.0f);
    auto in = r.reduced(5.0f);
    juce::ColourGradient gl(Colour(0xff04161b), in.getX(), in.getY(), Colour(0xff010809), in.getRight(), in.getBottom(), false);
    g.setGradientFill(gl); g.fillRoundedRectangle(in, 2.5f);
    const int cols = 20, rows = 2;
    float pitch = std::min((in.getWidth() - 10.0f) / (float)(cols * 6 - 1), (in.getHeight() - 10.0f) / (float)(rows * 8 - 1));
    float ox = in.getX() + (in.getWidth() - pitch * (float)(cols * 6 - 1)) * 0.5f;
    float oy = in.getY() + (in.getHeight() - pitch * (float)(rows * 8 - 1)) * 0.5f;
    float dot = pitch * 0.8f;
    for (int line = 0; line < rows; line++) {
        auto t = (line == 0 ? line1 : line2).toUpperCase();
        for (int ch = 0; ch < cols; ch++) {
            char c = ch < t.length() ? (char)t[ch] : ' ';
            auto *gl7 = glyph(c);
            for (int y = 0; y < 7; y++)
                for (int x = 0; x < 5; x++) {
                    bool on = gl7 && ((gl7[y] >> (4 - x)) & 1);
                    float px = ox + pitch * (float)(ch * 6 + x), py = oy + pitch * (float)(line * 8 + y);
                    if (on) {
                        g.setColour(LIT.withAlpha(0.2f)); g.fillEllipse(px - dot * 0.45f, py - dot * 0.45f, dot * 1.9f, dot * 1.9f);
                        g.setColour(SEG_ON); g.fillEllipse(px, py, dot, dot);
                    } else {
                        g.setColour(DOT_OFF); g.fillEllipse(px, py, dot, dot);
                    }
                }
        }
    }
    juce::ColourGradient rf(Colour(0x1effffff), in.getX(), in.getY(), Colour(0x00ffffff), in.getX(), in.getY() + in.getHeight() * 0.5f, false);
    g.setGradientFill(rf); g.fillRoundedRectangle(in, 2.5f);
}

/* ------------------------------------------------------------------------------------------ panel --- */
Panel::Panel(BaProcessor &p) : proc(p)
{
    setSize(W, H);
    tag = juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize);
    build();
    midiSeen = proc.midiNoteCount.load();
    startBackground();
    startTimerHz(30);
    studio = std::make_unique<Studio>(proc);
    addChildComponent(*studio);
    studio->setBounds(0, 0, W, H);
    studio->onClose = [this] { showStudio(false); };
    if (std::getenv("BA_STUDIO") != nullptr) showStudio(true);   /* (the picture tool's) */
}
Panel::~Panel() { stopTimer(); }

void Panel::showStudio(bool on)
{
    studio->setVisible(on);
    if (on) { studio->toFront(true); studio->grabKeyboardFocus(); }
}

void Panel::touched(int i) { lastTouched = i; touchedAt = juce::Time::getMillisecondCounter(); }
void Panel::message(const juce::String &d, const juce::String &s)
{
    msgDots = d;
    msgSeg = s;
    msgAt = juce::Time::getMillisecondCounter();
}

Knob *Panel::knob(int param, P2 c, float d, const juce::String &label, float ring)
{
    auto *k = new Knob(*this, param, d, hashU((juce::uint32)param * 2654435761u + 0x5eedu));
    owned.emplace_back(k); controls.push_back(k); addAndMakeVisible(k);
    float s = d * 1.32f + 18.0f;
    k->setBounds(juce::Rectangle<float>(c.x - s * 0.5f, c.y - s * 0.5f, s, s).toNearestInt());
    if (ring > 0.0f) {
        int ticks = 11;
        if (param >= 0 && param < BA_NP && BA_PARAMS[param].kind == MK_LIST && BA_PARAMS[param].n >= 2 && BA_PARAMS[param].n <= 24)
            ticks = BA_PARAMS[param].n;                                  /* (a list knob: one line for each position) */
        scales.push_back({ c, ring, c.y > EY, ticks });
    }
    if (label.isNotEmpty()) {
        const bool strip = c.y > EY;
        float lh = strip ? 15.0f : 17.0f;
        float y = strip ? c.y + ring + 6.0f : c.y + ring + 10.0f;
        prints.push_back({ label, { c.x - 90.0f, y, 180.0f, lh + 2.0f }, lh, strip });
    }
    return k;
}

Pad *Panel::pad(P2 c, float d, float margin)
{
    auto *b = new Pad(d, hashU((juce::uint32)(c.x * 131.0f + c.y * 17.0f)));
    owned.emplace_back(b); pads.push_back(b); addAndMakeVisible(b);
    float s = d + margin * 2.0f;
    b->setBounds(juce::Rectangle<float>(c.x - s * 0.5f, c.y - s * 0.5f, s, s).toNearestInt());
    return b;
}

juce::String Panel::noteName(int n) const
{
    n = juce::jlimit(0, 127, n);
    return juce::String(BA_NOTE_NAME[n % 12]) + juce::String(n / 12 - 2);   /* (C3 = 60, as the hardware counts) */
}

void Panel::build()
{
    auto print = [&](const juce::String &t, P2 c, float h = 17.0f, float w = 180.0f) {
        prints.push_back({ t, { c.x - w * 0.5f, c.y - h * 0.5f, w, h + 2.0f }, h, c.y > EY });
    };
    /* ------------------------------------------------------- the rear sockets' names (print) --- */
    const float rearX[12] = { 222, 418, 615, 742, 940, 1225, 1422, 1552, 1680, 1808, 1937, 2243 };
    const char *rearN[12] = { "12V DC", "OFF / ON", "CLK IN", "CLK OUT", "MIDI IN", "MIDI OUT", "CV OUT", "GATE OUT",
                              "CV IN", "GATE IN", "C.OFF CV", "MAIN OUT" };
    for (int i = 0; i < 12; i++) print(rearN[i], PP(rearX[i], 192), 12.5f, 120.0f);

    /* ----------------------------------------------------------------------------- the knobs --- */
    const float BIG = 2.0f * 84.0f, MIDD = 2.0f * 71.0f, SM = 2.0f * 60.0f;
    knob(P_DRIVE, PP(360, 455), BIG, "DRIVE", 106.0f);
    knob(P_DETUNE, PP(678, 525), MIDD, "DETUNE", 92.0f);
    knob(P_VREL, PP(970, 520), SM, "VCA ENV", 78.0f);
    knob(P_FDECAY, PP(1535, 520), SM, "VCF ENV", 78.0f);
    knob(P_RESON, PP(1828, 525), MIDD, "RESONANCE", 92.0f);
    knob(P_CUTOFF, PP(2143, 455), BIG, "CUTOFF", 106.0f);
    knob(P_FMLVL, PP(268, 820), SM, "FM LVL", 77.0f);
    knob(P_SUB, PP(563, 820), SM, "SUB LVL", 77.0f);
    knob(P_NOISE, PP(855, 820), SM, "NOISE LVL", 77.0f);
    knob(P_LRATE, PP(1650, 820), SM, "LFO RATE", 77.0f);
    knob(P_LFOLVL, PP(1945, 820), SM, "LFO LVL", 77.0f);
    knob(P_FDEPTH, PP(2240, 820), SM, "ENV LVL", 77.0f);
    /* the two encoders */
    for (int k = 0; k < 2; k++) {
        auto *e = new Encoder(SM, hashU(0xE0u + (juce::uint32)k));
        owned.emplace_back(e); addAndMakeVisible(e);
        P2 c = PP(k ? 1400.0f : 1107.0f, 900.0f);
        float s = SM * 1.32f + 18.0f;
        e->setBounds(juce::Rectangle<float>(c.x - s * 0.5f, c.y - s * 0.5f, s, s).toNearestInt());
        scales.push_back({ c, 77.0f, false });
        print(k ? "BACK/NOTE" : "SELECT/GATE", { c.x, c.y + 77.0f + 18.5f });
        e->setName(k ? "BACK/NOTE" : "SELECT/GATE");
        enc[k] = e;
        e->position = [this, k] { return encPosition(k); };
        e->param = [this, k] { const int p = encParam(k); return p >= 0 ? proc.param(p) : nullptr; };
        if (k) { e->onTurn = [this](int n) { turnBack(n); }; e->onPush = [this] { selected = -1; message("STEP: NONE CHOSEN", "---"); }; }
        else { e->onTurn = [this](int n) { turnSelect(n); }; e->onPush = [this] { if (mode != NORMAL) setMode(NORMAL); }; }
    }
    /* ------------------------------------------------------------------- the toggles, the LEDs --- */
    {
        auto *t = new Toggle(*this, P_WAVE, 3, 0x51u);
        owned.emplace_back(t); controls.push_back(t); addAndMakeVisible(t);
        t->setBounds(juce::Rectangle<float>(0, 0, 176, 238).withCentre(PP(1190, 522)).toNearestInt());
        auto *t2 = new Toggle(*this, P_FMODE, 2, 0x77u);
        owned.emplace_back(t2); controls.push_back(t2); addAndMakeVisible(t2);
        t2->setBounds(juce::Rectangle<float>(0, 0, 176, 238).withCentre(PP(1308, 522)).toNearestInt());
        print("BP", PP(1380, 482), 13.0f, 40.0f);
        print("LP", PP(1380, 565), 13.0f, 40.0f);
    }
    auto led = [&](P2 c, Colour col, std::function<float()> f) {
        auto *l = new Led(col);
        owned.emplace_back(l); leds.push_back(l); addAndMakeVisible(l);
        l->level = std::move(f);
        l->setBounds(juce::Rectangle<float>(0, 0, 30, 30).withCentre(c).toNearestInt());
    };
    led(PP(1078, 405), LIT, [this] { return proc.vcaNow.load(); });
    led(PP(1638, 402), AMBER, [this] { return proc.vcfNow.load(); });
    led(PP(1757, 708), LIT, [this] { return 0.5f + 0.5f * proc.lfoNow.load(); });
    /* the display */
    addAndMakeVisible(seg);
    seg.setBounds(juce::Rectangle<float>(PX(1108), PY(622), PX(1395) - PX(1108), PY(748) - PY(622)).toNearestInt());

    /* ------------------------------------------------------------------ the small round buttons --- */
    const float SMALL_D = 34.0f, SM_M = 14.0f;
    auto *b = pad(PP(226, 1035), SMALL_D, SM_M);
    b->onPress = [this](const juce::MouseEvent &) { pressShift(); };
    b->lit = [this] { return shift ? 1.0f : mode != NORMAL ? ((blink / 8) % 2 ? 0.55f : 0.15f) : 0.0f; };
    b = pad(PP(362, 1035), SMALL_D, SM_M);                   /* PLAY */
    b->onPress = [this](const juce::MouseEvent &e) {
        if (proc.hostPlaying.load()) { message("THE HOST PLAYS", "DAW"); return; }
        if (shift || e.mods.isShiftDown()) { shift = false; proc.stop(); proc.play(); message("FROM THE FIRST STEP", "1"); return; }
        if (proc.running.load()) proc.pause(); else proc.play();
    };
    b->lit = [this] { return proc.running.load() ? (proc.stepNow.load() % 4 == 0 ? 1.0f : 0.6f) : proc.paused.load() ? ((blink / 8) % 2 ? 0.7f : 0.1f) : 0.0f; };
    b = pad(PP(498, 1035), SMALL_D, SM_M);                   /* STOP */
    b->onPress = [this](const juce::MouseEvent &) { if (!proc.hostPlaying.load()) proc.stop(); };
    b->lit = [this] { return !proc.running.load() && !proc.paused.load() ? 0.45f : 0.0f; };
    b = pad(PP(636, 1035), SMALL_D, SM_M);                   /* REC */
    b->onPress = [this](const juce::MouseEvent &) {
        rec = !rec;
        message(rec ? "REC: PLAY A KEY - IT LANDS ON THE STEP" : "REC OFF", rec ? "REC" : "OFF");
        if (rec && selected < 0) selected = page * 16;
    };
    b->lit = [this] { return rec ? ((blink / 6) % 2 ? 1.0f : 0.5f) : 0.0f; };
    print("SHIFT", PP(226, 1089), 13.0f, 90.0f);
    b = pad(PP(1868, 1035), SMALL_D, SM_M);
    b->onPress = [this](const juce::MouseEvent &) { page = (page + 3) % 4; message("BAR " + juce::String(page + 1), "B " + juce::String(page + 1)); };
    b->lit = [this] { return page > 0 ? 0.3f : 0.0f; };
    b = pad(PP(2006, 1035), SMALL_D, SM_M);
    b->onPress = [this](const juce::MouseEvent &) { page = (page + 1) % 4; message("BAR " + juce::String(page + 1), "B " + juce::String(page + 1)); };
    b->lit = [this] { return page < 3 ? 0.3f : 0.0f; };
    print("BAR", PP(1937, 1089), 15.0f, 80.0f);
    for (int k = 0; k < 2; k++) {
        b = pad(PP(k ? 2281.0f : 2143.0f, 1035), SMALL_D, SM_M);
        b->onPress = [this, k](const juce::MouseEvent &) {
            const int d = k ? 12 : -12;
            if (selected >= 0) {
                editSel([d](ba_step &s) { s.note = (uint8_t)juce::jlimit(12, 108, s.note + d); });
                auto n = proc.patch().seq[selected].note;
                message("STEP " + juce::String(selected + 1) + ": " + noteName(n), noteName(n));
                proc.previewNote(n);
            } else {
                for (auto &s : proc.patch().seq) s.note = (uint8_t)juce::jlimit(12, 108, s.note + d);
                message(k ? "PATTERN +1 OCTAVE" : "PATTERN -1 OCTAVE", k ? "+12" : "-12");
            }
        };
        b->lit = [] { return 0.0f; };
        print(k ? "+1 OCT" : "-1 OCT", PP(k ? 2281.0f : 2143.0f, 1089), 15.0f, 100.0f);
    }

    /* ----------------------------------------------------------------------- the step buttons --- */
    for (int i = 0; i < 16; i++) {
        auto *s = pad({ stepX(i), STEP_Y }, 50.0f, 18.0f);
        s->onPress = [this, i](const juce::MouseEvent &e) { pressStep(i, e.mods.isPopupMenu()); };
        s->lit = [this, i] { return stepLed(i); };
        s->setName(STEP_FN[i]);
        print(STEP_FN[i], { stepX(i), PY(1251) }, 13.5f, 90.0f);
    }

    /* ================================================================== the EXTRA strip === */
    auto head = [&](const juce::String &t, float x0, float x1) {
        boxes.push_back({ t, { x0, EY + 12.0f, x1 - x0, (float)H - EY - 24.0f }, { (x0 + x1) * 0.5f - 70.0f, EY + 16.0f, 140.0f, 20.0f } });
    };
    const float R1 = EY + 98.0f, R2 = EY + 210.0f, MINI = 54.0f, MR = 36.0f;
    head("PATCH", 20, 430);
    addAndMakeVisible(dots);
    dots.setBounds(36, (int)EY + 52, 378, 76);
    dots.onClick = [this] {
        juce::PopupMenu menu;
        int cur = proc.getCurrentProgram();
        for (int i = 0; i < proc.getNumPrograms(); i++)
            menu.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 2) + "  " + proc.getProgramName(i), true, i == cur);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&dots), [this](int r) {
            if (r > 0) { proc.setCurrentProgram(r - 1); selected = -1; message("PATCH " + proc.getProgramName(r - 1)); }
        });
    };
    auto eb = [&](float x, const char *label) {
        auto *p = pad({ x, EY + 192.0f }, 30.0f, 12.0f);
        print(label, { x, EY + 228.0f }, 14.0f, 54.0f);
        p->lit = [] { return 0.0f; };
        p->setName(label);
        return p;
    };
    eb(50, "<")->onPress = [this](const juce::MouseEvent &) { int n = proc.getNumPrograms(); proc.setCurrentProgram((proc.getCurrentProgram() + n - 1) % n); selected = -1; };
    eb(104, ">")->onPress = [this](const juce::MouseEvent &) { proc.setCurrentProgram((proc.getCurrentProgram() + 1) % proc.getNumPrograms()); selected = -1; };
    eb(158, "SAVE")->onPress = [this](const juce::MouseEvent &) {
        auto chooser = std::make_shared<juce::FileChooser>("Save the patch", BaProcessor::patchFolder().getChildFile(proc.patchName() + ".ba55"), "*.ba55");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                             [this, chooser](const juce::FileChooser &fc) {
                                 auto f = fc.getResult();
                                 if (f == juce::File()) return;
                                 proc.setPatchName(f.getFileNameWithoutExtension());
                                 message(proc.savePatchFile(f.withFileExtension("ba55")) ? "SAVED " + proc.patchName() : "COULD NOT SAVE");
                             });
    };
    eb(212, "LOAD")->onPress = [this](const juce::MouseEvent &) {
        auto chooser = std::make_shared<juce::FileChooser>("Load a patch", BaProcessor::patchFolder(), "*.ba55");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, chooser](const juce::FileChooser &fc) {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            message(proc.loadPatchFile(f) ? "LOADED " + proc.patchName() : "NOT A BA-55 PATCH");
        });
    };
    eb(266, "INIT")->onPress = [this](const juce::MouseEvent &) {
        ba_patch p;
        ba_patch_init(&p);
        proc.loadPatch(p, proc.getCurrentProgram());
        proc.setPatchName("INIT");
        message("INIT: AN EMPTY PATCH", "INI");
    };
    {   /* SEQ: lit - the sequencer runs with the DAW; dark - only MIDI notes play the voice */
        auto *sq = eb(320, "SEQ");
        sq->lit = [this] { return proc.value(ba::X_SEQ) > 0.5f ? 1.0f : 0.0f; };
        sq->onPress = [this](const juce::MouseEvent &) {
            const bool on = proc.value(ba::X_SEQ) < 0.5f;
            proc.setValue(ba::X_SEQ, on ? 1.0f : 0.0f);
            message(on ? "SEQ: RUNS WITH THE DAW" : "SEQ OFF: MIDI PLAYS", on ? "SEQ" : "OFF");
        };
    }
    eb(374, "STUDIO")->onPress = [this](const juce::MouseEvent &) { showStudio(true); };

    head("LFO + OUT", 440, 800);
    knob(P_LSHAPE, { 486, R1 }, MINI, "SHAPE", MR);
    knob(P_LSYNC, { 571, R1 }, MINI, "SYNC", MR);
    knob(P_LRESET, { 656, R1 }, MINI, "RESET", MR);
    knob(P_GLIDE, { 741, R1 }, MINI, "GLIDE", MR);
    knob(P_SHUFFLE, { 486, R2 }, MINI, "SHUFFLE", MR);
    knob(ba::X_WEIGHT, { 571, R2 }, MINI, "WEIGHT", MR);
    knob(ba::X_EXCITE, { 656, R2 }, MINI, "EXCITE", MR);
    knob(ba::X_VOLUME, { 741, R2 }, MINI, "VOLUME", MR);

    head("GROOVE", 810, 1232);
    {
        auto *on = pad({ 850, R1 }, 34.0f, 14.0f);
        on->onPress = [this](const juce::MouseEvent &) {
            bool v = proc.value(ba::G_ON) < 0.5f;
            proc.setValue(ba::G_ON, v ? 1.0f : 0.0f);
            touched(ba::G_ON);
        };
        on->lit = [this] {
            if (proc.value(ba::G_ON) < 0.5f) return 0.0f;
            int s = proc.grooveStep.load();
            return s >= 0 && s % 4 == 0 ? 1.0f : 0.6f;
        };
        on->setName("ON");
        print("ON", { 850, R1 + MR + 12.0f }, 15.0f, 60.0f);
        led({ 850, R2 }, LIT, [this] { return proc.duckNow.load(); });
        print("PUMP", { 850, R2 + 22.0f }, 13.0f, 60.0f);
    }
    knob(ba::G_STYLE, { 925, R1 }, MINI, "STYLE", MR);
    knob(ba::G_KICK, { 1005, R1 }, MINI, "KICK", MR);
    knob(ba::G_DRUMS, { 1085, R1 }, MINI, "DRUMS", MR);
    knob(ba::G_HATS, { 1165, R1 }, MINI, "HATS", MR);
    knob(ba::G_PUMP, { 925, R2 }, MINI, "PUMP", MR);
    knob(ba::G_REL, { 1005, R2 }, MINI, "RELEASE", MR);
    knob(ba::G_TUNE, { 1085, R2 }, MINI, "TUNE", MR);
    knob(ba::G_VAR, { 1165, R2 }, MINI, "VAR", MR);

    head("FX", 1242, 1602);
    knob(P_FX, { 1288, R1 }, MINI, "FX", MR);
    knob(P_FXAMT, { 1373, R1 }, MINI, "AMOUNT", MR);
    knob(P_FXMOT, { 1458, R1 }, MINI, "MOTION", MR);
    knob(P_RVMIX, { 1543, R1 }, MINI, "REVERB", MR);
    knob(P_RVFILT, { 1288, R2 }, MINI, "FILTER", MR);
    knob(P_RVMOD, { 1373, R2 }, MINI, "MOD", MR);
    knob(P_RVDRV, { 1458, R2 }, MINI, "DRIVE", MR);
    knob(P_RVDUCK, { 1543, R2 }, MINI, "DUCK", MR);
}

/* ------------------------------------------------------------------- the sequencer's panel --- */
void Panel::editSel(std::function<void(ba_step &)> f)
{
    if (selected < 0 || selected >= BA_STEPS) return;
    f(proc.patch().seq[selected]);
}

void Panel::setMode(Mode m)
{
    if (m == TRANSP && mode != TRANSP) transp = 0;           /* (the knob starts in the middle each time) */
    mode = m;
    switch (m) {
    case NORMAL: message("STEPS: CLICK ON/OFF/CHOOSE", "---"); break;
    case ACC: message("ACCENT: CLICK THE STEPS", "ACC"); break;
    case SLIDE: message("SLIDE: CLICK THE STEPS", "SLD"); break;
    case MOD: message("MOD: CHOOSE, TURN NOTE", "MOD"); break;
    case PENV: message("PITCH ENV: NOTE=DEPTH GATE=DEC", "PE"); break;
    case LAST: message("LAST STEP: CLICK ONE", "LST"); break;
    case PLAYMODE: message("PLAY MODE: TURN NOTE", "PLM"); break;
    case TRANSP: message("TRANSPOSE: TURN NOTE", "TRN"); break;
    case SCALE: message("SCALE: NOTE=SCALE GATE=ROOT", "SCL"); break;
    case ARP: message("ARP: NOTE=DIR GATE=OCT", "ARP"); break;
    case LFO: message("LFO: NOTE=SHAPE GATE=SYNC", "LFO"); break;
    case RND: message("RND: STEP=DICE NOTE=WHAT", "RND"); break;
    default: break;
    }
}

void Panel::pressShift()
{
    if (mode != NORMAL && !shift) { setMode(NORMAL); return; }
    shift = !shift;
    if (shift) message("SHIFT: PICK A FUNCTION", "SFT");
}

void Panel::pressStep(int i, bool right)
{
    auto &pt = proc.patch();
    const int idx = page * 16 + i;
    if (shift) {
        shift = false;
        const Mode m = (Mode)(i + 1);
        switch (m) {
        case ARP: {
            bool on = !proc.arpOn.load();
            proc.setArp(on);
            setMode(ARP);
            message(on ? "ARP ON: HOLD KEYS" : "ARP OFF", on ? "ON" : "OFF");
            return;
        }
        case RND:
            setMode(RND);
            return;
        case CLEAR:
            for (auto &s : pt.seq) { s.gate = 0; s.fl = 0; s.mod = 64; s.pe = 0x05; s.prob = 0; }
            selected = -1;
            message("PATTERN CLEARED", "CLR");
            return;
        case COPY:
            for (int k = 0; k < 16; ++k) clip[(size_t)k] = pt.seq[page * 16 + k];
            clipFull = true;
            message("BAR " + juce::String(page + 1) + " COPIED", "CPY");
            return;
        case PASTE:
            if (!clipFull) { message("NOTHING COPIED", "---"); return; }
            for (int k = 0; k < 16; ++k) pt.seq[page * 16 + k] = clip[(size_t)k];
            message("PASTED TO BAR " + juce::String(page + 1), "PST");
            return;
        case BANK: {
            mode = NORMAL;
            auto chooser = std::make_shared<juce::FileChooser>("Load a patch", BaProcessor::patchFolder(), "*.ba55");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, chooser](const juce::FileChooser &fc) {
                auto f = fc.getResult();
                if (f != juce::File()) message(proc.loadPatchFile(f) ? "LOADED " + proc.patchName() : "NOT A BA-55 PATCH");
            });
            return;
        }
        default: setMode(m); return;
        }
    }
    switch (mode) {
    case PATTERN:
        proc.setCurrentProgram(i);
        selected = -1;
        message("PATCH " + juce::String(i + 1) + " " + proc.getProgramName(i), juce::String(i + 1));
        return;
    case LAST:
        proc.setValue(P_LAST, (float)idx);
        message("LAST STEP " + juce::String(idx + 1), juce::String(idx + 1));
        return;
    case RND: {
        proc.randomize((juce::uint32)juce::Time::getMillisecondCounter() * 2654435761u + (juce::uint32)i);
        message("DICE: " + juce::String(BA_RTGT_NAME[ba_list_index(P_RTGT, ba::toCore(P_RTGT, proc.value(P_RTGT)))]), "RND");
        return;
    }
    case ACC:
    case SLIDE: {
        auto &s = pt.seq[idx];
        const uint8_t f = mode == ACC ? BA_ACC : BA_SLD;
        s.fl = (uint8_t)(s.fl ^ f);
        if ((s.fl & f) && s.gate == 0) s.gate = 5;
        return;
    }
    default: break;
    }
    /* NORMAL, MOD, PITCH ENV and the rest: a step is switched or chosen */
    auto &s = pt.seq[idx];
    if (right || mode == MOD || mode == PENV) {
        selected = idx;
    } else if (s.gate == 0) {
        s.gate = 5;
        selected = idx;
        proc.previewNote(s.note);
    } else if (selected != idx) {
        selected = idx;
    } else {
        s.gate = 0;
        selected = -1;
        message("STEP " + juce::String(idx + 1) + " OFF", "OFF");
        return;
    }
    message("STEP " + juce::String(idx + 1) + " " + noteName(s.note) + " GATE " + juce::String(s.gate * 10) + "%", noteName(s.note));
}

void Panel::turnSelect(int n)
{
    auto &pt = proc.patch();
    auto stepParam = [&](int p) {
        int cur = juce::roundToInt(proc.value(p));
        proc.setValue(p, (float)(cur + n));
        touched(p);
    };
    switch (mode) {
    case PENV:
        editSel([n](ba_step &s) { int d = juce::jlimit(1, 9, BA_PE_DECAY(s.pe) + n); s.pe = (uint8_t)((s.pe & 0xF0) | d); });
        if (selected >= 0) message("PITCH ENV DECAY " + juce::String(BA_PE_DECAY(pt.seq[selected].pe)), juce::String(BA_PE_DECAY(pt.seq[selected].pe)));
        return;
    case SCALE: stepParam(P_ROOT); return;
    case ARP: stepParam(P_AOCT); return;
    case LFO: stepParam(P_LSYNC); return;
    case RND: stepParam(P_RAMT); return;
    case PLAYMODE:
        if (selected >= 0) {
            editSel([n](ba_step &s) { s.prob = (uint8_t)juce::jlimit(0, BA_NPROB - 1, (int)s.prob + n); });
            message("STEP " + juce::String(selected + 1) + " CHANCE " + BA_PROB_NAME[pt.seq[selected].prob], juce::String(BA_PROB_NAME[pt.seq[selected].prob]).substring(0, 3));
            return;
        }
        break;
    default: break;
    }
    if (selected >= 0) {
        editSel([n](ba_step &s) { s.gate = (uint8_t)juce::jlimit(0, 10, (int)s.gate + n); });
        const int gt = pt.seq[selected].gate;
        message("STEP " + juce::String(selected + 1) + " GATE " + (gt ? juce::String(gt * 10) + "%" : juce::String("OFF")), gt ? juce::String(gt * 10) : juce::String("OFF"));
        return;
    }
    stepParam(P_SHUFFLE);
}

void Panel::turnBack(int n)
{
    auto &pt = proc.patch();
    auto stepParam = [&](int p) {
        int cur = juce::roundToInt(proc.value(p));
        proc.setValue(p, (float)(cur + n));
        touched(p);
    };
    switch (mode) {
    case MOD:
        editSel([n](ba_step &s) { s.mod = (uint8_t)juce::jlimit(0, 127, (int)s.mod + n * 4); });
        if (selected >= 0) message("STEP " + juce::String(selected + 1) + " MOD " + juce::String((int)pt.seq[selected].mod - 64), juce::String((int)pt.seq[selected].mod - 64));
        return;
    case PENV:
        editSel([n](ba_step &s) { int d = juce::jlimit(0, 9, BA_PE_DEPTH(s.pe) + n); s.pe = (uint8_t)((d << 4) | (s.pe & 15)); });
        if (selected >= 0) message("PITCH ENV DEPTH " + juce::String(BA_PE_DEPTH(pt.seq[selected].pe)), juce::String(BA_PE_DEPTH(pt.seq[selected].pe)));
        return;
    case LAST: stepParam(P_LAST); return;
    case PLAYMODE: stepParam(P_PMODE); return;
    case TRANSP:
        for (auto &s : pt.seq) s.note = (uint8_t)juce::jlimit(12, 108, s.note + n);
        transp = juce::jlimit(-24, 24, transp + n);        /* (for the knob: how far it went, two octaves either way) */
        message(juce::String("PATTERN ") + (n > 0 ? "UP" : "DOWN"), n > 0 ? "UP" : "DN");
        return;
    case SCALE: stepParam(P_SCALE); return;
    case ARP: stepParam(P_ADIR); return;
    case LFO: stepParam(P_LSHAPE); return;
    case RND: stepParam(P_RTGT); return;
    default: break;
    }
    if (selected >= 0) {
        editSel([n](ba_step &s) { s.note = (uint8_t)juce::jlimit(12, 108, (int)s.note + n); if (s.gate == 0) s.gate = 5; });
        const int note = pt.seq[selected].note;
        proc.previewNote(note);
        message("STEP " + juce::String(selected + 1) + " " + noteName(note), noteName(note));
        return;
    }
    if (proc.hostPlaying.load()) {          /* (the DAW sets the tempo while it plays) */
        message("TEMPO FROM THE DAW", "DAW");
        return;
    }
    stepParam(ba::X_BPM);
}

/* where the encoders stand: what they set right now (by mode and chosen step), from end to end like a knob */
int Panel::encParam(int k)
{
    if (k == 0) {
        switch (mode) {
        case PENV: return -1;
        case SCALE: return P_ROOT;
        case ARP: return P_AOCT;
        case LFO: return P_LSYNC;
        case RND: return P_RAMT;
        default: return selected >= 0 ? -1 : (int)P_SHUFFLE;
        }
    }
    switch (mode) {
    case MOD: case PENV: case TRANSP: return -1;
    case LAST: return P_LAST;
    case PLAYMODE: return P_PMODE;
    case SCALE: return P_SCALE;
    case ARP: return P_ADIR;
    case LFO: return P_LSHAPE;
    case RND: return P_RTGT;
    default: return selected >= 0 || proc.hostPlaying.load() ? -1 : (int)ba::X_BPM;
    }
}
float Panel::encPosition(int k)
{
    auto &pt = proc.patch();
    auto nrm = [&](int p) { return (proc.value(p) - ba::minOf(p)) / juce::jmax(1.0f, ba::maxOf(p) - ba::minOf(p)); };
    const ba_step *s = selected >= 0 ? &pt.seq[selected] : nullptr;
    if (k == 0) {
        switch (mode) {
        case PENV: return s ? (BA_PE_DECAY(s->pe) - 1) / 8.0f : 0.5f;
        case SCALE: return nrm(P_ROOT);
        case ARP: return nrm(P_AOCT);
        case LFO: return nrm(P_LSYNC);
        case RND: return nrm(P_RAMT);
        case PLAYMODE: if (s) return (float)s->prob / (float)(BA_NPROB - 1); break;
        default: break;
        }
        return s ? (float)s->gate / 10.0f : nrm(P_SHUFFLE);
    }
    switch (mode) {
    case MOD: return s ? (float)s->mod / 127.0f : 0.5f;
    case PENV: return s ? BA_PE_DEPTH(s->pe) / 9.0f : 0.5f;
    case LAST: return nrm(P_LAST);
    case PLAYMODE: return nrm(P_PMODE);
    case TRANSP: return 0.5f + (float)transp / 48.0f;
    case SCALE: return nrm(P_SCALE);
    case ARP: return nrm(P_ADIR);
    case LFO: return nrm(P_LSHAPE);
    case RND: return nrm(P_RTGT);
    default: break;
    }
    if (s) return (float)(s->note - 12) / 96.0f;
    return proc.hostPlaying.load() ? (proc.bpmNow.load() - 30.0f) / 270.0f : nrm(ba::X_BPM);
}

/* REC: a key played lands on the step chosen, and the next one is chosen */
void Panel::midiRecord()
{
    const auto cnt = proc.midiNoteCount.load();
    if (cnt == midiSeen) return;
    midiSeen = cnt;
    if (!rec) return;
    if (selected < 0) selected = juce::jmax(0, proc.stepNow.load());
    const int note = proc.lastMidiNote.load();
    auto &s = proc.patch().seq[selected];
    s.note = (uint8_t)juce::jlimit(12, 108, note);
    if (s.gate == 0) s.gate = 5;
    message("REC STEP " + juce::String(selected + 1) + " " + noteName(note), noteName(note));
    const int len = ba_list_index(P_LAST, ba::toCore(P_LAST, proc.value(P_LAST))) + 1;
    selected = (selected + 1) % juce::jmax(1, len);
    page = selected / 16;
}

float Panel::stepLed(int i) const
{
    const auto &pt = const_cast<BaProcessor &>(proc).patch();
    const int idx = page * 16 + i;
    const bool bl = (blink / 5) % 2 == 0;
    if (shift) return 0.25f;                                /* (any of them: pick a function) */
    if (mode == PATTERN) return proc.getCurrentProgram() == i ? 1.0f : 0.0f;
    const int len = ba_list_index(P_LAST, ba::toCore(P_LAST, proc.value(P_LAST))) + 1;
    if (mode == LAST) return idx == len - 1 ? (bl ? 1.0f : 0.3f) : idx < len ? 0.25f : 0.0f;
    const auto &s = pt.seq[idx];
    float v = s.gate ? 0.45f : 0.0f;                         /* (active steps half lit, as on the hardware) */
    if (mode == ACC) v = (s.fl & BA_ACC) ? 1.0f : s.gate ? 0.12f : 0.0f;
    else if (mode == SLIDE) v = (s.fl & BA_SLD) ? 1.0f : s.gate ? 0.12f : 0.0f;
    else if (mode == MOD) v = s.gate ? 0.15f + 0.85f * std::abs((float)s.mod - 64.0f) / 63.0f : 0.0f;
    else if (mode == PENV) v = BA_PE_DEPTH(s.pe) ? 0.3f + 0.07f * (float)BA_PE_DEPTH(s.pe) : s.gate ? 0.1f : 0.0f;
    if (idx >= len) v *= 0.3f;
    if (idx == selected) v = bl ? 1.0f : 0.2f;
    if (proc.running.load() && proc.stepNow.load() == idx) v = s.gate ? 1.0f : 0.7f;
    return v;
}

juce::String Panel::segText()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (msgSeg.isNotEmpty() && now - msgAt < 1400) return msgSeg;
    if (lastTouched >= 0 && now - touchedAt < 1400) {
        float v = proc.value(lastTouched);
        if (ba::isList(lastTouched) || lastTouched == ba::G_STYLE) return ba::valueText(lastTouched, v).removeCharacters(" &").substring(0, 3);
        if (lastTouched == ba::X_BPM) return juce::String(juce::roundToInt(v));
        return juce::String(juce::roundToInt(v / juce::jmax(1.0f, ba::maxOf(lastTouched)) * 99.0f));
    }
    if (mode != NORMAL) return STEP_SEG[(int)mode - 1];
    if (proc.running.load()) return juce::String(proc.stepNow.load() + 1);
    return juce::String(juce::roundToInt(proc.bpmNow.load()));
}

void Panel::updateDisplays()
{
    const auto now = juce::Time::getMillisecondCounter();
    auto st = segText().toUpperCase();
    if (st.length() < 3) st = st.paddedLeft(' ', 3);
    if (st != seg.text) { seg.text = st; seg.repaint(); }
    juce::String l1 = juce::String(proc.getCurrentProgram() + 1).paddedLeft('0', 2) + " " + proc.patchName();
    juce::String sync = proc.hostPlaying.load() ? "DAW" : juce::String(juce::roundToInt(proc.bpmNow.load()));
    l1 = l1.substring(0, 16).paddedRight(' ', 20 - sync.length()) + sync;
    juce::String l2;
    if (msgDots.isNotEmpty() && now - msgAt < 2200) l2 = msgDots;
    else if (lastTouched >= 0 && now - touchedAt < 2200) {
        juce::String n = ba::paramName(lastTouched).toUpperCase(), v = ba::valueText(lastTouched, proc.value(lastTouched), proc.value(P_LSYNC) > 0.5f);
        l2 = n.substring(0, 19 - v.length()).paddedRight(' ', 20 - v.length()) + v;
    } else {
        l2 = juce::String("BAR ") + juce::String(page + 1) + (rec ? " REC" : "") + (proc.arpOn.load() ? " ARP" : "");
        if (proc.value(ba::G_ON) > 0.5f) l2 += " GROOVE";
    }
    l1 = l1.substring(0, 20); l2 = l2.substring(0, 20);
    if (l1 != dots.line1 || l2 != dots.line2) { dots.line1 = l1; dots.line2 = l2; dots.repaint(); }
}

void Panel::timerCallback()
{
    for (auto *e : enc) if (e) e->refresh();
    /* pictures from the background: the case at once, the parts' exact pictures twice a second while they come in */
    if (backgroundReady.load() != seenBackground) { seenBackground = !seenBackground; repaint(); }
    if (int gen = pictureGeneration().load(); gen != seenGeneration && ++pictureTicks >= 15) {
        seenGeneration = gen; pictureTicks = 0;
        for (auto *ch : getChildren()) ch->repaint();
    }
    if (int p = watch.poll(proc); p >= 0 && p < ba::NPARAM) touched(p);
    blink++;
    midiRecord();
    for (auto *c : controls) if (c->changed()) c->repaint();
    for (auto *b : pads) {
        float v = b->lit ? b->lit() : 0.0f;
        if (std::abs(v - b->shown) > 0.01f) { b->shown = v; b->repaint(); }
    }
    for (auto *l : leds) {
        float v = l->level ? juce::jlimit(0.0f, 1.0f, l->level()) : 0.0f;
        if (std::abs(v - l->shown) > 0.02f) { l->shown = v; l->repaint(); }
    }
    updateDisplays();
}

/* ------------------------------------------------------------------------- the static picture --- */
void Panel::paintBackground(juce::Graphics &g, const BgData &D)
{
    using namespace fb_art;
    auto &F = Fonts::get();
    g.fillAll(Colour(0xff08080a));
    /* the EXTRA strip: its own plate, a shade lighter; D.prints by the knobs */
    {
        std::vector<fb_art::Print> pr = { { { 300, 160 }, 9.0f, 0.5f, 31 }, { { 1050, 120 }, 8.5f, -0.4f, 32 }, { { 1450, 170 }, 9.0f, 1.0f, 33 } };
        auto plate = powderFace(W, H - HW_H, ART, STRIP, 0.9f, -2.2f);
        juce::ignoreUnused(pr);
        g.setOpacity(1.0f); g.drawImage(plate, juce::Rectangle<float>(0, EY, (float)W, (float)(H - HW_H)), juce::RectanglePlacement::stretchToFit);
        juce::ColourGradient sh(Colour(0xe0000000), 0, EY, Colour(0x00000000), 0, EY + 22.0f, false);
        g.setGradientFill(sh); g.fillRect(0.0f, EY, (float)W, 22.0f);
    }
    /* the case: the face, matte anodised; finger D.prints where hands go (the steps, the encoders, CUTOFF) */
    {
        auto loc = [](float x, float y) { return P2(PX(x) - FACE_X, PY(y) - FACE_Y); };
        std::vector<fb_art::Print> pr = { { loc(1250, 980), 10.0f, 0.6f, 11 }, { loc(700, 1215), 9.0f, -0.3f, 12 }, { loc(1900, 1215), 9.5f, 0.2f, 13 },
                                          { loc(2140, 620), 10.0f, 1.1f, 14 }, { loc(300, 1100), 9.0f, -0.8f, 15 } };
        auto fc = powderFace((int)FACE_W, (int)FACE_H, ART, FACE, 0.86f, -0.05f);
        juce::ignoreUnused(pr);
        juce::Path body;
        body.addRoundedRectangle(FACE_X, FACE_Y, FACE_W, FACE_H, 14.0f);
        g.saveState();
        g.reduceClipRegion(body);
        g.setOpacity(1.0f); g.drawImage(fc, juce::Rectangle<float>(FACE_X, FACE_Y, FACE_W, FACE_H), juce::RectanglePlacement::stretchToFit);
        /* the bent edges of the case: the top one catches the lamp, the bottom one falls away */
        juce::ColourGradient te(Colour(0x40ffffff), 0, FACE_Y, Colour(0x00ffffff), 0, FACE_Y + 10.0f, false);
        g.setGradientFill(te); g.fillRect(FACE_X, FACE_Y, FACE_W, 10.0f);
        juce::ColourGradient be(Colour(0x00000000), 0, FACE_Y + FACE_H - 14.0f, Colour(0xa0000000), 0, FACE_Y + FACE_H, false);
        g.setGradientFill(be); g.fillRect(FACE_X, FACE_Y + FACE_H - 14.0f, FACE_W, 14.0f);
        scratches(g, { FACE_X, FACE_Y, FACE_W, FACE_H }, 0x5C5Cu, Colour(0x18ffffff), Colour(0x20000000));
        g.restoreState();
        g.setColour(Colour(0x30ffffff)); g.drawRoundedRectangle(FACE_X + 0.5f, FACE_Y + 0.5f, FACE_W - 1.0f, FACE_H - 1.0f, 14.0f, 1.0f);
        /* the case's front below the face, in shadow */
        juce::ColourGradient fr(Colour(0xff1b1d21), 0, FACE_Y + FACE_H, Colour(0xff060607), 0, EY, false);
        g.setGradientFill(fr); g.fillRect(FACE_X + 6.0f, FACE_Y + FACE_H, FACE_W - 12.0f, EY - FACE_Y - FACE_H);
    }
    juce::Random rnd(0x51A7);
    auto ink = [&](float a) { return INK.withAlpha(juce::jlimit(0.0f, 1.0f, a)); };
    /* the rear sockets' arrows */
    {
        const float rearX[12] = { 222, 418, 615, 742, 940, 1225, 1422, 1552, 1680, 1808, 1937, 2243 };
        const int dir[12] = { 0, 0, 1, -1, 1, -1, -1, -1, 1, 1, 1, -1 };   /* 1 in (pointing down), -1 out */
        for (int i = 0; i < 12; i++) {
            P2 c = PP(rearX[i], 160);
            g.setColour(ink(0.9f));
            if (dir[i] == 0) {
                if (i == 1) { g.fillEllipse(c.x - 12.0f, c.y - 2.5f, 5.0f, 5.0f); g.fillRect(c.x + 9.0f, c.y - 4.0f, 1.8f, 8.0f); }
                else { g.drawEllipse(c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f, 1.4f); g.fillEllipse(c.x - 1.5f, c.y - 1.5f, 3.0f, 3.0f); }
                continue;
            }
            juce::Path t;
            float s = 4.5f * (float)dir[i];
            t.addTriangle(c.x - 4.5f, c.y - s * 0.6f, c.x + 4.5f, c.y - s * 0.6f, c.x, c.y + s * 0.6f);
            g.fillPath(t);
        }
    }
    /* the name: neon tubes (Monoton), lit in the one light colour; standing off the panel, glowing on it */
    {
        auto f = juce::Font(juce::FontOptions(F.neon).withHeight(116.0f)).withExtraKerningFactor(0.05f);
        juce::GlyphArrangement ga;
        ga.addLineOfText(f, "BA-55", 0.0f, 0.0f);
        juce::Path tp;
        ga.createPath(tp);
        auto tb = tp.getBounds();
        tp.applyTransform(juce::AffineTransform::translation(-tb.getCentreX(), -tb.getCentreY()).translated(PX(1253), PY(300)));
        const auto box = tp.getBounds().expanded(44.0f);
        /* a soft copy of the tubes: drawn small, blurred, laid on stretched (a wide glow costs little that way) */
        auto soft = [&](const juce::Path &p, float down, int radius, juce::Point<float> off) {
            const int w = juce::jmax(4, (int)(box.getWidth() / down)), h = juce::jmax(4, (int)(box.getHeight() / down));
            juce::Image im(juce::Image::SingleChannel, w, h, true, juce::SoftwareImageType());
            {
                juce::Graphics gg(im);
                gg.setColour(juce::Colours::white);
                gg.fillPath(p, juce::AffineTransform::translation(off.x - box.getX(), off.y - box.getY()).scaled(1.0f / down));
            }
            juce::ImageConvolutionKernel k(radius * 2 + 1);
            k.createGaussianBlur((float)radius);
            k.applyToImage(im, im, im.getBounds());
            return im;
        };
        auto lay = [&](const juce::Image &im, juce::Colour c) {
            g.setColour(c);
            g.drawImage(im, box, juce::RectanglePlacement::stretchToFit, true);
        };
        lay(soft(tp, 3.0f, 2, { 3.0f, 6.0f }), Colour(0x99000000));          /* the tubes' shadow on the panel */
        lay(soft(tp, 4.0f, 6, {}), LIT.withAlpha(0.6f));                      /* light thrown on the panel */
        lay(soft(tp, 2.0f, 3, {}), LIT.withAlpha(0.85f));                     /* the halo round the glass */
        /* the glass: cyan at the rim, hot near-white at the core; neon is never quite even along a tube */
        g.setColour(LIT.withMultipliedBrightness(0.9f));
        g.fillPath(tp);
        {
            juce::ColourGradient cg(Colour(0xffe9fdff), box.getX(), 0.0f, Colour(0xffc9f7ff), box.getRight(), 0.0f, false);
            cg.addColour(0.27, Colour(0xfff7ffff));
            cg.addColour(0.55, Colour(0xffbff4ff));
            cg.addColour(0.81, Colour(0xffeefdff));
            g.setGradientFill(cg);
            g.setOpacity(0.72f);
            g.fillPath(tp, juce::AffineTransform::scale(1.0f, 0.985f, box.getCentreX(), box.getCentreY()));
            g.setOpacity(1.0f);
        }
        lay(soft(tp, 1.0f, 1, {}), Colour(0x55ffffff));                       /* the bloom of the core */
    }
    /* the D.scales: a fine comb all round, longer ticks every 29 degrees */
    for (auto &s : D.scales) {
        const int fine = s.mini ? 0 : 84, major = s.ticks;
        g.setColour(ink(0.6f));
        for (int i = 0; i <= fine; i++) {
            float a = -SWEEP + 2.0f * SWEEP * (float)i / (float)fine;
            float r0 = s.r - 6.0f, r1 = s.r;
            g.drawLine(s.c.x + std::sin(a) * r0, s.c.y - std::cos(a) * r0, s.c.x + std::sin(a) * r1, s.c.y - std::cos(a) * r1, 0.8f);
        }
        g.setColour(ink(0.95f));
        for (int i = 0; i < major; i++) {
            float a = -SWEEP + 2.0f * SWEEP * (float)i / (float)(major - 1);
            float r0 = s.r - (s.mini ? 4.0f : 6.0f), r1 = s.r + (s.mini ? 3.0f : 9.0f);
            g.drawLine(s.c.x + std::sin(a) * r0, s.c.y - std::cos(a) * r0, s.c.x + std::sin(a) * r1, s.c.y - std::cos(a) * r1, s.mini ? 1.1f : 1.5f);
        }
    }
    /* the WAVE toggle's three shapes */
    {
        g.setColour(ink(0.92f));
        const float x = PX(1117), w = 15.0f, h = 9.0f;
        auto shape = [&](float y, int k) {
            juce::Path p;
            if (k == 0) { p.startNewSubPath(x - w, y + h * 0.5f); p.lineTo(x - w, y - h * 0.5f); p.lineTo(x, y - h * 0.5f); p.lineTo(x, y + h * 0.5f); p.lineTo(x + w, y + h * 0.5f); p.lineTo(x + w, y - h * 0.5f); }
            else if (k == 1) { p.startNewSubPath(x - w, y + h * 0.5f); p.lineTo(x - w, y - h * 0.5f); p.lineTo(x, y + h * 0.5f); p.lineTo(x, y - h * 0.5f); p.lineTo(x + w, y + h * 0.5f); }
            else { p.startNewSubPath(x - w, y + h * 0.5f); p.lineTo(x - w * 0.5f, y - h * 0.5f); p.lineTo(x, y + h * 0.5f); p.lineTo(x + w * 0.5f, y - h * 0.5f); p.lineTo(x + w, y + h * 0.5f); }
            g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::mitered));
        };
        shape(PY(467), 0); shape(PY(522), 1); shape(PY(577), 2);
    }
    /* the step buttons' frames: an outline; every fourth a light square (the beats) */
    for (int i = 0; i < 16; i++) {
        auto r = juce::Rectangle<float>(0, 0, 82, 78).withCentre({ stepX(i), STEP_Y });
        if (i % 4 == 0) {
            juce::ColourGradient lf(Colour(0xffdcdad6), r.getX(), r.getY(), Colour(0xffb9b6b1), r.getRight(), r.getBottom(), false);
            g.setGradientFill(lf); g.fillRoundedRectangle(r, 4.0f);
            g.setColour(Colour(0x30000000)); g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
        } else {
            g.setColour(ink(0.78f)); g.drawRoundedRectangle(r, 4.0f, 1.5f);
        }
    }
    /* SHIFT's box, the transport's signs, BAR's arrows */
    {
        g.setColour(ink(0.9f));
        auto sb = juce::Rectangle<float>(0, 0, 72, 21).withCentre(PP(226, 1089));
        g.drawRect(sb, 1.4f);
        const P2 pl = PP(362, 1089), st = PP(498, 1089), rc = PP(636, 1089);
        juce::Path tri; tri.addTriangle(pl.x - 6, pl.y - 8, pl.x - 6, pl.y + 8, pl.x + 9, pl.y);
        g.strokePath(tri, juce::PathStrokeType(1.6f));
        g.drawRect(juce::Rectangle<float>(0, 0, 15, 15).withCentre(st), 1.6f);
        g.drawEllipse(juce::Rectangle<float>(0, 0, 16, 16).withCentre(rc), 1.6f);
        for (int k = 0; k < 2; k++) {
            P2 c = PP(k ? 2004.0f : 1870.0f, 1089);
            juce::Path a;
            float s = k ? 1.0f : -1.0f;
            a.addTriangle(c.x - 4.0f * s, c.y - 5.0f, c.x - 4.0f * s, c.y + 5.0f, c.x + 5.0f * s, c.y);
            g.fillPath(a);
        }
    }
    /* the EXTRA strip's heads: the name in a gap of a fine line */
    for (auto &b : D.boxes) {
        auto hf = F.print(14.0f);
        float tw = juce::GlyphArrangement::getStringWidth(hf, b.name);
        float cx = b.tab.getCentreX(), hy = b.tab.getCentreY();
        g.setColour(ink(0.5f));
        g.drawLine(b.area.getX() + 4, hy, cx - tw * 0.5f - 12, hy, 1.0f);
        g.drawLine(cx + tw * 0.5f + 12, hy, b.area.getRight() - 4, hy, 1.0f);
        g.setColour(ink(0.95f)); g.setFont(hf);
        g.drawText(b.name, juce::Rectangle<float>(cx - tw * 0.5f - 6, hy - 10, tw + 12, 20), juce::Justification::centred);
    }
    /* all the print, each a hair different in how much ink it got */
    for (auto &p : D.prints) {
        g.setColour(ink(0.88f + 0.12f * rnd.nextFloat()));
        if (p.strip) {
            g.setFont(F.small(p.h + 1.0f));
            g.drawFittedText(p.text, p.r.toNearestInt(), juce::Justification::centred, 1, 0.8f);
            continue;
        }
        /* (Michroma has one weight: the ink spreads a hair, as screen print does) */
        auto f = F.print(p.h * 1.08f);
        juce::GlyphArrangement ga;
        float tw = juce::GlyphArrangement::getStringWidth(f, p.text), sx = juce::jmin(1.0f, p.r.getWidth() / juce::jmax(1.0f, tw));
        ga.addLineOfText(f, p.text, 0.0f, 0.0f);
        juce::Path tp;
        ga.createPath(tp);
        auto tb = tp.getBounds();
        auto tr = juce::AffineTransform::translation(-tb.getCentreX(), -tb.getCentreY()).scaled(sx, 1.0f).translated(p.r.getCentreX(), p.r.getCentreY());
        g.fillPath(tp, tr);
        g.strokePath(tp, juce::PathStrokeType(0.55f), tr);
    }
    /* the model, bottom left; the maker, bottom right (the real D.tag) */
    g.setFont(F.print(22.0f).withExtraKerningFactor(0.3f));
    g.setColour(ink(0.94f));
    g.drawText("BASS MACHINE", juce::Rectangle<float>(PX(180), PY(1300), 300.0f, 34.0f), juce::Justification::centredLeft);
    if (D.tag.isValid()) {
        auto r = juce::Rectangle<float>(PX(1960), PY(1300), 270.0f, 32.0f);
        g.setOpacity(0.92f);
        g.drawImage(D.tag, r, juce::RectanglePlacement::xRight | juce::RectanglePlacement::yMid);
        g.setOpacity(1.0f);
    }
    /* dust: fine specks on the metal, only between the parts (none on a knob, a button, a display) */
    {
        juce::Random dr(0xD057);
        for (int i = 0; i < 260; ++i) {
            P2 q(FACE_X + 12.0f + dr.nextFloat() * (FACE_W - 24.0f), FACE_Y + 12.0f + dr.nextFloat() * ((float)H - FACE_Y - 30.0f));
            if (q.y > FACE_Y + FACE_H - 6.0f && q.y < EY + 24.0f) continue;
            bool clear = true;
            for (auto &pr : D.parts)
                if (pr.expanded(3.0f).contains(q)) { clear = false; break; }
            if (!clear) continue;
            float sz = 0.5f + dr.nextFloat() * (dr.nextFloat() < 0.1f ? 1.4f : 0.6f);
            g.setColour(Colour::fromFloatRGBA(0.78f, 0.76f, 0.72f, 0.18f + 0.25f * dr.nextFloat()));
            g.fillEllipse(q.x, q.y, sz, sz * (0.7f + 0.3f * dr.nextFloat()));
        }
    }
    /* screws: the case's front corners, the strip's */
    screw(g, { FACE_X + 70.0f, EY - 8.0f }, 4.5f, 51, true);
    screw(g, { FACE_X + FACE_W - 70.0f, EY - 8.0f }, 4.5f, 52, true);
    for (float x : { 12.0f, (float)W - 12.0f })
        for (float y : { EY + 16.0f, (float)H - 14.0f }) screw(g, { x, y }, 5.0f, (juce::uint32)(x + y), true);
}

/* the picture is the same for every window: made once in the background (the first window shows the bare case for a
   moment instead of making the host wait), kept while an editor is open */
void Panel::startBackground()
{
    if (backgroundStarted.exchange(true)) return;
    auto data = std::make_shared<BgData>();
    data->prints = prints; data->scales = scales; data->boxes = boxes; data->tag = tag;
    for (auto *ch : getChildren()) data->parts.push_back(ch->getBounds().toFloat());
    Fonts::get();
    picturePool().addJob([data] {
        auto *img = new juce::Image(juce::Image::RGB, (int)(W * ART), (int)(H * ART), true, juce::SoftwareImageType());
        {
            juce::Graphics bg(*img);
            bg.addTransform(juce::AffineTransform::scale(ART));
            paintBackground(bg, *data);
        }
        backgroundCache = img;
        backgroundReady.store(true);
        pictureGeneration().fetch_add(1);
    });
}
void Panel::paint(juce::Graphics &g)
{
    if (!backgroundReady.load()) { g.fillAll(FACE); return; }
    g.setOpacity(1.0f);
    *backgroundCache = onCard(*backgroundCache);
    g.drawImage(*backgroundCache, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}
static void releaseBackground();
static void releasePictures();
static void releaseBackground()
{
    delete backgroundCache; backgroundCache = nullptr;
    backgroundReady.store(false); backgroundStarted.store(false);
}
static void releasePictures() { KnobPictures::release(); pictureCache().clear(); padCache().clear(); }

std::vector<szoom::Section> Panel::zoomSections() const
{
    std::vector<szoom::Section> v;
    for (auto &b : boxes) v.push_back({ b.area, b.tab });
    return v;
}

/* --------------------------------------------------------------------------------------- editor --- */
BaEditor::BaEditor(BaProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    const double W = ba_ui::Panel::W, H = ba_ui::Panel::H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const double fit = juce::jlimit(0.3, 1.5, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90) / H));
    /* the first time: at most 100 % and 70 % of the screen (a host's own frame goes round it: FL Studio) */
    const double first = juce::jmin(1.0, 0.7 * area.getWidth() / W, 0.7 * area.getHeight() / H);
    const double kept = (double)proc.uiScale.load();
    double s = kept > 0.1 ? kept : winsize::last(first);
    s = juce::jlimit(0.3, fit, s);
    addAndMakeVisible(panel);
    zoom.setSections(panel.zoomSections());
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(W / H);
    setResizeLimits((int)(W * 0.3), (int)(H * 0.3), (int)(W * fit), (int)(H * fit));
    ready = true;
    setSize((int)std::lround(W * s), (int)std::lround(H * s));
    addAndMakeVisible(help);
    help.withZoom(true);
    help.place(0.975f, 0.035f, 0.02f);
    swtd::fitToScreen(*this);
    tips.setFinder([this](juce::Component &c, juce::Point<int>) -> swtd::Found {
        swtd::Found f;
        if (auto *k = dynamic_cast<ba_ui::Control *>(&c)) f.param = proc.param(k->index());
        else if (c.getName().isNotEmpty()) f.label = c.getName();
        return f;
    });
}

BaEditor::~BaEditor() { winsize::remember((double)proc.uiScale.load()); }

void BaEditor::resized()
{
    help.place(0.975f, 0.035f, 0.02f);
    zoom.resized();
    if (ready) proc.uiScale.store((float)getWidth() / (float)ba_ui::Panel::W);
}

namespace { struct UiKeep {
    juce::SharedResourcePointer<ba_ui::UiResources> r0;
};

} // namespace

juce::AudioProcessorEditor *BaProcessor::createEditor() {
    /* the drawn panel (knobs, keys, textures) kept while the plugin is loaded, not only while a window is open:
       closing and opening the editor draws nothing again (freed with this instance, on the message thread) */
    if (!uiKeep) uiKeep = std::make_shared<UiKeep>(); return new BaEditor(*this); }

void ba_ui::waitForPictures() { while (pool != nullptr && pool->getNumJobs() > 0) juce::Thread::sleep(20); }
