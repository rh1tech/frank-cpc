/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_video.h — the CPC's framebuffers on frank-sdk's video output.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The engine draws each displayed line of a frame into one of two 320x240
 * 8-bit buffers in SRAM (cpc_adapter.cpp scanline_complete); the output
 * shows the other one, 2x2 at 640x480, straight from the buffer: frank-sdk's
 * row callback hands it a row pointer and nothing is copied. A finished
 * frame is shown from the next vertical blank.
 *
 * The palette: entries 0..31 the CPC's colours, 32..254 the CPC Plus's
 * colours set mid-frame, 255 black (the engine's, through
 * graphics_set_palette()); 224..239 the firmware UI's while a window is
 * open. The monitor (colour, green, grey) tints what the engine sets; the
 * table goes to the output once a frame, when it changed.
 */
#ifndef CPC_VIDEO_H
#define CPC_VIDEO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VID_W 320
#define VID_H 240
#define VID_UI_BASE 224   /* the UI's palette entries: 224..239 */
#define VID_UI_COUNT 16

/* After frank_init() and any clock change: the output on core 1. */
void vid_init(void);

/* The buffer the next frame is drawn into: never the one on screen (waits
 * up to a frame for the last one presented to be shown). */
uint8_t *vid_back(void);
/* That frame is done: show it from the next vblank, with the palette. */
void vid_present(void);

/* Row y of the picture on screen, and of the other buffer (the UI's). */
uint8_t *vid_row(int y);
uint8_t *vid_back_row(int y);

/* The engine's palette (graphics_set_palette in C++ too) */
void graphics_set_palette(uint8_t index, uint32_t rgb888);
uint32_t graphics_get_palette(uint8_t index);
/* The table to the output from the next vblank, if it changed. */
void vid_palette_commit(void);

/* The UI's colours in 224..239 while `on`; the engine's back after. */
void vid_set_ui_palette(bool on, const uint32_t *rgb);

void vid_set_monitor(int monitor);   /* CPC_MONITOR_* */

uint32_t vid_frame_count(void);
void vid_wait_vsync(void);           /* the next vertical blank (at most 40 ms) */

/* "HDMI", "VGA", "TV" or "DVI": the output this build has. */
const char *vid_output_name(void);

#ifdef __cplusplus
}
#endif

#endif /* CPC_VIDEO_H */
