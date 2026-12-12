/*
 * sotn_bm.c - bm Kernel Runner for Native ARM32 Castlevania: SOTN Slice
 *
 * Launches directly into the Forest Entry Cutscene -> Castle Entrance (NO3),
 * loads /sotn/no3_slice.pak from SD card if present (or uses built-in 4bpp art),
 * drives 60 Hz deterministic updates, HDMI scaling, and gothic synth audio.
 */
#include "sotn_game.h"
#include "input.h"
#include "usb/hid.h"
#include "drivers/timer.h"
#include "drivers/watchdog.h"
#include "fs/fat.h"
#include "audio/audio.h"
#include "audio/synth.h"

#include <stdlib.h>
#include <string.h>

/* Large state lives in BSS (never on kernel stack) */
static sotn_vdp_t   s_vdp;
static sotn_world_t s_world;
static sotn_game_t  s_game;
static uint16_t     s_fb[SOTN_SCREEN_W * SOTN_SCREEN_H];

static inline uint32_t rgb565_to_fb32(const framebuffer_t *fb, uint16_t c565)
{
    uint8_t r = (uint8_t)(((c565 >> 11) & 0x1Fu) * 255u / 31u);
    uint8_t g = (uint8_t)(((c565 >> 5)  & 0x3Fu) * 255u / 63u);
    uint8_t b = (uint8_t)((c565 & 0x1Fu) * 255u / 31u);
    return fb_color(fb, r, g, b);
}

static inline uint16_t blend565(uint16_t a, uint16_t b, uint32_t w_b)
{
    uint32_t w_a = 256u - w_b;
    uint32_t r  = (((a >> 11) & 0x1Fu) * w_a + ((b >> 11) & 0x1Fu) * w_b) >> 8;
    uint32_t g  = (((a >> 5)  & 0x3Fu) * w_a + ((b >> 5)  & 0x3Fu) * w_b) >> 8;
    uint32_t bl = ((a & 0x1Fu) * w_a + (b & 0x1Fu) * w_b) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static void blit_scaled_to_fb(framebuffer_t *fb, const uint16_t *src, int src_w, int src_h)
{
    int dst_h = (int)fb->height;
    int dst_w = (dst_h * src_w) / src_h;
    if (dst_w > (int)fb->width) {
        dst_w = (int)fb->width;
        dst_h = (dst_w * src_h) / src_w;
    }
    if (dst_w <= 0 || dst_h <= 0) return;

    int dst_x = ((int)fb->width - dst_w) / 2;
    int dst_y = ((int)fb->height - dst_h) / 2;
    int clamp_w = (dst_w > 2048) ? 2048 : dst_w;

    static int x_idx[2048];
    static uint16_t x_frac[2048];
    static uint16_t row_tmp[2048];

    int exact_int = (dst_h % src_h == 0) && (dst_w % src_w == 0);
    if (exact_int) {
        for (int dx = 0; dx < clamp_w; dx++) x_idx[dx] = (dx * src_w) / dst_w;
        for (int dy = 0; dy < dst_h; dy++) {
            int sy = (dy * src_h) / dst_h;
            const uint16_t *srow = &src[sy * src_w];
            int fy = dst_y + dy;
            if (fb->depth == 16) {
                uint16_t *drow = (uint16_t *)(fb->base + (uint32_t)fy * fb->pitch) + dst_x;
                for (int dx = 0; dx < clamp_w; dx++) drow[dx] = srow[x_idx[dx]];
            } else {
                uint32_t *drow = (uint32_t *)(fb->base + (uint32_t)fy * fb->pitch) + dst_x;
                for (int dx = 0; dx < clamp_w; dx++) drow[dx] = rgb565_to_fb32(fb, srow[x_idx[dx]]);
            }
        }
        return;
    }

    uint32_t step_x = ((uint32_t)(src_w - 1) << 16) / (uint32_t)(dst_w > 1 ? dst_w - 1 : 1);
    uint32_t step_y = ((uint32_t)(src_h - 1) << 16) / (uint32_t)(dst_h > 1 ? dst_h - 1 : 1);
    for (int dx = 0; dx < clamp_w; dx++) {
        uint32_t fx = (uint32_t)dx * step_x;
        int ix = (int)(fx >> 16);
        if (ix >= src_w - 1) { ix = src_w - 2; x_frac[dx] = 256; }
        else x_frac[dx] = (uint16_t)((fx >> 8) & 0xFFu);
        x_idx[dx] = ix;
    }

    for (int dy = 0; dy < dst_h; dy++) {
        uint32_t fy_fp = (uint32_t)dy * step_y;
        int iy = (int)(fy_fp >> 16);
        uint32_t vy = (fy_fp >> 8) & 0xFFu;
        if (iy >= src_h - 1) { iy = src_h - 2; vy = 256; }
        const uint16_t *r0 = &src[iy * src_w];
        const uint16_t *r1 = &src[(iy + 1) * src_w];
        for (int dx = 0; dx < clamp_w; dx++) {
            int ix = x_idx[dx];
            uint16_t p0 = blend565(r0[ix], r0[ix + 1], x_frac[dx]);
            uint16_t p1 = blend565(r1[ix], r1[ix + 1], x_frac[dx]);
            row_tmp[dx] = blend565(p0, p1, vy);
        }
        int fy = dst_y + dy;
        if (fb->depth == 16) {
            uint16_t *drow = (uint16_t *)(fb->base + (uint32_t)fy * fb->pitch) + dst_x;
            for (int dx = 0; dx < clamp_w; dx++) drow[dx] = row_tmp[dx];
        } else {
            uint32_t *drow = (uint32_t *)(fb->base + (uint32_t)fy * fb->pitch) + dst_x;
            for (int dx = 0; dx < clamp_w; dx++) drow[dx] = rgb565_to_fb32(fb, row_tmp[dx]);
        }
    }
}

/* Original dark-baroque synth atmosphere + SFX (zero copyrighted audio) */
static void sotn_audio_setup(void)
{
    audio_reset();
    audio_envelope(0, 8, 28, 120, 40);  /* Bass organ */
    audio_envelope(1, 2, 22, 60, 28);   /* Harpsichord / Pluck arpeggio */
    audio_envelope(2, 1, 14, 0, 12);    /* SFX primary */
    audio_envelope(3, 1, 18, 0, 16);    /* SFX impact / thunder */
}

static void sotn_audio_tick(const sotn_game_t *g, uint32_t *bgm_step)
{
    /* Dark D-minor baroque progression (16 steps, every 12 frames = 150 BPM 8ths) */
    static const uint16_t s_arp_hz[16] = {
        293, 349, 440, 587, 440, 349, 293, 440,
        261, 329, 392, 523, 392, 329, 277, 440
    };
    static const uint16_t s_bass_hz[4] = { 146, 130, 116, 110 };

    if (g->phase == SOTN_PHASE_PLAYING && (g->tick % 12u) == 0u) {
        uint32_t s = (*bgm_step)++ & 15u;
        audio_note(1, (float)s_arp_hz[s], 160, SYNTH_PLUCK, 56);
        if ((s & 3u) == 0u) {
            audio_note(0, (float)s_bass_hz[(s >> 2) & 3u], 620, SYNTH_ORGAN, 68);
        }
    }

    uint32_t sfx = g->frame_sfx;
    if (sfx & SOTN_SFX_THUNDER) {
        audio_note(3, 62.0f, 380, SYNTH_BROWN, 96);
    }
    if (sfx & SOTN_SFX_GATE_SLAM) {
        audio_note(3, 74.0f, 240, SYNTH_NOISE, 110);
        audio_note(2, 98.0f, 180, SYNTH_TRIANGLE, 90);
    }
    if (sfx & SOTN_SFX_SLASH) {
        audio_note(2, 740.0f, 80, SYNTH_NOISE, 78);
    }
    if (sfx & SOTN_SFX_BACKDASH) {
        audio_note(2, 420.0f, 95, SYNTH_PINK, 64);
    }
    if (sfx & SOTN_SFX_JUMP) {
        audio_note(2, 310.0f, 70, SYNTH_TRIANGLE, 64);
    }
    if (sfx & SOTN_SFX_LAND) {
        audio_note(3, 105.0f, 45, SYNTH_BROWN, 60);
    }
    if (sfx & SOTN_SFX_FOOTSTEP) {
        audio_note(3, 140.0f, 22, SYNTH_BROWN, 28);
    }
    if (sfx & SOTN_SFX_CANDLE_BREAK) {
        audio_note(2, 920.0f, 65, SYNTH_METAL, 86);
    }
    if (sfx & SOTN_SFX_HEART) {
        audio_note(2, 880.0f, 75, SYNTH_SINE, 82);
    }
}

void sotn_demo(framebuffer_t *fb)
{
    if (!fb || !fb->base) return;

    fb_fill_rect(fb, 0, 0, fb->width, fb->height, fb_color(fb, 0, 0, 0));

    sotn_assets_init_fallback(&s_vdp, &s_world);
    /* /bmz/sotn.bmz first: the bridge sends 8.3 names only */
    static const char *const pak_paths[3] = { "/bmz/sotn.bmz", "/bmz/sotn_sles.bmz", "/sotn/no3_slice.pak" };
    for (int p = 0; p < 3; p++) {
        fat_entry_t pak_entry;
        if (fat_find(pak_paths[p], &pak_entry) == 0 && pak_entry.size > 0 && pak_entry.size <= (1024u * 1024u)) {
            uint8_t *pak_buf = NULL;
            size_t pak_len = 0;
            if (fat_load(&pak_entry, &pak_buf, &pak_len) == 0 && pak_buf) {
                int rc = sotn_assets_load_pak2_mem(&s_vdp, &s_world, pak_buf, pak_len);
                free(pak_buf);
                if (rc == 0) break;
            }
        }
    }

    sotn_game_init(&s_game, &s_vdp, &s_world);

    while (input_remote_getc() >= 0) {}
    while (hid_getc() >= 0) {}
    sotn_audio_setup();

    uint32_t bgm_step = 0;
    int remote_dir = 0;
    int remote_hold = 0;

    for (;;) {
        uint32_t t0 = timer_ticks();
        watchdog_pet();

        int quit = 0;
        uint32_t pad_out[INPUT_PLAYERS];
        int local_player = -1;
        uint32_t pad = input_players(pad_out, 1, &quit, &local_player);
        if (quit) break;
        while (hid_getc() >= 0) {}

        uint32_t btn = 0;
        if (pad & HID_LEFT)  btn |= SOTN_BTN_LEFT;
        if (pad & HID_RIGHT) btn |= SOTN_BTN_RIGHT;
        if (pad & HID_UP)    btn |= SOTN_BTN_UP;
        if (pad & HID_DOWN)  btn |= SOTN_BTN_DOWN;
        if (pad & HID_A)     btn |= SOTN_BTN_JUMP;
        if (pad & (HID_B | HID_X)) btn |= SOTN_BTN_ATTACK;
        if (pad & (HID_L1 | HID_R1 | HID_Y)) btn |= SOTN_BTN_BACKDASH;
        if (pad & HID_START)  btn |= SOTN_BTN_START;
        if (pad & HID_SELECT) btn |= SOTN_BTN_SELECT;
        if ((pad & HID_SELECT) && (pad & HID_UP)) btn |= SOTN_BTN_REPLAY;

        /* USB / BT keyboard mappings */
        if (hid_usage_held(0x50) || hid_usage_held(0x04) || hid_usage_held(0x5C)) btn |= SOTN_BTN_LEFT;
        if (hid_usage_held(0x4F) || hid_usage_held(0x07) || hid_usage_held(0x5E)) btn |= SOTN_BTN_RIGHT;
        if (hid_usage_held(0x52) || hid_usage_held(0x1A) || hid_usage_held(0x60)) btn |= SOTN_BTN_UP;
        if (hid_usage_held(0x51) || hid_usage_held(0x16) || hid_usage_held(0x5A)) btn |= SOTN_BTN_DOWN;

        if (hid_usage_held(0x2C) || hid_usage_held(0x1D) || hid_usage_held(0x12)) btn |= SOTN_BTN_JUMP;     /* Space / Z / O */
        if (hid_usage_held(0x1B) || hid_usage_held(0x0D) || hid_usage_held(0x13)) btn |= SOTN_BTN_ATTACK;   /* X / J / P */
        if (hid_usage_held(0xE1) || hid_usage_held(0x0E) || hid_usage_held(0x36)) btn |= SOTN_BTN_BACKDASH; /* LShift / K / , */
        if (hid_usage_held(0x28) || hid_usage_held(0x37))                         btn |= SOTN_BTN_START;    /* Enter / . */
        if (hid_usage_held(0x2B)) btn |= SOTN_BTN_SELECT; /* Tab */
        if (hid_usage_held(0x15)) btn |= SOTN_BTN_REPLAY; /* R */

        /* UART / QEMU serial input support */
        int ch;
        while ((ch = input_remote_getc()) >= 0) {
            if (ch == 'q' || ch == 'Q' || ch == 0x1B) { quit = 1; break; }
            if (ch == 'a' || ch == 'A') { remote_dir = -1; remote_hold = 6; }
            else if (ch == 'd' || ch == 'D') { remote_dir = 1; remote_hold = 6; }
            else if (ch == 's' || ch == 'S') btn |= SOTN_BTN_DOWN;
            else if (ch == ' ' || ch == 'z' || ch == 'o') btn |= SOTN_BTN_JUMP;
            else if (ch == 'x' || ch == 'j' || ch == 'p') btn |= SOTN_BTN_ATTACK;
            else if (ch == 'k' || ch == ',') btn |= SOTN_BTN_BACKDASH;
            else if (ch == '\r' || ch == '\n' || ch == '.') btn |= SOTN_BTN_START;
            else if (ch == '\t') btn |= SOTN_BTN_SELECT;
            else if (ch == 'r' || ch == 'R') btn |= SOTN_BTN_REPLAY;
        }
        if (quit) break;

        if (!(btn & (SOTN_BTN_LEFT | SOTN_BTN_RIGHT)) && remote_hold > 0) {
            btn |= (remote_dir < 0) ? SOTN_BTN_LEFT : SOTN_BTN_RIGHT;
            remote_hold--;
        }

        sotn_game_step(&s_game, btn);
        sotn_audio_tick(&s_game, &bgm_step);
        sotn_game_render(&s_game, s_fb);
        s_game.last_frame_us = timer_ticks() - t0;

        blit_scaled_to_fb(fb, s_fb, SOTN_SCREEN_W, SOTN_SCREEN_H);

        while ((timer_ticks() - t0) < 16667u) {
            /* 60 Hz pace on 1 MHz hardware timer */
        }
    }

    while (hid_getc() >= 0) {}
    audio_reset();
}
