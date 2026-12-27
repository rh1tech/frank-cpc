/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_media.c — discs, tapes, cartridges and snapshots from the SD card.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "cpc_media.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpc_adapter.h"
#include "cpc_cartridge.h"
#include "cpc_dandanator.h"
#include "cpc_input.h"
#include "cpc_settings.h"
#include "ff.h"
#include "frank/platform.h"

media_entry_t *g_media;
int g_media_count;
char g_media_dir[MEDIA_PATH_LEN] = CPC_DISK_DIR;

static char disc_path[2][MEDIA_PATH_LEN];
static char tape_path[MEDIA_PATH_LEN];
static char cart_path[MEDIA_PATH_LEN];

/* ---- kinds of file ---- */

static bool ext_is(const char *name, const char *ext) {
    const char *dot = strrchr(name, '.');
    return dot && !strcasecmp(dot + 1, ext);
}

media_type_t media_type_of(const char *name) {
    if (ext_is(name, "dsk")) return MT_DISC;
#if CPC_IPF
    if (ext_is(name, "ipf")) return MT_DISC;
#endif
    if (ext_is(name, "cdt") || ext_is(name, "cas") || ext_is(name, "tzx")) return MT_TAPE;
    if (ext_is(name, "cpr") || ext_is(name, "dan")) return MT_CART;
    if (ext_is(name, "sna")) return MT_SNAP;
    return MT_NONE;
}

int cpc_is_ipf_file(const char *name) {
    return ext_is(name, "ipf");
}

const char *media_type_name(const media_entry_t *e) {
    if (e->type == MT_DIR) return "DIR";
    const char *dot = strrchr(e->name, '.');
    static char ext[4];
    if (!dot) return "";
    for (int i = 0; i < 3; i++) ext[i] = (char)toupper((unsigned char)dot[1 + i]);
    ext[3] = 0;
    return ext;
}

/* ---- the directory ---- */

static int cmp_entry(const void *pa, const void *pb) {
    const media_entry_t *a = pa, *b = pb;
    if ((a->type == MT_DIR) != (b->type == MT_DIR)) return a->type == MT_DIR ? -1 : 1;
    return strcasecmp(a->name, b->name);
}

int media_scan(const char *dir) {
    if (!g_media) {
        g_media = frank_psram_malloc(sizeof(media_entry_t) * MEDIA_MAX_ENTRIES);
        if (!g_media) return -1;
    }
    char path[MEDIA_PATH_LEN];
    snprintf(path, sizeof(path), "%s", dir ? dir : g_media_dir);
    FFDIR d;
    if (f_opendir(&d, path) != FR_OK) return -1;
    snprintf(g_media_dir, sizeof(g_media_dir), "%s", path);
    g_media_count = 0;
    FILINFO fi;
    while (g_media_count < MEDIA_MAX_ENTRIES && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fname[0] == '.' || (fi.fattrib & (AM_HID | AM_SYS))) continue;
        if (strlen(fi.fname) >= MEDIA_NAME_LEN) continue;
        const media_type_t t = (fi.fattrib & AM_DIR) ? MT_DIR : media_type_of(fi.fname);
        if (t == MT_NONE) continue;
        media_entry_t *e = &g_media[g_media_count++];
        snprintf(e->name, sizeof(e->name), "%s", fi.fname);
        e->size = (uint32_t)fi.fsize;
        e->type = (uint8_t)t;
        if ((g_media_count & 31) == 0) frank_watchdog_feed();
    }
    f_closedir(&d);
    qsort(g_media, (size_t)g_media_count, sizeof(g_media[0]), cmp_entry);
    return g_media_count;
}

void media_entry_path(int i, char *buf, size_t n) {
    if (i < 0 || i >= g_media_count) {
        if (n) buf[0] = 0;
        return;
    }
    if (!strcmp(g_media_dir, "/")) snprintf(buf, n, "/%s", g_media[i].name);
    else snprintf(buf, n, "%s/%s", g_media_dir, g_media[i].name);
}

int media_delete(int i) {
    char path[MEDIA_PATH_LEN + MEDIA_NAME_LEN];
    media_entry_path(i, path, sizeof(path));
    for (int d = 0; d < 2; d++)
        if (!strcmp(disc_path[d], path)) media_disc_eject(d);
    if (!strcmp(tape_path, path)) media_tape_eject();
    return f_unlink(path) == FR_OK ? 0 : -1;
}

/* ---- discs ---- */

int media_disc_insert(int drive, const char *path) {
    if (drive < 0 || drive > 1) return -1;
    if (disc_path[drive][0]) media_disc_eject(drive);
    if (cpc_disk_insert(drive, path) != 0) {
        disc_path[drive][0] = 0;
        return -1;
    }
    snprintf(disc_path[drive], sizeof(disc_path[drive]), "%s", path);
    return 0;
}

void media_disc_eject(int drive) {
    if (drive < 0 || drive > 1) return;
    if (cpc_disk_altered(drive)) cpc_disk_save(drive);
    cpc_disk_eject(drive);
    disc_path[drive][0] = 0;
}

int media_save_discs(void) {
    int n = 0;
    for (int d = 0; d < 2; d++)
        if (cpc_disk_altered(d) && cpc_disk_save(d) == 0) n++;
    return n;
}

const char *media_disc_path(int drive) {
    return drive >= 0 && drive < 2 && disc_path[drive][0] ? disc_path[drive] : NULL;
}

bool media_disc_start(void) {
    if (!disc_path[0][0]) return false;
    char name[16], cmd[40];
    const int how = cpc_disk_autorun(0, name, sizeof(name));
    if (how == 0) return false;
    input_release_all();
    cpc_engine_reset();
    if (how == 2) snprintf(cmd, sizeof(cmd), "|CPM\r");
    else snprintf(cmd, sizeof(cmd), "RUN\"%s\r", name);
    /* BASIC's Ready comes about a second after the reset */
    input_type(cmd, 75);
    printf("media: start drive A: %s", cmd);
    printf("\n");
    return true;
}

/* ---- the tape ---- */

static int tape_insert(const char *path) {
    if (cpc_tape_insert(path) != 0) {
        tape_path[0] = 0;
        return -1;
    }
    snprintf(tape_path, sizeof(tape_path), "%s", path);
    return 0;
}

void media_tape_eject(void) {
    cpc_tape_eject();
    tape_path[0] = 0;
}

const char *media_tape_path(void) {
    return tape_path[0] ? tape_path : NULL;
}

bool media_tape_start(void) {
    if (!tape_path[0]) return false;
    input_release_all();
    cpc_engine_reset();
    cpc_tape_rewind();
    /* RUN" asks "Press PLAY then any key:": a second later, a key */
    input_type(g_cpc_settings.model == CPC_MODEL_464 ? "RUN\"\r\t " : "|TAPE\rRUN\"\r\t ", 75);
    return true;
}

/* ---- the cartridge slot ---- */

void media_cart_eject(void) {
    if (!cart_path[0]) return;
    if (cpc_cartridge_is_loaded()) cpc_cartridge_eject();
    if (dandanator_is_inserted()) dandanator_eject();
    cpc_roms_restore();
    cart_path[0] = 0;
    input_release_all();
    cpc_engine_reset();
}

const char *media_cart_path(void) {
    return cart_path[0] ? cart_path : NULL;
}

/* ---- into the machine ---- */

int media_open(const char *path, int drive, bool start) {
    switch (media_type_of(path)) {
    case MT_DISC:
        if (media_disc_insert(drive, path) != 0) return -1;
        if (start && drive == 0) media_disc_start();
        return 0;
    case MT_TAPE:
        if (tape_insert(path) != 0) return -1;
        if (start) media_tape_start();
        return 0;
    case MT_CART: {
        const int r = ext_is(path, "dan") ? dandanator_insert(path) : cpc_cartridge_insert(path);
        if (r != 0) {
            cart_path[0] = 0;
            return -1;
        }
        snprintf(cart_path, sizeof(cart_path), "%s", path);
        input_release_all();
        cpc_engine_reset();
        return 0;
    }
    case MT_SNAP:
        input_release_all();
        return cpc_snapshot_load(path);
    default:
        return -1;
    }
}

int media_new_disc(int drive, char *out, size_t n) {
    for (int i = 1; i < 100; i++) {
        snprintf(out, n, "%s/blank%02d.dsk", g_cpc_settings.dir[0] ? g_cpc_settings.dir : CPC_DISK_DIR, i);
        FILINFO fi;
        if (f_stat(out, &fi) == FR_OK) continue;
        if (CreateBlankDsk(out) != 0) return -1;
        return media_disc_insert(drive, out);
    }
    return -1;
}

void media_autoload(void) {
    const cpc_settings_t *s = &g_cpc_settings;
    if (s->disk_a[0] && media_disc_insert(0, s->disk_a) != 0) printf("media: cannot mount %s\n", s->disk_a);
    if (s->disk_b[0] && media_disc_insert(1, s->disk_b) != 0) printf("media: cannot mount %s\n", s->disk_b);
    if (s->tape[0] && tape_insert(s->tape) != 0) printf("media: cannot mount %s\n", s->tape);
}
