/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_audio.c — the AY-3-8912 to frank-sdk's sound output, and the pacing.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "cpc_audio.h"

#include <stdio.h>

#include "frank/audio.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "cpc_settings.h"
#include "pico/stdlib.h"

/* a frame of the output: 44100 / 50 */
#define FRAME_FRAMES (CPC_AUDIO_RATE / 50)
/* what the ring holds after a frame's pace: two frames, and one PSG block
 * (1024 frames) on top of it while the next frame runs */
#define FILL_TARGET (2 * FRAME_FRAMES)

static bool have_output;
static uint32_t written, written_at_pace;
static int quiet_frames = 99;   /* frames since the PSG last handed over a block */
static uint64_t paced_time_us;
static uint32_t dropped, timeouts, clock_frames;

static frank_audio_out_t to_sdk(int out) {
    switch (out) {
    case CPC_AUDIO_HDMI: return FRANK_AUDIO_HDMI;
    case CPC_AUDIO_I2S: return FRANK_AUDIO_I2S;
    case CPC_AUDIO_PWM: return FRANK_AUDIO_PWM;
    case CPC_AUDIO_SPEAKER: return FRANK_AUDIO_SPEAKER;
    case CPC_AUDIO_HEADPHONES: return FRANK_AUDIO_HEADPHONES;
    case CPC_AUDIO_HAT: return FRANK_AUDIO_HAT;
    default: return FRANK_AUDIO_AUTO;
    }
}

bool audio_available(int out) {
    if (out == CPC_AUDIO_AUTO) return true;
    if (out < 0 || out >= CPC_AUDIO_COUNT) return false;
    return frank_audio_available(to_sdk(out));
}

void audio_init(int out) {
    int got = frank_audio_init(to_sdk(out), CPC_AUDIO_RATE);
    if (got < 0 && out != CPC_AUDIO_AUTO) got = frank_audio_init(FRANK_AUDIO_AUTO, CPC_AUDIO_RATE);
    have_output = got >= 0;
    frank_audio_set_volume(0);   /* the volume is the PSG's (cpc_set_snd_volume) */
    audio_resume();
}

void audio_switch(int out) {
    int got = frank_audio_switch(to_sdk(out), CPC_AUDIO_RATE);
    if (got < 0 && out != CPC_AUDIO_AUTO) got = frank_audio_switch(FRANK_AUDIO_AUTO, CPC_AUDIO_RATE);
    have_output = got >= 0;
    frank_audio_set_volume(0);
    audio_resume();
}

const char *audio_name(void) {
    return have_output ? frank_audio_name() : "none";
}

unsigned audio_ring_push_stereo(const int16_t *samples, unsigned count) {
    if (!have_output) return count;
    static uint32_t out[256];
    unsigned done = 0;
    while (done < count) {
        unsigned n = count - done;
        if (n > 256) n = 256;
        for (unsigned i = 0; i < n; i++)
            out[i] = (uint16_t)samples[(done + i) * 2] | (uint32_t)(uint16_t)samples[(done + i) * 2 + 1] << 16;
        const unsigned took = frank_audio_write(out, n);
        written += took;
        if (took < n) {   /* the ring is full: running fast (fast tape, unlimited) */
            dropped += count - done - took;
            break;
        }
        done += n;
    }
    return count;
}

static uint32_t fill(void) {
    return FRANK_AUDIO_RING - frank_audio_free();
}

void audio_pace(bool limit, int speed_pct) {
    const uint64_t now = time_us_64();
    if (!limit) {
        paced_time_us = now;
        written_at_pace = written;
        return;
    }
    /* a block comes every 1.16 frames at 100%: a frame without one is not
     * silence, four in a row are (the sound switched off) */
    quiet_frames = written != written_at_pace ? 0 : quiet_frames + 1;
    written_at_pace = written;
    if (have_output && quiet_frames < 4) {
        /* the output's clock: hold while the ring has more than enough */
        const absolute_time_t give_up = make_timeout_time_ms(60);
        while (fill() > FILL_TARGET) {
            if (time_reached(give_up)) {
                timeouts++;
                break;
            }
            frank_watchdog_feed();
            tight_loop_contents();
        }
        paced_time_us = time_us_64();
        return;
    }
    /* nothing sounded this frame: the clock, 20 ms at 100% */
    clock_frames++;
    const uint64_t period = 2000000u / (uint32_t)(speed_pct > 0 ? speed_pct : 100);
    uint64_t deadline = paced_time_us + period;
    if (deadline + 2 * period < now) deadline = now;   /* far behind: start over */
    while (time_us_64() < deadline) {
        frank_watchdog_feed();
        tight_loop_contents();
    }
    paced_time_us = deadline;
}

void audio_resume(void) {
    written_at_pace = written;
    quiet_frames = 99;
    paced_time_us = time_us_64();
}

void audio_report(void) {
    printf("audio: %s, written %lu, ring %lu of %u, dropped %lu, timeouts %lu, clock-paced frames %lu\n",
           audio_name(), (unsigned long)written, (unsigned long)(have_output ? fill() : 0),
           (unsigned)FRANK_AUDIO_RING, (unsigned long)dropped, (unsigned long)timeouts,
           (unsigned long)clock_frames);
}

/* DEL held at power-on (frank-sdk: plain DVI this boot, no HDMI sound): a
 * saved HDMI sound back to Auto, now and saved, so the next boots start in
 * DVI too */
void audio_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    if (g_cpc_settings.audio != CPC_AUDIO_HDMI) return;
    g_cpc_settings.audio = CPC_AUDIO_AUTO;
    audio_switch(CPC_AUDIO_AUTO);
    cpc_settings_save();
    printf("audio: DEL at power-on: auto, saved\n");
}
