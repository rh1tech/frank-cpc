/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_media.h — discs, tapes, cartridges and snapshots from the SD card.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The file browser's directory listing, and what each kind of file does:
 * a disc (.dsk, .ipf) goes into drive A or B, a tape (.cdt, .cas) into the
 * cassette deck, a cartridge (.cpr: a CPC Plus or GX4000 one; .dan: a
 * Dandanator) into the slot, a snapshot (.sna) is the machine itself. A disc
 * the CPC wrote to is saved back to its file when it leaves the drive, when
 * a window opens, and before a restart.
 */
#ifndef CPC_MEDIA_H
#define CPC_MEDIA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MEDIA_MAX_ENTRIES 512
#define MEDIA_NAME_LEN 64
#define MEDIA_PATH_LEN 160

typedef enum { MT_NONE = 0, MT_DIR, MT_DISC, MT_TAPE, MT_CART, MT_SNAP } media_type_t;

typedef struct {
    char name[MEDIA_NAME_LEN];
    uint32_t size;
    uint8_t type;   /* media_type_t */
} media_entry_t;

extern media_entry_t *g_media;
extern int g_media_count;
extern char g_media_dir[MEDIA_PATH_LEN];

/* The directory's subdirectories and media files, directories first, by
 * name. NULL: the same directory again. Returns the count, -1 if it is not
 * there. */
int media_scan(const char *dir);
void media_entry_path(int i, char *buf, size_t n);
const char *media_type_name(const media_entry_t *e);   /* "DSK", "CDT", "DIR"... */
int media_delete(int i);

media_type_t media_type_of(const char *name);
int cpc_is_ipf_file(const char *name);

/* Into the machine. A disc goes into `drive` (0 A, 1 B); `start` resets the
 * CPC and types what runs it (a disc's program from its catalogue, RUN" for
 * a tape); a cartridge or a snapshot always starts. 0 on success. */
int media_open(const char *path, int drive, bool start);
int media_disc_insert(int drive, const char *path);
void media_disc_eject(int drive);
void media_tape_eject(void);
void media_cart_eject(void);

/* What is in: the full path, or NULL */
const char *media_disc_path(int drive);
const char *media_tape_path(void);
const char *media_cart_path(void);

/* Reset the CPC and start the disc in drive A. False: nothing to start. */
bool media_disc_start(void);
/* Reset the CPC and type RUN" for the tape (|TAPE first on a 664/6128). */
bool media_tape_start(void);

/* Discs the CPC wrote to, back to their files. Returns how many saved. */
int media_save_discs(void);

/* A new blank data disc in the browser's directory (blank01.dsk, ...)
 * into `drive`; its path in out. 0 on success. */
int media_new_disc(int drive, char *out, size_t n);

/* At power-on: what cpc.ini names (disk_a, disk_b, tape). */
void media_autoload(void);

#ifdef __cplusplus
}
#endif

#endif /* CPC_MEDIA_H */
