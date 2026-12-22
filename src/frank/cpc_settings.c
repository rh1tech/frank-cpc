/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_settings.c — the settings, /cpc/cpc.ini, and applying them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Plain key=value lines in /cpc/cpc.ini (the earlier firmware's keys keep
 * their meaning). A clock that does not work must not lock the board out
 * (frank-c64's rule): before booting with a clock other than the build's,
 * the file is marked "clock_try=1" and the watchdog is set short; the
 * welcome screen clears both once it has been up a while. A boot that
 * crashes or hangs before then comes back with the mark still set, and the
 * clock goes back to the build's.
 */
#include "cpc_settings.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpc_adapter.h"
#include "cpc_audio.h"
#include "cpc_input.h"
#include "cpc_video.h"
#include "ff.h"
#include "frank/platform.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "pico/stdlib.h"

#define INI_PATH CPC_DIR "/cpc.ini"

cpc_settings_t g_cpc_settings;
bool g_cpc_clocks_reverted;

static bool clock_try;
static bool guard_armed;

static const uint8_t speed_presets[CPC_SPEED_PRESETS] = {2, 3, 4, 5, 6, 8, 16};   /* x25% */

int cpc_speed_percent(int preset) {
    if (preset < 0 || preset >= CPC_SPEED_PRESETS) preset = CPC_SPEED_100;
    return speed_presets[preset] * 25;
}

const char *cpc_model_name(int model) {
    static const char *const names[CPC_MODEL_COUNT] = {"CPC 464", "CPC 664", "CPC 6128"};
    return names[(unsigned)model < CPC_MODEL_COUNT ? model : CPC_MODEL_6128];
}

static void defaults(void) {
    cpc_settings_t *s = &g_cpc_settings;
    memset(s, 0, sizeof(*s));
    s->model = CPC_MODEL_6128;
    s->memory = 1;
    s->speed = CPC_SPEED_100;
    s->limit_speed = 1;
    s->snd_enabled = 1;
    s->volume = 8;
    s->stereo = 1;
    s->audio = CPC_AUDIO_AUTO;   /* the board's DAC: the picture plain DVI, which every monitor shows */
    s->gamepad = CPC_PAD_JOYSTICK;
    s->crt_strength = 5;
    s->welcome = 1;
    snprintf(s->dir, sizeof(s->dir), CPC_DISK_DIR);
}

static void trim(char *s) {
    char *p = s;
    while (*p && isspace((unsigned char)*p)) ++p;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static const char *const audio_names[CPC_AUDIO_COUNT] = {
    "auto", "hdmi", "i2s", "pwm", "speaker", "headphones", "hat",
};

static void media_key(char *dst, size_t n, const char *v) {
    if (v[0] == '/') snprintf(dst, n, "%s", v);
    else if (v[0]) snprintf(dst, n, CPC_DISK_DIR "/%s", v);
    else dst[0] = 0;
}

static void load(void) {
    defaults();
    clock_try = false;
    FIL f;
    if (f_open(&f, INI_PATH, FA_READ) != FR_OK) {
        printf("settings: no %s, the defaults\n", INI_PATH);
        return;
    }
    cpc_settings_t *s = &g_cpc_settings;
    char line[200];
    while (f_gets(line, sizeof(line), &f)) {
        trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = line, *v = eq + 1;
        trim(key);
        trim(v);
        const int n = atoi(v);
        if (!strcmp(key, "model")) s->model = clampi(n, 0, CPC_MODEL_COUNT - 1);
        else if (!strcmp(key, "memory")) s->memory = clampi(n, 0, 2);
        else if (!strcmp(key, "crtc_type")) s->crtc_type = clampi(n, 0, 4);
        else if (!strcmp(key, "customer")) s->customer = clampi(n, 0, 7);
        else if (!strcmp(key, "monitor")) s->monitor = clampi(n, 0, CPC_MONITOR_COUNT - 1);
        else if (!strcmp(key, "kbd_layout")) s->kbd_layout = clampi(n, 0, 3);
        else if (!strcmp(key, "speed")) s->speed = clampi(n, 0, CPC_SPEED_PRESETS - 1);
        else if (!strcmp(key, "limit_speed")) s->limit_speed = n != 0;
        else if (!strcmp(key, "fast_tape")) s->fast_tape = n != 0;
        else if (!strcmp(key, "snd_enabled")) s->snd_enabled = n != 0;
        else if (!strcmp(key, "volume")) s->volume = clampi(n, 0, 10);
        else if (!strcmp(key, "stereo")) s->stereo = n != 0;
        else if (!strcmp(key, "gamepad")) s->gamepad = clampi(n, 0, CPC_PAD_COUNT - 1);
        else if (!strcmp(key, "autostart")) s->autostart = n != 0;
        else if (!strcmp(key, "cpu_mhz")) s->cpu_mhz = n;
        else if (!strcmp(key, "crt")) s->crt = clampi(n, 0, 2);
        else if (!strcmp(key, "crt_strength")) s->crt_strength = clampi(n, 0, 10);
        else if (!strcmp(key, "welcome")) s->welcome = n != 0;
        else if (!strcmp(key, "clock_try")) clock_try = n != 0;
        else if (!strcmp(key, "audio")) {
            for (int k = 0; k < CPC_AUDIO_COUNT; k++)
                if (!strcmp(v, audio_names[k])) s->audio = k;
        } else if (!strcmp(key, "audio_drv")) {   /* the earlier firmware's: 0 I2S, 1 PWM, 2 HDMI */
            s->audio = n == 0 ? CPC_AUDIO_I2S : n == 1 ? CPC_AUDIO_PWM : CPC_AUDIO_HDMI;
        } else if (!strcmp(key, "autorun")) {
            snprintf(s->autorun, sizeof(s->autorun), "%s", v);
        } else if (!strcmp(key, "disk_a")) {
            media_key(s->disk_a, sizeof(s->disk_a), v);
        } else if (!strcmp(key, "disk_b")) {
            media_key(s->disk_b, sizeof(s->disk_b), v);
        } else if (!strcmp(key, "tape")) {
            media_key(s->tape, sizeof(s->tape), v);
        } else if (!strcmp(key, "dir")) {
            if (v[0] == '/') snprintf(s->dir, sizeof(s->dir), "%s", v);
        }
    }
    f_close(&f);
    printf("settings: %s\n", INI_PATH);
}

static bool write(bool try_mark) {
    f_mkdir(CPC_DIR);
    FIL f;
    if (f_open(&f, INI_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    const cpc_settings_t *s = &g_cpc_settings;
    f_printf(&f, "# frank-cpc settings\n");
    f_printf(&f, "model=%d\nmemory=%d\ncrtc_type=%d\ncustomer=%d\nmonitor=%d\nkbd_layout=%d\n", s->model,
             s->memory, s->crtc_type, s->customer, s->monitor, s->kbd_layout);
    f_printf(&f, "speed=%d\nlimit_speed=%d\nfast_tape=%d\n", s->speed, s->limit_speed, s->fast_tape);
    f_printf(&f, "snd_enabled=%d\nvolume=%d\nstereo=%d\naudio=%s\n", s->snd_enabled, s->volume, s->stereo,
             audio_names[clampi(s->audio, 0, CPC_AUDIO_COUNT - 1)]);
    f_printf(&f, "gamepad=%d\nautostart=%d\ncpu_mhz=%d\n", s->gamepad, s->autostart, s->cpu_mhz);
    f_printf(&f, "crt=%d\ncrt_strength=%d\nwelcome=%d\n", s->crt, s->crt_strength, s->welcome);
    if (s->autorun[0]) f_printf(&f, "autorun=%s\n", s->autorun);
    f_printf(&f, "disk_a=%s\ndisk_b=%s\ntape=%s\ndir=%s\nclock_try=%d\n", s->disk_a, s->disk_b, s->tape, s->dir,
             try_mark ? 1 : 0);
    return f_close(&f) == FR_OK;
}

bool cpc_settings_save(void) {
    return write(false);
}

void cpc_settings_apply_jumpers(void) {
    /* the manufacturer's name on the start-up screen: PPI port B bits 1-3,
     * bit 4 50 Hz */
    static const uint8_t customer_jumpers[8] = {0x1e, 0x1a, 0x10, 0x12, 0x14, 0x16, 0x18, 0x1c};
    cpc_set_jumpers(customer_jumpers[clampi(g_cpc_settings.customer, 0, 7)]);
}

void cpc_settings_apply_engine(void) {
    static const int mem_kb[3] = {64, 128, 576};
    const cpc_settings_t *s = &g_cpc_settings;
    cpc_set_model(s->model);
    cpc_set_ram_size(mem_kb[clampi(s->memory, 0, 2)]);
    cpc_set_crtc_type(s->crtc_type);
    cpc_settings_apply_jumpers();
    cpc_set_speed((unsigned)(cpc_speed_percent(s->speed) / 25));
    cpc_set_limit_speed(s->limit_speed);
    cpc_set_snd_enabled(s->snd_enabled);
    cpc_set_snd_volume((unsigned)s->volume * 10);
    cpc_set_snd_stereo((unsigned)s->stereo);
}

void cpc_settings_apply_live(void) {
    const cpc_settings_t *s = &g_cpc_settings;
    vid_set_monitor(s->monitor);
    input_set_pad_map(s->gamepad);
    input_set_layout(s->kbd_layout);
    cpc_set_snd_enabled(s->snd_enabled);
    cpc_set_snd_volume((unsigned)s->volume * 10);
    cpc_audio_reinit_volume();
}

/* ---- the clock ---- */

/* frank-sdk sets voltage, flash timing and the clock in a safe order; the
 * board file's flash values are for its own clock, 66 MHz at any other */
static void set_cpu(int mhz) {
    const unsigned v = mhz >= 504 ? VREG_VOLTAGE_1_65 : mhz >= 378 ? VREG_VOLTAGE_1_50 : VREG_VOLTAGE_1_10;
#ifdef FRANK_FLASH_RXDELAY
    const int rx = mhz == FRANK_BOARD_CPU_MHZ ? FRANK_FLASH_RXDELAY : -1;
#else
    const int rx = -1;
#endif
    frank_clocks_apply((unsigned)mhz, v, mhz == FRANK_BOARD_CPU_MHZ ? FRANK_FLASH_MHZ : 66, rx);
    frank_console_reclock();
}

/* The clocks this build's picture can take: 640x480 wants a multiple of 126
 * MHz, PIO HDMI and DVI (murm) a multiple of 252, composite 504 only */
static int fit_cpu(int mhz) {
    if (mhz != 252 && mhz != 378 && mhz != 504) return 0;
#if FRANK_VIDEO_OUT_COMPOSITE
    return 0;
#endif
#if (FRANK_VIDEO_HDMI_BACKEND_PIO || FRANK_VIDEO_USE_PIO || FRANK_VIDEO_HDMI_MURM) && !FRANK_VIDEO_OUT_VGA
    if (mhz == 378) return FRANK_BOARD_CPU_MHZ >= 504 ? 504 : 252;
#endif
    if (mhz > FRANK_BOARD_CPU_MHZ) return FRANK_BOARD_CPU_MHZ;
    return mhz;
}

bool cpc_settings_boot(void) {
    load();
    cpc_settings_t *s = &g_cpc_settings;
    s->cpu_mhz = s->cpu_mhz ? fit_cpu(s->cpu_mhz) : 0;

    const bool custom = s->cpu_mhz && s->cpu_mhz != FRANK_CPU_MHZ;
    if (custom && clock_try) {
        /* the last boot with this clock did not reach the welcome screen */
        s->cpu_mhz = 0;
        g_cpc_clocks_reverted = true;
        write(false);
        return false;
    }
    if (!custom) {
        if (clock_try) write(false);
        return false;
    }
    write(true);
    frank_watchdog_start(8000);
    guard_armed = true;
    if (s->cpu_mhz == (int)(clock_get_hz(clk_sys) / 1000000)) return false;
    set_cpu(s->cpu_mhz);
    /* the PSRAM's divider follows clk_sys */
    if (frank_psram_size()) frank_psram_retime(s->cpu_mhz == FRANK_BOARD_CPU_MHZ ? FRANK_PSRAM_MHZ : 133);
    return true;   /* the SD card's SPI clock moved: mount it again */
}

void cpc_settings_boot_ok(void) {
    frank_boot_ok();   /* frank-sdk's boot guard: this boot counts as good */
    if (!guard_armed) return;
    guard_armed = false;
    frank_watchdog_start(16000);
    write(false);
}
