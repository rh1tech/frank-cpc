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
 */
#include "cpc_video.h"

#include <string.h>

#include "cpc_settings.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "pico/stdlib.h"

static uint8_t __attribute__((aligned(4))) screen_mem[2][VID_W * VID_H];

static volatile int front;          /* the buffer the row callback reads */
static volatile int pending = -1;   /* shown from the next vblank */

static uint32_t raw[256];           /* the engine's colours */
static uint8_t rgb[256 * 3];        /* what goes to the output */
static uint32_t ui_rgb[VID_UI_COUNT];
static bool ui_on, dirty = true;
static int monitor;

static const uint8_t *__not_in_flash_func(row_cb)(uint32_t row) {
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

uint8_t *vid_row(int y) {
    return screen_mem[shown()] + y * VID_W;
}

uint8_t *vid_back_row(int y) {
    return screen_mem[shown() ^ 1] + y * VID_W;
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
    if (ui_on && index >= VID_UI_BASE && index < VID_UI_BASE + VID_UI_COUNT) return;
    put(index, through_monitor(raw[index]));
    dirty = true;
}

uint32_t graphics_get_palette(uint8_t index) {
    return (uint32_t)rgb[index * 3] << 16 | (uint32_t)rgb[index * 3 + 1] << 8 | rgb[index * 3 + 2];
}

void vid_palette_commit(void) {
    if (!dirty) return;
    dirty = false;
    frank_video_set_palette(rgb, 3);
}

void vid_set_ui_palette(bool on, const uint32_t *c) {
    ui_on = on;
    for (int i = 0; i < VID_UI_COUNT; i++)
        put(VID_UI_BASE + i, on ? c[i] : through_monitor(raw[VID_UI_BASE + i]));
    if (on) memcpy(ui_rgb, c, sizeof(ui_rgb));
    dirty = true;
    vid_palette_commit();
}

void vid_set_monitor(int m) {
    monitor = m;
    for (int i = 0; i < 256; i++) {
        if (ui_on && i >= VID_UI_BASE && i < VID_UI_BASE + VID_UI_COUNT) continue;
        put(i, through_monitor(raw[i]));
    }
    dirty = true;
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
#elif FRANK_VIDEO_OUT_COMPOSITE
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
#if FRANK_VIDEO_OUT_COMPOSITE
    frank_video_set_composite_pal(true);   /* the CPC is a 50 Hz PAL machine */
#endif
    frank_video_set_row_callback(row_cb);
    frank_video_set_vsync_callback(on_vsync);
    raw[255] = 0;
    dirty = true;
    vid_palette_commit();
    frank_launch_core1(core1_main);
}
