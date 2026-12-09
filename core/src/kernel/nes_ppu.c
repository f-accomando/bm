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
#include "nes_smb_music.h"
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

static inline uint16_t blend565(uint16_t a, uint16_t b, uint32_t w_b)
{
    /* w_b in 0..256: linear blend of two RGB565 pixels for smooth non-integer scaling */
    uint32_t w_a = 256u - w_b;
    uint32_t r = (((a >> 11) & 0x1Fu) * w_a + ((b >> 11) & 0x1Fu) * w_b) >> 8;
    uint32_t g = (((a >> 5)  & 0x3Fu) * w_a + ((b >> 5)  & 0x3Fu) * w_b) >> 8;
    uint32_t bl = ((a & 0x1Fu) * w_a + (b & 0x1Fu) * w_b) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

/*
 * Helper: upscale and center a 256x240 RGB565 buffer onto bm's framebuffer
 * preserving the exact 256:240 aspect ratio.
 *   - Uses exact integer nearest-neighbor when fb->height is a multiple of 240.
 *   - Uses 16.16 fixed-point bilinear filtering on fractional heights (e.g. 360p)
 *     so pixels are never misaligned or uneven.
 */
static void blit_scaled_to_fb(framebuffer_t *fb, const uint16_t *src,
                              int src_w, int src_h)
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
        for (int dx = 0; dx < clamp_w; dx++) {
            x_idx[dx] = (dx * src_w) / dst_w;
        }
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
                       int world, int stage, int timer_sec, int lives, int is_luigi)
{
    char buf[12];
    nt_puts(ppu, 0, 2, 1, is_luigi ? "LUIGI" : "MARIO");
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
        ppu->pal_bg[2][1] = 0x16; ppu->pal_bg[2][2] = 0x27; ppu->pal_bg[2][3] = 0x37; /* Lava */
    } else {
        ppu->pal_bg[1][1] = 0x36; ppu->pal_bg[1][2] = 0x17; ppu->pal_bg[1][3] = 0x0F;
        ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x0F; /* Clouds/Water */
    }
    ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x17; ppu->pal_bg[3][3] = 0x0F; /* ?-block gold */
}

typedef struct {
    int world, stage;
    uint8_t addr_idx;   /* Index into smb_area_addrs[36] ($9CBC) */
} nes_stage_def_t;

/* Complete 32-level progression (Worlds 1-1 .. 8-4) using exact ROM AreaAddrOffsets */
#define NES_NUM_STAGES 32
static const nes_stage_def_t s_stages[NES_NUM_STAGES] = {
    { 1, 1,  0 }, { 1, 2,  2 }, { 1, 3,  3 }, { 1, 4,  4 },
    { 2, 1,  5 }, { 2, 2,  7 }, { 2, 3,  8 }, { 2, 4,  9 },
    { 3, 1, 10 }, { 3, 2, 11 }, { 3, 3, 12 }, { 3, 4, 13 },
    { 4, 1, 14 }, { 4, 2, 16 }, { 4, 3, 17 }, { 4, 4, 18 },
    { 5, 1, 19 }, { 5, 2, 20 }, { 5, 3, 21 }, { 5, 4, 22 },
    { 6, 1, 23 }, { 6, 2, 24 }, { 6, 3, 25 }, { 6, 4, 26 },
    { 7, 1, 27 }, { 7, 2, 29 }, { 7, 3, 30 }, { 7, 4, 31 },
    { 8, 1, 32 }, { 8, 2, 33 }, { 8, 3, 34 }, { 8, 4, 35 },
};

static int stage_spawn_y(const nes_level_t *lvl)
{
    /* Place Mario on top of the floor at column 3 */
    for (int r = 4; r < NES_LEVEL_ROWS; r++) {
        if (nes_level_is_solid(lvl, 3, r)) {
            return ((r - 1) * 16 + 32) << 8;
        }
    }
    return 192 << 8;
}

static void draw_title_screen(nes_ppu_t *ppu, uint32_t top_score)
{
    /* Replay authentic SMB1 TitleScreenData PPU packets ($2000..$23FF) */
    const uint8_t *p = smb_title_ppu_data;
    while (*p != 0x00) {
        uint16_t addr = ((uint16_t)p[0] << 8) | p[1];
        uint8_t ctrl = p[2];
        p += 3;
        int v_inc = (ctrl & 0x80) ? 32 : 1;
        int rle   = (ctrl & 0x40) != 0;
        int len   = ctrl & 0x3F;
        if (len == 0) len = 64;
        uint8_t val = 0;
        if (rle) val = *p++;
        for (int k = 0; k < len; k++) {
            uint8_t b = rle ? val : *p++;
            uint16_t a = (uint16_t)(addr + k * v_inc);
            if (a >= 0x2000 && a < 0x23C0) {
                ppu->nametable[0][a - 0x2000] = b;
            } else if (a >= 0x23C0 && a < 0x2400) {
                ppu->attr[0][a - 0x23C0] = b;
            }
        }
    }
    /* Set authentic Title Screen attribute palettes:
     * - Logo (rows 4..15, cols 4..27 -> attr ay=1..3, ax=1..6): Palette 3 (peach/red-brown/black)
     * - Menu & TOP score (rows 16..23 -> attr ay=4..5, ax=2..6): Palette 2 (white) */
    ppu->pal_bg[3][1] = 0x36; ppu->pal_bg[3][2] = 0x16; ppu->pal_bg[3][3] = 0x0F;
    ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x0F;
    for (int ay = 1; ay <= 3; ay++) {
        for (int ax = 1; ax <= 6; ax++) {
            ppu->attr[0][ay * 8 + ax] = 0xFF; /* Palette 3 */
        }
    }
    for (int ay = 4; ay <= 5; ay++) {
        for (int ax = 2; ax <= 6; ax++) {
            ppu->attr[0][ay * 8 + ax] = 0xAA; /* Palette 2 */
        }
    }

    /* Overwrite ROM's "TOP-      0" at (12, 23) with formatted 6-digit top score */
    char buf[12] = "TOP- 000000";
    uint32_t s = top_score;
    for (int k = 10; k >= 5; k--) {
        buf[k] = (char)('0' + (s % 10));
        s /= 10;
    }
    nt_puts(ppu, 0, 12, 23, buf);
}

static nes_area_type_t load_stage(int stage_idx, nes_level_t *lvl, nes_ppu_t *ppu,
                                  nes_entity_mgr_t *ents, int *last_streamed_col,
                                  int *timer_sec)
{
    uint8_t code = smb_area_addrs[s_stages[stage_idx].addr_idx];
    nes_area_type_t atype = (nes_area_type_t)((code >> 5) & 3);
    uint8_t aidx = code & 0x1F;
    uint8_t area_i  = smb_area_h_ofs[atype] + aidx;
    uint8_t enemy_i = smb_enemy_h_ofs[atype] + aidx;

    nes_level_decode_area(lvl, smb_all_areas[area_i], atype);
    nes_ppu_set_area_palette(ppu, atype);
    nes_entities_init_stage(ents, smb_all_enemies[enemy_i], atype);
    for (int c = 0; c < 18; c++) nes_level_stream_col(lvl, ppu, c);
    *last_streamed_col = 17;
    if (timer_sec) {
        static const int timers[4] = { 400, 400, 300, 200 };
        *timer_sec = timers[lvl->timer_setting & 3];
    }
    return atype;
}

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

    /* Clear bm console framebuffer to pure black for aspect-correct pillarboxing */
    fb_fill_rect(fb, 0, 0, fb->width, fb->height, fb_color(fb, 0, 0, 0));

    /* Decode initial stage (World 1-1) */
    static nes_level_t lvl;
    static nes_entity_mgr_t ents;
    int stage_idx = 0;
    int last_streamed_col = 17;
    int timer_sec = 400;
    nes_area_type_t cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents,
                                           &last_streamed_col, &timer_sec);
    uint32_t music_step = 0, music_timer = 1;
    int in_subarea = 0;
    int brick_10_hits = 10;
    int flag_anim = 0;
    int flag_y = 48;
    int grow_timer = 0;
    int death_timer = 0;
    int bump_col = -1, bump_row = -1, bump_timer = 0;

    typedef struct {
        int stage_idx, lives, is_big;
        uint32_t score, coins;
    } smb_player_save_t;
    smb_player_save_t p_save[2] = {
        { 0, 3, 0, 0, 0 },
        { 0, 3, 0, 0, 0 }
    };
    int num_players = 1;
    int cur_player = 0;

    /* Mario state in 24.8 fixed point */
    int32_t pos_x = (48 << 8);
    int32_t vel_x = 0;
    nes_player_phys_t mario_y = { .pos_y = (192 << 8), .vel_y = 0 };
    int on_ground = 1;
    int facing_left = 0;
    uint32_t frame = 0;
    uint32_t score = 0;
    uint32_t top_score = 0;
    uint32_t coins = 0;
    int lives = 3;
    int is_big = 0;
    int invuln = 0;
    int star_timer = 0;
    int menu_sel = 0;
    int game_state = 0; /* 0 = TITLE, 1 = PLAYING, 2 = GAME_OVER, 3 = FLAGPOLE, 4 = DEATH, 5 = CASTLE_CLEAR */
    int flag_fireworks = 0;
    int castle_timer = 0;
    int max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
    if (max_scroll_x < 0) max_scroll_x = 0;
    int cam_x = 0;
    hud_update(&ppu, score, coins, 1, 1, timer_sec, lives, 0);
    draw_title_screen(&ppu, top_score);

    /* Drain any leftover keypress (e.g. Enter/A used to launch from Games menu) */
    while (input_remote_getc() >= 0) {}
    int title_armed = 0;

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
        int start_pressed = 0;
        int any_action = (btn & (HID_A | HID_B | HID_START)) != 0;
        while ((ch = input_remote_getc()) >= 0) {
            if (ch == 'q' || ch == 'Q' || ch == 0x1B) { quit = 1; break; }
            if (ch == 'a' || ch == 'A') { remote_dir = -1; remote_hold = 12; }
            if (ch == 'd' || ch == 'D') { remote_dir =  1; remote_hold = 12; }
            if (ch == 'w' || ch == 'W' || ch == ' ') { jump = 1; start_pressed = 1; }
            if (ch == 's' || ch == 'S') { enter_pipe = 1; }
            if (ch == 'f' || ch == 'F') { shoot_fire = 1; }
            if (ch == '\r' || ch == '\n') start_pressed = 1;
            if (ch == 'n' || ch == 'N') next_stage = 1;
        }
        if (quit) break;

        if (game_state == 0) {
            /* Title Screen: wait until launch button is released (title_armed) before accepting Start */
            static uint32_t prev_btn = 0;
            uint32_t edge = btn & ~prev_btn;
            prev_btn = btn;
            if (!title_armed) {
                if (frame >= 10 && (btn & (HID_A | HID_B | HID_START)) == 0 && !start_pressed) {
                    title_armed = 1;
                }
            } else {
                if ((edge & (HID_DOWN | HID_UP)) || enter_pipe) {
                    menu_sel ^= 1;
                }
                if ((edge & (HID_A | HID_START)) || start_pressed || next_stage) {
                    if (score > top_score) top_score = score;
                    num_players = menu_sel + 1;
                    cur_player = 0;
                    p_save[0] = (smb_player_save_t){ 0, 3, 0, 0, 0 };
                    p_save[1] = (smb_player_save_t){ 0, 3, 0, 0, 0 };
                    in_subarea = 0; brick_10_hits = 10;
                    game_state = 1;
                    nes_ppu_set_area_palette(&ppu, cur_atype);
                    nes_asm_clear_oam(ppu.oam, 64);
                    for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
                }
            }
        } else if (game_state == 2) {
            /* Game Over: wait for keypress to return to Title Screen */
            if (any_action || start_pressed) {
                if (score > top_score) top_score = score;
                lives = 3; score = 0; coins = 0; is_big = 0;
                stage_idx = 0; game_state = 0; title_armed = 0;
                cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                music_step = 0; music_timer = 1;
                max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                if (max_scroll_x < 0) max_scroll_x = 0;
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                draw_title_screen(&ppu, top_score);
            }
        }

        if (game_state == 3) {
            /* Flagpole slide -> walk to castle -> timer countdown -> fireworks */
            flag_anim++;
            int py = mario_y.pos_y >> 8;
            if (py < 192 && flag_anim < 80) {
                mario_y.pos_y += (2 << 8);
                if (flag_y < 176) flag_y += 2;
            } else if ((pos_x >> 12) < lvl.flag_col + 5) {
                pos_x += (1 << 8);
                mario_y.pos_y = (192 << 8);
            } else if (timer_sec > 0) {
                int step = (timer_sec >= 8) ? 8 : timer_sec;
                timer_sec -= step;
                score += (uint32_t)step * 50u;
                audio_note(1, 1318.5f, 18, 1, 55);
            } else if (flag_fireworks > 0 && (flag_anim % 25) == 0) {
                flag_fireworks--;
                score += 500;
                audio_note(2, 110.0f, 120, 2, 95);
            } else if (flag_anim > 150 && flag_fireworks == 0) {
                stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
                in_subarea = 0; brick_10_hits = 10;
                cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                music_step = 0; music_timer = 1;
                max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                if (max_scroll_x < 0) max_scroll_x = 0;
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                mario_y.pos_y = stage_spawn_y(&lvl); mario_y.vel_y = 0;
                game_state = 1;
            }
            /* Play flagpole fanfare notes during slide */
            if (music_timer > 0 && --music_timer == 0) {
                uint32_t flen = (uint32_t)(sizeof(smb_sfx_flagpole) / sizeof(smb_sfx_flagpole[0]));
                if (music_step < flen) {
                    const smb_step_t *n = &smb_sfx_flagpole[music_step++];
                    music_timer = n->frames ? n->frames : 6;
                    if (n->lead_hz > 0) audio_note(3, (float)n->lead_hz, (uint32_t)n->frames * 15u, 1, 70);
                    if (n->bass_hz > 0) audio_note(4, (float)n->bass_hz, (uint32_t)n->frames * 15u, 2, 45);
                }
            }
            nes_asm_clear_oam(ppu.oam, 64);
            uint8_t my = (uint8_t)(mario_y.pos_y >> 8);
            uint8_t mx = (uint8_t)((pos_x >> 8) - cam_x);
            ppu.oam[0] = (nes_oam_entry_t){ .y = my,     .tile = 0x32, .attr = 0, .x = mx };
            ppu.oam[1] = (nes_oam_entry_t){ .y = my,     .tile = 0x33, .attr = 0, .x = mx + 8 };
            ppu.oam[2] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x34, .attr = 0, .x = mx };
            ppu.oam[3] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x35, .attr = 0, .x = mx + 8 };
            int fx = lvl.flag_col * 16 - cam_x - 8;
            if (fx >= 0 && fx < NES_SCREEN_W - 8) {
                ppu.oam[4] = (nes_oam_entry_t){ .y = (uint8_t)flag_y, .tile = 0x7E, .attr = 2, .x = (uint8_t)fx };
                ppu.oam[5] = (nes_oam_entry_t){ .y = (uint8_t)flag_y, .tile = 0x7F, .attr = 2, .x = (uint8_t)(fx + 8) };
            }
            if (flag_fireworks > 0 && (flag_anim % 25) < 10) {
                uint8_t fwx = (uint8_t)(80 + ((flag_fireworks * 47) & 127));
                uint8_t fwy = (uint8_t)(56 + ((flag_fireworks * 29) & 47));
                ppu.oam[6] = (nes_oam_entry_t){ .y = fwy,     .tile = 0x64, .attr = 1, .x = fwx };
                ppu.oam[7] = (nes_oam_entry_t){ .y = fwy,     .tile = 0x65, .attr = 1, .x = fwx + 8 };
                ppu.oam[8] = (nes_oam_entry_t){ .y = fwy + 8, .tile = 0x65, .attr = 1, .x = fwx };
                ppu.oam[9] = (nes_oam_entry_t){ .y = fwy + 8, .tile = 0x64, .attr = 1, .x = fwx + 8 };
            }
            hud_update(&ppu, score, coins, s_stages[stage_idx].world, s_stages[stage_idx].stage, timer_sec, lives, cur_player == 1);
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < 16667u) {}
            continue;
        }

        if (game_state == 5) {
            /* Castle Clear: walk Mario to Toad/Peach & show authentic rescue message */
            castle_timer++;
            if ((pos_x >> 12) < lvl.axe_col + 3) {
                pos_x += (1 << 8);
                if (cam_x < max_scroll_x && ((pos_x >> 8) - cam_x) > 120) {
                    cam_x = (pos_x >> 8) - 120;
                    if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                    ppu.scroll_x = (uint16_t)(cam_x & 511);
                }
            } else if (castle_timer == 60) {
                int nt = (cam_x >> 8) & 1;
                nt_puts(&ppu, nt, 6, 9,  "THANK YOU MARIO");
                if (stage_idx == NES_NUM_STAGES - 1) {
                    nt_puts(&ppu, nt, 4, 12, "YOUR QUEST IS OVER");
                    nt_puts(&ppu, nt, 4, 14, "NEW QUEST READY");
                } else {
                    nt_puts(&ppu, nt, 4, 12, "BUT OUR PRINCESS IS IN");
                    nt_puts(&ppu, nt, 6, 14, "ANOTHER CASTLE");
                }
            } else if (castle_timer > 240) {
                stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
                in_subarea = 0; brick_10_hits = 10;
                cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                music_step = 0; music_timer = 1;
                max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                if (max_scroll_x < 0) max_scroll_x = 0;
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                mario_y.pos_y = stage_spawn_y(&lvl); mario_y.vel_y = 0;
                game_state = 1;
            }
            if (music_timer > 0 && --music_timer == 0) {
                uint32_t flen = (uint32_t)(sizeof(smb_sfx_flagpole) / sizeof(smb_sfx_flagpole[0]));
                if (music_step < flen) {
                    const smb_step_t *n = &smb_sfx_flagpole[music_step++];
                    music_timer = n->frames ? n->frames : 6;
                    if (n->lead_hz > 0) audio_note(3, (float)n->lead_hz, (uint32_t)n->frames * 15u, 1, 70);
                    if (n->bass_hz > 0) audio_note(4, (float)n->bass_hz, (uint32_t)n->frames * 15u, 2, 45);
                }
            }
            nes_asm_clear_oam(ppu.oam, 64);
            int oam_idx = 0;
            uint8_t my = (uint8_t)(mario_y.pos_y >> 8);
            uint8_t mx = (uint8_t)((pos_x >> 8) - cam_x);
            ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my,     .tile = 0x32, .attr = 0, .x = mx };
            ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my,     .tile = 0x33, .attr = 0, .x = mx + 8 };
            ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x34, .attr = 0, .x = mx };
            ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x35, .attr = 0, .x = mx + 8 };
            nes_entities_render(&ents, &ppu, cam_x, frame, &oam_idx);
            hud_update(&ppu, score, coins, s_stages[stage_idx].world, s_stages[stage_idx].stage, timer_sec, lives, cur_player == 1);
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < 16667u) {}
            continue;
        }

        if (game_state == 4) {
            /* Mario Death Hop animation (75 frames) */
            death_timer++;
            if (death_timer > 12) {
                mario_y.vel_y += 0x0028;
                mario_y.pos_y += mario_y.vel_y;
            }
            nes_asm_clear_oam(ppu.oam, 64);
            uint8_t dy = (uint8_t)(mario_y.pos_y >> 8);
            uint8_t dx = (uint8_t)((pos_x >> 8) - cam_x);
            if (dy < NES_SCREEN_H) {
                ppu.oam[0] = (nes_oam_entry_t){ .y = dy,     .tile = 0x4F, .attr = 0, .x = dx };
                ppu.oam[1] = (nes_oam_entry_t){ .y = dy,     .tile = 0x4F, .attr = NES_OAM_FLIP_H, .x = dx + 8 };
                ppu.oam[2] = (nes_oam_entry_t){ .y = dy + 8, .tile = 0x4E, .attr = 0, .x = dx };
                ppu.oam[3] = (nes_oam_entry_t){ .y = dy + 8, .tile = 0x4E, .attr = NES_OAM_FLIP_H, .x = dx + 8 };
            }
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            if (death_timer >= 75) {
                if (lives > 1) {
                    lives--;
                    if (num_players == 2 && p_save[cur_player ^ 1].lives > 0) {
                        p_save[cur_player] = (smb_player_save_t){ stage_idx, lives, 0, score, coins };
                        cur_player ^= 1;
                        stage_idx = p_save[cur_player].stage_idx;
                        lives     = p_save[cur_player].lives;
                        is_big    = p_save[cur_player].is_big;
                        score     = p_save[cur_player].score;
                        coins     = p_save[cur_player].coins;
                    }
                    in_subarea = 0; brick_10_hits = 10; is_big = 0;
                    cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                    music_step = 0; music_timer = 1;
                    pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                    mario_y.pos_y = stage_spawn_y(&lvl); mario_y.vel_y = 0;
                    game_state = 1;
                } else {
                    lives = 0;
                    game_state = 2;
                    nt_puts(&ppu, (cam_x >> 8) & 1, 11, 10, "GAME OVER");
                }
            }
            while ((timer_ticks() - t0) < 16667u) {}
            continue;
        }

        if (game_state != 1) {
            /* Render static Title/Game Over frame without advancing physics */
            nes_asm_clear_oam(ppu.oam, 64);
            uint8_t my = (uint8_t)(mario_y.pos_y >> 8);
            uint8_t mx = (uint8_t)((pos_x >> 8) - cam_x);
            ppu.oam[0] = (nes_oam_entry_t){ .y = my,     .tile = 0x32, .attr = 0, .x = mx };
            ppu.oam[1] = (nes_oam_entry_t){ .y = my,     .tile = 0x33, .attr = 0, .x = mx + 8 };
            ppu.oam[2] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x34, .attr = 0, .x = mx };
            ppu.oam[3] = (nes_oam_entry_t){ .y = my + 8, .tile = 0x35, .attr = 0, .x = mx + 8 };
            if (game_state == 0) {
                uint8_t cy = menu_sel ? 124 : 108;
                ppu.oam[4] = (nes_oam_entry_t){ .y = cy,     .tile = 0x76, .attr = 1, .x = 60 };
                ppu.oam[5] = (nes_oam_entry_t){ .y = cy,     .tile = 0x77, .attr = 1, .x = 68 };
                ppu.oam[6] = (nes_oam_entry_t){ .y = cy + 8, .tile = 0x78, .attr = 1, .x = 60 };
                ppu.oam[7] = (nes_oam_entry_t){ .y = cy + 8, .tile = 0x79, .attr = 1, .x = 68 };
            }
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < 16667u) {}
            continue;
        }

        if (next_stage) {
            stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
            cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
            music_step = 0; music_timer = 1;
            max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
            if (max_scroll_x < 0) max_scroll_x = 0;
            pos_x = (48 << 8); vel_x = 0; cam_x = 0;
            mario_y.pos_y = stage_spawn_y(&lvl); mario_y.vel_y = 0;
        }

        if (dir == 0 && remote_hold > 0) {
            dir = remote_dir;
            remote_hold--;
        }
        if (dir < 0) facing_left = 1;
        else if (dir > 0) facing_left = 0;

        /* Jump / Swim impulse (SMB1 speed-dependent jump: -0x0400 walk, -0x0500 run) */
        int is_water = (cur_atype == AREA_UNDERWATER);
        if (jump && (on_ground || is_water)) {
            int spd = (vel_x < 0) ? -vel_x : vel_x;
            mario_y.vel_y = is_water ? -(0x0200) : ((spd >= 0x0190) ? -(0x0500) : -(0x0400));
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
            int r_top = (py + (is_big ? -12 : 2) - 32) >> 4;
            int r_mid = (py + 2 - 32) >> 4;
            int r_bot = (py + 14 - 32) >> 4;
            if (vel_x > 0) {
                int c_right = (px + 13) >> 4;
                if (nes_level_is_solid(&lvl, c_right, r_top) ||
                    nes_level_is_solid(&lvl, c_right, r_mid) ||
                    nes_level_is_solid(&lvl, c_right, r_bot)) {
                    pos_x = ((c_right * 16) - 14) << 8;
                    vel_x = 0;
                }
            } else if (vel_x < 0) {
                int c_left = (px + 2) >> 4;
                if (nes_level_is_solid(&lvl, c_left, r_top) ||
                    nes_level_is_solid(&lvl, c_left, r_mid) ||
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
                    /* Fell in pit -> SMB1 death hop sequence */
                    game_state = 4;
                    death_timer = 0;
                    mario_y.vel_y = -(0x0400);
                    vel_x = 0;
                    audio_note(2, 130.81f, 250, 2, 100);
                    continue;
                }
            } else {
                /* Jumping up: check head (16px taller when Big Mario!) and bump blocks */
                int head_py = is_big ? (py - 16) : py;
                int r_head = (head_py - 32) >> 4;
                /* Corner-pushing tolerance (<= 3px edge graze) before stopping on ceiling */
                int hit_l = nes_level_is_solid(&lvl, c_l, r_head);
                int hit_r = nes_level_is_solid(&lvl, c_r, r_head);
                if (hit_l && !hit_r && ((px + 3) & 15) >= 13) {
                    pos_x = ((c_l + 1) * 16 - 2) << 8;
                    hit_l = 0;
                } else if (hit_r && !hit_l && ((px + 12) & 15) <= 2) {
                    pos_x = (c_r * 16 - 14) << 8;
                    hit_r = 0;
                }

                int hit_col = hit_l ? c_l : (hit_r ? c_r : -1);
                if (hit_col >= 0 && r_head >= 0 && r_head < NES_LEVEL_ROWS) {
                    uint8_t tag = lvl.meta[r_head][hit_col];
                    if (tag == META_BRICK_10COIN && brick_10_hits > 1) {
                        brick_10_hits--;
                        bump_col = hit_col; bump_row = r_head; bump_timer = 8;
                        nes_entities_spawn_powerup(&ents, hit_col, r_head - 1, 0);
                        coins++; score += 200;
                        audio_note(1, 987.77f, 65, 1, 100);
                    } else if (tag == META_QBLOCK_COIN || tag == META_QBLOCK_MUSH ||
                        tag == META_HIDDEN_COIN || tag == META_HIDDEN_1UP ||
                        tag == META_BRICK_MUSH || tag == META_BRICK_STAR ||
                        tag == META_BRICK_10COIN || tag == META_BRICK_1UP) {
                        bump_col = hit_col; bump_row = r_head; bump_timer = 8;
                        nes_level_set_tile(&lvl, hit_col, r_head, MT_SMB_USED_BLOCK, META_NONE);
                        nes_level_stream_col(&lvl, &ppu, hit_col);
                        int pkind = 0;
                        if (tag == META_QBLOCK_MUSH || tag == META_BRICK_MUSH) {
                            pkind = (is_big >= 1) ? 2 : 1;
                        } else if (tag == META_BRICK_STAR) {
                            pkind = 3;
                        } else if (tag == META_HIDDEN_1UP || tag == META_BRICK_1UP) {
                            pkind = 4;
                        }
                        nes_entities_spawn_powerup(&ents, hit_col, r_head - 1, pkind);
                        if (pkind == 0) {
                            coins++;
                            score += 200;
                            audio_note(1, 987.77f, 65, 1, 100);
                        } else {
                            audio_note(1, 523.25f, 90, 1, 100);
                        }
                    } else if (tag == META_BRICK && is_big) {
                        /* Big Mario breaks bricks! Spawn 4-piece debris */
                        nes_level_set_tile(&lvl, hit_col, r_head, MT_SMB_EMPTY, META_NONE);
                        nes_level_stream_col(&lvl, &ppu, hit_col);
                        nes_entities_spawn_brick_debris(&ents, hit_col, r_head);
                        score += 50;
                        audio_note(2, 180.0f, 55, 2, 90);
                    } else if (tag == META_BRICK) {
                        bump_col = hit_col; bump_row = r_head; bump_timer = 8;
                        audio_note(2, 140.0f, 35, 2, 70);
                    }
                    mario_y.pos_y = (((r_head + 1) * 16 + 32) + (is_big ? 16 : 0)) << 8;
                    mario_y.vel_y = 0;
                }
            }
        }

        /* Enterable pipe / 1-1 Underground Bonus Room / Warp Zone */
        if (enter_pipe && on_ground) {
            int p_col = ((pos_x >> 8) + 8) >> 4;
            int p_row = ((mario_y.pos_y >> 8) + 16 - 32) >> 4;
            if (p_row >= 0 && p_row < NES_LEVEL_ROWS &&
                lvl.meta[p_row][p_col] == META_PIPE_ENTER) {
                if (stage_idx == 0 && !in_subarea) {
                    /* 1-1 pipe -> Underground Coin Room (Area #27) */
                    in_subarea = 1;
                    cur_atype = AREA_UNDERGROUND;
                    nes_level_decode_area(&lvl, smb_all_areas[27], AREA_UNDERGROUND);
                    nes_ppu_set_area_palette(&ppu, AREA_UNDERGROUND);
                    nes_entities_init_stage(&ents, smb_all_enemies[30], AREA_UNDERGROUND);
                    for (int c = 0; c < 18; c++) nes_level_stream_col(&lvl, &ppu, c);
                    last_streamed_col = 17;
                    music_step = 0; music_timer = 1;
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    pos_x = (32 << 8); vel_x = 0; cam_x = 0;
                    mario_y.pos_y = (64 << 8); mario_y.vel_y = 0;
                } else if (in_subarea) {
                    /* Exit sub-area back to 1-1 at col 163 */
                    in_subarea = 0;
                    cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, NULL);
                    music_step = 0; music_timer = 1;
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    cam_x = 156 * 16;
                    if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                    for (int c = 156; c < 174 && c < lvl.width_cols; c++) nes_level_stream_col(&lvl, &ppu, c);
                    last_streamed_col = 173;
                    pos_x = ((163 * 16) << 8); vel_x = 0;
                    mario_y.pos_y = (160 << 8); mario_y.vel_y = 0;
                } else {
                    /* In 1-2 past col 140 -> Warp Zone to World 4-1 (stage 12), else advance */
                    stage_idx = (stage_idx == 1 && p_col >= 140) ? 12 : ((stage_idx + 1) % NES_NUM_STAGES);
                    cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                    music_step = 0; music_timer = 1;
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                    mario_y.pos_y = (64 << 8); mario_y.vel_y = 0;
                }
                audio_note(2, 180.0f, 150, 2, 95);
            }
        }

        /* Update enemies, Starman, Power-ups & Stomp/Collect */
        int is_crouching = (is_big >= 1 && on_ground && enter_pipe);
        int player_hurt = 0;
        int prev_is_big = is_big;
        if (star_timer > 0) star_timer--;
        nes_entities_update(&ents, &lvl, cam_x, &pos_x, &mario_y.pos_y, &mario_y.vel_y,
                            &on_ground, &is_big, is_crouching, &star_timer, &score, &coins, &lives, &player_hurt);
        if (is_big > prev_is_big) {
            grow_timer = 36;
        }
        if (invuln > 0) invuln--;
        if (player_hurt && invuln == 0) {
            if (is_big) { is_big = 0; invuln = 60; grow_timer = 30; }
            else {
                game_state = 4;
                death_timer = 0;
                mario_y.vel_y = -(0x0400);
                vel_x = 0;
                audio_note(2, 130.81f, 250, 2, 100);
                continue;
            }
        }

        /* Castle Axe collapses bridge, drops Bowser, and starts Toad/Peach ending */
        if (cur_atype == AREA_CASTLE && lvl.axe_col >= 0 && (pos_x >> 12) >= lvl.axe_col) {
            for (int c = lvl.axe_col - 13; c < lvl.axe_col; c++) {
                if (c >= 0 && lvl.meta[8][c] == META_BRIDGE) {
                    nes_level_set_tile(&lvl, c, 8, MT_SMB_EMPTY, META_NONE);
                    nes_level_stream_col(&lvl, &ppu, c);
                }
            }
            for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                if (ents.list[j].active && ents.list[j].type == ENT_BOWSER) {
                    ents.list[j].active = 0;
                }
            }
            nes_entities_spawn_npc(&ents, (lvl.axe_col + 5) * 16, 176, stage_idx == NES_NUM_STAGES - 1);
            score += 5000 + (uint32_t)timer_sec * 10u;
            game_state = 5;
            castle_timer = 0;
            music_step = 0;
            music_timer = 1;
            vel_x = 0;
            audio_note(1, 523.25f, 180, 1, 100);
            continue;
        }

        /* Flagpole / Goal reached -> start authentic Flagpole slide & fireworks */
        if (lvl.flag_col >= 0 && (pos_x >> 12) >= lvl.flag_col) {
            int last_d = timer_sec % 10;
            flag_fireworks = (last_d == 1 || last_d == 3 || last_d == 6) ? last_d : 0;
            game_state = 3;
            flag_anim = 0;
            flag_y = 48;
            music_step = 0;
            music_timer = 1;
            vel_x = 0;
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

        /* Castle Maze wrong-path loops (4-4, 7-4, 8-4) */
        if (cur_atype == AREA_CASTLE) {
            int mcol = (pos_x >> 12);
            int mpy  = (mario_y.pos_y >> 8);
            int loop_back = 0;
            if (stage_idx == 15 && ((mcol == 76 && mpy >= 144) || (mcol == 124 && mpy < 128))) loop_back = 1;
            if (stage_idx == 27 && ((mcol == 76 && mpy < 128)  || (mcol == 124 && mpy >= 144))) loop_back = 1;
            if (stage_idx == 31 && (mcol == 96 && mpy >= 144)) loop_back = 1;
            if (loop_back) {
                pos_x -= (32 * 16) << 8;
                cam_x -= 32 * 16;
                if (cam_x < 0) cam_x = 0;
                int sc = cam_x >> 4;
                for (int c = sc; c < sc + 18 && c < lvl.width_cols; c++) nes_level_stream_col(&lvl, &ppu, c);
                last_streamed_col = sc + 17;
                ppu.scroll_x = (uint16_t)(cam_x & 511);
            }
        }

        /* Authentic SMB1 ?-block & coin palette shimmer (pal_bg[3][1]) */
        static const uint8_t q_shimmer[6] = { 0x27, 0x27, 0x27, 0x17, 0x07, 0x17 };
        ppu.pal_bg[3][1] = q_shimmer[(frame >> 3) % 6u];

        /* Authentic PlayerGfxTbl ($EE1E..$EEBF) poses for Small & Big Mario */
        static const uint8_t s_small_gfx[8][4] = {
            { 0x32, 0x33, 0x34, 0x35 }, /* 0: Stand */
            { 0x36, 0x37, 0x38, 0x39 }, /* 1: Walk 1 */
            { 0x3A, 0x37, 0x3B, 0x3C }, /* 2: Walk 2 */
            { 0x3D, 0x3E, 0x3F, 0x40 }, /* 3: Walk 3 */
            { 0x32, 0x41, 0x42, 0x43 }, /* 4: Jump */
            { 0x32, 0x33, 0x44, 0x45 }, /* 5: Swim 1 */
            { 0x32, 0x33, 0x44, 0x47 }, /* 6: Swim 2 */
            { 0x32, 0x33, 0x48, 0x49 }, /* 7: Swim 3 */
        };
        static const uint8_t s_big_gfx[7][8] = {
            { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07 }, /* 0: Stand */
            { 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F }, /* 1: Walk 1 */
            { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17 }, /* 2: Walk 2 */
            { 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F }, /* 3: Walk 3 */
            { 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27 }, /* 4: Jump */
            { 0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D }, /* 5: Skid */
            { 0xFC, 0xFC, 0x08, 0x09, 0x58, 0x59, 0x5A, 0x5A }, /* 6: Crouch ($EE6E) */
        };

        int pose = 0;
        if (is_crouching) {
            pose = 6;
        } else if (!on_ground) {
            pose = is_water ? (5 + ((frame >> 2) % 3u)) : 4; /* Swim or Jump */
        } else if (dir != 0 && ((dir > 0 && vel_x < -0x0040) || (dir < 0 && vel_x > 0x0040))) {
            pose = is_big ? 5 : 4; /* Skid */
        } else if (vel_x != 0) {
            int spd = (vel_x < 0) ? -vel_x : vel_x;
            uint32_t div = (spd > 0x0180) ? 2u : 3u;
            pose = 1 + (int)((frame >> div) % 3u); /* 3-frame walk cycle */
        }

        uint8_t my = (uint8_t)(mario_y.pos_y >> 8);
        uint8_t mx = (uint8_t)(world_x - cam_x);
        uint8_t attr = facing_left ? NES_OAM_FLIP_H : 0;

        /* Update Mario/Luigi sprite palette (Starman flash / Fire / Luigi / Mario) */
        if (star_timer > 0 && ((frame >> 1) & 1)) {
            ppu.pal_sp[0][1] = 0x2A; ppu.pal_sp[0][2] = 0x37; ppu.pal_sp[0][3] = 0x16;
        } else if (is_big == 2) {
            ppu.pal_sp[0][1] = 0x30; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x16;
        } else if (cur_player == 1) {
            ppu.pal_sp[0][1] = 0x30; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x1A; /* Luigi */
        } else {
            ppu.pal_sp[0][1] = 0x16; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x18;
        }

        int oam_idx = 0;
        int draw_big = is_big;
        if (grow_timer > 0) {
            grow_timer--;
            draw_big = (grow_timer >> 2) & 1;
        }
        if ((invuln & 2) == 0) {
            if (draw_big) {
                const uint8_t *g = s_big_gfx[(pose < 7) ? pose : 0];
                for (int row = 0; row < 4; row++) {
                    uint8_t lt = g[row * 2];
                    uint8_t rt = g[row * 2 + 1];
                    if (lt == 0xFC && rt == 0xFC) continue;
                    uint8_t sy = (uint8_t)(my - 16 + row * 8);
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = sy, .tile = facing_left ? rt : lt, .attr = attr, .x = mx };
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = sy, .tile = facing_left ? lt : rt, .attr = attr, .x = mx + 8 };
                }
            } else {
                const uint8_t *g = s_small_gfx[pose & 7];
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my,     .tile = facing_left ? g[1] : g[0], .attr = attr, .x = mx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my,     .tile = facing_left ? g[0] : g[1], .attr = attr, .x = mx + 8 };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my + 8, .tile = facing_left ? g[3] : g[2], .attr = attr, .x = mx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = my + 8, .tile = facing_left ? g[2] : g[3], .attr = attr, .x = mx + 8 };
            }
        }
        /* Block bump vertical bounce overlay (8-frame parabola) */
        if (bump_timer > 0) {
            bump_timer--;
            int bx = bump_col * 16 - cam_x;
            int dy = (bump_timer > 4) ? -(8 - bump_timer) : -bump_timer;
            int by = 32 + bump_row * 16 + dy;
            if (bx >= 0 && bx < NES_SCREEN_W - 8 && by >= 32 && by < NES_SCREEN_H && oam_idx + 4 <= 64) {
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)by,     .tile = 0x82, .attr = 1, .x = (uint8_t)bx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)by,     .tile = 0x83, .attr = 1, .x = (uint8_t)(bx + 8) };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)(by + 8), .tile = 0x82, .attr = 1, .x = (uint8_t)bx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)(by + 8), .tile = 0x83, .attr = 1, .x = (uint8_t)(bx + 8) };
            }
        }
        /* Flagpole green flag sprite if visible */
        if (lvl.flag_col >= 0 && oam_idx + 2 <= 64) {
            int fx = lvl.flag_col * 16 - cam_x - 8;
            if (fx >= 0 && fx < NES_SCREEN_W - 8) {
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = 48, .tile = 0x7E, .attr = 2, .x = (uint8_t)fx };
                ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = 48, .tile = 0x7F, .attr = 2, .x = (uint8_t)(fx + 8) };
            }
        }
        nes_entities_render(&ents, &ppu, cam_x, frame, &oam_idx);

        /* Decrement SMB1 timer (~every 24 frames = 0.4s) and refresh HUD */
        if ((frame % 24u) == 23u && timer_sec > 0) timer_sec--;
        hud_update(&ppu, score, coins,
                   s_stages[stage_idx].world, s_stages[stage_idx].stage,
                   timer_sec, lives, cur_player == 1);

        /* Unified single-clock SMB1 ROM music sequencer (Pulse 1 + Pulse 2 + Triangle + Noise) */
        if (music_timer > 0 && --music_timer == 0) {
            const smb_step_t *seq = smb_mus_overworld;
            uint32_t seq_len = (uint32_t)(sizeof(smb_mus_overworld) / sizeof(smb_mus_overworld[0]));
            if (star_timer > 0) {
                seq = smb_mus_starman;
                seq_len = (uint32_t)(sizeof(smb_mus_starman) / sizeof(smb_mus_starman[0]));
            } else if (cur_atype == AREA_UNDERGROUND) {
                seq = smb_mus_underground;
                seq_len = (uint32_t)(sizeof(smb_mus_underground) / sizeof(smb_mus_underground[0]));
            } else if (cur_atype == AREA_UNDERWATER) {
                seq = smb_mus_underwater;
                seq_len = (uint32_t)(sizeof(smb_mus_underwater) / sizeof(smb_mus_underwater[0]));
            } else if (cur_atype == AREA_CASTLE) {
                seq = smb_mus_castle;
                seq_len = (uint32_t)(sizeof(smb_mus_castle) / sizeof(smb_mus_castle[0]));
            }
            if (music_step >= seq_len) music_step = 0;
            const smb_step_t *n = &seq[music_step++];
            uint32_t f = n->frames ? n->frames : 8u;
            if (timer_sec < 100 && star_timer == 0) {
                f = (f * 2u) / 3u; /* Hurry Up! ~1.5x tempo */
                if (f < 2u) f = 2u;
            }
            music_timer = f;
            uint32_t ms = f * 15u;
            if (ms < 30u) ms = 30u;
            if (n->lead_hz > 0) {
                audio_note(3, (float)n->lead_hz, ms, 1, 55);                 /* Pulse 1 */
                audio_note(5, (float)n->lead_hz * 0.5f, ms, 1, 22);          /* Pulse 2 harmony */
            }
            if (n->bass_hz > 0) {
                audio_note(4, (float)n->bass_hz, ms, 2, 42);                 /* Triangle */
            }
            if ((music_step & 3u) == 1u && n->lead_hz > 0) {
                audio_note(6, 1200.0f, 18, 3, 18);                           /* Noise percussion */
            }
        }

        nes_ppu_render_frame(&ppu, nes_fb);
        blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);

        frame++;
        /* Pace to ~60 Hz (16,667 microseconds per frame) */
        while ((timer_ticks() - t0) < 16667u) {
            /* busy wait on 1 MHz hardware timer */
        }
    }
}
