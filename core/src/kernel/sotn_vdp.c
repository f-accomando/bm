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

void sotn_vdp_render_layer(const sotn_vdp_t *vdp, const sotn_layer_t *layer, uint16_t *fb)
{
    if (!layer || layer->w_tiles <= 0 || layer->h_tiles <= 0) return;

    int start_tx = layer->scroll_x / SOTN_TILE_SIZE;
    int end_tx   = (layer->scroll_x + SOTN_SCREEN_W - 1) / SOTN_TILE_SIZE;
    int start_ty = layer->scroll_y / SOTN_TILE_SIZE;
    int end_ty   = (layer->scroll_y + SOTN_SCREEN_H - 1) / SOTN_TILE_SIZE;

    if (start_tx < 0) start_tx = 0;
    if (start_ty < 0) start_ty = 0;
    if (end_tx >= layer->w_tiles) end_tx = layer->w_tiles - 1;
    if (end_ty >= layer->h_tiles) end_ty = layer->h_tiles - 1;

    for (int ty = start_ty; ty <= end_ty; ty++) {
        int sy0 = ty * SOTN_TILE_SIZE - layer->scroll_y;
        for (int tx = start_tx; tx <= end_tx; tx++) {
            uint16_t cell = layer->cells[ty * layer->w_tiles + tx];
            uint16_t tile_id = SOTN_CELL_TILE(cell);
            if (tile_id == 0 || tile_id >= SOTN_MAX_TILES) continue;

            uint16_t clut_id = SOTN_CELL_CLUT(cell);
            if (clut_id >= SOTN_MAX_CLUTS) clut_id = 0;
            int flip_h = SOTN_CELL_FLIPH(cell);
            int opaque = SOTN_CELL_OPAQUE(cell);

            int sx0 = tx * SOTN_TILE_SIZE - layer->scroll_x;
            const uint8_t *tbytes = vdp->tiles[tile_id];
            const uint16_t *pal = vdp->clut[clut_id];

            if (!flip_h && sx0 >= 0 && sx0 + 16 <= SOTN_SCREEN_W &&
                sy0 >= 0 && sy0 + 16 <= SOTN_SCREEN_H) {
                uint16_t *dst = &fb[sy0 * SOTN_SCREEN_W + sx0];
                if (opaque) {
                    sotn_asm_draw_tile16_4bpp_opaque(dst, SOTN_SCREEN_W * 2u, tbytes, pal);
                } else {
                    sotn_asm_draw_tile16_4bpp_trans(dst, SOTN_SCREEN_W * 2u, tbytes, pal);
                }
                continue;
            }

            for (int ry = 0; ry < 16; ry++) {
                int py = sy0 + ry;
                if (py < 0 || py >= SOTN_SCREEN_H) continue;
                uint16_t *drow = &fb[py * SOTN_SCREEN_W];
                const uint8_t *srow = &tbytes[ry * 8];
                for (int rx = 0; rx < 16; rx++) {
                    int px = sx0 + rx;
                    if (px < 0 || px >= SOTN_SCREEN_W) continue;
                    int sx_src = flip_h ? (15 - rx) : rx;
                    uint8_t byte = srow[sx_src >> 1];
                    uint8_t idx = (sx_src & 1) ? (byte >> 4) : (byte & 0x0Fu);
                    if (opaque || idx != 0) {
                        drow[px] = pal[idx];
                    }
                }
            }
        }
    }
}

void sotn_vdp_draw_sprite(const sotn_vdp_t *vdp, const sotn_spr_cmd_t *cmd, uint16_t *fb)
{
    if (!cmd || cmd->w == 0 || cmd->h == 0) return;
    int x0 = cmd->x;
    int y0 = cmd->y;
    int w = cmd->w;
    int h = cmd->h;

    if (x0 >= SOTN_SCREEN_W || y0 >= SOTN_SCREEN_H || x0 + w <= 0 || y0 + h <= 0) return;

    const uint16_t *pal = vdp->clut[cmd->clut_id % SOTN_MAX_CLUTS];
    int flip_h = (cmd->flags & SOTN_SPR_FLIP_H) != 0;
    int flip_v = (cmd->flags & SOTN_SPR_FLIP_V) != 0;

    int rx_start = (x0 < 0) ? -x0 : 0;
    int rx_end   = (x0 + w > SOTN_SCREEN_W) ? (SOTN_SCREEN_W - x0) : w;
    int ry_start = (y0 < 0) ? -y0 : 0;
    int ry_end   = (y0 + h > SOTN_SCREEN_H) ? (SOTN_SCREEN_H - y0) : h;

    /* Fast ARMv6 additive row path when unflipped and u+rx_start is byte-aligned (even) */
    int can_fast_add = (cmd->blend == SOTN_BLEND_ADD) && !flip_h && (((cmd->u + rx_start) & 1) == 0);

    for (int ry = ry_start; ry < ry_end; ry++) {
        int sy = (int)cmd->v + (flip_v ? (h - 1 - ry) : ry);
        if (sy < 0 || sy >= SOTN_SPR_H) continue;
        const uint8_t *vrow = &vdp->spr_vram[sy * SOTN_SPR_STRIDE];
        uint16_t *drow = &fb[(y0 + ry) * SOTN_SCREEN_W];

        if (can_fast_add) {
            int su0 = (int)cmd->u + rx_start;
            int count = rx_end - rx_start;
            if (su0 >= 0 && su0 + count <= SOTN_SPR_W && count > 0) {
                sotn_asm_blend_row_add565(&drow[x0 + rx_start], &vrow[su0 >> 1],
                                          (uint32_t)count, pal);
                continue;
            }
        }

        for (int rx = rx_start; rx < rx_end; rx++) {
            int su = (int)cmd->u + (flip_h ? (w - 1 - rx) : rx);
            if (su < 0 || su >= SOTN_SPR_W) continue;
            uint8_t byte = vrow[su >> 1];
            uint8_t idx = (su & 1) ? (byte >> 4) : (byte & 0x0Fu);
            if (idx == 0) continue;

            uint16_t c = pal[idx];
            int dx = x0 + rx;
            if (cmd->blend == SOTN_BLEND_ADD) {
                drow[dx] = sotn_add565(drow[dx], c);
            } else if (cmd->blend == SOTN_BLEND_AVG) {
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

/* Compact 5x7 font for HUD & diagnostics (ASCII 32..95) */
static const uint8_t s_font5x7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x00,0x00,0x5F,0x00,0x00}, /* '!' */
    {0x00,0x07,0x00,0x07,0x00}, /* '"' */
    {0x14,0x7F,0x14,0x7F,0x14}, /* '#' */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* '$' */
    {0x23,0x13,0x08,0x64,0x62}, /* '%' */
    {0x36,0x49,0x55,0x22,0x50}, /* '&' */
    {0x00,0x05,0x03,0x00,0x00}, /* '\'' */
    {0x00,0x1C,0x22,0x41,0x00}, /* '(' */
    {0x00,0x41,0x22,0x1C,0x00}, /* ')' */
    {0x14,0x08,0x3E,0x08,0x14}, /* '*' */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
    {0x00,0x50,0x30,0x00,0x00}, /* ',' */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' */
    {0x00,0x56,0x36,0x00,0x00}, /* ';' */
    {0x08,0x14,0x22,0x41,0x00}, /* '<' */
    {0x14,0x14,0x14,0x14,0x14}, /* '=' */
    {0x00,0x41,0x22,0x14,0x08}, /* '>' */
    {0x02,0x01,0x51,0x09,0x06}, /* '?' */
    {0x32,0x49,0x79,0x41,0x3E}, /* '@' */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
    {0x20,0x40,0x41,0x3F,0x01}, /* 'J' */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */
    {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
    {0x61,0x51,0x49,0x45,0x43}, /* 'Z' */
    {0x00,0x7F,0x41,0x41,0x00}, /* '[' */
    {0x02,0x04,0x08,0x10,0x20}, /* '\\' */
    {0x00,0x41,0x41,0x7F,0x00}, /* ']' */
    {0x04,0x02,0x01,0x02,0x04}, /* '^' */
    {0x40,0x40,0x40,0x40,0x40}  /* '_' */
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
