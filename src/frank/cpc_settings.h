/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_settings.h — the settings, /cpc/cpc.ini, and applying them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The model and the memory need a restart of the board (the ROMs and the
 * RAM are set up once); the CRTC, the manufacturer and the sound mode a reset
 * of the CPC; the CPU clock the next start. Everything else takes effect at
 * once.
 */
#ifndef CPC_SETTINGS_H
#define CPC_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CPC_DIR "/cpc"
#define CPC_DISK_DIR "/cpc/disk"
#define CPC_SHOT_DIR "/cpc/screenshot"

enum { CPC_MODEL_464 = 0, CPC_MODEL_664, CPC_MODEL_6128, CPC_MODEL_COUNT };
enum { CPC_MONITOR_COLOUR = 0, CPC_MONITOR_GREEN, CPC_MONITOR_GREY, CPC_MONITOR_COUNT };
#define CPC_SPEED_PRESETS 7   /* 50% 75% 100% 125% 150% 200% 400% */
#define CPC_SPEED_100 2

typedef struct {
    int model;          /* CPC_MODEL_*                          (restart) */
    int memory;         /* 0 64K, 1 128K, 2 576K                (restart) */
    int crtc_type;      /* 0..4                                 (reset)   */
    int customer;       /* 0..7: Amstrad, Schneider...          (reset)   */
    int monitor;        /* CPC_MONITOR_*                                  */
    int kbd_layout;     /* 0 English, 1 French, 2 Spanish, 3 German       */
    int speed;          /* 0..CPC_SPEED_PRESETS-1                         */
    int limit_speed;    /* 1: real speed, 0: as fast as it goes           */
    int fast_tape;      /* tapes load at full speed (the motor on)        */
    int snd_enabled;    /* the AY's sound                                 */
    int volume;         /* 0..10                                          */
    int stereo;         /* 0 mono, 1 stereo (ABC)                         */
    int audio;          /* CPC_AUDIO_* (cpc_audio.h)                      */
    int gamepad;        /* CPC_PAD_* (cpc_input.h)                        */
    int autostart;      /* power-on: drive A's disc is started            */
    int cpu_mhz;        /* 0: the build's                    (next start) */
    int crt;            /* the CRT look: 0 off, 1 scanlines, 2 the grille */
    int crt_strength;   /* how dark its lines, 0..10                      */
    int welcome;        /* the welcome screen at power-on                 */
    char autorun[64];   /* typed at power-on (cpc.ini only; \r RETURN)    */
    char disk_a[128];   /* the media at power-on                          */
    char disk_b[128];
    char tape[128];
    char dir[160];      /* the file browser's directory                   */
} cpc_settings_t;

extern cpc_settings_t g_cpc_settings;
extern bool g_cpc_clocks_reverted;   /* the last start with a custom clock failed */

/* Read cpc.ini and apply the clock (true: the SD card's clock moved, mount
 * it again). Before the picture and the sound start. */
bool cpc_settings_boot(void);
/* The welcome screen is up: the clock is proven. */
void cpc_settings_boot_ok(void);
bool cpc_settings_save(void);

/* The engine's settings (model, RAM, CRTC, jumpers, speed, sound): before
 * cpc_engine_init() or a reset. */
void cpc_settings_apply_engine(void);
void cpc_settings_apply_jumpers(void);   /* the name: from the next reset */
/* Everything that takes effect at once: the monitor, the volume, the keys. */
void cpc_settings_apply_live(void);

int cpc_speed_percent(int preset);
const char *cpc_model_name(int model);

#ifdef __cplusplus
}
#endif

#endif /* CPC_SETTINGS_H */
