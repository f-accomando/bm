/*
 * nes_level.h - SMB1 Metatile & Area Decoder for Native ARM Bare-Metal
 *
 * Didactic note:
 *   SMB1's playfield below the 32-pixel status bar is 13 metatile rows tall
 *   (13 * 16 = 208 pixels, rows 0..12). Each metatile is a 16x16 block made of
 *   four 8x8 CHR tiles and one 2-bit background palette index (0..3).
 *
 *   Instead of scrolling a huge static nametable, we decode the ~100-byte
 *   compressed area data into `grid[NES_LEVEL_ROWS][NES_LEVEL_MAX_COLS]` and
 *   stream 1 column at a time into NativePPU's 2-screen nametable ring!
 */

#ifndef NES_LEVEL_H
#define NES_LEVEL_H

#include <stdint.h>
#include "nes_ppu.h"

#define NES_LEVEL_ROWS     13
#define NES_LEVEL_MAX_COLS 224  /* 14 pages * 16 metatiles = 3584 pixels */

/* Logical metatile IDs used by our level grid & collision system */
typedef enum {
    MT_EMPTY = 0,       /* Sky / passable */
    MT_GROUND,          /* Solid ground ($B4 B6 B5 B7) */
    MT_BRICK,           /* Breakable brick ($45 47 45 47) */
    MT_QBLOCK_COIN,     /* ? block with coin ($C6 C8 C7 C9) */
    MT_QBLOCK_MUSH,     /* ? block with mushroom/flower */
    MT_QBLOCK_USED,     /* Used ? block ($CA CC CB CD) */
    MT_SOLID_BLOCK,     /* Staircase / hard block ($AB AC AD AE) */
    MT_PIPE_TOP_L,      /* Pipe top-left ($86 8A) */
    MT_PIPE_TOP_R,      /* Pipe top-right ($87 8B) */
    MT_PIPE_SHAFT_L,    /* Pipe body-left ($88 8C) */
    MT_PIPE_SHAFT_R,    /* Pipe body-right ($88 8C) */
    MT_FLAGPOLE_TOP,    /* Flagpole finial */
    MT_FLAGPOLE_SHAFT,  /* Flagpole pole */
    MT_CASTLE_BRICK,    /* Castle wall */
    MT_CASTLE_TOP,      /* Castle battlement */
    MT_CASTLE_DOOR,     /* Castle door */
    MT_CLOUD_TL,        /* Scenery: cloud top-left (non-solid) */
    MT_CLOUD_TM,        /* Scenery: cloud top-mid */
    MT_CLOUD_TR,        /* Scenery: cloud top-right */
    MT_CLOUD_BL,        /* Scenery: cloud bottom-left */
    MT_CLOUD_BM,        /* Scenery: cloud bottom-mid */
    MT_CLOUD_BR,        /* Scenery: cloud bottom-right */
    MT_BUSH_L,          /* Scenery: bush left */
    MT_BUSH_M,          /* Scenery: bush mid */
    MT_BUSH_R,          /* Scenery: bush right */
    MT_BRIDGE,          /* Castle bridge */
    MT_AXE,             /* Castle axe */
    MT_COUNT
} nes_metatile_id_t;

typedef struct {
    uint8_t tl, bl, tr, br; /* Column-major 8x8 CHR tile IDs (in BG table) */
    uint8_t pal;            /* Background palette index (0..3) */
    uint8_t solid;          /* 1 = blocks Mario/enemies, 0 = passable */
} nes_metatile_def_t;

typedef enum {
    AREA_OVERWORLD = 0,
    AREA_UNDERGROUND,
    AREA_UNDERWATER,
    AREA_CASTLE
} nes_area_type_t;

typedef struct {
    uint8_t grid[NES_LEVEL_ROWS][NES_LEVEL_MAX_COLS];
    int     width_cols;     /* Total decoded width in 16px metatile columns */
    uint8_t area_type;      /* nes_area_type_t */
} nes_level_t;

/* Decodes a compressed SMB1 area buffer (terminated by 0xFD) into `lvl`. */
void nes_level_decode_area(nes_level_t *lvl, const uint8_t *area_data,
                           nes_area_type_t area_type);

/* Streams 1 metatile column `col` (16 px wide) into NativePPU nametable+attr. */
void nes_level_stream_col(const nes_level_t *lvl, nes_ppu_t *ppu, int col);

/* Returns 1 if metatile at (col, row) is solid for collision. */
int nes_level_is_solid(const nes_level_t *lvl, int col, int row);

/* Updates a single metatile in `lvl` (e.g., ?-block -> used, brick -> empty). */
void nes_level_set_tile(nes_level_t *lvl, int col, int row, uint8_t mt);

#endif /* NES_LEVEL_H */
