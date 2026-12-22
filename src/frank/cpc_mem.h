/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_mem.h — the emulator's SRAM lent to the menus' 640x480 screen.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The menus' screen is 300 KB, more than the SRAM has free. Its rows are
 * the emulator's own SRAM instead (frank-build's and frank-c64's way):
 * first its big arrays (ld/frank_post_bss.ld: the two frames, the RAM's
 * shadow), then the Z80 interpreter's code (ld/frank_post_data.ld).
 * cpc_mem_out() puts the arrays aside in PSRAM and cpc_mem_in() brings them
 * back and loads the code again from the flash. Between the two nothing of
 * the emulator may run: the menus call it only once it is back (cpc_ui.c).
 */
#ifndef CPC_MEM_H
#define CPC_MEM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Zeroes the arrays (NOLOAD, outside crt0's .bss): first thing in main().
 * false: the two stretches hold less than a 640x480 screen (no menus). */
bool cpc_mem_init(void);
bool cpc_mem_ok(void);
/* row y (0..479) of the screen, 640 bytes; in SRAM, for the line interrupt */
uint8_t *cpc_mem_row(int y);
/* the code stretch past the screen's rows (PIO HDMI's 640x480 tables) */
void *cpc_mem_spare(size_t *n);

/* The emulator out of the way (the arrays to PSRAM) and back */
bool cpc_mem_out(void);
void cpc_mem_in(void);
bool cpc_mem_is_out(void);
/* where an array lent out is meanwhile (its copy in PSRAM), or p itself */
const void *cpc_mem_aside(const void *p);

#ifdef __cplusplus
}
#endif

#endif /* CPC_MEM_H */
