/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_input.c — keyboards and pads, frank-sdk's, as the CPC and the UI see them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * frank-sdk merges the USB, PS/2 and NES inputs the board has and hands out
 * keys as HID usage codes and pads as FRANK_PAD_* bits. Each key is a place
 * on the CPC's 10x8 keyboard matrix (the earlier firmware's map: letters and
 * digits where they are, Alt is COPY, Delete is CLR, Backspace DEL, the
 * keypad's digits the CPC's f0..f9, F1..F10 too). A matrix key is held while
 * any PC key on it is.
 *
 * Hotkeys: F11 the file browser, F12 the settings, PrintScreen a
 * screenshot, Pause (or Scroll Lock) the Multiface II's STOP button,
 * Ctrl+Alt+Del a reset of the CPC. Select+Start on a pad opens the browser.
 */
#include "cpc_input.h"

#include <stdio.h>
#include <string.h>

#include "cpc_adapter.h"
#include "frank/input.h"
#include "pico/stdlib.h"

extern volatile bool g_cpc_screenshot_pending;   /* main.c */

#define HID_F11 0x44
#define HID_F12 0x45
#define HID_PRTSC 0x46
#define HID_SCROLL 0x47
#define HID_PAUSE 0x48
#define HID_DELETE 0x4C
#define MOD_CTRL 0x11
#define MOD_ALT 0x44

#define K(row, bit) (uint8_t)(0x80 | (row) << 3 | (bit))   /* 0: no CPC key */

/* HID usage -> the CPC's matrix, English */
static const uint8_t hid_cpc[256] = {
    [0x04] = K(8, 5), [0x05] = K(6, 6), [0x06] = K(7, 6), [0x07] = K(7, 5),   /* A B C D */
    [0x08] = K(7, 2), [0x09] = K(6, 5), [0x0A] = K(6, 4), [0x0B] = K(5, 4),   /* E F G H */
    [0x0C] = K(4, 3), [0x0D] = K(5, 5), [0x0E] = K(4, 5), [0x0F] = K(4, 4),   /* I J K L */
    [0x10] = K(4, 6), [0x11] = K(5, 6), [0x12] = K(4, 2), [0x13] = K(3, 3),   /* M N O P */
    [0x14] = K(8, 3), [0x15] = K(6, 2), [0x16] = K(7, 4), [0x17] = K(6, 3),   /* Q R S T */
    [0x18] = K(5, 2), [0x19] = K(6, 7), [0x1A] = K(7, 3), [0x1B] = K(7, 7),   /* U V W X */
    [0x1C] = K(5, 3), [0x1D] = K(8, 7),                                       /* Y Z */
    [0x1E] = K(8, 0), [0x1F] = K(8, 1), [0x20] = K(7, 1), [0x21] = K(7, 0),   /* 1 2 3 4 */
    [0x22] = K(6, 1), [0x23] = K(6, 0), [0x24] = K(5, 1), [0x25] = K(5, 0),   /* 5 6 7 8 */
    [0x26] = K(4, 1), [0x27] = K(4, 0),                                       /* 9 0 */
    [0x28] = K(2, 2),   /* Enter: RETURN */
    [0x29] = K(8, 2),   /* Esc: ESC */
    [0x2A] = K(9, 7),   /* Backspace: DEL */
    [0x2B] = K(8, 4),   /* Tab: TAB */
    [0x2C] = K(5, 7),   /* Space */
    [0x2D] = K(3, 1),   /* - */
    [0x2E] = K(3, 4),   /* = : the CPC's ; + */
    [0x2F] = K(2, 1),   /* [ */
    [0x30] = K(2, 3),   /* ] */
    [0x31] = K(2, 6), [0x32] = K(2, 6), [0x64] = K(2, 6),   /* \ */
    [0x33] = K(3, 5),   /* ; : the CPC's : * */
    [0x34] = K(3, 2),   /* ' : the CPC's @ | */
    [0x35] = K(3, 0),   /* ` : the CPC's ^ */
    [0x36] = K(4, 7), [0x37] = K(3, 7), [0x38] = K(3, 6),   /* , . / */
    [0x39] = K(8, 6),   /* Caps Lock */
    /* F1..F9 the CPC's f1..f9, F10 f0 */
    [0x3A] = K(1, 5), [0x3B] = K(1, 6), [0x3C] = K(0, 5), [0x3D] = K(2, 4), [0x3E] = K(1, 4),
    [0x3F] = K(0, 4), [0x40] = K(1, 2), [0x41] = K(1, 3), [0x42] = K(0, 3), [0x43] = K(1, 7),
    [0x49] = K(1, 1),   /* Insert: COPY */
    [0x4C] = K(2, 0),   /* Delete: CLR */
    [0x4F] = K(0, 1), [0x50] = K(1, 0), [0x51] = K(0, 2), [0x52] = K(0, 0),   /* cursors */
    /* the keypad: the CPC's own (f0..f9, ., ENTER) */
    [0x58] = K(0, 6),
    [0x59] = K(1, 5), [0x5A] = K(1, 6), [0x5B] = K(0, 5), [0x5C] = K(2, 4), [0x5D] = K(1, 4),
    [0x5E] = K(0, 4), [0x5F] = K(1, 2), [0x60] = K(1, 3), [0x61] = K(0, 3), [0x62] = K(1, 7),
    [0x63] = K(0, 7),
    [0xE0] = K(2, 7), [0xE4] = K(2, 7),   /* Ctrl: CONTROL */
    [0xE1] = K(2, 5), [0xE5] = K(2, 5),   /* Shift */
    [0xE2] = K(1, 1), [0xE6] = K(1, 1),   /* Alt: COPY */
};

/* the keys other keyboards have elsewhere: {usage, CPC key} */
typedef struct { uint8_t usage, key; } remap_t;
static const remap_t layout_fr[] = {   /* AZERTY */
    {0x14, K(8, 5)}, {0x04, K(8, 3)}, {0x1A, K(8, 7)}, {0x1D, K(7, 3)}, {0x33, K(4, 6)}, {0x10, K(4, 7)}, {0},
};
static const remap_t layout_de[] = {   /* QWERTZ */
    {0x1C, K(8, 7)}, {0x1D, K(5, 3)}, {0},
};
static const remap_t *layouts[4] = {NULL, layout_fr, NULL, layout_de};

static struct {
    bool ui_mode;
    bool files_request, settings_request, reset_request;
    bool reset_combo_was;
    int pad_map;
    int layout;
    uint8_t held[80];   /* PC keys (and pad buttons) on each CPC key */
} S;

/* ---- the CPC's matrix ---- */

static void cpc_key(uint8_t k, bool down) {
    if (!(k & 0x80)) return;
    const int i = k & 0x7F;
    if (i >= 80) return;
    if (down) {
        if (S.held[i]++ == 0) cpc_key_matrix_set(i >> 3, i & 7, 1);
    } else if (S.held[i]) {
        if (--S.held[i] == 0) cpc_key_matrix_set(i >> 3, i & 7, 0);
    }
}

void input_release_all(void) {
    memset(S.held, 0, sizeof(S.held));
    uint8_t *m = cpc_get_keyboard_matrix();
    memset(m, 0xFF, 16);
}

static uint8_t key_for(uint8_t usage) {
    const remap_t *r = layouts[S.layout & 3];
    for (; r && r->usage; r++)
        if (r->usage == usage) return r->key;
    return hid_cpc[usage];
}

/* ---- the UI's key queue ---- */
#define UQ 32
static struct { uint8_t usage; bool down; } uq[UQ];
static unsigned uq_head, uq_tail;

static void uq_put(uint8_t usage, bool down) {
    if (uq_head - uq_tail >= UQ) return;
    uq[uq_head % UQ].usage = usage;
    uq[uq_head % UQ].down = down;
    uq_head++;
}

bool input_ui_key(uint8_t *usage, bool *down) {
    if (uq_tail == uq_head) return false;
    *usage = uq[uq_tail % UQ].usage;
    *down = uq[uq_tail % UQ].down;
    uq_tail++;
    return true;
}

/* ---- keys from the console ---- */
#define IQ 128
static struct { uint8_t usage; bool down; uint8_t wait; } iq[IQ];
static unsigned iq_head, iq_tail;
static uint8_t inj_mods;

bool input_inject(uint8_t usage, bool down, uint8_t wait_polls) {
    if (iq_head - iq_tail >= IQ) return false;
    iq[iq_head % IQ].usage = usage;
    iq[iq_head % IQ].down = down;
    iq[iq_head % IQ].wait = wait_polls;
    iq_head++;
    return true;
}

/* PC keys held on the CPC (to release on the way into a window) */
static uint8_t pc_down[32];

static void on_key(uint8_t key, bool down, uint8_t mods) {
    switch (key) {
    case HID_F11:
        if (down && !S.ui_mode) S.files_request = true;
        else if (S.ui_mode) uq_put(key, down);
        return;
    case HID_F12:
        if (down && !S.ui_mode) S.settings_request = true;
        else if (S.ui_mode) uq_put(key, down);
        return;
    case HID_PRTSC:
        if (down && !S.ui_mode) g_cpc_screenshot_pending = true;
        return;
    case HID_PAUSE:
    case HID_SCROLL:
        if (down && !S.ui_mode) cpc_mf2_stop();
        return;
    default:
        break;
    }
    /* Ctrl+Alt+Del: a reset (any Ctrl, any Alt) */
    if (key == HID_DELETE && (mods & MOD_CTRL) && (mods & MOD_ALT)) {
        if (down && !S.reset_combo_was && !S.ui_mode) S.reset_request = true;
        S.reset_combo_was = down;
        return;
    }
    if (S.ui_mode) {
        if (key < 0xE0) uq_put(key, down);
        return;
    }
    const bool was = (pc_down[key >> 3] >> (key & 7)) & 1;
    if (down == was) return;
    if (down) pc_down[key >> 3] |= (uint8_t)(1u << (key & 7));
    else pc_down[key >> 3] &= (uint8_t)~(1u << (key & 7));
    cpc_key(key_for(key), down);
}

/* ---- typing ---- */

/* ASCII -> the CPC key, with SH where it takes SHIFT (caprice32's
 * keyboard table) */
#define SH 0x100
static int ascii_key(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return hid_cpc[0x04 + c - 'A'];
    if (c >= '1' && c <= '9') return hid_cpc[0x1E + c - '1'];
    switch (c) {
    case '0': return K(4, 0);
    case ' ': return K(5, 7);
    case '\r': return K(2, 2);
    case '!': return SH | K(8, 0);
    case '"': return SH | K(8, 1);
    case '#': return SH | K(7, 1);
    case '$': return SH | K(7, 0);
    case '%': return SH | K(6, 1);
    case '&': return SH | K(6, 0);
    case '\'': return SH | K(5, 1);
    case '(': return SH | K(5, 0);
    case ')': return SH | K(4, 1);
    case '_': return SH | K(4, 0);
    case '-': return K(3, 1);
    case '=': return SH | K(3, 1);
    case '^': return K(3, 0);
    case '@': return K(3, 2);
    case '|': return SH | K(3, 2);
    case '[': return K(2, 1);
    case '{': return SH | K(2, 1);
    case ']': return K(2, 3);
    case '}': return SH | K(2, 3);
    case ';': return K(3, 4);
    case '+': return SH | K(3, 4);
    case ':': return K(3, 5);
    case '*': return SH | K(3, 5);
    case ',': return K(4, 7);
    case '<': return SH | K(4, 7);
    case '.': return K(3, 7);
    case '>': return SH | K(3, 7);
    case '/': return K(3, 6);
    case '?': return SH | K(3, 6);
    case '\\': return K(2, 6);
    default: return 0;
    }
}

#define TYPE_HOLD 3   /* frames a key is held */
#define TYPE_GAP 3    /* frames between keys */
static char type_buf[160];
static int type_pos = -1, type_len, type_wait;
static int type_key;   /* held now, or 0 */

void input_type(const char *text, unsigned delay_frames) {
    if (type_key) {
        cpc_key((uint8_t)type_key, false);
        if (type_key & SH) cpc_key(K(2, 5), false);
        type_key = 0;
    }
    type_len = 0;
    type_pos = -1;
    if (!text || !*text) return;
    snprintf(type_buf, sizeof(type_buf), "%s", text);
    type_len = (int)strlen(type_buf);
    type_pos = 0;
    type_wait = (int)delay_frames;
}

bool input_typing(void) {
    return type_pos >= 0 && type_pos < type_len;
}

static void type_tick(void) {
    if (!input_typing() && !type_key) return;
    if (type_wait > 0) {
        type_wait--;
        return;
    }
    if (type_key) {
        cpc_key((uint8_t)type_key, false);
        if (type_key & SH) cpc_key(K(2, 5), false);
        type_key = 0;
        type_wait = TYPE_GAP;
        return;
    }
    const char c = type_buf[type_pos++];
    if (c == '\t') {
        type_wait = 50;
        return;
    }
    const int k = ascii_key(c);
    if (!k) return;
    if (k & SH) cpc_key(K(2, 5), true);
    cpc_key((uint8_t)k, true);
    type_key = k;
    type_wait = TYPE_HOLD;
}

/* ---- pads ---- */

/* the pad as keys while a window is open (frank-c64's map) */
static const struct { uint32_t bit; uint8_t usage; } pad_ui_keys[] = {
    {FRANK_PAD_UP, 0x52}, {FRANK_PAD_DOWN, 0x51}, {FRANK_PAD_LEFT, 0x50}, {FRANK_PAD_RIGHT, 0x4F},
    {FRANK_PAD_SOUTH, 0x28}, {FRANK_PAD_START, 0x28}, {FRANK_PAD_EAST, 0x29}, {FRANK_PAD_WEST, 0x2A},
    {FRANK_PAD_L1, 0x4B}, {FRANK_PAD_R1, 0x4E}, {FRANK_PAD_SELECT, 0x45},
};
static uint32_t pad_ui_held, pad_cpc_held;
static bool pad_combo_was;

/* the pad's CPC keys, per map: up down left right fire1 fire2 start */
static const uint8_t pad_keys[2][7] = {
    /* joystick 0: row 9 (FIRE1 is bit 4, FIRE2 bit 5); START is SPACE */
    {K(9, 0), K(9, 1), K(9, 2), K(9, 3), K(9, 4), K(9, 5), K(5, 7)},
    /* the cursor keys, COPY and SPACE, START RETURN */
    {K(0, 0), K(0, 2), K(1, 0), K(0, 1), K(1, 1), K(5, 7), K(2, 2)},
};

static uint32_t pad_actions(uint32_t p) {
    uint32_t a = 0;
    if (p & FRANK_PAD_UP) a |= 1u << 0;
    if (p & FRANK_PAD_DOWN) a |= 1u << 1;
    if (p & FRANK_PAD_LEFT) a |= 1u << 2;
    if (p & FRANK_PAD_RIGHT) a |= 1u << 3;
    if (p & (FRANK_PAD_SOUTH | FRANK_PAD_WEST)) a |= 1u << 4;
    if (p & (FRANK_PAD_EAST | FRANK_PAD_NORTH)) a |= 1u << 5;
    if (p & FRANK_PAD_START) a |= 1u << 6;
    return a;
}

static void pad_release(void) {
    const int map = S.pad_map;
    for (int i = 0; i < 7; i++)
        if ((pad_cpc_held >> i) & 1 && map >= 0 && map < 2) cpc_key(pad_keys[map][i], false);
    pad_cpc_held = 0;
}

static void pads_poll(void) {
    const uint32_t pad = frank_input_pad(0) | frank_input_pad(1);
    if (S.ui_mode) {
        for (unsigned i = 0; i < sizeof(pad_ui_keys) / sizeof(pad_ui_keys[0]); i++) {
            const bool down = (pad & pad_ui_keys[i].bit) != 0, was = (pad_ui_held & pad_ui_keys[i].bit) != 0;
            if (down != was) uq_put(pad_ui_keys[i].usage, down);
        }
        pad_ui_held = pad;
        return;
    }
    const bool combo = (pad & FRANK_PAD_SELECT) && (pad & FRANK_PAD_START);
    if (combo && !pad_combo_was) S.files_request = true;
    pad_combo_was = combo;

    const int map = S.pad_map;
    if (map < 0 || map >= 2) return;
    const uint32_t a = combo ? 0 : pad_actions(pad);
    for (int i = 0; i < 7; i++) {
        const uint32_t bit = 1u << i;
        if ((a ^ pad_cpc_held) & bit) cpc_key(pad_keys[map][i], (a & bit) != 0);
    }
    pad_cpc_held = a;
}

void audio_dvi_check(void);   /* the audio module */

void input_poll(void) {
    frank_input_poll();
    audio_dvi_check();   /* DEL at power-on: the sound off HDMI */
    frank_key_t ev;
    while (frank_input_key(&ev)) on_key(ev.key, ev.down, ev.modifiers);

    if (iq_tail != iq_head) {
        if (iq[iq_tail % IQ].wait) {
            iq[iq_tail % IQ].wait--;
        } else {
            const uint8_t u = iq[iq_tail % IQ].usage;
            const bool d = iq[iq_tail % IQ].down;
            iq_tail++;
            if (u >= 0xE0 && u <= 0xE7) {
                const uint8_t m = (uint8_t)(1u << (u - 0xE0));
                inj_mods = d ? (uint8_t)(inj_mods | m) : (uint8_t)(inj_mods & ~m);
            }
            on_key(u, d, inj_mods);
        }
    }
    pads_poll();
    if (!S.ui_mode) type_tick();
}

void input_init(void) {
    memset(&S, 0, sizeof(S));
    frank_input_init();
}

void input_set_ui_mode(bool ui) {
    if (ui == S.ui_mode) return;
    S.ui_mode = ui;
    /* keys held across the switch must not stay pressed on the other side */
    pad_release();
    memset(pc_down, 0, sizeof(pc_down));
    input_release_all();
    type_key = 0;
    uq_head = uq_tail = 0;
    pad_ui_held = frank_input_pad(0) | frank_input_pad(1);
}

bool input_take_files_request(void) {
    const bool r = S.files_request;
    S.files_request = false;
    return r;
}

bool input_take_settings_request(void) {
    const bool r = S.settings_request;
    S.settings_request = false;
    return r;
}

bool input_take_reset_request(void) {
    const bool r = S.reset_request;
    S.reset_request = false;
    return r;
}

void input_set_pad_map(int map) {
    if (map < 0 || map >= CPC_PAD_COUNT) map = CPC_PAD_JOYSTICK;
    pad_release();
    S.pad_map = map;
}

void input_set_layout(int layout) {
    memset(pc_down, 0, sizeof(pc_down));
    input_release_all();
    S.layout = layout & 3;
}
