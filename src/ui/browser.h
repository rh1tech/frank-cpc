/*
 * frank-cpc — the file browser: the card's folders, discs, tapes, snapshots
 * and cartridges; the chosen one as a CPC would show it beside the list.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum { BROWSER_LOAD, BROWSER_MOUNT, BROWSER_BACK, BROWSER_MENU } browser_result_t;   /* MOUNT: a disc into B, a tape in, not started */

typedef struct {
    const char *board, *version;
    char *dir;                 /* the folder shown first, and the one left in */
    size_t dir_size;
    const char *in_a, *in_b, *in_tape;   /* what is in the drives and the deck (paths), or NULL */
} browser_ctx_t;

/* Faded in, until a file is chosen (BROWSER_LOAD: a disc into A or a tape
 * in and started, a snapshot loaded, a cartridge in and reset;
 * BROWSER_MOUNT: a disc into B, a tape in, not started), B (back to the
 * CPC) or the menu is asked for; faded out. The file's path in path. */
browser_result_t browser_run(const browser_ctx_t *c, char *path, size_t n);
