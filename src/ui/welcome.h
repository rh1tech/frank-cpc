/*
 * frank-cpc — the welcome screen: a CPC 6128 and its monitor in wireframe,
 * turning, as the CPC's 3D demos drew them, on MODE 1's blue paper in its
 * yellow and cyan inks, under FRANK CPC in the CPC's own letters.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>

typedef struct {
    const char *board, *version;
    const char *clocks;     /* "504 / 168 / 126 MHz" (CPU, PSRAM, flash) */
    const char *machine;    /* what the CPC is: "CPC 6128, 128K" */
    const char *notice;     /* a line in the CPC's error style, or NULL */
} welcome_ctx_t;

/* Until a button or about seven seconds; faded out. True: a button ended it */
bool welcome_run(const welcome_ctx_t *c);
