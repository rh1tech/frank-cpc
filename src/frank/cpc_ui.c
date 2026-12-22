/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_ui.c — the menus in the emulator's flow (ui.h), and the settings they
 *            show: the old F12 window's, item for item, with the CRT look
 *            and the welcome screen besides.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * While the menus are shown their screen is the emulator's SRAM, the Z80's
 * code among it (cpc_mem.c): nothing of the emulator may run. So the
 * settings are g_cpc_settings's fields, changed there, and put to work
 * after the emulator is back, as are the file chosen, the program started,
 * the snapshot, the Multiface and the reset. The media's own actions (a
 * disc out, a blank disc, the tape rewound) touch no lent memory and run
 * at once. Saved when anything changed; a new model, memory or clock
 * restarts the board.
 */
#include <stdio.h>
#include <string.h>

#include "cpc_adapter.h"
#include "cpc_audio.h"
#include "cpc_input.h"
#include "cpc_media.h"
#include "cpc_mem.h"
#include "cpc_settings.h"
#include "cpc_video.h"
#include "ff.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "ui.h"
#include "ui/browser.h"
#include "ui/browser_view.h"
#include "ui/ingame.h"
#include "ui/settings_ui.h"
#include "ui/ui_core.h"
#include "ui/welcome.h"

#ifndef CPC_VERSION
#define CPC_VERSION "?"
#endif
#define BOARD CPC_BOARD_ID
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define S g_cpc_settings
#define SNA_PATH CPC_DIR "/snapshot.sna"

extern volatile bool g_cpc_screenshot_pending;   /* main.c */
extern void main_cpc_reset(void);

/* ---- texts ---- */

static const char *clocks_text(void) {
    static char buf[48];
    const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
    const unsigned m1 = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned m0 = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    snprintf(buf, sizeof buf, "%u / %u / %u MHz", sys, m1 && frank_psram_size() ? sys / m1 : 0, m0 ? sys / m0 : 0);
    return buf;
}

static const char *version_text(void) {
    static char buf[48];
    snprintf(buf, sizeof buf, "v%s  \xC2\xB7  %s", CPC_VERSION, BOARD);
    return buf;
}

static const char *name_of(const char *path) {
    if (!path) return NULL;
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}
static const char *path_text(const char *path) { return path ? name_of(path) : "empty"; }
static const char *a_text(void) { return path_text(media_disc_path(0)); }
static const char *b_text(void) { return path_text(media_disc_path(1)); }
static const char *tape_text(void) { return path_text(media_tape_path()); }
static const char *cart_text(void) { return path_text(media_cart_path()); }
static bool has_a(void) { return media_disc_path(0) != NULL; }
static bool has_b(void) { return media_disc_path(1) != NULL; }
static bool has_tape(void) { return media_tape_path() != NULL; }
static bool has_cart(void) { return media_cart_path() != NULL; }
static bool has_altered(void) { return cpc_disk_altered(0) || cpc_disk_altered(1); }

static void remember_media(void) {
    const char *a = media_disc_path(0), *b = media_disc_path(1), *t = media_tape_path();
    snprintf(S.disk_a, sizeof(S.disk_a), "%s", a ? a : "");
    snprintf(S.disk_b, sizeof(S.disk_b), "%s", b ? b : "");
    snprintf(S.tape, sizeof(S.tape), "%s", t ? t : "");
}

/* ---- the media's own actions: no lent memory, at once ---- */

static void do_eject_a(void) { media_disc_eject(0); remember_media(); }
static void do_eject_b(void) { media_disc_eject(1); remember_media(); }
static void do_save_discs(void) { media_save_discs(); }
static void do_new_disc(void) {
    char path[MEDIA_PATH_LEN + 16];
    if (media_new_disc(1, path, sizeof(path)) == 0) remember_media();
}
static void do_rewind(void) { cpc_tape_rewind(); }
static void do_eject_tape(void) { media_tape_eject(); remember_media(); }

/* ---- the settings ---- */

static bool restart_asked;
static int pending;   /* what runs once the emulator is back (ig_result_t, or -1) */

static const int cpu_mhz[] = {0, 252, 378, 504};
static int index_of(const int *a, int n, int v) {
    for (int i = 0; i < n; i++)
        if (a[i] == v) return i;
    return 0;
}
static int get_cpu(void) { return index_of(cpu_mhz, 4, S.cpu_mhz); }
static void set_cpu(int v) { S.cpu_mhz = cpu_mhz[v]; }
static bool cpu_ok(int v) {
#if FRANK_VIDEO_OUT_COMPOSITE || FRANK_VIDEO_OUT_CVBS
    return v == 0;
#else
    return cpu_mhz[v] <= FRANK_BOARD_CPU_MHZ;
#endif
}
static bool audio_ok(int v) { return audio_available(v); }
static int get_audio(void) { return audio_available(S.audio) ? S.audio : CPC_AUDIO_AUTO; }
static void set_audio(int v) { S.audio = v; }
static bool crt_offered(void) { return vid_crt_available(); }
static bool crt_on(void) { return crt_offered() && S.crt != 0; }
static void do_cart_out(void) { pending = IG_RESET, media_cart_eject(), remember_media(); }

static const char *const model_opts[] = {"CPC 464", "CPC 664", "CPC 6128"};
static const char *const memory_opts[] = {"64K", "128K", "576K"};
static const char *const crtc_opts[] = {"Type 0 HD6845S", "Type 1 UM6845R", "Type 2 MC6845", "Type 3 AMS40489",
                                        "Type 4 AMS40226"};
static const char *const customer_opts[] = {"Amstrad", "Schneider", "ISP", "Triumph",
                                            "Saisho", "Solavox", "Awa", "Orion"};
static const char *const audio_opts[] = {"Board", "HDMI", "I2S DAC", "PWM", "Speaker", "Headphones", "DAC HAT"};
static const char *const stereo_opts[] = {"Mono", "Stereo"};
static const char *const monitor_opts[] = {"Colour CTM644", "Green GT65", "Grey"};
static const char *const crt_opts[] = {"Off", "Scanlines", "Aperture grille"};
static const char *const pad_opts[] = {"Joystick", "Cursor keys", "Off"};
static const char *const layout_opts[] = {"English", "French", "Spanish", "German"};
static const char *const cpu_opts[] = {"Build's", "252 MHz", "378 MHz", "504 MHz"};
static const char *const speed_opts[] = {"50%", "75%", "100%", "125%", "150%", "200%", "400%"};
static const char *const limit_opts[] = {"Unlimited", "Real CPC"};

static const si_item_t machine[] = {
    {"Model", SI_RADIO, 0, 2, model_opts, .var = &S.model,
     .help = "The 464 (tape, BASIC 1.0), the 664 or the 6128 (disc, BASIC 1.1). The board restarts on leaving."},
    {"Memory", SI_RADIO, 0, 2, memory_opts, .var = &S.memory,
     .help = "64K, 128K as the 6128, or 576K with a 512K expansion. The board restarts on leaving."},
    {"CRTC", SI_RADIO, 0, 4, crtc_opts, .var = &S.crtc_type,
     .help = "The CRTC chip. Demos and a few games tell them apart. From the next reset."},
    {"Name", SI_RADIO, 0, 7, customer_opts, .var = &S.customer,
     .help = "The name on the start-up screen (the LK links). From the next reset."},
};

static const si_item_t media[] = {
    {"Drive A", SI_INFO, .text = a_text, .help = "The disc in drive A. F11 chooses one."},
    {"Drive B", SI_INFO, .text = b_text, .help = "The disc in drive B. F11 chooses one (X or Insert puts it in B)."},
    {"Eject drive A", SI_ACTION, .visible = has_a, .run = do_eject_a, .help = "The disc out (saved first if written to)."},
    {"Eject drive B", SI_ACTION, .visible = has_b, .run = do_eject_b, .help = "The disc out (saved first if written to)."},
    {"Save discs", SI_ACTION, .visible = has_altered, .run = do_save_discs,
     .help = "What the CPC saved on its discs, back to their files now."},
    {"New blank disc", SI_ACTION, .run = do_new_disc,
     .help = "A formatted data disc on the card (blank01.dsk...), into drive B: for saving games."},
    {"Tape", SI_INFO, .text = tape_text, .help = "The tape in the deck. F11 chooses one."},
    {"Rewind tape", SI_ACTION, .visible = has_tape, .run = do_rewind, .help = "Back to the tape's start."},
    {"Eject tape", SI_ACTION, .visible = has_tape, .run = do_eject_tape, .help = "The tape out."},
    {"Fast tape", SI_BOOL, .var = &S.fast_tape,
     .help = "Tapes load at full speed: the sound and the pace stop while the motor runs."},
    {"Cartridge", SI_INFO, .visible = has_cart, .text = cart_text, .help = "The cartridge in the slot."},
    {"Remove cartridge", SI_ACTION, .visible = has_cart, .run = do_cart_out,
     .help = "Back to the CPC's own ROMs, and a reset on leaving."},
    {"Autostart", SI_BOOL, .var = &S.autostart, .help = "At power-on drive A's disc is started (else BASIC, the media in)."},
};

static const si_item_t picture[] = {
    {"Monitor", SI_RADIO, 0, CPC_MONITOR_COUNT - 1, monitor_opts, .var = &S.monitor,
     .help = "The colour monitor, the green-screen one, or shades of grey."},
    {"CRT effect", SI_RADIO, 0, 2, crt_opts, crt_offered, .var = &S.crt,
     .help = "A tube's look on the CPC's picture: dark lines between its lines, and with the grille its red, green "
             "and blue stripes. HDMI on the HSTX boards."},
    {"Scanlines", SI_INT, 0, 10, .visible = crt_on, .var = &S.crt_strength,
     .help = "How dark the lines between the picture's lines are."},
};

static const si_item_t sound[] = {
    {"Output", SI_RADIO, 0, CPC_AUDIO_COUNT - 1, audio_opts, NULL, audio_ok, .get = get_audio, .set = set_audio,
     .help = "Board: its DAC or PWM (the picture plain DVI). HDMI: in the cable. Speaker, Headphones: the codec. "
             "DEL at power-on: Board."},
    {"Volume", SI_INT, 0, 10, .var = &S.volume, .help = "The AY-3-8912's level."},
    {"Sound", SI_BOOL, .var = &S.snd_enabled, .help = "The AY-3-8912's three channels."},
    {"Channels", SI_RADIO, 0, 1, stereo_opts, .var = &S.stereo,
     .help = "Stereo: A left, B both, C right, as the CPC's stereo socket. Mono: as its speaker."},
};

static const si_item_t controls[] = {
    {"Gamepad", SI_RADIO, 0, CPC_PAD_COUNT - 1, pad_opts, .var = &S.gamepad,
     .help = "The pad as the CPC's joystick, or as the cursor keys with COPY and SPACE."},
    {"Keyboard", SI_RADIO, 0, 3, layout_opts, .var = &S.kbd_layout,
     .help = "The PC keyboard's layout, so the letters land on the CPC's keys."},
};

static const si_item_t system_items[] = {
    {"Speed", SI_RADIO, 0, CPC_SPEED_PRESETS - 1, speed_opts, .var = &S.speed,
     .help = "The CPC's speed against a real one. 100% is a 4 MHz CPC."},
    {"Pace", SI_RADIO, 0, 1, limit_opts, .var = &S.limit_speed,
     .help = "Real: paced by the sound, 50 frames a second. Unlimited: as fast as it goes."},
    {"CPU clock", SI_RADIO, 0, 3, cpu_opts, NULL, cpu_ok, .get = get_cpu, .set = set_cpu,
     .help = "From the next start (the board restarts on leaving). If it fails to start, the build's comes back."},
    {"Welcome screen", SI_BOOL, .var = &S.welcome, .help = "The turning CPC when the board starts."},
    {"Clocks now", SI_INFO, .text = clocks_text, .help = "CPU, PSRAM and flash, as they run."},
    {"Version", SI_INFO, .text = version_text, .help = "FRANK CPC: the Amstrad CPC for the FRANK boards. rh1.tech"},
};

static const si_cat_t cats[] = {
    {"Machine", machine, COUNT(machine), NULL}, {"Media", media, COUNT(media), NULL},
    {"Picture", picture, COUNT(picture), NULL}, {"Sound", sound, COUNT(sound), NULL},
    {"Controls", controls, COUNT(controls), NULL}, {"System", system_items, COUNT(system_items), NULL},
};

static void run_settings(void) {
    static const settings_ui_ctx_t ctx = {.board = BOARD, .version = CPC_VERSION, .cats = cats, .ncats = COUNT(cats)};
    settings_ui_run(&ctx);
}

/* ---- the screen ---- */

void cpc_ui_init(void) {
    if (cpc_mem_ok()) ui_init();
}

/* a copy: the ROM's buffer is lent to the menus' screen too (cpc_mem.c) */
void cpc_ui_font(void) {
    static uint8_t font[2048] UI_PSRAM_BSS;
    const uint8_t *rom = cpc_rom_font();
    if (rom) memcpy(font, rom, sizeof font);
    pix_set_font(rom ? font : NULL, true);
}

static bool screen_on(void) {
    if (!cpc_mem_ok()) return false;
    input_set_ui_mode(true);
    ui_hal_reset_keys();
    if (!cpc_mem_out()) {
        input_set_ui_mode(false);
        return false;
    }
    if (!vid_set_ui(true)) {
        printf("menus: no 640x480 on this output\n");
        cpc_mem_in();
        input_set_ui_mode(false);
        return false;
    }
    return true;
}

static void screen_off(void) {
    vid_set_ui(false);
    cpc_mem_in();
    input_set_ui_mode(false);
}

bool cpc_ui_welcome(const char *notice) {
    if (!S.welcome || !screen_on()) {
        cpc_settings_boot_ok();
        return true;
    }
    cpc_settings_boot_ok();   /* the menus are up: the clock works */
    static const char *const mem[3] = {"64K", "128K", "576K"};
    char machine[40];
    snprintf(machine, sizeof machine, "%s %s", cpc_model_name(S.model), mem[S.memory % 3]);
    for (char *p = machine; *p; p++)
        if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
    const welcome_ctx_t c = {.board = BOARD, .version = CPC_VERSION, .clocks = clocks_text(), .machine = machine,
                             .notice = notice};
    const bool cut = welcome_run(&c);
    screen_off();
    return !cut;
}

void cpc_ui_halt(const char *what, const char *line1, const char *line2) {
    printf("%s: %s %s\n", what, line1, line2 ? line2 : "");
    cpc_settings_boot_ok();
    if (screen_on()) {
        theme_load_palette();
        gfx_target(ui_back);
        bv_draw_page(BOARD, CPC_VERSION);
        pix_draw_center(GFX_W / 2, 150, what, 3, C_ACCENT, NULL, C_BLACK);
        text_draw_center(&font_body, GFX_W / 2, 230, line1, RAMP_TEXT);
        if (line2) text_draw_center(&font_body, GFX_W / 2, 256, line2, RAMP_TEXT);
        text_draw_center(&font_small, GFX_W / 2, UI_FOOTER_Y + 30, "Restart once it is there", RAMP_CHROME);
        ui_show(0);
        ui_present();
        ui_fade_in(12);
    }
    for (;;) ui_hal_wait_vblank();
}

/* ---- over the CPC ---- */

void cpc_ui_menu(bool files) {
    media_save_discs();   /* what the CPC wrote, safe on the card before anything else */
    const cpc_settings_t before = S;
    restart_asked = false;
    pending = -1;
    char title[96], path[MEDIA_PATH_LEN + 16];
    const char *t = media_disc_path(0) ? media_disc_path(0) : media_tape_path() ? media_tape_path()
                  : media_cart_path();
    if (t) bv_clean_name(name_of(t), title, sizeof title);
    else snprintf(title, sizeof title, "%s", cpc_model_name(S.model));
    FILINFO fi;
    const bool snapshot = f_stat(SNA_PATH, &fi) == FR_OK;
    const bool multiface = cpc_mf2_available() != 0;
    if (!screen_on()) return;
    /* the paused picture, aside in PSRAM with the rest */
    static uint8_t rgb[256][3] UI_PSRAM_BSS;
    memcpy(rgb, vid_rgb(), sizeof rgb);

    int load = 0;   /* 1: the file chosen in and started, 2: in, not started */
    bool from_menu = false;
    for (;;) {
        if (files) {
            const browser_ctx_t bc = {.board = BOARD, .version = CPC_VERSION, .dir = S.dir, .dir_size = sizeof S.dir,
                                      .in_a = media_disc_path(0), .in_b = media_disc_path(1),
                                      .in_tape = media_tape_path()};
            const browser_result_t r = browser_run(&bc, path, sizeof path);
            if (r == BROWSER_LOAD || r == BROWSER_MOUNT) {
                load = r == BROWSER_LOAD ? 1 : 2;
                break;
            }
            if (r == BROWSER_BACK && !from_menu) break;
            files = false;
            continue;
        }
        const ingame_ctx_t ic = {.shot = vid_shot(), .rgb = (const uint8_t (*)[3])rgb, .title = title,
                                 .disc_a = media_disc_path(0) != NULL, .tape = media_tape_path() != NULL,
                                 .snapshot = snapshot, .multiface = multiface};
        const ig_result_t r = ingame_menu(&ic);
        if (r == IG_FILES) {
            files = from_menu = true;
            continue;
        }
        if (r == IG_SETTINGS) {
            run_settings();
            continue;
        }
        if (r != IG_RESUME) pending = r;
        break;
    }
    screen_off();

    /* the emulator is back: what changed, to work */
    if (S.model != before.model || S.memory != before.memory || S.cpu_mhz != before.cpu_mhz) restart_asked = true;
    if (S.crtc_type != before.crtc_type) cpc_set_crtc_type(S.crtc_type);
    if (S.customer != before.customer) cpc_settings_apply_jumpers();
    if (S.audio != before.audio) audio_switch(S.audio);
    if (S.stereo != before.stereo) cpc_set_snd_stereo((unsigned)S.stereo);
    if (S.speed != before.speed) cpc_apply_speed((unsigned)(cpc_speed_percent(S.speed) / 25));
    vid_set_monitor(S.monitor);
    input_set_pad_map(S.gamepad);
    input_set_layout(S.kbd_layout);
    cpc_settings_apply_live();
    vid_set_crt(S.crt, S.crt_strength);
    if (load) {
        const media_type_t mt = media_type_of(path);
        const int drive = load == 2 && mt == MT_DISC ? 1 : 0;
        printf(media_open(path, drive, load == 1) == 0 ? "loaded %s\n" : "cannot load %s\n", path);
        remember_media();
    }
    switch (pending) {
    case IG_RUN_DISC: media_disc_start(); break;
    case IG_RUN_TAPE: media_tape_start(); break;
    case IG_SNAP_SAVE: printf(cpc_snapshot_save(SNA_PATH) == 0 ? "snapshot saved\n" : "snapshot: write failed\n"); break;
    case IG_SNAP_LOAD: cpc_snapshot_load(SNA_PATH); break;
    case IG_MULTIFACE: cpc_mf2_stop(); break;
    case IG_RESET: main_cpc_reset(); break;
    default: break;
    }
    if (memcmp(&S, &before, sizeof S)) cpc_settings_save();
    if (restart_asked) {
        printf("settings: a new model, memory or clock: restarting\n");
        media_save_discs();
        frank_reboot_clean(false);
    }
    input_release_all();
    audio_resume();
}
