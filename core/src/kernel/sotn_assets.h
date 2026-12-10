/*
 * sotn_assets.h - SOTN NO3/Alucard asset definitions, pak loader, and fallback art
 */
#ifndef SOTN_ASSETS_H
#define SOTN_ASSETS_H

#include "sotn_vdp.h"
#include <stddef.h>

#define SOTN_COLL_EMPTY   0u
#define SOTN_COLL_SOLID   1u
#define SOTN_COLL_ONEWAY  2u

/* CLUT slots */
#define SOTN_CLUT_STONE     0u
#define SOTN_CLUT_MOON      1u
#define SOTN_CLUT_FOREST    2u
#define SOTN_CLUT_IRON      3u
#define SOTN_CLUT_ALUCARD   4u
#define SOTN_CLUT_AFTERIMG  5u
#define SOTN_CLUT_FIRE      6u
#define SOTN_CLUT_SLASH     7u

/* Tile IDs (16x16 4bpp) */
enum {
    SOTN_T_EMPTY = 0,
    SOTN_T_STONE_WALL,
    SOTN_T_BG_BRICK,
    SOTN_T_FLOOR_TOP,
    SOTN_T_FLOOR_SUB,
    SOTN_T_CEIL_VAULT,
    SOTN_T_PILLAR_MID,
    SOTN_T_PILLAR_TOP,
    SOTN_T_PILLAR_BOT,
    SOTN_T_ARCH_L,
    SOTN_T_ARCH_TOP,
    SOTN_T_WINDOW_GRILLE,
    SOTN_T_GATE_BARS,
    SOTN_T_GATE_SPIKE,
    SOTN_T_DAIS_STEP,
    SOTN_T_INNER_DOOR,
    SOTN_T_FOREST_CANOPY,
    SOTN_T_TREE_TRUNK,
    SOTN_T_TREE_BRANCH,
    SOTN_T_FOREST_FLOOR,
    SOTN_T_CASTLE_SPIRE,
    SOTN_T_CASTLE_WALL,
    SOTN_T_DRAWBRIDGE,
    SOTN_T_COUNT
};

/* Alucard 32x48 sprite frame slots */
enum {
    ALU_IDLE_0 = 0,
    ALU_IDLE_1,
    ALU_RUN_0,
    ALU_RUN_1,
    ALU_RUN_2,
    ALU_RUN_3,
    ALU_JUMP,
    ALU_FALL,
    ALU_CROUCH,
    ALU_SLASH_0,
    ALU_SLASH_1,
    ALU_CROUCH_SLASH,
    ALU_BACKDASH,
    ALU_LAND
};

typedef struct {
    sotn_layer_t bg_layer;
    sotn_layer_t fg_layer;
    uint8_t      coll[SOTN_MAP_MAX_W * SOTN_MAP_MAX_H];
    int          w_tiles;
    int          h_tiles;
} sotn_room_t;

/* Pak binary format (little-endian): /sotn/no3_slice.pak */
#define SOTN_PAK_MAGIC0 'S'
#define SOTN_PAK_MAGIC1 'O'
#define SOTN_PAK_MAGIC2 'T'
#define SOTN_PAK_MAGIC3 'N'
#define SOTN_PAK_VERSION 1u

#define SOTN_PAK_HAS_CLUTS (1u << 0)
#define SOTN_PAK_HAS_TILES (1u << 1)
#define SOTN_PAK_HAS_SPR   (1u << 2)
#define SOTN_PAK_HAS_ROOM  (1u << 3)

typedef struct __attribute__((packed)) {
    uint8_t  magic[4];   /* "SOTN" */
    uint16_t version;    /* 1 */
    uint16_t flags;      /* SOTN_PAK_HAS_* */
    uint16_t num_cluts;  /* 0..32 (16 uint16 BGR555 entries each) */
    uint16_t num_tiles;  /* 0..512 (128 bytes each) */
    uint32_t spr_bytes;  /* 0..32768 (raw 4bpp sprite VRAM bytes) */
    uint16_t room_w;     /* room width in tiles (<= 64) */
    uint16_t room_h;     /* room height in tiles (<= 16) */
    uint32_t crc32;      /* IEEE 802.3 CRC32 over payload bytes after header */
} sotn_pak_hdr_t;

void sotn_assets_init_fallback(sotn_vdp_t *vdp, sotn_room_t *room);
int  sotn_assets_load_pak_mem(sotn_vdp_t *vdp, sotn_room_t *room, const uint8_t *buf, size_t len);
uint32_t sotn_crc32(const uint8_t *data, size_t len);

#endif
