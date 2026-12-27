/*
 * frank-cpc — the menu screens rendered on the desktop, through the same
 * drawing code as the firmware, to PPM files (tools/host_render.sh makes
 * PNGs of them). The browser's files and the CPC's ROM font come from $SD
 * (a copy of the card).
 *
 *   SD=/path/to/card host_render OUT_DIR
 *
 * FN_PIO=1 shows the colours of the PIO output (the DC-balanced levels);
 * CVBS=1 composite's text; KBD=1 the keyboard's hints.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "ff.h"
#include "ui/browser.h"
#include "ui/ingame.h"
#include "ui/settings_ui.h"
#include "ui/ui_core.h"
#include "ui/welcome.h"

/* ---- FatFs on stdio ---- */

static void sd_path(char *out, size_t n, const char *p) {
    const char *root = getenv("SD") ? getenv("SD") : ".";
    snprintf(out, n, "%s/%s", root, p);
}
FRESULT f_open(FIL *f, const char *path, int mode) {
    (void)mode;
    char p[512];
    sd_path(p, sizeof p, path);
    f->fp = fopen(p, "rb");
    return f->fp ? FR_OK : FR_NO_FILE;
}
FRESULT f_read(FIL *f, void *buf, UINT n, UINT *got) {
    *got = (UINT)fread(buf, 1, n, f->fp);
    return FR_OK;
}
FRESULT f_lseek(FIL *f, FSIZE_t pos) { return fseek(f->fp, (long)pos, SEEK_SET) ? FR_NO_FILE : FR_OK; }
FRESULT f_close(FIL *f) {
    fclose(f->fp);
    return FR_OK;
}
FRESULT f_stat(const char *path, FILINFO *fi) {
    char p[512];
    sd_path(p, sizeof p, path);
    struct stat st;
    if (stat(p, &st)) return FR_NO_FILE;
    if (fi) fi->fsize = (FSIZE_t)st.st_size;
    return FR_OK;
}
FRESULT f_opendir(FFDIR *d, const char *path) {
    sd_path(d->path, sizeof d->path, path);
    d->d = opendir(d->path);
    return d->d ? FR_OK : FR_NO_FILE;
}
FRESULT f_readdir(FFDIR *d, FILINFO *fi) {
    struct dirent *e = readdir(d->d);
    if (!e) {
        fi->fname[0] = 0;
        return FR_OK;
    }
    snprintf(fi->fname, sizeof fi->fname, "%s", e->d_name);
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", d->path, e->d_name);
    struct stat st;
    stat(p, &st);
    fi->fsize = (FSIZE_t)st.st_size;
    fi->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
    return FR_OK;
}
FRESULT f_closedir(FFDIR *d) {
    closedir(d->d);
    return FR_OK;
}

/* ---- ui_hal on the desktop ---- */

static uint8_t fb[UI_SCREEN_W * UI_SCREEN_H];
static uint32_t pal_shown[256];
static uint32_t ms;
static int pio;
static const char *out_dir;

typedef struct {
    int frame;
    uint32_t buttons;   /* held from this frame on */
    const char *dump;   /* or the screen saved as this */
} step_t;
static const step_t *script;
static int frame;
static uint32_t held_now;

static void write_ppm(const char *name) {
    char p[512];
    snprintf(p, sizeof p, "%s/%s%s.ppm", out_dir, name, pio ? "_pio" : "");
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", UI_SCREEN_W, UI_SCREEN_H);
    for (int i = 0; i < UI_SCREEN_W * UI_SCREEN_H; i++) {
        const uint32_t c = ui_hal_quantize(pal_shown[fb[i]]);
        fputc((int)(c >> 16 & 255), f), fputc((int)(c >> 8 & 255), f), fputc((int)(c & 255), f);
    }
    fclose(f);
    printf("%s\n", p);
}

uint8_t *ui_hal_row(int y) { return fb + y * UI_SCREEN_W; }
void ui_hal_wait_vblank(void) {
    ms += 16;
    frame++;
    for (const step_t *st = script; st && st->frame >= 0; st++) {
        if (st->frame != frame) continue;
        if (st->dump) write_ppm(st->dump);
        else held_now = st->buttons;
    }
}
void ui_hal_palette(const uint32_t *rgb) { memcpy(pal_shown, rgb, sizeof pal_shown); }
void *ui_hal_alloc(size_t n) { return calloc(1, n); }
uint32_t ui_hal_ms(void) { return ms; }
uint32_t ui_hal_buttons(void) { return held_now; }
bool ui_hal_kbd_hints(void) { return getenv("KBD") != NULL; }
bool ui_hal_shadow(void) { return !getenv("NOSHADOW"); }
bool ui_hal_text_crisp(void) { return getenv("CVBS") != NULL; }
int ui_hal_char(void) { return 0; }
int ui_hal_key_pressed(void) { return 0; }
void ui_hal_reset_keys(void) {}
uint32_t ui_hal_quantize(uint32_t c) {
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int v = (c >> sh) & 255;
        v = pio ? ui_balanced_level(v) : (v >> 3) * 255 / 31;
        out |= (uint32_t)v << sh;
    }
    return out;
}

static void run(const step_t *s) {
    script = s;
    frame = 0;
    held_now = 0;
}

/* ---- a settings page to look at (the firmware's are src/frank/cpc_ui.c's) ---- */

static int v_model = 2, v_mon, v_vol = 7, v_stereo = 1, v_pad, v_crt = 2;
static const char *const model_opts[] = {"CPC 464", "CPC 664", "CPC 6128"};
static const char *const mon_opts[] = {"Colour CTM644", "Green GT65", "Grey"};
static const char *const crt_opts[] = {"Off", "Scanlines", "Aperture grille"};
static const char *const stereo_opts[] = {"Mono", "Stereo"};
static const char *const pad_opts[] = {"Joystick", "Cursor keys", "Off"};
static const si_item_t machine[] = {
    {"Model", SI_RADIO, 0, 2, model_opts, .var = &v_model,
     .help = "The 464 (tape, BASIC 1.0), the 664 or the 6128 (disc, BASIC 1.1). The board restarts."},
    {"Monitor", SI_RADIO, 0, 2, mon_opts, .var = &v_mon, .help = "The colour monitor, the green-screen one, or greys."},
    {"CRT effect", SI_RADIO, 0, 2, crt_opts, .var = &v_crt, .help = "A tube's look on the CPC's picture."},
};
static const si_item_t sound[] = {
    {"Volume", SI_INT, 0, 10, .var = &v_vol, .help = "The AY-3-8912's level."},
    {"Channels", SI_RADIO, 0, 1, stereo_opts, .var = &v_stereo, .help = "Stereo: A left, B both, C right."},
};
static const si_item_t controls[] = {
    {"Gamepad", SI_RADIO, 0, 2, pad_opts, .var = &v_pad, .help = "The pad as the CPC's joystick, or the cursor keys."},
};
static const si_cat_t cats[] = {
    {"Machine", machine, 3, NULL}, {"Media", controls, 1, NULL}, {"Picture", machine, 2, NULL},
    {"Sound", sound, 2, NULL}, {"Controls", controls, 1, NULL}, {"System", sound, 1, NULL},
};

/* a BASIC screen for the paused CPC: MODE 1, blue paper, yellow pen */
static void basic_shot(uint8_t *shot, uint8_t (*rgb)[3]) {
    static const char *const text[] = {" Amstrad 128K Microcomputer  (v3)", "",
                                       " \xA4" "1985 Amstrad Consumer Electronics plc",
                                       "           and Locomotive Software Ltd.", "", " BASIC 1.1", "", "Ready",
                                       "run\"disc", ""};
    memset(rgb, 0, 256 * 3);
    rgb[1][2] = 0x80;
    rgb[24][0] = rgb[24][1] = 0xFF;
    memset(shot, 1, SHOT_W * SHOT_H);
    for (unsigned r = 0; r < sizeof text / sizeof text[0]; r++)
        for (int c = 0; text[r][c]; c++) {
            extern void pix_draw_code(int x, int y, uint8_t code, int xs, int ys, uint8_t col);
            (void)pix_draw_code;
            for (int j = 0; j < 8; j++)
                for (int i = 0; i < 8; i++) {
                    extern const uint8_t *host_font;
                    if (host_font[(uint8_t)text[r][c] * 8 + j] & (0x80 >> i)) shot[(20 + r * 8 + j) * SHOT_W + c * 8 + i] = 24;
                }
        }
}

const uint8_t *host_font;

int main(int argc, char **argv) {
    out_dir = argc > 1 ? argv[1] : ".";
    pio = getenv("FN_PIO") != NULL;
    ui_init();
    /* the CPC's characters from the 6128's ROM on the card, at &3800 */
    static uint8_t rom_font[2048];
    FIL rf;
    UINT got = 0;
    if (f_open(&rf, "/cpc/rom/cpc6128.rom", FA_READ) == FR_OK) {
        f_lseek(&rf, 0x3800);
        f_read(&rf, rom_font, sizeof rom_font, &got);
        f_close(&rf);
    }
    if (got == sizeof rom_font) pix_set_font(rom_font, true);
    host_font = rom_font;

    static const step_t s_welcome[] = {{30, 0, "welcome"}, {110, 0, "welcome_2"}, {190, 0, "welcome_3"},
                                       {270, 0, "welcome_4"}, {275, UI_BTN_A, NULL}, {-1, 0, NULL}};
    run(s_welcome);
    const welcome_ctx_t wc = {.board = "M2", .version = "3.00", .clocks = "504 / 168 / 126 MHz",
                              .machine = "CPC 6128 128K"};
    welcome_run(&wc);

    static const step_t s_browser[] = {
        {40, 0, "browser"}, {42, UI_BTN_DOWN, NULL}, {44, 0, NULL}, {46, UI_BTN_DOWN, NULL}, {48, 0, NULL},
        {100, 0, "browser_2"}, {102, UI_BTN_DOWN, NULL}, {104, 0, NULL}, {106, UI_BTN_DOWN, NULL}, {108, 0, NULL},
        {160, 0, "browser_3"}, {162, UI_BTN_B, NULL}, {164, 0, NULL}, {200, 0, "browser_root"}, {202, UI_BTN_B, NULL}, {204, 0, NULL}, {240, UI_BTN_B, NULL},
        {-1, 0, NULL}};
    run(s_browser);
    char dir[128] = "/cpc/disk", path[256];
    const browser_ctx_t bc = {.board = "M2", .version = "3.00", .dir = dir, .dir_size = sizeof dir};
    browser_run(&bc, path, sizeof path);

    static const step_t s_settings[] = {
        {30, UI_BTN_A, NULL}, {32, 0, NULL}, {34, UI_BTN_DOWN, NULL}, {36, 0, NULL}, {60, 0, "settings"},
        {62, UI_BTN_B, NULL}, {64, 0, NULL}, {66, UI_BTN_B, NULL}, {68, 0, NULL}, {-1, 0, NULL}};
    run(s_settings);
    static const settings_ui_ctx_t sc = {.board = "M2", .version = "3.00", .cats = cats, .ncats = 6};
    settings_ui_run(&sc);

    static uint8_t shot[SHOT_W * SHOT_H];
    static uint8_t rgb[256][3];
    basic_shot(shot, rgb);
    static const step_t s_ingame[] = {{30, 0, "ingame"}, {32, UI_BTN_B, NULL}, {-1, 0, NULL}};
    run(s_ingame);
    const ingame_ctx_t ic = {.shot = shot, .rgb = (const uint8_t (*)[3])rgb, .title = "Prince of Persia",
                             .disc_a = true, .snapshot = true};
    ingame_menu(&ic);
    return 0;
}
