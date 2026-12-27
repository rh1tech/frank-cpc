/*
 * frank-cpc — the menu over the paused CPC (see ingame.h)
 *
 * The paused picture fills the screen at 2x, every other pixel black (an
 * old monitor's dimmed picture), its colours folded into the art entries.
 * Over it a CPC text window: the blue paper in a single-line frame of the
 * pen's yellow, PAUSED in the CPC's letters, the items in inverse video
 * when chosen.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ingame.h"

#include <stdio.h>
#include <string.h>

#include "ui_core.h"

#define CARD_W (text_is_crisp() ? 464 : 336)   /* composite's letters are wider */
#define CARD_X ((640 - CARD_W) / 2)
#define ITEM_H 30

static const ingame_ctx_t *ctx;
static int items[IG_SETTINGS + 1], nitems;
static uint8_t map[256] UI_PSRAM_BSS;

/* the shot's colours into the art entries: each used index its own entry
 * while there is room, the nearest one taken after */
static void palette(void) {
    theme_load_palette();
    bool used[256] = {false};
    for (int i = 0; i < SHOT_W * SHOT_H; i++) used[ctx->shot[i]] = true;
    uint32_t col[ART_COLORS];
    int n = 0;
    for (int i = 0; i < 256; i++) {
        if (!used[i]) continue;
        const uint32_t c = (uint32_t)ctx->rgb[i][0] << 16 | (uint32_t)ctx->rgb[i][1] << 8 | ctx->rgb[i][2];
        int j = 0;
        while (j < n && col[j] != c) j++;
        if (j == n && n < ART_COLORS) col[n++] = c;
        if (j == n) {   /* full: the nearest */
            int best = 1 << 30;
            for (int k = 0; k < n; k++) {
                const int dr = (int)(col[k] >> 16) - (int)(c >> 16), dg = (int)(col[k] >> 8 & 255) - (int)(c >> 8 & 255),
                          db = (int)(col[k] & 255) - (int)(c & 255);
                const int e = dr * dr + dg * dg + db * db;
                if (e < best) best = e, j = k;
            }
        }
        map[i] = (uint8_t)j;
    }
    for (int i = 0; i < n; i++) pal_set(ART_BASE + i, col[i]);
}

static void draw_backdrop(void) {
    for (int y = 0; y < 480; y++) {
        uint8_t *d = ui_bg + y * GFX_W;
        const uint8_t *s = ctx->shot + (y / 2) * SHOT_W;
        for (int x = 0; x < 640; x++) d[x] = (x + y) & 1 ? C_BLACK : (uint8_t)(ART_BASE + map[s[x / 2]]);
    }
}

static const char *label(int m) {
    switch (m) {
    case IG_RESUME: return "Resume";
    case IG_FILES: return "Discs, tapes, snapshots, cartridges";
    case IG_RUN_DISC: return "Run the disc in drive A";
    case IG_RUN_TAPE: return "Run the tape";
    case IG_SNAP_SAVE: return "Save a snapshot";
    case IG_SNAP_LOAD: return "Load the snapshot";
    case IG_MULTIFACE: return "Multiface STOP";
    case IG_RESET: return "Reset the CPC";
    default: return "Settings";
    }
}

static int card_h(void) { return 100 + nitems * ITEM_H + 44; }

static void draw_card(int sel) {
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    gfx_target(ui_back);
    const int h = card_h(), y0 = (480 - h) / 2;
    if (ui_hal_shadow()) gfx_shadow(CARD_X, y0 + 8, CARD_W, h, 2, 16, 12, RAMP_SHADOW);
    gfx_fill(CARD_X, y0, CARD_W, h, C_BG);
    /* the text window's frame: a single line of the pen, inset */
    gfx_fill(CARD_X + 6, y0 + 6, CARD_W - 12, 2, C_ACCENT);
    gfx_fill(CARD_X + 6, y0 + h - 8, CARD_W - 12, 2, C_ACCENT);
    gfx_fill(CARD_X + 6, y0 + 6, 2, h - 12, C_ACCENT);
    gfx_fill(CARD_X + CARD_W - 8, y0 + 6, 2, h - 12, C_ACCENT);
    pix_draw_center(GFX_W / 2, y0 + 22, "PAUSED", 3, C_ACCENT, NULL, C_BLACK);
    theme_stripe_bar(GFX_W / 2 - 54, y0 + 54, 108, 3);
    text_draw_center(&font_bold, GFX_W / 2, y0 + 82, ctx->title, RAMP_MUTED);
    for (int i = 0; i < nitems; i++) {
        const int y = y0 + 98 + i * ITEM_H;
        const bool chosen = i == sel;
        if (chosen) gfx_fill(CARD_X + 16, y, CARD_W - 32, ITEM_H - 4, C_ACCENT);
        text_draw(&font_body, CARD_X + 28, y + 18, label(items[i]), chosen ? RAMP_ONSEL : RAMP_TEXT);
    }
    char line[64];
    text_level_max(10);
    text_draw_center(&font_small, GFX_W / 2, y0 + h - 18, ui_hint_line(line, sizeof line, "choose", "resume"), RAMP_TEXT);
    text_level_max(15);
}

ig_result_t ingame_menu(const ingame_ctx_t *c) {
    ctx = c;
    nitems = 0;
    items[nitems++] = IG_RESUME;
    items[nitems++] = IG_FILES;
    if (c->disc_a) items[nitems++] = IG_RUN_DISC;
    if (c->tape) items[nitems++] = IG_RUN_TAPE;
    items[nitems++] = IG_SNAP_SAVE;
    if (c->snapshot) items[nitems++] = IG_SNAP_LOAD;
    if (c->multiface) items[nitems++] = IG_MULTIFACE;
    items[nitems++] = IG_RESET;
    items[nitems++] = IG_SETTINGS;
    palette();
    draw_backdrop();
    int sel = 0;
    draw_card(sel);
    ui_show(0);
    ui_present();
    ui_fade_in(10);
    ui_input_flush();
    for (;;) {
        uint32_t in = ui_input(NULL);
        if (!in) {
            if (ui_hints_stale()) draw_card(sel), ui_present();
            ui_hal_wait_vblank();
            continue;
        }
        if (in & (UI_BTN_B | UI_BTN_START | UI_BTN_MENU)) sel = 0, in = UI_BTN_A;
        if (in & UI_BTN_FILES) {
            ui_fade_out(8);
            return IG_FILES;
        }
        if (in & UI_BTN_UP) sel = (sel + nitems - 1) % nitems;
        if (in & UI_BTN_DOWN) sel = (sel + 1) % nitems;
        if (in & UI_BTN_A) {
            ui_fade_out(8);
            return (ig_result_t)items[sel];
        }
        draw_card(sel);
        ui_present();
    }
}
