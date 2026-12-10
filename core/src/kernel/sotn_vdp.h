/*
 * sotn_vdp.h - Native PS1-style 2D Software VDP for Bare-Metal ARM1176 (bm)
 *
 * Models the PlayStation 1 2D pipeline directly in plain C structs + ARMv6 A32
 * assembly hot-paths without emulating MIPS R3000A or GP0/GP1 command FIFOs:
 *   - 256x240 native PS1 low-res framebuffer in RGB565
 *   - 16x16 4bpp packed-nibble background tiles (low nibble = even X, high = odd X)
 *   - 256x256 4bpp sprite VRAM page (stride 128 bytes/row)
 *   - 32 CLUTs of 16 RGB565 colors converted from PS1 BGR555
 *   - PS1 semi-transparency modes: ABR=0 average (50/50) and ABR=1 additive
 */
#ifndef SOTN_VDP_H
#define SOTN_VDP_H

#include <stdint.h>

#define SOTN_SCREEN_W      256
#define SOTN_SCREEN_H      240
#define SOTN_TILE_SIZE     16
#define SOTN_TILE_BYTES    128  /* 16x16 @ 4bpp = 128 bytes */

#define SOTN_MAX_TILES     512
#define SOTN_MAX_CLUTS     32

#define SOTN_SPR_W         256
#define SOTN_SPR_H         256
#define SOTN_SPR_STRIDE    (SOTN_SPR_W / 2) /* 128 bytes/row */
#define SOTN_SPR_VRAM_SIZE (SOTN_SPR_H * SOTN_SPR_STRIDE)

#define SOTN_MAP_MAX_W     64
#define SOTN_MAP_MAX_H     16

#define SOTN_BLEND_NONE    0
#define SOTN_BLEND_AVG     1    /* PS1 ABR=0: 0.5*B + 0.5*F */
#define SOTN_BLEND_ADD     2    /* PS1 ABR=1: clamp(B + F) */

#define SOTN_SPR_FLIP_H    (1u << 0)
#define SOTN_SPR_FLIP_V    (1u << 1)

/* Tilemap cell encoding (uint16_t):
 *   bits 0..8  : tile_id (0..511)
 *   bits 9..13 : clut_id (0..31)
 *   bit  14    : flip_h
 *   bit  15    : opaque (skip transparency check when set)
 */
#define SOTN_CELL(tile, clut, fliph, opaque) \
    ((uint16_t)(((uint32_t)(tile) & 0x1FFu) | \
                (((uint32_t)(clut) & 0x1Fu) << 9) | \
                ((fliph) ? (1u << 14) : 0u) | \
                ((opaque) ? (1u << 15) : 0u)))

#define SOTN_CELL_TILE(c)   ((uint16_t)((c) & 0x1FFu))
#define SOTN_CELL_CLUT(c)   ((uint16_t)(((c) >> 9) & 0x1Fu))
#define SOTN_CELL_FLIPH(c)  (((c) & (1u << 14)) != 0u)
#define SOTN_CELL_OPAQUE(c) (((c) & (1u << 15)) != 0u)

typedef struct {
    uint8_t  tiles[SOTN_MAX_TILES][SOTN_TILE_BYTES];
    uint8_t  spr_vram[SOTN_SPR_VRAM_SIZE];
    uint16_t clut[SOTN_MAX_CLUTS][16];
    uint16_t clut_stp[SOTN_MAX_CLUTS]; /* bitmask of semi-transparent indices */
    uint8_t  assets_from_pak;
} sotn_vdp_t;

typedef struct {
    int      w_tiles;
    int      h_tiles;
    int      scroll_x;
    int      scroll_y;
    uint16_t cells[SOTN_MAP_MAX_W * SOTN_MAP_MAX_H];
} sotn_layer_t;

typedef struct {
    int     x;
    int     y;
    uint8_t u;
    uint8_t v;
    uint8_t w;
    uint8_t h;
    uint8_t clut_id;
    uint8_t blend;
    uint8_t flags;
} sotn_spr_cmd_t;

/* Fixed struct layout shared with sotn_vdp_asm.S (do not reorder fields) */
typedef struct {
    int32_t pos_x;          /* offset 0:  16.16 fixed-point world X */
    int32_t pos_y;          /* offset 4:  16.16 fixed-point world Y (feet) */
    int32_t vel_x;          /* offset 8:  16.16 */
    int32_t vel_y;          /* offset 12: 16.16 */
    int32_t grav;           /* offset 16: gravity per frame */
    int32_t max_fall;       /* offset 20: terminal fall speed */
    int32_t max_run;        /* offset 24: max run speed */
    int32_t accel;          /* offset 28: horizontal accel */
    int32_t decel;          /* offset 32: horizontal friction */
    int32_t on_ground;      /* offset 36: 1 if grounded */
    int32_t backdash_timer; /* offset 40: >0 during backdash */
} sotn_phys_t;

uint16_t sotn_bgr555_to_rgb565(uint16_t bgr555);
uint16_t sotn_rgb565(uint8_t r, uint8_t g, uint8_t b);
uint16_t sotn_add565(uint16_t a, uint16_t b);
uint16_t sotn_avg565(uint16_t a, uint16_t b);

void sotn_vdp_init(sotn_vdp_t *vdp);
void sotn_vdp_draw_sky_gradient(uint16_t *fb, uint16_t top_c, uint16_t mid_c, uint16_t bot_c);
void sotn_vdp_render_layer(const sotn_vdp_t *vdp, const sotn_layer_t *layer, uint16_t *fb);
void sotn_vdp_draw_sprite(const sotn_vdp_t *vdp, const sotn_spr_cmd_t *cmd, uint16_t *fb);
void sotn_vdp_draw_fog_band(uint16_t *fb, int y0, int height, int scroll_x, uint16_t tint565, int mode);
void sotn_vdp_draw_rect_blend(uint16_t *fb, int x, int y, int w, int h, uint16_t color, int blend_mode);
void sotn_vdp_draw_rect_solid(uint16_t *fb, int x, int y, int w, int h, uint16_t color);
void sotn_vdp_draw_text_5x7(uint16_t *fb, int x, int y, const char *s, uint16_t fg, uint16_t shadow);

/* ARMv6 assembly hot-paths (C fallbacks provided on non-ARM hosts) */
void sotn_asm_draw_tile16_4bpp_opaque(uint16_t *dst, uint32_t dst_stride_bytes,
                                      const uint8_t *tile_4bpp, const uint16_t *clut16);
void sotn_asm_draw_tile16_4bpp_trans(uint16_t *dst, uint32_t dst_stride_bytes,
                                     const uint8_t *tile_4bpp, const uint16_t *clut16);
void sotn_asm_blend_row_avg565(uint16_t *dst, uint32_t count, uint16_t tint565);
void sotn_asm_blend_row_add565(uint16_t *dst, const uint8_t *src_4bpp_row,
                               uint32_t count, const uint16_t *clut16);
void sotn_asm_alucard_phys(sotn_phys_t *p, int move_dir, int jump_held);

#endif
