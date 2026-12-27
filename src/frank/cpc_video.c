/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_video.c — the CPC's framebuffers on frank-sdk's video output (cpc_video.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Rules (frank-sdk/docs/gotchas): the row callback runs in the output's
 * interrupt on core 1 and must be in SRAM, as must the rows it returns (the
 * framebuffers are static arrays in SRAM); core 1 never masks interrupts.
 *
 * The menus (vid_set_ui) are frank-sdk's 640x480 mode, their rows the
 * emulator's SRAM, these frames among it (cpc_mem.c). An output without
 * 640x480 (composite, VGA through DispHSTX) shows them halved onto its
 * 320x240, each pixel the brightest of its 2x2 by the menus' palette, so
 * thin light text stays.
 */
#include "cpc_video.h"

#include <string.h>

#include "cpc_mem.h"
#include "cpc_settings.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "pico/stdlib.h"

static uint8_t __attribute__((aligned(4), section(".emu_bss.screen_mem"))) screen_mem[2][VID_W * VID_H];

static volatile int front;          /* the buffer the row callback reads */
static volatile int pending = -1;   /* shown from the next vblank */

static uint32_t raw[256];           /* the engine's colours */
static uint8_t rgb[256 * 3];        /* what goes to the output */
static bool dirty = true;
static int monitor;

#define UI_W 640
#define UI_H 480
static volatile bool ui_on, ui_half;
static uint8_t ui_lum[256];         /* the menus' palette as brightness, for the halving */
static uint8_t half_row[2][UI_W / 2] __attribute__((aligned(4)));

static const uint8_t *__not_in_flash_func(row_cb)(uint32_t row) {
    if (ui_on) {
        if (!ui_half) return row < UI_H ? cpc_mem_row((int)row) : NULL;
        if (row >= UI_H / 2) return NULL;
        const uint8_t *a = cpc_mem_row(2 * (int)row), *b = cpc_mem_row(2 * (int)row + 1);
        uint8_t *d = half_row[row & 1];
        for (int x = 0; x < UI_W / 2; x++, a += 2, b += 2) {
            uint8_t p = a[0], q = a[1], r = b[0], t = b[1];
            if (ui_lum[q] > ui_lum[p]) p = q;
            if (ui_lum[t] > ui_lum[r]) r = t;
            d[x] = ui_lum[r] > ui_lum[p] ? r : p;
        }
        return d;
    }
    return screen_mem[front] + row * VID_W;
}

static void __not_in_flash_func(on_vsync)(void) {
    const int p = pending;
    if (p >= 0) {
        front = p;
        pending = -1;
    }
}

static void core1_main(void) {
    frank_video_run(NULL);
}

uint8_t *vid_back(void) {
    /* the last frame presented is still waiting for its vblank: the buffer
     * after it is the one on screen */
    const absolute_time_t until = make_timeout_time_ms(40);
    while (pending >= 0 && !time_reached(until)) tight_loop_contents();
    return screen_mem[front ^ 1];
}

void vid_present(void) {
    vid_palette_commit();
    pending = front ^ 1;
}

static int shown(void) {
    const int p = pending;
    return p >= 0 ? p : front;
}

const uint8_t *vid_shot(void) {
    return cpc_mem_aside(screen_mem[shown()]);
}

const uint8_t *vid_rgb(void) {
    return rgb;
}

/* ---- the palette ---- */

static uint32_t through_monitor(uint32_t c) {
    if (monitor == CPC_MONITOR_COLOUR) return c;
    const uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    /* the GT64/GT65's phosphor: luminance, green weighted as the CPC's
     * own monitor shows its 27 colours (green brightest, blue darkest) */
    uint32_t lum = (r * 77 + g * 150 + b * 29) >> 8;
    if (monitor == CPC_MONITOR_GREEN) {
        lum = lum * 230 / 255;
        return (lum / 4) << 16 | lum << 8 | (lum / 5);
    }
    return lum << 16 | lum << 8 | lum;
}

static void put(int i, uint32_t c) {
    rgb[i * 3 + 0] = (uint8_t)(c >> 16);
    rgb[i * 3 + 1] = (uint8_t)(c >> 8);
    rgb[i * 3 + 2] = (uint8_t)c;
}

void graphics_set_palette(uint8_t index, uint32_t rgb888) {
    raw[index] = rgb888 & 0xFFFFFF;
    put(index, through_monitor(raw[index]));
    dirty = true;
}

uint32_t graphics_get_palette(uint8_t index) {
    return (uint32_t)rgb[index * 3] << 16 | (uint32_t)rgb[index * 3 + 1] << 8 | rgb[index * 3 + 2];
}

void vid_palette_commit(void) {
    if (!dirty || ui_on) return;
    dirty = false;
    frank_video_set_palette(rgb, 3);
}

void vid_set_monitor(int m) {
    monitor = m;
    for (int i = 0; i < 256; i++) put(i, through_monitor(raw[i]));
    dirty = true;
}

/* ---- the menus' 640x480 ---- */

bool vid_set_ui(bool on) {
    if (on == ui_on) return true;
    if (on && !cpc_mem_ok()) return false;
    /* black over the change: its frame shows the other mode's rows */
    static const uint8_t black[256 * 3];
    frank_video_set_palette(black, 3);
    vid_wait_vsync();
    bool half = false;
    if (!frank_video_set_mode(on ? UI_W : FRANK_VIDEO_W, on ? UI_H : FRANK_VIDEO_H)) {
        /* no 640x480: halved on the 320x240 the output has */
        if (!on || !frank_video_set_mode(FRANK_VIDEO_W, FRANK_VIDEO_H)) return false;
        half = true;
    }
    ui_half = half;
    ui_on = on;
    vid_wait_vsync();
    vid_wait_vsync();   /* PIO HDMI takes the mode at a frame's start: done with its tables */
    if (!on) {
        dirty = true;
        vid_palette_commit();
    }
    return true;
}

bool vid_ui(void) { return ui_on; }

void vid_set_ui_rgb(const uint8_t *pal) {
    for (int i = 0; i < 256; i++) {
        const uint8_t *c = pal + i * 3;
        ui_lum[i] = (uint8_t)((c[0] * 77 + c[1] * 150 + c[2] * 29) >> 8);
    }
    if (ui_on) frank_video_set_palette(pal, 3);
}

bool vid_crt_available(void) {
#if FRANK_VIDEO_CRT
    return !strcmp(frank_video_backend(), "hstx");
#else
    return false;
#endif
}

void vid_set_crt(int mode, int strength) {
#if FRANK_VIDEO_CRT
    if (vid_crt_available()) {
        frank_video_set_crt(mode, strength);
        dirty = true;   /* its colours from the next palette */
        vid_palette_commit();
    }
#else
    (void)mode, (void)strength;
#endif
}

/* PIO HDMI's 640x480 tables: the lent code past the menus' screen, only
 * while the menus are shown (set up anew each time the mode comes on) */
void *frank_video_hires_memory(size_t n) {
    size_t have = 0;
    void *p = cpc_mem_spare(&have);
    /* not enough of it: the heap's, for good (27 KB of about 70), or the menus
     * are halved and their small text is hard to read */
    return have >= n ? p : frank_sram_malloc(n);
}

/* ---- the rest ---- */

uint32_t vid_frame_count(void) {
    return frank_video_frame_count();
}

void vid_wait_vsync(void) {
    const uint32_t f = frank_video_frame_count();
    const absolute_time_t until = make_timeout_time_ms(40);
    while (frank_video_frame_count() == f && !time_reached(until)) tight_loop_contents();
}

const char *vid_output_name(void) {
#if FRANK_VIDEO_OUT_VGA
    return "VGA";
#elif FRANK_VIDEO_OUT_COMPOSITE || FRANK_VIDEO_OUT_CVBS
    return "TV";
#elif FRANK_VIDEO_HDMI_MURM
    return "DVI";
#else
    return "HDMI";
#endif
}

void vid_init(void) {
    memset(screen_mem, 0, sizeof(screen_mem));
    frank_video_init();
#if FRANK_VIDEO_OUT_COMPOSITE || FRANK_VIDEO_OUT_CVBS
    frank_video_set_composite_pal(true);   /* the CPC is a 50 Hz PAL machine */
#endif
    frank_video_set_row_callback(row_cb);
    frank_video_set_vsync_callback(on_vsync);
    raw[255] = 0;
    dirty = true;
    vid_palette_commit();
    frank_launch_core1(core1_main);
}
