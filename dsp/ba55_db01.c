/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* BA-55 – the plugin's own sound path (BA_EXTERNAL_DRUMS only; the FM-1 keeps voice_render in ba55_voice.c).
 *
 * Built after what is written about the original (its manual, reviews, owners):
 *   VCO + SUB + NOISE -> two BBD lines (DETUNE, on the VCO) -> the programmable-op-amp filter, always a little
 *   overdriven -> OVERDRIVE as a fader between the clean and the driven sound -> VCA.
 *   - the lowpass keeps its bass at any resonance; the resonance goes from creamy to nasty and oscillates at the top
 *   - the SUB does not just fade in: a lowpass opens with its level
 *   - DETUNE: two lines, one up while the other goes down; the hidden LFO gets faster to the right, up to FM
 * Everything nonlinear runs at four times the rate. */

#define DB_OS 4

typedef struct { float s1, s2; } db_vcf;

static inline float db_tanh(float x, float *d)      /* tanh and its slope (the rational one, flat from 3 on) */
{
    float y = ba_soft(x);
    *d = 1.0f - y * y;
    if (*d < 0.02f)
        *d = 0.02f;
    return y;
}

/* The filter: two op-amps as integrators, their bandwidth set by the cutoff. What makes it growl is that such an
 * op-amp can only move so fast: the integrator's INPUT saturates (its slew limit), not what it has stored. (The old
 * filter saturated the stored value at every sample - a leak that ate the bass and nearly all of the resonance.)
 * The damping grows with the level of the bandpass, so the resonance sings but stays in bounds.
 * Trapezoidal, solved by Newton's method. */
#define DB_SLEW 1.7f
#define DB_BOUND 0.085f
static inline float db_vcf_run(db_vcf *f, float x, float g, float k, int bp)
{
    float b = f->s1, l = f->s2, a = x - f->s2;
    int it;
    for (it = 0; it < 3; it++) {
        float d1, d2, sb = db_tanh(b * (1.0f / DB_SLEW), &d2) * DB_SLEW, u, su, F, J;
        u = a - g * sb - k * b - DB_BOUND * b * b * b;
        su = db_tanh((u + 0.12f) * (1.0f / DB_SLEW), &d1) * DB_SLEW - 0.1198f;
        F = b - f->s1 - g * su;
        J = 1.0f + g * d1 * (g * d2 + k + 3.0f * DB_BOUND * b * b);
        if (J < 0.5f)
            J = 0.5f;
        b -= F / J;
    }
    b = ba_clamp(b, -6.0f, 6.0f);
    l = f->s2 + g * DB_SLEW * ba_soft(b * (1.0f / DB_SLEW));
    f->s1 = 2.0f * b - f->s1;
    f->s2 = 2.0f * l - f->s2;
    return bp ? b * 1.5f : l;
}

/* one halfband step: two samples in, one out (the same filter as hb_push, its own memory) */
static inline float db_half(float *mem, int *pos, float a, float b)
{
    int p = *pos;
    const float *h;
    mem[p] = mem[p + HB_N] = a;
    p = p + 1 >= HB_N ? 0 : p + 1;
    mem[p] = mem[p + HB_N] = b;
    p = p + 1 >= HB_N ? 0 : p + 1;
    *pos = p;
    h = mem + p;
    return HB_H[5] * h[11] + HB_H[4] * (h[10] + h[12]) + HB_H[3] * (h[8] + h[14]) + HB_H[2] * (h[6] + h[16])
           + HB_H[1] * (h[4] + h[18]) + HB_H[0] * (h[2] + h[20]) - 0.000272f * (h[0] + h[22]);
}

static inline float db_bbd_read(const ba_engine *e, float rd)
{
    int ri = (int)rd;
    float fr = rd - (float)ri, a = e->bbd[(e->bbd_w - ri + BA_BBD_N) & (BA_BBD_N - 1)],
          b = e->bbd[(e->bbd_w - ri - 1 + BA_BBD_N) & (BA_BBD_N - 1)];
    return a + (b - a) * fr;
}

/* OVERDRIVE: a gain stage into uneven clipping. The lows below ~250 Hz go in a little softer and come back clean
 * beside it: the bass stays solid and the resonance is not buried under a clipped fundamental. */
static inline float db_drive(ba_engine *e, float y, float klo, float khi)
{
    float in, od;
    e->od_lo += (y - e->od_lo) * klo;
    in = y - 0.75f * e->od_lo;
    od = ba_soft(in * 4.5f + 0.22f) - 0.2166f;
    e->od_hi += (od - e->od_hi) * khi;               /* (the stage's own rolloff at ~7 kHz: no fizz) */
    return e->od_hi * 0.95f + 0.75f * e->od_lo;
}

static void voice_render(ba_engine *e, float *out, int n)
{
    const float srs = e->sr * (float)DB_OS, inv = 1.0f / srs, fmax = 18000.0f;
    const float dcr = 1.0f - 2.0f * BA_PI * 4.0f / e->sr;       /* (4 Hz: it was 35 Hz and thinned the low notes) */
    const float klo = 2.0f * BA_PI * 250.0f * inv, khi = 2.0f * BA_PI * 7000.0f * inv, kbbd = 2.0f * BA_PI * 6500.0f * inv;
    int i;
    if (e->dirty)
        voice_update(e);
    for (i = 0; i < n; i += 8) {
        int j, c = n - i < 8 ? n - i : 8;
        float lfo = lfo_step(e, c), pitch, f1, inc1, inc2, cut, res, k, g = 0.0f, drv, amp_base, ks;
        float det = e->u_det, dmix, drate, ddep, dbase, dnorm, xr;
        /* the knobs come in steps: they glide (two stages of 12 ms), no zipper, also with automation in big blocks */
        if (!e->s_on) {
            e->s_cut = e->s1_cut = e->u_cut;
            e->s_res = e->s1_res = e->u_res;
            e->s_drv = e->s1_drv = e->u_drive;
            e->s_on = 1;
        }
        {
            float q = 1.0f - ba_expf(-(float)c / (0.012f * e->sr));
            e->s1_cut += (e->u_cut - e->s1_cut) * q;  e->s_cut += (e->s1_cut - e->s_cut) * q;
            e->s1_res += (e->u_res - e->s1_res) * q;  e->s_res += (e->s1_res - e->s_res) * q;
            e->s1_drv += (e->u_drive - e->s1_drv) * q; e->s_drv += (e->s1_drv - e->s_drv) * q;
        }
        drv = e->s_drv;
        /* glide / slide and PITCH ENV */
        e->pitch = e->pitch_to + (e->pitch - e->pitch_to) * e->glide_coef;
        e->pe *= e->pe_coef;
        e->drift += 2e-4f * rnd_white(e) - 2e-3f * e->drift;
        pitch = e->pitch + e->bend + lfo * e->u_fm + e->pe * e->pe_amt;
        f1 = e->tune_hz * ba_exp2((pitch - 69.0f) * (1.0f / 12.0f) + e->drift);
        inc1 = ba_clamp(f1 * inv, 1e-6f, 0.2f);
        inc2 = inc1 * 0.5f;
        /* DETUNE: short lines (0.7 .. 3.7 ms: the first notch of dry against delayed stays above the bass) */
        dmix = ba_clamp(det * 2.2f, 0.0f, 1.0f) * 0.75f;
        dnorm = 1.0f / (1.0f + 0.45f * dmix);
        drate = 0.35f * ba_exp2(det * 6.6f) * inv;
        ddep = (0.0016f + 0.0014f * det) * srs;
        dbase = 0.0007f * srs;
        /* the SUB: its lowpass opens with its level (~120 Hz .. 5 kHz) */
        ks = ba_clamp(2.0f * BA_PI * 120.0f * ba_exp2(e->u_sub * 5.4f) * inv, 0.0f, 1.0f);
        /* the filter: cutoff, envelope, ACCENT, the MOD lane, the LFO */
        cut = e->s_cut + e->mod_cut + lfo * e->u_lfolvl + e->acc * 0.45f;
        res = ba_clamp(e->s_res + e->acc * 0.05f, 0.0f, 1.0f);
        xr = ba_clamp((res - 0.93f) / 0.07f, 0.0f, 1.0f);
        k = 1.7f * (1.0f - res) * ba_exp2(-1.3f * res) + 0.012f - 0.07f * xr;     /* (below 0: it oscillates) */
        amp_base = 1.0f + e->acc * 0.4f;
        for (j = 0; j < c; j++) {
            float buf[DB_OS], nz = rnd_white(e), y;
            int s;
            e->fenv *= e->fdec_coef;
            if (e->fenv < 1e-6f)
                e->fenv = 0.0f;
            if (e->u_vrel < 0.0f)
                e->venv = 1.0f;
            else if (e->gate)
                e->venv += (1.0f - e->venv) * 0.15f;             /* (~0.15 ms: the note sits on the grid) */
            else {
                e->venv *= e->vrel_coef;
                if (e->venv < 1e-6f)
                    e->venv = 0.0f;
            }
            if (!(j & 1)) {
                float fc = 20.0f * ba_exp2(cut + e->fenv * (e->u_fdep + e->acc * 1.2f));
                g = svf_g(ba_clamp(fc, 15.0f, fmax) * inv);
            }
            for (s = 0; s < DB_OS; s++) {
                float v = vco(osc_step(&e->o1, inc1), inc1, e->wave) * (e->wave == 0 ? 1.15f : 1.0f);
                float sb = square(osc_step(&e->o2, inc2), inc2);
                if (dmix > 0.001f) {
                    float t;
                    e->bbd[e->bbd_w] = v;
                    e->bbd_ph += drate;
                    if (e->bbd_ph >= 1.0f)
                        e->bbd_ph -= 1.0f;
                    t = 1.0f - 2.0f * ba_abs(e->bbd_ph - 0.5f);  /* 0..1..0: one line gets shorter, the other longer */
                    e->bbd_lp += (db_bbd_read(e, dbase + ddep * t) - e->bbd_lp) * kbbd;
                    e->bbd_lp2 += (db_bbd_read(e, dbase * 1.6f + ddep * (1.0f - t)) - e->bbd_lp2) * kbbd;
                    v = (v + (e->bbd_lp + e->bbd_lp2) * dmix) * dnorm;
                    e->bbd_w = (e->bbd_w + 1) & (BA_BBD_N - 1);
                }
                e->sub_lp += (sb - e->sub_lp) * ks;
                v += e->sub_lp * e->u_sub * 1.15f + nz * e->u_noise * 1.8f;
                /* the mixer runs hot into the filter: what is added adds up and rounds off, nothing is turned down */
                v = 2.4f * ba_soft(v * (0.95f / 2.4f));
                y = db_vcf_run((db_vcf *)&e->vcf, v + 1e-9f, g, k, e->bp);
                {
                    float od = db_drive(e, y, klo, khi);
                    y += (od * 1.42f - y) * drv;
                }
                buf[s] = y;
            }
            y = hb_push(e, db_half(e->hb4, &e->hb4_pos, buf[0], buf[1]), db_half(e->hb4, &e->hb4_pos, buf[2], buf[3]));
            y *= e->venv * amp_base * 0.48f;
            if (e->weight > 0.001f || e->excite > 0.001f) {
                /* WEIGHT: a shelf below ~90 Hz (up to ~+8 dB), turned down a little against it */
                float w = e->weight * 1.6f, h;
                e->wt_lp += (y - e->wt_lp) * e->wt_g;
                y = (y + e->wt_lp * w) / (1.0f + 0.2f * w);
                /* EXCITE: only new overtones of the lows (below ~120 Hz): Chebyshev polynomials of the lows brought to
                   one level give the 2nd, 3rd and 4th harmonic */
                e->ex_lo1 += (y - e->ex_lo1) * e->ex_g1;
                e->ex_lo2 += (e->ex_lo1 - e->ex_lo2) * e->ex_g1;
                e->ex_env += (ba_abs(e->ex_lo2) - e->ex_env) * e->ex_g1 * 0.25f;
                {
                    float x = ba_clamp(e->ex_lo2 / (1.57f * e->ex_env + 1e-4f), -1.0f, 1.0f), x2 = x * x;
                    h = (0.7f * (2.0f * x2 - 1.0f) + 0.55f * x * (4.0f * x2 - 3.0f) + 0.35f * (8.0f * x2 * x2 - 8.0f * x2 + 1.0f)) * e->ex_env;
                }
                e->ex_hp = e->ex_hpc * (e->ex_hp + h - e->ex_hpx);
                e->ex_hpx = h;
                e->ex_lp += (e->ex_hp - e->ex_lp) * e->ex_g2;
                y += e->ex_lp * e->excite * 3.0f;
            }
            {
                float d = y - e->dc_x + dcr * e->dc_y;
                e->dc_x = y;
                e->dc_y = ba_abs(d) < 1e-15f ? 0.0f : d;
                out[i + j] = d;
            }
        }
        e->level_now = e->venv;
        e->cut_hz = 20.0f * ba_exp2(ba_clamp(cut + e->fenv * e->u_fdep, 0.0f, 10.0f));
    }
}
