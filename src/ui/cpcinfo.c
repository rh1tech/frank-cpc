/*
 * frank-cpc — what a file on the card would show on a CPC (see cpcinfo.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "cpcinfo.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "ff.h"
#include "ui_hal.h"

cpcf_kind_t cpcinfo_kind(const char *name) {
    const char *e = strrchr(name, '.');
    if (!e) return CPCF_OTHER;
    if (!strcasecmp(e, ".dsk")) return CPCF_DSK;
#if CPC_IPF
    if (!strcasecmp(e, ".ipf")) return CPCF_IPF;
#endif
    if (!strcasecmp(e, ".cdt") || !strcasecmp(e, ".cas") || !strcasecmp(e, ".tzx")) return CPCF_TAPE;
    if (!strcasecmp(e, ".sna")) return CPCF_SNA;
    if (!strcasecmp(e, ".cpr")) return CPCF_CPR;
    if (!strcasecmp(e, ".dan")) return CPCF_DAN;
    return CPCF_OTHER;
}

/* ---- the screen ---- */

static cpcinfo_t *S;

static void line(const char *s) {
    if (S->rows >= CPCI_ROWS) return;
    snprintf(S->scr[S->rows++], CPCI_COLS + 1, "%s", s);
}

/* a file's name as the CPC shows it: capitals, no extension, at most 16 */
static void tape_name(const char *name, char *out, int n) {
    snprintf(out, (size_t)n, "%s", name);
    char *dot = strrchr(out, '.');
    if (dot) *dot = 0;
    if ((int)strlen(out) > 16) out[16] = 0;
    for (char *p = out; *p; p++) *p = (char)toupper((unsigned char)*p);
}

static bool read_at(FIL *f, uint32_t off, void *buf, unsigned n) {
    UINT got = 0;
    return f_lseek(f, off) == FR_OK && f_read(f, buf, n, &got) == FR_OK && got == n;
}

/* ---- discs ---- */

typedef struct {
    char name[9], ext[4];
    int user, blocks;
    bool hidden;
} cat_t;

static int cmp_cat(const void *a, const void *b) {
    const cat_t *x = a, *y = b;
    const int c = strcmp(x->name, y->name);
    return c ? c : strcmp(x->ext, y->ext);
}

/* the track's offset in the image and its sectors' (R, offset, length) */
typedef struct {
    uint8_t r;
    uint32_t off;
    uint16_t len;
} sec_t;

static int track_sectors(FIL *f, const uint8_t *hdr, int track, sec_t *out, int max) {
    const bool ext = !memcmp(hdr, "EXTENDED", 8);
    const int sides = hdr[0x31] ? hdr[0x31] : 1;
    uint32_t off = 0x100;
    if (ext) {
        for (int t = 0; t < track * sides; t++) off += (uint32_t)hdr[0x34 + t] * 256u;
        if (!hdr[0x34 + track * sides]) return 0;
    } else {
        off += (uint32_t)track * (uint32_t)sides * (uint32_t)(hdr[0x32] | hdr[0x33] << 8);
    }
    uint8_t ti[256];
    if (!read_at(f, off, ti, 256) || memcmp(ti, "Track-Info", 10)) return 0;
    const int n = ti[0x15] < max ? ti[0x15] : max;
    uint32_t d = off + 0x100;
    for (int i = 0; i < n; i++) {
        const uint8_t *si = ti + 0x18 + i * 8;
        const uint16_t len = ext ? (uint16_t)(si[6] | si[7] << 8) : (uint16_t)(128u << (ti[0x14] & 7));
        out[i].r = si[2];
        out[i].off = d;
        out[i].len = len;
        d += len;
    }
    return n;
}

static void read_dsk(FIL *f, const char *name) {
    uint8_t hdr[256];
    if (!read_at(f, 0, hdr, 256) || (memcmp(hdr, "MV - CPC", 8) && memcmp(hdr, "EXTENDED", 8))) {
        line("Bad format");
        return;
    }
    sec_t secs[32];
    int n = track_sectors(f, hdr, 0, secs, 32);
    if (!n) {
        line("Drive A: disc missing");
        return;
    }
    /* the format by the first sector's ID: data (C1), system (41), IBM (01) */
    uint8_t lowest = 0xFF;
    for (int i = 0; i < n; i++)
        if (secs[i].r < lowest) lowest = secs[i].r;
    const uint8_t base = (uint8_t)(lowest & 0xC0);
    const int dir_track = base == 0xC0 ? 0 : base == 0x40 ? 2 : 1;
    const int capacity = base == 0xC0 ? 178 : base == 0x40 ? 169 : 154;
    if (dir_track) n = track_sectors(f, hdr, dir_track, secs, 32);
    static uint8_t dir[2048] UI_PSRAM_BSS;
    memset(dir, 0xE5, sizeof dir);
    for (int s = 0; s < 4; s++)
        for (int i = 0; i < n; i++)
            if (secs[i].r == (uint8_t)(base | (s + 1)) && secs[i].len >= 512) read_at(f, secs[i].off, dir + s * 512, 512);

    static cat_t cat[64] UI_PSRAM_BSS;
    int nc = 0, used = 0;
    for (int e = 0; e < 64; e++) {
        const uint8_t *d = dir + e * 32;
        if (d[0] > 15) continue;   /* 0xE5: free */
        char nm[9], ex[4];
        for (int k = 0; k < 8; k++) nm[k] = (char)(d[1 + k] & 0x7F);
        for (int k = 0; k < 3; k++) ex[k] = (char)(d[9 + k] & 0x7F);
        nm[8] = ex[3] = 0;
        bool printable = true;   /* a protected disc's tricks: entries that are no files */
        for (int k = 0; k < 8; k++) printable &= nm[k] >= 0x20 && nm[k] < 0x7F;
        for (int k = 0; k < 3; k++) printable &= ex[k] >= 0x20 && ex[k] < 0x7F;
        if (!printable) continue;
        for (int k = 7; k >= 0 && nm[k] == ' '; k--) nm[k] = 0;
        for (int k = 2; k >= 0 && ex[k] == ' '; k--) ex[k] = 0;
        int blocks = 0;
        for (int k = 16; k < 32; k++) blocks += d[k] != 0;
        used += blocks;
        int j = 0;
        while (j < nc && (cat[j].user != d[0] || strcmp(cat[j].name, nm) || strcmp(cat[j].ext, ex))) j++;
        if (j == nc) {
            snprintf(cat[j].name, sizeof cat[j].name, "%s", nm);
            snprintf(cat[j].ext, sizeof cat[j].ext, "%s", ex);
            cat[j].user = d[0];
            cat[j].blocks = 0;
            cat[j].hidden = (d[10] & 0x80) != 0;
            nc++;
        }
        cat[j].blocks += blocks;
    }
    qsort(cat, (size_t)nc, sizeof *cat, cmp_cat);

    line("CAT");
    line("");
    line("Drive A: user  0");
    line("");
    char row[48] = "";
    int shown = 0, files = 0;
    for (int i = 0; i < nc; i++) {
        if (cat[i].user != 0) continue;
        files++;
        if (cat[i].hidden) continue;
        char ent[24];
        snprintf(ent, sizeof ent, "%-8s.%-3s%4dK", cat[i].name, cat[i].ext, cat[i].blocks);
        if (shown & 1) {
            strcat(row, "   ");
            strcat(row, ent);
            line(row);
            row[0] = 0;
        } else {
            snprintf(row, sizeof row, "%s", ent);
        }
        shown++;
        if (S->rows >= CPCI_ROWS - 4) break;
    }
    if (row[0]) line(row);
    line("");
    char fr[24];
    snprintf(fr, sizeof fr, "%3dK free", capacity - used > 0 ? capacity - used : 0);
    line(fr);
    line("");
    line("Ready");

    /* what starts it: a program named as the disc is, DISC, a lone .BAS or
     * .BIN; a system disc without one |CPM */
    char want[9] = "";
    for (int i = 0, k = 0; name[i] && k < 8; i++) {
        const char ch = (char)toupper((unsigned char)name[i]);
        if (ch >= 'A' && ch <= 'Z') want[k++] = ch, want[k] = 0;
        else if (ch != ' ' && ch != '\'' && ch != '-') break;
    }
    for (int pass = 0; pass < 4 && !S->run[0]; pass++) {
        int hits = 0, hit = -1;
        for (int i = 0; i < nc; i++) {
            if (cat[i].user != 0 || cat[i].hidden) continue;
            const bool bas = !strcmp(cat[i].ext, "BAS"), bin = !strcmp(cat[i].ext, "BIN") || !cat[i].ext[0];
            if (!bas && !bin) continue;
            const bool ok = pass == 0 ? want[0] && !strncmp(cat[i].name, want, strlen(cat[i].name) < 4 ? 8 : strlen(cat[i].name))
                          : pass == 1 ? !strcmp(cat[i].name, "DISC")
                          : pass == 2 ? bas : bin;
            if (ok) hits++, hit = hit < 0 ? i : hit;
        }
        if (hit >= 0 && (pass < 2 || hits == 1)) snprintf(S->run, sizeof S->run, "RUN\"%s", cat[hit].name);
    }
    if (!S->run[0] && base == 0x40) snprintf(S->run, sizeof S->run, "|CPM");
    snprintf(S->what, sizeof S->what, "3\" disc, %s format", base == 0xC0 ? "data" : base == 0x40 ? "system" : "IBM");
    snprintf(S->detail, sizeof S->detail, "%d file%s, %dK free", files, files == 1 ? "" : "s",
             capacity - used > 0 ? capacity - used : 0);
    S->ok = true;
}

/* ---- tapes ---- */

/* the first file's name from its header block (a CDT's turbo block 0x11,
 * the CPC's header record: sync 0x2C, then the 16-character name) */
static bool cdt_first_name(FIL *f, char *out) {
    uint8_t h[10];
    if (!read_at(f, 0, h, 10) || memcmp(h, "ZXTape!\x1A", 8)) return false;
    uint32_t p = 10;
    for (int guard = 0; guard < 16; guard++) {
        uint8_t id;
        if (!read_at(f, p, &id, 1)) return false;
        p++;
        if (id == 0x11 || id == 0x10) {
            uint8_t b[0x13];
            const unsigned hl = id == 0x11 ? 0x12 : 4;
            if (!read_at(f, p, b, hl)) return false;
            const uint32_t len = id == 0x11 ? (uint32_t)(b[0x0F] | b[0x10] << 8 | b[0x11] << 16) : (uint32_t)(b[2] | b[3] << 8);
            uint8_t d[17];
            if (len > 17 && read_at(f, p + hl, d, 17) && d[0] == 0x2C) {
                for (int k = 0; k < 16; k++) out[k] = (char)(d[1 + k] >= 32 && d[1 + k] < 127 ? d[1 + k] : ' ');
                out[16] = 0;
                for (int k = 15; k >= 0 && out[k] == ' '; k--) out[k] = 0;
                return out[0] != 0;
            }
            p += hl + len;
        } else if (id == 0x12) p += 4;
        else if (id == 0x20) p += 2;
        else if (id == 0x30) {
            uint8_t l;
            if (!read_at(f, p, &l, 1)) return false;
            p += 1 + l;
        } else if (id == 0x32) {
            uint8_t l[2];
            if (!read_at(f, p, l, 2)) return false;
            p += 2 + (l[0] | l[1] << 8);
        } else return false;
    }
    return false;
}

static void read_tape(FIL *f, const char *name) {
    char nm[24];
    if (!cdt_first_name(f, nm)) tape_name(name, nm, sizeof nm);
    char ln[48];
    line("|TAPE");
    line("Ready");
    line("RUN\"");
    line("Press PLAY then any key:");
    snprintf(ln, sizeof ln, "Loading %s block 1", nm);
    line(ln);
    snprintf(S->what, sizeof S->what, "Cassette");
    snprintf(S->detail, sizeof S->detail, "RUN\" loads %s from the start", nm);
    snprintf(S->run, sizeof S->run, "RUN\"");
    S->ok = true;
}

/* ---- the rest ---- */

static void sign_on(int model) {
    static const char *const names[] = {"Amstrad 64K Microcomputer  (v1)", "Amstrad 64K Microcomputer  (v2)",
                                        "Amstrad 128K Microcomputer  (v3)"};
    line(names[model < 0 || model > 2 ? 2 : model]);
    line("");
    line(" \xA4" "1985 Amstrad Consumer Electronics plc");
    line("           and Locomotive Software Ltd.");
    line("");
    line(model == 0 ? " BASIC 1.0" : " BASIC 1.1");
    line("");
    line("Ready");
}

static void read_sna(FIL *f) {
    uint8_t h[0x100];
    if (!read_at(f, 0, h, 0x100) || memcmp(h, "MV - SNA", 8)) {
        line("Bad snapshot");
        return;
    }
    static const char *const types[] = {"CPC 464", "CPC 664", "CPC 6128", "CPC", "6128 Plus", "464 Plus", "GX4000"};
    const int type = h[0x6D] < 7 ? h[0x6D] : 3;
    const int k = h[0x6B] | h[0x6C] << 8;
    sign_on(type == 0 || type == 5 ? 0 : type == 1 ? 1 : 2);
    snprintf(S->what, sizeof S->what, "Snapshot of a %s", types[type]);
    snprintf(S->detail, sizeof S->detail, "%dK of memory, version %d: the machine as it was", k, h[0x10]);
    S->ok = true;
}

static void read_cpr(FIL *f, uint32_t size) {
    uint8_t h[12];
    const bool riff = read_at(f, 0, h, 12) && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "AMS!", 4);
    line("");
    line("        Amstrad GX4000");
    line("");
    line(riff ? "Cartridge in, starting" : "Bad cartridge");
    snprintf(S->what, sizeof S->what, "Cartridge: CPC Plus, GX4000");
    snprintf(S->detail, sizeof S->detail, "%luK: the CPC becomes a 6128 Plus while it is in", (unsigned long)(size / 1024));
    S->ok = riff;
}

void cpcinfo_read(const char *path, const char *name, cpcinfo_t *out) {
    memset(out, 0, sizeof *out);
    S = out;
    out->kind = cpcinfo_kind(name);
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) {
        line("File not found");
        return;
    }
    FILINFO fi;
    const uint32_t size = f_stat(path, &fi) == FR_OK ? (uint32_t)fi.fsize : 0;
    switch (out->kind) {
    case CPCF_DSK: read_dsk(&f, name); break;
    case CPCF_TAPE: read_tape(&f, name); break;
    case CPCF_SNA: read_sna(&f); break;
    case CPCF_CPR: read_cpr(&f, size); break;
    case CPCF_IPF:
        line("RUN\"DISC");
        snprintf(out->what, sizeof out->what, "3\" disc, as the original (IPF)");
        snprintf(out->detail, sizeof out->detail, "its copy protection kept, read only");
        out->ok = true;
        break;
    case CPCF_DAN:
        sign_on(2);
        snprintf(out->what, sizeof out->what, "Dandanator cartridge");
        snprintf(out->detail, sizeof out->detail, "%luK of flash: its menu at the next reset", (unsigned long)(size / 1024));
        out->ok = true;
        break;
    default: break;
    }
    f_close(&f);
}
