/*
 * frank-cpc — Amstrad CPC for RP2350
 * ui_files.c — the file browser (F11): discs, tapes, cartridges, snapshots.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The siblings' browser (frank-c64's list, frank-apple's drives beside it)
 * in the CPC's colours: the directory's media and directories on the left,
 * the drives, the tape deck and the cartridge slot on the right. Enter on a
 * directory opens it; on a disc it goes into the target drive, and drive A's
 * is started (RUN" its program, from the disc's catalogue); a tape goes into
 * the deck and is started (RUN"); a cartridge or a snapshot starts at once.
 * M puts a disc or a tape in without starting it; Tab, A and B choose the
 * target drive, E empties it; Backspace goes up; Delete deletes, after a
 * request; Esc or F11 closes. The directory and the media are kept in
 * cpc.ini.
 */
#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "cpc_media.h"
#include "cpc_settings.h"
#include "cpc_input.h"
#include "frank/platform.h"

/* ---- layout ---- */
#define PATH_Y 20
#define LX0 4
#define LX1 214
#define RX0 220
#define RX1 316
#define PY0 36
#define PY1 211
#define ROW_H 10
#define LIST_Y0 (PY0 + 14)
#define LIST_ROWS ((PY1 - LIST_Y0 - 2) / ROW_H)

static int sel, top;
static int target;   /* the drive Enter and M put a disc in */
static char status_msg[40];
static bool changed;

static bool has_parent(void) {
    return strcmp(g_media_dir, "/") != 0;
}

static int row_count(void) {
    return g_media_count + (has_parent() ? 1 : 0);
}

/* the entry a row stands for, NULL for ".." */
static const media_entry_t *row_entry(int row) {
    const int base = has_parent() ? 1 : 0;
    return row < base ? NULL : &g_media[row - base];
}

static int row_index(int row) {
    return row - (has_parent() ? 1 : 0);
}

static void rescan(const char *path) {
    if (media_scan(path) < 0 && media_scan(CPC_DISK_DIR) < 0) media_scan("/");
    sel = top = 0;
    if (strcmp(g_cpc_settings.dir, g_media_dir)) changed = true;
    snprintf(g_cpc_settings.dir, sizeof(g_cpc_settings.dir), "%s", g_media_dir);
}

static void enter_dir(const char *name) {
    char path[MEDIA_PATH_LEN + MEDIA_NAME_LEN];
    if (!strcmp(g_media_dir, "/")) snprintf(path, sizeof(path), "/%s", name);
    else snprintf(path, sizeof(path), "%s/%s", g_media_dir, name);
    rescan(path);
}

static void parent_dir(void) {
    char path[MEDIA_PATH_LEN];
    snprintf(path, sizeof(path), "%s", g_media_dir);
    char *p = strrchr(path, '/');
    char leaf[MEDIA_NAME_LEN];
    snprintf(leaf, sizeof(leaf), "%s", p ? p + 1 : path);
    if (p && p != path) *p = 0;
    else strcpy(path, "/");
    rescan(path);
    /* the cursor on the directory we came out of */
    for (int i = 0; i < row_count(); i++) {
        const media_entry_t *e = row_entry(i);
        if (e && e->type == MT_DIR && !strcmp(e->name, leaf)) { sel = i; break; }
    }
}

static void size_text(uint32_t size, char *buf, size_t len) {
    if (size >= 1024 * 1024) snprintf(buf, len, "%lu.%luM", (unsigned long)(size >> 20), (unsigned long)((size >> 10) % 1024 * 10 / 1024));
    else if (size >= 1024) snprintf(buf, len, "%luK", (unsigned long)(size >> 10));
    else snprintf(buf, len, "%luB", (unsigned long)size);
}

static uint8_t type_colour(const media_entry_t *e) {
    return e->type == MT_DIR ? U_CYAN : U_YELLOW;
}

/* a slot on the right: its name (in inverse when it is the target) and
 * what is in it */
static int slot(int y, const char *label, const char *path, bool is_target) {
    if (is_target) ui_fill(RX0 + 2, y - 1, RX1 - RX0 - 4, 10, U_YELLOW);
    ui_text(RX0 + 6, y, label, is_target ? U_BLUE : U_CYAN);
    if (is_target) ui_text_right(RX1 - 6, y, "<", U_BLUE);
    char name[16];
    ui_short_name(name, sizeof(name), path ? path : "", (RX1 - RX0 - 12) / UI_FONT_W);
    ui_text(RX0 + 6, y + 10, path ? name : "empty", path ? U_YELLOW : U_GREY);
    return y + 24;
}

static const char *enter_does(const media_entry_t *e) {
    if (!e) return "Up";
    switch (e->type) {
    case MT_DIR: return "Open";
    case MT_DISC: return target == 0 ? "Run" : "Insert";
    case MT_TAPE: return "Run";
    case MT_CART: return "Start";
    case MT_SNAP: return "Load";
    default: return NULL;
    }
}

static void draw(void) {
    const int n = row_count();
    if (sel >= n) sel = n ? n - 1 : 0;
    if (sel < top) top = sel;
    if (sel >= top + LIST_ROWS) top = sel - LIST_ROWS + 1;

    ui_page("FILES");

    /* the path, its left end cut when it does not fit */
    const int fit = (UI_W - 12) / UI_FONT_W;
    const int len = (int)strlen(g_media_dir);
    if (len > fit) {
        const int x = ui_text(8, PATH_Y, "...", U_CYAN);
        ui_text(x, PATH_Y, g_media_dir + len - (fit - 3), U_YELLOW);
    } else {
        ui_text(8, PATH_Y, g_media_dir, U_YELLOW);
    }

    ui_panel(LX0, PY0, LX1, PY1, "Media", true);
    const int name_chars = (LX1 - LX0 - 12) / UI_FONT_W - 5;
    if (!n) {
        ui_text(LX0 + 6, LIST_Y0 + 2, "Nothing here to load", U_GREY);
        ui_text(LX0 + 6, LIST_Y0 + 14, ".dsk .ipf .cdt .cpr .sna", U_GREY);
    }
    for (int r = 0; r < LIST_ROWS && top + r < n; r++) {
        const int i = top + r;
        const int y = LIST_Y0 + r * ROW_H;
        const bool s = i == sel;
        if (s) ui_fill(LX0 + 2, y - 1, LX1 - LX0 - 6, ROW_H, U_YELLOW);
        const media_entry_t *e = row_entry(i);
        if (!e) {
            ui_text(LX0 + 6, y + 1, "..", s ? U_BLUE : U_CYAN);
            ui_text_right(LX1 - 8, y + 1, "UP", s ? U_BLUE : U_GREY);
            continue;
        }
        char shown[MEDIA_NAME_LEN];
        snprintf(shown, sizeof(shown), "%s", e->name);
        char *dot = e->type == MT_DIR ? NULL : strrchr(shown, '.');
        if (dot && dot != shown) *dot = 0;
        ui_text_n(LX0 + 6, y + 1, shown, name_chars, s ? U_BLUE : type_colour(e));
        ui_text_right(LX1 - 8, y + 1, media_type_name(e), s ? U_BLUE : U_GREY);
    }
    if (n > LIST_ROWS) {
        const int h = PY1 - LIST_Y0 - 2;
        const int th = h * LIST_ROWS / n, ty = LIST_Y0 + (h - th) * top / (n - LIST_ROWS);
        ui_fill(LX1 - 3, LIST_Y0, 1, h, U_DKGREY);
        ui_fill(LX1 - 3, ty, 1, th < 2 ? 2 : th, U_CYAN);
    }

    /* the drives, the deck, the slot, and the chosen file */
    ui_panel(RX0, PY0, RX1, PY1, "Drives", true);
    int y = LIST_Y0 + 1;
    y = slot(y, "Drive A", media_disc_path(0), target == 0);
    y = slot(y, "Drive B", media_disc_path(1), target == 1);
    y = slot(y, "Tape", media_tape_path(), false);
    y = slot(y, "Cartridge", media_cart_path(), false);
    ui_fill(RX0 + 4, y - 2, RX1 - RX0 - 8, 1, U_DKGREY);
    char buf[40];
    snprintf(buf, sizeof(buf), "%d item%s", g_media_count, g_media_count == 1 ? "" : "s");
    ui_text(RX0 + 6, y + 3, buf, U_GREY);
    const media_entry_t *e = n ? row_entry(sel) : NULL;
    if (e && e->type != MT_DIR) {
        ui_text(RX0 + 6, y + 15, media_type_name(e), type_colour(e));
        size_text(e->size, buf, sizeof(buf));
        ui_text_right(RX1 - 6, y + 15, buf, U_YELLOW);
    }

    /* the other keys, at the panel's foot */
    ui_text(RX0 + 6, PY1 - 34, "TAB drive", U_CYAN);
    ui_text(RX0 + 6, PY1 - 24, "E   eject", U_CYAN);
    ui_text(RX0 + 6, PY1 - 14, "DEL delete", U_CYAN);

    const char *keys[12];
    int k = 0;
    keys[k++] = "ESC";
    keys[k++] = "Close";
    const char *ret = n ? enter_does(e) : NULL;
    if (ret) {
        keys[k++] = "ENTER";
        keys[k++] = ret;
    }
    if (e && (e->type == MT_DISC || e->type == MT_TAPE)) {
        keys[k++] = "M";
        keys[k++] = "Insert";
    }
    keys[k] = NULL;
    ui_keys(keys);
    ui_status(status_msg[0] ? status_msg : NULL, U_YELLOW);
}

static void remember(void) {
    cpc_settings_t *s = &g_cpc_settings;
    const char *a = media_disc_path(0), *b = media_disc_path(1), *t = media_tape_path();
    snprintf(s->disk_a, sizeof(s->disk_a), "%s", a ? a : "");
    snprintf(s->disk_b, sizeof(s->disk_b), "%s", b ? b : "");
    snprintf(s->tape, sizeof(s->tape), "%s", t ? t : "");
    changed = true;
}

static void cannot(const media_entry_t *e) {
    snprintf(status_msg, sizeof(status_msg), "Cannot load %.26s", e->name);
}

/* returns false when the window should close */
static bool handle_key(int k) {
    const int n = row_count();
    status_msg[0] = 0;
    switch (k) {
    case UIK_ESCAPE:
    case UIK_F11:
        return false;
    case UIK_UP: if (n) sel = (sel + n - 1) % n; break;
    case UIK_DOWN: if (n) sel = (sel + 1) % n; break;
    case UIK_PGUP: sel = sel > LIST_ROWS ? sel - LIST_ROWS : 0; break;
    case UIK_PGDN: sel = sel + LIST_ROWS < n ? sel + LIST_ROWS : (n ? n - 1 : 0); break;
    case UIK_HOME: sel = 0; break;
    case UIK_END: sel = n ? n - 1 : 0; break;
    case UIK_TAB: target ^= 1; break;
    case UIK_BACKSPACE:
    case UIK_LEFT:
        if (has_parent()) parent_dir();
        break;
    case UIK_ENTER:
    case UIK_KP_ENTER:
    case UIK_RIGHT: {
        if (!n) break;
        const media_entry_t *e = row_entry(sel);
        if (!e) { parent_dir(); break; }
        if (e->type == MT_DIR) { enter_dir(e->name); break; }
        if (k == UIK_RIGHT) break;
        char path[MEDIA_PATH_LEN + MEDIA_NAME_LEN];
        media_entry_path(row_index(sel), path, sizeof(path));
        frank_watchdog_feed();
        if (media_open(path, target, true) != 0) {
            cannot(e);
            break;
        }
        remember();
        return false;
    }
    case UIK_DELETE: {
        const media_entry_t *e = n ? row_entry(sel) : NULL;
        if (!e || e->type == MT_DIR) break;
        char q[40];
        snprintf(q, sizeof(q), "Delete %.22s?", e->name);
        if (ui_confirm("Delete", q)) {
            if (media_delete(row_index(sel)) == 0) {
                media_scan(NULL);
                remember();
                snprintf(status_msg, sizeof(status_msg), "Deleted");
            } else {
                snprintf(status_msg, sizeof(status_msg), "Delete failed: card locked?");
            }
        }
        break;
    }
    default: {
        const char c = ui_key_char(k);
        if (c == 'a' || c == 'b') { target = c - 'a'; break; }
        if (c == 'e') {
            media_disc_eject(target);
            remember();
            snprintf(status_msg, sizeof(status_msg), "Drive %c is empty", 'A' + target);
            break;
        }
        if (c == 'm') {   /* in, not started */
            const media_entry_t *e = n ? row_entry(sel) : NULL;
            if (!e || (e->type != MT_DISC && e->type != MT_TAPE)) break;
            char path[MEDIA_PATH_LEN + MEDIA_NAME_LEN];
            media_entry_path(row_index(sel), path, sizeof(path));
            if (media_open(path, target, false) == 0) {
                remember();
                if (e->type == MT_TAPE) snprintf(status_msg, sizeof(status_msg), "Tape: %.28s", e->name);
                else snprintf(status_msg, sizeof(status_msg), "Drive %c: %.26s", 'A' + target, e->name);
            } else {
                cannot(e);
            }
            break;
        }
        /* a letter or digit jumps to the next name starting with it */
        if (c) {
            for (int i = 1; i <= n; i++) {
                const int j = (sel + i) % n;
                const media_entry_t *e = row_entry(j);
                if (!e) continue;
                char f = e->name[0];
                if (f >= 'A' && f <= 'Z') f = (char)(f - 'A' + 'a');
                if (f == c) { sel = j; break; }
            }
        }
        break;
    }
    }
    return true;
}

void ui_files_run(void) {
    input_set_ui_mode(true);
    status_msg[0] = 0;
    changed = false;
    if (media_scan(g_cpc_settings.dir) < 0) rescan(CPC_DISK_DIR);
    if (sel >= row_count()) sel = 0;
    ui_key_flush();
    ui_begin();
    for (;;) {
        frank_crumb(3, (uint32_t)sel);
        draw();
        ui_present();
        if (!handle_key(ui_key(-1))) break;
    }
    ui_end();
    input_set_ui_mode(false);
    if (changed) cpc_settings_save();
}
