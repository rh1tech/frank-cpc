/*
 * frank-cpc — Amstrad CPC for RP2350
 * ui.h — the firmware's menus in the emulator's flow.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The menus are frank-build's, frank-idtech1's and frank-c64's (src/ui/),
 * at 640x480 in 256 colours, in the CPC's look: MODE 1's blue paper and
 * yellow pen, its own characters, the selection in inverse video as its
 * cursor. The welcome screen (a CPC 6128 turning in wireframe), the file
 * browser (F11), the menu over the paused CPC (F12, a pad's Select + Start
 * or Home) and the settings from it. Their screen is the emulator's SRAM,
 * lent while they are shown (cpc_mem.c), so nothing of the emulator runs
 * meanwhile; what they change in it is put to work once it is back.
 */
#ifndef FRANK_UI_H
#define FRANK_UI_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the menus' memory (after cpc_mem_init and the video) */
void cpc_ui_init(void);
/* the CPC's own characters for the menus, once its ROMs are read */
void cpc_ui_font(void);
/* The welcome screen (when set; notice: a line in red or NULL). True: what
 * starts at power-on may start (no button cut it short). */
bool cpc_ui_welcome(const char *notice);
/* A page that says what is wrong; never returns (the console still works) */
void __attribute__((noreturn)) cpc_ui_halt(const char *what, const char *line1, const char *line2);
/* Over the running CPC, between frames: the menu (F12), or the file browser
 * straight away (F11). Returns with the CPC running again. */
void cpc_ui_menu(bool files);

#ifdef __cplusplus
}
#endif

#endif /* FRANK_UI_H */
