/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
#include "Art.h"
#include <cmath>
#include <functional>
#include <map>
#include <thread>
#include "../common/SwtdPicture.h"

using juce::Colour;
using juce::Image;
using P2 = juce::Point<float>;

namespace {
constexpr float PI = 3.14159265f;

inline juce::uint32 hash2(int x, int y, juce::uint32 seed)
{
    juce::uint32 h = (juce::uint32)x * 374761393u + (juce::uint32)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hf(juce::uint32 h) { return (float)(h & 0xffffff) / 16777216.0f; }
float vnoise(float x, float y, juce::uint32 seed)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    float a = hf(hash2(xi, yi, seed)), b = hf(hash2(xi + 1, yi, seed)), c = hf(hash2(xi, yi + 1, seed)), d = hf(hash2(xi + 1, yi + 1, seed));
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
inline float smooth(float a, float b, float x) { float t = juce::jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline juce::uint8 c8(float v) { return (juce::uint8)juce::jlimit(0, 255, (int)std::lround(v)); }

struct Rng {
    juce::uint32 s;
    explicit Rng(juce::uint32 seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; next(); next(); }
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; }
    float bi() { return next() * 2.0f - 1.0f; }
};

struct V3 { float x, y, z; };
inline V3 norm3(V3 a) { float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return { a.x / l, a.y / l, a.z / l }; }
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross3(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

/* rows of an image, shared out over the cores */
void parallelRows(int H, const std::function<void(int, int)> &band)
{
    int n = juce::jlimit(1, 16, (int)std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (int t = 1; t < n; t++) pool.emplace_back(band, H * t / n, H * (t + 1) / n);
    band(0, H / n);
    for (auto &th : pool) th.join();
}

/* a fingerprint's oil at a point: 0 .. 1, its ridges in it */
float oilAt(const std::vector<fb_art::Print> &prints, float fx, float fy)
{
    float oil = 0;
    for (auto &pr : prints) {
        float dx = fx - pr.at.x, dy = fy - pr.at.y;
        if (dx * dx + dy * dy > pr.size * pr.size * 2.2f) continue;
        float ca = std::cos(pr.angle), sa = std::sin(pr.angle);
        float u = (dx * ca + dy * sa) / pr.size, v = (-dx * sa + dy * ca) / (pr.size * 1.3f);
        float rr = u * u + v * v;
        if (rr > 1.2f) continue;
        float m = (1.0f - smooth(0.5f, 1.15f, rr)) * (0.55f + 0.45f * vnoise(fx * 0.4f, fy * 0.4f, pr.seed));
        float rad = std::sqrt(u * u + v * v * 0.8f) * pr.size;
        float ridge = 0.5f + 0.5f * std::sin(rad * 11.0f + 1.3f * vnoise(fx * 0.6f, fy * 0.6f, pr.seed + 1) + std::atan2(v, u) * 0.3f);
        oil = std::max(oil, m * (0.35f + 0.65f * ridge));
    }
    return oil;
}

void dust(juce::Graphics &g, float w, float h, juce::uint32 seed, float density, juce::Colour c)
{
    Rng r(seed);
    int n = (int)(w * h / density);
    for (int k = 0; k < n; k++) {
        float x = r.next() * w, y = r.next() * h, s = 0.2f + r.next() * r.next() * 0.95f;
        if (r.next() > 0.45f + 0.55f * y / h) continue;               /* (more toward the bottom) */
        g.setColour(c.withAlpha(0.10f + 0.35f * r.next()));
        g.fillEllipse(x, y, s, s * (0.7f + 0.5f * r.next()));
    }
    for (int k = 0; k < n / 45; k++) {                                /* lint */
        float x = r.next() * w, y = r.next() * h, a = r.next() * 2 * PI, len = 3.0f + r.next() * 9.0f;
        juce::Path p;
        p.startNewSubPath(x, y);
        p.quadraticTo(x + std::cos(a) * len * 0.5f + r.bi() * 2, y + std::sin(a) * len * 0.5f + r.bi() * 2,
                      x + std::cos(a + r.bi() * 0.6f) * len, y + std::sin(a + r.bi() * 0.6f) * len);
        g.setColour(c.withAlpha(0.12f + 0.14f * r.next()));
        g.strokePath(p, juce::PathStrokeType(0.18f + 0.15f * r.next()));
    }
}

std::map<juce::uint64, Image> *imgCache = nullptr;
std::map<juce::uint64, fb_art::KnobImages> *knobCache = nullptr;

void copyOut(Image &img, const std::vector<juce::PixelARGB> &px, int W, int H)
{
    Image::BitmapData bd(img, Image::BitmapData::writeOnly);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            auto &q = px[(size_t)y * (size_t)W + (size_t)x];
            bd.setPixelColour(x, y, Colour(q.getRed(), q.getGreen(), q.getBlue(), q.getAlpha()));
        }
}

/* the lamp seen from a point: its direction, the half vector toward the eye, its strength there */
struct Lit { V3 l, eye, hv; float att; };
Lit litAt(float px, float py)
{
    const auto &L = fb_art::LAMP;
    V3 lw = { L.lx - px, L.ly - py, L.lz };
    float dist = std::sqrt(dot3(lw, lw));
    V3 l = { lw.x / dist, lw.y / dist, lw.z / dist }, eye = norm3({ L.vx - px, L.vy - py, L.vz });
    return { l, eye, norm3({ l.x + eye.x, l.y + eye.y, l.z + eye.z }), (L.lz * L.lz) / (dist * dist) * 0.65f + 0.35f };
}
} // namespace

namespace fb_art {

/* the lamp over the top left, in front of the panel; the eye in front of its middle */
const Light LAMP = { 600.0f, 140.0f, 1000.0f, 938.0f, 600.0f, 2600.0f };

void releaseCaches()
{
    delete imgCache; imgCache = nullptr;
    delete knobCache; knobCache = nullptr;
}

/* ---------------------------------------------------------------------------- ground metal --- */
Image groundMetal(int w, int h, float scale, Colour base, juce::uint32 seed, float ox, float oy,
                  const std::vector<juce::Rectangle<float>> &wear, const std::vector<Print> &prints)
{
    const int W = (int)std::lround((float)w * scale), H = (int)std::lround((float)h * scale);
    Image img = swtd::picture(Image::ARGB, W, H, false);
    const float br = base.getFloatRed() * 255, bg = base.getFloatGreen() * 255, bb = base.getFloatBlue() * 255;
    /* the grinding: lines along x, long and short, deep and shallow */
    auto streak = [seed](float fx, float fy) {
        return 0.45f * vnoise(fx * 0.0032f + 13.0f, fy * 1.6f, seed) + 0.3f * vnoise(fx * 0.011f, fy * 4.1f, seed + 1)
             + 0.25f * vnoise(fx * 0.045f, fy * 9.3f, seed + 2);
    };
    std::vector<juce::PixelARGB> px((size_t)W * (size_t)H);
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; y++)
            for (int x = 0; x < W; x++) {
                float fx = ((float)x + 0.5f) / scale, fy = ((float)y + 0.5f) / scale;
                float s0 = streak(fx, fy), e = 0.25f;
                float sy = (streak(fx, fy + e) - s0) / e;
                /* polished where hands go: the grinding worn flatter, a little brighter */
                float pol = 0;
                for (auto &r : wear) {
                    if (fx < r.getX() - 30 || fx > r.getRight() + 30 || fy < r.getY() - 30 || fy > r.getBottom() + 30) continue;
                    float dx = std::max({ r.getX() - fx, 0.0f, fx - r.getRight() }), dy = std::max({ r.getY() - fy, 0.0f, fy - r.getBottom() });
                    pol = std::max(pol, 1.0f - smooth(0.0f, 30.0f, std::sqrt(dx * dx + dy * dy)));
                }
                if (pol > 0) pol *= 0.4f + 0.6f * vnoise(fx * 0.06f, fy * 0.06f, seed + 5);
                float oil = prints.empty() ? 0.0f : oilAt(prints, fx, fy);
                V3 n = norm3({ 0.0f, -sy * 0.05f * (1.0f - 0.6f * pol), 1.0f });
                Lit L = litAt(fx + ox, fy + oy);
                float nl = std::max(0.0f, dot3(n, L.l)), nv = std::max(0.05f, dot3(n, L.eye));
                /* Ward's anisotropic reflection: sharp along the grinding, drawn out across it */
                V3 T = norm3({ 1.0f, 0.0f, -n.x }), B = cross3(n, T);
                float hn = std::max(0.05f, dot3(L.hv, n)), ht = dot3(L.hv, T), hb = dot3(L.hv, B);
                float aT = 0.035f + 0.02f * s0, aB = (0.26f + 0.1f * (s0 - 0.5f)) * (1.0f - 0.35f * pol);
                float ward = std::exp(-((ht / aT) * (ht / aT) + (hb / aB) * (hb / aB)) / (hn * hn)) / (4.0f * PI * aT * aB * std::sqrt(std::max(1e-3f, nl * nv)));
                float spec = (0.045f + 0.03f * pol) * (1.0f - 0.55f * oil) * ward * nl * L.att;
                spec *= juce::jlimit(0.15f, 1.6f, 0.4f + 1.8f * (s0 - 0.35f) + 0.6f * (vnoise(fx * 0.02f, fy * 0.9f, seed + 9) - 0.5f));   /* (broken up by the grinding) */
                spec += oil * 0.35f * std::pow(hn, 140.0f) * L.att;          /* (oil: a little mirror of its own) */
                spec = 0.6f * spec / (1.0f + 0.9f * spec);                       /* (bright, never burnt out) */
                float slow = (vnoise(fx * 0.004f, fy * 0.004f, seed + 3) - 0.5f) * 0.06f;
                float k = (0.93f + 0.16f * (s0 - 0.5f) + slow) * (0.62f + 0.36f * nl * L.att) * (1.0f - 0.05f * oil) * (1.0f + 0.05f * pol);
                float s255 = spec * 255.0f;
                px[(size_t)y * (size_t)W + (size_t)x] = juce::PixelARGB(255, c8(br * k + s255), c8(bg * k + s255 * 0.98f), c8(bb * k + s255 * 0.93f));
            }
    });
    copyOut(img, px, W, H);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(scale));
    dust(g, (float)w, (float)h, seed * 31u + 7u, 900.0f, Colour(0xffefece4));
    return img;
}

/* ----------------------------------------------------------------------------- powder coat --- */
Image powderCoat(int w, int h, float scale, Colour base, juce::uint32 seed, float ox, float oy, const std::vector<Print> &prints)
{
    const int W = (int)std::lround((float)w * scale), H = (int)std::lround((float)h * scale);
    Image img = swtd::picture(Image::ARGB, W, H, false);
    const float br = base.getFloatRed() * 255, bg = base.getFloatGreen() * 255, bb = base.getFloatBlue() * 255;
    auto peel = [seed](float fx, float fy) {
        return 0.55f * vnoise(fx * 1.3f, fy * 1.3f, seed) + 0.3f * vnoise(fx * 3.1f, fy * 3.1f, seed + 11) + 0.15f * vnoise(fx * 7.3f, fy * 7.3f, seed + 17);
    };
    std::vector<juce::PixelARGB> px((size_t)W * (size_t)H);
    parallelRows(H, [&](int y0, int y1) {
        const float e = 0.5f / scale;
        for (int y = y0; y < y1; y++)
            for (int x = 0; x < W; x++) {
                float fx = ((float)x + 0.5f) / scale, fy = ((float)y + 0.5f) / scale;
                float h0 = peel(fx, fy), hx = (peel(fx + e, fy) - h0) / e, hy = (peel(fx, fy + e) - h0) / e;
                V3 n = norm3({ -hx * 0.055f, -hy * 0.055f, 1.0f });
                float gu = fx * 0.8f + fy * 0.6f, gv = -fx * 0.6f + fy * 0.8f;
                float gloss = 0.5f * vnoise(gu * 0.012f, gv * 0.017f, seed + 21) + 0.5f * vnoise(gu * 0.031f + 7.3f, gv * 0.029f, seed + 22);
                gloss = 0.3f + 0.6f * smooth(0.3f, 0.8f, gloss);
                float oil = prints.empty() ? 0.0f : oilAt(prints, fx, fy);
                Lit L = litAt(fx + ox, fy + oy);
                float diff = std::max(0.0f, dot3(n, L.l)), nh = std::max(0.0f, dot3(n, L.hv));
                float spec = (0.03f + 0.12f * gloss * gloss + 0.45f * oil) * std::pow(nh, 18.0f + 90.0f * gloss + 280.0f * oil) * L.att + 0.04f * std::pow(nh, 7.0f) * L.att;
                float k = (0.62f + 0.5f * diff * L.att) + (h0 - 0.5f) * 0.05f;
                float s255 = spec * 255.0f;
                px[(size_t)y * (size_t)W + (size_t)x] = juce::PixelARGB(255, c8(br * k + s255), c8(bg * k + s255 * 0.97f), c8(bb * k + s255 * 0.9f));
            }
    });
    copyOut(img, px, W, H);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(scale));
    dust(g, (float)w, (float)h, seed * 13u + 5u, 1500.0f, Colour(0xffbdbab2));
    return img;
}

/* -------------------------------------------------------------------------------------- oak --- */
Image woodCheek(int w, int h, float scale, bool right, float ox)
{
    const int W = (int)std::lround((float)w * scale), H = (int)std::lround((float)h * scale);
    Image img = swtd::picture(Image::ARGB, W, H, true);
    const juce::uint32 seed = right ? 0x0A11u : 0x0A12u;
    std::vector<juce::PixelARGB> px((size_t)W * (size_t)H);
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; y++)
            for (int x = 0; x < W; x++) {
                float fx = ((float)x + 0.5f) / scale, fy = ((float)y + 0.5f) / scale;
                float t = right ? 1.0f - fx / (float)w : fx / (float)w;          /* 0 the outside, 1 against the panel */
                const float rr = 16.0f;                                         /* the rounded corners */
                float cx = juce::jlimit(rr, (float)w - rr, fx), cy = juce::jlimit(rr, (float)h - rr, fy);
                float dc = std::hypot(fx - cx, fy - cy);
                if (dc > rr) { px[(size_t)y * (size_t)W + (size_t)x] = juce::PixelARGB(0, 0, 0, 0); continue; }
                float alpha = juce::jlimit(0.0f, 1.0f, (rr - dc) * scale + 0.5f);
                /* the grain: straight fine lines down the board, drifting a little, wider bands, the pores */
                float drift = 3.5f * vnoise(fx * 0.012f, fy * 0.004f, seed) + 1.2f * std::sin(fy * 0.009f + fx * 0.05f);
                float u = fx + drift;
                float gr = 0.55f * vnoise(u * 0.45f, fy * 0.0022f, seed + 3) + 0.3f * vnoise(u * 1.4f, fy * 0.007f, seed + 4)
                         + 0.15f * vnoise(u * 4.5f, fy * 0.03f, seed + 5);
                float lines = smooth(0.52f, 0.78f, gr) * 0.8f + 0.2f * smooth(0.6f, 0.9f, vnoise(u * 2.6f, fy * 0.012f, seed + 6));
                float bands = vnoise(u * 0.12f, fy * 0.004f, seed + 1);
                float pore = smooth(0.78f, 0.95f, vnoise(u * 3.0f, fy * 0.35f, seed + 2)) * smooth(0.4f, 0.7f, bands);
                float dark = 0.34f * lines + 0.2f * bands + 0.32f * pore;
                /* the profile: rounded at both edges (its normal across x) */
                const float edge = 0.14f;
                float sl = t < edge ? -(1.0f - t / edge) * 1.6f : t > 1.0f - edge ? (t - (1.0f - edge)) / edge * 1.6f : 0.0f;
                if (right) sl = -sl;
                V3 n = norm3({ -sl, 0.0f, 1.0f });
                Lit L = litAt(fx + ox, fy);
                float diff = std::max(0.0f, dot3(n, L.l)), nh = std::max(0.0f, dot3(n, L.hv));
                /* the varnish: worn in patches, so the lamp shows in it only here and there */
                float varnish = smooth(0.35f, 0.75f, vnoise(fx * 0.05f, fy * 0.012f, seed + 7)) * (1.0f - 0.6f * pore);
                float spec = (0.05f + 0.45f * varnish) * std::pow(nh, 25.0f + 140.0f * varnish) * L.att;
                float k = (0.42f + 0.66f * diff * L.att) * (t > 0.96f ? 0.55f : 1.0f);
                float r = (204.0f - 118.0f * dark) * k + spec * 255.0f;
                float g = (132.0f - 86.0f * dark) * k + spec * 240.0f;
                float b = (62.0f - 42.0f * dark) * k + spec * 205.0f;
                px[(size_t)y * (size_t)W + (size_t)x] = juce::PixelARGB(c8(alpha * 255.0f), c8(r), c8(g), c8(b));
            }
    });
    copyOut(img, px, W, H);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(scale));
    Rng r(seed);
    for (int i = 0; i < 6; i++) {                                     /* dents and scuffs from being carried around */
        float x = (float)w * (0.2f + 0.6f * r.next()), y = (float)h * r.next(), s = 0.8f + r.next() * 2.0f;
        g.setColour(Colour(0x38180c04)); g.fillEllipse(x - s, y - s * 0.6f, 2 * s, 1.2f * s);
        g.setColour(Colour(0x18ffffff)); g.fillEllipse(x - s * 0.6f, y - s * 0.9f, s, s * 0.5f);
    }
    for (int i = 0; i < 4; i++) {
        float x = (float)w * (0.15f + 0.7f * r.next()), y = (float)h * r.next(), len = 6.0f + r.next() * 22.0f;
        g.setColour(Colour(0x22ffe8c8)); g.drawLine(x, y, x + r.bi() * 4.0f, y + len, 0.4f);
    }
    juce::ColourGradient top(Colour(0x55000000), 0, 0, Colour(0x00000000), 0, 14, false);
    g.setGradientFill(top); g.fillRect(0, 0, w, 14);
    juce::ColourGradient bot(Colour(0x00000000), 0, (float)h - 20, Colour(0x80000000), 0, (float)h, false);
    g.setGradientFill(bot); g.fillRect(0.0f, (float)h - 20, (float)w, 20.0f);
    return img;
}

void scratches(juce::Graphics &g, juce::Rectangle<float> a, juce::uint32 seed, Colour light, Colour dark)
{
    Rng r(seed);
    for (int i = 0, n = 30 + (int)(r.next() * 14.0f); i < n; i++) {
        float x = a.getX() + r.next() * a.getWidth(), y = a.getY() + r.next() * a.getHeight();
        float len = 4.0f + r.next() * r.next() * 46.0f, an = r.bi() * 0.9f + (r.next() < 0.6f ? 0.0f : 1.57f);
        float x2 = x + std::cos(an) * len, y2 = y + std::sin(an) * len;
        g.setColour(light.withMultipliedAlpha(0.35f + 0.65f * r.next()));
        g.drawLine(x, y, x2, y2, 0.3f);
        g.setColour(dark.withMultipliedAlpha(0.5f));
        g.drawLine(x, y + 0.35f, x2, y2 + 0.35f, 0.25f);
    }
}

/* ------------------------------------------------------------------------------------ knobs --- */
KnobImages knob(float d, P2 at, juce::uint32 variant, float scale)
{
    if (knobCache == nullptr) knobCache = new std::map<juce::uint64, KnobImages>();
    juce::uint64 key = ((juce::uint64)(int)(scale * 4) << 56) ^ ((juce::uint64)(int)(d * 10) << 40) ^ ((juce::uint64)(int)at.x << 20) ^ (juce::uint64)(int)at.y ^ ((juce::uint64)variant << 8);
    if (auto it = knobCache->find(key); it != knobCache->end()) return it->second;
    Rng rv(variant);
    /* each its own: the black a hair warmer or greyer (one replaced once), its gloss, how worn its top is, the ribs */
    const bool replaced = rv.next() < 0.08f;
    const float tint = rv.bi() * 0.006f + (replaced ? 0.012f : 0.0f), polish = rv.next(), scuffs = rv.next();
    const int N = (int)std::lround(d * (replaced ? 0.75f : 0.95f));
    const float size = d + 34.0f, R = d * 0.5f, C = size * 0.5f;
    const int S = (int)std::ceil(size * scale);
    KnobImages out;
    out.size = size;
    out.body = swtd::picture(Image::ARGB, S, S, true);
    out.gloss = swtd::picture(Image::ARGB, S, S, true);
    Lit L = litAt(at.x, at.y);
    /* the shadow on the panel: soft, away from the lamp */
    {
        juce::Graphics g(out.body);
        g.addTransform(juce::AffineTransform::scale(scale));
        float sx = -L.l.x / L.l.z * 7.0f, sy = -L.l.y / L.l.z * 7.0f;
        for (int i = 0; i < 12; i++) {
            float t = (float)i / 11.0f, rr = R + 1.0f + t * 10.0f;
            g.setColour(Colour::fromFloatRGBA(0, 0, 0, 0.075f * (1.0f - t)));
            g.fillEllipse(C - rr + sx * (0.5f + t), C - rr + sy * (0.5f + t), rr * 2, rr * 2);
        }
        g.setColour(Colour(0x90000000)); g.fillEllipse(C - R - 0.5f + sx * 0.2f, C - R + sy * 0.2f + 0.6f, 2 * R + 1, 2 * R + 1);
    }
    const juce::uint32 ns = variant * 7u + 3u;
    auto height = [&](float x, float y) {
        float r = std::sqrt(x * x + y * y), rho = r / R;
        if (rho < 0.70f) return 10.0f + 1.5f * (1.0f - (rho / 0.7f) * (rho / 0.7f)) + 0.012f * std::sin(r * 7.0f) + 0.02f * vnoise(x * 2.0f, y * 2.0f, ns);
        if (rho < 0.77f) { float t = (rho - 0.70f) / 0.07f; return 10.0f - t * t * 1.4f; }
        if (rho < 0.93f) {
            float t = (rho - 0.77f) / 0.16f, th = std::atan2(y, x);
            float rib = std::abs(std::sin((float)N * th * 0.5f));
            return 8.6f - t * 5.0f + 0.45f * std::pow(rib, 0.6f) * (1.0f - 0.3f * t);
        }
        if (rho <= 1.0f) { float t = (rho - 0.93f) / 0.07f; return 3.4f * std::cos(t * PI * 0.5f); }
        return 0.0f;
    };
    {
        Image::BitmapData bb(out.body, Image::BitmapData::readWrite), bg(out.gloss, Image::BitmapData::writeOnly);
        const int SS = 2;
        for (int yy = 0; yy < S; yy++)
            for (int xx = 0; xx < S; xx++) {
                float cr = 0, cg = 0, cb = 0, cov = 0, gl = 0;
                for (int sy = 0; sy < SS; sy++)
                    for (int sx = 0; sx < SS; sx++) {
                        float x = ((float)xx + ((float)sx + 0.5f) / SS) / scale - C, y = ((float)yy + ((float)sy + 0.5f) / SS) / scale - C;
                        float rho = std::sqrt(x * x + y * y) / R;
                        if (rho > 1.0f) continue;
                        const float e = 0.06f;
                        float h0 = height(x, y);
                        V3 n = norm3({ -(height(x + e, y) - h0) / e, -(height(x, y + e) - h0) / e, 1.0f });
                        bool top = rho < 0.72f;
                        float alb = (top ? 0.055f : 0.04f) + tint;
                        /* the top: satin, worn smoother where the fingers go; scuffs */
                        float sh = top ? 70.0f + 120.0f * polish : 28.0f, ks = top ? 0.30f + 0.25f * polish : 0.42f;
                        if (top) {
                            float sc = smooth(0.62f, 0.9f, vnoise(x * 0.9f + 3.0f, y * 0.3f, ns + 5)) * scuffs;
                            ks *= 1.0f - 0.5f * sc; alb += 0.03f * sc;
                        }
                        float diff = std::max(0.0f, dot3(n, L.l)), nh = std::max(0.0f, dot3(n, L.hv));
                        float fres = std::pow(1.0f - std::max(0.0f, dot3(n, L.eye)), 4.0f);
                        float spec = (ks * std::pow(nh, sh) + 0.018f * std::pow(nh, 8.0f) + 0.08f * fres) * L.att;
                        float lv = alb * (0.35f + 0.9f * diff * L.att) * 255.0f;
                        if (top) { gl += spec; cr += lv; cg += lv; cb += lv * 1.04f; }
                        else { cr += lv + spec * 255.0f; cg += lv + spec * 250.0f; cb += lv * 1.04f + spec * 238.0f; }
                        cov += 1.0f;
                    }
                if (cov <= 0) { bg.setPixelColour(xx, yy, Colour(0x00000000)); continue; }
                float a = cov / (float)(SS * SS);
                Colour k(c8(cr / cov), c8(cg / cov), c8(cb / cov));
                Colour under = bb.getPixelColour(xx, yy);
                bb.setPixelColour(xx, yy, under.interpolatedWith(k.withAlpha(1.0f), a).withAlpha(juce::jmax(under.getFloatAlpha(), a)));
                float gv = juce::jlimit(0.0f, 1.0f, gl / (float)(SS * SS));
                bg.setPixelColour(xx, yy, Colour::fromFloatRGBA(1.0f, 0.98f, 0.94f, gv));
            }
    }
    /* dust in the ribs and on the top */
    {
        juce::Graphics g(out.body);
        g.addTransform(juce::AffineTransform::scale(scale));
        for (int i = 0, n = 3 + (int)(rv.next() * 8.0f); i < n; i++) {
            float a = rv.next() * 2.0f * PI, rr = R * (0.78f + 0.2f * rv.next()), sz = 0.15f + rv.next() * 0.28f;
            g.setColour(Colour(0xffd6d1c6).withAlpha(0.3f + 0.4f * rv.next()));
            g.fillEllipse(C + std::sin(a) * rr - sz, C - std::cos(a) * rr - sz, 2 * sz, 2 * sz);
        }
        for (int i = 0, n = (int)(rv.next() * 3.0f); i < n; i++) {
            float a = rv.next() * 2.0f * PI, rr = R * 0.65f * rv.next(), sz = 0.14f + rv.next() * 0.2f;
            g.setColour(Colour(0xffc7c2b6).withAlpha(0.25f + 0.25f * rv.next()));
            g.fillEllipse(C + std::sin(a) * rr - sz, C - std::cos(a) * rr - sz, 2 * sz, 2 * sz);
        }
    }
    (*knobCache)[key] = out;
    return out;
}

Image buttonCap(float d, P2 at, juce::uint32 variant, float scale)
{
    if (imgCache == nullptr) imgCache = new std::map<juce::uint64, Image>();
    juce::uint64 key = (1ull << 62) ^ ((juce::uint64)(int)(scale * 4) << 56) ^ ((juce::uint64)(int)(d * 10) << 40) ^ ((juce::uint64)(int)at.x << 20) ^ (juce::uint64)(int)at.y;
    if (auto it = imgCache->find(key); it != imgCache->end()) return it->second;
    Rng rv(variant);
    const float size = d + 20.0f, R = d * 0.5f, C = size * 0.5f;
    const int S = (int)std::ceil(size * scale);
    Image img = swtd::picture(Image::ARGB, S, S, true);
    Lit L = litAt(at.x, at.y);
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale));
        /* the hole in the face: its dark collar, the shadow inside */
        g.setColour(Colour(0x55000000)); g.fillEllipse(C - R - 4.0f, C - R - 3.2f, 2 * R + 8.0f, 2 * R + 8.0f);
        g.setColour(Colour(0xff0d0d0e)); g.fillEllipse(C - R - 3.0f, C - R - 3.0f, 2 * R + 6.0f, 2 * R + 6.0f);
        g.setColour(Colour(0x40ffffff)); g.drawEllipse(C - R - 3.3f, C - R - 2.7f, 2 * R + 6.6f, 2 * R + 6.6f, 0.6f);
    }
    const float tint = rv.bi() * 0.008f, polish = rv.next();
    auto height = [&](float x, float y) {
        float rho = std::sqrt(x * x + y * y) / R;
        if (rho < 0.8f) return 4.0f + 0.9f * (1.0f - (rho / 0.8f) * (rho / 0.8f));   /* a low dome */
        float t = (rho - 0.8f) / 0.2f;
        return 4.0f - t * t * 3.0f;
    };
    Image::BitmapData bd(img, Image::BitmapData::readWrite);
    const int SS = 2;
    for (int yy = 0; yy < S; yy++)
        for (int xx = 0; xx < S; xx++) {
            float cr = 0, cov = 0, cs = 0;
            for (int sy = 0; sy < SS; sy++)
                for (int sx = 0; sx < SS; sx++) {
                    float x = ((float)xx + ((float)sx + 0.5f) / SS) / scale - C, y = ((float)yy + ((float)sy + 0.5f) / SS) / scale - C;
                    if (x * x + y * y > R * R) continue;
                    const float e = 0.05f;
                    float h0 = height(x, y);
                    V3 n = norm3({ -(height(x + e, y) - h0) / e, -(height(x, y + e) - h0) / e, 1.0f });
                    float diff = std::max(0.0f, dot3(n, L.l)), nh = std::max(0.0f, dot3(n, L.hv));
                    float fres = std::pow(1.0f - std::max(0.0f, dot3(n, L.eye)), 4.0f);
                    cr += (0.06f + tint) * (0.4f + 0.85f * diff * L.att);
                    cs += ((0.22f + 0.2f * polish) * std::pow(nh, 60.0f + 60.0f * polish) + 0.012f * std::pow(nh, 6.0f) + 0.06f * fres) * L.att;
                    cov += 1;
                }
            if (cov <= 0) continue;
            float a = cov / (float)(SS * SS);
            float v = cr / cov * 255.0f, s = cs / cov * 255.0f;
            Colour k(c8(v + s), c8(v + s * 0.98f), c8(v * 1.04f + s * 0.94f));
            Colour under = bd.getPixelColour(xx, yy);
            bd.setPixelColour(xx, yy, under.interpolatedWith(k, a).withAlpha(juce::jmax(under.getFloatAlpha(), a)));
        }
    (*imgCache)[key] = img;
    return img;
}

Image faderCap(P2 at, juce::uint32 variant, float scale)
{
    if (imgCache == nullptr) imgCache = new std::map<juce::uint64, Image>();
    juce::uint64 key = (2ull << 62) ^ ((juce::uint64)(int)(scale * 4) << 56) ^ ((juce::uint64)(int)at.x << 20) ^ (juce::uint64)(int)at.y;
    if (auto it = imgCache->find(key); it != imgCache->end()) return it->second;
    Rng rv(variant);
    const float W = 44, H = 34, CX = 22, CY = 15, A = 15.0f, Bh = 9.0f, RR = 2.5f;
    const int IW = (int)std::ceil(W * scale), IH = (int)std::ceil(H * scale);
    Image img = swtd::picture(Image::ARGB, IW, IH, true);
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale));
        for (int i = 0; i < 9; i++) {
            float t = (float)i / 8.0f;
            g.setColour(Colour::fromFloatRGBA(0, 0, 0, 0.09f * (1.0f - t)));
            g.fillRoundedRectangle(juce::Rectangle<float>(CX - A, CY - Bh + 4.0f, 2 * A, 2 * Bh + 3.0f).expanded(t * 5.0f), 3.0f + t * 4.0f);
        }
    }
    Lit L = litAt(at.x, at.y);
    const float wear = rv.next(), tint = rv.bi() * 0.012f;
    auto sdBox = [](float x, float y, float a, float b, float r) {
        float qx = std::abs(x) - a + r, qy = std::abs(y) - b + r;
        float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
        return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
    };
    auto height = [&](float x, float y) {
        float dd = sdBox(x, y, A, Bh, RR), dy = y / Bh;
        float z = 4.0f + 0.8f * dy * dy;
        float ady = std::abs(dy);
        if (ady > 0.4f && ady < 0.92f) { float r0 = std::sin((ady - 0.4f) / 0.52f * 3.0f * PI); z += 0.15f * r0 * r0; }
        if (-dd < 1.5f) { float t = 1.5f - std::max(0.0f, -dd); z -= t * t * 0.6f; }
        return z;
    };
    Image::BitmapData bd(img, Image::BitmapData::readWrite);
    const int SS = 2;
    for (int yy = 0; yy < IH; yy++)
        for (int xx = 0; xx < IW; xx++) {
            float r = 0, gg = 0, b = 0, cov = 0;
            for (int sy = 0; sy < SS; sy++)
                for (int sx = 0; sx < SS; sx++) {
                    float x = ((float)xx + ((float)sx + 0.5f) / SS) / scale - CX, y = ((float)yy + ((float)sy + 0.5f) / SS) / scale - CY;
                    float dTop = sdBox(x, y, A, Bh, RR);
                    if (dTop <= 0) {
                        const float e = 0.08f;
                        float h0 = height(x, y);
                        V3 n = norm3({ -(height(x + e, y) - h0) / e, -(height(x, y + e) - h0) / e, 1.0f });
                        float alb = 0.07f + tint;
                        bool line = std::abs(y) < 0.75f && std::abs(x) < A - 2.0f;
                        if (line) alb = 0.85f * (1.0f - 0.5f * wear * (1.0f - smooth(2.0f, 9.0f, std::abs(x))));
                        float diff = std::max(0.0f, dot3(n, L.l)), nh = std::max(0.0f, dot3(n, L.hv));
                        float bevel = 1.0f - smooth(0.0f, 1.5f, -dTop);
                        float spec = (0.25f * std::pow(nh, 30.0f) + 0.05f * std::pow(nh, 5.0f) + 0.5f * bevel * std::pow(nh, 14.0f)) * L.att;
                        if (line) spec *= 0.5f;
                        float lv = alb * (0.38f + 0.85f * diff * L.att);
                        r += lv + spec; gg += lv + spec * 0.97f; b += lv * 1.03f + spec * 0.92f;
                        cov += 1;
                    } else if (std::abs(x) < A && y > 0 && y < Bh + 4.0f && sdBox(x, y - 2.0f, A, Bh + 2.0f, 2.0f) <= 0) {
                        float t = (y - Bh) / 4.0f;                                   /* the front face, in its own shadow */
                        float lv = 0.05f * (0.25f + 0.3f * (1.0f - t));
                        r += lv; gg += lv; b += lv * 1.05f; cov += 1;
                    }
                }
            if (cov <= 0) continue;
            float a = cov / (float)(SS * SS);
            Colour k(c8(r / cov * 255.0f), c8(gg / cov * 255.0f), c8(b / cov * 255.0f));
            Colour under = bd.getPixelColour(xx, yy);
            bd.setPixelColour(xx, yy, under.interpolatedWith(k, a).withAlpha(juce::jmax(under.getFloatAlpha(), a)));
        }
    (*imgCache)[key] = img;
    return img;
}

/* ------------------------------------------------------------------------------- the small parts --- */
void led(juce::Graphics &g, P2 c, float r, float on, Colour col)
{
    on = juce::jlimit(0.0f, 1.0f, on);
    /* its holder: a black ring with a lit edge */
    g.setColour(Colour(0x70000000)); g.fillEllipse(c.x - r - 2.6f, c.y - r - 2.0f, 2 * r + 5.2f, 2 * r + 5.2f);
    juce::ColourGradient ring(Colour(0xff4a4b4f), c.x - r, c.y - r - 2, Colour(0xff0b0b0c), c.x + r, c.y + r + 2, false);
    g.setGradientFill(ring); g.fillEllipse(c.x - r - 2.0f, c.y - r - 2.0f, 2 * r + 4.0f, 2 * r + 4.0f);
    g.setColour(Colour(0xff050505)); g.fillEllipse(c.x - r - 0.6f, c.y - r - 0.6f, 2 * r + 1.2f, 2 * r + 1.2f);
    if (on > 0.01f)
        for (int i = 6; i >= 1; i--) {
            g.setColour(col.withAlpha(0.055f * on));
            float e = r + (float)i * 1.8f;
            g.fillEllipse(c.x - e, c.y - e, 2 * e, 2 * e);
        }
    /* the lens: a diffused red dome; lit, its core almost white */
    auto off = Colour(0xff4a1410);
    juce::ColourGradient lg(off.interpolatedWith(Colour(0xffffe8de), on * 0.85f), c.x - r * 0.2f, c.y - r * 0.25f,
                            off.darker(0.6f).interpolatedWith(col, on), c.x + r, c.y + r, true);
    g.setGradientFill(lg); g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(Colour(0x70ffffff)); g.fillEllipse(c.x - r * 0.6f, c.y - r * 0.7f, r * 0.62f, r * 0.42f);
    g.setColour(Colour(0x30ffffff)); g.fillEllipse(c.x + r * 0.15f, c.y + r * 0.25f, r * 0.35f, r * 0.25f);
}

void jack(juce::Graphics &g, P2 c, float r, juce::uint32 v)
{
    Rng rv(v);
    /* the hex nut (nickel, a little dulled), its washer, the socket's sleeve and black throat */
    g.setColour(Colour(0x60000000)); g.fillEllipse(c.x - r * 1.2f, c.y - r * 1.05f, r * 2.5f, r * 2.5f);
    juce::ColourGradient wg(Colour(0xffd4d6d8), c.x - r, c.y - r, Colour(0xff55585c), c.x + r, c.y + r, false);
    g.setGradientFill(wg); g.fillEllipse(c.x - r * 1.12f, c.y - r * 1.12f, r * 2.24f, r * 2.24f);
    juce::Path hex;
    float rot = rv.next() * PI / 3.0f;
    for (int i = 0; i < 6; i++) {
        float a = rot + (float)i * PI / 3.0f;
        P2 p(c.x + std::cos(a) * r * 0.98f, c.y + std::sin(a) * r * 0.98f);
        if (i == 0) hex.startNewSubPath(p); else hex.lineTo(p);
    }
    hex.closeSubPath();
    juce::DropShadow(Colour(0x90000000), 3, { 1, 2 }).drawForPath(g, hex);
    juce::ColourGradient ng(Colour(0xffe6e8ea), c.x - r * 0.7f, c.y - r * 0.8f, Colour(0xff4c4f53), c.x + r * 0.8f, c.y + r * 0.9f, false);
    ng.addColour(0.5, Colour(0xff9a9da1));
    g.setGradientFill(ng); g.fillPath(hex);
    for (int i = 0; i < 6; i++) {                                    /* the facets: each its own light */
        float a0 = rot + (float)i * PI / 3.0f, a1 = a0 + PI / 3.0f, am = (a0 + a1) * 0.5f;
        float lit = 0.5f + 0.5f * std::cos(am + 2.3f);
        juce::Path f;
        f.startNewSubPath(c);
        f.lineTo(c.x + std::cos(a0) * r * 0.98f, c.y + std::sin(a0) * r * 0.98f);
        f.lineTo(c.x + std::cos(a1) * r * 0.98f, c.y + std::sin(a1) * r * 0.98f);
        f.closeSubPath();
        g.setColour((lit > 0.5f ? Colour(0xffffffff) : Colour(0xff000000)).withAlpha(0.18f * std::abs(lit - 0.5f) * 2.0f));
        g.fillPath(f);
    }
    g.setColour(Colour(0x70000000)); g.strokePath(hex, juce::PathStrokeType(0.6f));
    float ri = r * 0.6f;
    juce::ColourGradient sl(Colour(0xffb8babd), c.x - ri, c.y - ri, Colour(0xff3c3e41), c.x + ri, c.y + ri, false);
    g.setGradientFill(sl); g.fillEllipse(c.x - ri, c.y - ri, 2 * ri, 2 * ri);
    for (float rr = ri - 0.4f; rr > ri * 0.7f; rr -= 0.45f) { g.setColour(Colour(0x22000000)); g.drawEllipse(c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.25f); }
    float rt = r * 0.38f;
    juce::ColourGradient th(Colour(0xff000000), c.x + rt * 0.2f, c.y + rt * 0.3f, Colour(0xff26272a), c.x - rt, c.y - rt, true);
    g.setGradientFill(th); g.fillEllipse(c.x - rt, c.y - rt, 2 * rt, 2 * rt);
    g.setColour(Colour(0x55ffffff)); g.drawEllipse(c.x - rt, c.y - rt + 0.4f, 2 * rt, 2 * rt, 0.5f);
}

void screw(juce::Graphics &g, P2 c, float r, juce::uint32 seed, bool black)
{
    Rng rn(seed);
    g.setColour(Colour(0x90000000)); g.fillEllipse(c.x - r - 0.8f, c.y - r + 1.0f, r * 2 + 1.6f, r * 2 + 1.6f);
    juce::ColourGradient body(black ? Colour(0xff55575b) : Colour(0xffd3d5d7), c.x - r * 0.5f, c.y - r * 0.6f,
                              black ? Colour(0xff0b0b0c) : Colour(0xff4a4c50), c.x + r * 0.6f, c.y + r * 0.8f, true);
    g.setGradientFill(body); g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
    g.setColour(Colour(0x60000000)); g.drawEllipse(c.x - r, c.y - r, r * 2, r * 2, 0.6f);
    juce::Path hex;                                                   /* a hex socket */
    float rot = rn.next() * PI;
    for (int i = 0; i < 6; i++) {
        float a = rot + (float)i * PI / 3.0f;
        P2 p(c.x + std::cos(a) * r * 0.45f, c.y + std::sin(a) * r * 0.45f);
        if (i == 0) hex.startNewSubPath(p); else hex.lineTo(p);
    }
    hex.closeSubPath();
    g.setColour(Colour(0xff050505)); g.fillPath(hex);
    g.setColour(Colour(0x40ffffff)); g.strokePath(hex, juce::PathStrokeType(0.35f), juce::AffineTransform::translation(0.3f, 0.4f));
    g.setColour(Colour(0x50ffffff)); g.fillEllipse(c.x - r * 0.6f, c.y - r * 0.75f, r * 0.5f, r * 0.3f);
    if (rn.next() > 0.4f) {                                           /* a scratch from the key */
        float a2 = rn.next() * 2 * PI;
        g.setColour(Colour(0x40ffffff));
        g.drawLine(c.x + std::cos(a2) * r * 0.5f, c.y + std::sin(a2) * r * 0.5f, c.x + std::cos(a2) * r * 0.92f, c.y + std::sin(a2) * r * 0.92f, 0.3f);
    }
}

void rearStrip(juce::Graphics &g, juce::Rectangle<float> r)
{
    juce::ColourGradient cg(Colour(0xff060607), 0, r.getY(), Colour(0xff222326), 0, r.getBottom() - 6, false);
    g.setGradientFill(cg); g.fillRect(r);
    g.setColour(Colour(0xff34353a)); g.drawLine(r.getX(), r.getBottom() - 6.5f, r.getRight(), r.getBottom() - 6.5f, 1.0f);
    juce::ColourGradient lip(Colour(0xff8c8f93), 0, r.getBottom() - 6, Colour(0xff3a3c40), 0, r.getBottom(), false);
    g.setGradientFill(lip); g.fillRect(r.withTop(r.getBottom() - 6));
}

static void knurl(juce::Graphics &g, juce::Rectangle<float> b, int n, float bright)
{
    for (int i = 0; i < n; i++) {
        float t = ((float)i + 0.5f) / (float)n;
        float l = std::pow(std::sin(t * PI), 0.7f);
        float v = 18.0f + 70.0f * l * bright * (0.7f + 0.3f * std::sin(t * 9.0f));
        g.setColour(Colour(c8(v), c8(v), c8(v + 2)));
        g.drawLine(b.getX() + b.getWidth() * t, b.getY(), b.getX() + b.getWidth() * t, b.getBottom(), b.getWidth() / (float)n * 0.55f);
    }
}
void rearJack(juce::Graphics &g, P2 c, float r, juce::uint32 v)
{
    Rng rn(v);
    juce::Rectangle<float> nut(c.x - r, c.y - r * 0.55f, 2 * r, r * 1.3f);
    g.setColour(Colour(0x90000000)); g.fillRoundedRectangle(nut.translated(0, 2.5f).expanded(1.5f), 3.0f);
    juce::ColourGradient body(Colour(0xff2a2b2e), nut.getX(), 0, Colour(0xff0c0c0d), nut.getRight(), 0, false);
    body.addColour(0.3, Colour(0xff3c3d41));
    g.setGradientFill(body); g.fillRoundedRectangle(nut, 2.5f);
    knurl(g, nut.reduced(2.0f, 3.0f), 18, 0.8f + 0.3f * rn.next());
    juce::Rectangle<float> top(c.x - r * 0.98f, nut.getY() - r * 0.24f, r * 1.96f, r * 0.5f);
    juce::ColourGradient tg(Colour(0xff5a5b60), top.getX(), top.getY(), Colour(0xff151517), top.getRight(), top.getBottom(), false);
    g.setGradientFill(tg); g.fillEllipse(top);
    g.setColour(Colour(0xff050505)); g.fillEllipse(top.reduced(r * 0.42f, r * 0.11f));
    g.setColour(Colour(0x50ffffff)); g.drawEllipse(top.reduced(0.6f), 0.7f);
}
void rearSwitch(juce::Graphics &g, P2 c)
{
    juce::Rectangle<float> b(c.x - 15, c.y - 13, 30, 26);
    g.setColour(Colour(0xa0000000)); g.fillRoundedRectangle(b.translated(0, 3).expanded(2), 4);
    g.setColour(Colour(0xff111112)); g.fillRoundedRectangle(b.expanded(2.5f), 4);
    juce::ColourGradient rg(Colour(0xffff4a3a), b.getX(), b.getY(), Colour(0xff8a0f0a), b.getX(), b.getBottom(), false);
    rg.addColour(0.45, Colour(0xffd8251a));
    g.setGradientFill(rg); g.fillRoundedRectangle(b, 3);
    g.setColour(Colour(0x60ffffff)); g.drawLine(b.getX() + 3, b.getY() + 2, b.getRight() - 3, b.getY() + 2, 1.2f);
    g.setColour(Colour(0x50000000)); g.drawLine(b.getX() + 2, b.getCentreY() + 2, b.getRight() - 2, b.getCentreY() + 2, 1.0f);
}
void rearMidi(juce::Graphics &g, P2 c, float r)
{
    /* a DIN socket's metal shell, seen over the edge */
    juce::Rectangle<float> b(c.x - r, c.y - r * 0.55f, 2 * r, r * 1.2f);
    g.setColour(Colour(0x80000000)); g.fillRoundedRectangle(b.translated(0, 2).expanded(1), r * 0.5f);
    juce::ColourGradient mg(Colour(0xff6c6e72), b.getX(), 0, Colour(0xff2a2b2e), b.getRight(), 0, false);
    mg.addColour(0.35, Colour(0xffb4b6ba));
    g.setGradientFill(mg); g.fillRoundedRectangle(b, r * 0.5f);
    g.setColour(Colour(0xff0b0b0c)); g.fillEllipse(b.reduced(r * 0.25f, r * 0.2f));
    for (int i = 0; i < 5; i++) {
        float a = PI * (0.15f + 0.175f * (float)i);
        g.setColour(Colour(0xff8a8c90));
        g.fillEllipse(c.x - std::cos(a) * r * 0.45f - 0.8f, c.y + 0.05f * r - std::sin(a) * r * 0.25f - 0.6f, 1.6f, 1.2f);
    }
}

/* the chrome toggles (from ULIS-DMNA): a hex nut and washer, the bushing, the bat lever thrown toward tilt */
static const juce::Point<float> LIGHT { -0.55f, -0.83f };
static Colour chromeAt(juce::Point<float> n, float t, float spec = 1.0f)
{
    float facing = juce::jlimit(-1.0f, 1.0f, n.x * LIGHT.x + n.y * LIGHT.y);
    float base = 0.22f + 0.30f * (1.0f - t) + 0.35f * juce::jmax(0.0f, facing) * t;
    float hot = std::pow(juce::jmax(0.0f, facing), 18.0f) * spec * t;
    float v = juce::jlimit(0.0f, 1.0f, base + hot * 0.9f - juce::jmax(0.0f, -facing) * 0.16f * t);
    return Colour::fromFloatRGBA(v * 0.97f, v * 0.98f, v, 1.0f);
}

void toggleMount(juce::Graphics &g, juce::Point<float> c, float nut, juce::uint32 variant)
{
    Rng rv(variant * 2654435761u + 7u);
    const float washer = nut * 1.32f;
    /* where it is screwed in: the leather pressed down round the washer, a soft shadow */
    for (int i = 6; i >= 1; i--) {
        g.setColour(Colour(0xff000000).withAlpha(0.07f));
        float e = (float)i * 0.9f;
        g.fillEllipse(c.x - washer - e + 0.8f, c.y - washer - e + 1.6f, 2 * (washer + e), 2 * (washer + e));
    }
    /* the washer: a thin brushed ring, lit at the upper left, its outer edge catching the lamp */
    {
        juce::ColourGradient wg(Colour(0xffb9bcc0), c.x + LIGHT.x * washer, c.y + LIGHT.y * washer, Colour(0xff2c2e31),
                                c.x - LIGHT.x * washer, c.y - LIGHT.y * washer, false);
        wg.addColour(0.45, Colour(0xff6c6f73));
        g.setGradientFill(wg);
        g.fillEllipse(c.x - washer, c.y - washer, 2 * washer, 2 * washer);
        Rng br(variant + 11u);                                       /* the brushing: fine concentric rings */
        for (int i = 0; i < 9; i++) {
            float rr = nut * 0.98f + (washer - nut) * br.next();
            g.setColour(Colour(br.next() < 0.5f ? 0x14ffffff : 0x18000000));
            g.drawEllipse(c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.35f);
        }
        g.setColour(Colour(0x70ffffff));
        juce::Path rim; rim.addCentredArc(c.x, c.y, washer - 0.4f, washer - 0.4f, 0.0f, -2.3f, -0.6f, true);
        g.strokePath(rim, juce::PathStrokeType(0.8f));
        g.setColour(Colour(0xc0000000)); g.drawEllipse(c.x - washer, c.y - washer, 2 * washer, 2 * washer, 0.6f);
    }
    /* the hex nut: six flats, each lit by how it faces the lamp; its top face a little duller; turned its own way */
    {
        float rot = rv.next() * juce::MathConstants<float>::pi / 3.0f;
        juce::Point<float> v[6], in[6];
        const float top = nut * 0.74f;
        for (int i = 0; i < 6; i++) {
            float a = rot + (float)i * juce::MathConstants<float>::pi / 3.0f;
            v[i] = c + juce::Point<float>(std::cos(a), std::sin(a)) * nut;
            in[i] = c + juce::Point<float>(std::cos(a), std::sin(a)) * top;
        }
        juce::Path outline;
        outline.startNewSubPath(v[0]);
        for (int i = 1; i < 6; i++) outline.lineTo(v[i]);
        outline.closeSubPath();
        juce::DropShadow(Colour(0xa0000000), 3, { 1, 2 }).drawForPath(g, outline);
        for (int i = 0; i < 6; i++) {                                /* the chamfered flats round the top */
            int j = (i + 1) % 6;
            juce::Path f;
            f.startNewSubPath(v[i]); f.lineTo(v[j]); f.lineTo(in[j]); f.lineTo(in[i]); f.closeSubPath();
            auto mid = (v[i] + v[j]) * 0.5f - c;
            float len = std::sqrt(mid.x * mid.x + mid.y * mid.y);
            juce::Point<float> n(mid.x / len, mid.y / len);
            auto col = chromeAt(n, 0.85f, 0.9f + 0.2f * rv.next());
            juce::ColourGradient fg(col.brighter(0.08f), in[i].x, in[i].y, col.darker(0.25f), v[j].x, v[j].y, false);
            g.setGradientFill(fg); g.fillPath(f);
            g.setColour(Colour(0x60000000)); g.strokePath(f, juce::PathStrokeType(0.35f));
        }
        juce::Path topFace;
        topFace.startNewSubPath(in[0]);
        for (int i = 1; i < 6; i++) topFace.lineTo(in[i]);
        topFace.closeSubPath();
        juce::ColourGradient tg(Colour(0xff9da0a5), c.x + LIGHT.x * top, c.y + LIGHT.y * top, Colour(0xff45474b),
                                c.x - LIGHT.x * top, c.y - LIGHT.y * top, false);
        g.setGradientFill(tg); g.fillPath(topFace);
        for (int i = 0; i < 3; i++) {                                /* fine tool marks on the nut's face */
            float a = rv.next() * 6.283f, rr = top * (0.5f + 0.4f * rv.next());
            g.setColour(Colour(0x22ffffff));
            g.drawLine(c.x + std::cos(a) * rr * 0.4f, c.y + std::sin(a) * rr * 0.4f, c.x + std::cos(a) * rr, c.y + std::sin(a) * rr, 0.3f);
        }
        g.setColour(Colour(0x90000000)); g.strokePath(outline, juce::PathStrokeType(0.5f));
    }
    /* the threaded bushing through it: a short chrome cylinder, its thread as rings, the dark hole the lever leaves by */
    {
        const float bu = nut * 0.5f;
        juce::ColourGradient bg(Colour(0xffd9dce0), c.x + LIGHT.x * bu, c.y + LIGHT.y * bu, Colour(0xff1d1e20), c.x - LIGHT.x * bu,
                                c.y - LIGHT.y * bu, false);
        bg.addColour(0.35, Colour(0xff8a8d92));
        g.setGradientFill(bg); g.fillEllipse(c.x - bu, c.y - bu, 2 * bu, 2 * bu);
        for (int i = 1; i <= 2; i++) {
            float rr = bu * (1.0f - 0.16f * (float)i);
            g.setColour(Colour(0x50000000)); g.drawEllipse(c.x - rr, c.y - rr + 0.3f, 2 * rr, 2 * rr, 0.45f);
            g.setColour(Colour(0x30ffffff)); g.drawEllipse(c.x - rr, c.y - rr - 0.2f, 2 * rr, 2 * rr, 0.3f);
        }
        const float hole = bu * 0.52f;
        juce::ColourGradient hg(Colour(0xff000000), c.x - hole * 0.3f, c.y - hole * 0.3f, Colour(0xff26272a), c.x + hole, c.y + hole, true);
        g.setGradientFill(hg); g.fillEllipse(c.x - hole, c.y - hole, 2 * hole, 2 * hole);
    }
}

void toggleBat(juce::Graphics &g, juce::Point<float> c, juce::Point<float> tilt, float length, juce::uint32 variant)
{
    Rng rv(variant * 40503u + 3u);
    auto tip = c + tilt * length;
    auto d = tip - c;
    float L = std::sqrt(d.x * d.x + d.y * d.y);
    const float w0 = length * 0.17f, w1 = length * 0.11f, ball = length * 0.2f;   /* (base, neck, the ball tip) */
    juce::Point<float> ax = L > 0.5f ? juce::Point<float>(d.x / L, d.y / L) : juce::Point<float>(0.0f, -1.0f);
    juce::Point<float> nx(-ax.y, ax.x);                                     /* across the rod */
    /* its shadow on the panel: long and soft, away from the lamp (the lever stands up from the panel) */
    {
        juce::Point<float> sh(-LIGHT.x * length * 0.55f, -LIGHT.y * length * 0.55f);
        for (int i = 0; i < 5; i++) {
            float k = (float)i;
            g.setColour(Colour(0xff000000).withAlpha(0.13f - 0.02f * k));
            juce::Path s;
            s.startNewSubPath(c);
            s.lineTo(tip + sh * (0.6f + 0.1f * k));
            g.strokePath(s, juce::PathStrokeType(w0 * (1.4f + 0.45f * k), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        auto bs = tip + sh * 0.75f;
        g.setColour(Colour(0x50000000)); g.fillEllipse(bs.x - ball * 1.3f, bs.y - ball * 1.1f, ball * 2.6f, ball * 2.2f);
    }
    if (L > 0.5f) {
        /* the rod: a tapering polished cylinder - across it the room dark at the edges, the lamp a bright stripe
         * on the side facing it, the panel's black reflected along the far side */
        juce::Path rod;
        rod.startNewSubPath(c + nx * w0); rod.lineTo(tip + nx * w1); rod.lineTo(tip - nx * w1); rod.lineTo(c - nx * w0); rod.closeSubPath();
        float side = nx.x * LIGHT.x + nx.y * LIGHT.y;                    /* (which edge faces the lamp) */
        auto lit = side > 0 ? 1.0f : -1.0f;
        auto mid = (c + tip) * 0.5f;
        juce::ColourGradient cg(Colour(0xff1b1c1e), mid.x + nx.x * w0 * lit, mid.y + nx.y * w0 * lit, Colour(0xff1b1c1e),
                                mid.x - nx.x * w0 * lit, mid.y - nx.y * w0 * lit, false);
        cg.addColour(0.12, Colour(0xff8c9096));
        cg.addColour(0.26, Colour(0xfff6f8fa));                          /* the lamp */
        cg.addColour(0.38, Colour(0xffa5a9ae));
        cg.addColour(0.62, Colour(0xff3b3d40));                          /* the dark room */
        cg.addColour(0.84, Colour(0xff6f7277));                          /* the panel's sheen, faint */
        g.setGradientFill(cg); g.fillPath(rod);
        /* along it: brighter toward the tip (nearer the lamp, nearer the eye) */
        juce::ColourGradient lg(Colour(0x40000000), c.x, c.y, Colour(0x00000000), tip.x, tip.y, false);
        g.setGradientFill(lg); g.fillPath(rod);
        g.setColour(Colour(0x70000000)); g.strokePath(rod, juce::PathStrokeType(0.4f));
        /* a fine scratch or two in the chrome */
        for (int i = 0; i < 2; i++) {
            float t0 = 0.2f + 0.6f * rv.next(), off = rv.bi() * w1 * 0.6f;
            auto p0 = c + d * t0 + nx * off;
            g.setColour(Colour(0x30ffffff)); g.drawLine(p0.x, p0.y, p0.x + ax.x * 2.5f, p0.y + ax.y * 2.5f, 0.25f);
        }
    }
    /* the ball tip: a polished sphere - the room's dark, the lamp's hot spot and its soft glow, a rim of light */
    {
        juce::ColourGradient sg(Colour(0xffe9ecef), tip.x + LIGHT.x * ball * 0.45f, tip.y + LIGHT.y * ball * 0.45f, Colour(0xff16171a),
                                tip.x - LIGHT.x * ball * 1.1f, tip.y - LIGHT.y * ball * 1.1f, true);
        sg.addColour(0.35, Colour(0xff8e9298));
        sg.addColour(0.7, Colour(0xff35373b));
        g.setGradientFill(sg); g.fillEllipse(tip.x - ball, tip.y - ball, 2 * ball, 2 * ball);
        juce::Path rim; rim.addCentredArc(tip.x, tip.y, ball - 0.35f, ball - 0.35f, 0.0f, 1.9f, 3.6f, true);   /* (the lower right) */
        g.setColour(Colour(0x55c8ccd2)); g.strokePath(rim, juce::PathStrokeType(0.6f));
        auto hs = tip + LIGHT * (ball * 0.42f);
        juce::ColourGradient hg(Colour(0xf0ffffff), hs.x, hs.y, Colour(0x00ffffff), hs.x + ball * 0.5f, hs.y, true);
        g.setGradientFill(hg); g.fillEllipse(hs.x - ball * 0.5f, hs.y - ball * 0.5f, ball, ball);
        g.setColour(Colour(0xffffffff)); g.fillEllipse(hs.x - ball * 0.13f, hs.y - ball * 0.1f, ball * 0.26f, ball * 0.2f);
        g.setColour(Colour(0x90000000)); g.drawEllipse(tip.x - ball, tip.y - ball, 2 * ball, 2 * ball, 0.4f);
        /* a fingerprint's dullness on some */
        if (rv.next() < 0.4f) {
            g.setColour(Colour(0x14ffffff));
            g.fillEllipse(tip.x - ball * 0.6f + rv.bi() * ball * 0.2f, tip.y - ball * 0.2f, ball * 1.0f, ball * 0.8f);
        }
    }
}

/* ------------------------------------------------------------------------------ the buttons --- */


juce::Image brushedFace(int w, int h, float scale, juce::Colour base, juce::uint32 seed, float lampX, float lampY)
{
    const int W = juce::jmax(1, (int)std::lround(w * scale)), H = juce::jmax(1, (int)std::lround(h * scale));
    juce::Image img = swtd::picture(juce::Image::RGB, W, H, false);
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    Rng rng(seed);
    const float br = base.getFloatRed() * 255.0f, bg = base.getFloatGreen() * 255.0f, bb = base.getFloatBlue() * 255.0f;
    std::vector<float> n((size_t)W + 256), sm((size_t)W), sm2((size_t)W);
    for (int y = 0; y < H; ++y) {
        const float fy = (float)y / (float)H, row = rng.bi();
        for (auto &v : n) v = rng.bi();
        /* the grain: noise drawn out along the brushing - a long streak and a shorter one over it */
        float acc = 0.0f, acc2 = 0.0f;
        const int L1 = 140, L2 = 22;
        for (int i = 0; i < L1; ++i) acc += n[(size_t)i];
        for (int i = 0; i < L2; ++i) acc2 += n[(size_t)i + 100];
        for (int x = 0; x < W; ++x) {
            sm[(size_t)x] = acc / (float)L1;
            sm2[(size_t)x] = acc2 / (float)L2;
            acc += n[(size_t)(x + L1)] - n[(size_t)x];
            acc2 += n[(size_t)(x + 100 + L2)] - n[(size_t)(x + 100)];
        }
        for (int x = 0; x < W; ++x) {
            const float fx = (float)x / (float)W;
            /* the lamp: a broad soft pool, and the streak across the grain (brushed metal spreads it that way) */
            const float dx = (fx - lampX), dy = (fy - lampY);
            const float pool = std::exp(-(dx * dx) / 0.11f - (dy * dy) / 0.20f);
            const float streak = std::exp(-(dx * dx) / 0.0035f - (dy * dy) / 0.9f);
            const float light = 0.55f * pool + 0.75f * streak;
            /* the grooves catch the light: their contrast grows where the lamp is */
            const float groove = (row * 0.5f + sm[(size_t)x] * 5.0f + sm2[(size_t)x] * 2.2f) * (1.0f + 3.5f * light);
            const float grain = rng.bi() * (0.9f + 1.2f * light);
            const float edge = 0.9f + 0.1f * juce::jmin(1.0f, juce::jmin(fx, 1.0f - fx) * 12.0f, juce::jmin(fy, 1.0f - fy) * 8.0f);
            const float lift = 26.0f * light;
            const float v = groove + grain;
            bd.setPixelColour(x, y, juce::Colour(c8((br + lift + v) * edge), c8((bg + lift + v) * edge), c8((bb + lift * 1.04f + v * 1.02f) * edge)));
        }
    }
    return img;
}


/* F1VE's powder coat (src/ui/Look.cpp makeCoat), lit from the upper right: a white / black layer over the base */
static juce::Image makeCoatTile(float sc)
{
    const int T = 512;
    std::vector<float> h((size_t)(T * T), 0.0f);
    juce::Random rnd(7719);
    const float spacing = juce::jmax(1.6f, 1.05f * sc);
    const int n = (int)((float)T / spacing);
    const float cell = (float)T / (float)n;
    for (int gy = 0; gy < n; gy++)
        for (int gx = 0; gx < n; gx++) {
            float cx = ((float)gx + 0.2f + 0.6f * rnd.nextFloat()) * cell, cy = ((float)gy + 0.2f + 0.6f * rnd.nextFloat()) * cell;
            float rad = cell * (0.42f + 0.18f * rnd.nextFloat()), amp = 0.7f + 0.5f * rnd.nextFloat();
            int x0 = (int)std::floor(cx - rad * 1.8f), x1 = (int)std::ceil(cx + rad * 1.8f);
            int y0 = (int)std::floor(cy - rad * 1.8f), y1 = (int)std::ceil(cy + rad * 1.8f);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    float dx = ((float)x - cx) / rad, dy = ((float)y - cy) / rad, e = dx * dx + dy * dy;
                    if (e < 3.2f) h[(size_t)(((y % T + T) % T) * T + ((x % T + T) % T))] += amp * std::exp(-e);
                }
        }
    juce::Image im = swtd::picture(juce::Image::ARGB, T, T, true);
    juce::Image::BitmapData bd(im, juce::Image::BitmapData::writeOnly);
    const float LX = 0.55f, LY = -0.68f, LZ = 0.48f, ln = std::sqrt(LX * LX + LY * LY + LZ * LZ);
    const float lx = LX / ln, ly = LY / ln, lz = LZ / ln, k = 0.9f;
    const float soft = juce::jlimit(0.55f, 1.0f, sc * 0.5f);
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++) {
            float dx = h[(size_t)(y * T + (x + 1) % T)] - h[(size_t)(y * T + (x + T - 1) % T)];
            float dy = h[(size_t)(((y + 1) % T) * T + x)] - h[(size_t)(((y + T - 1) % T) * T + x)];
            float nx = -dx * k, ny = -dy * k, nl = std::sqrt(nx * nx + ny * ny + 1.0f);
            float v = (nx * lx + ny * ly + lz) / nl - lz + (rnd.nextFloat() - 0.5f) * 0.05f;
            juce::Colour c = v > 0.0f ? juce::Colour(0xffe8e6e0).withAlpha(soft * juce::jmin(0.08f, v * 0.22f))
                                      : juce::Colours::black.withAlpha(soft * juce::jmin(0.42f, -v * 0.75f));
            bd.setPixelColour(x, y, c);
        }
    return im;
}

juce::Image powderFace(int w, int h, float scale, juce::Colour base, float lampX, float lampY)
{
    const int W = juce::jmax(1, (int)std::lround(w * scale)), H = juce::jmax(1, (int)std::lround(h * scale));
    juce::Image img = swtd::picture(juce::Image::RGB, W, H, false);
    juce::Graphics g(img);
    g.fillAll(base);
    /* the coat a little thicker and thinner in soft patches */
    juce::Random rp(1923);
    for (int i = 0; i < 14; ++i) {
        float cx = rp.nextFloat() * (float)W, cy = rp.nextFloat() * (float)H, r = (0.1f + 0.2f * rp.nextFloat()) * (float)juce::jmax(W, H);
        juce::ColourGradient pg((rp.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(0.012f), cx, cy, juce::Colours::transparentBlack, cx + r, cy, true);
        g.setGradientFill(pg); g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    }
    auto tile = makeCoatTile(scale);
    g.setFillType(juce::FillType(tile, juce::AffineTransform()));
    g.fillRect(0, 0, W, H);
    /* the lamp in the matte coat: a broad soft brightening, the grain showing through it */
    juce::Image sheen = swtd::picture(juce::Image::ARGB, W, H, true);
    {
        juce::Image::BitmapData bd(sheen, juce::Image::BitmapData::writeOnly);
        juce::uint32 seed = 0x9e3779b9u;
        for (int y = 0; y < H; y++) {
            float fy = ((float)y / (float)H - lampY) / 0.95f;
            for (int x = 0; x < W; x++) {
                float fx = ((float)x / (float)W - lampX) / 0.55f;
                float lobe = std::exp(-(fx * fx + fy * fy)), core = std::exp(-(fx * fx * 4.0f + fy * fy * 2.5f));
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                float a = (0.07f * lobe + 0.045f * core) * (0.9f + 0.2f * (float)(seed & 0xffffff) / 16777216.0f);
                bd.setPixelColour(x, y, juce::Colour(0xfff4f2ee).withAlpha(juce::jlimit(0.0f, 0.6f, a)));
            }
        }
    }
    g.setOpacity(1.0f);
    g.drawImageAt(sheen, 0, 0);
    return img;
}

} // namespace fb_art
