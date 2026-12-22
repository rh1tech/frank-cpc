/*
 * frank-cpc — the welcome screen (see welcome.h)
 *
 * The model: the 6128's keyboard unit (its top sloping down to the front,
 * the keys in rows, the keypad, the 3" drive's housing and slot) and the
 * CTM644 monitor behind it, its screen inset; a few hundred edges, turned
 * about the vertical and seen from a little above, in perspective.
 *
 * The page round it is composed in ui_back and put on screen once; the
 * edges are then drawn there too, anti-aliased (Wu's lines through two
 * 16-step ramps from the paper: the case yellow, the keys cyan, the far
 * edges dimmer), each frame's first erased by drawing them again as paper.
 * The box that changed is then copied to the screen in the vertical blank:
 * lines drawn straight on the screen's rows flicker.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "welcome.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_core.h"

#define FRAMES 450
#define AX0 24          /* the model's area: nothing else is drawn there */
#define AY0 104
#define AX1 616
#define AY1 384
#define CX 320          /* the model's centre on screen */
#define CY 232
#define FOCAL 1080.0f
#define DIST 260.0f

#define R_CASE ART_BASE           /* paper -> bright yellow */
#define R_KEYS (ART_BASE + 16)    /* paper -> bright cyan */
#define C_PAPER R_CASE            /* MODE 1's blue */

/* ---- the model ---- */

#define MAX_V 900
#define MAX_E 520
/* the model and its projections: the menus' own, in PSRAM (ui_hal.h) */
static float vx[MAX_V] UI_PSRAM_BSS, vy[MAX_V] UI_PSRAM_BSS, vz[MAX_V] UI_PSRAM_BSS;
static uint16_t ea[MAX_E] UI_PSRAM_BSS, eb[MAX_E] UI_PSRAM_BSS;
static uint8_t eramp[MAX_E] UI_PSRAM_BSS;
static int nv, ne;

static int vert(float x, float y, float z) {
    vx[nv] = x, vy[nv] = y, vz[nv] = z;
    return nv++;
}
static void edge(int a, int b, uint8_t ramp) {
    if (ne >= MAX_E) return;
    ea[ne] = (uint16_t)a, eb[ne] = (uint16_t)b, eramp[ne] = ramp;
    ne++;
}
/* a box: x0..x1, y0..y1, z0..z1 */
static void box(float x0, float x1, float y0, float y1, float z0, float z1, uint8_t r) {
    const int b = nv;
    for (int i = 0; i < 8; i++) vert(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0);
    static const uint8_t e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (int i = 0; i < 12; i++) edge(b + e[i][0], b + e[i][1], r);
}
/* a quad from four points */
static void quad(int a, int b, int c, int d, uint8_t r) {
    edge(a, b, r), edge(b, c, r), edge(c, d, r), edge(d, a, r);
}

/* the keyboard unit's top: y and z at v (0 the front, 1 the back) */
#define KW 30.0f    /* half its width */
#define KD 13.0f    /* half its depth */
#define KF 3.0f     /* its height at the front */
#define KB 6.5f     /* at the back */
static float top_y(float v) { return KF + (KB - KF) * v + 0.35f; }
static float top_z(float v) { return KD - 2.0f * KD * v; }

/* a key on the top: x0..x1, v0..v1 */
static void key(float x0, float x1, float v0, float v1) {
    const int a = vert(x0, top_y(v0), top_z(v0)), b = vert(x1, top_y(v0), top_z(v0));
    const int c = vert(x1, top_y(v1), top_z(v1)), d = vert(x0, top_y(v1), top_z(v1));
    quad(a, b, c, d, R_KEYS);
}

static void build(void) {
    nv = ne = 0;
    /* the keyboard unit: a slab whose top slopes to the front */
    const int b = nv;
    vert(-KW, 0, KD), vert(KW, 0, KD), vert(KW, 0, -KD), vert(-KW, 0, -KD);
    vert(-KW, KF, KD), vert(KW, KF, KD), vert(KW, KB, -KD), vert(-KW, KB, -KD);
    for (int i = 0; i < 4; i++) {
        edge(b + i, b + (i + 1) % 4, R_CASE);
        edge(b + 4 + i, b + 4 + (i + 1) % 4, R_CASE);
        edge(b + i, b + 4 + i, R_CASE);
    }
    /* the main keys: five rows of fifteen, the space bar in front */
    const float x0 = -28.0f, kw = 2.55f, gap = 0.35f;
    for (int r = 0; r < 5; r++) {
        const float v0 = 0.22f + r * 0.13f, v1 = v0 + 0.10f;
        const float off = r == 1 ? 0.6f : r == 2 ? 1.0f : r == 3 ? 1.4f : 0.0f;
        for (int k = 0; k < 15; k++) {
            const float kx = x0 + off + k * (kw + gap);
            if (kx + kw > 15.5f) break;
            key(kx, kx + kw, v0, v1);
        }
    }
    key(-18.0f, 6.0f, 0.07f, 0.17f);   /* the space bar */
    key(x0, x0 + 4.5f, 0.07f, 0.17f);  /* CONTROL */
    key(8.0f, 12.0f, 0.07f, 0.17f);    /* COPY */
    /* the keypad: three by four, front right */
    for (int r = 0; r < 4; r++)
        for (int k = 0; k < 3; k++) {
            const float kx = 18.0f + k * 3.3f, v0 = 0.07f + r * 0.11f;
            key(kx, kx + 2.8f, v0, v0 + 0.085f);
        }
    /* the 3" drive's housing, back right, and its slot and eject button */
    box(17.0f, 28.5f, top_y(0.55f), top_y(0.55f) + 2.2f, top_z(0.97f), top_z(0.55f), R_CASE);
    {
        const float y = top_y(0.55f) + 1.1f, z = top_z(0.55f) + 0.01f;
        edge(vert(18.5f, y, z), vert(26.0f, y, z), R_KEYS);
        const int e0 = vert(26.8f, y - 0.5f, z), e1 = vert(27.8f, y - 0.5f, z), e2 = vert(27.8f, y + 0.5f, z),
                  e3 = vert(26.8f, y + 0.5f, z);
        quad(e0, e1, e2, e3, R_KEYS);
    }
    /* the CTM644 behind it: a box, its front's bezel and screen */
    const float mz0 = -KD - 2.0f, mz1 = mz0 - 30.0f, my1 = 29.0f;
    box(-19.0f, 19.0f, 0.0f, my1, mz1, mz0, R_CASE);
    {
        const int a = vert(-16.0f, 4.0f, mz0 + 0.01f), bb = vert(16.0f, 4.0f, mz0 + 0.01f),
                  c = vert(16.0f, my1 - 3.0f, mz0 + 0.01f), d = vert(-16.0f, my1 - 3.0f, mz0 + 0.01f);
        quad(a, bb, c, d, R_CASE);
        const int s0 = vert(-13.5f, 6.0f, mz0 + 0.6f), s1 = vert(13.5f, 6.0f, mz0 + 0.6f),
                  s2 = vert(13.5f, my1 - 5.0f, mz0 + 0.6f), s3 = vert(-13.5f, my1 - 5.0f, mz0 + 0.6f);
        quad(s0, s1, s2, s3, R_KEYS);
        /* "Ready" and the cursor on its screen, as a line and a box */
        edge(vert(-11.5f, my1 - 7.0f, mz0 + 0.6f), vert(-6.5f, my1 - 7.0f, mz0 + 0.6f), R_KEYS);
        const int k0 = vert(-11.5f, my1 - 9.5f, mz0 + 0.6f), k1 = vert(-10.3f, my1 - 9.5f, mz0 + 0.6f),
                  k2 = vert(-10.3f, my1 - 8.3f, mz0 + 0.6f), k3 = vert(-11.5f, my1 - 8.3f, mz0 + 0.6f);
        quad(k0, k1, k2, k3, R_KEYS);
    }
    /* the whole thing about its middle */
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f, minz = 1e9f, maxz = -1e9f;
    for (int i = 0; i < nv; i++) {
        minx = fminf(minx, vx[i]), maxx = fmaxf(maxx, vx[i]);
        miny = fminf(miny, vy[i]), maxy = fmaxf(maxy, vy[i]);
        minz = fminf(minz, vz[i]), maxz = fmaxf(maxz, vz[i]);
    }
    for (int i = 0; i < nv; i++) {
        vx[i] -= (minx + maxx) / 2;
        vy[i] -= (miny + maxy) / 2;
        vz[i] -= (minz + maxz) / 2;
    }
}

/* ---- drawing in ui_back ---- */

static float px[MAX_V] UI_PSRAM_BSS, py[MAX_V] UI_PSRAM_BSS, pz[MAX_V] UI_PSRAM_BSS;   /* this frame's projection */
static float ox0[MAX_E] UI_PSRAM_BSS, oy0[MAX_E] UI_PSRAM_BSS, ox1[MAX_E] UI_PSRAM_BSS,
    oy1[MAX_E] UI_PSRAM_BSS;   /* the last frame's edges */
static bool drawn;

static void project(float yaw, float pitch) {
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    for (int i = 0; i < nv; i++) {
        const float x = vx[i] * cy + vz[i] * sy, z = -vx[i] * sy + vz[i] * cy;
        const float y = vy[i] * cp - z * sp, d = vy[i] * sp + z * cp;   /* d: towards the viewer */
        const float k = FOCAL / (DIST - d);
        px[i] = CX + x * k;
        py[i] = CY - y * k;
        pz[i] = d;
    }
}

/* coverage a (0..15) of ramp at x, y: a pixel keeps the most it has of
 * either ramp; erasing (a < 0) puts the paper back */
static void plot(int x, int y, uint8_t ramp, int a) {
    if (x < AX0 || x >= AX1 || y < AY0 || y >= AY1) return;
    uint8_t *p = ui_back + y * GFX_W + x;
    if (a < 0) {
        *p = C_PAPER;
        return;
    }
    const int cur = *p >= R_CASE && *p < R_CASE + 32 ? (*p - R_CASE) & 15 : 0;
    if (a > cur) *p = (uint8_t)(ramp + a);
}

/* Wu's line, at most `level` (1..15); level < 0 erases */
static void line(float x0, float y0, float x1, float y1, uint8_t ramp, int level) {
    const bool steep = fabsf(y1 - y0) > fabsf(x1 - x0);
    if (steep) {
        float t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
    }
    if (x0 > x1) {
        float t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
    }
    const float dx = x1 - x0, g = dx > 0.001f ? (y1 - y0) / dx : 0;
    const int xs = (int)floorf(x0 + 0.5f), xe = (int)floorf(x1 + 0.5f);
    float y = y0 + g * ((float)xs - x0);
    for (int x = xs; x <= xe; x++, y += g) {
        const int iy = (int)floorf(y);
        const float f = y - (float)iy;
        const int a1 = level < 0 ? -1 : (int)((1.0f - f) * (float)level + 0.5f), a2 = level < 0 ? -1 : (int)(f * (float)level + 0.5f);
        if (steep) {
            plot(iy, x, ramp, a1);
            plot(iy + 1, x, ramp, a2);
        } else {
            plot(x, iy, ramp, a1);
            plot(x, iy + 1, ramp, a2);
        }
    }
}

/* the box round the model as projected */
typedef struct {
    int x0, y0, x1, y1;
} box_t;

static box_t bounds(void) {
    float x0 = AX1, y0 = AY1, x1 = AX0, y1 = AY0;
    for (int i = 0; i < nv; i++) {
        x0 = fminf(x0, px[i]), x1 = fmaxf(x1, px[i]);
        y0 = fminf(y0, py[i]), y1 = fmaxf(y1, py[i]);
    }
    const box_t b = {(int)fmaxf(x0 - 2, AX0), (int)fmaxf(y0 - 2, AY0), (int)fminf(x1 + 3, AX1), (int)fminf(y1 + 3, AY1)};
    return b;
}

/* the model turned, in ui_back; the box that changed there */
static box_t frame_draw(float yaw, float pitch) {
    static box_t last;
    if (drawn)
        for (int e = 0; e < ne; e++) line(ox0[e], oy0[e], ox1[e], oy1[e], 0, -1);
    project(yaw, pitch);
    for (int e = 0; e < ne; e++) {
        const int a = ea[e], b = eb[e];
        /* nearer edges brighter: 15 at the front, 7 at the back */
        const float d = (pz[a] + pz[b]) * 0.5f;
        int lv = 12 + (int)(d * 0.12f);
        lv = lv < 7 ? 7 : lv > 15 ? 15 : lv;
        line(px[a], py[a], px[b], py[b], eramp[e], lv);
        ox0[e] = px[a], oy0[e] = py[a], ox1[e] = px[b], oy1[e] = py[b];
    }
    const box_t now = bounds(), was = drawn ? last : now;
    last = now;
    drawn = true;
    const box_t b = {now.x0 < was.x0 ? now.x0 : was.x0, now.y0 < was.y0 ? now.y0 : was.y0,
                     now.x1 > was.x1 ? now.x1 : was.x1, now.y1 > was.y1 ? now.y1 : was.y1};
    return b;
}

/* ---- the page ---- */

static void page(const welcome_ctx_t *c) {
    gfx_target(ui_back);
    gfx_fill(0, 0, GFX_W, GFX_H, C_PAPER);
    /* FRANK CPC in the CPC's letters, the pen's yellow and cyan */
    const int w = pix_width("FRANK CPC", 5), x = GFX_W / 2 - w / 2;
    const int xc = pix_draw(x + 5, 28 + 5, "FRANK ", 5, C_BLACK, NULL, -1);
    pix_draw(xc, 28 + 5, "CPC", 5, C_BLACK, NULL, -1);
    const int x2 = pix_draw(x, 28, "FRANK ", 5, R_CASE + 15, NULL, -1);
    pix_draw(x2, 28, "CPC", 5, R_KEYS + 15, NULL, -1);
    theme_stripe_bar(x, 80, w, 4);
    /* under the model: what it is, MODE 1 */
    char ln[64];
    snprintf(ln, sizeof ln, "%s ON THE RP2350", c->machine);
    pix_draw_center(GFX_W / 2, 392, ln, 2, R_KEYS + 15, NULL, -1);
    if (c->notice) pix_draw_center(GFX_W / 2, 412, c->notice, 2, C_STRIPE, NULL, -1);
    char f[96];
    snprintf(f, sizeof f, "v%s  \xC2\xB7  %s  \xC2\xB7  %s", c->version, c->board, c->clocks);
    text_draw_center(&font_small, GFX_W / 2, 446, f, RAMP_CHROME);
    text_level_max(11);
    text_draw_center(&font_small, GFX_W / 2, 466, "\xC2\xA9 2024-2026 Mikhail Matveev, https://rh1.tech", RAMP_CHROME);
    text_level_max(15);
}

bool welcome_run(const welcome_ctx_t *c) {
    theme_load_palette();
    pal_ramp(R_CASE, 0x000080U, 0xFFFF00U);   /* MODE 1: the paper, the pen */
    pal_ramp(R_KEYS, 0x000080U, 0x00FFFFU);   /* bright cyan */
    pal_ramp(RAMP_CHROME, 0x000080U, 0xFFFF80U);   /* the foot's text on the paper */
    build();
    page(c);
    ui_show(0);
    ui_present();
    ui_input_flush();
    drawn = false;
    bool done = false;
    uint32_t t = ui_hal_ms();
    for (int f = 0; f < FRAMES && !done;) {
        if (ui_input(NULL)) done = true;
        /* a turn in about six seconds, from the front left; a slow nod */
        const float yaw = -0.6f + (float)f * 0.0175f, pitch = 0.42f + 0.08f * sinf((float)f * 0.02f);
        ui_show(f < 16 ? ui_ease_io(f + 1, 16) : 256);
        const box_t b = frame_draw(yaw, pitch);
        ui_hal_wait_vblank();
        ui_copy_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
        /* f in 60ths of a second: a slow frame does not slow the turn */
        const uint32_t now = ui_hal_ms(), n = (now - t + 8) * 60 / 1000;
        f += n ? (int)n : 1;
        t = now;
    }
    ui_fade_out(16);
    return done;
}
