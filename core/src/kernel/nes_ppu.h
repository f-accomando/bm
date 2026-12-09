/*
 * nes_ppu.h - Native Software PPU for Bare-Metal ARM1176 (Raspberry Pi Zero W)
 *
 * Didactic note:
 * On a real NES, the 6502 CPU does not have direct access to video RAM.
 * Instead, it writes commands byte-by-byte through memory-mapped I/O ports
 * ($2000 PPUCTRL, $2001 PPUMASK, $2005 PPUSCROLL, $2006 PPUADDR, $2007 PPUDATA,
 * and $4014 OAM DMA).
 *
 * Because this is a NATIVE bare-metal port (not an emulator), we eliminate the
 * 2C02 hardware PPU registers and let the game update plain RAM arrays directly.
 * At the end of each frame (60 Hz), nes_ppu_render_frame() composites the
 * nametables and OAM sprites into a 256x240 RGB565 buffer, which is then
 * blitted (and optionally scaled) onto bm's framebuffer.
 */

#ifndef NES_PPU_H
#define NES_PPU_H

#include <stdint.h>
#include "drivers/fb.h"

/* NES native resolution: 32x30 tiles of 8x8 pixels */
#define NES_SCREEN_W   256
#define NES_SCREEN_H   240
#define NES_TILE_COLS  32
#define NES_TILE_ROWS  30
#define NES_NAMETABLE_SIZE (NES_TILE_COLS * NES_TILE_ROWS) /* 960 bytes */

/* OAM (Object Attribute Memory) sprite attribute flags (identical to NES) */
#define NES_OAM_PAL_MASK   0x03  /* Bits 0-1: Sprite palette index (0..3) */
#define NES_OAM_BEHIND_BG  0x20  /* Bit 5:    0 = in front of BG, 1 = behind BG */
#define NES_OAM_FLIP_H     0x40  /* Bit 6:    1 = flip horizontally */
#define NES_OAM_FLIP_V     0x80  /* Bit 7:    1 = flip vertically */

/*
 * Single hardware-style sprite entry (4 bytes, matching NES OAM layout).
 * On the NES, 64 of these live in $0200-$02FF and are copied via $4014 DMA.
 * Here, the game writes directly to ppu->oam[i].
 */
typedef struct {
    uint8_t y;      /* Top Y coordinate on screen (0..239; >= 240 is off-screen) */
    uint8_t tile;   /* Tile index in Sprite Pattern Table (CHR tiles 256..511) */
    uint8_t attr;   /* Palette (bits 0..1), priority (bit 5), flip H/V (bits 6..7) */
    uint8_t x;      /* Left X coordinate on screen (0..255) */
} nes_oam_entry_t;

/*
 * Complete state of our Native Software PPU.
 * Notice how clean this is compared to emulating $2000-$2007 latches!
 */
typedef struct {
    /*
     * Two nametables arranged side-by-side (vertical mirroring, as in SMB1).
     * Each entry is a tile index (0..255) into the Background Pattern Table.
     */
    uint8_t nametable[2][NES_NAMETABLE_SIZE];

    /*
     * Attribute tables: each byte controls the 2-bit palette (0..3) for a
     * 4x4 tile (32x32 pixel) super-block, divided into four 2x2 quadrants.
     */
    uint8_t attr[2][64];

    /*
     * Active palettes: 4 background palettes and 4 sprite palettes.
     * Each entry is an index (0..63) into nes_master_pal[64].
     * Color index 0 of pal_bg[0][0] is the universal background/sky color.
     */
    uint8_t pal_bg[4][4];
    uint8_t pal_sp[4][4];

    /*
     * Horizontal scroll offset in pixels (0..511 across the 2 nametables).
     * Rows above split_y use scroll = 0 (status bar), rows >= split_y use
     * scroll_x (replaces the NES hardware "Sprite 0 Hit" trick!).
     */
    uint16_t scroll_x;
    uint16_t split_y;

    /* 64 sprites (OAM) */
    nes_oam_entry_t oam[64];
} nes_ppu_t;

/*
 * Fixed-point (24.8) player physics state used to demonstrate
 * 6502 (8-bit ADC) vs ARM1176 (32-bit ADD + conditional MOVGT) in nes_ppu_asm.S.
 */
typedef struct {
    int32_t pos_y;       /* Vertical position in 24.8 fixed point (pixel = pos_y >> 8) */
    int32_t vel_y;       /* Vertical velocity in 24.8 fixed point */
    int32_t grav_hold;   /* Active rising gravity while A held (e.g. 0x20, 0x1E, 0x28) */
    int32_t grav_fall;   /* Falling / released-A gravity (e.g. 0x70, 0x60, 0x90) */
    int32_t jump_latch;  /* 1 once A is released in mid-air (prevents A-repress cheat) */
} nes_player_phys_t;

/* Initializes the PPU state with default Mario-style sky/ground palettes. */
void nes_ppu_init(nes_ppu_t *ppu);

/* Renders the full 256x240 frame into a caller-provided RGB565 buffer. */
void nes_ppu_render_frame(const nes_ppu_t *ppu, uint16_t *out_rgb565);

/*
 * Interactive 60 Hz test entry point called from the bm monitor ("nesppu").
 * Displays:
 *   1. Live 256x240 NativePPU scene with playable Small Mario (move/jump/scroll).
 *   2. All 512 original CHR-ROM tiles (BG 0..255 and Sprites 256..511) for
 *      direct visual verification against the original ROM.
 */
void nes_ppu_demo(framebuffer_t *fb);

/* --- Functions implemented in ARM1176 (ARMv6) assembly (nes_ppu_asm.S) --- */

/*
 * Draws one 8x8 background tile (64 bytes of 0..3 indices) into an RGB565
 * destination buffer with row stride `dst_stride_bytes`.
 */
void nes_asm_draw_bg_tile_8x8(uint16_t *dst, uint32_t dst_stride_bytes,
                              const uint8_t *tile_px, const uint16_t *pal4);

/*
 * Draws `count` pixels (1..8) from a single 8-pixel tile row into `dst`
 * (used for fine horizontal scrolling when scroll_x % 8 != 0).
 */
void nes_asm_draw_bg_span(uint16_t *dst, const uint8_t *tile_row,
                          const uint16_t *pal4, uint32_t count);

/*
 * Variable-height jump physics in 24.8 fixed point:
 *   - Holding jump while rising (vel_y < 0) uses low gravity (+0x16).
 *   - Releasing jump or falling uses normal gravity (+0x38), clamped at 0x0480.
 */
void nes_asm_player_apply_gravity(nes_player_phys_t *p, int jump_held);

/*
 * Updates horizontal velocity and position in 24.8 fixed point:
 *   dir = -1 (left), 0 (coast/friction), +1 (right).
 *   flags: bit 0 = run_held (max 0x0290 vs 0x0190), bit 1 = on_ground (friction only on ground).
 */
void nes_asm_player_move_x(int32_t *pos_x, int32_t *vel_x, int32_t dir, int flags);

/*
 * Fast 2D AABB overlap check written in ARMv6 ASM with variable (max_dx, max_dy)
 * thresholds. Returns 1 if |ax - bx| < max_dx && |ay - by| < max_dy, 0 otherwise.
 */
int nes_asm_aabb_overlap(int32_t ax, int32_t ay, int32_t bx, int32_t by,
                         int32_t max_dx, int32_t max_dy);

/* Exact top-left bounding box overlap built on top of nes_asm_aabb_overlap */
static inline int nes_aabb_hit(int32_t x1, int32_t y1, int32_t w1, int32_t h1,
                               int32_t x2, int32_t y2, int32_t w2, int32_t h2)
{
    return nes_asm_aabb_overlap(x1 * 2 + w1, y1 * 2 + h1,
                                x2 * 2 + w2, y2 * 2 + h2,
                                w1 + w2, h1 + h2);
}

/*
 * Hides all OAM sprites by setting oam[i].y = 0xF8 using post-indexed STRB.
 */
void nes_asm_clear_oam(nes_oam_entry_t *oam, uint32_t count);

#endif /* NES_PPU_H */
