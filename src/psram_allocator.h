/*
 * frank-cpc — Amstrad CPC for RP2350
 * psram_allocator.h — the engine's PSRAM allocations on frank-sdk's heap.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The CPC's RAM, the disc tracks, tapes and cartridges live in PSRAM:
 * frank_psram_malloc() takes from the PSRAM space (SRAM when that is full),
 * free() gives back to whichever space a block came from.
 */
#ifndef PSRAM_ALLOCATOR_H
#define PSRAM_ALLOCATOR_H

#include <stdlib.h>

#include "frank/platform.h"

#define psram_malloc(n) frank_psram_malloc(n)
#define psram_free(p) free(p)

#endif
