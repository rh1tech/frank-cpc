/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_input.h — keyboards and pads, frank-sdk's, as the CPC and the UI see them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef CPC_INPUT_H
#define CPC_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void input_init(void);

/* Pump frank-sdk's inputs and sort the key events: to the CPC's keyboard
 * matrix, or, while a window is open, to the UI's queue. The hotkeys (F11,
 * F12, PrintScreen, Pause = Multiface STOP, Ctrl+Alt+Del) are acted on here.
 * Once a frame from the emulation, and from the UI. */
void input_poll(void);

/* A window is open: keys go to the UI (input_ui_key), the pad's buttons
 * become keys, nothing reaches the CPC. */
void input_set_ui_mode(bool ui);
bool input_ui_key(uint8_t *usage, bool *down);

/* The hotkeys' requests, read and cleared by the main loop. */
bool input_take_files_request(void);
bool input_take_settings_request(void);
bool input_take_reset_request(void);

/* A key event from the console (~C key ...~): through the keyboards' path,
 * one per poll, after `wait_polls` further polls. False: the queue is full. */
bool input_inject(uint8_t usage, bool down, uint8_t wait_polls);

/* Text typed on the CPC's keyboard, a key every few frames, from the
 * emulation's polls: letters, digits, the CPC's symbols (with SHIFT where
 * the CPC has them), \r RETURN, \t a one-second pause. Replaces anything
 * still being typed; NULL or "" stops it. */
void input_type(const char *text, unsigned delay_frames);
bool input_typing(void);

/* Release every CPC key (after a window, a reset). */
void input_release_all(void);

/* the pad: the CPC's joystick, the cursor keys (fire COPY / SPACE), or nothing */
enum { CPC_PAD_JOYSTICK = 0, CPC_PAD_CURSORS, CPC_PAD_OFF, CPC_PAD_COUNT };
void input_set_pad_map(int map);
/* 0 English, 1 French (AZERTY), 2 Spanish, 3 German (QWERTZ) */
void input_set_layout(int layout);

#ifdef __cplusplus
}
#endif

#endif /* CPC_INPUT_H */
