/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The toggle switches (from SOLARIUM-23A, after HEXENKESSEL 1.9.2): traced, not drawn. */
#include "Toggle.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

namespace tg
{
struct V3 {
    float x, y, z;
};
inline V3 norm3(V3 v)
{
    float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 0.0f ? V3{v.x / l, v.y / l, v.z / l} : V3{0, 0, 1};
}
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
inline float smooth(float a, float b, float x)
{
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
const V3 L = norm3({-0.55f, -0.75f, 0.95f});          /* the key light, from the upper left */
const V3 H = norm3({L.x, L.y, L.z + 1.0f});           /* (halfway to the eye, straight above) */
const V3 LAMP = norm3({0.62f, -0.5f, 0.75f});         /* the lamp, upper right */
inline void put(juce::Image::BitmapData &bd, int x, int y, float r, float g, float b, float a)
{
    bd.setPixelColour(x, y, juce::Colour::fromFloatRGBA(clamp01(r), clamp01(g), clamp01(b), clamp01(a)));
}
/* the rows shared out over the cores */
void tgRows(int rows, const std::function<void(int)> &row)
{
    const int cores = juce::jlimit(1, 16, (int)std::thread::hardware_concurrency());
    if (rows < 16 || cores == 1) {
        for (int y = 0; y < rows; ++y)
            row(y);
        return;
    }
    std::vector<std::thread> th;
    for (int k = 0; k < cores; ++k)
        th.emplace_back([&, k] {
            for (int y = rows * k / cores; y < rows * (k + 1) / cores; ++y)
                row(y);
        });
    for (auto &t : th)
        t.join();
}
struct TgScene {
    V3 a, b;          /* the lever's base and tip */
    float nutRot = 0.0f;
    V3 panel{0.45f, 0.33f, 0.06f};
};
inline V3 v3(float x, float y, float z) { return {x, y, z}; }
inline V3 sub3(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 add3(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 mul3(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float len3(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float len2(float x, float y) { return std::sqrt(x * x + y * y); }
/* a hexagon (2D, apothem r) */
inline float sdHex(float px, float py, float r)
{
    const float kx = -0.866025404f, ky = 0.5f, kz = 0.577350269f;
    px = std::fabs(px), py = std::fabs(py);
    float d = 2.0f * std::min(kx * px + ky * py, 0.0f);
    px -= d * kx, py -= d * ky;
    px -= juce::jlimit(-kz * r, kz * r, px);
    py -= r;
    return len2(px, py) * (py > 0.0f ? 1.0f : -1.0f);
}
/* a cone with rounded ends between a (radius r1) and b (radius r2) */
inline float sdRoundCone(V3 p, V3 a, V3 b, float r1, float r2)
{
    V3 ba = sub3(b, a);
    float l2 = dot3(ba, ba), rr = r1 - r2, a2 = l2 - rr * rr, il2 = 1.0f / l2;
    V3 pa = sub3(p, a);
    float y = dot3(pa, ba), z = y - l2;
    V3 xv = sub3(mul3(pa, l2), mul3(ba, y));
    float x2 = dot3(xv, xv), y2 = y * y * l2, z2 = z * z * l2;
    float k = (rr > 0 ? 1.0f : -1.0f) * rr * rr * x2;
    if ((z > 0 ? 1.0f : -1.0f) * a2 * z2 > k)
        return std::sqrt(x2 + z2) * il2 - r2;
    if ((y > 0 ? 1.0f : -1.0f) * a2 * y2 < k)
        return std::sqrt(x2 + y2) * il2 - r1;
    return (std::sqrt(x2 * a2 * il2) + y * rr) * il2 - r1;
}
/* an upright cylinder from z0 to z1, its edges rounded by e */
inline float sdCyl(V3 p, float r, float z0, float z1, float e)
{
    float dx = len2(p.x, p.y) - (r - e), dz = std::fabs(p.z - (z0 + z1) * 0.5f) - ((z1 - z0) * 0.5f - e);
    return std::min(std::max(dx, dz), 0.0f) + len2(std::max(dx, 0.0f), std::max(dz, 0.0f)) - e;
}
constexpr float NUT_Z0 = 0.5f, NUT_Z1 = 3.1f, BUSH_Z1 = 6.0f;
/* the scene: its distance, and which part (1 washer, 2 nut, 3 bushing, 4 lever) */
inline float tgMap(const TgScene &s, V3 p, int &id)
{
    float best = 1e9f;
    /* the washer */
    float dw = sdCyl(p, 7.7f, 0.0f, NUT_Z0, 0.15f);
    if (dw < best)
        best = dw, id = 1;
    /* the nut: a hexagon, its top corners turned off round */
    float cr = std::cos(s.nutRot), sr = std::sin(s.nutRot);
    float hx = p.x * cr - p.y * sr, hy = p.x * sr + p.y * cr;
    float dh = sdHex(hx, hy, 6.4f);
    float dz = std::fabs(p.z - (NUT_Z0 + NUT_Z1) * 0.5f) - (NUT_Z1 - NUT_Z0) * 0.5f;
    float dn = std::max(dh, dz);
    float turned = len2(p.x, p.y) + (p.z - NUT_Z1 + 0.6f) * 1.1f - 7.35f;     /* (the chamfer: a cone, the corners only) */
    dn = std::max(dn, turned);
    if (dn < best)
        best = dn, id = 2;
    /* the bushing: threads round it, a turned rim on top */
    if (p.z > NUT_Z1 - 0.5f) {
        float thread = 0.22f * std::fabs(std::sin((p.z + std::atan2(p.y, p.x) * 0.09f) * 9.0f));
        float db = sdCyl(p, 4.3f - thread, NUT_Z1 - 0.5f, BUSH_Z1, 0.35f);
        if (db < best)
            best = db, id = 3;
    }
    /* the lever: a collar in the bushing, then the bat - thin at its foot, full at its rounded head */
    float dl = std::min(sdRoundCone(p, s.a, add3(s.a, mul3(sub3(s.b, s.a), 0.10f)), 2.35f, 2.2f),
                        sdRoundCone(p, add3(s.a, mul3(sub3(s.b, s.a), 0.08f)), s.b, 1.25f, 1.95f));
    if (dl < best)
        best = dl, id = 4;
    return best;
}
inline float tgDist(const TgScene &s, V3 p)
{
    int id;
    return tgMap(s, p, id);
}
inline V3 tgNormal(const TgScene &s, V3 p)
{
    const float e = 0.02f;
    return norm3({tgDist(s, add3(p, v3(e, 0, 0))) - tgDist(s, sub3(p, v3(e, 0, 0))),
                  tgDist(s, add3(p, v3(0, e, 0))) - tgDist(s, sub3(p, v3(0, e, 0))),
                  tgDist(s, add3(p, v3(0, 0, e))) - tgDist(s, sub3(p, v3(0, 0, e)))});
}
/* a soft shadow towards a light */
inline float tgShadow(const TgScene &s, V3 p, V3 l)
{
    float res = 1.0f, t = 0.05f;
    for (int i = 0; i < 40 && t < 30.0f; ++i) {
        float h = tgDist(s, add3(p, mul3(l, t)));
        res = std::min(res, 7.0f * h / t);
        if (res < 0.01f)
            return 0.0f;
        t += juce::jlimit(0.08f, 1.2f, h);
    }
    return clamp01(res);
}
/* the room the chrome reflects: the key light's soft box upper left, the lamp upper right, a window strip, the
 * ceiling's dim grey; below the horizon the panel's colour */
inline V3 tgEnv(const TgScene &s, V3 r)
{
    /* the room, as chrome shows it: mostly dark, with bright things in it. Below the horizon the panel (its colour,
     * darkened in the metal); round the horizon the walls - dark, with a big window upper left and a smaller one to
     * the right; above, a large soft box over the desk and the lamp. Hard, bright edges against the dark: chrome. */
    float az = std::atan2(r.y, r.x);
    auto win = [&](float centre, float width, float zlo, float zhi) {
        float d = std::fabs(std::remainder(az - centre, 6.2831853f));
        return smooth(width, width * 0.8f, d) * smooth(zlo - 0.05f, zlo + 0.02f, r.z) * (1.0f - smooth(zhi - 0.02f, zhi + 0.05f, r.z));
    };
    if (r.z < 0.0f) {
        /* the panel in the metal: dark close by (the switch's own shadow, the grime round it), lighter and more its
         * colour further off, towards the horizon */
        float far = smooth(-0.9f, -0.05f, r.z);
        V3 pc = add3(mul3(s.panel, 0.12f + 0.45f * far), v3(0.05f + 0.1f * far, 0.05f + 0.1f * far, 0.055f + 0.1f * far));
        float edge = 0.6f * std::exp(-std::fabs(r.z) * 12.0f) * (0.5f + win(-2.25f, 0.9f, -1.0f, 1.0f));
        return add3(pc, v3(edge, edge * 0.97f, edge * 0.9f));
    }
    float v = 0.30f + 0.12f * clamp01(-std::cos(az + 0.8f)) - 0.12f * r.z;   /* (a lit room: grey walls, lighter towards the key light) */
    v += 1.7f * win(-2.25f, 0.55f, 0.02f, 0.55f);                          /* the big window, upper left */
    v += 0.9f * win(-0.55f, 0.22f, 0.05f, 0.35f);                          /* a small one, upper right */
    v += 0.35f * win(1.6f, 0.9f, 0.0f, 0.18f);                             /* a pale wall behind you */
    float box = smooth(0.80f, 0.90f, dot3(r, norm3({-0.25f, -0.3f, 1.0f})));
    v += 1.5f * box;                                                       /* the soft box over the desk */
    v += 3.0f * smooth(0.975f, 0.992f, dot3(r, LAMP));                     /* the lamp */
    return {v * 1.0f, v * 0.99f, v * 1.02f};
}
juce::Image renderToggle(float sc, int position, int positions, int variant, juce::Colour panelUnder)
{
    const float WU = 40.0f, HU = 54.0f;                  /* the picture, in units; the switch at its centre */
    const int SW = juce::jmax(4, (int)std::ceil(WU * sc)), SH = juce::jmax(4, (int)std::ceil(HU * sc));
    juce::Image img(juce::Image::ARGB, SW, SH, true);
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    TgScene s;
    s.nutRot = 0.13f + 0.37f * (float)variant;
    s.panel = {panelUnder.getFloatRed(), panelUnder.getFloatGreen(), panelUnder.getFloatBlue()};
    /* the lever: up (-y on the panel), down, or (three positions) straight */
    float lean = positions == 3 ? (position == 0 ? -1.0f : (position == 1 ? 0.0f : 1.0f)) : (position == 0 ? -1.0f : 1.0f);
    const float th = 0.68f * lean + 0.015f * (float)(variant - 1), len = 17.5f;   /* (SOLARIUM: leaning a little more, both ways readable) */
    s.a = v3(0.0f, 0.0f, 5.2f);
    s.b = add3(s.a, v3(0.012f * (float)(variant - 1) * len, std::sin(th) * len, std::cos(th) * len));
    /* the view: from above, a little from the front (a point at height h shows h * 0.5 further up) */
    const V3 rd = norm3({0.0f, -0.1f, -1.0f});   /* (SOLARIUM: seen more from above, so a lever down shows too) */
    const float ZT = 24.0f;
    const V3 Ldir = norm3({-0.4f, -0.5f, 1.25f});      /* (the shadows: from the key light, its broad box higher up) */
    tgRows(SH, [&](int y) {
        for (int x = 0; x < SW; ++x) {
            float accR = 0, accG = 0, accB = 0, cov = 0, shA = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx) {
                    float px = ((float)x + 0.25f + 0.5f * (float)sx) / sc - WU * 0.5f;
                    float py = ((float)y + 0.25f + 0.5f * (float)sy) / sc - HU * 0.5f + 5.0f;
                    /* the ray: through the panel point (px, py) at z = 0, from above it along rd */
                    V3 ro = v3(px, py + rd.y / rd.z * ZT, ZT);
                    float t = 0.0f;
                    int id = 0;
                    bool hit = false;
                    /* (quickly past what is far from the switch) */
                    if (len2(px, py) > 26.0f) {
                        continue;
                    }
                    for (int i = 0; i < 90; ++i) {
                        V3 p = add3(ro, mul3(rd, t));
                        if (p.z < -0.01f)
                            break;
                        float d = tgMap(s, p, id);
                        if (d < 0.004f) {
                            hit = true;
                            break;
                        }
                        t += d * 0.9f;
                        if (t > 60.0f)
                            break;
                    }
                    if (!hit) {
                        /* the panel: the switch's shadow on it, soft, darker close to the washer */
                        V3 pp = v3(px, py, 0.0f);
                        float sh = 1.0f - tgShadow(s, add3(pp, v3(0, 0, 0.02f)), Ldir);
                        float ao = std::exp(-std::max(0.0f, len2(px, py) - 7.7f) * 1.1f) * 0.25f;
                        shA += clamp01(sh * 0.55f + ao);
                        continue;
                    }
                    V3 p = add3(ro, mul3(rd, t));
                    V3 n = tgNormal(s, p);
                    V3 v = mul3(rd, -1.0f);
                    V3 r = sub3(rd, mul3(n, 2.0f * dot3(rd, n)));
                    float cosv = clamp01(dot3(n, v));
                    /* the materials: polished chrome (lever), bright nickel (nut), satin (bushing, washer) */
                    float rough = id == 4 ? 0.04f : (id == 2 ? 0.18f : (id == 3 ? 0.35f : 0.5f));
                    V3 base = id == 4 ? v3(0.92f, 0.91f, 0.90f) : (id == 2 ? v3(0.86f, 0.85f, 0.83f) : v3(0.78f, 0.77f, 0.75f));
                    /* (the lever, round and polished, catches the room all round it: what would mirror the panel
                     * right below it mirrors the walls and windows instead - as a chrome bat always looks lit) */
                    V3 rl = r;
                    if (id == 4 && rl.z < 0.0f)
                        rl = norm3({rl.x, rl.y, -rl.z * 0.3f});
                    V3 env = tgEnv(s, rl);
                    /* (rougher metal: the room blurred - a few reflections around the mirror direction) */
                    if (rough > 0.1f) {
                        V3 e2 = tgEnv(s, norm3(add3(rl, v3(rough, 0, 0)))), e3 = tgEnv(s, norm3(add3(rl, v3(-rough, 0, 0)))),
                           e4 = tgEnv(s, norm3(add3(rl, v3(0, rough, 0)))), e5 = tgEnv(s, norm3(add3(rl, v3(0, -rough, rough))));
                        env = mul3(add3(add3(env, e2), add3(add3(e3, e4), e5)), 0.2f);
                    }
                    float fres = 0.6f + 0.4f * std::pow(1.0f - cosv, 5.0f);
                    float shadow = 0.35f + 0.65f * tgShadow(s, add3(p, mul3(n, 0.05f)), Ldir);
                    float diff = clamp01(dot3(n, Ldir)) * shadow;
                    /* occlusion: deep in the nut's corners, in the threads, at the lever's foot */
                    float occ = clamp01(tgDist(s, add3(p, mul3(n, 0.6f))) / 0.6f);
                    occ = 0.45f + 0.55f * occ;
                    /* the threads' grime, the nut's wear; turning marks on the flat faces (fine rings) */
                    float grime = id == 3 ? 0.25f * (1.0f - occ) : 0.0f;
                    if ((id == 1 || id == 2) && n.z > 0.9f) {
                        float rr2 = len2(p.x, p.y);
                        float rings = 0.5f + 0.5f * std::sin(rr2 * 26.0f + 3.0f * std::sin(rr2 * 2.3f + (float)variant));
                        env = mul3(env, 0.82f + 0.3f * rings);
                    }
                    V3 c = v3(base.x * (env.x * fres * (0.75f + 0.25f * shadow) + 0.12f * diff),
                              base.y * (env.y * fres * (0.75f + 0.25f * shadow) + 0.12f * diff),
                              base.z * (env.z * fres * (0.75f + 0.25f * shadow) + 0.12f * diff));
                    c = mul3(c, occ * (1.0f - grime));
                    /* tone: soft roll-off of the hottest highlights (the metal never clips flat white) */
                    auto tone = [](float u) { return u / (1.0f + 0.35f * u); };
                    accR += tone(c.x) * 1.18f;
                    accG += tone(c.y) * 1.18f;
                    accB += tone(c.z) * 1.18f;
                    cov += 1.0f;
                }
            float covA = cov / 4.0f, sa = shA / 4.0f;
            if (cov > 0.0f) {
                float a = covA + sa * (1.0f - covA), k = a > 0.0f ? covA / a : 0.0f;
                put(bd, x, y, accR / cov * k, accG / cov * k, accB / cov * k, a);
            } else if (sa > 0.003f)
                put(bd, x, y, 0.06f, 0.045f, 0.02f, sa);
        }
    });
    return img;
}
} // namespace tg
