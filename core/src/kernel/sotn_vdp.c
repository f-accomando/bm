/*
 * sotn_vdp.c - Native PS1-style 2D Software VDP (C routines + host fallbacks)
 */
#include "sotn_vdp.h"
#include <string.h>

uint16_t sotn_bgr555_to_rgb565(uint16_t c)
{
    uint16_t r = (uint16_t)(c & 0x1Fu);
    uint16_t g = (uint16_t)((c >> 5) & 0x1Fu);
    uint16_t b = (uint16_t)((c >> 10) & 0x1Fu);
    uint16_t g6 = (uint16_t)((g << 1) | (g >> 4));
    return (uint16_t)((r << 11) | (g6 << 5) | b);
}

uint16_t sotn_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)((((uint16_t)(r >> 3)) << 11) |
                      (((uint16_t)(g >> 2)) << 5) |
                      ((uint16_t)(b >> 3)));
}

uint16_t sotn_add565(uint16_t a, uint16_t b)
{
    uint32_t rb = (a & 0x1Fu) + (b & 0x1Fu);
    uint32_t gb = ((a >> 5) & 0x3Fu) + ((b >> 5) & 0x3Fu);
    uint32_t rr = ((a >> 11) & 0x1Fu) + ((b >> 11) & 0x1Fu);
    if (rb > 31u) rb = 31u;
    if (gb > 63u) gb = 63u;
    if (rr > 31u) rr = 31u;
    return (uint16_t)((rr << 11) | (gb << 5) | rb);
}

uint16_t sotn_avg565(uint16_t a, uint16_t b)
{
    return (uint16_t)(((a & 0xF7DEu) >> 1) + ((b & 0xF7DEu) >> 1));
}

void sotn_vdp_init(sotn_vdp_t *vdp)
{
    memset(vdp, 0, sizeof(*vdp));
}

#if !defined(__arm__) || defined(SOTN_HOST_BUILD)
void sotn_asm_draw_tile16_4bpp_subpage(uint16_t *dst, uint32_t dst_stride_bytes,
                                       const uint8_t *src_subpage_tile, const uint16_t *clut16)
{
    for (int y = 0; y < 16; y++) {
        uint16_t *row = (uint16_t *)((uint8_t *)dst + (uint32_t)y * dst_stride_bytes);
        const uint8_t *srow = src_subpage_tile + (uint32_t)y * SOTN_SUBPAGE_STRIDE;
        for (int x = 0; x < 8; x++) {
            uint8_t b = srow[x];
            uint8_t lo = b & 0x0Fu;
            uint8_t hi = (b >> 4) & 0x0Fu;
            if (lo) row[x * 2]     = clut16[lo];
            if (hi) row[x * 2 + 1] = clut16[hi];
        }
    }
}

void sotn_asm_draw_tile16_4bpp_opaque(uint16_t *dst, uint32_t dst_stride_bytes,
                                      const uint8_t *tile_4bpp, const uint16_t *clut16)
{
    for (int y = 0; y < 16; y++) {
        uint16_t *row = (uint16_t *)((uint8_t *)dst + (uint32_t)y * dst_stride_bytes);
        for (int x = 0; x < 8; x++) {
            uint8_t b = *tile_4bpp++;
            row[x * 2]     = clut16[b & 0x0Fu];
            row[x * 2 + 1] = clut16[(b >> 4) & 0x0Fu];
        }
    }
}

void sotn_asm_draw_tile16_4bpp_trans(uint16_t *dst, uint32_t dst_stride_bytes,
                                     const uint8_t *tile_4bpp, const uint16_t *clut16)
{
    for (int y = 0; y < 16; y++) {
        uint16_t *row = (uint16_t *)((uint8_t *)dst + (uint32_t)y * dst_stride_bytes);
        for (int x = 0; x < 8; x++) {
            uint8_t b = *tile_4bpp++;
            uint8_t lo = b & 0x0Fu;
            uint8_t hi = (b >> 4) & 0x0Fu;
            if (lo) row[x * 2]     = clut16[lo];
            if (hi) row[x * 2 + 1] = clut16[hi];
        }
    }
}

void sotn_asm_blend_row_avg565(uint16_t *dst, uint32_t count, uint16_t tint565)
{
    uint16_t half_tint = (uint16_t)((tint565 & 0xF7DEu) >> 1);
    for (uint32_t i = 0; i < count; i++) {
        dst[i] = (uint16_t)(((dst[i] & 0xF7DEu) >> 1) + half_tint);
    }
}

void sotn_asm_blend_row_add565(uint16_t *dst, const uint8_t *src_4bpp_row,
                               uint32_t count, const uint16_t *clut16)
{
    for (uint32_t i = 0; i < count; i++) {
        uint8_t byte = src_4bpp_row[i >> 1];
        uint8_t idx = (i & 1u) ? (byte >> 4) : (byte & 0x0Fu);
        if (idx) dst[i] = sotn_add565(dst[i], clut16[idx]);
    }
}

void sotn_asm_alucard_phys(sotn_phys_t *p, int move_dir, int jump_held)
{
    if (p->backdash_timer <= 0) {
        if (move_dir > 0) {
            p->vel_x += p->accel;
            if (p->vel_x > p->max_run) p->vel_x = p->max_run;
        } else if (move_dir < 0) {
            p->vel_x -= p->accel;
            if (p->vel_x < -p->max_run) p->vel_x = -p->max_run;
        } else {
            if (p->vel_x > 0) {
                p->vel_x -= p->decel;
                if (p->vel_x < 0) p->vel_x = 0;
            } else if (p->vel_x < 0) {
                p->vel_x += p->decel;
                if (p->vel_x > 0) p->vel_x = 0;
            }
        }
    }
    if (!p->on_ground) {
        if (!jump_held && p->vel_y < -0x018000) {
            p->vel_y >>= 1;
        }
        p->vel_y += p->grav;
        if (p->vel_y > p->max_fall) p->vel_y = p->max_fall;
    }
    p->pos_x += p->vel_x;
    p->pos_y += p->vel_y;
}
#endif

static uint16_t lerp565(uint16_t a, uint16_t b, int num, int den)
{
    int ra = (a >> 11) & 0x1F, ga = (a >> 5) & 0x3F, ba = a & 0x1F;
    int rb = (b >> 11) & 0x1F, gb = (b >> 5) & 0x3F, bb = b & 0x1F;
    int r = ra + ((rb - ra) * num) / den;
    int g = ga + ((gb - ga) * num) / den;
    int bl = ba + ((bb - ba) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

void sotn_vdp_draw_sky_gradient(uint16_t *fb, uint16_t top_c, uint16_t mid_c, uint16_t bot_c)
{
    int split = SOTN_SCREEN_H / 2;
    for (int y = 0; y < SOTN_SCREEN_H; y++) {
        uint16_t c = (y < split)
            ? lerp565(top_c, mid_c, y, split)
            : lerp565(mid_c, bot_c, y - split, SOTN_SCREEN_H - split);
        uint16_t *row = &fb[y * SOTN_SCREEN_W];
        for (int x = 0; x < SOTN_SCREEN_W; x++) {
            row[x] = c;
        }
    }
}

void sotn_vdp_render_ps1_layer(const sotn_vdp_t *vdp, const uint16_t *cells,
                               int w_tiles, int h_tiles,
                               int scroll_x, int scroll_y, int wrap_xy, uint16_t *fb)
{
    if (!vdp || !cells || w_tiles <= 0 || h_tiles <= 0) return;

    int start_tx, end_tx, start_ty, end_ty;
    if (wrap_xy) {
        int px_w = w_tiles * SOTN_TILE_SIZE;
        int px_h = h_tiles * SOTN_TILE_SIZE;
        scroll_x %= px_w; if (scroll_x < 0) scroll_x += px_w;
        scroll_y %= px_h; if (scroll_y < 0) scroll_y += px_h;
        start_tx = scroll_x / SOTN_TILE_SIZE;
        end_tx   = start_tx + (SOTN_SCREEN_W / SOTN_TILE_SIZE) + 1;
        start_ty = scroll_y / SOTN_TILE_SIZE;
        end_ty   = start_ty + (SOTN_SCREEN_H / SOTN_TILE_SIZE) + 1;
    } else {
        start_tx = scroll_x / SOTN_TILE_SIZE;
        end_tx   = (scroll_x + SOTN_SCREEN_W - 1) / SOTN_TILE_SIZE;
        start_ty = scroll_y / SOTN_TILE_SIZE;
        end_ty   = (scroll_y + SOTN_SCREEN_H - 1) / SOTN_TILE_SIZE;
        if (start_tx < 0) start_tx = 0;
        if (start_ty < 0) start_ty = 0;
        if (end_tx >= w_tiles) end_tx = w_tiles - 1;
        if (end_ty >= h_tiles) end_ty = h_tiles - 1;
    }

    for (int ty = start_ty; ty <= end_ty; ty++) {
        int rty = wrap_xy ? (ty % h_tiles) : ty;
        int sy0 = ty * SOTN_TILE_SIZE - scroll_y;
        for (int tx = start_tx; tx <= end_tx; tx++) {
            int rtx = wrap_xy ? (tx % w_tiles) : tx;
            uint16_t tid = cells[rty * w_tiles + rtx];
            if (tid == 0 || tid >= SOTN_NUM_TILEDEFS) continue;

            uint8_t pg = vdp->tile_page[tid];
            uint8_t ix = vdp->tile_index[tid];
            uint8_t cl = vdp->tile_clut[tid];

            int tcol = ix & 15;
            int trow = ix >> 4;
            uint32_t sub = (uint32_t)(pg * 4) + (uint32_t)((trow >> 3) * 2) + (uint32_t)(tcol >> 3);
            if (sub * SOTN_SUBPAGE_BYTES + SOTN_SUBPAGE_BYTES > SOTN_FNO3_BYTES) continue;

            int sub_x = (tcol & 7) * 16;
            int sub_y = (trow & 7) * 16;
            const uint8_t *tptr = &vdp->fno3_vram[sub * SOTN_SUBPAGE_BYTES +
                                                  (uint32_t)sub_y * SOTN_SUBPAGE_STRIDE +
                                                  (uint32_t)(sub_x >> 1)];
            const uint16_t *pal = vdp->clut[cl];
            int sx0 = tx * SOTN_TILE_SIZE - scroll_x;

            if (sx0 >= 0 && sx0 + 16 <= SOTN_SCREEN_W &&
                sy0 >= 0 && sy0 + 16 <= SOTN_SCREEN_H) {
                sotn_asm_draw_tile16_4bpp_subpage(&fb[sy0 * SOTN_SCREEN_W + sx0],
                                                  SOTN_SCREEN_W * 2u, tptr, pal);
                continue;
            }

            for (int ry = 0; ry < 16; ry++) {
                int py = sy0 + ry;
                if (py < 0 || py >= SOTN_SCREEN_H) continue;
                uint16_t *drow = &fb[py * SOTN_SCREEN_W];
                const uint8_t *srow = tptr + (uint32_t)ry * SOTN_SUBPAGE_STRIDE;
                for (int rx = 0; rx < 16; rx++) {
                    int px = sx0 + rx;
                    if (px < 0 || px >= SOTN_SCREEN_W) continue;
                    uint8_t byte = srow[rx >> 1];
                    uint8_t ci = (rx & 1) ? (byte >> 4) : (byte & 0x0Fu);
                    if (ci) drow[px] = pal[ci];
                }
            }
        }
    }
}

void sotn_vdp_draw_arc_sprite(const sotn_vdp_t *vdp, int frame_idx,
                              int foot_x, int foot_y, int facing_left,
                              uint8_t clut_id, uint8_t blend, uint16_t *fb)
{
    if (!vdp || frame_idx < 0 || frame_idx >= (int)vdp->num_arc_frames) return;
    const sotn_arc_frame_t *fr = &vdp->arc_frames[frame_idx];
    int w = fr->w;
    int h = fr->h;
    if (w == 0 || h == 0) return;
    if (fr->data_off + (uint32_t)((w * h) / 2) > SOTN_ARC_PIX_MAX) return;

    const uint8_t *pix = &vdp->arc_pix[fr->data_off];
    const uint16_t *pal = vdp->clut[clut_id];

    int x0 = foot_x - (w / 2);
    int y0 = foot_y - h;
    if (x0 >= SOTN_SCREEN_W || y0 >= SOTN_SCREEN_H || x0 + w <= 0 || y0 + h <= 0) return;

    int rx_start = (x0 < 0) ? -x0 : 0;
    int rx_end   = (x0 + w > SOTN_SCREEN_W) ? (SOTN_SCREEN_W - x0) : w;
    int ry_start = (y0 < 0) ? -y0 : 0;
    int ry_end   = (y0 + h > SOTN_SCREEN_H) ? (SOTN_SCREEN_H - y0) : h;

    for (int ry = ry_start; ry < ry_end; ry++) {
        uint16_t *drow = &fb[(y0 + ry) * SOTN_SCREEN_W];
        int row_off = ry * w;
        for (int rx = rx_start; rx < rx_end; rx++) {
            int sx = facing_left ? (w - 1 - rx) : rx;
            int idx = row_off + sx;
            uint8_t byte = pix[idx >> 1];
            uint8_t ci = (idx & 1) ? (byte >> 4) : (byte & 0x0Fu);
            if (!ci) continue;

            uint16_t c = pal[ci];
            int dx = x0 + rx;
            if (blend == SOTN_BLEND_ADD) {
                drow[dx] = sotn_add565(drow[dx], c);
            } else if (blend == SOTN_BLEND_AVG) {
                drow[dx] = sotn_avg565(drow[dx], c);
            } else {
                drow[dx] = c;
            }
        }
    }
}

void sotn_vdp_draw_hud_sprite(const sotn_vdp_t *vdp, int subpage,
                              int u, int v, int w, int h,
                              int dst_x, int dst_y,
                              uint8_t clut_id, uint8_t blend, uint8_t flags, uint16_t *fb)
{
    if (!vdp || subpage < 0 || subpage >= 4 || w <= 0 || h <= 0) return;
    if (dst_x >= SOTN_SCREEN_W || dst_y >= SOTN_SCREEN_H || dst_x + w <= 0 || dst_y + h <= 0) return;

    const uint8_t *page_ptr = &vdp->hud_vram[(uint32_t)subpage * SOTN_SUBPAGE_BYTES];
    const uint16_t *pal = vdp->clut[clut_id];
    int flip_h = (flags & SOTN_SPR_FLIP_H) != 0;
    int flip_v = (flags & SOTN_SPR_FLIP_V) != 0;

    int rx_start = (dst_x < 0) ? -dst_x : 0;
    int rx_end   = (dst_x + w > SOTN_SCREEN_W) ? (SOTN_SCREEN_W - dst_x) : w;
    int ry_start = (dst_y < 0) ? -dst_y : 0;
    int ry_end   = (dst_y + h > SOTN_SCREEN_H) ? (SOTN_SCREEN_H - dst_y) : h;

    for (int ry = ry_start; ry < ry_end; ry++) {
        int sy = v + (flip_v ? (h - 1 - ry) : ry);
        if ((unsigned)sy >= 128u) continue;
        const uint8_t *srow = page_ptr + (uint32_t)sy * SOTN_SUBPAGE_STRIDE;
        uint16_t *drow = &fb[(dst_y + ry) * SOTN_SCREEN_W];
        for (int rx = rx_start; rx < rx_end; rx++) {
            int sx = u + (flip_h ? (w - 1 - rx) : rx);
            if ((unsigned)sx >= 128u) continue;
            uint8_t byte = srow[sx >> 1];
            uint8_t ci = (sx & 1) ? (byte >> 4) : (byte & 0x0Fu);
            if (!ci) continue;
            uint16_t c = pal[ci];
            int dx = dst_x + rx;
            if (blend == SOTN_BLEND_ADD) {
                drow[dx] = sotn_add565(drow[dx], c);
            } else if (blend == SOTN_BLEND_AVG) {
                drow[dx] = sotn_avg565(drow[dx], c);
            } else {
                drow[dx] = c;
            }
        }
    }
}

void sotn_vdp_draw_fog_band(uint16_t *fb, int y0, int height, int scroll_x, uint16_t tint565, int mode)
{
    if (y0 < 0) { height += y0; y0 = 0; }
    if (y0 + height > SOTN_SCREEN_H) height = SOTN_SCREEN_H - y0;
    if (height <= 0) return;

    for (int ry = 0; ry < height; ry++) {
        int y = y0 + ry;
        uint16_t *row = &fb[y * SOTN_SCREEN_W];
        int wave = ((ry * 7 + scroll_x) & 31);
        if (mode == SOTN_BLEND_AVG) {
            if (((ry + (wave >> 3)) & 1) == 0) {
                sotn_asm_blend_row_avg565(row, SOTN_SCREEN_W, tint565);
            } else {
                for (int x = 0; x < SOTN_SCREEN_W; x++) {
                    if (((x + scroll_x + ry * 3) & 7) < 5) {
                        row[x] = sotn_avg565(row[x], tint565);
                    }
                }
            }
        } else {
            for (int x = 0; x < SOTN_SCREEN_W; x++) {
                if (((x + scroll_x + ry * 3) & 3) < 2) {
                    row[x] = sotn_add565(row[x], tint565);
                }
            }
        }
    }
}

void sotn_vdp_draw_rect_blend(uint16_t *fb, int x, int y, int w, int h, uint16_t color, int blend_mode)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SOTN_SCREEN_W) w = SOTN_SCREEN_W - x;
    if (y + h > SOTN_SCREEN_H) h = SOTN_SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    for (int ry = 0; ry < h; ry++) {
        uint16_t *row = &fb[(y + ry) * SOTN_SCREEN_W + x];
        if (blend_mode == SOTN_BLEND_AVG) {
            sotn_asm_blend_row_avg565(row, (uint32_t)w, color);
        } else if (blend_mode == SOTN_BLEND_ADD) {
            for (int rx = 0; rx < w; rx++) row[rx] = sotn_add565(row[rx], color);
        } else {
            for (int rx = 0; rx < w; rx++) row[rx] = color;
        }
    }
}

void sotn_vdp_draw_rect_solid(uint16_t *fb, int x, int y, int w, int h, uint16_t color)
{
    sotn_vdp_draw_rect_blend(fb, x, y, w, h, color, SOTN_BLEND_NONE);
}

static const uint8_t s_font5x7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00},
    {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00},
    {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08},
    {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E},
    {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E},
    {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41},
    {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F},
    {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07},
    {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00},
    {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40}
};

void sotn_vdp_draw_text_5x7(uint16_t *fb, int x, int y, const char *s, uint16_t fg, uint16_t shadow)
{
    if (!s) return;
    int cx = x;
    while (*s) {
        char ch = *s++;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
        if (ch < 32 || ch > 95) ch = ' ';
        const uint8_t *col = s_font5x7[ch - 32];
        for (int c = 0; c < 5; c++) {
            uint8_t bits = col[c];
            for (int r = 0; r < 7; r++) {
                if (bits & (1u << r)) {
                    int px = cx + c;
                    int py = y + r;
                    if (px + 1 >= 0 && px + 1 < SOTN_SCREEN_W && py + 1 >= 0 && py + 1 < SOTN_SCREEN_H) {
                        fb[(py + 1) * SOTN_SCREEN_W + (px + 1)] = shadow;
                    }
                    if (px >= 0 && px < SOTN_SCREEN_W && py >= 0 && py < SOTN_SCREEN_H) {
                        fb[py * SOTN_SCREEN_W + px] = fg;
                    }
                }
            }
        }
        cx += 6;
    }
}
