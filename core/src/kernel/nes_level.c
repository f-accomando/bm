/*
 * nes_level.c - Authentic SMB1 Area & Metatile Decoder
 *
 * Didactic note:
 *   All CHR tile indices below come directly from prg.bin's MetatileGraphics
 *   table ($8B80-$8C7C) that we inspected earlier.
 */

#include "nes_level.h"
#include <string.h>

/* Metatile visual + collision definitions (column-major: tl, bl, tr, br) */
static const nes_metatile_def_t s_metatiles[MT_COUNT] = {
    [MT_EMPTY]          = { 0x24, 0x24, 0x24, 0x24, 0, 0 },
    [MT_GROUND]         = { 0xB4, 0xB6, 0xB5, 0xB7, 1, 1 },
    [MT_BRICK]          = { 0x45, 0x47, 0x45, 0x47, 1, 1 },
    [MT_QBLOCK_COIN]    = { 0x53, 0x55, 0x54, 0x56, 3, 1 },
    [MT_QBLOCK_MUSH]    = { 0x53, 0x55, 0x54, 0x56, 3, 1 },
    [MT_QBLOCK_USED]    = { 0x57, 0x59, 0x58, 0x5A, 1, 1 },
    [MT_SOLID_BLOCK]    = { 0xAB, 0xAC, 0xAD, 0xAE, 1, 1 },
    [MT_PIPE_TOP_L]     = { 0x60, 0x64, 0x61, 0x65, 0, 1 },
    [MT_PIPE_TOP_R]     = { 0x62, 0x66, 0x63, 0x67, 0, 1 },
    [MT_PIPE_SHAFT_L]   = { 0x68, 0x68, 0x69, 0x69, 0, 1 },
    [MT_PIPE_SHAFT_R]   = { 0x69, 0x69, 0x6A, 0x6A, 0, 1 },
    [MT_FLAGPOLE_TOP]   = { 0x24, 0x2F, 0x24, 0x3D, 0, 0 },
    [MT_FLAGPOLE_SHAFT] = { 0xA2, 0xA2, 0xA3, 0xA3, 0, 0 },
    [MT_CASTLE_BRICK]   = { 0x47, 0x47, 0x47, 0x47, 1, 0 },
    [MT_CASTLE_TOP]     = { 0x9D, 0x47, 0x9E, 0x47, 1, 0 },
    [MT_CASTLE_DOOR]    = { 0x9B, 0x27, 0x9C, 0x27, 1, 0 },
    [MT_CLOUD_TL]       = { 0x24, 0x24, 0x24, 0x35, 2, 0 },
    [MT_CLOUD_TM]       = { 0x36, 0x25, 0x37, 0x25, 2, 0 },
    [MT_CLOUD_TR]       = { 0x24, 0x38, 0x24, 0x24, 2, 0 },
    [MT_CLOUD_BL]       = { 0x24, 0x24, 0x39, 0x24, 2, 0 },
    [MT_CLOUD_BM]       = { 0x3A, 0x24, 0x3B, 0x24, 2, 0 },
    [MT_CLOUD_BR]       = { 0x3C, 0x24, 0x24, 0x24, 2, 0 },
    [MT_BUSH_L]         = { 0x24, 0x24, 0x24, 0x35, 0, 0 },
    [MT_BUSH_M]         = { 0x36, 0x25, 0x37, 0x25, 0, 0 },
    [MT_BUSH_R]         = { 0x24, 0x38, 0x24, 0x24, 0, 0 },
    [MT_BRIDGE]         = { 0x45, 0x47, 0x45, 0x47, 1, 1 },
    [MT_AXE]            = { 0x53, 0x55, 0x54, 0x56, 3, 0 },
};

static inline void set_mt(nes_level_t *lvl, int col, int row, uint8_t mt)
{
    if (col >= 0 && col < NES_LEVEL_MAX_COLS && row >= 0 && row < NES_LEVEL_ROWS) {
        lvl->grid[row][col] = mt;
    }
}

static void draw_pipe(nes_level_t *lvl, int col, int top_row, int height)
{
    set_mt(lvl, col,     top_row, MT_PIPE_TOP_L);
    set_mt(lvl, col + 1, top_row, MT_PIPE_TOP_R);
    for (int r = 1; r < height; r++) {
        set_mt(lvl, col,     top_row + r, MT_PIPE_SHAFT_L);
        set_mt(lvl, col + 1, top_row + r, MT_PIPE_SHAFT_R);
    }
}

static void draw_castle(nes_level_t *lvl, int col)
{
    /* Classic 5-wide SMB1 end-of-level castle */
    for (int dx = 0; dx < 5; dx++) {
        set_mt(lvl, col + dx, 10, (dx == 2) ? MT_CASTLE_DOOR : MT_CASTLE_BRICK);
        set_mt(lvl, col + dx, 9,  (dx == 2) ? MT_CASTLE_DOOR : MT_CASTLE_BRICK);
        set_mt(lvl, col + dx, 8,  MT_CASTLE_TOP);
    }
    for (int dx = 1; dx <= 3; dx++) {
        set_mt(lvl, col + dx, 7, MT_CASTLE_BRICK);
        set_mt(lvl, col + dx, 6, MT_CASTLE_TOP);
    }
}

void nes_level_decode_area(nes_level_t *lvl, const uint8_t *area_data,
                           nes_area_type_t area_type)
{
    memset(lvl, 0, sizeof(*lvl));
    lvl->area_type = (uint8_t)area_type;

    /* Fill default ground (rows 11..12) across all columns first */
    for (int c = 0; c < NES_LEVEL_MAX_COLS; c++) {
        lvl->grid[11][c] = MT_GROUND;
        lvl->grid[12][c] = MT_GROUND;
        if (area_type == AREA_UNDERGROUND || area_type == AREA_CASTLE) {
            lvl->grid[0][c] = (area_type == AREA_CASTLE) ? MT_SOLID_BLOCK : MT_BRICK;
        }
    }

    /* Repeating cloud & bush scenery for overworld/underwater */
    if (area_type == AREA_OVERWORLD || area_type == AREA_UNDERWATER) {
        for (int base = 0; base < NES_LEVEL_MAX_COLS - 16; base += 48) {
            set_mt(lvl, base + 8,  2, MT_CLOUD_TL);
            set_mt(lvl, base + 9,  2, MT_CLOUD_TM);
            set_mt(lvl, base + 10, 2, MT_CLOUD_TR);
            set_mt(lvl, base + 8,  3, MT_CLOUD_BL);
            set_mt(lvl, base + 9,  3, MT_CLOUD_BM);
            set_mt(lvl, base + 10, 3, MT_CLOUD_BR);
            set_mt(lvl, base + 11, 10, MT_BUSH_L);
            set_mt(lvl, base + 12, 10, MT_BUSH_M);
            set_mt(lvl, base + 13, 10, MT_BUSH_M);
            set_mt(lvl, base + 14, 10, MT_BUSH_M);
            set_mt(lvl, base + 15, 10, MT_BUSH_R);
        }
    }

    /* Skip 2-byte area header; decode 2-byte objects until 0xFD */
    int page = 0;
    int max_col = 32;
    const uint8_t *p = area_data + 2;

    while (*p != 0xFD) {
        uint8_t b0 = *p++;
        uint8_t b1 = *p++;

        int x_in_page = (b0 >> 4) & 0x0F;
        int y = b0 & 0x0F;
        if (b1 & 0x80) page++;
        uint8_t obj = b1 & 0x7F;

        int col = page * 16 + x_in_page;
        if (col + 8 > max_col) max_col = col + 8;

        if (y < 12) {
            /* Standard row-positioned object */
            if (obj == 0x00) {
                set_mt(lvl, col, y, MT_QBLOCK_COIN);
            } else if (obj == 0x01 || obj == 0x02 || obj == 0x03) {
                set_mt(lvl, col, y, (obj == 0x01) ? MT_QBLOCK_MUSH : MT_EMPTY);
                if (obj == 0x02) set_mt(lvl, col, y, MT_BRICK);
            } else if (obj >= 0x04 && obj <= 0x07) {
                set_mt(lvl, col, y, MT_BRICK);
            } else if ((obj & 0xF0) == 0x20) {
                /* Horizontal row of bricks */
                int len = (obj & 0x0F) + 1;
                for (int i = 0; i < len; i++) set_mt(lvl, col + i, y, MT_BRICK);
            } else if ((obj & 0xF0) == 0x30) {
                /* Horizontal row of solid blocks */
                int len = (obj & 0x0F) + 1;
                for (int i = 0; i < len; i++) set_mt(lvl, col + i, y, MT_SOLID_BLOCK);
            } else if ((obj & 0xF0) == 0x60) {
                /* Vertical column of solid blocks down to ground (row 10) */
                int h = (obj & 0x0F) + 1;
                for (int i = 0; i < h; i++) set_mt(lvl, col, y + i, MT_SOLID_BLOCK);
            } else if ((obj & 0xF0) == 0x70) {
                /* Green pipe */
                int h = (obj & 0x0F) + 1;
                draw_pipe(lvl, col, y, h);
            }
        } else if (y == 12) {
            /* y == 12: special terrain modifiers (pits/holes, ground changes) */
            if ((obj & 0xF0) == 0x00 || (obj & 0xF0) == 0x60) {
                int len = (obj & 0x0F) + 1;
                for (int i = 0; i < len; i++) {
                    set_mt(lvl, col + i, 11, MT_EMPTY);
                    set_mt(lvl, col + i, 12, MT_EMPTY);
                }
            }
        } else if (y == 13) {
            /* y == 13: flagpole (0x41) or jump-to-page (bit 6 == 0) */
            if (obj == 0x41) {
                set_mt(lvl, col, 1, MT_FLAGPOLE_TOP);
                for (int r = 2; r <= 9; r++) set_mt(lvl, col, r, MT_FLAGPOLE_SHAFT);
                set_mt(lvl, col, 10, MT_SOLID_BLOCK);
            } else if ((obj & 0x40) == 0) {
                page = obj & 0x1F;
            }
        } else if (y == 15) {
            /* y == 15: staircase ($30..$3F) or castle ($26) */
            if ((obj & 0xF0) == 0x30) {
                int h = (obj & 0x0F) + 1;
                for (int step = 0; step < h; step++) {
                    for (int r = 10 - step; r <= 10; r++) {
                        set_mt(lvl, col + step, r, MT_SOLID_BLOCK);
                    }
                }
            } else if ((obj & 0xF0) == 0x20) {
                draw_castle(lvl, col);
            }
        }
    }

    if (max_col > NES_LEVEL_MAX_COLS) max_col = NES_LEVEL_MAX_COLS;
    lvl->width_cols = max_col;

    /* Ensure Castle stages have a Bowser bridge + lava pit + Axe at col 26..35 */
    if (area_type == AREA_CASTLE) {
        for (int c = 26; c <= 34; c++) {
            set_mt(lvl, c, 10, MT_BRIDGE);
            set_mt(lvl, c, 11, MT_EMPTY);
            set_mt(lvl, c, 12, MT_EMPTY);
        }
        set_mt(lvl, 35, 9, MT_AXE);
    }
}

void nes_level_stream_col(const nes_level_t *lvl, nes_ppu_t *ppu, int col)
{
    if (col < 0 || col >= NES_LEVEL_MAX_COLS) return;

    int nt = (col >> 4) & 1;       /* Nametable 0 or 1 (16 metatile cols each) */
    int tx = (col & 15) * 2;       /* Tile X inside nametable (0..30, even) */

    for (int row = 0; row < NES_LEVEL_ROWS; row++) {
        uint8_t mt_id = lvl->grid[row][col];
        if (mt_id >= MT_COUNT) mt_id = MT_EMPTY;
        const nes_metatile_def_t *m = &s_metatiles[mt_id];

        int ty = 4 + row * 2;      /* Rows 0..3 reserved for status bar */
        ppu->nametable[nt][ty * NES_TILE_COLS + tx]         = m->tl;
        ppu->nametable[nt][(ty + 1) * NES_TILE_COLS + tx]   = m->bl;
        ppu->nametable[nt][ty * NES_TILE_COLS + tx + 1]     = m->tr;
        ppu->nametable[nt][(ty + 1) * NES_TILE_COLS + tx+1] = m->br;

        /* Update 2-bit quadrant in NES attribute table */
        int attr_idx = (ty >> 2) * 8 + (tx >> 2);
        int shift = ((ty & 2) << 1) | (tx & 2);
        uint8_t mask = (uint8_t)(0x03u << shift);
        ppu->attr[nt][attr_idx] = (uint8_t)((ppu->attr[nt][attr_idx] & ~mask) |
                                            ((m->pal & 0x03u) << shift));
    }
}

int nes_level_is_solid(const nes_level_t *lvl, int col, int row)
{
    if (col < 0 || col >= lvl->width_cols) return 1;
    if (row < 0) return 0;
    if (row >= NES_LEVEL_ROWS) return 0;
    uint8_t mt = lvl->grid[row][col];
    return (mt < MT_COUNT) ? s_metatiles[mt].solid : 0;
}

void nes_level_set_tile(nes_level_t *lvl, int col, int row, uint8_t mt)
{
    if (col >= 0 && col < lvl->width_cols && row >= 0 && row < NES_LEVEL_ROWS) {
        lvl->grid[row][col] = mt;
    }
}
