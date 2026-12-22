/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_mem.c — the emulator's SRAM lent to the menus' screen (cpc_mem.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "cpc_mem.h"

#include <stdio.h>
#include <string.h>

#include "frank/platform.h"
#include "hardware/sync.h"

#define ROW 640
#define ROWS 480

/* ld/frank_post_bss.ld's and ld/frank_post_data.ld's */
extern uint8_t __emu_bss_start__[], __emu_bss_end__[];
extern uint8_t __emu_text_start__[], __emu_text_end__[];
extern const uint8_t __emu_text_load__[];

static uint8_t *data, *code;
static int data_rows;
static size_t data_bytes, code_bytes;
static uint8_t *aside;   /* PSRAM: the arrays while they are out */
static bool ok, is_out;

bool cpc_mem_init(void) {
    data = __emu_bss_start__;
    code = __emu_text_start__;
    data_bytes = (size_t)(__emu_bss_end__ - __emu_bss_start__);
    code_bytes = (size_t)(__emu_text_end__ - __emu_text_start__);
    memset(data, 0, data_bytes);
    data_rows = (int)(data_bytes / ROW);
    if (data_rows > ROWS) data_rows = ROWS;
    ok = (size_t)data_rows + code_bytes / ROW >= ROWS;
    return ok;
}

bool cpc_mem_ok(void) { return ok; }

uint8_t *__not_in_flash_func(cpc_mem_row)(int y) {
    return y < data_rows ? data + y * ROW : code + (y - data_rows) * ROW;
}

void *cpc_mem_spare(size_t *n) {
    const size_t used = (size_t)(ROWS - data_rows) * ROW;
    if (n) *n = code_bytes > used ? code_bytes - used : 0;
    return code + used;
}

bool cpc_mem_out(void) {
    if (!ok) return false;
    if (is_out) return true;
    if (!aside) aside = frank_psram_malloc(data_bytes);
    if (!aside) {
        printf("menus: no PSRAM to put the emulator aside\n");
        return false;
    }
    memcpy(aside, data, data_bytes);
    is_out = true;
    return true;
}

void cpc_mem_in(void) {
    if (!is_out) return;
    memcpy(code, __emu_text_load__, code_bytes);   /* the code as the flash has it */
    memcpy(data, aside, data_bytes);
    __dsb();
    __isb();
    is_out = false;
}

bool cpc_mem_is_out(void) { return is_out; }

const void *cpc_mem_aside(const void *p) {
    const uint8_t *b = p;
    if (!is_out || b < data || b >= data + data_bytes) return p;
    return aside + (b - data);
}
