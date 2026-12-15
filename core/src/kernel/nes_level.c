/*
 * nes_level.c - Authentic 1:1 SMB1 AreaParser & Metatile Decoder
 *
 * Didactic note (6502 AreaParser vs ARM32 C):
 *   On the NES, SMB1 decodes one 16-pixel column on the fly during horizontal
 *   scrolling because the 6502 only has 2 KB of RAM. On the Pi Zero W, we have
 *   512 MB of RAM, so we decode the entire area (up to 256 columns = ~6.5 KB)
 *   into `lvl->grid[13][256]` once at stage load using the exact ROM rules:
 *     1. 2-byte Area Header: timer, player entrance, bg color, area style,
 *        background scenery (clouds/hills/bushes/trees/fences), and terrain.
 *     2. Terrain & BackScenery pass across columns (including y == 14 updates).
 *     3. 2-byte compressed objects (y < 12, y == 12, y == 13, y == 15) until 0xFD.
 */

#include "nes_level.h"
#include "nes_smb_data.h"
#include <string.h>

static inline void put_mt(nes_level_t *lvl, int col, int row, uint8_t mt, uint8_t meta)
{
    if (col >= 0 && col < NES_LEVEL_MAX_COLS && row >= 0 && row < NES_LEVEL_ROWS) {
        lvl->grid[row][col] = mt;
        lvl->meta[row][col] = meta;
    }
}

/*
 * Applies SMB1's 16-entry TerrainRenderList ($93DE) to a single column `col`.
 *   ceiling_mask: bits 0..7 map to rows 0..7
 *   floor_mask:   bits 0..4 map to rows 8..12 (e.g. 0x18 = rows 11 & 12)
 */
static void apply_terrain_col(nes_level_t *lvl, int col, uint8_t terrain_ctrl,
                              nes_area_type_t area_type)
{
    uint8_t ceil_mask  = smb_terrain_list[terrain_ctrl & 0x0F][0];
    uint8_t floor_mask = smb_terrain_list[terrain_ctrl & 0x0F][1];
    uint8_t ceil_mt  = (area_type == AREA_OVERWORLD) ? MT_SMB_GROUND :
                       (area_type == AREA_UNDERWATER) ? MT_SMB_UG_FLOOR : MT_SMB_UG_BRICK;
    uint8_t floor_mt = (area_type == AREA_UNDERWATER) ? MT_SMB_UG_FLOOR :
                       (area_type == AREA_CASTLE)     ? MT_SMB_UG_BRICK : MT_SMB_GROUND;

    for (int r = 0; r < 8; r++) {
        if (ceil_mask & (1u << r)) {
            put_mt(lvl, col, r, ceil_mt, META_NONE);
        }
    }
    for (int b = 0; b < 5; b++) {
        if (floor_mask & (1u << b)) {
            put_mt(lvl, col, 8 + b, floor_mt, META_NONE);
        }
    }
}

/*
 * Applies SMB1's exact 6502 DrawBackScenery / DrawForeScenery ($9410-$946B):
 *   - BackSceneryData ($92FA) holds 144 bytes indexed by BackSceneryHOffsets ($92F7)
 *     + (col % 48). High nibble = starting row (0..10); low nibble - 1 = 3-row strip
 *     in BackSceneryMetatiles ($938A), stopping before ground row 11 (CPY #$0B).
 *   - ForeSceneryData ($93B1) overlays non-zero rows for water/castle wall/lava-water.
 */
static void apply_scenery_col(nes_level_t *lvl, int col, uint8_t scenery_style, uint8_t fg_style)
{
    if (scenery_style >= 1 && scenery_style <= 3) {
        uint8_t code = smb_back_scenery_raw[(smb_back_scenery_ofs[scenery_style - 1] + (col % 48)) % 144];
        if (code != 0) {
            int row = (code >> 4) & 0x0F;
            int strip = (code & 0x0F) - 1;
            if (strip >= 0 && strip < 12) {
                for (int k = 0; k < 3 && (row + k) < 11; k++) {
                    uint8_t mt = smb_back_scenery_mt[strip * 3 + k];
                    if (mt != 0) put_mt(lvl, col, row + k, mt, META_NONE);
                }
            }
        }
    }
    if (fg_style >= 1 && fg_style <= 3) {
        for (int r = 0; r < NES_LEVEL_ROWS; r++) {
            uint8_t mt = smb_fore_scenery[fg_style - 1][r];
            if (mt != 0) put_mt(lvl, col, r, mt, META_NONE);
        }
    }
}

static void draw_pipe(nes_level_t *lvl, int col, int top_row, int height, uint8_t enterable)
{
    uint8_t tag = enterable ? META_PIPE_ENTER : META_NONE;
    put_mt(lvl, col,     top_row, MT_SMB_PIPE_TOP_L, tag);
    put_mt(lvl, col + 1, top_row, MT_SMB_PIPE_TOP_R, tag);
    for (int r = 1; r < height && (top_row + r) < NES_LEVEL_ROWS; r++) {
        put_mt(lvl, col,     top_row + r, MT_SMB_PIPE_SHAFT_L, META_NONE);
        put_mt(lvl, col + 1, top_row + r, MT_SMB_PIPE_SHAFT_R, META_NONE);
    }
    if (lvl->num_pipes < 16) {
        lvl->pipe_col[lvl->num_pipes] = (uint16_t)col;
        lvl->pipe_row[lvl->num_pipes] = (uint8_t)top_row;
        lvl->num_pipes++;
    }
}

static void draw_reverse_l_pipe_at(nes_level_t *lvl, int col, int top_row)
{
    /* Authentic 4-col Reverse-L pipe ($989F..$98DA) leading into 1-2 / 2-2 or out at end of underground */
    if (top_row < 1) top_row = 1;
    if (top_row > 10) top_row = 10;
    for (int r = 0; r < top_row; r++) {
        put_mt(lvl, col + 2, r, MT_SMB_PIPE_SHAFT_L, META_NONE);
        put_mt(lvl, col + 3, r, MT_SMB_PIPE_SHAFT_R, META_NONE);
    }
    put_mt(lvl, col,     top_row,     MT_SMB_SIDE_PIPE_L, META_PIPE_ENTER);
    put_mt(lvl, col + 1, top_row,     MT_SMB_SIDE_PIPE_R, META_NONE);
    put_mt(lvl, col + 2, top_row,     MT_SMB_LPIPE_TOP_L, META_NONE);
    put_mt(lvl, col + 3, top_row,     MT_SMB_PIPE_SHAFT_R, META_NONE);
    put_mt(lvl, col,     top_row + 1, MT_SMB_LPIPE_TOP_R, META_PIPE_ENTER);
    put_mt(lvl, col + 1, top_row + 1, MT_SMB_LPIPE_BOT_L, META_NONE);
    put_mt(lvl, col + 2, top_row + 1, MT_SMB_LPIPE_BOT_R, META_NONE);
    put_mt(lvl, col + 3, top_row + 1, MT_SMB_PIPE_SHAFT_R, META_NONE);
}

static void draw_castle(nes_level_t *lvl, int col, int start_row)
{
    /* Authentic CastleObject ($97CF..$9868): 11x5 matrix, 0x20 draws tall rows 0..10,
     * 0x26 draws small 5-row castle rows 6..10; col+2 gets Castle Door arches when tall/normal. */
    if (start_row < 0) start_row = 0;
    if (start_row > 6) start_row = 6;
    for (int dr = 0; start_row + dr < 11; dr++) {
        for (int dx = 0; dx < 5; dx++) {
            uint8_t mt = smb_castle_mt[dr * 5 + (4 - dx)];
            if (mt != 0) put_mt(lvl, col + dx, start_row + dr, mt, META_NONE);
        }
    }
}

void nes_level_decode_area(nes_level_t *lvl, const uint8_t *area_data,
                           nes_area_type_t area_type)
{
    memset(lvl, 0, sizeof(*lvl));
    memset(lvl->multi_coin_left, 10, sizeof(lvl->multi_coin_left));
    lvl->area_type = (uint8_t)area_type;
    lvl->axe_col = -1;
    lvl->flag_col = -1;
    lvl->warp_col = -1;

    /* 1. Parse 2-byte Area Header ($9C5C..$9CA5) */
    uint8_t h0 = area_data[0];
    uint8_t h1 = area_data[1];
    lvl->timer_setting = (h0 >> 6) & 0x03;
    lvl->entrance_mode = (h0 >> 3) & 0x07;
    uint8_t low3       = h0 & 0x07;
    if (low3 < 4) {
        lvl->fg_scenery = low3;
        lvl->bg_color   = 0;
    } else {
        lvl->fg_scenery = 0;
        lvl->bg_color   = low3;
    }
    lvl->area_style    = (h1 >> 6) & 0x03;
    uint8_t scenery    = (h1 >> 4) & 0x03;
    uint8_t terrain    = h1 & 0x0F;
    lvl->start_row     = (lvl->entrance_mode <= 1) ? 2 : 9;

    /* 2. Pre-scan y == 14 terrain/scenery/fg/bg changes across columns */
    uint8_t col_terrain[NES_LEVEL_MAX_COLS];
    uint8_t col_scenery[NES_LEVEL_MAX_COLS];
    uint8_t col_fg[NES_LEVEL_MAX_COLS];
    for (int c = 0; c < NES_LEVEL_MAX_COLS; c++) {
        col_terrain[c] = terrain;
        col_scenery[c] = scenery;
        col_fg[c]      = lvl->fg_scenery;
    }

    int page = 0;
    const uint8_t *p = area_data + 2;
    while (*p != 0xFD) {
        uint8_t b0 = *p++;
        uint8_t b1 = *p++;
        int x_in_page = (b0 >> 4) & 0x0F;
        int y = b0 & 0x0F;
        if (b1 & 0x80) page++;
        uint8_t obj = b1 & 0x7F;
        if (y == 13 && (obj & 0x40) == 0) {
            page = obj & 0x1F;
        } else if (y == 14) {
            int col = page * 16 + x_in_page;
            if ((obj & 0x40) == 0) {
                uint8_t new_t = obj & 0x0F;
                uint8_t new_s = (obj >> 4) & 0x03;
                for (int c = col; c < NES_LEVEL_MAX_COLS; c++) {
                    col_terrain[c] = new_t;
                    col_scenery[c] = new_s;
                }
            } else {
                uint8_t v = obj & 0x07;
                uint8_t nf = (v < 4) ? v : 0;
                if (v >= 4 && lvl->bg_color == 0) lvl->bg_color = v;
                for (int c = col; c < NES_LEVEL_MAX_COLS; c++) col_fg[c] = nf;
            }
        }
    }

    for (int c = 0; c < NES_LEVEL_MAX_COLS; c++) {
        apply_scenery_col(lvl, c, col_scenery[c], col_fg[c]);
        apply_terrain_col(lvl, c, col_terrain[c], area_type);
    }

    /* 3. Decode all 2-byte AreaParser objects until 0xFD */
    page = 0;
    int max_col = 32;
    p = area_data + 2;

    while (*p != 0xFD) {
        uint8_t b0 = *p++;
        uint8_t b1 = *p++;

        int x_in_page = (b0 >> 4) & 0x0F;
        int y = b0 & 0x0F;
        if (b1 & 0x80) page++;
        uint8_t obj = b1 & 0x7F;

        int col = page * 16 + x_in_page;
        if (y == 13 && (obj & 0x40) == 0) {
            page = obj & 0x1F;
            continue;
        }
        if (col + 8 > max_col) max_col = col + 8;

        if (y < 12) {
            if (obj == 0x00) {
                put_mt(lvl, col, y, MT_SMB_QBLOCK, META_QBLOCK_MUSH);
            } else if (obj == 0x01) {
                put_mt(lvl, col, y, MT_SMB_QBLOCK, META_QBLOCK_COIN);
            } else if (obj == 0x02) {
                put_mt(lvl, col, y, MT_SMB_EMPTY, META_HIDDEN_COIN);
            } else if (obj == 0x03) {
                put_mt(lvl, col, y, MT_SMB_EMPTY, META_HIDDEN_1UP);
            } else if (obj >= 0x04 && obj <= 0x08) {
                /* Authentic ROM SmallObject table ($BDED / $9B00): 4=Mush, 5=Vine, 6=Star, 7=10-Coin, 8=1-Up */
                static const uint8_t brick_tags[5] = {
                    META_BRICK_MUSH, META_BRICK_VINE, META_BRICK_STAR,
                    META_BRICK_10COIN, META_BRICK_1UP
                };
                uint8_t bmt = (area_type == AREA_OVERWORLD) ? MT_SMB_BRICK : MT_SMB_UG_BRICK;
                put_mt(lvl, col, y, bmt, brick_tags[obj - 0x04]);
            } else if (obj == 0x09) {
                put_mt(lvl, col,     y,     MT_SMB_SIDE_PIPE_L, META_PIPE_ENTER);
                put_mt(lvl, col + 1, y,     MT_SMB_SIDE_PIPE_R, META_NONE);
                put_mt(lvl, col,     y + 1, MT_SMB_LPIPE_TOP_R, META_PIPE_ENTER);
                put_mt(lvl, col + 1, y + 1, MT_SMB_LPIPE_BOT_L, META_NONE);
            } else if (obj == 0x0A) {
                put_mt(lvl, col, y, MT_SMB_USED_BLOCK, META_NONE);
            } else if (obj == 0x0B) {
                put_mt(lvl, col, y,     MT_SMB_SPRING_T, META_SPRING);
                put_mt(lvl, col, y + 1, MT_SMB_SPRING_B, META_SPRING);
            } else if (obj == 0x0C) {
                draw_reverse_l_pipe_at(lvl, col, 9);
            } else if ((obj & 0xF0) == 0x10) {
                /* AreaStyle-dependent platform / cannon ($95C0) */
                int len = (obj & 0x0F) + 1;
                if (lvl->area_style == 2) {
                    /* Bullet Bill Cannon */
                    put_mt(lvl, col, y, MT_SMB_CANNON_TOP, META_NONE);
                    if (len > 1) put_mt(lvl, col, y + 1, MT_SMB_CANNON_MID, META_NONE);
                    for (int r = 2; r < len && (y + r) < NES_LEVEL_ROWS; r++) {
                        put_mt(lvl, col, y + r, MT_SMB_CANNON_BASE, META_NONE);
                    }
                    if (lvl->num_cannons < 16) {
                        lvl->cannon_col[lvl->num_cannons] = (uint16_t)col;
                        lvl->cannon_row[lvl->num_cannons] = (uint8_t)y;
                        lvl->num_cannons++;
                    }
                } else if (lvl->area_style == 3) {
                    for (int i = 0; i < len; i++) {
                        put_mt(lvl, col + i, y, MT_SMB_CLOUD_BLOCK, META_NONE);
                    }
                } else if (lvl->area_style == 1) {
                    /* Giant Mushroom platform + narrow stem */
                    for (int i = 0; i < len; i++) {
                        uint8_t pm = (i == 0) ? MT_SMB_MUSH_L :
                                     (i == len - 1) ? MT_SMB_MUSH_R : MT_SMB_MUSH_M;
                        put_mt(lvl, col + i, y, pm, META_NONE);
                    }
                    int stem_col = col + len / 2;
                    for (int r = y + 1; r < NES_LEVEL_ROWS; r++) {
                        put_mt(lvl, stem_col, r, MT_SMB_TREE_TRUNK, META_NONE);
                    }
                } else {
                    /* Green Tree platform + wide bark trunk */
                    for (int i = 0; i < len; i++) {
                        uint8_t pm = (i == 0) ? MT_SMB_TREE_L :
                                     (i == len - 1) ? MT_SMB_TREE_M : MT_SMB_TREE_TOP;
                        put_mt(lvl, col + i, y, pm, META_NONE);
                    }
                    for (int i = 1; i < len - 1; i++) {
                        for (int r = y + 1; r < NES_LEVEL_ROWS; r++) {
                            put_mt(lvl, col + i, r, (r == y + 1) ? MT_SMB_BARK_TOP : MT_SMB_BARK, META_NONE);
                        }
                    }
                }
            } else if ((obj & 0xF0) == 0x20) {
                int len = (obj & 0x0F) + 1;
                uint8_t bmt = (area_type == AREA_OVERWORLD) ? MT_SMB_BRICK : MT_SMB_UG_BRICK;
                for (int i = 0; i < len; i++) put_mt(lvl, col + i, y, bmt, META_BRICK);
            } else if ((obj & 0xF0) == 0x30) {
                int len = (obj & 0x0F) + 1;
                for (int i = 0; i < len; i++) put_mt(lvl, col + i, y, MT_SMB_SOLID_BLOCK, META_NONE);
            } else if ((obj & 0xF0) == 0x40) {
                int len = (obj & 0x0F) + 1;
                uint8_t cmt = (area_type == AREA_UNDERWATER) ? MT_SMB_UW_COIN : MT_SMB_COIN;
                for (int i = 0; i < len; i++) put_mt(lvl, col + i, y, cmt, META_COIN);
            } else if ((obj & 0xF0) == 0x50) {
                int h = (obj & 0x0F) + 1;
                uint8_t bmt = (area_type == AREA_OVERWORLD) ? MT_SMB_BRICK : MT_SMB_UG_BRICK;
                for (int i = 0; i < h; i++) put_mt(lvl, col, y + i, bmt, META_BRICK);
            } else if ((obj & 0xF0) == 0x60) {
                int h = (obj & 0x0F) + 1;
                uint8_t smt = (area_type == AREA_UNDERWATER) ? MT_SMB_CORAL : MT_SMB_SOLID_BLOCK;
                for (int i = 0; i < h; i++) put_mt(lvl, col, y + i, smt, META_NONE);
            } else if ((obj & 0xF0) == 0x70) {
                int h = (obj & 0x07) + 1;
                draw_pipe(lvl, col, y, h, (obj & 0x08) != 0);
            }
        } else if (y == 12) {
            int len = (obj & 0x0F) + 1;
            uint8_t sub = obj & 0xF0;
            if (sub == 0x00) {
                /* Pit / hole in floor (clear rows 8..12 including elevated floor blocks) */
                for (int i = 0; i < len; i++) {
                    for (int r = 8; r < NES_LEVEL_ROWS; r++) put_mt(lvl, col + i, r, MT_SMB_EMPTY, META_NONE);
                }
            } else if (sub == 0x10) {
                /* Horizontal balance lift rope */
                for (int i = 0; i < len; i++) put_mt(lvl, col + i, 1, MT_SMB_BALANCE_ROPE, META_NONE);
            } else if (sub == 0x20 || sub == 0x30 || sub == 0x40) {
                int row = (sub == 0x20) ? 7 : (sub == 0x30) ? 8 : 10;
                for (int i = 0; i < len; i++) {
                    if (row > 0) put_mt(lvl, col + i, row - 1, MT_SMB_BRIDGE_ROPE, META_NONE);
                    put_mt(lvl, col + i, row, MT_SMB_BRIDGE, META_BRIDGE);
                }
            } else if (sub == 0x50) {
                /* Water / lava pool */
                for (int i = 0; i < len; i++) {
                    put_mt(lvl, col + i, 10, MT_SMB_WATER_TOP, META_NONE);
                    put_mt(lvl, col + i, 11, MT_SMB_WATER_BODY, META_NONE);
                    put_mt(lvl, col + i, 12, MT_SMB_WATER_BODY, META_NONE);
                }
            } else if (sub == 0x60 || sub == 0x70) {
                int row = (sub == 0x60) ? 3 : 7;
                for (int i = 0; i < len; i++) put_mt(lvl, col + i, row, MT_SMB_QBLOCK, META_QBLOCK_COIN);
            }
        } else if (y == 13) {
            if (obj == 0x40) {
                draw_reverse_l_pipe_at(lvl, col, 9);
            } else if (obj == 0x41) {
                lvl->flag_col = col;
                put_mt(lvl, col, 0, MT_SMB_FLAGPOLE_TOP, META_FLAGPOLE);
                for (int r = 1; r <= 9; r++) put_mt(lvl, col, r, MT_SMB_FLAGPOLE_SHAFT, META_FLAGPOLE);
                put_mt(lvl, col, 10, MT_SMB_SOLID_BLOCK, META_NONE);
            } else if (obj == 0x42) {
                lvl->axe_col = col;
                put_mt(lvl, col, 6, MT_SMB_AXE, META_AXE);
            } else if (obj == 0x43) {
                put_mt(lvl, col, 7, MT_SMB_CHAIN, META_NONE);
            } else if (obj == 0x44) {
                for (int i = 0; i < 13; i++) {
                    put_mt(lvl, col + i, 8,  MT_SMB_BRIDGE, META_BRIDGE);
                    put_mt(lvl, col + i, 9,  MT_SMB_EMPTY, META_NONE);
                    put_mt(lvl, col + i, 10, MT_SMB_EMPTY, META_NONE);
                    put_mt(lvl, col + i, 11, MT_SMB_EMPTY, META_NONE);
                    put_mt(lvl, col + i, 12, MT_SMB_EMPTY, META_NONE);
                }
            } else if (obj == 0x45 || obj == 0x46 || obj == 0x47) {
                if (obj == 0x45) lvl->warp_col = col;
                if (lvl->num_scroll_stops < 4) lvl->scroll_stop_cols[lvl->num_scroll_stops++] = col;
            } else if (obj == 0x48 || obj == 0x49 || obj == 0x4A) {
                /* AreaFrenzy ($972B): 0x48=Cheep frenzy, 0x49=Bullet frenzy, 0x4A=Stop frenzy */
                if (lvl->num_frenzy < 12) {
                    lvl->frenzy_cols[lvl->num_frenzy]  = (uint16_t)col;
                    lvl->frenzy_types[lvl->num_frenzy] = obj;
                    lvl->num_frenzy++;
                }
            } else if (obj == 0x4B) {
                /* LoopCommand ($95D6 / $C0D2): Castle Maze Loop checkpoint */
                if (lvl->num_loops < 12) {
                    lvl->loop_cols[lvl->num_loops++] = (uint16_t)col;
                }
            }
        } else if (y == 15) {
            uint8_t sub = obj & 0xF0;
            if (sub == 0x00 || sub == 0x10) {
                uint8_t rmt = (sub == 0x00) ? MT_SMB_ROPE : MT_SMB_BALANCE_ROPE;
                for (int r = 0; r < NES_LEVEL_ROWS; r++) put_mt(lvl, col, r, rmt, META_NONE);
            } else if (sub == 0x30) {
                int h = (obj & 0x0F) + 1;
                if (h > 9) h = 9;
                for (int step = 0; step < h; step++) {
                    int sh = (step > 7) ? 7 : step;
                    for (int r = 10 - sh; r <= 10; r++) {
                        put_mt(lvl, col + step, r, MT_SMB_SOLID_BLOCK, META_NONE);
                    }
                }
            } else if (sub == 0x20) {
                draw_castle(lvl, col, obj & 0x0F);
            } else if (sub == 0x40) {
                int top_row = (obj & 0x0F) - 1;
                if (top_row < 1) top_row = 1;
                if (top_row > 10) top_row = 10;
                draw_reverse_l_pipe_at(lvl, col, top_row);
            }
        }
    }

    if (max_col > NES_LEVEL_MAX_COLS) max_col = NES_LEVEL_MAX_COLS;
    lvl->width_cols = max_col;
}

void nes_level_stream_col(const nes_level_t *lvl, nes_ppu_t *ppu, int col)
{
    if (col < 0 || col >= NES_LEVEL_MAX_COLS) return;

    int nt = (col >> 4) & 1;       /* Nametable 0 or 1 (16 metatile cols each) */
    int tx = (col & 15) * 2;       /* Tile X inside nametable (0..30, even) */

    for (int row = 0; row < NES_LEVEL_ROWS; row++) {
        uint8_t mt = lvl->grid[row][col];
        uint8_t pal = (mt >> 6) & 0x03;
        uint8_t idx = mt & 0x3F;
        const uint8_t *t = smb_metatile_gfx[pal][idx];

        int ty = 4 + row * 2;      /* Rows 0..3 reserved for status bar */
        ppu->nametable[nt][ty * NES_TILE_COLS + tx]             = t[0]; /* TL */
        ppu->nametable[nt][(ty + 1) * NES_TILE_COLS + tx]       = t[1]; /* BL */
        ppu->nametable[nt][ty * NES_TILE_COLS + tx + 1]         = t[2]; /* TR */
        ppu->nametable[nt][(ty + 1) * NES_TILE_COLS + tx + 1]   = t[3]; /* BR */

        /* Update 2-bit quadrant in NES attribute table */
        int attr_idx = (ty >> 2) * 8 + (tx >> 2);
        int shift = ((ty & 2) << 1) | (tx & 2);
        uint8_t mask = (uint8_t)(0x03u << shift);
        ppu->attr[nt][attr_idx] = (uint8_t)((ppu->attr[nt][attr_idx] & ~mask) |
                                            (pal << shift));
    }
}

int nes_level_is_solid(const nes_level_t *lvl, int col, int row)
{
    if (col < 0 || col >= lvl->width_cols) return 1;
    if (row < 0) return (lvl->grid[0][col] == MT_SMB_UG_BRICK || lvl->grid[0][col] == MT_SMB_GROUND);
    if (row >= NES_LEVEL_ROWS) return 0;
    uint8_t mt = lvl->grid[row][col];
    /* Authentic SMB1 solid metatile ranges: tree tops/pipes/cannons/platforms (0x0D..0x21),
     * bricks/ground/blocks/bridges/coral/jumpspring (0x4D, 0x51..0x6C), cloud (0x88), ?/used (0xC0,0xC1,0xC4). */
    if (mt >= 0x0D && mt <= 0x21) return 1;
    if (mt == MT_SMB_CORAL) return 1;
    if (mt >= 0x51 && mt <= 0x6C) return 1;
    if (mt == MT_SMB_CLOUD_BLOCK) return 1;
    if (mt == MT_SMB_QBLOCK || mt == 0xC1 || mt == MT_SMB_USED_BLOCK) return 1;
    return 0;
}

int nes_level_is_bumpable(const nes_level_t *lvl, int col, int row)
{
    if (nes_level_is_solid(lvl, col, row)) return 1;
    if (col >= 0 && col < lvl->width_cols && row >= 0 && row < NES_LEVEL_ROWS) {
        uint8_t tag = lvl->meta[row][col];
        if (tag == META_HIDDEN_COIN || tag == META_HIDDEN_1UP) return 1;
    }
    return 0;
}

void nes_level_set_tile(nes_level_t *lvl, int col, int row, uint8_t mt, uint8_t meta)
{
    if (col >= 0 && col < lvl->width_cols && row >= 0 && row < NES_LEVEL_ROWS) {
        lvl->grid[row][col] = mt;
        lvl->meta[row][col] = meta;
    }
}
