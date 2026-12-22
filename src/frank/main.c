/*
 * frank-cpc — Amstrad CPC for RP2350
 * main.c — frank-cpc on frank-sdk: the boot, the console, the frame loop.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Core 0: Caprice32 (the Z80, the CRTC and Gate Array, the PPI, the FDC, the
 * AY), one 50 Hz frame at a time into the framebuffer off screen, paced by
 * the sound output. Core 1: the video output's interrupt (cpc_video.c).
 *
 * The clocks, the flash's Quad Enable, PSRAM and the heap are frank-sdk's
 * (its constructor, before main). Every software reboot goes through
 * frank_reboot*(): core 1 forced off and the PSRAM out of QPI mode first, or
 * the boot ROM cannot read the flash after the warm reset.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpc_adapter.h"
#include "cpc_audio.h"
#include "cpc_input.h"
#include "cpc_media.h"
#include "cpc_mem.h"
#include "cpc_settings.h"
#include "cpc_video.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"
#include "ui.h"

#ifndef CPC_VERSION
#define CPC_VERSION "?"
#endif

bool sd_card_ok;
volatile bool g_cpc_screenshot_pending;

static uint32_t total_frames;
static uint32_t fps_frames, fps_t0, fps_last;
static uint32_t emu_us_sum, emu_us_max, emu_us_last_avg, emu_us_last_max;

/* ---- the console's commands (~C name args~) ---- */

/* The console is polled while the menus are shown, when the emulator's
 * memory and the Z80's code are their screen (cpc_mem.c): the commands
 * that reach into the CPC wait */
static bool menus_up(void) {
    if (!cpc_mem_is_out()) return false;
    printf("the menus are shown: close them first\n");
    return true;
}

static void cmd_load(const char *a) {
    if (menus_up()) return;
    if (!*a) {
        printf("load PATH: a disc (into A, started), a tape (started), a cartridge or a snapshot\n");
        return;
    }
    printf(media_open(a, 0, true) == 0 ? "loaded %s\n" : "load: cannot load %s\n", a);
}

static void cmd_mount(const char *a) {
    if (menus_up()) return;
    int d = 0;
    if ((a[0] == 'a' || a[0] == 'b' || a[0] == 'A' || a[0] == 'B') && a[1] == ' ') {
        d = (a[0] | 0x20) - 'a';
        a += 2;
    }
    if (!*a) {
        printf("mount [a|b] PATH: a disc into a drive, or a tape into the deck, not started\n");
        return;
    }
    printf(media_open(a, d, false) == 0 ? "mounted %s\n" : "mount: cannot mount %s\n", a);
}

static void cmd_eject(const char *a) {
    if (menus_up()) return;
    if (a[0] == 't') {
        media_tape_eject();
        printf("tape out\n");
    } else if (a[0] == 'c') {
        media_cart_eject();
        printf("cartridge out\n");
    } else {
        const int d = (a[0] | 0x20) == 'b' ? 1 : 0;
        media_disc_eject(d);
        printf("drive %c empty\n", 'A' + d);
    }
}

void main_cpc_reset(void) {
    input_release_all();
    cpc_engine_reset();
    audio_resume();
}

static void cmd_newdisc(const char *a) {
    if (menus_up()) return;
    char path[MEDIA_PATH_LEN + 16];
    const int d = (a[0] | 0x20) == 'b' ? 1 : 0;
    if (media_new_disc(d, path, sizeof(path)) == 0) printf("drive %c: new disc %s\n", 'A' + d, path);
    else printf("newdisc: cannot create one\n");
}

static void cmd_rm(const char *a) {
    if (menus_up()) return;
    for (int d = 0; d < 2; d++)
        if (media_disc_path(d) && !strcmp(media_disc_path(d), a)) media_disc_eject(d);
    printf(f_unlink(a) == FR_OK ? "removed %s\n" : "rm: cannot remove %s\n", a);
}

static void cmd_save(const char *a) {
    if (menus_up()) return;
    (void)a;
    printf("discs saved: %d\n", media_save_discs());
}

static void cmd_reset(const char *a) {
    if (menus_up()) return;
    (void)a;
    main_cpc_reset();
    printf("reset\n");
}

static void cmd_run(const char *a) {
    if (menus_up()) return;
    (void)a;
    printf(media_disc_start() ? "starting drive A\n" : "run: nothing to start in drive A\n");
}

static void cmd_stat(const char *a) {
    if (menus_up()) return;
    (void)a;
    printf("frames %lu, %lu fps, emulation %lu us a frame (max %lu), video frames %lu, clk_sys %lu MHz\n",
           (unsigned long)total_frames, (unsigned long)fps_last, (unsigned long)emu_us_last_avg,
           (unsigned long)emu_us_last_max, (unsigned long)vid_frame_count(),
           (unsigned long)(clock_get_hz(clk_sys) / 1000000));
    const char *da = media_disc_path(0), *db = media_disc_path(1), *t = media_tape_path();
    printf("%s, drive A '%s'%s, drive B '%s'%s, tape '%s', speed %d%%%s\n", cpc_model_name(g_cpc_settings.model),
           da ? da : "", cpc_disk_altered(0) ? " (written)" : "", db ? db : "", cpc_disk_altered(1) ? " (written)" : "",
           t ? t : "", cpc_speed_percent(g_cpc_settings.speed), g_cpc_settings.limit_speed ? "" : " unlimited");
    audio_report();
    printf("SRAM free %u KB, PSRAM free %u KB\n", (unsigned)(frank_sram_free() / 1024),
           (unsigned)(frank_psram_free() / 1024));
}

static void cmd_files(const char *a) {
    const int n = media_scan(*a ? a : g_cpc_settings.dir);
    printf("%s: %d entries\n", g_media_dir, n);
    for (int i = 0; i < n; i++)
        printf("  %-4s %8lu %s\n", media_type_name(&g_media[i]), (unsigned long)g_media[i].size, g_media[i].name);
}

static void cmd_shot(const char *a) {
    if (menus_up()) return;
    (void)a;
    g_cpc_screenshot_pending = true;
    printf("screenshot on the next frame\n");
}

static void cmd_speed(const char *a) {
    if (!strcmp(a, "on") || !strcmp(a, "1")) g_cpc_settings.limit_speed = 1;
    else if (!strcmp(a, "off") || !strcmp(a, "0")) g_cpc_settings.limit_speed = 0;
    printf("speed: %s\n", g_cpc_settings.limit_speed ? "real (limited)" : "unlimited");
}

static void cmd_regs(const char *a) {
    if (menus_up()) return;
    (void)a;
    static char buf[512];
    cpc_debug_z80_dump(buf, sizeof(buf));
    printf("%s\n", buf);
    cpc_debug_crtc_dump(buf, sizeof(buf));
    printf("%s\n", buf);
}

static void cmd_peek(const char *a) {
    if (menus_up()) return;
    const unsigned addr = (unsigned)strtoul(a, NULL, 16);
    int n = 16;
    const char *sp = strchr(a, ' ');
    if (sp) n = atoi(sp + 1);
    if (n < 1 || n > 256) n = 16;
    printf("%04X:", addr & 0xFFFF);
    for (int i = 0; i < n; i++) printf(" %02X", cpc_debug_read_mem((uint16_t)(addr + i)));
    printf("\n");
}

/* ~C key TOKEN...~: keystrokes from the console, for the bench. A token is
 * a key's name, tapped (down, then up three polls later); +name holds it,
 * -name releases it, name*N taps it N times. Names: a-z, 0-9, enter esc
 * bksp tab space minus equals lbracket rbracket backslash semicolon quote
 * grave comma period slash caps f1-f12 prtsc pause ins home pgup del end
 * pgdn right left down up lctrl lshift lalt rctrl rshift ralt. */
static const struct { const char *name; uint8_t usage; } key_names[] = {
    {"enter", 0x28}, {"esc", 0x29}, {"bksp", 0x2A}, {"tab", 0x2B}, {"space", 0x2C}, {"minus", 0x2D},
    {"equals", 0x2E}, {"lbracket", 0x2F}, {"rbracket", 0x30}, {"backslash", 0x31}, {"semicolon", 0x33},
    {"quote", 0x34}, {"grave", 0x35}, {"comma", 0x36}, {"period", 0x37}, {"slash", 0x38}, {"caps", 0x39},
    {"prtsc", 0x46}, {"pause", 0x48},
    {"ins", 0x49}, {"home", 0x4A}, {"pgup", 0x4B}, {"del", 0x4C}, {"end", 0x4D}, {"pgdn", 0x4E},
    {"right", 0x4F}, {"left", 0x50}, {"down", 0x51}, {"up", 0x52},
    {"lctrl", 0xE0}, {"lshift", 0xE1}, {"lalt", 0xE2}, {"rctrl", 0xE4}, {"rshift", 0xE5}, {"ralt", 0xE6},
};

static int key_usage(const char *name) {
    if (name[1] == 0) {
        if (name[0] >= 'a' && name[0] <= 'z') return 0x04 + name[0] - 'a';
        if (name[0] >= '1' && name[0] <= '9') return 0x1E + name[0] - '1';
        if (name[0] == '0') return 0x27;
    }
    if (name[0] == 'f' && name[1] >= '1' && name[1] <= '9') {
        const int n = atoi(name + 1);
        if (n >= 1 && n <= 12) return 0x3A + n - 1;
    }
    for (unsigned i = 0; i < sizeof(key_names) / sizeof(key_names[0]); i++)
        if (!strcmp(name, key_names[i].name)) return key_names[i].usage;
    return -1;
}

static void cmd_key(const char *a) {
    char buf[200];
    snprintf(buf, sizeof(buf), "%s", a);
    int sent = 0;
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        int mode = 0;   /* 0 tap, 1 hold, -1 release */
        if (*tok == '+') { mode = 1; tok++; }
        else if (*tok == '-') { mode = -1; tok++; }
        int times = 1;
        char *star = strchr(tok, '*');
        if (star) { *star = 0; times = atoi(star + 1); }
        const int u = key_usage(tok);
        if (u < 0) { printf("key: unknown key '%s'\n", tok); return; }
        for (int i = 0; i < times; i++) {
            if (mode >= 0 && !input_inject((uint8_t)u, true, 0)) break;
            if (mode <= 0 && !input_inject((uint8_t)u, false, 3)) break;
            sent++;
        }
    }
    printf("key: %d events queued\n", sent);
}

/* the escapes of cpc.ini's autorun and ~C type~: \r (or \n in ~C type~)
 * RETURN, \t a second's pause; autorun's \n ten seconds */
static void unescape(char *dst, size_t n, const char *s, bool n_is_wait) {
    size_t k = 0;
    for (; *s && k + 1 < n; s++) {
        if (s[0] == '\\' && s[1]) {
            s++;
            if (*s == 'r' || (*s == 'n' && !n_is_wait)) dst[k++] = '\r';
            else if (*s == 't') dst[k++] = '\t';
            else if (*s == 'n')
                for (int i = 0; i < 10 && k + 1 < n; i++) dst[k++] = '\t';
            else dst[k++] = *s;
        } else {
            dst[k++] = *s;
        }
    }
    dst[k] = 0;
}

static void cmd_type(const char *a) {
    if (menus_up()) return;
    char buf[160];
    unescape(buf, sizeof(buf), a, false);
    input_type(buf, 0);
    printf("type: %u characters\n", (unsigned)strlen(buf));
}

static void on_cmd(const char *line) {
    printf("unknown command: %s (try ~C help~)\n", line);
}

void main_console_poll(void) {
    frank_console_poll(NULL, on_cmd);
}

/* ---- the frame ---- */

static void frame(void) {
    /* the border's rows the CRTC leaves: the border colour */
    uint8_t *back = vid_back();
    const uint64_t t0 = time_us_64();   /* the emulation's time, not the wait for the buffer */
    const uint8_t border = cpc_get_border_ink();
    memset(back, border, VID_W * 16);
    memset(back + VID_W * (VID_H - 16), border, VID_W * 16);
    cpc_set_render_target(back, VID_W);

    cpc_engine_run_frame();

    if (g_cpc_screenshot_pending) {
        g_cpc_screenshot_pending = false;
        f_mkdir(CPC_SHOT_DIR);
        cpc_screenshot_save();
    }
    vid_present();

    const uint32_t us = (uint32_t)(time_us_64() - t0);
    emu_us_sum += us;
    if (us > emu_us_max) emu_us_max = us;

    /* fast tape: the motor runs, nothing waits */
    const bool tape_rush = g_cpc_settings.fast_tape && cpc_tape_is_loaded() && cpc_tape_get_motor();
    audio_pace(g_cpc_settings.limit_speed && !tape_rush, cpc_speed_percent(g_cpc_settings.speed));

    total_frames++;
    fps_frames++;
    const uint32_t t = to_ms_since_boot(get_absolute_time());
    if (t - fps_t0 >= 1000) {
        fps_last = fps_frames * 1000 / (t - fps_t0);
        emu_us_last_avg = fps_frames ? emu_us_sum / fps_frames : 0;
        emu_us_last_max = emu_us_max;
        fps_frames = 0;
        emu_us_sum = emu_us_max = 0;
        fps_t0 = t;
    }
}

int main(void) {
    cpc_mem_init();   /* the lent arrays: NOLOAD, crt0 did not zero them */
    frank_init("frank-cpc", CPC_VERSION);
    frank_console_add("load", cmd_load, "PATH: a disc into A and RUN it, a tape and RUN\" it, a cartridge, a snapshot");
    frank_console_add("mount", cmd_mount, "[a|b] PATH: a disc into a drive (or a tape), not started");
    frank_console_add("eject", cmd_eject, "[a|b|tape|cart]: take it out");
    frank_console_add("newdisc", cmd_newdisc, "[a|b]: a new blank disc on the card, into the drive");
    frank_console_add("rm", cmd_rm, "PATH: delete a file on the card");
    frank_console_add("save", cmd_save, "what the CPC wrote on its discs, back to the card");
    frank_console_add("run", cmd_run, "reset and RUN drive A's program");
    frank_console_add("reset", cmd_reset, "a reset of the CPC");
    frank_console_add("stat", cmd_stat, "frames, fps, emulation time, sound, media, memory");
    frank_console_add("files", cmd_files, "[DIR]: the media in a directory");
    frank_console_add("shot", cmd_shot, "a screenshot to /cpc/screenshot");
    frank_console_add("speed", cmd_speed, "on|off: real speed, or as fast as it goes");
    frank_console_add("regs", cmd_regs, "the Z80's and the CRTC's registers");
    frank_console_add("peek", cmd_peek, "ADDR [N]: the Z80's memory, hex");
    frank_console_add("key", cmd_key, "KEY...: keystrokes (f11, down*3, enter, +lshift, -lshift; a-z 0-9 esc...)");
    frank_console_add("type", cmd_type, "TEXT: typed on the CPC's keyboard (\\n RETURN, \\t a second)");

    /* The SD card first: cpc.ini may change the CPU clock, which has to
     * happen before the picture and the sound start. */
    sd_card_ok = frank_sd_mount() == FR_OK;
    if (sd_card_ok && cpc_settings_boot()) {
        f_unmount("");
        sd_card_ok = frank_sd_mount() == FR_OK;
    }
    if (!sd_card_ok) cpc_settings_boot();   /* the defaults */

    /* the picture (core 1), the sound, the inputs */
    vid_init();
    vid_set_crt(g_cpc_settings.crt, g_cpc_settings.crt_strength);
    input_init();
    audio_init(g_cpc_settings.audio);
    cpc_ui_init();
    printf("video: %s, sound: %s, PSRAM %u KB, SRAM free %u KB\n", vid_output_name(), audio_name(),
           (unsigned)(frank_psram_size() / 1024), (unsigned)(frank_sram_free() / 1024));

    if (!frank_psram_size())
        cpc_ui_halt("No PSRAM on this board", "The CPC's memory lives in PSRAM:", "an 8 MB chip is needed");
    if (!sd_card_ok)
        cpc_ui_halt("No SD card", "Unpack sdcard/cpc.zip onto a FAT32", "card, put it in, and restart");
    f_mkdir(CPC_DIR);
    f_mkdir(CPC_DISK_DIR);

    if (cpc_engine_init() != 0)
        cpc_ui_halt("The CPC's ROMs are missing", "cpc464/664/6128.rom and amsdos.rom", "belong in /cpc/rom");
    cpc_settings_apply_live();
    cpc_ui_font();   /* the firmware's characters, now the ROM is in */
    media_autoload();

    /* the welcome screen: a button on it gives BASIC, the media in */
    const bool start = cpc_ui_welcome(g_cpc_clocks_reverted ? "CLOCK RESET: THE LAST START FAILED" : NULL);

    /* what runs at power-on: cpc.ini's autorun, or drive A's disc */
    if (start && g_cpc_settings.autorun[0]) {
        char cmd[160];
        unescape(cmd, sizeof(cmd), g_cpc_settings.autorun, true);
        input_type(cmd, 75);
        printf("autorun: %s\n", g_cpc_settings.autorun);
    } else if (start && g_cpc_settings.autostart) {
        media_disc_start();
    }

    frank_watchdog_start(4000);
    audio_resume();
    fps_t0 = to_ms_since_boot(get_absolute_time());
    printf("CPC running\n");
    for (;;) {
        frank_crumb(1, total_frames);
        frank_crumb_tick();
        frank_watchdog_feed();
        main_console_poll();
        frank_prof_dump_if_done();

        input_poll();
        if (input_take_reset_request()) main_cpc_reset();
        if (input_take_files_request()) cpc_ui_menu(true);
        if (input_take_settings_request()) cpc_ui_menu(false);

        frame();
    }
}
