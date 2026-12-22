/*
 * frank-cpc — what a file on the card would show on a CPC, for the browser's
 * detail: a disc's catalogue as CAT prints it, a tape's RUN" and its
 * messages, a snapshot's machine, a cartridge's kind. Read with FatFs (on
 * the desktop, tools/host_render.c's stdio stand-in).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define CPCI_COLS 40
#define CPCI_ROWS 25

typedef enum { CPCF_DSK, CPCF_IPF, CPCF_TAPE, CPCF_SNA, CPCF_CPR, CPCF_DAN, CPCF_OTHER } cpcf_kind_t;

typedef struct {
    cpcf_kind_t kind;
    /* the screen: the CPC's characters, a row's text */
    char scr[CPCI_ROWS][CPCI_COLS + 1];
    int rows;
    char what[48];         /* "Disc, data format", "Snapshot of a CPC 6128" */
    char detail[64];       /* "12 files, 98K free" */
    char run[24];          /* what starts it: RUN"DISC, |CPM, or "" */
    bool ok;
} cpcinfo_t;

/* The file's kind by its name (.dsk .ipf .cdt .cas .tzx .sna .cpr .dan) */
cpcf_kind_t cpcinfo_kind(const char *name);
/* path on the card, name its file name */
void cpcinfo_read(const char *path, const char *name, cpcinfo_t *out);
