/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (BA-55) */
/* A real miniature toggle seen from above (SOLARIUM-23A's standard): washer, hex nut, threaded bushing, chrome bat,
 * ray-traced into a picture of 40 x 54 units, the switch at its centre. position 0 = up .. positions-1 = down. */
#pragma once
#include <juce_graphics/juce_graphics.h>
namespace tg {
juce::Image renderToggle(float sc, int position, int positions, int variant, juce::Colour panelUnder);
}
