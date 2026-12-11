/*
 * frank-cpc — Amstrad CPC for RP2350
 * ui_gfx.c — drawing for the firmware UI, in the CPC's colours and font.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "cpc_adapter.h"
#include "cpc_video.h"
#include "font8x8.h"
#include "pico/stdlib.h"

/* the font: the CPC firmware's (bit 7 the leftmost pixel) or the plain one
 * (bit 0 the leftmost) */
static const uint8_t *font;
static bool font_msb_left;

/* the UI's colours: MODE 1's power-on inks (blue, bright yellow, bright
 * cyan, bright red), and the CPC's colours for what is dimmed or absent */
static const uint32_t ui_rgb[VID_UI_COUNT] = {
    0x000080, 0xFFFF00, 0x00FFFF, 0xFF0000, 0xFFFFFF, 0x000000, 0x00FF00, 0x0000FF,
    0x0080FF, 0xFF8000, 0xFF00FF, 0xFFFF80, 0x808080, 0x000080, 0x008080, 0x808080,
};

/* ---- drawing off screen ----
 * Between ui_begin() and ui_end() everything draws into the framebuffer
 * that is not on screen, and ui_present() moves the rows that changed onto
 * the screen right after vertical sync, from the top: the copy (a few
 * microseconds a row) stays ahead of the beam, so the screen goes from the
 * old picture to the new one and shows nothing in between. */
static bool drawing_back;
static int dirty_y0 = UI_H, dirty_y1 = -1;

static inline uint8_t *ui_row(int y) {
    return drawing_back ? vid_back_row(y) : vid_row(y);
}

static inline void dirty(int y0, int y1) {
    if (y0 < 0) y0 = 0;
    if (y1 >= UI_H) y1 = UI_H - 1;
    if (y0 < dirty_y0) dirty_y0 = y0;
    if (y1 > dirty_y1) dirty_y1 = y1;
}

void ui_gfx_init(void) {
    font = cpc_rom_font();
    font_msb_left = font != NULL;
    if (!font) font = font_8x8;
}

bool ui_rom_font(void) {
    return font_msb_left;
}

void ui_begin(void) {
    ui_gfx_init();   /* the ROM may have come since */
    vid_set_ui_palette(true, ui_rgb);
    for (int y = 0; y < UI_H; y++) memcpy(vid_back_row(y), vid_row(y), UI_W);
    drawing_back = true;
    dirty_y0 = UI_H;
    dirty_y1 = -1;
}

void ui_present(void) {
    if (!drawing_back || dirty_y1 < dirty_y0) return;
    vid_wait_vsync();
    for (int y = dirty_y0; y <= dirty_y1; y++) memcpy(vid_row(y), vid_back_row(y), UI_W);
    dirty_y0 = UI_H;
    dirty_y1 = -1;
}

void ui_end(void) {
    ui_present();
    drawing_back = false;
    vid_set_ui_palette(false, NULL);
}

void ui_fill(int x, int y, int w, int h, uint8_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > UI_W) w = UI_W - x;
    if (y + h > UI_H) h = UI_H - y;
    if (w <= 0 || h <= 0) return;
    for (int r = 0; r < h; r++) memset(ui_row(y + r) + x, c, (size_t)w);
    dirty(y, y + h - 1);
}

void ui_px(int x, int y, uint8_t c) {
    if ((unsigned)x >= UI_W || (unsigned)y >= UI_H) return;
    ui_row(y)[x] = c;
    dirty(y, y);
}

void ui_frame(int x, int y, int w, int h, uint8_t c) {
    ui_fill(x, y, w, 1, c);
    ui_fill(x, y + h - 1, w, 1, c);
    ui_fill(x, y, 1, h, c);
    ui_fill(x + w - 1, y, 1, h, c);
}

const uint8_t *ui_font_glyph(uint8_t code) {
    return font + code * 8;
}

static inline bool lit(uint8_t bits, int k) {
    return font_msb_left ? (bits & (0x80 >> k)) != 0 : (bits & (1 << k)) != 0;
}

/* one character, each font pixel xs wide and ys high */
static void put_char(int x, int y, uint8_t code, uint8_t fg, int xs, int ys) {
    const uint8_t *g = ui_font_glyph(code);
    for (int r = 0; r < 8 * ys; r++) {
        const int yy = y + r;
        if ((unsigned)yy >= UI_H) continue;
        const uint8_t bits = g[r / ys];
        if (!bits) continue;
        uint8_t *row = ui_row(yy);
        for (int k = 0; k < 8 * xs; k++) {
            const int xx = x + k;
            if ((unsigned)xx < UI_W && lit(bits, k / xs)) row[xx] = fg;
        }
    }
    dirty(y, y + 8 * ys - 1);
}

void ui_char(int x, int y, uint8_t code, uint8_t fg) {
    put_char(x, y, code, fg, 1, 1);
}

int ui_text_n(int x, int y, const char *s, int max_chars, uint8_t fg) {
    for (int n = 0; *s && n < max_chars; s++, n++, x += UI_FONT_W) put_char(x, y, (uint8_t)*s, fg, 1, 1);
    return x;
}

int ui_text(int x, int y, const char *s, uint8_t fg) {
    return ui_text_n(x, y, s, 1 << 30, fg);
}

int ui_text_scaled(int x, int y, const char *s, int xs, int ys, uint8_t fg) {
    for (; *s; s++, x += UI_FONT_W * xs) put_char(x, y, (uint8_t)*s, fg, xs, ys);
    return x;
}

int ui_text_w(const char *s) {
    return (int)strlen(s) * UI_FONT_W;
}

void ui_text_center(int x0, int x1, int y, const char *s, uint8_t fg) {
    ui_text(x0 + (x1 - x0 - ui_text_w(s)) / 2, y, s, fg);
}

void ui_text_right(int x1, int y, const char *s, uint8_t fg) {
    ui_text(x1 - ui_text_w(s), y, s, fg);
}

void ui_short_name(char *dst, size_t n, const char *path, int max_chars) {
    const char *base = strrchr(path, '/');
    snprintf(dst, n, "%s", base ? base + 1 : path);
    char *dot = strrchr(dst, '.');
    if (dot && dot != dst) *dot = 0;
    if ((int)strlen(dst) > max_chars && max_chars > 1 && (size_t)max_chars < n) {
        dst[max_chars - 1] = '~';
        dst[max_chars] = 0;
    }
}

/* ---- the page ----
 * MODE 1's four inks and nothing else: blue paper, bright yellow pen,
 * bright cyan, bright red. Emphasis is inverse video, as the CPC's cursor;
 * frames are single lines, as a CP/M or Protext window. */

/* row 0..9: the name and the window's title, a rule under them */
void ui_page(const char *title) {
    ui_fill(0, 0, UI_W, UI_H, U_BLUE);
    int x = ui_text(8, 4, "FRANK CPC", U_YELLOW);
    if (title) ui_text(x + 16, 4, title, U_CYAN);
    ui_text_right(UI_W - 8, 4, "v" CPC_VERSION " " CPC_BOARD_ID, U_CYAN);
    ui_fill(8, 15, UI_W - 16, 1, U_CYAN);
}

void ui_panel(int x0, int y0, int x1, int y1, const char *title, bool focused) {
    const uint8_t edge = focused ? U_CYAN : U_DKGREY;
    ui_fill(x0, y0, x1 - x0, y1 - y0, U_BLUE);
    ui_frame(x0, y0, x1 - x0, y1 - y0, edge);
    if (title) {
        /* the title sits in the top line, in inverse video */
        const int w = ui_text_w(title) + 8;
        ui_fill(x0 + 6, y0 - 5, w, 10, edge);
        ui_text(x0 + 10, y0 - 4, title, U_BLUE);
    }
}

void ui_keys(const char *const *km) {
    ui_fill(0, 214, UI_W, 16, U_BLUE);
    int x = 8;
    for (; km && km[0] && km[1]; km += 2) {
        const int w = ui_text_w(km[0]) + 4 + 8 + ui_text_w(km[1]);
        if (x + w > UI_W - 8) break;
        /* the key in inverse video, what it does after it */
        ui_fill(x, 218, ui_text_w(km[0]) + 4, 10, U_YELLOW);
        x = ui_text(x + 2, 219, km[0], U_BLUE) + 2;
        x = ui_text(x + 6, 219, km[1], U_YELLOW) + 14;
    }
}

void ui_status(const char *s, uint8_t fg) {
    ui_fill(0, 230, UI_W, 10, U_BLUE);
    if (s && *s) ui_text_n(8, 231, s, UI_COLS - 2, fg);
}
