/*
 * nes_ppu.c - Native Software PPU & Didactic Demo for Bare-Metal ARM1176 (bm)
 *
 * Didactic overview:
 *   This file implements a native software replacement for the NES 2C02 PPU.
 *   Instead of emulating 2C02 scanline timing or $2000-$2007 I/O registers,
 *   the game writes directly into plain C structs (nes_ppu_t), and at 50 Hz PAL
 *   (matching Super Mario Bros. Europe Rev A) nes_ppu_render_frame() composites
 *   the scene into a 256x240 RGB565 buffer.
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
#include "audio/synth.h"

#include <string.h>

/* PAL 50 Hz hardware frame period in microseconds (matches smb.nes Europe Rev A) */
#define NES_PAL_FRAME_US  20000u
#define NES_PAL_TICK_MS      20u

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

    /* Sprite palettes matching Overworld ($8CCC + 16) */
    ppu->pal_sp[0][0] = 0x22; /* Transparent (color 0 is never drawn for sprites) */
    ppu->pal_sp[0][1] = 0x16; /* Mario red */
    ppu->pal_sp[0][2] = 0x27; /* Mario skin / overalls highlight */
    ppu->pal_sp[0][3] = 0x18; /* Mario brown hair/shoes */

    ppu->pal_sp[1][0] = 0x22;
    ppu->pal_sp[1][1] = 0x1A; /* Green Koopa / 1-Up / Vine / Lakitu / Hammer Bro */
    ppu->pal_sp[1][2] = 0x30; /* White */
    ppu->pal_sp[1][3] = 0x27; /* Orange / Tan */

    ppu->pal_sp[2][0] = 0x22;
    ppu->pal_sp[2][1] = 0x16; /* Red Mushroom / Red Koopa / Fireball / Flag */
    ppu->pal_sp[2][2] = 0x30; /* White */
    ppu->pal_sp[2][3] = 0x27; /* Gold / Orange */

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
    static uint8_t bg_opaque[NES_SCREEN_W * NES_SCREEN_H];

    /* Pre-resolve the 4 BG palettes into RGB565 (plus crisp white HUD text above split_y) */
    uint16_t bg_pal565[4][4], hud_pal565[4][4];
    for (int p = 0; p < 4; p++) {
        for (int c = 0; c < 4; c++) {
            uint8_t idx = (c == 0) ? ppu->pal_bg[0][0] : ppu->pal_bg[p][c];
            bg_pal565[p][c] = nes_master_pal[idx & 0x3F];
            hud_pal565[p][c] = bg_pal565[p][c];
        }
    }
    hud_pal565[2][1] = nes_master_pal[0x30]; /* HUD labels always white even in Castle/Lava stages */

    /* --- Pass 1: Background Nametables + Opaque BG Priority Mask --- */
    for (int ty = 0; ty < NES_TILE_ROWS; ty++) {
        int py = ty * 8;
        uint16_t sx = (py < ppu->split_y) ? 0 : ppu->scroll_x;
        const uint16_t (*row_pal)[4] = (py < ppu->split_y) ? hud_pal565 : bg_pal565;
        int fine_x = sx & 7;
        int start_col = (sx >> 3) & 63;

        if (fine_x == 0) {
            for (int col = 0; col < NES_TILE_COLS; col++) {
                int vcol = (start_col + col) & 63;
                int nt = (vcol >> 5) & 1;
                int tx = vcol & 31;
                uint8_t tile_id = ppu->nametable[nt][ty * NES_TILE_COLS + tx];
                uint8_t pal_id = get_attr_pal(ppu, nt, tx, ty);
                const uint8_t *tp = nes_chr_tiles[CHR_BG_BASE + tile_id];

                uint16_t *dst = out_rgb565 + py * NES_SCREEN_W + col * 8;
                nes_asm_draw_bg_tile_8x8(dst, NES_SCREEN_W * sizeof(uint16_t), tp, row_pal[pal_id]);

                uint8_t *mp = bg_opaque + py * NES_SCREEN_W + col * 8;
                if (tile_id == 0x24) {
                    for (int r = 0; r < 8; r++) memset(mp + r * NES_SCREEN_W, 0, 8);
                } else {
                    for (int r = 0; r < 8; r++) {
                        for (int x = 0; x < 8; x++) mp[r * NES_SCREEN_W + x] = (tp[r * 8 + x] != 0);
                    }
                }
            }
        } else {
            for (int row = 0; row < 8; row++) {
                uint16_t *dst_row = out_rgb565 + (py + row) * NES_SCREEN_W;
                uint8_t  *msk_row = bg_opaque + (py + row) * NES_SCREEN_W;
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
                        const uint8_t *tr = &nes_chr_tiles[CHR_BG_BASE + tile_id][row * 8 + start_lx];
                        nes_asm_draw_bg_span(dst_row + x_out, tr, row_pal[pal_id], (uint32_t)count);
                        for (int k = 0; k < count; k++) {
                            msk_row[x_out + k] = (tile_id != 0x24 && tr[k] != 0);
                        }
                        x_out += count;
                    }
                }
            }
        }
    }

    /* --- Pass 2: OAM Sprites (64 entries, drawn back-to-front) --- */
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

                if (behind_bg && bg_opaque[dy * NES_SCREEN_W + dx]) continue;
                out_rgb565[dy * NES_SCREEN_W + dx] = nes_master_pal[ppu->pal_sp[pal_id][c] & 0x3F];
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
static uint8_t ascii_to_chr(char c)
{
    if (c >= '0' && c <= '9')      return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'Z')      return (uint8_t)(0x0A + (c - 'A'));
    if (c == '-')                  return 0x28;
    if (c == '*')                  return 0x29;
    if (c == '!')                  return 0x2B;
    if (c == '.')                  return 0xAF;
    if (c == '@')                  return 0xCF;
    return 0x24;
}

static void nt_puts(nes_ppu_t *ppu, int nt, int tx, int ty, const char *s)
{
    for (int i = 0; s[i] && (tx + i) < NES_TILE_COLS; i++) {
        ppu->nametable[nt][ty * NES_TILE_COLS + tx + i] = ascii_to_chr(s[i]);
    }
}

static void nt_puts_screen(nes_ppu_t *ppu, int cam_x, int scr_tx, int ty, const char *s)
{
    int base = (cam_x >> 3) + scr_tx;
    for (int i = 0; s[i]; i++) {
        int vcol = (base + i) & 63;
        int nt = (vcol >> 5) & 1;
        int tx = vcol & 31;
        ppu->nametable[nt][ty * NES_TILE_COLS + tx] = ascii_to_chr(s[i]);
        int attr_idx = (ty >> 2) * 8 + (tx >> 2);
        int shift = ((ty & 2) << 1) | (tx & 2);
        uint8_t mask = (uint8_t)(0x03u << shift);
        ppu->attr[nt][attr_idx] = (uint8_t)((ppu->attr[nt][attr_idx] & ~mask) | (2u << shift));
    }
}

static void hud_update(nes_ppu_t *ppu, uint32_t score, uint32_t coins,
                       int world, int stage, int timer_sec, int is_luigi, int hide_time)
{
    char buf[12];
    nt_puts(ppu, 0, 2, 1, is_luigi ? "LUIGI" : "MARIO");
    for (int k = 5; k >= 0; k--) {
        buf[k] = (char)('0' + (score % 10));
        score /= 10;
    }
    buf[6] = 0;
    nt_puts(ppu, 0, 2, 2, buf);

    /* Shimmering HUD coin icon (BG 0x2E, Palette 3) at tile (9, 2) + "*00" at (10, 2) */
    ppu->nametable[0][2 * NES_TILE_COLS + 9] = 0x2E;
    ppu->attr[0][2] = (uint8_t)((ppu->attr[0][2] & ~0x30u) | 0x30u);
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
    if (hide_time) {
        nt_puts(ppu, 0, 25, 2, "   ");
    } else {
        buf[0] = (char)('0' + ((timer_sec / 100) % 10));
        buf[1] = (char)('0' + ((timer_sec / 10) % 10));
        buf[2] = (char)('0' + (timer_sec % 10));
        buf[3] = 0;
        nt_puts(ppu, 0, 25, 2, buf);
    }
}

static void nes_ppu_set_area_palette(nes_ppu_t *ppu, const nes_level_t *lvl, nes_area_type_t area)
{
    uint8_t sky = 0x22;
    if (area == AREA_UNDERGROUND || area == AREA_CASTLE) sky = 0x0F;
    else if (area == AREA_UNDERWATER) sky = 0x21;
    if (lvl && lvl->bg_color >= 4) {
        sky = smb_bg_sky_tbl[lvl->bg_color & 7];
    }

    for (int p = 0; p < 4; p++) ppu->pal_bg[p][0] = sky;

    /* Foliage/pipe Palette 0 (Day green vs Mushroom red/tan vs Snow white/gray) */
    if (lvl && lvl->area_style == 1) {
        ppu->pal_bg[0][1] = 0x16; ppu->pal_bg[0][2] = 0x27; ppu->pal_bg[0][3] = 0x18;
    } else if (lvl && lvl->bg_color == 7) {
        ppu->pal_bg[0][1] = 0x30; ppu->pal_bg[0][2] = 0x10; ppu->pal_bg[0][3] = 0x00;
    } else {
        ppu->pal_bg[0][1] = 0x29; ppu->pal_bg[0][2] = 0x1A; ppu->pal_bg[0][3] = 0x0F;
    }

    if (area == AREA_UNDERGROUND) {
        ppu->pal_bg[0][1] = 0x29; ppu->pal_bg[0][2] = 0x1A; ppu->pal_bg[0][3] = 0x09;
        ppu->pal_bg[1][1] = 0x3C; ppu->pal_bg[1][2] = 0x1C; ppu->pal_bg[1][3] = 0x0F;
        ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x1C;
        ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x17; ppu->pal_bg[3][3] = 0x1C;

        ppu->pal_sp[1][1] = 0x1C; ppu->pal_sp[1][2] = 0x36; ppu->pal_sp[1][3] = 0x17;
        ppu->pal_sp[2][1] = 0x16; ppu->pal_sp[2][2] = 0x30; ppu->pal_sp[2][3] = 0x27;
        ppu->pal_sp[3][1] = 0x0C; ppu->pal_sp[3][2] = 0x3C; ppu->pal_sp[3][3] = 0x1C;
    } else if (area == AREA_CASTLE) {
        ppu->pal_bg[0][1] = 0x30; ppu->pal_bg[0][2] = 0x10; ppu->pal_bg[0][3] = 0x00;
        ppu->pal_bg[1][1] = 0x30; ppu->pal_bg[1][2] = 0x10; ppu->pal_bg[1][3] = 0x00;
        ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x16; ppu->pal_bg[2][3] = 0x00;
        ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x17; ppu->pal_bg[3][3] = 0x00;

        ppu->pal_sp[1][1] = 0x1C; ppu->pal_sp[1][2] = 0x36; ppu->pal_sp[1][3] = 0x17;
        ppu->pal_sp[2][1] = 0x16; ppu->pal_sp[2][2] = 0x30; ppu->pal_sp[2][3] = 0x27;
        ppu->pal_sp[3][1] = 0x00; ppu->pal_sp[3][2] = 0x30; ppu->pal_sp[3][3] = 0x10;
    } else if (area == AREA_UNDERWATER) {
        ppu->pal_bg[0][1] = 0x15; ppu->pal_bg[0][2] = 0x12; ppu->pal_bg[0][3] = 0x25;
        ppu->pal_bg[1][1] = 0x3A; ppu->pal_bg[1][2] = 0x1A; ppu->pal_bg[1][3] = 0x0F;
        ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x12; ppu->pal_bg[2][3] = 0x0F;
        ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x12; ppu->pal_bg[3][3] = 0x0F;

        ppu->pal_sp[1][1] = 0x10; ppu->pal_sp[1][2] = 0x30; ppu->pal_sp[1][3] = 0x27;
        ppu->pal_sp[2][1] = 0x16; ppu->pal_sp[2][2] = 0x30; ppu->pal_sp[2][3] = 0x27;
        ppu->pal_sp[3][1] = 0x0F; ppu->pal_sp[3][2] = 0x30; ppu->pal_sp[3][3] = 0x10;
    } else if (lvl && lvl->bg_color == 7) {
        ppu->pal_bg[1][1] = 0x30; ppu->pal_bg[1][2] = 0x21; ppu->pal_bg[1][3] = 0x0F;
        ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x0F;
        ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x17; ppu->pal_bg[3][3] = 0x0F;

        ppu->pal_sp[1][1] = 0x1A; ppu->pal_sp[1][2] = 0x30; ppu->pal_sp[1][3] = 0x27;
        ppu->pal_sp[2][1] = 0x16; ppu->pal_sp[2][2] = 0x30; ppu->pal_sp[2][3] = 0x27;
        ppu->pal_sp[3][1] = 0x0F; ppu->pal_sp[3][2] = 0x36; ppu->pal_sp[3][3] = 0x17;
    } else {
        ppu->pal_bg[1][1] = 0x36; ppu->pal_bg[1][2] = 0x17; ppu->pal_bg[1][3] = 0x0F;
        ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x0F;
        ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x17; ppu->pal_bg[3][3] = 0x0F;

        ppu->pal_sp[1][1] = 0x1A; ppu->pal_sp[1][2] = 0x30; ppu->pal_sp[1][3] = 0x27;
        ppu->pal_sp[2][1] = 0x16; ppu->pal_sp[2][2] = 0x30; ppu->pal_sp[2][3] = 0x27;
        ppu->pal_sp[3][1] = 0x0F; ppu->pal_sp[3][2] = 0x36; ppu->pal_sp[3][3] = 0x17;
    }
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
    ppu->scroll_x = 0;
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
    /* Title logo + (C)1985 NINTENDO: cols 4..26 -> Pal 3 (0xFF) */
    ppu->pal_bg[3][1] = 0x36; ppu->pal_bg[3][2] = 0x16; ppu->pal_bg[3][3] = 0x0F;
    ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x0F;
    for (int ay = 1; ay <= 3; ay++) {
        for (int ax = 1; ax <= 6; ax++) {
            ppu->attr[0][ay * 8 + ax] = 0xFF;
        }
    }
    for (int ay = 4; ay <= 5; ay++) {
        for (int ax = 2; ax <= 6; ax++) {
            ppu->attr[0][ay * 8 + ax] = 0xAA;
        }
    }

    char buf[12] = "TOP- 000000";
    uint32_t s = top_score;
    for (int k = 10; k >= 5; k--) {
        buf[k] = (char)('0' + (s % 10));
        s /= 10;
    }
    nt_puts(ppu, 0, 12, 23, buf);
}

/* Authentic SMB1 HalfwayPageData ($91BD, $91E9): returns checkpoint column or 0 */
static int smb_halfway_col(int world_1based, int stage_1based)
{
    int w = world_1based - 1;
    int l = stage_1based - 1;
    if (w < 0 || w > 7 || l < 0 || l > 3) return 0;
    uint8_t b = smb_halfway_page[w * 2 + ((l >> 1) & 1)];
    int pg = (l & 1) ? (b & 0x0F) : ((b >> 4) & 0x0F);
    return pg * 16;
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

    ents->bowser_world = (uint8_t)s_stages[stage_idx].world;
    nes_level_decode_area(lvl, smb_all_areas[area_i], atype);
    nes_ppu_set_area_palette(ppu, lvl, atype);
    nes_entities_init_stage(ents, smb_all_enemies[enemy_i], atype);
    nes_entities_spawn_pipe_piranhas(ents, lvl, stage_idx, 0);
    for (int c = 0; c < 18; c++) nes_level_stream_col(lvl, ppu, c);
    *last_streamed_col = 17;
    if (timer_sec) {
        static const int timers[4] = { 400, 400, 300, 200 };
        *timer_sec = timers[lvl->timer_setting & 3];
    }
    return atype;
}

/* --- 50 Hz PAL Multi-Frame SFX Queue (channels 0..2, never desyncing BGM on 3..6) --- */
enum {
    SFX_COIN = 1, SFX_JUMP, SFX_SPROUT, SFX_POWERUP, SFX_1UP,
    SFX_PIPE_SHRINK, SFX_STOMP, SFX_KICK, SFX_FIREBALL, SFX_BRICK,
    SFX_BOWSER_FALL, SFX_BOWSER_FLAME, SFX_BUMP, SFX_PAUSE
};

typedef struct { uint16_t hz; uint8_t frames; uint8_t wave; uint8_t vol; } sfx_step_t;

typedef struct {
    const sfx_step_t *seq;
    uint8_t len, idx, timer, ch;
} sfx_slot_t;

static const sfx_step_t s_sfx_coin[]    = { { 988, 4, SYNTH_SQUARE, 95 }, { 1319, 18, SYNTH_SQUARE, 95 } };
static const sfx_step_t s_sfx_jump[]    = { { 260, 2, SYNTH_SQUARE, 85 }, { 330, 2, SYNTH_SQUARE, 85 }, { 420, 2, SYNTH_SQUARE, 85 }, { 520, 3, SYNTH_SQUARE, 80 } };
static const sfx_step_t s_sfx_sprout[]  = { { 330, 3, SYNTH_SQUARE, 80 }, { 392, 3, SYNTH_SQUARE, 80 }, { 494, 3, SYNTH_SQUARE, 80 }, { 587, 3, SYNTH_SQUARE, 80 }, { 659, 4, SYNTH_SQUARE, 80 }, { 784, 5, SYNTH_SQUARE, 80 } };
static const sfx_step_t s_sfx_power[]   = { { 523, 2, SYNTH_SQUARE, 95 }, { 659, 2, SYNTH_SQUARE, 95 }, { 784, 2, SYNTH_SQUARE, 95 }, { 1047, 2, SYNTH_SQUARE, 95 }, { 587, 2, SYNTH_SQUARE, 95 }, { 740, 2, SYNTH_SQUARE, 95 }, { 880, 2, SYNTH_SQUARE, 95 }, { 1175, 4, SYNTH_SQUARE, 95 }, { 1047, 6, SYNTH_SQUARE, 95 } };
static const sfx_step_t s_sfx_1up[]     = { { 1319, 4, SYNTH_SQUARE, 95 }, { 1568, 4, SYNTH_SQUARE, 95 }, { 2637, 4, SYNTH_SQUARE, 95 }, { 2093, 4, SYNTH_SQUARE, 95 }, { 2349, 4, SYNTH_SQUARE, 95 }, { 3136, 8, SYNTH_SQUARE, 95 } };
static const sfx_step_t s_sfx_pipe[]    = { { 440, 3, SYNTH_TRIANGLE, 95 }, { 330, 3, SYNTH_TRIANGLE, 95 }, { 220, 4, SYNTH_TRIANGLE, 95 }, { 440, 3, SYNTH_TRIANGLE, 95 }, { 330, 3, SYNTH_TRIANGLE, 95 }, { 180, 5, SYNTH_TRIANGLE, 95 } };
static const sfx_step_t s_sfx_stomp[]   = { { 180, 1, SYNTH_SQUARE, 95 }, { 340, 2, SYNTH_SQUARE, 95 }, { 210, 2, SYNTH_SQUARE, 85 } };
static const sfx_step_t s_sfx_kick[]    = { { 320, 2, SYNTH_SQUARE, 95 }, { 540, 3, SYNTH_SQUARE, 90 } };
static const sfx_step_t s_sfx_fire[]    = { { 780, 2, SYNTH_SQUARE, 80 }, { 540, 2, SYNTH_SQUARE, 75 } };
static const sfx_step_t s_sfx_brick[]   = { { 220, 2, SYNTH_NOISE, 90 }, { 140, 3, SYNTH_NOISE, 85 } };
static const sfx_step_t s_sfx_bump[]    = { { 160, 2, SYNTH_TRIANGLE, 75 }, { 120, 2, SYNTH_TRIANGLE, 65 } };
static const sfx_step_t s_sfx_bflame[]  = { { 180, 4, SYNTH_NOISE, 85 }, { 120, 8, SYNTH_NOISE, 75 } };
static const sfx_step_t s_sfx_bfall[]   = { { 330, 4, SYNTH_TRIANGLE, 95 }, { 260, 4, SYNTH_TRIANGLE, 95 }, { 196, 5, SYNTH_TRIANGLE, 95 }, { 130, 8, SYNTH_TRIANGLE, 95 } };
static const sfx_step_t s_sfx_pause[]   = { { 1319, 3, SYNTH_SQUARE, 85 }, { 1047, 3, SYNTH_SQUARE, 85 }, { 1319, 3, SYNTH_SQUARE, 85 }, { 1568, 6, SYNTH_SQUARE, 85 } };

static void sfx_trigger(sfx_slot_t *s, int id)
{
    const sfx_step_t *p = NULL;
    uint8_t n = 0, ch = 0;
    if (id == SFX_COIN)              { p = s_sfx_coin;   n = 2; ch = 1; }
    else if (id == SFX_JUMP)         { p = s_sfx_jump;   n = 4; ch = 0; }
    else if (id == SFX_SPROUT)       { p = s_sfx_sprout; n = 6; ch = 1; }
    else if (id == SFX_POWERUP)      { p = s_sfx_power;  n = 9; ch = 1; }
    else if (id == SFX_1UP)          { p = s_sfx_1up;    n = 6; ch = 1; }
    else if (id == SFX_PIPE_SHRINK)  { p = s_sfx_pipe;   n = 6; ch = 2; }
    else if (id == SFX_STOMP)        { p = s_sfx_stomp;  n = 3; ch = 2; }
    else if (id == SFX_KICK)         { p = s_sfx_kick;   n = 2; ch = 2; }
    else if (id == SFX_FIREBALL)     { p = s_sfx_fire;   n = 2; ch = 0; }
    else if (id == SFX_BRICK)        { p = s_sfx_brick;  n = 2; ch = 2; }
    else if (id == SFX_BUMP)         { p = s_sfx_bump;   n = 2; ch = 2; }
    else if (id == SFX_BOWSER_FLAME) { p = s_sfx_bflame; n = 2; ch = 2; }
    else if (id == SFX_BOWSER_FALL)  { p = s_sfx_bfall;  n = 4; ch = 2; }
    else if (id == SFX_PAUSE)        { p = s_sfx_pause;  n = 4; ch = 1; }
    if (p) s[ch] = (sfx_slot_t){ p, n, 0, 1, ch };
}

static void sfx_tick(sfx_slot_t *s)
{
    for (int i = 0; i < 3; i++) {
        if (!s[i].seq) continue;
        if (--s[i].timer == 0) {
            if (s[i].idx >= s[i].len) {
                s[i].seq = NULL;
            } else {
                const sfx_step_t *st = &s[i].seq[s[i].idx++];
                s[i].timer = st->frames ? st->frames : 1;
                audio_note(s[i].ch, (float)st->hz, (uint32_t)st->frames * NES_PAL_TICK_MS, st->wave, st->vol);
            }
        }
    }
}

static void nes_audio_configure(void)
{
    audio_reset();
    volatile uint8_t *regs = audio_regs();
    for (unsigned ch = 0; ch < 7; ch++) {
        regs[ch * SYNTH_VOICE_BYTES + SYNTH_REVERB] = 0;
        regs[ch * SYNTH_VOICE_BYTES + SYNTH_FLAGS]  = SYNTH_FLAG_RAW;
    }
    audio_duty(0, 64); audio_duty(1, 64); audio_duty(3, 64); audio_duty(5, 128);
    audio_envelope(0, 0, 4,  200, 1);
    audio_envelope(1, 0, 8,  190, 2);
    audio_envelope(2, 0, 6,  180, 1);
    audio_envelope(3, 0, 14, 155, 2); /* Pulse 2 (lead) */
    audio_envelope(4, 0, 0,  255, 1); /* Triangle (bass) */
    audio_envelope(5, 0, 14, 155, 2); /* Pulse 1 (harmony) */
    audio_envelope(6, 0, 6,  0,   1); /* Noise (hi-hat/snare/kick) */
}

static void nes_audio_silence_bgm(void)
{
    for (unsigned ch = 3; ch <= 6; ch++) audio_note_off(ch);
}

static uint32_t gate_ms(uint8_t len_frames, int hurry, uint32_t scale_ms)
{
    uint32_t lf = len_frames ? len_frames : 1u;
    if (hurry) {
        lf = (lf * 2u) / 3u;
        if (lf < 2u) lf = 2u;
    }
    uint32_t ms = lf * scale_ms;
    return (ms < 25u) ? 25u : ms;
}

static void play_music_step(const smb_step_t *n, int hurry)
{
    if (n->trig & 0x01u) {
        if (n->p2_hz > 0) audio_note(3, (float)n->p2_hz, gate_ms(n->p2_len, hurry, 19u), SYNTH_SQUARE, 74);
        else              audio_note_off(3);
    }
    if (n->trig & 0x02u) {
        if (n->p1_hz > 0) audio_note(5, (float)n->p1_hz, gate_ms(n->p1_len, hurry, 19u), SYNTH_SQUARE, 66);
        else              audio_note_off(5);
    }
    if (n->trig & 0x04u) {
        if (n->tri_hz > 0) audio_note(4, (float)n->tri_hz, gate_ms(n->tri_len, hurry, 20u), SYNTH_TRIANGLE, 128);
        else               audio_note_off(4);
    }
    if ((n->trig & 0x08u) && n->noise > 0) {
        static const float    nfq[4] = { 0.0f, 1400.0f, 11000.0f, 11000.0f };
        static const uint32_t ngt[4] = { 0u,   35u,     52u,      22u };
        static const int      nvl[4] = { 0,    64,      56,       46 };
        uint8_t nc = n->noise & 3u;
        audio_note(6, nfq[nc], ngt[nc], SYNTH_NOISE, nvl[nc]);
    }
}

static inline void emit_oam_ppu(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
                                uint8_t tile, uint8_t attr)
{
    if (*oam_idx >= 64) return;
    if (sx < 0 || sx >= NES_SCREEN_W || sy < 0 || sy >= NES_SCREEN_H) return;
    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){
        .y = (uint8_t)sy, .tile = tile, .attr = attr, .x = (uint8_t)sx
    };
}

/* Authentic PlayerGfxTbl ($EE1E..$EEE6) poses verified from PAL PRG-ROM + CHR-ROM */
static void draw_mario_sprite(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
                              int size_mode /* 0=Small, 1=Big, 2=Medium */,
                              int pose, int facing_left, int behind_bg)
{
    static const uint8_t s_small_gfx[11][4] = {
        { 0x3A, 0x37, 0x4F, 0x4F }, /*  0: Stand (+B8, symmetric body 0x4F) */
        { 0x32, 0x33, 0x34, 0x35 }, /*  1: Walk 1 (+60) */
        { 0x36, 0x37, 0x38, 0x39 }, /*  2: Walk 2 (+68) */
        { 0x3A, 0x37, 0x3B, 0x3C }, /*  3: Walk 3 (+70) */
        { 0x32, 0x41, 0x42, 0x43 }, /*  4: Jump (+80) */
        { 0x3D, 0x3E, 0x3F, 0x40 }, /*  5: Skid (+78) */
        { 0x32, 0x33, 0x44, 0x45 }, /*  6: Swim 1 (+88) */
        { 0x32, 0x33, 0x44, 0x47 }, /*  7: Swim 2 (+90) */
        { 0x32, 0x33, 0x48, 0x49 }, /*  8: Swim 3 (+98) */
        { 0x32, 0x33, 0x90, 0x91 }, /*  9: Climb 1 (+A0) */
        { 0x3A, 0x37, 0x92, 0x93 }, /* 10: Climb 2 (+A8) */
    };
    static const uint8_t s_big_gfx[13][8] = {
        { 0x00, 0x01, 0x4C, 0x4D, 0x4A, 0x4A, 0x4B, 0x4B }, /*  0: Stand (+C8, real idle!) */
        { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07 }, /*  1: Walk 1 (+00) */
        { 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F }, /*  2: Walk 2 (+08) */
        { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17 }, /*  3: Walk 3 (+10) */
        { 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27 }, /*  4: Jump (+20) */
        { 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F }, /*  5: Skid (+18) */
        { 0xFC, 0xFC, 0x08, 0x09, 0x58, 0x59, 0x5A, 0x5A }, /*  6: Crouch (+50) */
        { 0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x5C, 0x5D }, /*  7: Climb 1 (+40) */
        { 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x5E, 0x5F }, /*  8: Climb 2 (+48) */
        { 0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D }, /*  9: Swim 1 (+28) */
        { 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x30, 0x2C, 0x2D }, /* 10: Swim 2 (+30) */
        { 0x08, 0x09, 0x0A, 0x0B, 0x2E, 0x2F, 0x2C, 0x2D }, /* 11: Swim 3 (+38) */
        { 0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x0E, 0x0F }, /* 12: Fire Throw (+58) */
    };
    static const uint8_t s_med_grow[8] = { 0xFC, 0xFC, 0x00, 0x01, 0x4C, 0x4D, 0x4E, 0x4E }; /* +C0 */

    uint8_t attr = (uint8_t)((facing_left ? NES_OAM_FLIP_H : 0) |
                             (behind_bg ? NES_OAM_BEHIND_BG : 0));
    if (size_mode == 0) {
        const uint8_t *g = s_small_gfx[(pose >= 0 && pose < 11) ? pose : 0];
        emit_oam_ppu(ppu, oam_idx, sx,     sy, facing_left ? g[1] : g[0], attr);
        emit_oam_ppu(ppu, oam_idx, sx + 8, sy, facing_left ? g[0] : g[1], attr);
        if (g[2] == g[3]) {
            uint8_t p_attr = behind_bg ? NES_OAM_BEHIND_BG : 0;
            emit_oam_ppu(ppu, oam_idx, sx,     sy + 8, g[2], p_attr);
            emit_oam_ppu(ppu, oam_idx, sx + 8, sy + 8, g[2], (uint8_t)(NES_OAM_FLIP_H | p_attr));
        } else {
            emit_oam_ppu(ppu, oam_idx, sx,     sy + 8, facing_left ? g[3] : g[2], attr);
            emit_oam_ppu(ppu, oam_idx, sx + 8, sy + 8, facing_left ? g[2] : g[3], attr);
        }
    } else {
        const uint8_t *g = (size_mode == 2) ? s_med_grow : s_big_gfx[(pose >= 0 && pose < 13) ? pose : 0];
        for (int row = 0; row < 4; row++) {
            uint8_t lt = g[row * 2];
            uint8_t rt = g[row * 2 + 1];
            if (lt == 0xFC && rt == 0xFC) continue;
            int ry = sy - 16 + row * 8;
            if (lt == rt) {
                uint8_t p_attr = behind_bg ? NES_OAM_BEHIND_BG : 0;
                emit_oam_ppu(ppu, oam_idx, sx,     ry, lt, p_attr);
                emit_oam_ppu(ppu, oam_idx, sx + 8, ry, lt, (uint8_t)(NES_OAM_FLIP_H | p_attr));
            } else {
                emit_oam_ppu(ppu, oam_idx, sx,     ry, facing_left ? rt : lt, attr);
                emit_oam_ppu(ppu, oam_idx, sx + 8, ry, facing_left ? lt : rt, attr);
            }
        }
    }
}

static void draw_small_stand(nes_ppu_t *ppu, int *oam_idx, int sx, int sy, uint8_t attr)
{
    draw_mario_sprite(ppu, oam_idx, sx, sy, 0, 0, (attr & NES_OAM_FLIP_H) != 0, 0);
}

static void draw_black_screen(nes_ppu_t *ppu, int world, int stage, int lives,
                              int is_luigi, int mode /* 0=PRE_STAGE, 1=TIME_UP, 2=GAME_OVER */)
{
    ppu->scroll_x = 0;
    memset(ppu->nametable, 0x24, sizeof(ppu->nametable));
    memset(ppu->attr, 0xAA, sizeof(ppu->attr));
    for (int p = 0; p < 4; p++) ppu->pal_bg[p][0] = 0x0F;
    ppu->pal_bg[2][1] = 0x30; ppu->pal_bg[2][2] = 0x21; ppu->pal_bg[2][3] = 0x0F;
    ppu->pal_bg[3][1] = 0x27; ppu->pal_bg[3][2] = 0x17; ppu->pal_bg[3][3] = 0x0F;
    nes_asm_clear_oam(ppu->oam, 64);

    if (mode == 2) {
        if (is_luigi) nt_puts(ppu, 0, 12, 12, "LUIGI");
        else          nt_puts(ppu, 0, 12, 12, "MARIO");
        nt_puts(ppu, 0, 11, 14, "GAME OVER");
    } else if (mode == 1) {
        nt_puts(ppu, 0, 12, 14, "TIME UP");
    } else {
        char buf[16];
        buf[0] = 'W'; buf[1] = 'O'; buf[2] = 'R'; buf[3] = 'L'; buf[4] = 'D';
        buf[5] = ' '; buf[6] = (char)('0' + (world % 10)); buf[7] = '-';
        buf[8] = (char)('0' + (stage % 10)); buf[9] = 0;
        nt_puts(ppu, 0, 11, 10, buf);
        buf[0] = '*'; buf[1] = ' ';
        buf[2] = (char)('0' + ((lives / 10) % 10));
        buf[3] = (char)('0' + (lives % 10)); buf[4] = 0;
        nt_puts(ppu, 0, 15, 14, buf);
        ppu->pal_sp[0][1] = is_luigi ? 0x30 : 0x16;
        ppu->pal_sp[0][2] = 0x27;
        ppu->pal_sp[0][3] = is_luigi ? 0x1A : 0x18;
        int oam_idx = 0;
        draw_small_stand(ppu, &oam_idx, 96, 104, 0);
    }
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
    sfx_slot_t sfx[3] = { {0}, {0}, {0} };
    int in_subarea = 0;
    int return_col = 163;
    int flag_anim = 0;
    int flag_y = 48;
    int grow_timer = 0;
    int death_timer = 0;
    int death_is_pit = 0;
    uint32_t death_freeze_frame = 0;
    uint32_t walk_phase = 0;
    int pre_timer = 0;
    int pre_mode = 0; /* 0 = WORLD X-Y, 1 = TIME UP, 2 = GAME OVER */
    int time_up_flag = 0;
    int hurry_played = 0, hurry_timer = 0, hurry_step = 0;
    int bump_col = -1, bump_row = -1, bump_timer = 0, bump_is_used = 0;
    uint8_t bump_mt = MT_SMB_EMPTY;
    int coin_block_timer = 0;       /* $079D: 11 * 18 = 198 PAL frames for multi-coin brick */
    int active_coin_col = -1, active_coin_row = -1;
    uint32_t stage_coins = 0;       /* $0748 CoinTally within current world-stage (-3 check) */
    int hidden_1up_ok = 1;          /* $075D Hidden1UpFlag ($B2C2 / $9B03) */
    int run_hold_timer = 0;         /* $0783 RunButtonsHold (10 PAL frames after releasing B) */
    int pipe_anim_timer = 0;        /* Smooth vertical/sideways pipe entry slide ($B1E5/$B206) */
    int pipe_anim_sideways = 0;
    int pipe_anim_col = -1;
    int bridge_step = 0;
    int checkpoint_reached = 0;
    int climbing_vine = 0;
    int warp_text_drawn = 0;
    int fire_throw_timer = 0;       /* Pose 12 (+58) during fireball throw */
    int castle_loop_ok = 0;         /* ROM $06D9 correct steps in 7-4 maze */
    int castle_loop_checks = 0;     /* ROM $06DA total checks in 7-4 maze */
    int last_loop_page = -1;        /* Guard against multi-frame loop re-evaluation */

    typedef struct {
        int stage_idx, lives, is_big, checkpoint;
        uint32_t score, coins;
    } smb_player_save_t;
    smb_player_save_t p_save[2] = {
        { 0, 3, 0, 0, 0, 0 },
        { 0, 3, 0, 0, 0, 0 }
    };
    int num_players = 1;
    int cur_player = 0;

    /* Mario state in 24.8 fixed point */
    int32_t pos_x = (48 << 8);
    int32_t vel_x = 0;
    nes_player_phys_t mario_y = {
        .pos_y = (192 << 8), .vel_y = 0,
        .grav_hold = 0x0020, .grav_fall = 0x0070, .jump_latch = 0
    };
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
    int pause_debounce = 0;         /* $0777: 0x2B (43) PAL frames pause lockout */
    int interval_timer = 17;        /* $077F: 17->0 (18 PAL frames = 0.36s) */
    int game_timer_ticks = 20;      /* $0787: 20 PAL frames = 0.40s per SMB timer sec */
    int demo_timer = 24 * 18;       /* $07A2: 24 * 18 PAL frames (~8.64s) until attract demo */
    int demo_mode = 0;
    int demo_idx = 0;
    int demo_step_frames = 0;
    int primary_hard_mode = 0;      /* $07FC: unlocked by beating 8-4 (enables B World Select) */
    int secondary_hard_mode = 0;    /* $07FD: last world reached before Game Over (B+Start continue) */
    int world_sel = 0;
    int menu_sel = 0;
    int paused = 0;
    /* 0 = TITLE, 1 = PLAYING, 2 = GAME_OVER, 3 = FLAGPOLE, 4 = DEATH, 5 = CASTLE_CLEAR, 6 = PRE_STAGE */
    int game_state = 0;
    int flag_fireworks = 0;
    int fw_timer = 0, fw_delay = 0, fw_idx = 0;
    int castle_timer = 0;
    int max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
    if (max_scroll_x < 0) max_scroll_x = 0;
    int cam_x = 0;
    draw_title_screen(&ppu, top_score);
    hud_update(&ppu, score, coins, 1, 1, timer_sec, 0, 1);

    static const uint8_t s_demo_actions[21] = {
        0x01, 0x80, 0x02, 0x81, 0x41, 0x80, 0x01, 0x42, 0xC2, 0x02, 0x80,
        0x41, 0xC1, 0x41, 0xC1, 0x01, 0xC1, 0x01, 0x02, 0x80, 0x00
    };
    static const uint8_t s_demo_timings[22] = {
        0x9B, 0x10, 0x18, 0x05, 0x2C, 0x20, 0x24, 0x15, 0x5A, 0x10, 0x20,
        0x28, 0x30, 0x20, 0x10, 0x80, 0x20, 0x30, 0x30, 0x01, 0xFF, 0x00
    };

    /* Drain any leftover keypress (e.g. Enter/A used to launch from Games menu) */
    while (input_remote_getc() >= 0) {}
    while (hid_getc() >= 0) {}
    nes_audio_configure();
    int title_armed = 0;
    uint32_t prev_btn = 0;

    /* Serial remote input state (holds direction for a few frames per keypress) */
    int remote_dir = 0;
    int remote_hold = 0;

    for (;;) {
        uint32_t t0 = timer_ticks();
        watchdog_pet();

        int quit = 0;
        uint32_t pad_out[INPUT_PLAYERS];
        int local_player = -1;
        /* Poll USB/BT/net and read gamepad-only buttons (text=1 excludes bm's default
         * keyboard action keys Space/Z/J/X/K/Enter/Tab). */
        uint32_t btn = input_players(pad_out, 1, &quit, &local_player);
        if (quit) break;
        while (hid_getc() >= 0) {}

        /* Keyboard directions: arrows, WASD, keypad */
        if (hid_usage_held(0x50) || hid_usage_held(0x04) || hid_usage_held(0x5C)) btn |= HID_LEFT;
        if (hid_usage_held(0x4F) || hid_usage_held(0x07) || hid_usage_held(0x5E)) btn |= HID_RIGHT;
        if (hid_usage_held(0x52) || hid_usage_held(0x1A) || hid_usage_held(0x60)) btn |= HID_UP;
        if (hid_usage_held(0x51) || hid_usage_held(0x16) || hid_usage_held(0x5A)) btn |= HID_DOWN;

        /* Keyboard action buttons — mapped EXCLUSIVELY to:
         *   'o' (0x12) -> A, 'p' (0x13) -> B, ',' (0x36) -> SELECT, '.' (0x37) -> START */
        if (hid_usage_held(0x12)) btn |= HID_A;
        if (hid_usage_held(0x13)) btn |= HID_B;
        if (hid_usage_held(0x36)) btn |= HID_SELECT;
        if (hid_usage_held(0x37)) btn |= HID_START;

        uint32_t edge = btn & ~prev_btn;
        prev_btn = btn;

        int dir = 0;
        int jump_held      = (btn & HID_A) != 0;
        int jump_edge      = (edge & HID_A) != 0;
        int up_held        = (btn & HID_UP) != 0;
        int down_held      = (btn & HID_DOWN) != 0;
        int run_held       = (btn & HID_B) != 0;
        int fire_edge      = (edge & HID_B) != 0;
        int select_pressed = (edge & HID_SELECT) != 0;
        int start_pressed  = (edge & HID_START) != 0;
        if (btn & HID_LEFT)  dir -= 1;
        if (btn & HID_RIGHT) dir += 1;

        /* Also accept UART / QEMU serial keys using the same exclusive action map */
        int ch;
        int next_stage = 0;
        while ((ch = input_remote_getc()) >= 0) {
            if (ch == 'q' || ch == 'Q' || ch == 0x1B) { quit = 1; break; }
            if (ch == 'a' || ch == 'A') { remote_dir = -1; remote_hold = 12; }
            if (ch == 'd' || ch == 'D') { remote_dir =  1; remote_hold = 12; }
            if (ch == 'w' || ch == 'W') { up_held = 1; }
            if (ch == 's' || ch == 'S') { down_held = 1; }
            if (ch == 'o' || ch == 'O') { jump_held = 1; jump_edge = 1; }
            if (ch == 'p' || ch == 'P') { run_held = 1; fire_edge = 1; }
            if (ch == ',') { select_pressed = 1; }
            if (ch == '.') { start_pressed = 1; }
            if (ch == 'n' || ch == 'N') next_stage = 1;
        }
        if (quit) break;

        /* Advance multi-frame SFX engine every tick */
        sfx_tick(sfx);

        if (game_state == 0) {
            /* Title Screen ($8245): Select toggles 1P/2P, B cycles World if Hard Mode unlocked,
             * Start (or B+Start for Continue World) starts game, DemoTimer==0 runs 1-1 attract demo. */
            if (!title_armed) {
                if (frame >= 10 && (btn & (HID_A | HID_B | HID_START | HID_SELECT)) == 0 && !start_pressed && !select_pressed) {
                    title_armed = 1;
                }
            } else {
                if (select_pressed || (edge & (HID_DOWN | HID_UP))) {
                    menu_sel ^= 1;
                    demo_timer = 24 * 18;
                }
                if (primary_hard_mode && fire_edge && !start_pressed) {
                    world_sel = (world_sel + 1) & 7;
                    demo_timer = 24 * 18;
                    hud_update(&ppu, score, coins, world_sel + 1, 1, timer_sec, 0, 1);
                }
                if (!start_pressed && !next_stage && demo_timer > 0) {
                    demo_timer--;
                    if (demo_timer == 0) {
                        /* Launch Attract Demo in World 1-1 ($8264 / DemoEngine $836B) */
                        demo_mode = 1;
                        demo_idx = 0;
                        demo_step_frames = s_demo_timings[0];
                        paused = 0;
                        stage_idx = 0; is_big = 0; checkpoint_reached = 0;
                        in_subarea = 0; climbing_vine = 0;
                        hurry_played = 0; hurry_timer = 0; hurry_step = 0;
                        warp_text_drawn = 0; star_timer = 0; invuln = 0; bump_timer = 0;
                        cur_atype = load_stage(0, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                        max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                        if (max_scroll_x < 0) max_scroll_x = 0;
                        cam_x = 0; ppu.scroll_x = 0;
                        pos_x = (40 << 8); vel_x = 0;
                        mario_y.pos_y = stage_spawn_y(&lvl);
                        mario_y.vel_y = 0;
                        game_state = 1;
                        nes_ppu_render_frame(&ppu, nes_fb);
                        blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                        frame++;
                        while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                        continue;
                    }
                }
                if (start_pressed || next_stage) {
                    paused = 0;
                    demo_mode = 0;
                    if (score > top_score) top_score = score;
                    num_players = menu_sel + 1;
                    cur_player = 0;
                    int start_w = primary_hard_mode ? world_sel : (run_held ? secondary_hard_mode : 0);
                    if (start_w < 0 || start_w > 7) start_w = 0;
                    stage_idx = start_w * 4;
                    lives = 3; is_big = 0; score = 0; coins = 0; stage_coins = 0;
                    hidden_1up_ok = (start_w == 0) ? 1 : 0; /* $82E9 sets $075D on 1-1 start */
                    checkpoint_reached = 0; in_subarea = 0; climbing_vine = 0;
                    p_save[0] = (smb_player_save_t){ stage_idx, 3, 0, 0, 0, 0 };
                    p_save[1] = (smb_player_save_t){ stage_idx, 3, 0, 0, 0, 0 };
                    pre_mode = 0; pre_timer = 126; time_up_flag = 0;
                    draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                      lives, 0, 0);
                    hud_update(&ppu, score, coins, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                               timer_sec, 0, 1);
                    game_state = 6;
                    nes_ppu_render_frame(&ppu, nes_fb);
                    blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                    frame++;
                    while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                    continue;
                }
            }
        } else if (game_state == 6) {
            /* Black Interstitial ($8567): WORLD X-Y (126 PAL f) / TIME UP (126 PAL f) / GAME OVER */
            pre_timer--;
            if (pre_mode == 2 && music_timer > 0 && --music_timer == 0) {
                uint32_t glen = (uint32_t)(sizeof(smb_sfx_gameover) / sizeof(smb_sfx_gameover[0]));
                if (music_step < glen) {
                    const smb_step_t *n = &smb_sfx_gameover[music_step++];
                    uint32_t f = n->frames ? n->frames : 8u;
                    music_timer = f;
                    play_music_step(n, 0);
                }
            }
            if (pre_timer <= 0 || (pre_mode == 2 && start_pressed)) {
                if (pre_mode == 1) {
                    /* TIME UP finished -> either GAME OVER or WORLD X-Y */
                    if (lives > 0) {
                        pre_mode = 0; pre_timer = 126;
                        draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                          lives, cur_player == 1, 0);
                        hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                                   s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                    } else {
                        pre_mode = 2; pre_timer = 200;
                        music_step = 0; music_timer = 1;
                        draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                          0, cur_player == 1, 2);
                        hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                                   s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                    }
                } else if (pre_mode == 2) {
                    /* GAME OVER finished -> surviving 2P or save SecondaryHardMode ($9254) & Title Screen */
                    if (num_players == 2 && p_save[cur_player ^ 1].lives > 0) {
                        cur_player ^= 1;
                        stage_idx          = p_save[cur_player].stage_idx;
                        lives              = p_save[cur_player].lives;
                        is_big             = p_save[cur_player].is_big;
                        score              = p_save[cur_player].score;
                        coins              = p_save[cur_player].coins;
                        checkpoint_reached = p_save[cur_player].checkpoint;
                        pre_mode = 0; pre_timer = 126;
                        draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                          lives, cur_player == 1, 0);
                        hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                                   s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                    } else {
                        secondary_hard_mode = s_stages[stage_idx].world - 1;
                        if (score > top_score) top_score = score;
                        lives = 3; score = 0; coins = 0; is_big = 0;
                        stage_idx = 0; checkpoint_reached = 0; in_subarea = 0;
                        bump_timer = 0; demo_mode = 0; demo_timer = 24 * 18;
                        cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                        music_step = 0; music_timer = 1;
                        max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                        if (max_scroll_x < 0) max_scroll_x = 0;
                        pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                        mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                        draw_title_screen(&ppu, top_score);
                        hud_update(&ppu, score, coins, primary_hard_mode ? (world_sel + 1) : 1, 1, timer_sec, 0, 1);
                        title_armed = 0;
                        game_state = 0;
                    }
                } else {
                    /* WORLD X-Y finished -> start stage */
                    in_subarea = 0; climbing_vine = 0;
                    hurry_played = 0; hurry_timer = 0; hurry_step = 0;
                    warp_text_drawn = 0; star_timer = 0; invuln = 0;
                    bump_timer = 0;
                    coin_block_timer = 0; active_coin_col = -1; active_coin_row = -1;
                    stage_coins = 0; run_hold_timer = 0; pipe_anim_timer = 0;
                    fire_throw_timer = 0; castle_loop_ok = 0; castle_loop_checks = 0; last_loop_page = -1;
                    game_timer_ticks = 20;
                    ents.hard_mode = (uint8_t)primary_hard_mode;
                    cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                    if (!hidden_1up_ok) {
                        for (int r = 0; r < NES_LEVEL_ROWS; r++) {
                            for (int c = 0; c < lvl.width_cols; c++) {
                                if (lvl.meta[r][c] == META_HIDDEN_1UP) lvl.meta[r][c] = META_NONE;
                            }
                        }
                    }
                    if (s_stages[stage_idx].stage == 1) hidden_1up_ok = 0; /* $9B03 clears $075D after area-1 spawns */
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    if (checkpoint_reached) {
                        int cp_col = smb_halfway_col(s_stages[stage_idx].world, s_stages[stage_idx].stage);
                        if (cp_col > 0 && cp_col < lvl.width_cols) {
                            cam_x = (cp_col > 4) ? ((cp_col - 3) * 16) : 0;
                            if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                            int sc = cam_x >> 4;
                            for (int c = sc; c < sc + 18 && c < lvl.width_cols; c++) {
                                nes_level_stream_col(&lvl, &ppu, c);
                            }
                            last_streamed_col = sc + 17;
                            pos_x = ((cp_col * 16) << 8);
                        } else {
                            cam_x = 0;
                            pos_x = (48 << 8);
                        }
                    } else {
                        cam_x = 0;
                        pos_x = (48 << 8);
                    }
                    ppu.scroll_x = (uint16_t)(cam_x & 511);
                    vel_x = 0;
                    mario_y.pos_y = stage_spawn_y(&lvl);
                    mario_y.vel_y = 0;
                    mario_y.grav_hold = 0x0020; mario_y.grav_fall = 0x0070; mario_y.jump_latch = 0;
                    music_step = 0; music_timer = 1;
                    hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                               s_stages[stage_idx].stage, timer_sec, cur_player == 1, 0);
                    game_state = 1;
                }
            }
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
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
                if (cam_x < max_scroll_x && ((pos_x >> 8) - cam_x) > 120) {
                    cam_x = (pos_x >> 8) - 120;
                    if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                    ppu.scroll_x = (uint16_t)(cam_x & 511);
                }
            } else if (timer_sec > 0) {
                int step = (timer_sec >= 8) ? 8 : timer_sec;
                timer_sec -= step;
                score += (uint32_t)step * 50u;
                audio_note(1, 1318.5f, 18, SYNTH_SQUARE, 55);
            } else if (fw_timer > 0) {
                fw_timer--;
            } else if (flag_fireworks > 0) {
                if (fw_delay > 0) {
                    fw_delay--;
                } else {
                    flag_fireworks--;
                    fw_idx++;
                    fw_timer = 15;
                    fw_delay = 12;
                    score += 500;
                    audio_note(2, 180.0f, 120, SYNTH_NOISE, 95);
                }
            } else if (flag_anim > 170 && flag_fireworks == 0 && fw_timer == 0) {
                nes_audio_silence_bgm();
                /* Hidden1UpFlag check on completing stage -3 ($B303 / $B2C2) */
                if (s_stages[stage_idx].stage == 3) {
                    static const uint32_t s_h1up_req[8] = { 0x15, 0x23, 0x16, 0x1B, 0x17, 0x18, 0x23, 0x63 };
                    int w0 = s_stages[stage_idx].world - 1;
                    if (w0 >= 0 && w0 < 8 && stage_coins >= s_h1up_req[w0]) hidden_1up_ok = 1;
                }
                stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
                checkpoint_reached = 0;
                pre_mode = 0; pre_timer = 126; time_up_flag = 0;
                draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                  lives, cur_player == 1, 0);
                hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                           s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                game_state = 6;
                nes_ppu_render_frame(&ppu, nes_fb);
                blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                frame++;
                while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                continue;
            }
            if (music_timer > 0 && --music_timer == 0) {
                uint32_t flen = (uint32_t)(sizeof(smb_sfx_flagpole) / sizeof(smb_sfx_flagpole[0]));
                if (music_step < flen) {
                    const smb_step_t *n = &smb_sfx_flagpole[music_step++];
                    uint32_t f = n->frames ? n->frames : 6u;
                    music_timer = f;
                    play_music_step(n, 0);
                }
            }
            nes_asm_clear_oam(ppu.oam, 64);
            int oam_idx = 0;
            int mx = (pos_x >> 8) - cam_x;
            int my = mario_y.pos_y >> 8;
            if ((pos_x >> 12) < lvl.flag_col + 5) {
                int pose = (py < 192 && flag_anim < 80) ? (is_big ? 7 : 9) : (1 + ((flag_anim >> 2) % 3));
                draw_mario_sprite(&ppu, &oam_idx, mx, my, is_big ? 1 : 0, pose, 0, 0);
            }
            int fx = lvl.flag_col * 16 - cam_x - 8;
            emit_oam_ppu(&ppu, &oam_idx, fx,     flag_y,     0x7E, 1);
            emit_oam_ppu(&ppu, &oam_idx, fx + 8, flag_y,     0x7F, 1);
            emit_oam_ppu(&ppu, &oam_idx, fx + 8, flag_y + 8, 0x7E, 1);
            if (fw_timer > 0) {
                static const uint8_t s_fw_tiles[3] = { 0x68, 0x67, 0x66 };
                static const uint8_t s_fw_pos[6][2] = {
                    { 112, 48 }, { 168, 64 }, { 136, 40 },
                    { 184, 52 }, {  96, 68 }, { 152, 44 }
                };
                int phase = (15 - fw_timer) / 5;
                if (phase < 0) phase = 0;
                if (phase > 2) phase = 2;
                uint8_t fwt = s_fw_tiles[phase];
                int pi = (fw_idx > 0 ? fw_idx - 1 : 0) % 6;
                int fwx = s_fw_pos[pi][0];
                int fwy = s_fw_pos[pi][1];
                emit_oam_ppu(&ppu, &oam_idx, fwx,     fwy,     fwt, 2);
                emit_oam_ppu(&ppu, &oam_idx, fwx + 8, fwy,     fwt, 2 | NES_OAM_FLIP_H);
                emit_oam_ppu(&ppu, &oam_idx, fwx,     fwy + 8, fwt, 2 | NES_OAM_FLIP_V);
                emit_oam_ppu(&ppu, &oam_idx, fwx + 8, fwy + 8, fwt, 2 | NES_OAM_FLIP_H | NES_OAM_FLIP_V);
            }
            hud_update(&ppu, score, coins, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                       timer_sec, cur_player == 1, 0);
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
        }

        if (game_state == 5) {
            /* Castle Clear / VictoryMode ($838B..$849E): bridge collapse -> Bowser lava drop -> sequential rescue dialog */
            castle_timer++;
            if (bridge_step < 13 && (castle_timer % 3) == 1) {
                int bc = lvl.axe_col - 1 - bridge_step;
                bridge_step++;
                if (bc >= 0 && lvl.meta[8][bc] == META_BRIDGE) {
                    nes_level_set_tile(&lvl, bc, 8, MT_SMB_EMPTY, META_NONE);
                    nes_level_stream_col(&lvl, &ppu, bc);
                    sfx_trigger(sfx, SFX_BRICK);
                }
                if (bridge_step == 13) {
                    for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                        if (ents.list[j].active && ents.list[j].type == ENT_BOWSER) {
                            ents.list[j].flipped = 1;
                            ents.list[j].vel_y = 0;
                            ents.list[j].vel_x = 0;
                        }
                    }
                    sfx_trigger(sfx, SFX_BOWSER_FALL);
                }
            }
            for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                if (ents.list[j].active && ents.list[j].type == ENT_BOWSER && ents.list[j].flipped) {
                    ents.list[j].vel_y += 0x0040;
                    ents.list[j].pos_y += ents.list[j].vel_y;
                    if ((ents.list[j].pos_y >> 8) > NES_SCREEN_H + 16) ents.list[j].active = 0;
                }
            }
            if (bridge_step >= 13 && (pos_x >> 12) < lvl.axe_col + 5) {
                pos_x += (1 << 8);
                if (cam_x < max_scroll_x && ((pos_x >> 8) - cam_x) > 120) {
                    cam_x = (pos_x >> 8) - 120;
                    if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                    ppu.scroll_x = (uint16_t)(cam_x & 511);
                }
            } else if (castle_timer == 96) {
                ppu.pal_bg[2][1] = 0x30;
                nt_puts_screen(&ppu, cam_x, 8, 9, cur_player == 1 ? "THANK YOU LUIGI!" : "THANK YOU MARIO!");
            } else if (castle_timer == 144) {
                if (stage_idx == NES_NUM_STAGES - 1) {
                    nt_puts_screen(&ppu, cam_x, 6, 12, "YOUR QUEST IS OVER.");
                } else {
                    nt_puts_screen(&ppu, cam_x, 5, 12, "BUT OUR PRINCESS IS IN");
                    nt_puts_screen(&ppu, cam_x, 8, 14, "ANOTHER CASTLE!");
                }
            } else if (stage_idx == NES_NUM_STAGES - 1 && castle_timer == 192) {
                nt_puts_screen(&ppu, cam_x, 3, 15, "WE PRESENT YOU A NEW QUEST.");
            } else if (stage_idx == NES_NUM_STAGES - 1 && castle_timer == 240) {
                nt_puts_screen(&ppu, cam_x, 1, 18, "PUSH BUTTON B TO SELECT A WORLD");
            } else if (stage_idx == NES_NUM_STAGES - 1 && castle_timer > 240) {
                if (fire_edge || next_stage) {
                    nes_audio_silence_bgm();
                    primary_hard_mode = 1;
                    world_sel = 0;
                    lives = 3; checkpoint_reached = 0;
                    draw_title_screen(&ppu, top_score);
                    hud_update(&ppu, score, coins, 1, 1, timer_sec, 0, 1);
                    title_armed = 0;
                    game_state = 0;
                    nes_ppu_render_frame(&ppu, nes_fb);
                    blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                    frame++;
                    while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                    continue;
                }
            } else if (stage_idx != NES_NUM_STAGES - 1 && castle_timer > 260) {
                nes_audio_silence_bgm();
                stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
                checkpoint_reached = 0;
                pre_mode = 0; pre_timer = 126; time_up_flag = 0;
                draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                  lives, cur_player == 1, 0);
                hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                           s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                game_state = 6;
                nes_ppu_render_frame(&ppu, nes_fb);
                blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                frame++;
                while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                continue;
            }
            if (music_timer > 0 && --music_timer == 0) {
                const smb_step_t *seq = (stage_idx == NES_NUM_STAGES - 1) ? smb_mus_ending : smb_sfx_world_clear;
                uint32_t flen = (stage_idx == NES_NUM_STAGES - 1)
                    ? (uint32_t)(sizeof(smb_mus_ending) / sizeof(smb_mus_ending[0]))
                    : (uint32_t)(sizeof(smb_sfx_world_clear) / sizeof(smb_sfx_world_clear[0]));
                if (music_step < flen) {
                    const smb_step_t *n = &seq[music_step++];
                    uint32_t f = n->frames ? n->frames : 6u;
                    music_timer = f;
                    play_music_step(n, 0);
                }
            }
            nes_asm_clear_oam(ppu.oam, 64);
            int oam_idx = 0;
            if (bridge_step >= 13 && (pos_x >> 12) < lvl.axe_col + 5) {
                int pose = 1 + (int)((castle_timer >> 2) % 3u);
                draw_mario_sprite(&ppu, &oam_idx, (pos_x >> 8) - cam_x, mario_y.pos_y >> 8,
                                  is_big ? 1 : 0, pose, 0, 0);
            } else {
                draw_mario_sprite(&ppu, &oam_idx, (pos_x >> 8) - cam_x, mario_y.pos_y >> 8,
                                  is_big ? 1 : 0, 0, 0, 0);
            }
            nes_entities_render(&ents, &ppu, cam_x, frame, &oam_idx);
            hud_update(&ppu, score, coins, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                       timer_sec, cur_player == 1, 0);
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
        }

        if (game_state == 4) {
            /* Mario Death Hop animation + authentic PAL Death jingle (180 frames) */
            death_timer++;
            if (!death_is_pit && death_timer > 24) {
                mario_y.vel_y += 0x0028;
                mario_y.pos_y += mario_y.vel_y;
            }
            if (music_timer > 0 && --music_timer == 0) {
                uint32_t dlen = (uint32_t)(sizeof(smb_sfx_death) / sizeof(smb_sfx_death[0]));
                if (music_step < dlen) {
                    const smb_step_t *n = &smb_sfx_death[music_step++];
                    uint32_t f = n->frames ? n->frames : 6u;
                    music_timer = f;
                    play_music_step(n, 0);
                }
            }
            nes_asm_clear_oam(ppu.oam, 64);
            int oam_idx = 0;
            int dy = mario_y.pos_y >> 8;
            int dx = (pos_x >> 8) - cam_x;
            if (!death_is_pit && dx >= 0 && dx < NES_SCREEN_W - 8) {
                if (dy >= 0 && dy < NES_SCREEN_H) {
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)dy, .tile = 0x9E, .attr = 0,              .x = (uint8_t)dx };
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)dy, .tile = 0x9E, .attr = NES_OAM_FLIP_H, .x = (uint8_t)(dx + 8) };
                }
                if (dy + 8 >= 0 && dy + 8 < NES_SCREEN_H) {
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)(dy + 8), .tile = 0x9F, .attr = 0,              .x = (uint8_t)dx };
                    ppu.oam[oam_idx++] = (nes_oam_entry_t){ .y = (uint8_t)(dy + 8), .tile = 0x9F, .attr = NES_OAM_FLIP_H, .x = (uint8_t)(dx + 8) };
                }
            }
            nes_entities_render(&ents, &ppu, cam_x, death_freeze_frame, &oam_idx);
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            if (death_timer >= 180) {
                nes_audio_silence_bgm();
                if (demo_mode) {
                    demo_mode = 0; demo_timer = 24 * 18;
                    is_big = 0; stage_idx = 0; checkpoint_reached = 0; in_subarea = 0;
                    bump_timer = 0;
                    cur_atype = load_stage(0, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                    music_step = 0; music_timer = 1;
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                    mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                    draw_title_screen(&ppu, top_score);
                    hud_update(&ppu, score, coins, primary_hard_mode ? (world_sel + 1) : 1, 1, timer_sec, 0, 1);
                    title_armed = 0;
                    game_state = 0;
                    while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                    continue;
                }
                lives--;
                is_big = 0;
                p_save[cur_player] = (smb_player_save_t){
                    stage_idx, lives, 0, checkpoint_reached, score, coins
                };
                if (lives > 0 && num_players == 2 && p_save[cur_player ^ 1].lives > 0) {
                    cur_player ^= 1;
                    stage_idx          = p_save[cur_player].stage_idx;
                    lives              = p_save[cur_player].lives;
                    is_big             = p_save[cur_player].is_big;
                    score              = p_save[cur_player].score;
                    coins              = p_save[cur_player].coins;
                    checkpoint_reached = p_save[cur_player].checkpoint;
                }
                if (time_up_flag) {
                    pre_mode = 1; pre_timer = 126;
                    draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                      lives, cur_player == 1, 1);
                } else if (lives > 0) {
                    pre_mode = 0; pre_timer = 126;
                    draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                      lives, cur_player == 1, 0);
                } else {
                    pre_mode = 2; pre_timer = 200; music_step = 0; music_timer = 1;
                    draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                      0, cur_player == 1, 2);
                }
                hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                           s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                game_state = 6;
            }
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
        }

        if (game_state != 1) {
            /* Render static Title Screen frame without advancing physics */
            nes_asm_clear_oam(ppu.oam, 64);
            int oam_idx = 0;
            draw_small_stand(&ppu, &oam_idx, (pos_x >> 8) - cam_x, mario_y.pos_y >> 8, 0);
            if (game_state == 0) {
                int cy = menu_sel ? 156 : 140;
                emit_oam_ppu(&ppu, &oam_idx, 68, cy,     0x76, 2);
                emit_oam_ppu(&ppu, &oam_idx, 76, cy,     0x77, 2);
                emit_oam_ppu(&ppu, &oam_idx, 68, cy + 8, 0x78, 2);
                emit_oam_ppu(&ppu, &oam_idx, 76, cy + 8, 0x79, 2);
            }
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
        }

        if (next_stage) {
            paused = 0;
            bump_timer = 0;
            nes_audio_silence_bgm();
            stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
            checkpoint_reached = 0;
            pre_mode = 0; pre_timer = 126; time_up_flag = 0;
            draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                              lives, cur_player == 1, 0);
            hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                       s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
            game_state = 6;
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
        }

        if (demo_mode) {
            /* Attract Demo ($82C9 / DemoEngine $836B): Start/Select exits back to Title Screen */
            if (start_pressed || select_pressed || demo_idx >= 21 || s_demo_actions[demo_idx] == 0x00) {
                nes_audio_silence_bgm();
                demo_mode = 0; demo_timer = 24 * 18;
                is_big = 0; stage_idx = 0; checkpoint_reached = 0; in_subarea = 0;
                bump_timer = 0;
                cur_atype = load_stage(0, &lvl, &ppu, &ents, &last_streamed_col, &timer_sec);
                music_step = 0; music_timer = 1;
                max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                if (max_scroll_x < 0) max_scroll_x = 0;
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                mario_y.pos_y = (192 << 8); mario_y.vel_y = 0;
                draw_title_screen(&ppu, top_score);
                hud_update(&ppu, score, coins, primary_hard_mode ? (world_sel + 1) : 1, 1, timer_sec, 0, 1);
                title_armed = 0;
                game_state = 0;
                nes_ppu_render_frame(&ppu, nes_fb);
                blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                frame++;
                while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                continue;
            }
            uint8_t da = s_demo_actions[demo_idx];
            dir = (da & 0x01) ? 1 : ((da & 0x02) ? -1 : 0);
            int prev_da_a = (demo_idx > 0 && demo_step_frames == s_demo_timings[demo_idx]) ? 0 : ((da & 0x80) != 0);
            jump_held = (da & 0x80) != 0;
            jump_edge = jump_held && !prev_da_a;
            run_held  = (da & 0x40) != 0;
            fire_edge = 0;
            up_held   = 0;
            down_held = 0;
            if (--demo_step_frames <= 0) {
                demo_idx++;
                if (demo_idx < 21) demo_step_frames = s_demo_timings[demo_idx];
            }
        }

        if (pause_debounce > 0) {
            pause_debounce--;
        } else if (!demo_mode && start_pressed) {
            /* PauseRoutine ($8182): 0x2B PAL-frame debounce + triad pause chime */
            paused ^= 1;
            pause_debounce = 0x2B;
            if (paused) {
                nes_audio_silence_bgm();
                sfx_trigger(sfx, SFX_PAUSE);
            }
        }
        if (paused) {
            nes_ppu_render_frame(&ppu, nes_fb);
            blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
            frame++;
            while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
            continue;
        }

        if (dir == 0 && remote_hold > 0) {
            dir = remote_dir;
            remote_hold--;
        }
        if (dir < 0) facing_left = 1;
        else if (dir > 0) facing_left = 0;

        int is_water = (cur_atype == AREA_UNDERWATER);
        int is_crouching = (!climbing_vine && !pipe_anim_timer && is_big >= 1 && on_ground && down_held);
        int move_dir = is_crouching ? 0 : dir;
        if (coin_block_timer > 0) coin_block_timer--;

        if (pipe_anim_timer > 0) {
            /* Smooth Pipe Entry Slide ($B1E5 vertical +1 px/f, $B206 sideways +0.5 px/f) */
            if (pipe_anim_sideways) pos_x += 0x0080;
            else mario_y.pos_y += 0x0100;
            vel_x = 0; mario_y.vel_y = 0;
            if (--pipe_anim_timer == 0) {
                int p_col = pipe_anim_col;
                if (!in_subarea && lvl.warp_col >= 0 && p_col >= lvl.warp_col) {
                    /* Warp Zone ($9127): 1-2 -> 4/3/2, 4-2 Cloud -> 8/7/6, 4-2 UG -> 5-1 */
                    if (s_stages[stage_idx].world == 1) {
                        if (p_col <= lvl.warp_col + 5)      stage_idx = 12; /* World 4-1 */
                        else if (p_col <= lvl.warp_col + 9) stage_idx = 8;  /* World 3-1 */
                        else                                stage_idx = 4;  /* World 2-1 */
                    } else if (cur_atype == AREA_OVERWORLD) {
                        if (p_col <= lvl.warp_col + 5)      stage_idx = 28; /* World 8-1 */
                        else if (p_col <= lvl.warp_col + 9) stage_idx = 24; /* World 7-1 */
                        else                                stage_idx = 20; /* World 6-1 */
                    } else {
                        stage_idx = 16; /* World 5-1 */
                    }
                    checkpoint_reached = 0;
                    pre_mode = 0; pre_timer = 126; time_up_flag = 0;
                    draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                      lives, cur_player == 1, 0);
                    hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                               s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                    game_state = 6;
                    continue;
                } else if (!in_subarea && (p_col < lvl.width_cols - 28 || stage_idx == 0)) {
                    /* Enter Underground Coin Bonus Room */
                    in_subarea = 1;
                    return_col = (stage_idx == 0) ? 163 : (p_col + 64);
                    cur_atype = AREA_UNDERGROUND;
                    nes_level_decode_area(&lvl, smb_all_areas[27], AREA_UNDERGROUND);
                    nes_ppu_set_area_palette(&ppu, &lvl, AREA_UNDERGROUND);
                    nes_entities_init_stage(&ents, smb_all_enemies[30], AREA_UNDERGROUND);
                    for (int c = 0; c < 18 && c < lvl.width_cols; c++) nes_level_stream_col(&lvl, &ppu, c);
                    last_streamed_col = 17;
                    music_step = 0; music_timer = 1;
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    pos_x = (32 << 8); vel_x = 0; cam_x = 0;
                    ppu.scroll_x = 0;
                    mario_y.pos_y = (64 << 8); mario_y.vel_y = 0;
                } else if (in_subarea) {
                    /* Exit sub-area back to main stage at return_col */
                    in_subarea = 0;
                    cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, NULL);
                    music_step = 0; music_timer = 1;
                    max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                    if (max_scroll_x < 0) max_scroll_x = 0;
                    if (return_col >= lvl.width_cols - 6) return_col = lvl.width_cols - 12;
                    cam_x = (return_col > 7) ? ((return_col - 7) * 16) : 0;
                    if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                    int sc = cam_x >> 4;
                    for (int c = sc; c < sc + 18 && c < lvl.width_cols; c++) nes_level_stream_col(&lvl, &ppu, c);
                    last_streamed_col = sc + 17;
                    ppu.scroll_x = (uint16_t)(cam_x & 511);
                    pos_x = ((return_col * 16) << 8); vel_x = 0;
                    mario_y.pos_y = (160 << 8); mario_y.vel_y = 0;
                } else {
                    /* End-of-underground exit pipe -> World advance (e.g. 1-2 -> 1-3) */
                    stage_idx = (stage_idx + 1) % NES_NUM_STAGES;
                    checkpoint_reached = 0;
                    pre_mode = 0; pre_timer = 126; time_up_flag = 0;
                    draw_black_screen(&ppu, s_stages[stage_idx].world, s_stages[stage_idx].stage,
                                      lives, cur_player == 1, 0);
                    hud_update(&ppu, score, coins, s_stages[stage_idx].world,
                               s_stages[stage_idx].stage, timer_sec, cur_player == 1, 1);
                    game_state = 6;
                    continue;
                }
            }
        } else if (climbing_vine) {
            /* Vine climbing ($B482): climb up/down, jump off with A, or exit into Cloud Heaven at y < 36 */
            vel_x = 0;
            mario_y.vel_y = 0;
            on_ground = 0;
            if (up_held)        mario_y.pos_y -= 0x0100;
            else if (down_held) mario_y.pos_y += 0x0140;
            if (dir != 0)       pos_x += (dir << 7);
            if (jump_edge) {
                climbing_vine = 0;
                mario_y.vel_y = -0x0380;
                mario_y.grav_hold = 0x0020; mario_y.grav_fall = 0x0070; mario_y.jump_latch = 0;
                sfx_trigger(sfx, SFX_JUMP);
            } else if ((mario_y.pos_y >> 8) < 36) {
                /* Enter Cloud Bonus Heaven (smb_all_areas[14]) */
                climbing_vine = 0;
                in_subarea = 2;
                return_col = (pos_x >> 12) + 40;
                cur_atype = AREA_OVERWORLD;
                nes_level_decode_area(&lvl, smb_all_areas[14], AREA_OVERWORLD);
                nes_ppu_set_area_palette(&ppu, &lvl, AREA_OVERWORLD);
                nes_entities_init_stage(&ents, smb_all_enemies[14], AREA_OVERWORLD);
                for (int c = 0; c < 18 && c < lvl.width_cols; c++) nes_level_stream_col(&lvl, &ppu, c);
                last_streamed_col = 17;
                music_step = 0; music_timer = 1;
                max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                if (max_scroll_x < 0) max_scroll_x = 0;
                pos_x = (48 << 8); vel_x = 0; cam_x = 0;
                ppu.scroll_x = 0;
                mario_y.pos_y = (160 << 8); mario_y.vel_y = 0;
                nes_ppu_render_frame(&ppu, nes_fb);
                blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);
                frame++;
                while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {}
                continue;
            }
        } else {
            /* PAL Rev A Jump & Swim ($B424..$B4F9): 5 speed tiers on abs(vel_x) + 2 swim tiers */
            if (jump_edge && (on_ground || is_water)) {
                int spd = (vel_x < 0) ? -vel_x : vel_x;
                if (is_water) {
                    if ((mario_y.pos_y >> 8) < 52) { /* Surface whirlpool swim (idx 6) */
                        mario_y.vel_y     = -0x0100;
                        mario_y.grav_hold = 0x0004;
                        mario_y.grav_fall = 0x0009;
                    } else { /* Standard underwater swim (idx 5) */
                        mario_y.vel_y     = -0x0180;
                        mario_y.grav_hold = 0x000D;
                        mario_y.grav_fall = 0x000A;
                    }
                    sfx_trigger(sfx, SFX_STOMP);
                } else {
                    static const int32_t s_pal_vy[5]    = { -0x04CC, -0x04CC, -0x04CC, -0x0600, -0x0600 };
                    static const int32_t s_pal_ghold[5] = {  0x0030,  0x0030,  0x002D,  0x0038,  0x0038 };
                    static const int32_t s_pal_gfall[5] = {  0x00A8,  0x00A8,  0x0090,  0x00D0,  0x00D0 };
                    int tier = (spd < 0x00A0) ? 0 : (spd < 0x0120) ? 1 : (spd < 0x01D0) ? 2 : (spd < 0x0220) ? 3 : 4;
                    mario_y.vel_y     = s_pal_vy[tier];
                    mario_y.grav_hold = s_pal_ghold[tier];
                    mario_y.grav_fall = s_pal_gfall[tier];
                    sfx_trigger(sfx, SFX_JUMP);
                }
                mario_y.jump_latch = 0;
                on_ground = 0;
            }

            /* Fireball cap: at most 2 active fireballs on screen ($B66E) */
            if (fire_throw_timer > 0) fire_throw_timer--;
            if (fire_edge && is_big == 2 && !is_crouching && nes_entities_count_fireballs(&ents) < 2) {
                nes_entities_spawn_fireball(&ents, (pos_x >> 8) + (facing_left ? -4 : 12),
                                            (mario_y.pos_y >> 8) - 8, facing_left);
                fire_throw_timer = 8;
                sfx_trigger(sfx, SFX_FIREBALL);
            }

            /* RunButtonsHold ($0783 = 10 PAL frames) + PAL X physics (bit2 = water) */
            if (run_held) run_hold_timer = 10;
            else if (run_hold_timer > 0) run_hold_timer--;
            int x_flags = ((run_held || run_hold_timer > 0) ? 1 : 0) |
                          (on_ground ? 2 : 0) |
                          (is_water ? 4 : 0);
            nes_asm_player_move_x(&pos_x, &vel_x, move_dir, x_flags);
            int32_t max_px = (lvl.width_cols * 16 - 16) << 8;
            if (pos_x > max_px) { pos_x = max_px; vel_x = 0; }
            {
                int px = pos_x >> 8;
                int py = mario_y.pos_y >> 8;
                int tall = (is_big && !is_crouching);
                int r_top = (py + (tall ? -12 : 2) - 32) >> 4;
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

            /* Update Y physics (variable-height jump with A-release latch) + vertical tile collision */
            nes_asm_player_apply_gravity(&mario_y, jump_held);
            if (is_water) {
                if ((mario_y.pos_y >> 8) < 40) {
                    mario_y.pos_y = (40 << 8);
                    if (mario_y.vel_y < 0) mario_y.vel_y = 0;
                }
                if (mario_y.vel_y > 0x0180) mario_y.vel_y = 0x0180;
            }
            on_ground = 0;
            {
                int px = pos_x >> 8;
                int py = mario_y.pos_y >> 8;
                int c_l = (px + 3) >> 4;
                int c_r = (px + 12) >> 4;

                /* Pickup any background grid coins overlapped by Mario */
                int tall = (is_big && !is_crouching);
                int cr_top = (py + (tall ? -12 : 2) - 32) >> 4;
                int cr_bot = (py + 14 - 32) >> 4;
                for (int r = cr_top; r <= cr_bot; r++) {
                    if (r < 0 || r >= NES_LEVEL_ROWS) continue;
                    for (int c = c_l; c <= c_r; c++) {
                        if (c >= 0 && c < lvl.width_cols && lvl.meta[r][c] == META_COIN) {
                            nes_level_set_tile(&lvl, c, r, MT_SMB_EMPTY, META_NONE);
                            nes_level_stream_col(&lvl, &ppu, c);
                            coins++; stage_coins++;
                            score += 200;
                            sfx_trigger(sfx, SFX_COIN);
                            if (coins >= 100) {
                                coins -= 100;
                                lives++;
                                sfx_trigger(sfx, SFX_1UP);
                            }
                        }
                    }
                }

                if (mario_y.vel_y >= 0) {
                    /* Falling: check feet & springboards */
                    int r_foot = (py + 16 - 32) >> 4;
                    if (nes_level_is_solid(&lvl, c_l, r_foot) ||
                        nes_level_is_solid(&lvl, c_r, r_foot)) {
                        int on_spring = (r_foot >= 0 && r_foot < NES_LEVEL_ROWS &&
                                         ((c_l >= 0 && lvl.meta[r_foot][c_l] == META_SPRING) ||
                                          (c_r >= 0 && lvl.meta[r_foot][c_r] == META_SPRING)));
                        mario_y.pos_y = ((r_foot * 16 + 32) - 16) << 8;
                        if (on_spring) {
                            mario_y.vel_y     = jump_held ? -0x0680 : -0x0480;
                            mario_y.grav_hold = 0x0020;
                            mario_y.grav_fall = 0x0070;
                            mario_y.jump_latch = jump_held ? 0 : 1;
                            on_ground = 0;
                            sfx_trigger(sfx, SFX_JUMP);
                        } else {
                            mario_y.vel_y = 0;
                            on_ground = 1;
                        }
                    } else if (py >= NES_SCREEN_H) {
                        if (in_subarea == 2) {
                            /* Falling off Cloud Heaven returns forward into stage safely */
                            in_subarea = 0;
                            cur_atype = load_stage(stage_idx, &lvl, &ppu, &ents, &last_streamed_col, NULL);
                            max_scroll_x = (lvl.width_cols * 16) - NES_SCREEN_W;
                            if (max_scroll_x < 0) max_scroll_x = 0;
                            if (return_col >= lvl.width_cols - 6) return_col = lvl.width_cols - 12;
                            cam_x = (return_col > 4) ? ((return_col - 4) * 16) : 0;
                            if (cam_x > max_scroll_x) cam_x = max_scroll_x;
                            int sc = cam_x >> 4;
                            for (int c = sc; c < sc + 18 && c < lvl.width_cols; c++) {
                                nes_level_stream_col(&lvl, &ppu, c);
                            }
                            last_streamed_col = sc + 17;
                            ppu.scroll_x = (uint16_t)(cam_x & 511);
                            pos_x = (return_col * 16) << 8;
                            mario_y.pos_y = (40 << 8); mario_y.vel_y = 0;
                            music_step = 0; music_timer = 1;
                        } else {
                            /* Fell in pit -> stay hidden below screen + PAL Death jingle */
                            game_state = 4;
                            bump_timer = 0;
                            death_timer = 0;
                            death_is_pit = 1;
                            death_freeze_frame = frame;
                            mario_y.pos_y = ((NES_SCREEN_H + 32) << 8);
                            mario_y.vel_y = 0;
                            vel_x = 0;
                            memset(sfx, 0, sizeof(sfx));
                            nes_audio_silence_bgm();
                            music_step = 0; music_timer = 1;
                            continue;
                        }
                    }
                } else {
                    /* Jumping up: check head (tall when standing Big Mario) and bump blocks */
                    int head_py = (is_big && !is_crouching) ? (py - 16) : py;
                    int r_head = (head_py - 32) >> 4;
                    int hit_l = nes_level_is_bumpable(&lvl, c_l, r_head);
                    int hit_r = nes_level_is_bumpable(&lvl, c_r, r_head);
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
                        if (tag == META_BRICK_10COIN || tag == META_BRICK_VINE ||
                            tag == META_QBLOCK_COIN || tag == META_QBLOCK_MUSH ||
                            tag == META_HIDDEN_COIN || tag == META_HIDDEN_1UP ||
                            tag == META_BRICK_MUSH || tag == META_BRICK_STAR ||
                            tag == META_BRICK_1UP || (tag == META_BRICK && !is_big)) {
                            if (bump_timer > 0) {
                                nes_level_set_tile(&lvl, bump_col, bump_row, bump_mt, lvl.meta[bump_row][bump_col]);
                                nes_level_stream_col(&lvl, &ppu, bump_col);
                                bump_timer = 0;
                            }
                        }
                        if (tag == META_BRICK_10COIN) {
                            /* CoinBlockTimer ($079D / $BD31): 198 PAL frames on first hit; exhausted on first hit after timer==0 */
                            if (hit_col != active_coin_col || r_head != active_coin_row) {
                                active_coin_col = hit_col; active_coin_row = r_head;
                                coin_block_timer = 11 * 18;
                            }
                            bump_col = hit_col; bump_row = r_head; bump_timer = 10;
                            if (coin_block_timer > 0) {
                                bump_mt = lvl.grid[r_head][hit_col]; bump_is_used = 0;
                                lvl.grid[r_head][hit_col] = MT_SMB_EMPTY;
                            } else {
                                bump_mt = MT_SMB_USED_BLOCK; bump_is_used = 1;
                                nes_level_set_tile(&lvl, hit_col, r_head, MT_SMB_EMPTY, META_NONE);
                                active_coin_col = -1;
                            }
                            nes_level_stream_col(&lvl, &ppu, hit_col);
                            nes_entities_on_block_bump(&ents, hit_col, r_head, &score, &lives);
                            nes_entities_spawn_powerup(&ents, hit_col, r_head, 0);
                            coins++; stage_coins++; score += 200;
                            sfx_trigger(sfx, SFX_COIN);
                        } else if (tag == META_BRICK_VINE) {
                            bump_col = hit_col; bump_row = r_head; bump_timer = 10;
                            bump_mt = MT_SMB_USED_BLOCK; bump_is_used = 1;
                            nes_level_set_tile(&lvl, hit_col, r_head, MT_SMB_EMPTY, META_NONE);
                            nes_level_stream_col(&lvl, &ppu, hit_col);
                            nes_entities_on_block_bump(&ents, hit_col, r_head, &score, &lives);
                            nes_entities_spawn_vine(&ents, hit_col, r_head);
                            sfx_trigger(sfx, SFX_SPROUT);
                        } else if (tag == META_QBLOCK_COIN || tag == META_QBLOCK_MUSH ||
                            tag == META_HIDDEN_COIN || tag == META_HIDDEN_1UP ||
                            tag == META_BRICK_MUSH || tag == META_BRICK_STAR ||
                            tag == META_BRICK_1UP) {
                            bump_col = hit_col; bump_row = r_head; bump_timer = 10;
                            bump_mt = MT_SMB_USED_BLOCK; bump_is_used = 1;
                            nes_level_set_tile(&lvl, hit_col, r_head, MT_SMB_EMPTY, META_NONE);
                            nes_level_stream_col(&lvl, &ppu, hit_col);
                            nes_entities_on_block_bump(&ents, hit_col, r_head, &score, &lives);
                            int pkind = 0;
                            if (tag == META_QBLOCK_MUSH || tag == META_BRICK_MUSH) {
                                pkind = (is_big >= 1) ? 2 : 1;
                            } else if (tag == META_BRICK_STAR) {
                                pkind = 3;
                            } else if (tag == META_HIDDEN_1UP || tag == META_BRICK_1UP) {
                                pkind = 4;
                            }
                            nes_entities_spawn_powerup(&ents, hit_col, r_head, pkind);
                            if (pkind == 0) {
                                coins++; stage_coins++;
                                score += 200;
                                sfx_trigger(sfx, SFX_COIN);
                            } else {
                                sfx_trigger(sfx, SFX_SPROUT);
                            }
                        } else if (tag == META_BRICK && is_big) {
                            nes_level_set_tile(&lvl, hit_col, r_head, MT_SMB_EMPTY, META_NONE);
                            nes_level_stream_col(&lvl, &ppu, hit_col);
                            nes_entities_on_block_bump(&ents, hit_col, r_head, &score, &lives);
                            nes_entities_spawn_brick_debris(&ents, hit_col, r_head);
                            score += 50;
                            sfx_trigger(sfx, SFX_BRICK);
                        } else if (tag == META_BRICK) {
                            bump_col = hit_col; bump_row = r_head; bump_timer = 10;
                            bump_mt = lvl.grid[r_head][hit_col]; bump_is_used = 0;
                            lvl.grid[r_head][hit_col] = MT_SMB_EMPTY;
                            nes_level_stream_col(&lvl, &ppu, hit_col);
                            nes_entities_on_block_bump(&ents, hit_col, r_head, &score, &lives);
                            sfx_trigger(sfx, SFX_BUMP);
                        } else {
                            sfx_trigger(sfx, SFX_BUMP);
                        }
                        if (coins >= 100) {
                            coins -= 100;
                            lives++;
                            sfx_trigger(sfx, SFX_1UP);
                        }
                        mario_y.pos_y = (((r_head + 1) * 16 + 32) + ((is_big && !is_crouching) ? 16 : 0)) << 8;
                        mario_y.vel_y = 0;
                    }
                }
            }
        }

        /* Enterable pipe / Sideways Reverse-L pipe -> trigger smooth 32-frame slide ($B1E5/$B206) */
        if (!pipe_anim_timer && (down_held || dir > 0) && on_ground && !climbing_vine) {
            int p_col = -1, p_row = -1, p_side = 0;
            if (down_held) {
                int c = ((pos_x >> 8) + 8) >> 4;
                int r = ((mario_y.pos_y >> 8) + 16 - 32) >> 4;
                if (r >= 0 && r < NES_LEVEL_ROWS && c >= 0 && c < lvl.width_cols &&
                    lvl.meta[r][c] == META_PIPE_ENTER &&
                    (lvl.grid[r][c] == MT_SMB_PIPE_TOP_L || lvl.grid[r][c] == MT_SMB_PIPE_TOP_R)) {
                    p_col = c; p_row = r; p_side = 0;
                }
            }
            if (p_col < 0 && dir > 0) {
                int c = ((pos_x >> 8) + 16) >> 4;
                int r = ((mario_y.pos_y >> 8) + 8 - 32) >> 4;
                if (r >= 0 && r < NES_LEVEL_ROWS && c >= 0 && c < lvl.width_cols &&
                    lvl.meta[r][c] == META_PIPE_ENTER &&
                    (lvl.grid[r][c] == MT_SMB_SIDE_PIPE_L || lvl.grid[r][c] == MT_SMB_LPIPE_TOP_R)) {
                    p_col = c; p_row = r; p_side = 1;
                }
            }
            if (p_col >= 0 && p_row >= 0) {
                bump_timer = 0;
                pipe_anim_timer = 32;
                pipe_anim_sideways = p_side;
                pipe_anim_col = p_col;
                sfx_trigger(sfx, SFX_PIPE_SHRINK);
            }
        }

        /* Bill Blaster cannons & entity/power-up simulation */
        nes_entities_update_cannons(&ents, &lvl, cam_x, pos_x);
        int player_hurt = 0;
        int prev_is_big = is_big;
        uint8_t sfx_event = 0;
        if (star_timer > 0) star_timer--;
        ents.jump_held = (uint8_t)(jump_held != 0);
        nes_entities_update(&ents, &lvl, cam_x, &pos_x, &mario_y.pos_y, &mario_y.vel_y,
                            &on_ground, &is_big, is_crouching, &star_timer,
                            &score, &coins, &lives, &player_hurt, &climbing_vine, &sfx_event);
        if (sfx_event) {
            int mapped_sfx = 0;
            switch (sfx_event) {
                case NES_SFX_STOMP:        mapped_sfx = SFX_STOMP; break;
                case NES_SFX_KICK:         mapped_sfx = SFX_KICK; break;
                case NES_SFX_POWERUP_GET:  mapped_sfx = SFX_POWERUP; break;
                case NES_SFX_1UP_GET:      mapped_sfx = SFX_1UP; break;
                case NES_SFX_BOWSER_FLAME: mapped_sfx = SFX_BOWSER_FLAME; break;
                case NES_SFX_BUMP_KILL:    mapped_sfx = SFX_KICK; break;
                default: break;
            }
            if (mapped_sfx) sfx_trigger(sfx, mapped_sfx);
        }
        if (is_big > prev_is_big) grow_timer = 36;
        if (invuln > 0) invuln--;
        if (player_hurt && invuln == 0) {
            if (is_big) {
                is_big = 0; invuln = 60; grow_timer = 30;
                sfx_trigger(sfx, SFX_PIPE_SHRINK);
            } else {
                game_state = 4;
                death_timer = 0;
                death_is_pit = 0;
                death_freeze_frame = frame;
                mario_y.vel_y = -(0x0400);
                vel_x = 0;
                memset(sfx, 0, sizeof(sfx));
                nes_audio_silence_bgm();
                music_step = 0; music_timer = 1;
                continue;
            }
        }

        /* HalfwayPage midpoint checkpoint activation ($91BD / $91E9) */
        if (!in_subarea && !checkpoint_reached) {
            int cp_col = smb_halfway_col(s_stages[stage_idx].world, s_stages[stage_idx].stage);
            if (cp_col > 0 && (pos_x >> 12) >= cp_col) {
                checkpoint_reached = 1;
            }
        }

        /* Castle Axe -> sequential bridge collapse + Bowser lava fall + Toad/Peach ending */
        if (cur_atype == AREA_CASTLE && lvl.axe_col >= 0 && (pos_x >> 12) >= lvl.axe_col) {
            nes_audio_silence_bgm();
            nes_entities_spawn_npc(&ents, (lvl.axe_col + 5) * 16, 176, stage_idx == NES_NUM_STAGES - 1);
            score += 5000 + (uint32_t)timer_sec * 10u;
            game_state = 5;
            castle_timer = 0;
            bridge_step = 0;
            music_step = 0;
            music_timer = 1;
            vel_x = 0;
            continue;
        }

        /* Flagpole reached -> 5-tier SMB1 height score + slide & fireworks */
        if (!in_subarea && lvl.flag_col >= 0 && (pos_x >> 12) >= lvl.flag_col) {
            nes_audio_silence_bgm();
            int fy = mario_y.pos_y >> 8;
            if (fy <= 72)       score += 5000;
            else if (fy <= 104) score += 2000;
            else if (fy <= 136) score += 800;
            else if (fy <= 168) score += 400;
            else                score += 100;
            int last_d = timer_sec % 10;
            flag_fireworks = (last_d == 1 || last_d == 3 || last_d == 6) ? last_d : 0;
            fw_timer = 0; fw_delay = 0; fw_idx = 0;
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

        /* Warp Zone ($96F2 + $87F2): World 1 -> "4 3 2", 4-2 UG -> "5", Overworld sky -> "8 7 6" */
        if (!in_subarea && !warp_text_drawn && lvl.warp_col >= 0 && right_col >= lvl.warp_col + 2) {
            warp_text_drawn = 1;
            int rel_tx = (lvl.warp_col * 16 - cam_x) >> 3;
            if (rel_tx < 2) rel_tx = 2;
            nt_puts_screen(&ppu, cam_x, rel_tx + 2, 10, "WELCOME TO WARP ZONE!");
            if (s_stages[stage_idx].world == 1)      nt_puts_screen(&ppu, cam_x, rel_tx + 4, 15, "4   3   2");
            else if (cur_atype == AREA_OVERWORLD)    nt_puts_screen(&ppu, cam_x, rel_tx + 4, 15, "8   7   6");
            else                                     nt_puts_screen(&ppu, cam_x, rel_tx + 8, 15, "5");
        }

        /* Castle Maze wrong-path loops (ROM $C071/$C07C/$C087/$C092: Worlds 4-4, 7-4, 8-4) */
        if (cur_atype == AREA_CASTLE) {
            static const uint8_t s_loop_world[11] = { 3, 3, 6, 6, 6, 6, 6, 6, 7, 7, 7 };
            static const uint8_t s_loop_page[11]  = { 5, 9, 4, 5, 6, 8, 9, 10, 6, 11, 16 };
            static const uint8_t s_loop_ypos[11]  = { 0x40, 0xB0, 0xB0, 0x80, 0x40, 0x40, 0x80, 0x40, 0xF0, 0xF0, 0xF0 };
            int w0    = s_stages[stage_idx].world - 1;
            int mpage = (pos_x >> 16);
            int mpy   = (mario_y.pos_y >> 8);
            int loop_back = 0;
            if (mpage != last_loop_page && (pos_x >> 8) >= 16) {
                for (int k = 0; k < 11; k++) {
                    if (s_loop_world[k] == w0 && s_loop_page[k] == mpage) {
                        last_loop_page = mpage;
                        int y_ok = on_ground && (mpy >= (int)s_loop_ypos[k] - 24 && mpy <= (int)s_loop_ypos[k] + 24);
                        if (w0 == 6) {
                            /* 7-4 requires 3 consecutive checkpoints per half ($06D9/$06DA) */
                            if (y_ok) castle_loop_ok++;
                            castle_loop_checks++;
                            if (castle_loop_checks == 3) {
                                if (castle_loop_ok != 3) loop_back = 1;
                                castle_loop_ok = 0;
                                castle_loop_checks = 0;
                            }
                        } else if (!y_ok) {
                            loop_back = 1;
                        }
                        break;
                    }
                }
            }
            if (loop_back) {
                pos_x -= (64 * 16) << 8; /* SBC #$04 pages ($C095) */
                if (pos_x < 0) pos_x = 0;
                cam_x -= 64 * 16;
                if (cam_x < 0) cam_x = 0;
                last_loop_page = (pos_x >> 16) - 1;
                int sc = cam_x >> 4;
                for (int c = sc; c < sc + 18 && c < lvl.width_cols; c++) nes_level_stream_col(&lvl, &ppu, c);
                last_streamed_col = sc + 17;
                ppu.scroll_x = (uint16_t)(cam_x & 511);
            }
        }

        /* Authentic SMB1 ?-block & coin palette shimmer (pal_bg[3][1]) */
        static const uint8_t q_shimmer[6] = { 0x27, 0x27, 0x27, 0x17, 0x07, 0x17 };
        ppu.pal_bg[3][1] = q_shimmer[(frame >> 3) % 6u];

        int pose = 0;
        if (pipe_anim_timer > 0) {
            pose = pipe_anim_sideways ? (1 + (int)((pipe_anim_timer >> 2) % 3)) : 0;
            walk_phase = 0;
        } else if (fire_throw_timer > 0 && is_big) {
            pose = 12; /* Big Fireball Throw (+58) */
        } else if (is_crouching) {
            pose = 6;
            walk_phase = 0;
        } else if (climbing_vine) {
            pose = (is_big ? 7 : 9) + ((frame >> 3) & 1);
            walk_phase = 0;
        } else if (!on_ground) {
            pose = is_water ? ((is_big ? 9 : 6) + (int)((frame >> 2) % 3u)) : 4;
        } else if (move_dir != 0 && ((move_dir > 0 && vel_x < -0x0040) || (move_dir < 0 && vel_x > 0x0040))) {
            pose = 5; /* Skid for both Small (+78) and Big (+18) */
        } else if (vel_x > 0x0018 || vel_x < -0x0018 || move_dir != 0) {
            int spd = (vel_x < 0) ? -vel_x : vel_x;
            walk_phase += (spd >= 0x0190) ? 90u : (spd >= 0x0080 ? 54u : 34u);
            pose = 1 + (int)((walk_phase >> 8) % 3u);
        } else {
            walk_phase = 0;
            pose = 0;
        }

        int my = mario_y.pos_y >> 8;
        int mx = world_x - cam_x;

        if (star_timer > 0 && ((frame >> 1) & 1)) {
            ppu.pal_sp[0][1] = 0x2A; ppu.pal_sp[0][2] = 0x37; ppu.pal_sp[0][3] = 0x16;
        } else if (is_big == 2) {
            ppu.pal_sp[0][1] = 0x37; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x16; /* PlayerColors $85DF */
        } else if (cur_player == 1) {
            ppu.pal_sp[0][1] = 0x30; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x19; /* PlayerColors $85DB */
        } else {
            ppu.pal_sp[0][1] = 0x16; ppu.pal_sp[0][2] = 0x27; ppu.pal_sp[0][3] = 0x18; /* PlayerColors $85D7 */
        }

        int oam_idx = 0;
        int draw_size = is_big ? 1 : 0;
        if (grow_timer > 0) {
            grow_timer--;
            if (is_big > 0) {
                uint8_t step = (uint8_t)((36 - grow_timer) / 3);
                draw_size = (step & 1) ? 0 : ((step < 4) ? 2 : 1);
            } else {
                draw_size = (grow_timer >> 2) & 1;
            }
        }
        if ((invuln & 2) == 0) {
            draw_mario_sprite(&ppu, &oam_idx, mx, my, draw_size, pose, facing_left, pipe_anim_timer > 0);
        }
        /* Block bump vertical bounce overlay (exact ROM $EBD4..$EC38 parabola & 0x85/0x86/0x87 tiles) */
        if (bump_timer > 0) {
            static const int8_t s_bump_dy[11] = { 0, -1, -3, -5, -7, -7, -6, -4, -2, -1, 0 };
            bump_timer--;
            if (bump_timer == 0) {
                lvl.grid[bump_row][bump_col] = bump_mt;
                nes_level_stream_col(&lvl, &ppu, bump_col);
            } else {
                int bx = bump_col * 16 - cam_x;
                int by = 32 + bump_row * 16 + s_bump_dy[bump_timer];
                if (bump_is_used) {
                    uint8_t bpal = (cur_atype == AREA_OVERWORLD) ? 3 : 1;
                    emit_oam_ppu(&ppu, &oam_idx, bx,     by,     0x87, bpal);
                    emit_oam_ppu(&ppu, &oam_idx, bx + 8, by,     0x87, bpal | NES_OAM_FLIP_H);
                    emit_oam_ppu(&ppu, &oam_idx, bx,     by + 8, 0x87, bpal | NES_OAM_FLIP_V);
                    emit_oam_ppu(&ppu, &oam_idx, bx + 8, by + 8, 0x87, bpal | NES_OAM_FLIP_H | NES_OAM_FLIP_V);
                } else {
                    uint8_t t_top = (cur_atype == AREA_OVERWORLD) ? 0x85 : 0x86;
                    emit_oam_ppu(&ppu, &oam_idx, bx,     by,     t_top, 3);
                    emit_oam_ppu(&ppu, &oam_idx, bx + 8, by,     t_top, 3);
                    emit_oam_ppu(&ppu, &oam_idx, bx,     by + 8, 0x86,  3);
                    emit_oam_ppu(&ppu, &oam_idx, bx + 8, by + 8, 0x86,  3);
                }
            }
        }
        /* Flagpole green 3-sprite pennant ($E555..$E593) */
        if (!in_subarea && lvl.flag_col >= 0) {
            int fx = lvl.flag_col * 16 - cam_x - 8;
            emit_oam_ppu(&ppu, &oam_idx, fx,     48, 0x7E, 1);
            emit_oam_ppu(&ppu, &oam_idx, fx + 8, 48, 0x7F, 1);
            emit_oam_ppu(&ppu, &oam_idx, fx + 8, 56, 0x7E, 1);
        }
        nes_entities_render(&ents, &ppu, cam_x, frame, &oam_idx);

        /* PAL IntervalTimerControl ($077F = 17->0 -> 18 PAL frames) & GameTimerCtrlTimer ($0787 = 20 PAL frames = 0.40s) */
        if (interval_timer > 0) interval_timer--;
        else interval_timer = 17;
        if (!demo_mode && --game_timer_ticks <= 0) {
            game_timer_ticks = 20;
            if (timer_sec > 0) timer_sec--;
            if (timer_sec == 100 && !hurry_played) {
                hurry_played = 1;
                hurry_timer = 1;
                hurry_step = 0;
            }
            if (timer_sec == 0) {
                time_up_flag = 1;
                game_state = 4;
                death_timer = 0;
                death_is_pit = 0;
                death_freeze_frame = frame;
                mario_y.vel_y = -(0x0400);
                vel_x = 0;
                memset(sfx, 0, sizeof(sfx));
                nes_audio_silence_bgm();
                music_step = 0; music_timer = 1;
                continue;
            }
        }
        hud_update(&ppu, score, coins,
                   s_stages[stage_idx].world, s_stages[stage_idx].stage,
                   timer_sec, cur_player == 1, 0);

        /* Unified single-clock SMB1 ROM 4-channel music sequencer (P2 + P1 + Tri + Noise) */
        if (hurry_timer > 0) {
            if (--hurry_timer == 0) {
                uint32_t hlen = (uint32_t)(sizeof(smb_sfx_hurry_up) / sizeof(smb_sfx_hurry_up[0]));
                if ((uint32_t)hurry_step < hlen) {
                    const smb_step_t *n = &smb_sfx_hurry_up[hurry_step++];
                    uint32_t f = n->frames ? n->frames : 6u;
                    hurry_timer = (int)f;
                    play_music_step(n, 0);
                } else {
                    hurry_timer = 0;
                    music_timer = 1;
                }
            }
        } else if (music_timer > 0 && --music_timer == 0) {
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
            int hurry = (timer_sec < 100 && star_timer == 0);
            if (hurry) {
                f = (f * 2u) / 3u;
                if (f < 2u) f = 2u;
            }
            music_timer = f;
            play_music_step(n, hurry);
        }

        /* Keep Attract Demo silent like real SMB1 (Audio runs only in normal gameplay) */
        if (demo_mode) nes_audio_silence_bgm();

        nes_ppu_render_frame(&ppu, nes_fb);
        blit_scaled_to_fb(fb, nes_fb, NES_SCREEN_W, NES_SCREEN_H);

        frame++;
        while ((timer_ticks() - t0) < NES_PAL_FRAME_US) {
            /* busy wait on 1 MHz hardware timer (50 Hz PAL) */
        }
    }
    while (hid_getc() >= 0) {}
    audio_reset();
}
