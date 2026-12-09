/*
 * nes_ppu.c - Native Software PPU & Didactic Demo for Bare-Metal ARM1176 (bm)
 *
 * Didactic overview:
 *   This file implements a native software replacement for the NES 2C02 PPU.
 *   Instead of emulating 2C02 scanline timing or $2000-$2007 I/O registers,
 *   the game writes directly into plain C structs (nes_ppu_t), and at 60 Hz
 *   nes_ppu_render_frame() composites the scene into a 256x240 RGB565 buffer.
 *
 * Pattern table layout in SMB1 (NROM-256, PPUCTRL = $10):
 *   - Tiles   0..255 ($0000-$0FFF): Sprite Pattern Table (Mario, Goomba, etc.)
 *   - Tiles 256..511 ($1000-$1FFF): Background Pattern Table (ground, bricks, sky)
 *
 *   (This matches the actual instruction `LDA #$10 / STA $2000` at $8002
 *   in the disassembled RESET vector of super_mario_bros.nes.)
 */

#include "nes_ppu.h"
#include "nes_chr.h"
#include "nes_level.h"
#include "nes_entities.h"
#include "nes_smb_data.h"
#include "input.h"
#include "usb/hid.h"
#include "drivers/timer.h"
#include "drivers/watchdog.h"
#include "audio/audio.h"

#include <string.h>

/* SMB1 PPU pattern table offsets: sprites at 0, background at +256 */
#define CHR_SP_BASE  0u
#define CHR_BG_BASE  256u

/* ----------------------------------------------------------------------------
 * Helper: convert 16-bit RGB565 pixel to 32-bit XRGB8888 for bm's 32bpp console
 * framebuffer, respecting fb->is_rgb.
 * -------------------------------------------------------------------------- */
static inline uint32_t rgb565_to_fb32(const framebuffer_t *fb, uint16_t c565)
{
    uint8_t r = (uint8_t)(((c565 >> 11) & 0x1F) * 255 / 31);
    uint8_t g = (uint8_t)(((c565 >> 5)  & 0x3F) * 255 / 63);
    uint8_t b = (uint8_t)((c565 & 0x1F) * 255 / 31);
    return fb_color(fb, r, g, b);
}

/* ----------------------------------------------------------------------------
 * nes_ppu_init
 *   Initializes the NativePPU with classic SMB1 World 1-1 palettes:
 *   - Sky blue ($22) as universal background color.
 *   - Ground/brick brown/tan, pipe green, question block gold.
 *   - Mario red/brown/skin sprite palette.
 * -------------------------------------------------------------------------- */
void nes_ppu_init(nes_ppu_t *ppu)
{
    memset(ppu, 0, sizeof(*ppu));

    /* Fill both nametables with blank sky tile (0x24 in BG table) */
    memset(ppu->nametable, 0x24, sizeof(ppu->nametable));

    /* Hide all 64 OAM sprites off-screen (y >= 240) */
    for (int i = 0; i < 64; i++) {
        ppu->oam[i].y = 0xF8;
    }

    /* Background palettes (indices into nes_master_pal[64]) */
    ppu->pal_bg[0][0] = 0x22; /* Sky blue (universal BG color) */
    ppu->pal_bg[0][1] = 0x2A; /* Pipe/bush bright green */
    ppu->pal_bg[0][2] = 0x1A; /* Pipe/bush dark green */
    ppu->pal_bg[0][3] = 0x0F; /* Black */

    ppu->pal_bg[1][0] = 0x22; /* Sky blue */
    ppu->pal_bg[1][1] = 0x36; /* Ground/brick highlight */
    ppu->pal_bg[1][2] = 0x17; /* Ground/brick brown */
    ppu->pal_bg[1][3] = 0x0F; /* Black */

    ppu->pal_bg[2][0] = 0x22; /* Sky blue */
    ppu->pal_bg[2][1] = 0x30; /* White */
    ppu->pal_bg[2][2] = 0x21; /* Cloud blue */
    ppu->pal_bg[2][3] = 0x0F; /* Black */

    ppu->pal_bg[3][0] = 0x22; /* Sky blue */
    ppu->pal_bg[3][1] = 0x27; /* ?-block gold */
    ppu->pal_bg[3][2] = 0x17; /* ?-block shadow */
    ppu->pal_bg[3][3] = 0x0F; /* Black */

    /* Sprite palettes */
    ppu->pal_sp[0][0] = 0x22; /* Transparent (color 0 is never drawn for sprites) */
    ppu->pal_sp[0][1] = 0x16; /* Mario red */
    ppu->pal_sp[0][2] = 0x27; /* Mario skin / overalls highlight */
    ppu->pal_sp[0][3] = 0x18; /* Mario brown hair/shoes */

    ppu->pal_sp[1][0] = 0x22;
    ppu->pal_sp[1][1] = 0x30; /* White */
    ppu->pal_sp[1][2] = 0x27; /* Gold/coin */
    ppu->pal_sp[1][3] = 0x17; /* Brown */

    ppu->pal_sp[2][0] = 0x22;
    ppu->pal_sp[2][1] = 0x2A; /* Koopa green */
    ppu->pal_sp[2][2] = 0x30; /* White */
    ppu->pal_sp[2][3] = 0x0F; /* Black */

    ppu->pal_sp[3][0] = 0x22;
    ppu->pal_sp[3][1] = 0x0F; /* Goomba black eyes/shoes */
    ppu->pal_sp[3][2] = 0x36; /* Goomba peach face/stem */
    ppu->pal_sp[3][3] = 0x17; /* Goomba brown cap */
}

/*
 * Helper: look up the 2-bit attribute palette (0..3) for tile (tx, ty)
 * inside nametable `nt` (0 or 1).
 * On the NES, 1 attribute byte covers a 4x4 tile (32x32 px) area, split into
 * four 2x2 tile quadrants: bits [1:0]=TL, [3:2]=TR, [5:4]=BL, [7:6]=BR.
 */
static inline uint8_t get_attr_pal(const nes_ppu_t *ppu, int nt, int tx, int ty)
{
    int attr_idx = (ty >> 2) * 8 + (tx >> 2);
    uint8_t byte = ppu->attr[nt][attr_idx];
    int shift = ((ty & 2) << 1) | (tx & 2);
    return (uint8_t)((byte >> shift) & 0x03);
}

/* ----------------------------------------------------------------------------
 * nes_ppu_render_frame
 *   Composites the 256x240 frame into `out_rgb565` (stride = 256 * 2 bytes):
 *     1. Background pass: draws visible tiles across the 2 horizontal
 *        nametables, applying `split_y` so rows above split_y stay fixed
 *        (status bar) while rows below scroll by `scroll_x`.
 *     2. Sprite pass: draws the 64 OAM sprites with H/V flip and color-0
 *        transparency.
 * -------------------------------------------------------------------------- */
void nes_ppu_render_frame(const nes_ppu_t *ppu, uint16_t *out_rgb565)
{
    /* Pre-resolve the 4 BG palettes into RGB565 for fast lookup in ASM */
    uint16_t bg_pal565[4][4];
    for (int p = 0; p < 4; p++) {
        for (int c = 0; c < 4; c++) {
            uint8_t idx = (c == 0) ? ppu->pal_bg[0][0] : ppu->pal_bg[p][c];
            bg_pal565[p][c] = nes_master_pal[idx & 0x3F];
        }
    }

    /* --- Pass 1: Background Nametables --- */
    for (int ty = 0; ty < NES_TILE_ROWS; ty++) {
        int py = ty * 8;
        /*
         * Didactic note:
         * On the NES, SMB1 uses "Sprite 0 Hit" to freeze the top status bar
         * while scrolling the level below. Here, a single conditional suffices!
         */
        uint16_t sx = (py < ppu->split_y) ? 0 : ppu->scroll_x;
        int fine_x = sx & 7;
        int start_col = (sx >> 3) & 63;

        /* Fast path: when fine_x == 0, every 8x8 tile is byte-aligned on X,
         * so we can call our ARMv6 assembly blitter directly! */
        if (fine_x == 0) {
            for (int col = 0; col < NES_TILE_COLS; col++) {
                int vcol = (start_col + col) & 63;
                int nt = (vcol >> 5) & 1;
                int tx = vcol & 31;
                uint8_t tile_id = ppu->nametable[nt][ty * NES_TILE_COLS + tx];
                uint8_t pal_id = get_attr_pal(ppu, nt, tx, ty);

                uint16_t *dst = out_rgb565 + py * NES_SCREEN_W + col * 8;
                nes_asm_draw_bg_tile_8x8(
                    dst,
                    NES_SCREEN_W * sizeof(uint16_t),
                    nes_chr_tiles[CHR_BG_BASE + tile_id],
                    bg_pal565[pal_id]
                );
            }
        } else {
            /* Fine-scroll path: 1..7 px horizontal offset, accelerated via ARMv6 ASM spans */
            for (int row = 0; row < 8; row++) {
                uint16_t *dst_row = out_rgb565 + (py + row) * NES_SCREEN_W;
                int x_out = 0;
                for (int col = 0; col <= NES_TILE_COLS; col++) {
                    int vcol = (start_col + col) & 63;
                    int nt = (vcol >> 5) & 1;
                    int tx = vcol & 31;
                    uint8_t tile_id = ppu->nametable[nt][ty * NES_TILE_COLS + tx];
                    uint8_t pal_id = get_attr_pal(ppu, nt, tx, ty);
                    int start_lx = (col == 0) ? fine_x : 0;
                    int count = 8 - start_lx;
                    if (x_out + count > NES_SCREEN_W) count = NES_SCREEN_W - x_out;
                    if (count > 0) {
                        nes_asm_draw_bg_span(
                            dst_row + x_out,
                            &nes_chr_tiles[CHR_BG_BASE + tile_id][row * 8 + start_lx],
                            bg_pal565[pal_id],
                            (uint32_t)count
                        );
                        x_out += count;
                    }
                }
            }
        }
    }

    /* --- Pass 2: OAM Sprites (64 entries, drawn back-to-front) --- */
    uint16_t sky_col = nes_master_pal[ppu->pal_bg[0][0] & 0x3F];
    for (int i = 63; i >= 0; i--) {
        const nes_oam_entry_t *s = &ppu->oam[i];
        if (s->y >= NES_SCREEN_H) continue;

        uint8_t pal_id = s->attr & NES_OAM_PAL_MASK;
        int flip_h = (s->attr & NES_OAM_FLIP_H) != 0;
        int flip_v = (s->attr & NES_OAM_FLIP_V) != 0;
        int behind_bg = (s->attr & NES_OAM_BEHIND_BG) != 0;
        const uint8_t *tile_px = nes_chr_tiles[CHR_SP_BASE + s->tile];

        for (int ry = 0; ry < 8; ry++) {
            int dy = s->y + ry;
            if (dy >= NES_SCREEN_H) break;
            int sy = flip_v ? (7 - ry) : ry;

            for (int rx = 0; rx < 8; rx++) {
                int dx = s->x + rx;
                if (dx >= NES_SCREEN_W) break;
                int sx_px = flip_h ? (7 - rx) : rx;

                uint8_t c = tile_px[sy * 8 + sx_px];
                if (c == 0) continue; /* Color 0 is transparent for sprites */

                uint16_t *dst = &out_rgb565[dy * NES_SCREEN_W + dx];
                if (behind_bg && *dst != sky_col) continue;

                *dst = nes_master_pal[ppu->pal_sp[pal_id][c] & 0x3F];
            }
        }
    }
}

/*
 * Helper: blit a 256x240 RGB565 buffer onto bm's framebuffer (16bpp or 32bpp).
 */
static void blit_rgb565_to_fb(framebuffer_t *fb, int dst_x, int dst_y,
                              const uint16_t *src, int w, int h)
{
    for (int y = 0; y < h; y++) {
        int fy = dst_y + y;
        if (fy < 0 || (uint32_t)fy >= fb->height) continue;

        if (fb->depth == 16) {
            uint16_t *row = (uint16_t *)(fb->base + (uint32_t)fy * fb->pitch);
            for (int x = 0; x < w; x++) {
                int fx = dst_x + x;
                if (fx >= 0 && (uint32_t)fx < fb->width) {
                    row[fx] = src[y * w + x];
                }
            }
        } else {
            uint32_t *row = (uint32_t *)(fb->base + (uint32_t)fy * fb->pitch);
            for (int x = 0; x < w; x++) {
                int fx = dst_x + x;
                if (fx >= 0 && (uint32_t)fx < fb->width) {
                    row[fx] = rgb565_to_fb32(fb, src[y * w + x]);
                }
            }
        }
    }
}

/*
 * Helper: render all 512 original CHR-ROM tiles in a 32x16 grid (256x128 px)
 * onto the framebuffer for direct visual comparison/testing.
 * Top 8 rows (tiles 0..255) = Sprite Pattern Table (Mario palette).
 * Bottom 8 rows (tiles 256..511) = BG Pattern Table (Ground/Brick palette).
 */
static void draw_chr_sheet(framebuffer_t *fb, int dst_x, int dst_y,
                           const nes_ppu_t *ppu)
{
    static uint16_t sheet_buf[256 * 128];
    for (int tid = 0; tid < 512; tid++) {
        int gx = (tid & 31) * 8;
        int gy = (tid >> 5) * 8;
        const uint8_t *pal_idx = (tid < 256) ? ppu->pal_sp[0] : ppu->pal_bg[1];
        uint16_t pal4[4];
        for (int c = 0; c < 4; c++) {
            uint8_t idx = (c == 0) ? 0x0F : pal_idx[c]; /* Black BG for sheet */
            pal4[c] = nes_master_pal[idx & 0x3F];
        }
        nes_asm_draw_bg_tile_8x8(
            &sheet_buf[gy * 256 + gx],
            256 * sizeof(uint16_t),
            nes_chr_tiles[tid],
            pal4
        );
    }
    blit_rgb565_to_fb(fb, dst_x, dst_y, sheet_buf, 256, 128);
}

/*
 * Helper: write an ASCII string into nametable `nt` at (tx, ty) using SMB1's
 * original CHR-ROM font tiles ('0'..'9' -> 0x00..0x09, 'A'..'Z' -> 0x0A..0x23).
 */
static void nt_puts(nes_ppu_t *ppu, int nt, int tx, int ty, const char *s)
{
    for (int i = 0; s[i] && (tx + i) < NES_TILE_COLS; i++) {
        char c = s[i];
        uint8_t tile = 0x24; /* blank sky */
        if (c >= '0' && c <= '9')      tile = (uint8_t)(c - '0');
        else if (c >= 'A' && c <= 'Z') tile = (uint8_t)(0x0A + (c - 'A'));
        else if (c == '-')             tile = 0x28;
        else if (c == '*')             tile = 0x29;
        ppu->nametable[nt][ty * NES_TILE_COLS + tx + i] = tile;
    }
}

static void hud_update(nes_ppu_t *ppu, uint32_t score, uint32_t coins,
                       int world, int stage, int timer_sec, int lives)
{
    char buf[12];
    nt_puts(ppu, 0, 2, 1, "MARIO");
    for (int k = 5; k >= 0; k--) {
        buf[k] = (char)('0' + (score % 10));
        score /= 10;
    }
    buf[6] = 0;
    nt_puts(ppu, 0, 2, 2, buf);

    buf[0] = '*';
    buf[1] = (char)('0' + ((coins / 10) % 10));
    buf[2] = (char)('0' + (coins % 10));
    buf[3] = 0;
    nt_puts(ppu, 0, 10, 2, buf);

    nt_puts(ppu, 0, 16, 1, "WORLD");
    buf[0] = (char)('0' + (world % 10));
    buf[1] = '-';
    buf[2] = (char)('0' + (stage % 10));
    buf[3] = 0;
    nt_puts(ppu, 0, 17, 2, buf);

    nt_puts(ppu, 0, 24, 1, "TIME");
    buf[0] = (char)('0' + ((timer_sec / 100) % 10));
    buf[1] = (char)('0' + ((timer_sec / 10) % 10));
    buf[2] = (char)('0' + (timer_sec % 10));
    buf[3] = 0;
    nt_puts(ppu, 0, 25, 2, buf);
    (void)lives;
}

static void nes_ppu_set_area_palette(nes_ppu_t *ppu, nes_area_type_t area)
{
    uint8_t sky = 0x22;
    if (area == AREA_UNDERGROUND || area == AREA_CASTLE) sky = 0x0F;
    else if (area == AREA_UNDERWATER) sky = 0x21;

    for (int p = 0; p < 4; p++) ppu->pal_bg[p][0] = sky;
    if (area == AREA_UNDERGROUND) {
        ppu->pal_bg[1][1] = 0x2C; ppu->pal_bg[1][2] = 0x1C; ppu->pal_bg[1][3] = 0x0F;
    } else if (area == AREA_CASTLE) {
        ppu->pal_bg[1][1] = 0x30; ppu->pal_bg[1][2] = 0x10; ppu->pal_bg[1][3] = 0x00;
    } else {
        ppu->pal_bg[1][1] = 0x36; ppu->pal_bg[1][2] = 0x17; ppu->pal_bg[1][3] = 0x0F;
    }
}

typedef struct {
    int world, stage;
    uint8_t area_idx;
    nes_area_type_t type;
} nes_stage_def_t;

/* Complete 32-level progression (Worlds 1-1 .. 8-4) using all 26 extracted areas */
#define NES_NUM_STAGES 32
static const nes_stage_def_t s_stages[NES_NUM_STAGES] = {
    { 1, 1,  6, AREA_OVERWORLD   }, { 1, 2, 21, AREA_UNDERGROUND }, { 1, 3, 14, AREA_OVERWORLD   }, { 1, 4, 25, AREA_CASTLE      },
    { 2, 1,  7, AREA_OVERWORLD   }, { 2, 2,  0, AREA_UNDERWATER  }, { 2, 3, 19, AREA_OVERWORLD   }, { 2, 4, 24, AREA_CASTLE      },
    { 3, 1,  8, AREA_OVERWORLD   }, { 3, 2,  9, AREA_OVERWORLD   }, { 3, 3,  3, AREA_OVERWORLD   }, { 3, 4, 25, AREA_CASTLE      },
    { 4, 1, 10, AREA_OVERWORLD   }, { 4, 2, 22, AREA_UNDERGROUND }, { 4, 3,  5, AREA_OVERWORLD   }, { 4, 4, 24, AREA_CASTLE      },
    { 5, 1, 11, AREA_OVERWORLD   }, { 5, 2, 12, AREA_OVERWORLD   }, { 5, 3, 13, AREA_OVERWORLD   }, { 5, 4, 25, AREA_CASTLE      },
    { 6, 1, 15, AREA_OVERWORLD   }, { 6, 2, 16, AREA_OVERWORLD   }, { 6, 3, 17, AREA_OVERWORLD   }, { 6, 4, 24, AREA_CASTLE      },
    { 7, 1, 18, AREA_OVERWORLD   }, { 7, 2,  1, AREA_UNDERWATER  }, { 7, 3, 20, AREA_OVERWORLD   }, { 7, 4, 25, AREA_CASTLE      },
    { 8, 1,  4, AREA_OVERWORLD   }, { 8, 2, 23, AREA_UNDERGROUND }, { 8, 3,  2, AREA_OVERWORLD   }, { 8, 4, 25, AREA_CASTLE      },
};

/* ----------------------------------------------------------------------------
 * nes_ppu_demo
 *   60 Hz interactive loop on bm's framebuffer:
 *     - Fixed status bar at top (split_y = 32, no Sprite 0 Hit needed!)
 *     - Scrollable 2-nametable scene (512 px wide) with original SMB1 tiles
 *     - Playable Small Mario using ARMv6 ASM physics (move_x + apply_gravity)
 *     - Full 512-tile original CHR-ROM sheet on the right for visual testing
 *   Controls: Left/Right or A/D to walk, Space/W/Button-A to jump, Esc/Q to exit.
 * -------------------------------------------------------------------------- */
void nes_ppu_demo(framebuffer_t *fb)
{
    static uint16_t nes_fb[NES_SCREEN_W * NES_SCREEN_H];
    nes_ppu_t ppu;
    nes_ppu_init(&ppu);

    /* Freeze top 32 pixels (rows 0..3) as status bar; scroll everything below */
    ppu.split_y = 32;
    ppu.pal_bg[2][1] = 0x30; /* White text on sky blue */
    for (int tx = 0; tx < 32; tx += 2) {
        ppu.attr[0][tx >> 2] = 0xAA; /* Palette 2 for top status bar */
    }

    /* Clear bm console framebuffer to dark slate */
    fb_fill_rect(fb, 0, 0, fb->width, fb->height, fb_color(fb, 20, 24, 34));

    /* Decode initial stage (World 1-1) */
    static nes_level_t lvl;
    static nes_entity_mgr_t ents;
    int stage_idx = 0;
    nes_level_decode_area(&lvl, smb_all_areas[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
    nes_ppu_set_area_palette(&ppu, s_stages[stage_idx].type);
    nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);

    /* Stream the first 18 metatile columns (288 px) into NativePPU */
    for (int c = 0; c < 18; c++) {
        nes_level_stream_col(&lvl, &ppu, c);
    }
    int last_streamed_col = 17;

    /* Draw the 512-tile original CHR-ROM reference sheet once on the right */
    if (fb->width >= 560) {
        draw_chr_sheet(fb, 300, 40, &ppu);
    }

    /* Mario state in 24.8 fixed point */
    int32_t pos_x = (48 << 8);
    int32_t vel_x = 0;
    nes_player_phys_t mario_y = { .pos_y = (192 << 8), .vel_y = 0 };
    int on_ground = 1;
    int facing_left = 0;
    uint32_t frame = 0;
    uint32_t score = 0;
    uint32_t coins = 0;
    int timer_sec = 400;
    int lives = 3;
    int is_big = 0;
    int invuln = 0;
    int star_timer = 0;
    int game_state = 0; /* 0 = TITLE, 1 = PLAYING, 2 = GAME_OVER */
    int max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
    if (max_scroll_x < 0) max_scroll_x = 0;
    int cam_x = 0;
    hud_update(&ppu, score, coins, 1, 1, timer_sec, lives);
    nt_puts(&ppu, 0, 7,  7, "SUPER MARIO BROS");
    nt_puts(&ppu, 0, 9,  9, "1 PLAYER GAME");
    nt_puts(&ppu, 0, 8, 11, "PRESS SPACE OR A");

    /* Serial remote input state (holds direction for a few frames per keypress) */
    int remote_dir = 0;
    int remote_hold = 0;

    for (;;) {
        uint32_t t0 = timer_ticks();
        watchdog_pet();

        int quit = 0;
        uint32_t btn = input_buttons(&quit);
        if (quit) break;

        int dir = 0;
        int jump = 0;
        if (btn & HID_LEFT)  dir -= 1;
        if (btn & HID_RIGHT) dir += 1;
        if (btn & (HID_A | HID_UP)) jump = 1;

        /* Also accept UART / QEMU serial keys for headless/remote testing */
        int ch;
        int next_stage = 0;
        int shoot_fire = (btn & HID_B) != 0;
        int enter_pipe = (btn & HID_DOWN) != 0;
        int any_action = (btn & (HID_A | HID_B | HID_START | HID_LEFT | HID_RIGHT | HID_UP)) != 0;
        while ((ch = input_remote_getc()) >= 0) {
            if (ch == 'q' || ch == 'Q' || ch == 0x1B) { quit = 1; break; }
            if (ch == 'a' || ch == 'A') { remote_dir = -1; remote_hold = 12; any_action = 1; }
            if (ch == 'd' || ch == 'D') { remote_dir =  1; remote_hold = 12; any_action = 1; }
            if (ch == 'w' || ch == 'W' || ch == ' ') { jump = 1; any_action = 1; }
            if (ch == 's' || ch == 'S') { enter_pipe = 1; }
            if (ch == 'f' || ch == 'F') { shoot_fire = 1; any_action = 1; }
            if (ch == '\r' || ch == '\n') any_action = 1;
            if (ch == 'n' || ch == 'N') next_stage = 1;
        }
        if (quit) break;

        if (game_state == 0) {
            /* Title Screen: wait for Start/Space/Move to begin */
            if (any_action || next_stage) {
                game_state = 1;
                for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
            }
        } else if (game_state == 2) {
            /* Game Over: wait for keypress to restart */
            if (any_action) {
                lives = 3; score = 0; coins = 0; timer_sec = 400; is_big = 0;
                stage_idx = 0; game_state = 1;
                nes_level_decode_area(&lvl, smb_all_areas[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
                nes_ppu_set_area_palette(&ppu, s_stages[stage_idx].type);
                nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
                last_streamed_col = 17;
            }
        }

        if (game_state != 1) {
            /* Render static Title/Game Over frame without advancing physics */
            uint8_t my = (uint8_t)(mario_y.pos_y >> 8);
            uint8_t mx = (uint8_t)((pos_x >> 8) - cam_x);
            ppu.oam[0] = (nes_oam_entry_t){ .y = my,     .tile = 0x32, .attr = 0, .x = mx };
            ppu.oam[1] = (nes_oam_entry_t){ .y = my,     .tile = 0x33, .attr = 0, .x = mx + 8 };
            ppu.oam[2] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x34, .attr = 0, .x = mx };
            ppu.oam[3] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x35, .attr = 0, .x = mx + 8 };
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_rgb565_to_fb(fb, 16, 40, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < 16667u) {}
            continue;
        }

        if (next_stage) {
            stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
            nes_level_decode_area(&lvl, smb_all_areas[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
            nes_ppu_set_area_palette(&ppu, s_stages[stage_idx].type);
            nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
            pos_x = (48 << 8); vel_x = 0; cam_x = 0;
            mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
            for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
            last_streamed_col = 17;
        }

        if (dir == 0 && remote_hold > 0) {
            dir = remote_dir;
            remote_hold--;
        }
        if (dir < 0) facing_left = 1;
        else if (dir > 0) facing_left = 0;

        /* Jump / Swim impulse */
        int is_water = (s_stages[stage_idx].type == AREA_UNDERWATER);
        if (jump && (on_ground || is_water)) {
            mario_y.vel_y = is_water ? -(0x0220) : -(0x0380);
            on_ground = 0;
            audio_note(0, is_water ? 330.0f : 392.0f, 85, 1, 90);
        }

        /* Shoot fireball if Fire Mario (is_big == 2) */
        static uint32_t last_fire_frame = 0;
        if (shoot_fire && is_big == 2 && (frame - last_fire_frame) >= 12u) {
            last_fire_frame = frame;
            nes_entities_spawn_fireball(&ents, (pos_x >> 8) + (facing_left ? -4 : 12),
                                        (mario_y.pos_y >> 8) - 8, facing_left);
            audio_note(0, 620.0f, 45, 1, 85);
        }

        /* Update X physics (walk vs B-run) + horizontal tile collision */
        int run_held = (btn & HID_B) != 0;
        nes_asm_player_move_x(&pos_x, &vel_x, dir, run_held);
        int32_t max_px = (lvl.width_cols * 16 - 16) << 8;
        if (pos_x > max_px) { pos_x = max_px; vel_x = 0; }
        {
            int px = pos_x >> 8;
            int py = mario_y.pos_y >> 8;
            int r_top = (py + 2 - 32) >> 4;
            int r_bot = (py + 14 - 32) >> 4;
            if (vel_x > 0) {
                int c_right = (px + 13) >> 4;
                if (nes_level_is_solid(&lvl, c_right, r_top) ||
                    nes_level_is_solid(&lvl, c_right, r_bot)) {
                    pos_x = ((c_right * 16) - 14) << 8;
                    vel_x = 0;
                }
            } else if (vel_x < 0) {
                int c_left = (px + 2) >> 4;
                if (nes_level_is_solid(&lvl, c_left, r_top) ||
                    nes_level_is_solid(&lvl, c_left, r_bot)) {
                    pos_x = ((c_left + 1) * 16 - 2) << 8;
                    vel_x = 0;
                }
            }
        }

        /* Update Y physics (variable-height jump) + vertical tile collision */
        nes_asm_player_apply_gravity(&mario_y, jump);
        if (is_water && mario_y.vel_y > 0x0140) mario_y.vel_y = 0x0140; /* Water drag */
        on_ground = 0;
        {
            int px = pos_x >> 8;
            int py = mario_y.pos_y >> 8;
            int c_l = (px + 3) >> 4;
            int c_r = (px + 12) >> 4;

            if (mario_y.vel_y >= 0) {
                /* Falling: check feet */
                int r_foot = (py + 16 - 32) >> 4;
                if (nes_level_is_solid(&lvl, c_l, r_foot) ||
                    nes_level_is_solid(&lvl, c_r, r_foot)) {
                    mario_y.pos_y = ((r_foot * 16 + 32) - 16) << 8;
                    mario_y.vel_y = 0;
                    on_ground = 1;
                } else if (py >= NES_SCREEN_H) {
                    /* Fell in pit: respawn at start of 1-1 */
                    pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                    mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                    for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
                    last_streamed_col = 17;
                }
            } else {
                /* Jumping up: check head (16px taller when Big Mario!) and bump blocks */
                int head_py = is_big ? (py - 16) : py;
                int r_head = (head_py - 32) >> 4;
                int hit_col = -1;
                if (nes_level_is_solid(&lvl, c_l, r_head)) hit_col = c_l;
                else if (nes_level_is_solid(&lvl, c_r, r_head)) hit_col = c_r;

                if (hit_col >= 0 && r_head >= 0 && r_head < NES_LEVEL_ROWS) {
                    uint8_t mt = lvl.grid[r_head][hit_col];
                    if (mt == MT_QBLOCK_COIN || mt == MT_QBLOCK_MUSH) {
                        nes_level_set_tile(&lvl, hit_col, r_head, MT_QBLOCK_USED);
                        nes_level_stream_col(&lvl, &ppu, hit_col);
                        int pkind = (mt == MT_QBLOCK_MUSH) ? (is_big >= 1 ? 2 : 1) : 0;
                        nes_entities_spawn_powerup(&ents, hit_col, r_head - 1, pkind);
                        if (mt == MT_QBLOCK_COIN) {
                            coins++;
                            score += 200;
                            audio_note(1, 987.77f, 65, 1, 100); /* Coin B5 */
                        } else {
                            audio_note(1, 523.25f, 90, 1, 100); /* Powerup C5 */
                        }
                    } else if (mt == MT_BRICK && is_big) {
                        /* Big Mario breaks bricks! */
                        nes_level_set_tile(&lvl, hit_col, r_head, MT_EMPTY);
                        nes_level_stream_col(&lvl, &ppu, hit_col);
                        score += 50;
                        audio_note(2, 180.0f, 55, 2, 90);
                    }
                    mario_y.pos_y = (((r_head + 1) * 16 + 32) + (is_big ? 16 : 0)) << 8;
                    mario_y.vel_y = 0;
                }
            }
        }

        /* Enterable pipe / Warp Zone check when pressing Down on a pipe */
        if (enter_pipe && on_ground) {
            int p_col = ((pos_x >> 8) + 8) >> 4;
            int p_row = ((mario_y.pos_y >> 8) + 16 - 32) >> 4;
            if (p_row >= 0 && p_row < NES_LEVEL_ROWS &&
                (lvl.grid[p_row][p_col] == MT_PIPE_TOP_L ||
                 lvl.grid[p_row][p_col] == MT_PIPE_TOP_R)) {
                /* In 1-2 past col 140 -> Warp Zone to World 4-1 (stage 12), else 1-2 bonus */
                stage_idx = (stage_idx == 1 && p_col >= 140) ? 12 : 1;
                nes_level_decode_area(&lvl, smb_all_areas[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
                nes_ppu_set_area_palette(&ppu, s_stages[stage_idx].type);
                nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                mario_y.pos_y = (64 << 8); mario_y.vel_y = 0;
                for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
                last_streamed_col = 17;
                audio_note(2, 180.0f, 150, 2, 95);
            }
        }

        /* Update enemies, Starman, Power-ups & Stomp/Collect */
        int player_hurt = 0;
        if (star_timer > 0) star_timer--;
        nes_entities_update(&ents, &lvl, pos_x, mario_y.pos_y, &mario_y.vel_y,
                            &on_ground, &is_big, &star_timer, &score, &coins, &player_hurt);
        if (invuln > 0) invuln--;
        if (player_hurt && invuln == 0) {
            if (is_big) { is_big = 0; invuln = 60; }
            else {
                if (lives > 1) {
                    audio_note(2, 130.81f, 250, 2, 100); /* Death jingle */
                    lives--;
                    pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                    mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                    nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
                    for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
                    last_streamed_col = 17;
                } else {
                    lives = 0;
                    game_state = 2; /* GAME OVER */
                    nt_puts(&ppu, (cam_x >> 8) & 1, 11, 10, "GAME OVER");
                }
            }
        }

        /* Castle Axe (col >= 35) collapses bridge, drops Bowser, clears Castle! */
        if (s_stages[stage_idx].type == AREA_CASTLE && (pos_x >> 12) >= 35) {
            for (int c = 26; c <= 34; c++) {
                nes_level_set_tile(&lvl, c, 10, MT_EMPTY);
                nes_level_stream_col(&lvl, &ppu, c);
            }
            score += 5000 + (uint32_t)timer_sec * 10u;
            timer_sec = 400;
            stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
            nes_level_decode_area(&lvl, smb_all_areas[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
            nes_ppu_set_area_palette(&ppu, s_stages[stage_idx].type);
            nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
            pos_x = (48 << 8); vel_x = 0; cam_x = 0;
            mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
            for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
            last_streamed_col = 17;
            audio_note(1, 523.25f, 180, 1, 100);
        }

        /* Flagpole / Goal reached -> advance to next stage! */
        if ((pos_x >> 12) >= 196) {
            score += (uint32_t)timer_sec * 10u;
            timer_sec = 400;
            stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
            nes_level_decode_area(&lvl, smb_all_areas[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
            nes_ppu_set_area_palette(&ppu, s_stages[stage_idx].type);
            nes_entities_init_stage(&ents, smb_all_enemies[s_stages[stage_idx].area_idx], s_stages[stage_idx].type);
            pos_x = (48 << 8); vel_x = 0; cam_x = 0;
            mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
            for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
            last_streamed_col = 17;
            audio_note(1, 783.99f, 200, 1, 100);
        }

        /* Clear all 64 OAM slots using ARMv6 assembly helper */
        nes_asm_clear_oam(ppu.oam, 64);

        /* Camera follow + infinite column streaming into 2-screen nametable ring */
        int world_x = pos_x >> 8;
        if (world_x - cam_x > 120) cam_x = world_x - 120;
        if (cam_x > max_scroll_x) cam_x = max_scroll_x;
        if (world_x < cam_x) { pos_x = cam_x << 8; vel_x = 0; world_x = cam_x; }

        int right_col = (cam_x + NES_SCREEN_W) >> 4;
        while (last_streamed_col < right_col + 1 && last_streamed_col + 1 < lvl.width_cols) {
            last_streamed_col++;
            nes_level_stream_col(&lvl, &ppu, last_streamed_col);
        }
        ppu.scroll_x = (uint16_t)(cam_x & 511);

        /* Choose Mario sprite tiles */
        uint8_t my = (uint8_t)(mario_y.pos_y >> 8);
        uint8_t mx = (uint8_t)(world_x - cam_x);
        uint8_t base_t = 0x32;
        if (!on_ground) {
            base_t = 0x32; /* jump pose */
        } else if (vel_x != 0 && ((frame >> 2) & 1)) {
            base_t = 0x36; /* walk frame */
        }
        uint8_t attr = facing_left ? NES_OAM_FLIP_H : 0;
        uint8_t tl = facing_left ? (base_t + 1) : base_t;
        uint8_t tr = facing_left ? base_t       : (base_t + 1);
        uint8_t bl = facing_left ? (base_t + 3) : (base_t + 2);
        uint8_t br = facing_left ? (base_t + 2) : (base_t + 3);

        /* Update Mario sprite palette (Starman flash / Fire Mario / Normal) */
        if (star_timer > 0 && ((frame >> 1) & 1)) {
            ppu.pal_sp[0][1] = 0x2A; ppu.pal_sp[0][2] = 0x37; ppu.pal_sp[0][3] = 0x16;
        } else if (is_big == 2) {
            ppu.pal_sp[0][1] = 0x30; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x16;
        } else {
            ppu.pal_sp[0][1] = 0x16; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x18;
        }

        int oam_idx = 0;
        if ((invuln & 2) == 0) {
            if (is_big) {
                /* Big Mario: 16x32 (8 OAM sprites: tiles $00..$07) */
                for (int row = 0; row < 4; row++) {
                    uint8_t lt = (uint8_t)(row * 2);
                    uint8_t rt = (uint8_t)(row * 2 + 1);
                    uint8_t sy = (uint8_t)(my - 16 + row * 8);
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = sy, .tile = facing_left ? rt : lt, .attr = attr, .x = mx };
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = sy, .tile = facing_left ? lt : rt, .attr = attr, .x = mx + 8 };
                }
            } else {
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my,     .tile = tl, .attr = attr, .x = mx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my,     .tile = tr, .attr = attr, .x = mx + 8 };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my + 8, .tile = bl, .attr = attr, .x = mx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my + 8, .tile = br, .attr = attr, .x = mx + 8 };
            }
        }
        nes_entities_render(&ents, &ppu, cam_x, frame, &oam_idx);

        /* Decrement SMB1 timer (~every 24 frames = 0.4s) and refresh HUD */
        if ((frame % 24u) == 23u && timer_sec > 0) timer_sec--;
        hud_update(&ppu, score, coins,
                   s_stages[stage_idx].world, s_stages[stage_idx].stage,
                   timer_sec, lives);

        /* Native APU dual-channel sequencer: 32-step SMB1 tracks */
        if ((frame % 8u) == 0u) {
            static const float tracks[4][32] = {
                /* Overworld */
                { 659.25f, 659.25f, 0.0f, 659.25f, 0.0f, 523.25f, 659.25f, 0.0f,
                  783.99f, 0.0f, 0.0f, 0.0f, 392.00f, 0.0f, 0.0f, 0.0f,
                  523.25f, 0.0f, 0.0f, 392.00f, 0.0f, 0.0f, 329.63f, 0.0f,
                  0.0f, 440.00f, 0.0f, 493.88f, 0.0f, 466.16f, 440.00f, 0.0f },
                /* Underground */
                { 261.63f, 523.25f, 220.00f, 440.00f, 233.08f, 466.16f, 0.0f, 0.0f,
                  261.63f, 523.25f, 220.00f, 440.00f, 233.08f, 466.16f, 0.0f, 0.0f,
                  174.61f, 349.23f, 146.83f, 293.66f, 155.56f, 311.13f, 0.0f, 0.0f,
                  174.61f, 349.23f, 146.83f, 293.66f, 155.56f, 311.13f, 0.0f, 0.0f },
                /* Underwater */
                { 293.66f, 329.63f, 349.23f, 392.00f, 440.00f, 466.16f, 493.88f, 523.25f,
                  523.25f, 0.0f, 493.88f, 523.25f, 440.00f, 0.0f, 392.00f, 0.0f,
                  349.23f, 0.0f, 329.63f, 349.23f, 392.00f, 0.0f, 329.63f, 0.0f,
                  293.66f, 0.0f, 261.63f, 0.0f, 246.94f, 0.0f, 196.00f, 0.0f },
                /* Castle */
                { 293.66f, 392.00f, 311.13f, 392.00f, 329.63f, 392.00f, 311.13f, 392.00f,
                  261.63f, 349.23f, 277.18f, 349.23f, 293.66f, 349.23f, 277.18f, 349.23f,
                  246.94f, 329.63f, 261.63f, 329.63f, 277.18f, 329.63f, 261.63f, 329.63f,
                  293.66f, 392.00f, 311.13f, 392.00f, 329.63f, 392.00f, 311.13f, 392.00f },
            };
            static const float bass[32] = {
                146.83f, 0.0f, 196.00f, 0.0f, 130.81f, 0.0f, 196.00f, 0.0f,
                196.00f, 0.0f, 146.83f, 0.0f, 98.00f,  0.0f, 146.83f, 0.0f,
                130.81f, 0.0f, 164.81f, 0.0f, 196.00f, 0.0f, 164.81f, 0.0f,
                146.83f, 0.0f, 196.00f, 0.0f, 130.81f, 0.0f, 98.00f,  0.0f
            };
            uint32_t step = (frame / 8u) & 31u;
            float hz = tracks[s_stages[stage_idx].type & 3][step];
            if (hz > 0.0f) audio_note(3, hz, 95, 1, 60);
            if (bass[step] > 0.0f) audio_note(4, bass[step], 95, 2, 50);
        }

        nes_ppu_render_frame(&ppu, nes_fb);
        blit_rgb565_to_fb(fb, 16, 40, nes_fb, NES_SCREEN_W, NES_SCREEN_H);

        frame++;
        /* Pace to ~60 Hz (16,667 microseconds per frame) */
        while ((timer_ticks() - t0) < 16667u) {
            /* busy wait on 1 MHz hardware timer */
        }
    }
}
