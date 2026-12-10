/*
 * sotn_vdp.h - Native PS1-style 2D Software VDP for Bare-Metal ARM1176 (bm)
 *
 * Models the authentic SOTN PS1 2D hardware pipeline in C + ARMv6 A32 assembly:
 *   - 256x240 native PS1 framebuffer in RGB565
 *   - 32 x 8KB (128x128) 4bpp VRAM sub-pages matching F_NO3.BIN layout
 *   - 2048-entry PS1 TileDef (gfxPage, gfxIndex, clutId, collision)
 *   - 256 CLUTs of 16 RGB565 colors converted from PS1 BGR555
 *   - Variable-size 4bpp Alucard sprite frames matching BIN/ARC_F.BIN
 *   - 32 KB F_GAME.BIN 4bpp HUD/FX sprite VRAM page
 *   - PS1 semi-transparency: ABR=0 average (50/50) and ABR=1 additive (saturating)
 */
#ifndef SOTN_VDP_H
#define SOTN_VDP_H

#include <stdint.h>

#define SOTN_SCREEN_W       256
#define SOTN_SCREEN_H       240
#define SOTN_TILE_SIZE      16

#define SOTN_FNO3_BYTES     262144u /* 32 sub-pages x 8192 bytes */
#define SOTN_SUBPAGE_BYTES  8192u   /* 128x128 @ 4bpp = 64 bytes/row */
#define SOTN_SUBPAGE_STRIDE 64u
#define SOTN_MAX_CLUTS      256
#define SOTN_NUM_TILEDEFS   2048
#define SOTN_MAX_ARC_FRAMES 64
#define SOTN_ARC_PIX_MAX    65536u
#define SOTN_HUD_VRAM_BYTES 32768u  /* 4 x 8KB 128x128 4bpp sub-pages */

#define SOTN_BLEND_NONE     0
#define SOTN_BLEND_AVG      1       /* PS1 ABR=0: 0.5*B + 0.5*F */
#define SOTN_BLEND_ADD      2       /* PS1 ABR=1: clamp(B + F) */

#define SOTN_SPR_FLIP_H     (1u << 0)
#define SOTN_SPR_FLIP_V     (1u << 1)

typedef struct __attribute__((packed)) {
    uint32_t data_off;
    uint8_t  w;
    uint8_t  h;
    int8_t   ox;
    int8_t   oy;
} sotn_arc_frame_t;

typedef struct {
    uint8_t          fno3_vram[SOTN_FNO3_BYTES];
    uint16_t         clut[SOTN_MAX_CLUTS][16];
    uint16_t         clut_stp[SOTN_MAX_CLUTS];
    uint8_t          tile_page[SOTN_NUM_TILEDEFS];
    uint8_t          tile_index[SOTN_NUM_TILEDEFS];
    uint8_t          tile_clut[SOTN_NUM_TILEDEFS];
    uint8_t          tile_coll[SOTN_NUM_TILEDEFS];
    sotn_arc_frame_t arc_frames[SOTN_MAX_ARC_FRAMES];
    uint16_t         num_arc_frames;
    uint8_t          arc_pix[SOTN_ARC_PIX_MAX];
    uint8_t          hud_vram[SOTN_HUD_VRAM_BYTES];
    uint8_t          pak_v2_loaded;
} sotn_vdp_t;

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
void sotn_vdp_render_ps1_layer(const sotn_vdp_t *vdp, const uint16_t *cells,
                               int w_tiles, int h_tiles,
                               int scroll_x, int scroll_y, int wrap_xy, uint16_t *fb);
void sotn_vdp_draw_arc_sprite(const sotn_vdp_t *vdp, int frame_idx,
                              int foot_x, int foot_y, int facing_left,
                              uint8_t clut_id, uint8_t blend, uint16_t *fb);
void sotn_vdp_draw_hud_sprite(const sotn_vdp_t *vdp, int subpage,
                              int u, int v, int w, int h,
                              int dst_x, int dst_y,
                              uint8_t clut_id, uint8_t blend, uint8_t flags, uint16_t *fb);
void sotn_vdp_draw_fog_band(uint16_t *fb, int y0, int height, int scroll_x, uint16_t tint565, int mode);
void sotn_vdp_draw_rect_blend(uint16_t *fb, int x, int y, int w, int h, uint16_t color, int blend_mode);
void sotn_vdp_draw_rect_solid(uint16_t *fb, int x, int y, int w, int h, uint16_t color);
void sotn_vdp_draw_text_5x7(uint16_t *fb, int x, int y, const char *s, uint16_t fg, uint16_t shadow);

/* ARMv6 assembly hot-paths (C fallbacks provided on non-ARM hosts) */
void sotn_asm_draw_tile16_4bpp_subpage(uint16_t *dst, uint32_t dst_stride_bytes,
                                       const uint8_t *src_subpage_tile, const uint16_t *clut16);
void sotn_asm_draw_tile16_4bpp_opaque(uint16_t *dst, uint32_t dst_stride_bytes,
                                      const uint8_t *tile_4bpp, const uint16_t *clut16);
void sotn_asm_draw_tile16_4bpp_trans(uint16_t *dst, uint32_t dst_stride_bytes,
                                     const uint8_t *tile_4bpp, const uint16_t *clut16);
void sotn_asm_blend_row_avg565(uint16_t *dst, uint32_t count, uint16_t tint565);
void sotn_asm_blend_row_add565(uint16_t *dst, const uint8_t *src_4bpp_row,
                               uint32_t count, const uint16_t *clut16);
void sotn_asm_alucard_phys(sotn_phys_t *p, int move_dir, int jump_held);

#endif
