/*
 * sotn_assets.c - Asset pak loader & built-in 4bpp Gothic art for NO3/Forest
 */
#include "sotn_assets.h"
#include <string.h>

uint32_t sotn_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static inline void tile_pset(uint8_t *tile, int x, int y, uint8_t c)
{
    if ((unsigned)x >= 16u || (unsigned)y >= 16u) return;
    int off = y * 8 + (x >> 1);
    if (x & 1) {
        tile[off] = (uint8_t)((tile[off] & 0x0Fu) | ((c & 0x0Fu) << 4));
    } else {
        tile[off] = (uint8_t)((tile[off] & 0xF0u) | (c & 0x0Fu));
    }
}

static void tile_fill(uint8_t *tile, uint8_t c)
{
    uint8_t b = (uint8_t)((c & 0x0Fu) | ((c & 0x0Fu) << 4));
    memset(tile, b, SOTN_TILE_BYTES);
}

static void tile_rect(uint8_t *tile, int x, int y, int w, int h, uint8_t c)
{
    for (int ry = y; ry < y + h; ry++) {
        for (int rx = x; rx < x + w; rx++) {
            tile_pset(tile, rx, ry, c);
        }
    }
}

static inline void spr_pset(sotn_vdp_t *vdp, int u, int v, uint8_t c)
{
    if ((unsigned)u >= SOTN_SPR_W || (unsigned)v >= SOTN_SPR_H) return;
    int off = v * SOTN_SPR_STRIDE + (u >> 1);
    if (u & 1) {
        vdp->spr_vram[off] = (uint8_t)((vdp->spr_vram[off] & 0x0Fu) | ((c & 0x0Fu) << 4));
    } else {
        vdp->spr_vram[off] = (uint8_t)((vdp->spr_vram[off] & 0xF0u) | (c & 0x0Fu));
    }
}

static void spr_rect(sotn_vdp_t *vdp, int u, int v, int w, int h, uint8_t c)
{
    for (int ry = 0; ry < h; ry++) {
        for (int rx = 0; rx < w; rx++) {
            spr_pset(vdp, u + rx, v + ry, c);
        }
    }
}

static void spr_ellipse(sotn_vdp_t *vdp, int cx, int cy, int rx, int ry, uint8_t c)
{
    for (int y = -ry; y <= ry; y++) {
        for (int x = -rx; x <= rx; x++) {
            if ((x * x * ry * ry + y * y * rx * rx) <= (rx * rx * ry * ry)) {
                spr_pset(vdp, cx + x, cy + y, c);
            }
        }
    }
}

static void spr_line(sotn_vdp_t *vdp, int x0, int y0, int x1, int y1, uint8_t c)
{
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        spr_pset(vdp, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void build_cluts(sotn_vdp_t *vdp)
{
    /* CLUT 0: Gothic stone & moss */
    vdp->clut[SOTN_CLUT_STONE][0]  = 0x0000;
    vdp->clut[SOTN_CLUT_STONE][1]  = sotn_rgb565(12, 12, 20);
    vdp->clut[SOTN_CLUT_STONE][2]  = sotn_rgb565(26, 26, 40);
    vdp->clut[SOTN_CLUT_STONE][3]  = sotn_rgb565(42, 44, 64);
    vdp->clut[SOTN_CLUT_STONE][4]  = sotn_rgb565(64, 68, 92);
    vdp->clut[SOTN_CLUT_STONE][5]  = sotn_rgb565(88, 92, 118);
    vdp->clut[SOTN_CLUT_STONE][6]  = sotn_rgb565(120, 124, 150);
    vdp->clut[SOTN_CLUT_STONE][7]  = sotn_rgb565(158, 162, 186);
    vdp->clut[SOTN_CLUT_STONE][8]  = sotn_rgb565(24, 48, 36);
    vdp->clut[SOTN_CLUT_STONE][9]  = sotn_rgb565(40, 78, 54);
    vdp->clut[SOTN_CLUT_STONE][10] = sotn_rgb565(62, 108, 72);
    vdp->clut[SOTN_CLUT_STONE][11] = sotn_rgb565(76, 56, 48);
    vdp->clut[SOTN_CLUT_STONE][12] = sotn_rgb565(112, 82, 64);
    vdp->clut[SOTN_CLUT_STONE][13] = sotn_rgb565(150, 114, 84);

    /* CLUT 1: Midnight sky & harvest moon */
    vdp->clut[SOTN_CLUT_MOON][0] = 0x0000;
    vdp->clut[SOTN_CLUT_MOON][1] = sotn_rgb565(14, 18, 44);
    vdp->clut[SOTN_CLUT_MOON][2] = sotn_rgb565(28, 36, 76);
    vdp->clut[SOTN_CLUT_MOON][3] = sotn_rgb565(56, 68, 112);
    vdp->clut[SOTN_CLUT_MOON][4] = sotn_rgb565(124, 134, 164);
    vdp->clut[SOTN_CLUT_MOON][5] = sotn_rgb565(176, 182, 200);
    vdp->clut[SOTN_CLUT_MOON][6] = sotn_rgb565(222, 224, 232);
    vdp->clut[SOTN_CLUT_MOON][7] = sotn_rgb565(248, 246, 236);
    vdp->clut[SOTN_CLUT_MOON][8] = sotn_rgb565(240, 176, 72); /* distant castle lit window */

    /* CLUT 2: Forest silhouettes */
    vdp->clut[SOTN_CLUT_FOREST][0] = 0x0000;
    vdp->clut[SOTN_CLUT_FOREST][1] = sotn_rgb565(8, 12, 20);
    vdp->clut[SOTN_CLUT_FOREST][2] = sotn_rgb565(16, 24, 34);
    vdp->clut[SOTN_CLUT_FOREST][3] = sotn_rgb565(24, 40, 48);
    vdp->clut[SOTN_CLUT_FOREST][4] = sotn_rgb565(36, 60, 66);
    vdp->clut[SOTN_CLUT_FOREST][5] = sotn_rgb565(54, 84, 82);
    vdp->clut[SOTN_CLUT_FOREST][6] = sotn_rgb565(34, 28, 24);
    vdp->clut[SOTN_CLUT_FOREST][7] = sotn_rgb565(54, 44, 38);
    vdp->clut[SOTN_CLUT_FOREST][8] = sotn_rgb565(76, 98, 92);

    /* CLUT 3: Iron portcullis & oak */
    vdp->clut[SOTN_CLUT_IRON][0] = 0x0000;
    vdp->clut[SOTN_CLUT_IRON][1] = sotn_rgb565(18, 16, 22);
    vdp->clut[SOTN_CLUT_IRON][2] = sotn_rgb565(42, 44, 56);
    vdp->clut[SOTN_CLUT_IRON][3] = sotn_rgb565(74, 80, 98);
    vdp->clut[SOTN_CLUT_IRON][4] = sotn_rgb565(118, 126, 146);
    vdp->clut[SOTN_CLUT_IRON][5] = sotn_rgb565(58, 36, 22);
    vdp->clut[SOTN_CLUT_IRON][6] = sotn_rgb565(92, 58, 34);
    vdp->clut[SOTN_CLUT_IRON][7] = sotn_rgb565(136, 92, 52);
    vdp->clut[SOTN_CLUT_IRON][8] = sotn_rgb565(184, 146, 76);

    /* CLUT 4: Alucard */
    vdp->clut[SOTN_CLUT_ALUCARD][0]  = 0x0000;
    vdp->clut[SOTN_CLUT_ALUCARD][1]  = sotn_rgb565(10, 10, 16);   /* outline */
    vdp->clut[SOTN_CLUT_ALUCARD][2]  = sotn_rgb565(24, 24, 36);   /* boots / deep coat */
    vdp->clut[SOTN_CLUT_ALUCARD][3]  = sotn_rgb565(40, 42, 62);   /* coat shadow */
    vdp->clut[SOTN_CLUT_ALUCARD][4]  = sotn_rgb565(64, 68, 94);   /* coat mid */
    vdp->clut[SOTN_CLUT_ALUCARD][5]  = sotn_rgb565(118, 124, 152);/* silver trim */
    vdp->clut[SOTN_CLUT_ALUCARD][6]  = sotn_rgb565(234, 214, 198);/* pale skin */
    vdp->clut[SOTN_CLUT_ALUCARD][7]  = sotn_rgb565(198, 206, 224);/* silver hair */
    vdp->clut[SOTN_CLUT_ALUCARD][8]  = sotn_rgb565(244, 246, 255);/* hair highlight */
    vdp->clut[SOTN_CLUT_ALUCARD][9]  = sotn_rgb565(216, 174, 72); /* gold clasp */
    vdp->clut[SOTN_CLUT_ALUCARD][10] = sotn_rgb565(108, 22, 34);  /* cape shadow crimson */
    vdp->clut[SOTN_CLUT_ALUCARD][11] = sotn_rgb565(176, 36, 48);  /* cape bright crimson */
    vdp->clut[SOTN_CLUT_ALUCARD][12] = sotn_rgb565(154, 184, 220);/* blade steel */
    vdp->clut[SOTN_CLUT_ALUCARD][13] = sotn_rgb565(242, 250, 255);/* blade edge */
    vdp->clut[SOTN_CLUT_ALUCARD][14] = sotn_rgb565(46, 62, 112);  /* cravat/shirt */
    vdp->clut[SOTN_CLUT_ALUCARD][15] = sotn_rgb565(92, 110, 168);

    /* CLUT 5: Cyan-blue additive afterimage */
    vdp->clut[SOTN_CLUT_AFTERIMG][0] = 0x0000;
    for (int i = 1; i < 16; i++) {
        uint8_t r = (uint8_t)(4 + i * 3);
        uint8_t g = (uint8_t)(18 + i * 9);
        uint8_t b = (uint8_t)(48 + i * 11);
        vdp->clut[SOTN_CLUT_AFTERIMG][i] = sotn_rgb565(r, g, b);
    }
    vdp->clut_stp[SOTN_CLUT_AFTERIMG] = 0xFFFEu;

    /* CLUT 6: Torch / Candelabra fire */
    vdp->clut[SOTN_CLUT_FIRE][0] = 0x0000;
    vdp->clut[SOTN_CLUT_FIRE][1] = sotn_rgb565(28, 18, 16);
    vdp->clut[SOTN_CLUT_FIRE][2] = sotn_rgb565(88, 62, 34);
    vdp->clut[SOTN_CLUT_FIRE][3] = sotn_rgb565(168, 128, 56);
    vdp->clut[SOTN_CLUT_FIRE][4] = sotn_rgb565(180, 42, 16);
    vdp->clut[SOTN_CLUT_FIRE][5] = sotn_rgb565(240, 112, 24);
    vdp->clut[SOTN_CLUT_FIRE][6] = sotn_rgb565(252, 200, 64);
    vdp->clut[SOTN_CLUT_FIRE][7] = sotn_rgb565(255, 250, 208);

    /* CLUT 7: Sword arc, hearts, sparks */
    vdp->clut[SOTN_CLUT_SLASH][0] = 0x0000;
    vdp->clut[SOTN_CLUT_SLASH][1] = sotn_rgb565(32, 72, 168);
    vdp->clut[SOTN_CLUT_SLASH][2] = sotn_rgb565(76, 152, 240);
    vdp->clut[SOTN_CLUT_SLASH][3] = sotn_rgb565(184, 232, 255);
    vdp->clut[SOTN_CLUT_SLASH][4] = sotn_rgb565(255, 255, 255);
    vdp->clut[SOTN_CLUT_SLASH][5] = sotn_rgb565(140, 18, 40);
    vdp->clut[SOTN_CLUT_SLASH][6] = sotn_rgb565(228, 44, 72);
    vdp->clut[SOTN_CLUT_SLASH][7] = sotn_rgb565(255, 164, 184);
}

static void build_tiles(sotn_vdp_t *vdp)
{
    /* 1: Solid Gothic stone wall */
    uint8_t *t = vdp->tiles[SOTN_T_STONE_WALL];
    tile_fill(t, 2);
    tile_rect(t, 0, 0, 16, 1, 1);
    tile_rect(t, 0, 8, 16, 1, 1);
    tile_rect(t, 7, 0, 1, 8, 1);
    tile_rect(t, 15, 8, 1, 8, 1);
    tile_rect(t, 1, 1, 6, 1, 4);
    tile_rect(t, 8, 1, 7, 1, 4);
    tile_rect(t, 1, 9, 14, 1, 3);
    tile_pset(t, 3, 4, 3); tile_pset(t, 11, 5, 3); tile_pset(t, 5, 12, 4);

    /* 2: Recessed dark BG brick */
    t = vdp->tiles[SOTN_T_BG_BRICK];
    tile_fill(t, 1);
    tile_rect(t, 1, 1, 6, 6, 2);
    tile_rect(t, 8, 1, 7, 6, 2);
    tile_rect(t, 0, 8, 10, 7, 2);
    tile_rect(t, 11, 8, 5, 7, 2);
    tile_rect(t, 1, 1, 6, 1, 3);
    tile_rect(t, 0, 8, 10, 1, 3);

    /* 3: Flagstone floor top with bevel & moss */
    t = vdp->tiles[SOTN_T_FLOOR_TOP];
    tile_fill(t, 2);
    tile_rect(t, 0, 0, 16, 1, 6);
    tile_rect(t, 0, 1, 16, 2, 5);
    tile_rect(t, 0, 3, 16, 2, 4);
    tile_rect(t, 0, 5, 16, 1, 1);
    tile_rect(t, 7, 0, 1, 5, 1);
    tile_rect(t, 15, 0, 1, 5, 1);
    tile_rect(t, 1, 6, 13, 8, 3);
    tile_rect(t, 0, 15, 16, 1, 1);
    /* Moss tufts */
    tile_pset(t, 2, 0, 9); tile_pset(t, 3, 0, 10); tile_pset(t, 3, 1, 9);
    tile_pset(t, 11, 0, 9); tile_pset(t, 12, 0, 10); tile_pset(t, 12, 1, 8);

    /* 4: Sub-floor masonry */
    t = vdp->tiles[SOTN_T_FLOOR_SUB];
    tile_fill(t, 1);
    tile_rect(t, 1, 1, 14, 6, 2);
    tile_rect(t, 0, 8, 7, 7, 2);
    tile_rect(t, 8, 8, 8, 7, 2);
    tile_rect(t, 1, 1, 14, 1, 3);

    /* 5: Ceiling vault cornice */
    t = vdp->tiles[SOTN_T_CEIL_VAULT];
    tile_fill(t, 2);
    tile_rect(t, 0, 0, 16, 10, 3);
    tile_rect(t, 0, 10, 16, 3, 4);
    tile_rect(t, 0, 13, 16, 2, 5);
    tile_rect(t, 0, 15, 16, 1, 1);
    tile_rect(t, 4, 2, 1, 8, 1);
    tile_rect(t, 12, 2, 1, 8, 1);

    /* 6: Fluted pillar shaft */
    t = vdp->tiles[SOTN_T_PILLAR_MID];
    tile_rect(t, 2, 0, 12, 16, 3);
    tile_rect(t, 2, 0, 1, 16, 1);
    tile_rect(t, 13, 0, 1, 16, 1);
    tile_rect(t, 4, 0, 2, 16, 5);
    tile_rect(t, 8, 0, 2, 16, 4);
    tile_rect(t, 11, 0, 1, 16, 2);

    /* 7: Pillar capital */
    t = vdp->tiles[SOTN_T_PILLAR_TOP];
    tile_rect(t, 0, 0, 16, 4, 5);
    tile_rect(t, 1, 4, 14, 4, 4);
    tile_rect(t, 2, 8, 12, 8, 3);
    tile_rect(t, 0, 0, 16, 1, 6);
    tile_rect(t, 4, 8, 2, 8, 5);

    /* 8: Pillar base */
    t = vdp->tiles[SOTN_T_PILLAR_BOT];
    tile_rect(t, 2, 0, 12, 8, 3);
    tile_rect(t, 4, 0, 2, 8, 5);
    tile_rect(t, 1, 8, 14, 4, 4);
    tile_rect(t, 0, 12, 16, 4, 5);
    tile_rect(t, 0, 15, 16, 1, 1);

    /* 9: Gothic arch left curve */
    t = vdp->tiles[SOTN_T_ARCH_L];
    for (int y = 0; y < 16; y++) {
        int cut = (15 - y);
        for (int x = 0; x <= cut; x++) {
            uint8_t c = (x == cut) ? 5 : ((x >= cut - 2) ? 4 : 3);
            tile_pset(t, x, y, c);
        }
    }

    /* 10: Gothic arch top */
    t = vdp->tiles[SOTN_T_ARCH_TOP];
    tile_rect(t, 0, 0, 16, 6, 3);
    tile_rect(t, 0, 5, 16, 2, 5);
    tile_rect(t, 6, 0, 4, 9, 4);
    tile_rect(t, 6, 8, 4, 1, 6);

    /* 11: Gothic window grille (transparent sky behind!) */
    t = vdp->tiles[SOTN_T_WINDOW_GRILLE];
    tile_rect(t, 0, 0, 16, 16, 0);
    tile_rect(t, 0, 0, 1, 16, 1);
    tile_rect(t, 15, 0, 1, 16, 1);
    tile_rect(t, 7, 0, 2, 16, 2);
    tile_rect(t, 0, 7, 16, 2, 2);

    /* 12: Iron portcullis bars */
    t = vdp->tiles[SOTN_T_GATE_BARS];
    tile_rect(t, 3, 0, 3, 16, 2);
    tile_rect(t, 4, 0, 1, 16, 4);
    tile_rect(t, 10, 0, 3, 16, 2);
    tile_rect(t, 11, 0, 1, 16, 4);
    tile_rect(t, 0, 6, 16, 2, 3);
    tile_rect(t, 0, 14, 16, 2, 3);

    /* 13: Iron portcullis bottom spikes */
    t = vdp->tiles[SOTN_T_GATE_SPIKE];
    tile_rect(t, 3, 0, 3, 10, 2);
    tile_rect(t, 4, 0, 1, 12, 4);
    tile_pset(t, 4, 13, 3); tile_pset(t, 4, 14, 4);
    tile_rect(t, 10, 0, 3, 10, 2);
    tile_rect(t, 11, 0, 1, 12, 4);
    tile_pset(t, 11, 13, 3); tile_pset(t, 11, 14, 4);
    tile_rect(t, 0, 4, 16, 2, 3);

    /* 14: Stone dais step (one-way ledge) */
    t = vdp->tiles[SOTN_T_DAIS_STEP];
    tile_rect(t, 0, 0, 16, 2, 6);
    tile_rect(t, 0, 2, 16, 4, 4);
    tile_rect(t, 0, 6, 16, 2, 2);
    tile_rect(t, 0, 8, 16, 1, 1);
    tile_rect(t, 7, 0, 1, 8, 1);

    /* 15: Inner oak & iron door */
    t = vdp->tiles[SOTN_T_INNER_DOOR];
    tile_fill(t, 5);
    tile_rect(t, 2, 0, 12, 16, 6);
    tile_rect(t, 5, 0, 2, 16, 7);
    tile_rect(t, 10, 0, 2, 16, 7);
    tile_rect(t, 0, 5, 16, 2, 2);
    tile_pset(t, 3, 5, 8); tile_pset(t, 12, 5, 8);

    /* 16: Forest canopy */
    t = vdp->tiles[SOTN_T_FOREST_CANOPY];
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            uint8_t c = (((x * 3 + y * 5) & 7) < 3) ? 3 : 2;
            if (((x + y * 2) & 11) == 0) c = 4;
            tile_pset(t, x, y, c);
        }
    }

    /* 17: Tree trunk */
    t = vdp->tiles[SOTN_T_TREE_TRUNK];
    tile_rect(t, 4, 0, 8, 16, 1);
    tile_rect(t, 5, 0, 3, 16, 2);
    tile_rect(t, 6, 2, 1, 12, 3);

    /* 18: Tree branch */
    t = vdp->tiles[SOTN_T_TREE_BRANCH];
    tile_rect(t, 0, 6, 16, 4, 1);
    tile_rect(t, 0, 6, 16, 2, 2);
    tile_rect(t, 3, 4, 5, 2, 2);

    /* 19: Forest mossy floor */
    t = vdp->tiles[SOTN_T_FOREST_FLOOR];
    tile_fill(t, 1);
    tile_rect(t, 0, 0, 16, 2, 5);
    tile_rect(t, 0, 2, 16, 3, 4);
    tile_rect(t, 0, 5, 16, 4, 6);
    tile_rect(t, 0, 9, 16, 7, 1);
    tile_pset(t, 2, 0, 8); tile_pset(t, 9, 0, 8); tile_pset(t, 14, 1, 5);

    /* 20: Distant castle spire */
    t = vdp->tiles[SOTN_T_CASTLE_SPIRE];
    for (int y = 0; y < 16; y++) {
        int hw = 1 + (y * 6) / 16;
        tile_rect(t, 8 - hw, y, hw * 2, 1, 1);
    }
    tile_pset(t, 7, 11, 8); tile_pset(t, 8, 11, 8);
    tile_pset(t, 7, 12, 8); tile_pset(t, 8, 12, 8);

    /* 21: Distant castle wall */
    t = vdp->tiles[SOTN_T_CASTLE_WALL];
    tile_rect(t, 0, 4, 16, 12, 1);
    tile_rect(t, 1, 1, 3, 3, 1);
    tile_rect(t, 7, 1, 3, 3, 1);
    tile_rect(t, 12, 1, 3, 3, 1);
    tile_rect(t, 0, 4, 16, 1, 2);

    /* 22: Drawbridge plank */
    t = vdp->tiles[SOTN_T_DRAWBRIDGE];
    tile_fill(t, 0);
    tile_rect(t, 0, 0, 16, 5, 6);
    tile_rect(t, 0, 0, 16, 2, 7);
    tile_rect(t, 0, 5, 16, 3, 5);
    tile_rect(t, 4, 0, 1, 8, 1);
    tile_rect(t, 12, 0, 1, 8, 1);
}

/* Draw one 32x48 Alucard pose into sprite VRAM at slot (col, row) */
static void draw_alucard_pose(sotn_vdp_t *vdp, int col, int row,
                              int leg_l_dx, int leg_l_dy,
                              int leg_r_dx, int leg_r_dy,
                              int crouch, int cape_flare, int slash_mode, int lean_x)
{
    int u0 = col * 32;
    int v0 = row * 48;
    int body_y = crouch ? 14 : 0;

    /* Flowing obsidian coat & crimson inner lining */
    int cape_w = 10 + cape_flare;
    for (int y = 14 + body_y; y < 40 + (crouch ? 4 : 0); y++) {
        int sway = (cape_flare * (y - 14)) / 24;
        int cx0 = u0 + 13 - (cape_w / 2) - sway + lean_x;
        int w = cape_w + sway / 2;
        spr_rect(vdp, cx0, v0 + y, w, 1, 3);
        spr_pset(vdp, cx0, v0 + y, 1);
        spr_pset(vdp, cx0 + w - 1, v0 + y, 1);
        if (y > 20 + body_y && y < 38) {
            spr_rect(vdp, cx0 + 2, v0 + y, 3, 1, 10);
            if (cape_flare >= 3) spr_pset(vdp, cx0 + 2, v0 + y, 11);
        }
    }
    /* Gold coat hem */
    spr_rect(vdp, u0 + 10 + lean_x - cape_flare / 2, v0 + (crouch ? 42 : 39), 11 + cape_flare / 2, 1, 9);

    /* Legs & boots */
    int hip_y = v0 + (crouch ? 35 : 30);
    int foot_l_x = u0 + 13 + leg_l_dx + lean_x;
    int foot_l_y = v0 + 44 + leg_l_dy;
    int foot_r_x = u0 + 18 + leg_r_dx + lean_x;
    int foot_r_y = v0 + 44 + leg_r_dy;

    spr_line(vdp, u0 + 14 + lean_x, hip_y, foot_l_x, foot_l_y, 2);
    spr_line(vdp, u0 + 15 + lean_x, hip_y, foot_l_x + 1, foot_l_y, 3);
    spr_rect(vdp, foot_l_x - 1, foot_l_y, 4, 3, 2);
    spr_rect(vdp, foot_l_x - 1, foot_l_y + 2, 5, 1, 1);

    spr_line(vdp, u0 + 16 + lean_x, hip_y, foot_r_x, foot_r_y, 2);
    spr_line(vdp, u0 + 17 + lean_x, hip_y, foot_r_x + 1, foot_r_y, 4);
    spr_rect(vdp, foot_r_x - 1, foot_r_y, 4, 3, 2);
    spr_rect(vdp, foot_r_x - 1, foot_r_y + 2, 5, 1, 1);

    /* Torso (dark coat + gold trim + cravat) */
    int tx = u0 + 12 + lean_x;
    int ty = v0 + 15 + body_y;
    spr_rect(vdp, tx, ty, 8, 15, 4);
    spr_rect(vdp, tx, ty, 1, 15, 1);
    spr_rect(vdp, tx + 7, ty, 1, 15, 1);
    spr_rect(vdp, tx + 2, ty + 1, 4, 5, 14);
    spr_rect(vdp, tx + 3, ty + 2, 2, 4, 15);
    spr_rect(vdp, tx + 1, ty + 12, 6, 2, 9); /* belt */
    spr_rect(vdp, tx + 2, ty + 6, 4, 1, 5);

    /* High Gothic collar */
    spr_rect(vdp, tx - 1, ty - 2, 2, 5, 11);
    spr_rect(vdp, tx + 7, ty - 2, 2, 5, 10);

    /* Head & silver hair */
    int hx = u0 + 13 + lean_x;
    int hy = v0 + 5 + body_y;
    spr_rect(vdp, hx + 1, hy + 2, 5, 7, 6); /* face */
    spr_pset(vdp, hx + 5, hy + 4, 1);       /* eye */
    spr_rect(vdp, hx - 1, hy, 8, 3, 7);     /* hair crown */
    spr_rect(vdp, hx, hy + 1, 6, 1, 8);     /* highlight */
    /* Flowing hair locks behind head */
    spr_rect(vdp, hx - 3 - cape_flare / 2, hy + 2, 4 + cape_flare / 2, 6, 7);
    spr_rect(vdp, hx - 4 - cape_flare / 2, hy + 5, 3, 5, 8);
    spr_pset(vdp, hx - 4 - cape_flare / 2, hy + 6, 5);

    /* Sword arm / Alucard Sword */
    int sy = ty + 5;
    if (slash_mode == 1) {
        /* Windup: blade raised back */
        spr_line(vdp, tx + 4, sy, tx - 3, sy - 6, 5);
        spr_line(vdp, tx - 3, sy - 6, tx - 8, sy - 14, 12);
        spr_line(vdp, tx - 4, sy - 6, tx - 9, sy - 14, 13);
    } else if (slash_mode == 2) {
        /* Full forward thrust/slash */
        spr_rect(vdp, tx + 5, sy, 6, 2, 5);
        spr_pset(vdp, tx + 10, sy, 9);
        spr_rect(vdp, tx + 11, sy, 12, 2, 12);
        spr_rect(vdp, tx + 11, sy, 12, 1, 13);
    } else {
        /* Guarded side arm */
        spr_rect(vdp, tx + 5, sy, 3, 5, 3);
        spr_pset(vdp, tx + 6, sy + 5, 6);
    }
}

static void build_sprites(sotn_vdp_t *vdp)
{
    memset(vdp->spr_vram, 0, sizeof(vdp->spr_vram));

    /* Row 0 (v=0): IDLE_0, IDLE_1, RUN_0..3, JUMP, FALL */
    draw_alucard_pose(vdp, 0, 0, -1, 0,  1, 0, 0, 1, 0, 0);
    draw_alucard_pose(vdp, 1, 0, -1, 0,  1, 0, 0, 2, 0, 0);
    draw_alucard_pose(vdp, 2, 0, -5, -1, 4, -2, 0, 5, 0, 2);
    draw_alucard_pose(vdp, 3, 0, -1, -3, 2, 0, 0, 6, 0, 2);
    draw_alucard_pose(vdp, 4, 0,  5, -1, -4, -1, 0, 7, 0, 2);
    draw_alucard_pose(vdp, 5, 0,  2, 0, -2, -3, 0, 6, 0, 2);
    draw_alucard_pose(vdp, 6, 0, -3, -4, 3, -7, 0, 6, 0, 1);
    draw_alucard_pose(vdp, 7, 0, -4, -2, 3, -3, 0, 8, 0, 0);

    /* Row 1 (v=48): CROUCH, SLASH_0, SLASH_1, CROUCH_SLASH, BACKDASH, LAND */
    draw_alucard_pose(vdp, 0, 1, -3, 0,  3, 0, 1, 2, 0, 0);
    draw_alucard_pose(vdp, 1, 1, -2, 0,  3, 0, 0, 4, 1, 1);
    draw_alucard_pose(vdp, 2, 1, -3, 0,  5, 0, 0, 5, 2, 3);
    draw_alucard_pose(vdp, 3, 1, -3, 0,  5, 0, 1, 4, 2, 2);
    draw_alucard_pose(vdp, 4, 1, -4, -2, 4, -1, 0, 9, 0, -2);
    draw_alucard_pose(vdp, 5, 1, -3, 0,  3, 0, 1, 4, 0, 1);

    /* Row 2 (v=96): Sword slash crescent arcs (32x32 at u=0, u=32) */
    for (int f = 0; f < 2; f++) {
        int bu = f * 32;
        int bv = 96;
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 32; x++) {
                int dx = x - 4;
                int dy = y - 16;
                int d2 = dx * dx + dy * dy;
                int r_out = (f == 0) ? 24 : 27;
                int r_in  = (f == 0) ? 15 : 19;
                if (dx >= 0 && d2 <= r_out * r_out && d2 >= r_in * r_in) {
                    uint8_t c = (d2 >= (r_out - 2) * (r_out - 2)) ? 4 :
                                (d2 >= (r_out - 5) * (r_out - 5)) ? 3 : 2;
                    spr_pset(vdp, bu + x, bv + y, c);
                }
            }
        }
    }

    /* Torch flame 3 frames (16x24 at u=64, 80, 96, v=96) */
    for (int f = 0; f < 3; f++) {
        int bu = 64 + f * 16;
        int bv = 96;
        int sway = (f == 1) ? -1 : ((f == 2) ? 1 : 0);
        spr_ellipse(vdp, bu + 8 + sway, bv + 13, 4, 7, 4);
        spr_ellipse(vdp, bu + 8 + sway, bv + 14, 3, 5, 5);
        spr_ellipse(vdp, bu + 8, bv + 15, 2, 3, 6);
        spr_pset(vdp, bu + 8, bv + 16, 7);
        spr_pset(vdp, bu + 8 + sway, bv + 5, 6);
        /* Iron sconce bracket */
        spr_rect(vdp, bu + 5, bv + 19, 6, 2, 2);
        spr_rect(vdp, bu + 7, bv + 21, 2, 3, 1);
    }

    /* Floor candelabra (16x32 at u=112, v=96) */
    {
        int bu = 112, bv = 96;
        /* Flame */
        spr_ellipse(vdp, bu + 8, bv + 5, 3, 4, 5);
        spr_ellipse(vdp, bu + 8, bv + 6, 2, 3, 6);
        spr_pset(vdp, bu + 8, bv + 6, 7);
        /* Brass cup & shaft */
        spr_rect(vdp, bu + 5, bv + 9, 6, 2, 3);
        spr_rect(vdp, bu + 6, bv + 11, 4, 2, 2);
        spr_rect(vdp, bu + 7, bv + 13, 2, 15, 2);
        spr_rect(vdp, bu + 7, bv + 13, 1, 15, 3);
        /* Claw base */
        spr_rect(vdp, bu + 4, bv + 28, 8, 2, 2);
        spr_rect(vdp, bu + 3, bv + 30, 10, 2, 1);
        spr_rect(vdp, bu + 5, bv + 28, 6, 1, 3);
    }

    /* Small Heart pickup (8x8 at u=128, v=96, CLUT_SLASH) */
    {
        static const uint8_t heart[8][8] = {
            {0,5,5,0,0,5,5,0},
            {5,6,7,5,5,6,6,5},
            {5,7,6,6,6,6,6,5},
            {5,6,6,6,6,6,6,5},
            {0,5,6,6,6,6,5,0},
            {0,0,5,6,6,5,0,0},
            {0,0,0,5,5,0,0,0},
            {0,0,0,0,0,0,0,0}
        };
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                spr_pset(vdp, 128 + x, 96 + y, heart[y][x]);
    }

    /* Spark burst (16x16 at u=136, v=96, CLUT_SLASH) */
    {
        int bu = 136, bv = 96;
        spr_line(vdp, bu + 2, bv + 8, bu + 13, bv + 8, 4);
        spr_line(vdp, bu + 8, bv + 2, bu + 8, bv + 13, 4);
        spr_line(vdp, bu + 4, bv + 4, bu + 12, bv + 12, 3);
        spr_line(vdp, bu + 12, bv + 4, bu + 4, bv + 12, 3);
    }

    /* Torch additive glow halo (16x16 at u=152, v=96, CLUT_FIRE) */
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int dx = x - 8, dy = y - 8;
            int d2 = dx * dx + dy * dy;
            if (d2 < 9) spr_pset(vdp, 152 + x, 96 + y, 5);
            else if (d2 < 36) spr_pset(vdp, 152 + x, 96 + y, 4);
            else if (d2 < 64) spr_pset(vdp, 152 + x, 96 + y, 1);
        }
    }

    /* Row 3 (v=128, u=0): Harvest full moon (48x48, CLUT_MOON) */
    for (int y = 0; y < 48; y++) {
        for (int x = 0; x < 48; x++) {
            int dx = x - 24, dy = y - 24;
            int d2 = dx * dx + dy * dy;
            if (d2 <= 23 * 23) {
                uint8_t c = 6;
                if (d2 <= 18 * 18) c = 7;
                if (d2 >= 20 * 20) c = 5;
                if (d2 >= 22 * 22) c = 4;
                /* Moon maria / craters */
                if (((dx + 6) * (dx + 6) + (dy + 5) * (dy + 5)) < 32) c = 5;
                if (((dx - 7) * (dx - 7) + (dy - 4) * (dy - 4)) < 26) c = 5;
                if (((dx - 2) * (dx - 2) + (dy + 9) * (dy + 9)) < 18) c = 4;
                spr_pset(vdp, x, 128 + y, c);
            }
        }
    }
}

static void build_no3_room(sotn_room_t *room)
{
    memset(room, 0, sizeof(*room));
    room->w_tiles = 48; /* 768 px = 3 PS1 screens */
    room->h_tiles = 15; /* 240 px */

    room->bg_layer.w_tiles = room->w_tiles;
    room->bg_layer.h_tiles = room->h_tiles;
    room->fg_layer.w_tiles = room->w_tiles;
    room->fg_layer.h_tiles = room->h_tiles;

    int w = room->w_tiles;
    int h = room->h_tiles;

    /* Fill BG layer with Gothic dark wall + tall arched windows looking out to stormy sky */
    for (int ty = 0; ty < h; ty++) {
        for (int tx = 0; tx < w; tx++) {
            uint16_t bg_cell = SOTN_CELL(SOTN_T_BG_BRICK, SOTN_CLUT_STONE, 0, 1);
            int mod = tx % 8;
            if (ty >= 3 && ty <= 9 && (mod == 3 || mod == 4)) {
                bg_cell = SOTN_CELL(SOTN_T_WINDOW_GRILLE, SOTN_CLUT_STONE, 0, 0);
            }
            if (ty == 2 && mod == 3) {
                bg_cell = SOTN_CELL(SOTN_T_ARCH_L, SOTN_CLUT_STONE, 0, 0);
            } else if (ty == 2 && mod == 4) {
                bg_cell = SOTN_CELL(SOTN_T_ARCH_L, SOTN_CLUT_STONE, 1, 0);
            }
            room->bg_layer.cells[ty * w + tx] = bg_cell;
        }
    }

    /* Foreground architecture & collision map */
    for (int tx = 0; tx < w; tx++) {
        /* Ceiling vaults (rows 0..1) */
        room->fg_layer.cells[0 * w + tx] = SOTN_CELL(SOTN_T_STONE_WALL, SOTN_CLUT_STONE, 0, 1);
        room->fg_layer.cells[1 * w + tx] = SOTN_CELL(SOTN_T_CEIL_VAULT, SOTN_CLUT_STONE, 0, 1);
        room->coll[0 * w + tx] = SOTN_COLL_SOLID;
        room->coll[1 * w + tx] = SOTN_COLL_SOLID;

        /* Flagstone floor (rows 12..14 -> floor top at y = 192) */
        room->fg_layer.cells[12 * w + tx] = SOTN_CELL(SOTN_T_FLOOR_TOP, SOTN_CLUT_STONE, 0, 1);
        room->fg_layer.cells[13 * w + tx] = SOTN_CELL(SOTN_T_FLOOR_SUB, SOTN_CLUT_STONE, 0, 1);
        room->fg_layer.cells[14 * w + tx] = SOTN_CELL(SOTN_T_FLOOR_SUB, SOTN_CLUT_STONE, 0, 1);
        room->coll[12 * w + tx] = SOTN_COLL_SOLID;
        room->coll[13 * w + tx] = SOTN_COLL_SOLID;
        room->coll[14 * w + tx] = SOTN_COLL_SOLID;

        /* Pillars every 8 tiles */
        if ((tx % 8) == 0 && tx >= 6 && tx <= 42) {
            room->fg_layer.cells[2 * w + tx]  = SOTN_CELL(SOTN_T_PILLAR_TOP, SOTN_CLUT_STONE, 0, 0);
            for (int r = 3; r <= 10; r++) {
                room->fg_layer.cells[r * w + tx] = SOTN_CELL(SOTN_T_PILLAR_MID, SOTN_CLUT_STONE, 0, 0);
            }
            room->fg_layer.cells[11 * w + tx] = SOTN_CELL(SOTN_T_PILLAR_BOT, SOTN_CLUT_STONE, 0, 0);
        }
    }

    /* Left entrance gatehouse & portcullis (cols 0..1) */
    for (int ty = 2; ty <= 11; ty++) {
        room->fg_layer.cells[ty * w + 0] = SOTN_CELL(SOTN_T_STONE_WALL, SOTN_CLUT_STONE, 0, 1);
        room->coll[ty * w + 0] = SOTN_COLL_SOLID;
        room->coll[ty * w + 1] = SOTN_COLL_SOLID; /* closed gate wall */
    }
    /* Portcullis arch frame at col 1..2 */
    room->fg_layer.cells[2 * w + 1] = SOTN_CELL(SOTN_T_ARCH_TOP, SOTN_CLUT_STONE, 0, 1);
    room->fg_layer.cells[2 * w + 2] = SOTN_CELL(SOTN_T_ARCH_L, SOTN_CLUT_STONE, 0, 0);

    /* Screen 1 elevated stone dais ledge (cols 20..25, row 9 -> y = 144) */
    for (int tx = 20; tx <= 25; tx++) {
        room->fg_layer.cells[9 * w + tx] = SOTN_CELL(SOTN_T_DAIS_STEP, SOTN_CLUT_STONE, 0, 0);
        room->coll[9 * w + tx] = SOTN_COLL_ONEWAY;
    }

    /* Screen 2 inner castle double door boundary (cols 46..47) */
    for (int ty = 2; ty <= 11; ty++) {
        room->fg_layer.cells[ty * w + 46] = SOTN_CELL(SOTN_T_INNER_DOOR, SOTN_CLUT_IRON, 0, 1);
        room->fg_layer.cells[ty * w + 47] = SOTN_CELL(SOTN_T_STONE_WALL, SOTN_CLUT_STONE, 0, 1);
        room->coll[ty * w + 46] = SOTN_COLL_SOLID;
        room->coll[ty * w + 47] = SOTN_COLL_SOLID;
    }
}

void sotn_assets_init_fallback(sotn_vdp_t *vdp, sotn_room_t *room)
{
    sotn_vdp_init(vdp);
    build_cluts(vdp);
    build_tiles(vdp);
    build_sprites(vdp);
    build_no3_room(room);
    vdp->assets_from_pak = 0;
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int sotn_assets_load_pak_mem(sotn_vdp_t *vdp, sotn_room_t *room, const uint8_t *buf, size_t len)
{
    if (!vdp || !room || !buf || len < sizeof(sotn_pak_hdr_t)) return -1;

    if (buf[0] != SOTN_PAK_MAGIC0 || buf[1] != SOTN_PAK_MAGIC1 ||
        buf[2] != SOTN_PAK_MAGIC2 || buf[3] != SOTN_PAK_MAGIC3) {
        return -2;
    }

    uint16_t version   = rd16(buf + 4);
    uint16_t flags     = rd16(buf + 6);
    uint16_t num_cluts = rd16(buf + 8);
    uint16_t num_tiles = rd16(buf + 10);
    uint32_t spr_bytes = rd32(buf + 12);
    uint16_t room_w    = rd16(buf + 16);
    uint16_t room_h    = rd16(buf + 18);
    uint32_t want_crc  = rd32(buf + 20);

    if (version != SOTN_PAK_VERSION) return -3;
    if (num_cluts > SOTN_MAX_CLUTS || num_tiles > SOTN_MAX_TILES) return -4;
    if (spr_bytes > SOTN_SPR_VRAM_SIZE) return -5;
    if ((flags & SOTN_PAK_HAS_ROOM) &&
        (room_w == 0 || room_h == 0 || room_w > SOTN_MAP_MAX_W || room_h > SOTN_MAP_MAX_H)) {
        return -6;
    }

    size_t payload_len = len - sizeof(sotn_pak_hdr_t);
    const uint8_t *payload = buf + sizeof(sotn_pak_hdr_t);
    if (sotn_crc32(payload, payload_len) != want_crc) return -7;

    size_t need = 0;
    if (flags & SOTN_PAK_HAS_CLUTS) need += (size_t)num_cluts * 16u * 2u;
    if (flags & SOTN_PAK_HAS_TILES) need += (size_t)num_tiles * SOTN_TILE_BYTES;
    if (flags & SOTN_PAK_HAS_SPR)   need += (size_t)spr_bytes;
    if (flags & SOTN_PAK_HAS_ROOM)  need += (size_t)room_w * room_h * (2u + 2u + 1u);
    if (need > payload_len) return -8;

    size_t off = 0;
    if (flags & SOTN_PAK_HAS_CLUTS) {
        for (uint16_t c = 0; c < num_cluts; c++) {
            uint16_t stp = 0;
            for (int i = 0; i < 16; i++) {
                uint16_t bgr = rd16(payload + off);
                off += 2;
                vdp->clut[c][i] = sotn_bgr555_to_rgb565(bgr);
                if (bgr & 0x8000u) stp |= (uint16_t)(1u << i);
            }
            vdp->clut_stp[c] = stp;
        }
    }
    if (flags & SOTN_PAK_HAS_TILES) {
        for (uint16_t t = 0; t < num_tiles; t++) {
            memcpy(vdp->tiles[t], payload + off, SOTN_TILE_BYTES);
            off += SOTN_TILE_BYTES;
        }
    }
    if (flags & SOTN_PAK_HAS_SPR) {
        memcpy(vdp->spr_vram, payload + off, spr_bytes);
        off += spr_bytes;
    }
    if (flags & SOTN_PAK_HAS_ROOM) {
        room->w_tiles = room_w;
        room->h_tiles = room_h;
        room->bg_layer.w_tiles = room_w;
        room->bg_layer.h_tiles = room_h;
        room->fg_layer.w_tiles = room_w;
        room->fg_layer.h_tiles = room_h;
        int cells = room_w * room_h;
        for (int i = 0; i < cells; i++) { room->bg_layer.cells[i] = rd16(payload + off); off += 2; }
        for (int i = 0; i < cells; i++) { room->fg_layer.cells[i] = rd16(payload + off); off += 2; }
        memcpy(room->coll, payload + off, (size_t)cells);
    }

    vdp->assets_from_pak = 1;
    return 0;
}
