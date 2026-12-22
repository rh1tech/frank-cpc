/*
 * frank-cpc — the menu over the paused CPC (F12, a pad's Select + Start or
 * Home): resume, the files, start what is in, the snapshot, the Multiface,
 * reset, settings.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SHOT_W 320
#define SHOT_H 240

typedef struct {
    const uint8_t *shot;          /* SHOT_W x SHOT_H palette indices: the paused CPC */
    const uint8_t (*rgb)[3];      /* its 256 colours */
    const char *title;            /* what is in: the disc, the tape, or the model */
    bool disc_a, tape;            /* something to start */
    bool snapshot;                /* /cpc/snapshot.sna is there */
    bool multiface;               /* the Multiface II's ROM is in */
} ingame_ctx_t;

typedef enum { IG_RESUME, IG_FILES, IG_RUN_DISC, IG_RUN_TAPE, IG_SNAP_SAVE, IG_SNAP_LOAD, IG_MULTIFACE, IG_RESET,
               IG_SETTINGS } ig_result_t;

/* Shown over the paused CPC (the screen in its 640x480 mode), until one of
 * those is chosen; faded out. */
ig_result_t ingame_menu(const ingame_ctx_t *c);
