/*
 * sotn_assets.c - SOTN v2 PS1 pak loader & clean-room fallback VRAM initializer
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

static inline void sub_pset(sotn_vdp_t *vdp, int sub, int x, int y, uint8_t c)
{
    if ((unsigned)x >= 128u || (unsigned)y >= 128u) return;
    uint32_t off = (uint32_t)sub * SOTN_SUBPAGE_BYTES + (uint32_t)y * SOTN_SUBPAGE_STRIDE + (uint32_t)(x >> 1);
    if (x & 1) vdp->fno3_vram[off] = (uint8_t)((vdp->fno3_vram[off] & 0x0Fu) | ((c & 0x0Fu) << 4));
    else       vdp->fno3_vram[off] = (uint8_t)((vdp->fno3_vram[off] & 0xF0u) | (c & 0x0Fu));
}

static void sub_rect(sotn_vdp_t *vdp, int sub, int x0, int y0, int w, int h, uint8_t c)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            sub_pset(vdp, sub, x0 + x, y0 + y, c);
}

static inline void arc_pset(uint8_t *buf, int w, int x, int y, uint8_t c)
{
    int idx = y * w + x;
    if (idx & 1) buf[idx >> 1] = (uint8_t)((buf[idx >> 1] & 0x0Fu) | ((c & 0x0Fu) << 4));
    else         buf[idx >> 1] = (uint8_t)((buf[idx >> 1] & 0xF0u) | (c & 0x0Fu));
}

/* Populate minimal clean-room fallback into the exact same SOTN v2 PS1 VRAM layout */
void sotn_assets_init_fallback(sotn_vdp_t *vdp, sotn_world_t *world)
{
    sotn_vdp_init(vdp);
    memset(world, 0, sizeof(*world));

    /* CLUT 0: Stone, CLUT 1: Forest, CLUT 240: Alucard, CLUT 241: Afterimage, CLUT 242..245: FX/HUD */
    vdp->clut[0][1] = sotn_rgb565(18, 18, 28);
    vdp->clut[0][2] = sotn_rgb565(42, 46, 66);
    vdp->clut[0][3] = sotn_rgb565(78, 84, 112);
    vdp->clut[0][4] = sotn_rgb565(126, 132, 160);
    vdp->clut[0][5] = sotn_rgb565(44, 82, 54);

    vdp->clut[1][1] = sotn_rgb565(12, 16, 24);
    vdp->clut[1][2] = sotn_rgb565(28, 44, 48);
    vdp->clut[1][3] = sotn_rgb565(56, 78, 72);

    vdp->clut[SOTN_CLUT_ALUCARD][1]  = sotn_rgb565(12, 12, 18);
    vdp->clut[SOTN_CLUT_ALUCARD][2]  = sotn_rgb565(36, 42, 58);
    vdp->clut[SOTN_CLUT_ALUCARD][3]  = sotn_rgb565(64, 70, 92);
    vdp->clut[SOTN_CLUT_ALUCARD][9]  = sotn_rgb565(176, 32, 44);
    vdp->clut[SOTN_CLUT_ALUCARD][10] = sotn_rgb565(212, 174, 72);
    vdp->clut[SOTN_CLUT_ALUCARD][14] = sotn_rgb565(220, 224, 240);
    vdp->clut[SOTN_CLUT_ALUCARD][15] = sotn_rgb565(244, 240, 232);

    for (int i = 1; i < 16; i++) {
        vdp->clut[SOTN_CLUT_AFTERIMG][i] = sotn_rgb565((uint8_t)(8 + i * 4), (uint8_t)(24 + i * 9), (uint8_t)(64 + i * 11));
        vdp->clut[SOTN_CLUT_SLASH][i]    = sotn_rgb565((uint8_t)(40 + i * 12), (uint8_t)(90 + i * 10), 255);
        vdp->clut[SOTN_CLUT_FIRE][i]     = sotn_rgb565(255, (uint8_t)(40 + i * 13), (uint8_t)(i * 8));
        vdp->clut[SOTN_CLUT_HEART][i]    = sotn_rgb565((uint8_t)(120 + i * 8), (uint8_t)(20 + i * 8), (uint8_t)(40 + i * 8));
        vdp->clut[SOTN_CLUT_HUD][i]      = sotn_rgb565((uint8_t)(80 + i * 11), (uint8_t)(72 + i * 10), (uint8_t)(40 + i * 8));
    }

    /* Fallback tile 1 (stone), tile 2 (floor), tile 3 (forest) in subpage 0 */
    sub_rect(vdp, 0, 16, 0, 16, 16, 2);
    sub_rect(vdp, 0, 17, 1, 14, 6, 3);
    sub_rect(vdp, 0, 32, 0, 16, 16, 2);
    sub_rect(vdp, 0, 32, 0, 16, 3, 4);
    sub_rect(vdp, 0, 48, 0, 16, 16, 1);
    sub_rect(vdp, 0, 48, 0, 16, 3, 3);

    vdp->tile_page[1] = 0; vdp->tile_index[1] = 1; vdp->tile_clut[1] = 0; vdp->tile_coll[1] = 0x03;
    vdp->tile_page[2] = 0; vdp->tile_index[2] = 2; vdp->tile_clut[2] = 0; vdp->tile_coll[2] = 0x03;
    vdp->tile_page[3] = 0; vdp->tile_index[3] = 3; vdp->tile_clut[3] = 1; vdp->tile_coll[3] = 0x03;

    /* Populate fallback rooms matching real NO3 dimensions */
    for (int tx = 0; tx < SOTN_R18_W; tx++) {
        if (tx < 264 || tx >= 282) {
            world->room18_fg[10 * SOTN_R18_W + tx] = 3;
            for (int r = 11; r < SOTN_R18_H; r++) world->room18_fg[r * SOTN_R18_W + tx] = 1;
        }
    }
    for (int ty = 0; ty < SOTN_R0_H; ty++) {
        for (int tx = 0; tx < SOTN_R0_W; tx++) {
            if (tx == 4 || tx == 5 || (tx >= 29 && ty < 38)) {
                world->room0_fg[ty * SOTN_R0_W + tx] = 1;
            } else if (ty >= 42) {
                world->room0_fg[ty * SOTN_R0_W + tx] = (ty == 42) ? 2 : 1;
            }
        }
    }
    for (int tx = 0; tx < SOTN_R2_W; tx++) {
        world->room2_fg[0 * SOTN_R2_W + tx]  = 1;
        world->room2_fg[13 * SOTN_R2_W + tx] = 2;
        world->room2_fg[14 * SOTN_R2_W + tx] = 1;
        world->room2_fg[15 * SOTN_R2_W + tx] = 1;
        if (tx >= SOTN_R2_W - 2) {
            for (int ty = 1; ty < 13; ty++) world->room2_fg[ty * SOTN_R2_W + tx] = 1;
        }
    }

    /* Fallback 32 Alucard frames (24x44) */
    vdp->num_arc_frames = 32;
    for (int f = 0; f < 32; f++) {
        uint32_t off = (uint32_t)f * (24u * 44u / 2u);
        vdp->arc_frames[f].data_off = off;
        vdp->arc_frames[f].w = 24;
        vdp->arc_frames[f].h = 44;
        vdp->arc_frames[f].ox = 0;
        vdp->arc_frames[f].oy = 0;
        uint8_t *p = &vdp->arc_pix[off];
        int top = (f == 22 || f == 23 || f == 27 || f == 28) ? 16 : 2;
        for (int y = top; y < 43; y++) {
            for (int x = 7; x < 17; x++) {
                uint8_t c = (y < top + 7) ? 14 : ((x < 10) ? 9 : 2);
                arc_pset(p, 24, x, y, c);
            }
        }
    }
    vdp->pak_v2_loaded = 0;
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

int sotn_assets_load_pak2_mem(sotn_vdp_t *vdp, sotn_world_t *world, const uint8_t *buf, size_t len)
{
    if (!vdp || !world || !buf || len < sizeof(sotn_pak2_hdr_t)) return -1;
    if (buf[0] != SOTN_PAK_MAGIC0 || buf[1] != SOTN_PAK_MAGIC1 ||
        buf[2] != SOTN_PAK_MAGIC2 || buf[3] != SOTN_PAK_MAGIC3) return -2;

    uint16_t version        = rd16(buf + 4);
    uint16_t flags          = rd16(buf + 6);
    uint32_t fno3_bytes     = rd32(buf + 8);
    uint16_t num_cluts      = rd16(buf + 12);
    uint16_t num_tiledefs   = rd16(buf + 14);
    uint16_t num_rooms      = rd16(buf + 16);
    uint16_t num_arc_frames = rd16(buf + 18);
    uint32_t arc_pix_bytes  = rd32(buf + 20);
    uint32_t hud_bytes      = rd32(buf + 24);
    uint32_t want_crc       = rd32(buf + 28);

    if (version != SOTN_PAK_VER_V2) return -3;
    if (fno3_bytes > SOTN_FNO3_BYTES || num_cluts > SOTN_MAX_CLUTS ||
        num_tiledefs > SOTN_NUM_TILEDEFS || num_arc_frames > SOTN_MAX_ARC_FRAMES ||
        arc_pix_bytes > SOTN_ARC_PIX_MAX || hud_bytes > SOTN_HUD_VRAM_BYTES) {
        return -4;
    }

    size_t payload_len = len - sizeof(sotn_pak2_hdr_t);
    const uint8_t *payload = buf + sizeof(sotn_pak2_hdr_t);
    if (sotn_crc32(payload, payload_len) != want_crc) return -5;

    size_t off = 0;
    if (flags & SOTN_PAK2_FNO3) {
        if (off + fno3_bytes > payload_len) return -6;
        memcpy(vdp->fno3_vram, payload + off, fno3_bytes);
        off += fno3_bytes;
    }
    if (flags & SOTN_PAK2_CLUTS) {
        size_t need = (size_t)num_cluts * 16u * 2u;
        if (off + need > payload_len) return -7;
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
    if (flags & SOTN_PAK2_TILEDEF) {
        size_t need = (size_t)num_tiledefs * 4u;
        if (off + need > payload_len) return -8;
        memcpy(vdp->tile_page,  payload + off, num_tiledefs); off += num_tiledefs;
        memcpy(vdp->tile_index, payload + off, num_tiledefs); off += num_tiledefs;
        memcpy(vdp->tile_clut,  payload + off, num_tiledefs); off += num_tiledefs;
        memcpy(vdp->tile_coll,  payload + off, num_tiledefs); off += num_tiledefs;
    }
    if (flags & SOTN_PAK2_ROOMS) {
        for (uint16_t r = 0; r < num_rooms; r++) {
            if (off + sizeof(sotn_pak2_room_hdr_t) > payload_len) return -9;
            uint16_t rid = rd16(payload + off + 0);
            uint16_t fw  = rd16(payload + off + 2);
            uint16_t fh  = rd16(payload + off + 4);
            uint16_t bw  = rd16(payload + off + 6);
            uint16_t bh  = rd16(payload + off + 8);
            off += sizeof(sotn_pak2_room_hdr_t);

            size_t fg_bytes = (size_t)fw * fh * 2u;
            size_t bg_bytes = (size_t)bw * bh * 2u;
            if (off + fg_bytes + bg_bytes > payload_len) return -10;

            uint16_t *fg_dst = NULL, *bg_dst = NULL;
            int fg_cap = 0, bg_cap = 0;
            if (rid == 18) {
                fg_dst = world->room18_fg; fg_cap = SOTN_R18_W * SOTN_R18_H;
                bg_dst = world->room18_bg; bg_cap = SOTN_BG_W * SOTN_BG_H;
            } else if (rid == 20) {
                fg_dst = world->room20_fg; fg_cap = SOTN_R20_W * SOTN_R20_H;
            } else if (rid == 0) {
                fg_dst = world->room0_fg;  fg_cap = SOTN_R0_W * SOTN_R0_H;
                bg_dst = world->room0_bg;  bg_cap = SOTN_BG_W * SOTN_BG_H;
            } else if (rid == 2) {
                fg_dst = world->room2_fg;  fg_cap = SOTN_R2_W * SOTN_R2_H;
                bg_dst = world->room2_bg;  bg_cap = SOTN_BG_W * SOTN_BG_H;
            }

            int fg_cnt = fw * fh;
            for (int i = 0; i < fg_cnt; i++) {
                uint16_t cell = rd16(payload + off + (size_t)i * 2u);
                if (fg_dst && i < fg_cap) fg_dst[i] = cell;
            }
            off += fg_bytes;

            int bg_cnt = bw * bh;
            for (int i = 0; i < bg_cnt; i++) {
                uint16_t cell = rd16(payload + off + (size_t)i * 2u);
                if (bg_dst && i < bg_cap) bg_dst[i] = cell;
            }
            off += bg_bytes;
        }
    }
    if (flags & SOTN_PAK2_ARCF) {
        size_t meta_bytes = (size_t)num_arc_frames * sizeof(sotn_arc_frame_t);
        if (off + meta_bytes + arc_pix_bytes > payload_len) return -11;
        for (uint16_t i = 0; i < num_arc_frames; i++) {
            vdp->arc_frames[i].data_off = rd32(payload + off + 0);
            vdp->arc_frames[i].w        = payload[off + 4];
            vdp->arc_frames[i].h        = payload[off + 5];
            vdp->arc_frames[i].ox       = (int8_t)payload[off + 6];
            vdp->arc_frames[i].oy       = (int8_t)payload[off + 7];
            off += sizeof(sotn_arc_frame_t);
        }
        vdp->num_arc_frames = num_arc_frames;
        memcpy(vdp->arc_pix, payload + off, arc_pix_bytes);
        off += arc_pix_bytes;
    }
    if ((flags & SOTN_PAK2_HUD) && hud_bytes > 0) {
        if (off + hud_bytes > payload_len) return -12;
        memcpy(vdp->hud_vram, payload + off, hud_bytes);
        off += hud_bytes;
    }

    /* Keep pure cyan-blue gradient for Alucard's translucent afterimages (PS1 ABR=1) */
    vdp->clut[SOTN_CLUT_AFTERIMG][0] = 0x0000;
    for (int i = 1; i < 16; i++) {
        vdp->clut[SOTN_CLUT_AFTERIMG][i] = sotn_rgb565((uint8_t)(4 + i * 3), (uint8_t)(16 + i * 8), (uint8_t)(44 + i * 11));
    }

    vdp->pak_v2_loaded = 1;
    return 0;
}
