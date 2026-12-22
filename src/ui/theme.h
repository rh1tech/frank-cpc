/*
 * frank-cpc — the menus' colours and palette layout, the CPC's: MODE 1's
 * power-on inks (the blue paper, the bright yellow pen, bright cyan), what
 * is chosen in inverse video as the CPC's cursor is, the 464's red, green
 * and blue keys for a stripe.
 *
 *   0..15    flat colours
 *   16..127  seven 16-step ramps for anti-aliased text and shapes, each from
 *            the colour it is drawn on to its own
 *   128..143 the header and footer ramp (bar -> pen): never faded
 *   144..175 two more ramps for the bars: pen -> page, bar -> page
 *   176..234 a picture (the paused CPC, the welcome's inks): 59 colours
 *   235..237 the stripe: red, green, blue
 *   238..255 spare
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdint.h>

#define C_BG        0
#define C_BAR       1
#define C_CARD      2
#define C_DIVIDER   3
#define C_ACCENT    4
#define C_ACCENT_DARK 5
#define C_WHITE     6
#define C_BLACK     7
#define C_GREY      8
#define C_GREY_MID  9
#define C_GREY_DARK 10
#define C_SEL       11  /* a chosen row */
#define C_GOLD      12  /* folders: the CPC's orange */
#define C_SEL_DIM   13
#define C_GOLD_DARK 14
#define C_SCREEN    15  /* a CPC screen inside a page (a disc's catalogue): MODE 1's blue */
#define C_CYAN      C_GREY_MID

#define RAMP_TEXT   16  /* page -> text */
#define RAMP_MUTED  32  /* page -> secondary text: cyan */
#define RAMP_ACCENT 48  /* page -> yellow (the chosen row) */
#define RAMP_SHADOW 64  /* page -> black */
#define RAMP_CARD   80  /* page -> card */
#define RAMP_ONCARD 96  /* card -> text */
#define RAMP_ONSEL  112 /* chosen row -> its blue text (inverse video) */
#define RAMP_CHROME 128 /* bar -> pen */
#define RAMP_ONWHITE 144 /* pen -> the page's blue: a label on a pen-coloured button */
#define RAMP_BARDARK 160 /* bar -> the page's blue: a dark pill on a bar */

#define ART_BASE    176
#define ART_COLORS  59
#define C_STRIPE    235 /* 3: red, green, blue */

#define RGB_PAGE      0x000070U   /* MODE 1's blue paper, a little deeper */
#define RGB_BAR       0x00003CU   /* the monitor's dark round it */
#define RGB_CARD      0x10108CU
#define RGB_DIVIDER   0x2424A8U
#define RGB_TEXT      0xFFFF80U   /* the pen: bright yellow, as pastel as reads well */
#define RGB_MUTED     0x40E0F0U   /* bright cyan */
#define RGB_ACCENT    0xFFFF00U   /* bright yellow: the cursor's block */
#define RGB_ACCENT_DARK 0x6A6A20U
#define RGB_ONSEL     0x000070U   /* text on the accent: the paper's blue */
#define RGB_GREY      0x808080U
#define RGB_GREY_MID  0x00C0C0U
#define RGB_GREY_DARK 0x30307AU
#define RGB_SEL       RGB_ACCENT
#define RGB_SEL_DIM   0x20208EU
#define RGB_GOLD      0xFF8000U   /* the CPC's orange */
#define RGB_GOLD_DARK 0x804000U
#define RGB_SCREEN    0x000080U   /* MODE 1's own blue */
#define RGB_SHADOW    0x000000U
#define RGB_CHROME    0xFFFFA0U   /* the bars' text */

/* the CPC's red, green and blue */
extern const uint32_t theme_stripe[3];

/* The menus' palette into pal_master (the art entries left alone) */
void theme_load_palette(void);
/* The 464's keys' stripe across w pixels at y, each colour a third, h high */
void theme_stripe_bar(int x, int y, int w, int h);
