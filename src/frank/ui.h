/*
 * frank-cpc — Amstrad CPC for RP2350
 * ui.h — the firmware UI: the welcome screen, the file browser (F11), the
 *        settings (F12), and what they are built from.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The look is the CPC's own: MODE 1's power-on inks only (blue paper,
 * bright yellow pen, bright cyan, bright red), the firmware's character set
 * (from the ROM on the card; a plain 8x8 font when there is none), text
 * windows framed in single lines, the selection and the keys in inverse
 * video as the CPC's cursor. The shape is the siblings' (frank-c64, frank-apple, frank-amiga, frank-micro):
 * the settings a list on the left and the chosen entry on the right, the
 * file browser a list with the drives beside it.
 *
 * Everything draws into the framebuffer that is not on screen and
 * ui_present() copies what changed onto the screen after vertical sync, so
 * a redraw never flickers. The emulation is stopped while a window is open;
 * the UI's colours take palette entries 224..239 (cpc_video.h) until it
 * closes.
 */
#ifndef FRANK_UI_H
#define FRANK_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UI_W 320
#define UI_H 240
#define UI_FONT_W 8
#define UI_FONT_H 8
#define UI_COLS (UI_W / UI_FONT_W)   /* 40, as MODE 1 */

/* ---- the UI's palette: 224..239, the CPC's own colours ---- */
enum {
    U_BLUE = 224,   /* MODE 1's paper */
    U_YELLOW,       /* bright yellow: MODE 1's pen */
    U_CYAN,         /* bright cyan */
    U_RED,          /* bright red */
    U_WHITE,        /* bright white */
    U_BLACK,
    U_GREEN,        /* bright green */
    U_BRBLUE,       /* bright blue */
    U_SKY,          /* sky blue */
    U_ORANGE,
    U_MAGENTA,      /* bright magenta */
    U_PYELLOW,      /* pastel yellow */
    U_GREY,         /* the CPC's (half) white */
    U_DKBLUE,       /* a window's ground: MODE 1's blue too */
    U_DKGREY,       /* dim rules: the CPC's (half) cyan */
    U_KEYCAP,       /* spare */
};

/* ---- ui_gfx.c: drawing ---- */

void ui_gfx_init(void);   /* the font: the firmware ROM's, or the plain one */
/* A window's session: ui_begin() takes the UI's colours, copies the picture
 * to the buffer off screen and sends the drawing there; ui_present() shows
 * what changed, after vertical sync; ui_end() shows the rest and gives the
 * colours back. */
void ui_begin(void);
void ui_present(void);
void ui_end(void);

void ui_fill(int x, int y, int w, int h, uint8_t c);
void ui_px(int x, int y, uint8_t c);
void ui_frame(int x, int y, int w, int h, uint8_t c);   /* a 1-pixel outline */
/* the CPC's characters, 8x8: transparent ground; returns the end x */
int ui_text(int x, int y, const char *s, uint8_t fg);
int ui_text_n(int x, int y, const char *s, int max_chars, uint8_t fg);
/* each character's pixels xs wide and ys high */
int ui_text_scaled(int x, int y, const char *s, int xs, int ys, uint8_t fg);
int ui_text_w(const char *s);
void ui_text_center(int x0, int x1, int y, const char *s, uint8_t fg);
void ui_text_right(int x1, int y, const char *s, uint8_t fg);
/* one character by its code (0..255: the CPC's graphics too) */
void ui_char(int x, int y, uint8_t code, uint8_t fg);
bool ui_rom_font(void);   /* the CPC's own font is in use */
const uint8_t *ui_font_glyph(uint8_t code);
/* a file's name to show: no directory, no extension, at most max_chars
 * (a '~' where it was cut) */
void ui_short_name(char *dst, size_t n, const char *path, int max_chars);

/* the page: the name, the window's title and the version over a rule, the
 * blue paper below */
void ui_page(const char *title);
/* a text window: a single-line frame, its title in the top line in inverse video */
void ui_panel(int x0, int y0, int x1, int y1, const char *title, bool focused);
/* the key bar on rows 214..229: keys in inverse video and what they do; NULL ends it */
void ui_keys(const char *const *keys_and_meanings);
/* the status line (231..238): a message, or nothing */
void ui_status(const char *s, uint8_t fg);

/* ---- ui_key.c: keys for the UI, with auto-repeat ---- */

/* HID usage codes, the ones the UI reads */
#define UIK_ENTER      0x28
#define UIK_ESCAPE     0x29
#define UIK_BACKSPACE  0x2A
#define UIK_TAB        0x2B
#define UIK_SPACE      0x2C
#define UIK_F11        0x44
#define UIK_F12        0x45
#define UIK_HOME       0x4A
#define UIK_PGUP       0x4B
#define UIK_DELETE     0x4C
#define UIK_END        0x4D
#define UIK_PGDN       0x4E
#define UIK_RIGHT      0x4F
#define UIK_LEFT       0x50
#define UIK_DOWN       0x51
#define UIK_UP         0x52
#define UIK_KP_ENTER   0x58

/* The next key press (a HID usage code, with auto-repeat on the navigation
 * keys), or -1 after timeout_ms (-1: wait). Polls the inputs, the console
 * and the watchdog meanwhile. */
int ui_key(int timeout_ms);
void ui_key_flush(void);
/* the letter or digit a usage code stands for (a-z, 0-9), or 0 */
char ui_key_char(int usage);

/* ---- ui_shell.c: the welcome screen and the requests ---- */

/* The welcome screen with the board's facts, about eight seconds (any key
 * cuts it short). `notice`: a line in red, or NULL. */
void ui_shell_welcome(const char *notice);
/* The screen for a board that cannot run the CPC (no PSRAM, no ROMs):
 * stays, the console alive. */
void __attribute__((noreturn)) ui_shell_halt(const char *what, const char *line1, const char *line2);
/* a message box that stays until any key */
void ui_notice(const char *title, const char *line1, const char *line2);
/* a Yes/No request; true on Yes */
bool ui_confirm(const char *title, const char *text);

/* ---- ui_files.c: the file browser (F11) ---- */
void ui_files_run(void);

/* ---- ui_menu.c: the settings (F12) ---- */
void ui_menu_run(void);

#ifdef __cplusplus
}
#endif

#endif /* FRANK_UI_H */
