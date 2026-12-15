/*
 * nes_level.h - Authentic SMB1 Metatile & AreaParser Decoder (Native ARM)
 *
 * Didactic note:
 *   SMB1's playfield below the 32-pixel status bar is 13 metatile rows tall
 *   (rows 0..12 = 208 pixels). Each metatile is an 8-bit SMB1 ID (0x00..0xFF):
 *     - Bits 7..6: Background palette index (0..3)
 *     - Bits 5..0: Index into smb_metatile_gfx[pal][idx] (4 CHR 8x8 tiles)
 *
 *   We store the exact 8-bit metatile ID in `grid[row][col]` for 1:1 visual
 *   fidelity with super_mario_bros.nes, and a parallel `meta[row][col]` tag
 *   for interactive gameplay behavior (?-block contents, coins, enterable
 *   pipes, flagpole, castle axe, etc.).
 */

#ifndef NES_LEVEL_H
#define NES_LEVEL_H

#include <stdint.h>
#include "nes_ppu.h"

#define NES_LEVEL_ROWS     13
#define NES_LEVEL_MAX_COLS 512  /* Up to 32 pages * 16 metatiles (8-1=388, 8-4=317) */

/* Authentic SMB1 8-bit Metatile IDs (matching MetatileGraphics $8B10..$8CA4) */
#define MT_SMB_EMPTY          0x00  /* Sky / passable (pal 0) */
#define MT_SMB_BLACK          0x01  /* Black blank (pal 0) */
#define MT_SMB_BUSH_L         0x02  /* Bush left (pal 0) */
#define MT_SMB_BUSH_M         0x03  /* Bush mid (pal 0) */
#define MT_SMB_BUSH_R         0x04  /* Bush right (pal 0) */
#define MT_SMB_HILL_L         0x05  /* Hill left slope (pal 0) */
#define MT_SMB_HILL_FILL_L    0x06  /* Hill fill / inner (pal 0) */
#define MT_SMB_HILL_TOP       0x07  /* Hill peak (pal 0) */
#define MT_SMB_HILL_R         0x08  /* Hill right slope (pal 0) */
#define MT_SMB_HILL_FILL_R    0x09  /* Hill fill dot (pal 0) */
#define MT_SMB_HILL_SOLID     0x0A  /* Hill solid green (pal 0) */
#define MT_SMB_BRIDGE_ROPE    0x0B  /* Bridge guardrail/rope (pal 0) */
#define MT_SMB_TREE_L         0x0D  /* Tree platform left (pal 0) */
#define MT_SMB_TREE_TOP       0x0E  /* Tree platform cap (pal 0) */
#define MT_SMB_TREE_M         0x0F  /* Tree platform mid/right (pal 0) */
#define MT_SMB_PIPE_TOP_L     0x10  /* Vertical pipe top-left (pal 0) */
#define MT_SMB_PIPE_TOP_R     0x11  /* Vertical pipe top-right (pal 0) */
#define MT_SMB_PIPE_SHAFT_L   0x14  /* Vertical pipe shaft-left (pal 0) */
#define MT_SMB_PIPE_SHAFT_R   0x15  /* Vertical pipe shaft-right (pal 0) */
#define MT_SMB_MUSH_L         0x16  /* Mushroom platform L (pal 0) */
#define MT_SMB_MUSH_M         0x17  /* Mushroom platform M (pal 0) */
#define MT_SMB_MUSH_R         0x18  /* Mushroom platform R (pal 0) */
#define MT_SMB_CANNON_TOP     0x19  /* Bullet Bill cannon top (pal 0) */
#define MT_SMB_CANNON_MID     0x1A  /* Bullet Bill cannon mid (pal 0) */
#define MT_SMB_CANNON_BASE    0x1B  /* Bullet Bill cannon base (pal 0) */
#define MT_SMB_SIDE_PIPE_L    0x1C  /* Sideways / L-pipe mouth L (pal 0) */
#define MT_SMB_SIDE_PIPE_R    0x1D
#define MT_SMB_LPIPE_TOP_L    0x1E  /* Sideways L-pipe body L (pal 0) */
#define MT_SMB_LPIPE_TOP_R    0x1F  /* Reverse-L pipe corner (pal 0) */
#define MT_SMB_LPIPE_BOT_L    0x20  /* Reverse-L pipe lower mouth (pal 0) */
#define MT_SMB_LPIPE_BOT_R    0x21
#define MT_SMB_FLAGPOLE_TOP   0x24  /* Flagpole finial (pal 0) */
#define MT_SMB_FLAGPOLE_SHAFT 0x25  /* Flagpole shaft (pal 0) */
#define MT_SMB_ROPE           0x40  /* Lift vertical rope (pal 1) */
#define MT_SMB_BALANCE_ROPE   0x41  /* Balance pulley rope (pal 1) */
#define MT_SMB_BARK_TOP       0x4F  /* Tree wide trunk top (pal 1) */
#define MT_SMB_BARK           0x50  /* Tree wide trunk body (pal 1) */
#define MT_SMB_SPRING_T       0x64  /* Jumpspring top (pal 1) */
#define MT_SMB_SPRING_B       0x65  /* Jumpspring bottom (pal 1) */
#define MT_SMB_CLOUD_BLOCK    0x88  /* Solid cloud platform (pal 2) */
#define MT_SMB_TREE_TRUNK     0x4E  /* Tree / mushroom stem (pal 1) */
#define MT_SMB_CASTLE_TOP     0x45  /* Castle battlement (pal 1) */
#define MT_SMB_CASTLE_WIN_L   0x46  /* Castle window L (pal 1) */
#define MT_SMB_CASTLE_BRICK   0x47  /* Castle solid brick (pal 1) */
#define MT_SMB_CASTLE_WIN_R   0x48  /* Castle window R (pal 1) */
#define MT_SMB_CASTLE_DOOR_T  0x4A  /* Castle door arch (pal 1) */
#define MT_SMB_CASTLE_DOOR_B  0x4B  /* Castle door black (pal 1) */
#define MT_SMB_CORAL          0x4D  /* Underwater coral (pal 1) */
#define MT_SMB_BRICK          0x51  /* Breakable / bumpable brick (pal 1) */
#define MT_SMB_UG_BRICK       0x52  /* Underground/castle solid brick (pal 1) */
#define MT_SMB_GROUND         0x54  /* Ground block (pal 1) */
#define MT_SMB_SOLID_BLOCK    0x61  /* Staircase / hard block (pal 1) */
#define MT_SMB_BRIDGE         0x62  /* Castle / rope bridge (pal 1) */
#define MT_SMB_CHAIN          0x63  /* Castle axe chain (pal 1) */
#define MT_SMB_UG_FLOOR       0x69  /* Underwater floor (pal 1) */
#define MT_SMB_CLOUD_TL       0x80  /* Cloud top-left (pal 2) */
#define MT_SMB_CLOUD_TM       0x81  /* Cloud top-mid (pal 2) */
#define MT_SMB_CLOUD_TR       0x82  /* Cloud top-right (pal 2) */
#define MT_SMB_CLOUD_BL       0x83  /* Cloud bottom-left (pal 2) */
#define MT_SMB_CLOUD_BM       0x84  /* Cloud bottom-mid (pal 2) */
#define MT_SMB_CLOUD_BR       0x85  /* Cloud bottom-right (pal 2) */
#define MT_SMB_WATER_TOP      0x86  /* Water surface waves (pal 2) */
#define MT_SMB_WATER_BODY     0x87  /* Water body (pal 2) */
#define MT_SMB_QBLOCK         0xC0  /* ? block (pal 3) */
#define MT_SMB_COIN           0xC2  /* Collectible coin (pal 3) */
#define MT_SMB_UW_COIN        0xC3  /* Underwater coin (pal 3) */
#define MT_SMB_USED_BLOCK     0xC4  /* Used ?/brick block (pal 3) */
#define MT_SMB_AXE            0xC5  /* Castle axe (pal 3) */

/* Interactive gameplay tags stored in lvl->meta[row][col] */
typedef enum {
    META_NONE = 0,
    META_QBLOCK_COIN,
    META_QBLOCK_MUSH,
    META_HIDDEN_COIN,
    META_HIDDEN_1UP,
    META_BRICK,
    META_BRICK_MUSH,
    META_BRICK_STAR,
    META_BRICK_10COIN,
    META_BRICK_1UP,
    META_BRICK_VINE,
    META_COIN,
    META_FLAGPOLE,
    META_AXE,
    META_PIPE_ENTER,
    META_BRIDGE,
    META_SPRING
} nes_meta_tag_t;

typedef enum {
    AREA_UNDERWATER = 0,
    AREA_OVERWORLD  = 1,
    AREA_UNDERGROUND = 2,
    AREA_CASTLE     = 3
} nes_area_type_t;

typedef struct {
    uint8_t grid[NES_LEVEL_ROWS][NES_LEVEL_MAX_COLS];
    uint8_t meta[NES_LEVEL_ROWS][NES_LEVEL_MAX_COLS];
    uint8_t multi_coin_left[NES_LEVEL_MAX_COLS]; /* Per-column remaining hits on 10-coin bricks */
    int     width_cols;     /* Total decoded width in 16px metatile columns */
    uint8_t area_type;      /* nes_area_type_t (0=Water,1=Over,2=UG,3=Castle) */
    uint8_t bg_color;       /* Header bits 0..2 (0..3=ForeScenery, 4..7=BG color) */
    uint8_t fg_scenery;     /* 0=None, 1=Water, 2=Castle Wall, 3=Bridge Water/Lava */
    uint8_t entrance_mode;  /* Header bits 5..3 */
    uint8_t area_style;     /* Header bits 7..6 of byte 1 (0=tree,1=mush,2=cannon,3=cloud) */
    uint8_t timer_setting;  /* Header bits 7..6 of byte 0 (0=0,1=400,2=300,3=200) */
    int     start_row;      /* Initial player Y row from header */
    int     axe_col;        /* Column of castle axe (-1 if none) */
    int     flag_col;       /* Column of flagpole (-1 if none) */
    int     warp_col;       /* Column of Warp Zone scroll-stop (-1 if none) */
    int     scroll_stop_cols[4];
    int     num_scroll_stops;
    uint16_t cannon_col[16];
    uint8_t  cannon_row[16];
    int      num_cannons;
    uint16_t pipe_col[16];
    uint8_t  pipe_row[16];
    int      num_pipes;
    uint16_t frenzy_cols[12];
    uint8_t  frenzy_types[12]; /* 0x48=Cheep frenzy, 0x49=Bullet frenzy, 0x4A=Stop */
    int      num_frenzy;
    uint16_t loop_cols[12];    /* y==13 0x4B Castle Maze Loop checkpoint columns */
    int      num_loops;
} nes_level_t;

/* Decodes a compressed SMB1 area buffer (terminated by 0xFD) into `lvl`. */
void nes_level_decode_area(nes_level_t *lvl, const uint8_t *area_data,
                           nes_area_type_t area_type);

/* Streams 1 metatile column `col` (16 px wide) into NativePPU nametable+attr. */
void nes_level_stream_col(const nes_level_t *lvl, nes_ppu_t *ppu, int col);

/* Returns 1 if metatile at (col, row) is solid for collision. */
int nes_level_is_solid(const nes_level_t *lvl, int col, int row);

/* Returns 1 if (col, row) can be bumped from below (solid OR hidden 1-UP/coin block). */
int nes_level_is_bumpable(const nes_level_t *lvl, int col, int row);

/* Updates a single metatile and its interactive tag in `lvl`. */
void nes_level_set_tile(nes_level_t *lvl, int col, int row, uint8_t mt, uint8_t meta);

#endif /* NES_LEVEL_H */
