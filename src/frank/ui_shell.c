/*
 * frank-cpc — Amstrad CPC for RP2350
 * ui_shell.c — the welcome screen and the shared requests.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The welcome is the CPC's start-up screen grown a little, in MODE 1's
 * inks and the CPC's own characters: the name at double size, the board's
 * facts, and the machine's sign-on message typed out down to its "Ready"
 * and the cursor. Eight seconds, or any key.
 */
#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "cpc_audio.h"
#include "cpc_media.h"
#include "cpc_settings.h"
#include "cpc_video.h"
#include "cpc_input.h"
#include "frank/platform.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"

#define WELCOME_MS 8000u

extern bool sd_card_ok;   /* main.c */
extern void main_console_poll(void);

/* ---- the page ---- */

static void info_row(int y, const char *label, const char *value, uint8_t vc) {
    ui_text(8, y, label, U_CYAN);
    ui_text_n(80, y, value, 29, vc);
}

static void media_row(int y, const char *label, const char *path) {
    char name[32];
    if (path) ui_short_name(name, sizeof(name), path, 29);
    info_row(y, label, path ? name : "empty", path ? U_YELLOW : U_GREY);
}

static void screen(const char *notice, uint32_t t) {
    char line[64];
    const cpc_settings_t *s = &g_cpc_settings;
    ui_fill(0, 0, UI_W, UI_H, U_BLUE);

    /* the name, in the CPC's own characters at double size */
    ui_text_scaled(8, 12, "FRANK CPC", 2, 2, U_YELLOW);
    ui_text_right(UI_W - 8, 20, "v" CPC_VERSION, U_CYAN);
    ui_text(8, 34, "Amstrad CPC 464, 664 and 6128", U_CYAN);
    ui_fill(8, 46, UI_W - 16, 1, U_CYAN);

    /* the facts */
    static const char *const mem[3] = {"64K", "128K", "576K"};
    snprintf(line, sizeof(line), "%s, %s", cpc_model_name(s->model), mem[s->memory % 3]);
    info_row(54, "Machine", line, U_YELLOW);
    snprintf(line, sizeof(line), "FRANK %s, %u MHz", CPC_BOARD_ID, (unsigned)(clock_get_hz(clk_sys) / 1000000));
    info_row(64, "Board", line, U_YELLOW);
    snprintf(line, sizeof(line), "%s, sound %s", vid_output_name(), audio_name());
    info_row(74, "Output", line, U_YELLOW);
    media_row(84, "Drive A", media_disc_path(0));
    media_row(94, "Drive B", media_disc_path(1));
    media_row(104, "Tape", media_tape_path());
    info_row(114, "Card", sd_card_ok ? CPC_DISK_DIR : "no SD card", sd_card_ok ? U_YELLOW : U_RED);
    ui_fill(8, 128, UI_W - 16, 1, U_CYAN);

    /* the machine's own sign-on, typed out as it comes up */
    static const char *const customers[8] = {"Amstrad", "Schneider", "ISP", "Triumph",
                                             "Saisho", "Solavox", "Awa", "Orion"};
    char l1[48], l2[48];
    snprintf(l1, sizeof(l1), "%s %s Microcomputer  (v%d)", customers[s->customer & 7],
             s->model == CPC_MODEL_6128 ? "128K" : "64K", s->model + 1);
    snprintf(l2, sizeof(l2), "%s1985 Amstrad Consumer Electronics plc", ui_rom_font() ? "\xA4" : "(c)");
    const char *banner[6] = {l1, l2, "          and Locomotive Software Ltd.",
                             s->model == CPC_MODEL_464 ? "BASIC 1.0" : "BASIC 1.1", "", "Ready"};
    const int typed = (int)(t / 25);
    int done = 0, y = 138;
    for (int i = 0; i < 6; i++, y += 10) {
        const int len = (int)strlen(banner[i]);
        int show = typed - done;
        if (show < 0) break;
        if (show > len) show = len;
        ui_text_n(8, y, banner[i], show, U_YELLOW);
        if (i == 5 && show == len && (t / 400) % 2 == 0) ui_fill(8, y + 10, 8, 8, U_YELLOW);
        done += len + 4;
    }

    static const char *const keys[] = {"F11", "Files", "F12", "Settings", NULL};
    ui_keys(keys);
    if (notice) {
        ui_text_right(UI_W - 8, 219, notice, U_RED);
    } else if (!sd_card_ok) {
        ui_text_right(UI_W - 8, 219, "No SD card", U_RED);
    } else {
        const unsigned left = t < WELCOME_MS ? (WELCOME_MS - t + 999) / 1000 : 0;
        snprintf(line, sizeof(line), "Any key, or %u", left);
        ui_text_right(UI_W - 8, 219, line, U_CYAN);
    }
    ui_status("(c) 2026 Mikhail Matveev", U_CYAN);
}

void ui_shell_welcome(const char *notice) {
    input_set_ui_mode(true);
    ui_begin();
    ui_key_flush();
    const uint32_t t0 = to_ms_since_boot(get_absolute_time());
    for (;;) {
        const uint32_t t = to_ms_since_boot(get_absolute_time()) - t0;
        screen(notice, t);
        if (t >= 1500) cpc_settings_boot_ok();   /* 1.5 s up: the clock works */
        ui_present();
        if (t >= WELCOME_MS) break;
        if (ui_key(10) >= 0) break;
    }
    cpc_settings_boot_ok();
    ui_end();
    input_set_ui_mode(false);
}

void ui_shell_halt(const char *what, const char *line1, const char *line2) {
    input_set_ui_mode(true);
    ui_begin();
    cpc_settings_boot_ok();
    for (;;) {
        const uint32_t t = to_ms_since_boot(get_absolute_time());
        (void)t;
        ui_fill(0, 0, UI_W, UI_H, U_BLUE);
        ui_text_scaled(8, 12, "FRANK CPC", 2, 2, U_YELLOW);
        ui_text_right(UI_W - 8, 20, "v" CPC_VERSION, U_CYAN);
        ui_fill(8, 34, UI_W - 16, 1, U_CYAN);
        ui_text_center(0, UI_W, 84, what, U_RED);
        if (line1) ui_text_center(0, UI_W, 104, line1, U_YELLOW);
        if (line2) ui_text_center(0, UI_W, 116, line2, U_YELLOW);
        ui_text_center(0, UI_W, 150, "github.com/rh1tech/frank-cpc", U_CYAN);
        ui_status(NULL, U_YELLOW);
        ui_present();
        ui_key(20);
    }
}

/* ---- the shared requests: a CPC text window over the page ---- */

static void box(int x0, int y0, int x1, int y1, const char *title, uint8_t band) {
    ui_fill(x0 - 4, y0 - 4, x1 - x0 + 8, y1 - y0 + 8, U_BLUE);
    ui_frame(x0, y0, x1 - x0, y1 - y0, band);
    ui_frame(x0 + 2, y0 + 2, x1 - x0 - 4, y1 - y0 - 4, band);
    const int w = ui_text_w(title) + 8;
    ui_fill(x0 + 8, y0 - 4, w, 10, band);
    ui_text(x0 + 12, y0 - 3, title, U_BLUE);
}

static void button(int cx, int y, const char *label, bool selected) {
    const int w = ui_text_w(label) + 20;
    const int x = cx - w / 2;
    ui_fill(x, y, w, 12, selected ? U_YELLOW : U_BLUE);
    ui_frame(x, y, w, 12, U_YELLOW);
    ui_text_center(x, x + w, y + 2, label, selected ? U_BLUE : U_YELLOW);
}

void ui_notice(const char *title, const char *line1, const char *line2) {
    const int w = 264, h = 72;
    const int x0 = (UI_W - w) / 2, y0 = (UI_H - h) / 2;
    ui_key_flush();
    box(x0, y0, x0 + w, y0 + h, title, U_CYAN);
    ui_text_center(x0, x0 + w, y0 + 22, line1, U_YELLOW);
    if (line2) ui_text_center(x0, x0 + w, y0 + 33, line2, U_YELLOW);
    button(x0 + w / 2, y0 + h - 18, "OK", true);
    ui_present();
    ui_key(-1);
}

bool ui_confirm(const char *title, const char *text) {
    const int w = 264, h = 62;
    const int x0 = (UI_W - w) / 2, y0 = (UI_H - h) / 2;
    bool yes = false;
    for (;;) {
        box(x0, y0, x0 + w, y0 + h, title, U_RED);
        ui_text_center(x0, x0 + w, y0 + 22, text, U_YELLOW);
        button(x0 + 70, y0 + h - 18, "Yes", yes);
        button(x0 + w - 70, y0 + h - 18, "No", !yes);
        ui_present();
        const int k = ui_key(-1);
        if (k == UIK_LEFT || k == UIK_RIGHT || k == UIK_TAB) yes = !yes;
        else if (ui_key_char(k) == 'y') return true;
        else if (ui_key_char(k) == 'n' || k == UIK_ESCAPE) break;
        else if (k == UIK_ENTER || k == UIK_KP_ENTER) return yes;
    }
    return false;
}
