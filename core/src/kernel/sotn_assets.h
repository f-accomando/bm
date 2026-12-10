/*
 * sotn_assets.h - SOTN v2 PS1 asset pack loader (SLES-00524 / SLUS-00067) & fallback
 */
#ifndef SOTN_ASSETS_H
#define SOTN_ASSETS_H

#include "sotn_vdp.h"
#include <stddef.h>

#define SOTN_CLUT_ALUCARD    240u
#define SOTN_CLUT_AFTERIMG   241u
#define SOTN_CLUT_SLASH      242u
#define SOTN_CLUT_FIRE       243u
#define SOTN_CLUT_HUD        244u
#define SOTN_CLUT_HEART      245u
#define SOTN_CLUT_UIFRAME    246u

/* Canonical 32 Alucard slots packed in SOTN v2 (from BIN/ARC_F.BIN) */
enum {
    ALU_SLOT_IDLE_0 = 0,
    ALU_SLOT_IDLE_1 = 1,
    ALU_SLOT_RUN_0  = 2,  /* 2..11: 10-frame sprint cycle */
    ALU_SLOT_JUMP_0 = 12, /* 12..15 */
    ALU_SLOT_FALL_0 = 16, /* 16..19 */
    ALU_SLOT_LAND_0 = 20, /* 20..21 */
    ALU_SLOT_CROUCH_0 = 22,
    ALU_SLOT_CROUCH_1 = 23,
    ALU_SLOT_SLASH_0  = 24, /* 24..26 */
    ALU_SLOT_CSLASH_0 = 27, /* 27..28 */
    ALU_SLOT_BACKDASH_0 = 29 /* 29..31 */
};

/* Room dimensions matching SLES-00524 NO3.BIN */
#define SOTN_R18_W  288
#define SOTN_R18_H  16
#define SOTN_R20_W  16
#define SOTN_R20_H  16
#define SOTN_R0_W   32
#define SOTN_R0_H   48
#define SOTN_R2_W   112
#define SOTN_R2_H   16
#define SOTN_BG_W   16
#define SOTN_BG_H   16

typedef struct {
    uint16_t room18_fg[SOTN_R18_W * SOTN_R18_H];
    uint16_t room18_bg[SOTN_BG_W * SOTN_BG_H];
    uint16_t room20_fg[SOTN_R20_W * SOTN_R20_H];
    uint16_t room0_fg[SOTN_R0_W * SOTN_R0_H];
    uint16_t room0_bg[SOTN_BG_W * SOTN_BG_H];
    uint16_t room2_fg[SOTN_R2_W * SOTN_R2_H];
    uint16_t room2_bg[SOTN_BG_W * SOTN_BG_H];
} sotn_world_t;

#define SOTN_PAK_MAGIC0   'S'
#define SOTN_PAK_MAGIC1   'O'
#define SOTN_PAK_MAGIC2   'T'
#define SOTN_PAK_MAGIC3   'N'
#define SOTN_PAK_VER_V2   2u

#define SOTN_PAK2_FNO3    (1u << 0)
#define SOTN_PAK2_CLUTS   (1u << 1)
#define SOTN_PAK2_TILEDEF (1u << 2)
#define SOTN_PAK2_ROOMS   (1u << 3)
#define SOTN_PAK2_ARCF    (1u << 4)
#define SOTN_PAK2_HUD     (1u << 5)

typedef struct __attribute__((packed)) {
    uint8_t  magic[4];
    uint16_t version;        /* 2 */
    uint16_t flags;          /* SOTN_PAK2_* */
    uint32_t fno3_bytes;     /* 262144 */
    uint16_t num_cluts;      /* 256 */
    uint16_t num_tiledefs;   /* 2048 */
    uint16_t num_rooms;      /* 4 */
    uint16_t num_arc_frames; /* <= 64 */
    uint32_t arc_pix_bytes;  /* <= 65536 */
    uint32_t hud_bytes;      /* <= 32768 */
    uint32_t crc32;
} sotn_pak2_hdr_t;

typedef struct __attribute__((packed)) {
    uint16_t room_id;
    uint16_t fg_w;
    uint16_t fg_h;
    uint16_t bg_w;
    uint16_t bg_h;
    uint16_t reserved;
} sotn_pak2_room_hdr_t;

void sotn_assets_init_fallback(sotn_vdp_t *vdp, sotn_world_t *world);
int  sotn_assets_load_pak2_mem(sotn_vdp_t *vdp, sotn_world_t *world, const uint8_t *buf, size_t len);
uint32_t sotn_crc32(const uint8_t *data, size_t len);

#endif
