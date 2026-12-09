/*
 * nes_entities.c - Authentic SMB1 Enemies, Power-Ups & Metasprite Renderer
 *
 * Didactic note:
 *   All sprite CHR tile indices below are taken directly from prg.bin's
 *   EnemyGraphicsTable ($E744-$E7ED) and verified against the CHR-ROM sheet.
 *   Each enemy stays dormant (`spawned = 0`) until the camera scrolls within
 *   16 pixels of its world X coordinate, matching SMB1's scroll-driven spawning.
 */

#include "nes_entities.h"
#include "audio/audio.h"
#include <string.h>

static void add_entity_sub(nes_entity_mgr_t *mgr, uint8_t type, uint8_t subtype,
                           int wx, int wy, int32_t vx, int32_t vy, uint8_t spawned)
{
    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        if (!mgr->list[i].active) {
            mgr->list[i] = (nes_entity_t){
                .type = type,
                .subtype = subtype,
                .active = 1,
                .spawned = spawned,
                .squished = 0,
                .timer = 0,
                .pos_x = wx << 8,
                .pos_y = wy << 8,
                .vel_x = vx,
                .vel_y = vy
            };
            return;
        }
    }
}

static void add_entity(nes_entity_mgr_t *mgr, uint8_t type, int wx, int wy,
                       int32_t vx, uint8_t spawned)
{
    add_entity_sub(mgr, type, 0, wx, wy, vx, (type == ENT_COIN_POP) ? -(0x0300) : 0, spawned);
}

void nes_entities_init_stage(nes_entity_mgr_t *mgr, const uint8_t *enemy_data,
                             nes_area_type_t area_type)
{
    memset(mgr, 0, sizeof(*mgr));
    (void)area_type;

    /* Decode authentic SMB1 enemy_data bytes (terminated by 0xFF) */
    int page = 0;
    const uint8_t *p = enemy_data;
    while (p && *p != 0xFF) {
        uint8_t b0 = *p++;
        if ((b0 & 0x0F) == 0x0F) {
            if (*p == 0xFF) break;
            page = (*p++) & 0x1F;
            continue;
        }
        if ((b0 & 0x0F) == 0x0E) {
            /* 3-byte sub-area / pipe warp pointer: byte 1 bit 7 advances page! */
            if (*p != 0xFF) { if ((*p++) & 0x80) page++; }
            if (*p != 0xFF) p++;
            continue;
        }
        if (*p == 0xFF) break;
        uint8_t b1 = *p++;
        int x_in_page = (b0 >> 4) & 0x0F;
        int y_row = b0 & 0x0F;
        if (b1 & 0x80) page++;
        uint8_t eid = b1 & 0x3F;

        int wx = (page * 16 + x_in_page) * 16;
        int wy = (y_row < 13) ? (y_row * 16 + 32) : 192;
        if (wy > 192) wy = 192;

        if (eid == 0x06) {
            add_entity(mgr, ENT_GOOMBA, wx, wy, -0x0080, 0);
        } else if (eid == 0x37 || eid == 0x39) {
            /* Pair of Goombas spaced 24 px apart */
            add_entity(mgr, ENT_GOOMBA, wx, wy, -0x0080, 0);
            add_entity(mgr, ENT_GOOMBA, wx + 24, wy, -0x0080, 0);
        } else if (eid == 0x38 || eid == 0x3A) {
            /* Trio of Goombas spaced 24 px apart */
            add_entity(mgr, ENT_GOOMBA, wx, wy, -0x0080, 0);
            add_entity(mgr, ENT_GOOMBA, wx + 24, wy, -0x0080, 0);
            add_entity(mgr, ENT_GOOMBA, wx + 48, wy, -0x0080, 0);
        } else if (eid == 0x00 || eid == 0x04) {
            add_entity(mgr, ENT_KOOPA, wx, wy, -0x0080, 0);
        } else if (eid == 0x01 || eid == 0x03) {
            add_entity(mgr, ENT_KOOPA_RED, wx, wy, -0x0080, 0);
        } else if (eid == 0x3B) {
            add_entity(mgr, ENT_KOOPA, wx, wy, -0x0080, 0);
            add_entity(mgr, ENT_KOOPA, wx + 24, wy, -0x0080, 0);
        } else if (eid == 0x3C) {
            add_entity(mgr, ENT_KOOPA, wx, wy, -0x0080, 0);
            add_entity(mgr, ENT_KOOPA, wx + 24, wy, -0x0080, 0);
            add_entity(mgr, ENT_KOOPA, wx + 48, wy, -0x0080, 0);
        } else if (eid == 0x02) {
            add_entity(mgr, ENT_BUZZY, wx, wy, -0x0080, 0);
        } else if (eid == 0x09 || eid == 0x0E || eid == 0x0F || eid == 0x10) {
            add_entity(mgr, ENT_PARATROOPA, wx, wy, -0x0080, 0);
        } else if (eid == 0x05) {
            add_entity(mgr, ENT_HAMMER_BRO, wx, wy, -0x0060, 0);
        } else if (eid == 0x07) {
            add_entity(mgr, ENT_BLOOPER, wx, wy, -0x0060, 0);
        } else if (eid == 0x08) {
            add_entity(mgr, ENT_BULLET, wx, wy, -0x0180, 0);
        } else if (eid == 0x0A || eid == 0x0B || eid == 0x14) {
            int32_t cvx = (eid == 0x0A) ? -0x00A0 : (eid == 0x14 ? -0x00C0 : -0x0060);
            add_entity_sub(mgr, ENT_CHEEP, eid, wx, (eid == 0x14) ? 224 : wy, cvx, (eid == 0x14) ? -(0x03C0) : 0, 0);
        } else if (eid == 0x0C) {
            add_entity(mgr, ENT_PODOBOO, wx, 216, 0, 0);
        } else if (eid == 0x0D) {
            add_entity(mgr, ENT_PIRANHA, wx, wy, 0, 0);
        } else if (eid == 0x11) {
            add_entity(mgr, ENT_LAKITU, wx, 56, 0x0080, 0);
        } else if (eid == 0x12) {
            add_entity(mgr, ENT_SPINY, wx, wy, -0x0080, 0);
        } else if (eid >= 0x1B && eid <= 0x22) {
            add_entity_sub(mgr, ENT_FIREBAR, eid, wx, wy, 0, 0, 0);
        } else if (eid >= 0x24 && eid <= 0x2A) {
            int vert = (eid == 0x25 || eid == 0x26 || eid == 0x27);
            add_entity_sub(mgr, ENT_PLATFORM, eid, wx, wy, vert ? 0 : 0x0060, vert ? 0x0060 : 0, 0);
        } else if (eid == 0x2D) {
            add_entity(mgr, ENT_BOWSER, wx, 152, -0x0040, 0);
        } else if (eid == 0x2F) {
            add_entity(mgr, ENT_SPRING, wx, 192, 0, 0);
        }
    }
}

void nes_entities_spawn_powerup(nes_entity_mgr_t *mgr, int col, int row, int power_kind)
{
    int wx = col * 16;
    int wy = row * 16 + 32 - 16;
    uint8_t type = ENT_COIN_POP;
    int32_t vx = 0;
    if (power_kind == 1)      { type = ENT_MUSHROOM;   vx = 0x00A0; }
    else if (power_kind == 2) { type = ENT_FIREFLOWER; vx = 0; }
    else if (power_kind == 3) { type = ENT_STAR;       vx = 0x00C0; }
    else if (power_kind == 4) { type = ENT_1UP;        vx = 0x00A0; }
    add_entity(mgr, type, wx, wy, vx, 1);
}

void nes_entities_spawn_fireball(nes_entity_mgr_t *mgr, int wx, int wy, int facing_left)
{
    add_entity(mgr, ENT_FIREBALL, wx, wy, facing_left ? -0x0380 : 0x0380, 1);
}

void nes_entities_spawn_brick_debris(nes_entity_mgr_t *mgr, int col, int row)
{
    int wx = col * 16 + 4;
    int wy = row * 16 + 32;
    static const int32_t vxs[4] = { -0x0120, 0x0120, -0x00C0, 0x00C0 };
    static const int32_t vys[4] = { -0x0380, -0x0380, -0x0240, -0x0240 };
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < NES_MAX_ENEMIES; i++) {
            if (!mgr->list[i].active) {
                mgr->list[i] = (nes_entity_t){
                    .type = ENT_BRICK_DEBRIS, .active = 1, .spawned = 1,
                    .pos_x = wx << 8, .pos_y = (wy + (k >= 2 ? 8 : 0)) << 8,
                    .vel_x = vxs[k], .vel_y = vys[k]
                };
                break;
            }
        }
    }
}

void nes_entities_spawn_npc(nes_entity_mgr_t *mgr, int wx, int wy, int is_peach)
{
    add_entity_sub(mgr, ENT_TOAD_PEACH, (uint8_t)is_peach, wx, wy, 0, 0, 1);
}

void nes_entities_spawn_popup(nes_entity_mgr_t *mgr, int wx, int wy, uint16_t val)
{
    uint8_t code = 1; /* 100 */
    if (val == 1)         code = 0; /* 1UP */
    else if (val == 200)  code = 2;
    else if (val == 400)  code = 3;
    else if (val == 500)  code = 4;
    else if (val == 800)  code = 5;
    else if (val >= 1000) code = 6;
    add_entity_sub(mgr, ENT_SCORE_POPUP, code, wx, wy, 0, -(0x0080), 1);
}

/* 16-entry signed sin LUT scaled by 16 for Firebar rotation */
static const int8_t s_sin16[16] = {
    0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
};

static int is_walking_enemy(uint8_t t)
{
    return (t == ENT_GOOMBA || t == ENT_KOOPA || t == ENT_KOOPA_RED ||
            t == ENT_PARATROOPA || t == ENT_BUZZY || t == ENT_SHELL ||
            t == ENT_SPINY || t == ENT_HAMMER_BRO ||
            t == ENT_MUSHROOM || t == ENT_1UP || t == ENT_STAR);
}

void nes_entities_update(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                         int cam_x, int32_t *mario_x, int32_t *mario_y, int32_t *mario_vy,
                         int *on_ground, int *is_big, int is_crouching, int *star_timer,
                         uint32_t *score, uint32_t *coins, int *lives,
                         int *player_hurt)
{
    int mx = *mario_x >> 8;
    int my = *mario_y >> 8;
    int standing_big = (*is_big >= 1 && !is_crouching);
    int mario_dy = standing_big ? 24 : 14;
    int my_hit = standing_big ? (my - 8) : my;

    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        nes_entity_t *e = &mgr->list[i];
        if (!e->active) continue;

        int ex = e->pos_x >> 8;
        /* Camera-window spawning: keep dormant until entering right edge of screen */
        if (!e->spawned) {
            if (ex <= cam_x + NES_SCREEN_W + 16) e->spawned = 1;
            else continue;
        }
        /* Despawn far-left walking enemies that fell behind camera */
        if (ex < cam_x - 64 && e->type != ENT_PLATFORM && e->type != ENT_TOAD_PEACH) {
            e->active = 0;
            continue;
        }

        if (e->squished > 0) {
            if (--e->squished == 0) e->active = 0;
            continue;
        }

        if (e->type == ENT_COIN_POP) {
            e->vel_y += 0x0028;
            e->pos_y += e->vel_y;
            if (e->vel_y > 0x0200) e->active = 0;
            continue;
        }

        if (e->type == ENT_BRICK_DEBRIS) {
            e->vel_y += 0x0038;
            e->pos_x += e->vel_x;
            e->pos_y += e->vel_y;
            if ((e->pos_y >> 8) > 240) e->active = 0;
            continue;
        }

        if (e->type == ENT_SCORE_POPUP) {
            e->timer++;
            e->pos_y += e->vel_y;
            if (e->timer >= 36) e->active = 0;
            continue;
        }

        if (e->type == ENT_TOAD_PEACH) continue;

        if (e->type == ENT_PLATFORM) {
            e->timer++;
            int vert = (e->subtype == 0x25 || e->subtype == 0x26 || e->subtype == 0x27);
            if (e->subtype == 0x29) {
                /* Falling drop-platform when stepped on */
                if (e->vel_y > 0) e->pos_y += e->vel_y;
                if ((e->pos_y >> 8) > 240) { e->active = 0; continue; }
            } else if (vert) {
                if ((e->timer & 95) == 0) e->vel_y = -e->vel_y;
                e->pos_y += e->vel_y;
            } else {
                if ((e->timer & 63) == 0) e->vel_x = -e->vel_x;
                e->pos_x += e->vel_x;
            }
            int px = e->pos_x >> 8;
            int py = e->pos_y >> 8;
            if (*mario_vy >= 0 && mx + 12 > px && mx + 2 < px + 24 &&
                my + 16 >= py && my + 16 <= py + 10) {
                *mario_vy = 0;
                *mario_y = (py - 16) << 8;
                *mario_x += e->vel_x;
                *on_ground = 1;
                if (e->subtype == 0x29 && e->vel_y == 0) e->vel_y = 0x0100;
            }
            continue;
        }

        if (e->type == ENT_SPRING) {
            if (e->squished > 0) e->squished--;
            int sy = e->pos_y >> 8;
            if (nes_asm_aabb_overlap(mx, my_hit, ex, sy, 12, mario_dy) && *mario_vy >= 0) {
                e->squished = 8;
                *mario_vy = -(0x0580);
                *on_ground = 0;
                audio_note(0, 587.33f, 120, 1, 95);
            }
            continue;
        }

        if (e->type == ENT_FIREBAR) {
            int dir = (e->subtype == 0x1D || e->subtype == 0x1E) ? -1 : 1;
            int spd = (e->subtype == 0x1C || e->subtype == 0x1E) ? 2 : 1;
            int balls = (e->subtype >= 0x1F) ? 6 : 5;
            e->timer++;
            int angle = ((int)(e->timer >> 3) * spd * dir) & 15;
            int fy_base = e->pos_y >> 8;
            for (int k = 1; k < balls; k++) {
                int fx = ex + (s_sin16[(angle + 4) & 15] * k * 6) / 16;
                int fy = fy_base + (s_sin16[angle] * k * 6) / 16;
                if (nes_asm_aabb_overlap(mx, my_hit, fx, fy, 10, mario_dy)) {
                    if (*star_timer == 0) *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_PODOBOO) {
            e->vel_y += 0x0018;
            e->pos_y += e->vel_y;
            if ((e->pos_y >> 8) >= 224) {
                e->pos_y = 224 << 8;
                e->vel_y = -(0x0480);
            }
            if (nes_asm_aabb_overlap(mx, my_hit, ex, e->pos_y >> 8, 10, mario_dy)) {
                if (*star_timer == 0) *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_PIRANHA) {
            /* SMB1 Piranha Plant stays inside pipe when Mario is within 24 px */
            int dx_m = mx - ex;
            if (dx_m < 0) dx_m = -dx_m;
            int phase = (e->vel_y / 60) & 3;
            if (phase == 0 && dx_m < 24) continue;
            e->vel_y++;
            int dy = (phase == 1) ? -12 : (phase == 2 ? -12 : 8);
            int py = (e->pos_y >> 8) + dy;
            if (phase == 1 || phase == 2) {
                if (nes_asm_aabb_overlap(mx, my_hit, ex, py, 12, mario_dy)) {
                    if (*star_timer > 0) { e->active = 0; *score += 200; }
                    else *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_HAMMER) {
            e->vel_y += 0x0024;
            e->pos_x += e->vel_x;
            e->pos_y += e->vel_y;
            if ((e->pos_y >> 8) > 240) { e->active = 0; continue; }
            if (*star_timer == 0 && nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 10, mario_dy)) {
                *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BOWSER_FIRE) {
            e->pos_x += e->vel_x;
            if (*star_timer == 0 && nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 14, mario_dy)) {
                *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BULLET) {
            e->pos_x += e->vel_x;
            int ey = e->pos_y >> 8;
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, ey, 12, mario_dy)) {
                if (*star_timer > 0 || (*mario_vy > 0 && my + 12 <= ey + 8)) {
                    e->active = 0; *mario_vy = -(0x0240); *score += 200;
                } else {
                    *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_LAKITU) {
            e->vel_y++;
            e->pos_x = (mx + 48) << 8;
            if ((e->vel_y % 180) == 0) {
                add_entity(mgr, ENT_SPINY, e->pos_x >> 8, (e->pos_y >> 8) + 16, -0x0070, 1);
            }
            int ey = e->pos_y >> 8;
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, ey, 12, mario_dy)) {
                if (*star_timer > 0 || (*mario_vy > 0 && my + 12 <= ey + 8)) {
                    e->active = 0; *mario_vy = -(0x0240); *score += 800;
                } else {
                    *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_CHEEP) {
            e->timer++;
            e->pos_x += e->vel_x;
            if (e->subtype == 0x14) {
                /* Leaping Cheep-Cheep (2-3 / 7-3 bridge stages) */
                e->vel_y += 0x0018;
                e->pos_y += e->vel_y;
                if ((e->pos_y >> 8) > 236) {
                    e->pos_y = 228 << 8;
                    e->vel_y = -(0x03C0);
                }
                int ey = e->pos_y >> 8;
                if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, ey, 12, mario_dy)) {
                    if (*star_timer > 0 || (*mario_vy > 0 && my + 12 <= ey + 8)) {
                        e->active = 0; *mario_vy = -(0x0240); *score += 200;
                        nes_entities_spawn_popup(mgr, e->pos_x >> 8, ey, 200);
                    } else *player_hurt = 1;
                }
            } else {
                /* Underwater Cheep-Cheep gentle sine bob */
                e->pos_y += (s_sin16[(e->timer >> 3) & 15] << 2);
                if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 12, mario_dy)) {
                    if (*star_timer > 0) {
                        e->active = 0; *score += 200;
                        nes_entities_spawn_popup(mgr, e->pos_x >> 8, e->pos_y >> 8, 200);
                    } else *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_BLOOPER) {
            e->vel_y++;
            if ((e->vel_y & 31) == 0) {
                e->pos_x += (mx < ex) ? -(8 << 8) : (8 << 8);
                e->pos_y += (my < (e->pos_y >> 8)) ? -(10 << 8) : (6 << 8);
            }
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 12, mario_dy)) {
                if (*star_timer > 0) { e->active = 0; *score += 200; }
                else *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BOWSER) {
            e->vel_y++;
            if ((e->vel_y & 63) == 0) e->vel_x = -e->vel_x;
            if ((e->vel_y % 110) == 0) {
                add_entity(mgr, ENT_BOWSER_FIRE, (e->pos_x >> 8) - 8, (e->pos_y >> 8) + 8, -0x0180, 1);
            }
            e->pos_x += e->vel_x;
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 22, 24)) {
                if (*star_timer == 0) *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_FIREBALL) {
            e->vel_y += 0x0030;
            e->pos_x += e->vel_x;
            e->pos_y += e->vel_y;
            int fx = e->pos_x >> 8;
            int fy = e->pos_y >> 8;
            int fcol = (fx + 4) >> 4;
            int frow = (fy + 8 - 32) >> 4;
            if (nes_level_is_solid(lvl, fcol, frow)) {
                e->vel_y = -(0x0280);
                e->pos_y = ((frow << 4) + 32 - 8) << 8;
            }
            if (fy > 240 || nes_level_is_solid(lvl, (fx + (e->vel_x > 0 ? 8 : 0)) >> 4, (fy + 4 - 32) >> 4)) {
                e->active = 0;
                continue;
            }
            for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                nes_entity_t *t = &mgr->list[j];
                if (!t->active || !t->spawned || t->squished) continue;
                if (t->type == ENT_GOOMBA || t->type == ENT_KOOPA || t->type == ENT_KOOPA_RED ||
                    t->type == ENT_PARATROOPA || t->type == ENT_HAMMER_BRO ||
                    t->type == ENT_SPINY || t->type == ENT_PIRANHA || t->type == ENT_BOWSER) {
                    if (nes_asm_aabb_overlap(fx, fy, t->pos_x >> 8, t->pos_y >> 8, 14, 16)) {
                        t->active = 0;
                        e->active = 0;
                        *score += (t->type == ENT_BOWSER) ? 5000 : 200;
                        audio_note(2, 440.0f, 50, 2, 90);
                        break;
                    }
                }
            }
            continue;
        }

        /* Walking enemies + power-ups: gravity + wall bounce + ledge turn for Red Koopa */
        if (is_walking_enemy(e->type) || e->type == ENT_FIREFLOWER) {
            if (e->type != ENT_FIREFLOWER) {
                e->vel_y += (e->type == ENT_PARATROOPA) ? 0x0024 : 0x0038;
                if (e->vel_y > 0x0400) e->vel_y = 0x0400;
                int32_t nx = e->pos_x + e->vel_x;
                int probe_x = (nx >> 8) + (e->vel_x > 0 ? 14 : 2);
                int row_mid = ((e->pos_y >> 8) + 8 - 32) >> 4;
                if (nes_level_is_solid(lvl, probe_x >> 4, row_mid)) {
                    e->vel_x = -e->vel_x;
                } else {
                    if (e->type == ENT_KOOPA_RED) {
                        int foot_row = ((e->pos_y >> 8) + 18 - 32) >> 4;
                        if (!nes_level_is_solid(lvl, probe_x >> 4, foot_row)) {
                            e->vel_x = -e->vel_x;
                            nx = e->pos_x;
                        }
                    }
                    e->pos_x = nx;
                }

                e->pos_y += e->vel_y;
                int py = e->pos_y >> 8;
                int col_l = ((e->pos_x >> 8) + 2) >> 4;
                int col_r = ((e->pos_x >> 8) + 13) >> 4;
                int row_b = (py + 16 - 32) >> 4;
                if (e->vel_y >= 0 && (nes_level_is_solid(lvl, col_l, row_b) ||
                                      nes_level_is_solid(lvl, col_r, row_b))) {
                    e->pos_y = ((row_b << 4) + 32 - 16) << 8;
                    if (e->type == ENT_STAR || e->type == ENT_PARATROOPA) {
                        e->vel_y = -(0x0340);
                    } else {
                        e->vel_y = 0;
                    }
                }
                if ((e->pos_y >> 8) > 248) { e->active = 0; continue; }
            }

            /* Moving shell kills other enemies */
            if (e->type == ENT_SHELL && e->vel_x != 0) {
                int sx = e->pos_x >> 8, sy = e->pos_y >> 8;
                for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                    if (i == j) continue;
                    nes_entity_t *t = &mgr->list[j];
                    if (!t->active || !t->spawned || t->squished) continue;
                    if (t->type == ENT_GOOMBA || t->type == ENT_KOOPA ||
                        t->type == ENT_KOOPA_RED || t->type == ENT_SPINY) {
                        if (nes_asm_aabb_overlap(sx, sy, t->pos_x >> 8, t->pos_y >> 8, 14, 14)) {
                            t->active = 0;
                            *score += 500;
                        }
                    }
                }
            }

            /* Hammer Bro periodically hops and throws a hammer toward Mario */
            if (e->type == ENT_HAMMER_BRO) {
                e->timer++;
                if ((e->timer % 96u) == 48u) {
                    add_entity_sub(mgr, ENT_HAMMER, 0, e->pos_x >> 8, (e->pos_y >> 8) - 8,
                                   (mx < (e->pos_x >> 8)) ? -0x0120 : 0x0120, -0x0320, 1);
                }
                if ((e->timer % 160u) == 0 && e->vel_y == 0) {
                    e->vel_y = -0x0320;
                }
            }

            /* Player AABB interaction */
            ex = e->pos_x >> 8;
            int ey = e->pos_y >> 8;
            if (nes_asm_aabb_overlap(mx, my_hit, ex, ey, 12, mario_dy)) {
                if (e->type == ENT_1UP) {
                    e->active = 0;
                    if (lives) (*lives)++;
                    nes_entities_spawn_popup(mgr, ex, ey, 1);
                    audio_note(1, 659.25f, 80, 1, 100);
                } else if (e->type == ENT_MUSHROOM || e->type == ENT_FIREFLOWER) {
                    e->active = 0;
                    if (*is_big < 1) *is_big = 1;
                    else if (e->type == ENT_FIREFLOWER) *is_big = 2;
                    *score += 1000;
                    nes_entities_spawn_popup(mgr, ex, ey, 1000);
                    audio_note(1, 783.99f, 120, 1, 100);
                } else if (e->type == ENT_STAR) {
                    e->active = 0;
                    *star_timer = 600;
                    *score += 1000;
                    nes_entities_spawn_popup(mgr, ex, ey, 1000);
                    audio_note(1, 987.77f, 140, 1, 100);
                } else if (*star_timer > 0) {
                    e->active = 0;
                    *score += 200;
                    nes_entities_spawn_popup(mgr, ex, ey, 200);
                    audio_note(2, 330.0f, 50, 2, 90);
                } else if (e->type == ENT_SPINY) {
                    *player_hurt = 1;
                } else if (e->type == ENT_SHELL) {
                    if (e->vel_x == 0) {
                        e->vel_x = (mx < ex) ? 0x0300 : -0x0300;
                        e->pos_x += (mx < ex) ? (8 << 8) : -(8 << 8);
                        *score += 400;
                        nes_entities_spawn_popup(mgr, ex, ey, 400);
                        audio_note(2, 330.0f, 60, 2, 95);
                    } else if (*mario_vy > 0 && (my + 12) <= (ey + 8)) {
                        e->vel_x = 0;
                        *mario_vy = -(0x0240);
                    } else {
                        *player_hurt = 1;
                    }
                } else {
                    /* Stomp check */
                    if (*mario_vy > 0 && (my + 12) <= (ey + 8)) {
                        *mario_vy = -(0x0280);
                        *on_ground = 0;
                        *score += 100;
                        nes_entities_spawn_popup(mgr, ex, ey, 100);
                        audio_note(2, 240.0f, 55, 2, 95);
                        if (e->type == ENT_GOOMBA) {
                            e->squished = 20;
                            e->vel_x = 0;
                        } else if (e->type == ENT_PARATROOPA) {
                            e->type = ENT_KOOPA;
                        } else if (e->type == ENT_KOOPA || e->type == ENT_KOOPA_RED || e->type == ENT_BUZZY) {
                            e->type = ENT_SHELL;
                            e->vel_x = 0;
                        } else {
                            e->active = 0;
                        }
                    } else {
                        *player_hurt = 1;
                    }
                }
            }
        }
    }
    (void)coins;
}

/* Helper to emit a 2x2 (16x16) or 2x3 (16x24) metasprite from EnemyGraphicsTable */
static void emit_2x2(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
                     uint8_t t0, uint8_t t1, uint8_t t2, uint8_t t3, uint8_t attr)
{
    if (*oam_idx + 4 > 64) return;
    uint8_t flip = attr & NES_OAM_FLIP_H;
    uint8_t tl = flip ? t1 : t0, tr = flip ? t0 : t1;
    uint8_t bl = flip ? t3 : t2, br = flip ? t2 : t3;
    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = tl, .attr = attr, .x = (uint8_t)sx };
    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = tr, .attr = attr, .x = (uint8_t)(sx + 8) };
    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = bl, .attr = attr, .x = (uint8_t)sx };
    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = br, .attr = attr, .x = (uint8_t)(sx + 8) };
}

void nes_entities_render(const nes_entity_mgr_t *mgr, nes_ppu_t *ppu,
                         int cam_x, uint32_t frame, int *oam_idx)
{
    for (int i = 0; i < NES_MAX_ENEMIES && (*oam_idx + 4) <= 64; i++) {
        const nes_entity_t *e = &mgr->list[i];
        if (!e->active || !e->spawned) continue;

        int sx = (e->pos_x >> 8) - cam_x;
        int sy = e->pos_y >> 8;
        if (sx < -24 || sx >= NES_SCREEN_W || sy < 0 || sy >= NES_SCREEN_H) continue;

        uint8_t walk = (uint8_t)((frame >> 3) & 1);

        if (e->type == ENT_GOOMBA) {
            if (e->squished) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0x70, .attr = 3, .x = (uint8_t)sx };
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0x71, .attr = 3, .x = (uint8_t)(sx + 8) };
            } else {
                emit_2x2(ppu, oam_idx, sx, sy, 0x70, 0x71, 0x72, 0x73, 3 | (walk ? NES_OAM_FLIP_H : 0));
            }
        } else if (e->type == ENT_KOOPA || e->type == ENT_KOOPA_RED || e->type == ENT_PARATROOPA) {
            uint8_t pal = (e->type == ENT_KOOPA_RED) ? 1 : 2;
            uint8_t flip = (e->vel_x > 0) ? NES_OAM_FLIP_H : 0;
            uint8_t head = walk ? 0xA0 : 0xA5;
            uint8_t t0   = walk ? 0xA1 : 0xA6;
            uint8_t t1   = walk ? 0xA2 : 0xA7;
            uint8_t b0   = walk ? 0xA3 : 0xA8;
            uint8_t b1   = walk ? 0xA4 : 0xA9;
            if (*oam_idx + 5 <= 64) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = head, .attr = pal | flip, .x = (uint8_t)(flip ? sx + 8 : sx) };
                emit_2x2(ppu, oam_idx, sx, sy, t0, t1, b0, b1, pal | flip);
            }
        } else if (e->type == ENT_BUZZY) {
            uint8_t flip = (e->vel_x > 0) ? NES_OAM_FLIP_H : 0;
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0xAE, 0xAF, 0xB0, 0xB1, 3 | flip);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0xAA, 0xAB, 0xAC, 0xAD, 3 | flip);
        } else if (e->type == ENT_SHELL) {
            emit_2x2(ppu, oam_idx, sx, sy, 0x6E, 0x6E, 0x6F, 0x6F, 2);
            if (*oam_idx >= 2) {
                ppu->oam[*oam_idx - 3].attr |= NES_OAM_FLIP_H;
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_H;
            }
        } else if (e->type == ENT_SPINY) {
            uint8_t flip = (e->vel_x > 0) ? NES_OAM_FLIP_H : 0;
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0x9A, 0x9B, 0x9C, 0x9D, 1 | flip);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0x96, 0x97, 0x98, 0x99, 1 | flip);
        } else if (e->type == ENT_BLOOPER) {
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0xDC, 0xDC, 0xDF, 0xDF, 3);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0xDC, 0xDC, 0xDD, 0xDD, 3);
            if (*oam_idx >= 2) {
                ppu->oam[*oam_idx - 3].attr |= NES_OAM_FLIP_H;
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_H;
            }
        } else if (e->type == ENT_CHEEP) {
            uint8_t flip = (e->vel_x > 0) ? NES_OAM_FLIP_H : 0;
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0xB6, 0xB3, 0xB7, 0xB5, 1 | flip);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0xB2, 0xB3, 0xB4, 0xB5, 1 | flip);
        } else if (e->type == ENT_LAKITU) {
            if (*oam_idx + 6 <= 64) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = 0xB9, .attr = 2, .x = (uint8_t)sx };
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = 0xB8, .attr = 2, .x = (uint8_t)(sx + 8) };
                emit_2x2(ppu, oam_idx, sx, sy, 0xBB, 0xBA, 0xBC, 0xBC, 2);
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_H;
            }
        } else if (e->type == ENT_HAMMER_BRO) {
            if (*oam_idx + 6 <= 64) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = 0x7A, .attr = 2, .x = (uint8_t)sx };
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = 0x7B, .attr = 2, .x = (uint8_t)(sx + 8) };
                emit_2x2(ppu, oam_idx, sx, sy, 0xDA, 0xDB, 0xD8, 0xD8, 2);
            }
        } else if (e->type == ENT_PIRANHA) {
            emit_2x2(ppu, oam_idx, sx, sy, 0xE5, 0xE5, 0xE6, 0xE6, 2);
            if (*oam_idx >= 2) {
                ppu->oam[*oam_idx - 3].attr |= NES_OAM_FLIP_H;
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_H;
            }
        } else if (e->type == ENT_BULLET) {
            emit_2x2(ppu, oam_idx, sx, sy, 0xE7, 0xE8, 0xE7, 0xE8, 3);
            if (*oam_idx >= 2) {
                ppu->oam[*oam_idx - 2].attr |= NES_OAM_FLIP_V;
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_V;
            }
        } else if (e->type == ENT_PODOBOO) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x64, .attr = 1, .x = (uint8_t)sx };
        } else if (e->type == ENT_PLATFORM) {
            for (int k = 0; k < 3 && *oam_idx < 64; k++) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x5B, .attr = 1, .x = (uint8_t)(sx + k * 8) };
            }
        } else if (e->type == ENT_SPRING) {
            uint8_t st = e->squished ? 0x51 : 0x50;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = st, .attr = 1, .x = (uint8_t)sx };
        } else if (e->type == ENT_TOAD_PEACH) {
            /* EnemyGraphicsTable ($E744) idx 27: 0xCD head, 0xCE torso, 0xCF robe (mirrored) */
            uint8_t pal = e->subtype ? 1 : 2;
            if (*oam_idx + 6 <= 64) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = 0xCD, .attr = pal, .x = (uint8_t)sx };
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 8), .tile = 0xCD, .attr = pal | NES_OAM_FLIP_H, .x = (uint8_t)(sx + 8) };
                emit_2x2(ppu, oam_idx, sx, sy, 0xCE, 0xCE, 0xCF, 0xCF, pal);
                ppu->oam[*oam_idx - 3].attr |= NES_OAM_FLIP_H;
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_H;
            }
        } else if (e->type == ENT_FIREBAR) {
            int dir = (e->subtype == 0x1D || e->subtype == 0x1E) ? -1 : 1;
            int spd = (e->subtype == 0x1C || e->subtype == 0x1E) ? 2 : 1;
            int balls = (e->subtype >= 0x1F) ? 6 : 5;
            int angle = ((int)(e->timer >> 3) * spd * dir) & 15;
            for (int k = 0; k < balls && *oam_idx < 64; k++) {
                int fx = sx + (s_sin16[(angle + 4) & 15] * k * 6) / 16;
                int fy = sy + (s_sin16[angle] * k * 6) / 16;
                if (fx >= 0 && fx < NES_SCREEN_W && fy >= 0 && fy < NES_SCREEN_H) {
                    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)fy, .tile = 0x64, .attr = 1, .x = (uint8_t)fx };
                }
            }
        } else if (e->type == ENT_SCORE_POPUP) {
            static const uint8_t s_pop_l[7] = { 0xFD, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xF6 };
            uint8_t tl = s_pop_l[e->subtype < 7 ? e->subtype : 1];
            uint8_t tr = (e->subtype == 0) ? 0xFE : 0xFB;
            if (*oam_idx + 2 <= 64) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = tl, .attr = 2, .x = (uint8_t)sx };
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = tr, .attr = 2, .x = (uint8_t)(sx + 8) };
            }
        } else if (e->type == ENT_STAR) {
            emit_2x2(ppu, oam_idx, sx, sy, 0xE4, 0xE4, 0xE4, 0xE4, 1);
        } else if (e->type == ENT_BOWSER) {
            /* Bowser 32x24 boss sprites (0xC0..0xCF) */
            if (*oam_idx + 12 <= 64) {
                emit_2x2(ppu, oam_idx, sx,      sy,      0xC0, 0xC1, 0xC2, 0xC3, 2);
                emit_2x2(ppu, oam_idx, sx + 16, sy,      0xC4, 0xC5, 0xC6, 0xC7, 2);
                emit_2x2(ppu, oam_idx, sx,      sy + 16, 0xC8, 0xC9, 0xCA, 0xCB, 2);
            }
        } else if (e->type == ENT_MUSHROOM) {
            emit_2x2(ppu, oam_idx, sx, sy, 0x76, 0x77, 0x78, 0x79, 1);
        } else if (e->type == ENT_1UP) {
            emit_2x2(ppu, oam_idx, sx, sy, 0x76, 0x77, 0x78, 0x79, 2);
        } else if (e->type == ENT_HAMMER) {
            uint8_t ht = ((frame >> 2) & 1) ? 0xD4 : 0xD5;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = ht, .attr = 1, .x = (uint8_t)sx };
        } else if (e->type == ENT_BOWSER_FIRE) {
            uint8_t bf = ((frame >> 2) & 1) ? 0xF4 : 0xF5;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = bf, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = bf, .attr = 1 | NES_OAM_FLIP_V, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_FIREFLOWER) {
            emit_2x2(ppu, oam_idx, sx, sy, 0xD6, 0xD6, 0xD7, 0xD7, 1);
            if (*oam_idx >= 2) {
                ppu->oam[*oam_idx - 3].attr |= NES_OAM_FLIP_H;
                ppu->oam[*oam_idx - 1].attr |= NES_OAM_FLIP_H;
            }
        } else if (e->type == ENT_FIREBALL) {
            uint8_t ft = ((frame >> 1) & 1) ? 0x64 : 0x65;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = ft, .attr = 1, .x = (uint8_t)sx };
        } else if (e->type == ENT_COIN_POP) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x60, .attr = 1, .x = (uint8_t)(sx + 4) };
        } else if (e->type == ENT_BRICK_DEBRIS) {
            uint8_t rot = ((frame >> 2) & 1) ? NES_OAM_FLIP_H : 0;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x84, .attr = 1 | rot, .x = (uint8_t)sx };
        }
    }
}
