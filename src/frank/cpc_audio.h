/*
 * frank-cpc — Amstrad CPC for RP2350
 * cpc_audio.h — the AY-3-8912 to frank-sdk's sound output, and the pacing.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Caprice32's PSG renders 44.1 kHz stereo in blocks of 1024 frames; each
 * block goes into frank_audio's ring, which the output (HDMI, I2S DAC, PWM)
 * drains at its own clock. audio_pace() holds the emulator after each frame
 * while the ring holds more than two frames of sound: the output's clock
 * sets the speed, and the sound never runs dry. At another speed than 100%
 * the PSG makes fewer (or more) samples a frame, and the pace follows. With
 * the sound off or no output, the clock paces.
 */
#ifndef CPC_AUDIO_H
#define CPC_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CPC_AUDIO_RATE 44100

/* the sound outputs the settings offer */
enum { CPC_AUDIO_AUTO = 0, CPC_AUDIO_HDMI, CPC_AUDIO_I2S, CPC_AUDIO_PWM,
       CPC_AUDIO_SPEAKER, CPC_AUDIO_HEADPHONES, CPC_AUDIO_HAT, CPC_AUDIO_COUNT };

void audio_init(int out);
void audio_switch(int out);
/* From the input poll: after DEL at power-on (DVI), the sound off HDMI */
void audio_dvi_check(void);
bool audio_available(int out);
const char *audio_name(void);      /* frank-sdk's name of the output in use */

/* After each emulated frame: hold until the output has played it (`limit`
 * false: not at all). `speed_pct` paces the clock when nothing sounds. */
void audio_pace(bool limit, int speed_pct);
/* The emulator was stopped (a window was open): start the pacing afresh. */
void audio_resume(void);

/* the engine's PSG blocks (cpc_adapter.cpp) */
unsigned audio_ring_push_stereo(const int16_t *samples, unsigned count);

void audio_report(void);

#ifdef __cplusplus
}
#endif

#endif /* CPC_AUDIO_H */
