/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* The LXR engine (OpenElixir-02 v1.4) for a computer: see lxr_host.c. One engine's state at a time: the caller
 * swaps an instance's state in (lxr_load) and out (lxr_save) around its calls, under its own lock. */
#ifndef LXR_HOST_H
#define LXR_HOST_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void lxr_init(void);
size_t lxr_state_size(void);
void lxr_save(void *blob);
void lxr_load(const void *blob);
void lxr_param(int par, int value);
int lxr_init_kit(int par);
void lxr_velocity_target(int voice, int param);
void lxr_lfo_target(int voice, int param);
int lxr_param_count(void);
void lxr_trigger(int track, int vel, int note);
int lxr_block(void);
void lxr_render(float *l, float *r);
#ifdef __cplusplus
}
#endif
#endif
