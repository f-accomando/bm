/*
 * nes_entities.c - Enemies, Power-ups & Stomp/Collect Logic
 */

#include "nes_entities.h"
#include "audio/audio.h"
#include <string.h>

static void add_entity(nes_entity_mgr_t *mgr, uint8_t type, int wx, int wy, int32_t vx)
{
    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        if (!mgr->list[i].active) {
            mgr->list[i] = (nes_entity_t){
                .type = type,
                .active = 1,
                .squished = 0,
                .pos_x = wx << 8,
                .pos_y = wy << 8,
                .vel_x = vx,
                .vel_y = (type == ENT_COIN_POP) ? -(0x0300) : 0
            };
            return;
        }
    }
}

void nes_entities_init_stage(nes_entity_mgr_t *mgr, const uint8_t *enemy_data,
                             nes_area_type_t area_type)
{
    memset(mgr, 0, sizeof(*mgr));

    /* Decode authentic SMB1 enemy_data bytes (until 0xFF) */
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
            /* 3-byte sub-area / pipe pointer: skip 2 bytes */
            if (*p != 0xFF) p++;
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
            add_entity(mgr, ENT_GOOMBA, wx, wy, -0x0080);
        } else if (eid == 0x02 && wx >= 64 * 16) {
            /* Group of 2 Goombas in SMB1 */
            add_entity(mgr, ENT_GOOMBA, wx, wy, -0x0080);
            add_entity(mgr, ENT_GOOMBA, wx + 24, wy, -0x0080);
        } else if (eid == 0x37 && wx >= 64 * 16) {
            /* Group of 3 Goombas in SMB1 */
            add_entity(mgr, ENT_GOOMBA, wx, wy, -0x0080);
            add_entity(mgr, ENT_GOOMBA, wx + 24, wy, -0x0080);
            add_entity(mgr, ENT_GOOMBA, wx + 48, wy, -0x0080);
        } else if ((eid == 0x00 || eid == 0x03) && wx >= 64 * 16) {
            add_entity(mgr, ENT_KOOPA, wx, wy, -0x0080);
        } else if (eid == 0x05) {
            add_entity(mgr, ENT_HAMMER_BRO, wx, wy, -0x0060);
        } else if (eid == 0x07) {
            add_entity(mgr, ENT_BLOOPER, wx, wy, -0x0060);
        } else if (eid == 0x08 || eid == 0x09) {
            add_entity(mgr, ENT_BULLET, wx, wy, -0x0180);
        } else if (eid == 0x0A || eid == 0x0B) {
            add_entity(mgr, ENT_CHEEP, wx, wy, -0x0070);
        } else if (eid == 0x11) {
            add_entity(mgr, ENT_LAKITU, wx, 64, 0x0080);
        } else if (eid == 0x1B || eid == 0x1C || eid == 0x1D) {
            add_entity(mgr, ENT_FIREBAR, wx, wy, 0);
        } else if (eid == 0x24 || eid == 0x25) {
            add_entity(mgr, ENT_PLATFORM, wx, wy, 0x0060);
        } else if (eid == 0x2D) {
            add_entity(mgr, ENT_BOWSER, wx, 168, -0x0040);
        } else if (eid == 0x2F) {
            add_entity(mgr, ENT_SPRING, wx, 192, 0);
        }
    }

    if (area_type == AREA_CASTLE) {
        add_entity(mgr, ENT_FIREBAR, 14 * 16, 144, 0);
        add_entity(mgr, ENT_BOWSER,  30 * 16, 168, -0x0040);
    }
    /* Ensure World 1-1 iconic first Goomba is always present */
    if (area_type == AREA_OVERWORLD) {
        add_entity(mgr, ENT_GOOMBA, 22 * 16, 192, -0x0080);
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
    add_entity(mgr, type, wx, wy, vx);
}

void nes_entities_spawn_fireball(nes_entity_mgr_t *mgr, int wx, int wy, int facing_left)
{
    add_entity(mgr, ENT_FIREBALL, wx, wy, facing_left ? -0x0380 : 0x0380);
}

void nes_entities_spawn_npc(nes_entity_mgr_t *mgr, int wx, int wy, int is_peach)
{
    add_entity(mgr, ENT_TOAD_PEACH, wx, wy, is_peach);
}

/* 16-entry signed sin LUT scaled by 16 for Firebar rotation */
static const int8_t s_sin16[16] = {
    0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
};

void nes_entities_update(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                         int32_t mario_x, int32_t mario_y, int32_t *mario_vy,
                         int *on_ground, int *is_big, int *star_timer,
                         uint32_t *score, uint32_t *coins,
                         int *player_hurt)
{
    int mx = mario_x >> 8;
    int my = mario_y >> 8;
    int mario_dy = (*is_big >= 1) ? 24 : 14;
    int my_hit = (*is_big >= 1) ? (my - 8) : my;

    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        nes_entity_t *e = &mgr->list[i];
        if (!e->active) continue;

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

        if (e->type == ENT_TOAD_PEACH) {
            continue;
        }

        if (e->type == ENT_PLATFORM) {
            e->vel_y++;
            if ((e->vel_y & 63) == 0) e->vel_x = -e->vel_x;
            e->pos_x += e->vel_x;
            int px = e->pos_x >> 8;
            int py = e->pos_y >> 8;
            if (*mario_vy >= 0 && mx + 12 > px && mx + 2 < px + 24 &&
                my + 16 >= py && my + 16 <= py + 8) {
                *mario_vy = 0;
                *on_ground = 1;
            }
            continue;
        }

        if (e->type == ENT_SPRING) {
            int sx = e->pos_x >> 8;
            int sy = e->pos_y >> 8;
            if (nes_asm_aabb_overlap(mx, my_hit, sx, sy, 12, mario_dy) && *mario_vy >= 0) {
                *mario_vy = -(0x0520); /* High spring launch! */
                *on_ground = 0;
                audio_note(0, 587.33f, 120, 1, 95);
            }
            continue;
        }

        if (e->type == ENT_BULLET) {
            e->pos_x += e->vel_x;
            if ((e->pos_x >> 8) < -16) e->pos_x = (mx + 200) << 8;
            int bx = e->pos_x >> 8;
            int by = e->pos_y >> 8;
            if (nes_asm_aabb_overlap(mx, my_hit, bx, by, 12, mario_dy)) {
                if (*star_timer > 0 || (*mario_vy > 0 && my + 12 <= by + 8)) {
                    e->active = 0;
                    *mario_vy = -(0x0240);
                    *score += 200;
                } else {
                    *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_LAKITU) {
            e->vel_y++;
            e->pos_x = (mx + 40) << 8;
            if ((e->vel_y % 180) == 0) {
                add_entity(mgr, ENT_SPINY, e->pos_x >> 8, (e->pos_y >> 8) + 16, -0x0070);
            }
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 12, mario_dy)) {
                if (*star_timer > 0 || (*mario_vy > 0 && my + 12 <= (e->pos_y >> 8) + 8)) {
                    e->active = 0;
                    *mario_vy = -(0x0240);
                    *score += 800;
                } else {
                    *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_CHEEP) {
            e->pos_x += e->vel_x;
            if ((e->pos_x >> 8) < 0) e->pos_x = (120 * 16) << 8;
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 12, mario_dy)) {
                if (*star_timer > 0) { e->active = 0; *score += 200; }
                else *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BLOOPER) {
            e->vel_y++;
            if ((e->vel_y & 31) == 0) {
                e->pos_x += (mx < (e->pos_x >> 8)) ? -(8 << 8) : (8 << 8);
                e->pos_y += (my < (e->pos_y >> 8)) ? -(10 << 8) : (6 << 8);
            }
            if (nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 12, mario_dy)) {
                if (*star_timer > 0) { e->active = 0; *score += 200; }
                else *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_FIREBAR) {
            e->vel_y++;
            int angle = (e->vel_y >> 3) & 15;
            int bx = e->pos_x >> 8;
            int by = e->pos_y >> 8;
            for (int k = 1; k <= 4; k++) {
                int fx = bx + (s_sin16[(angle + 4) & 15] * k * 6) / 16;
                int fy = by + (s_sin16[angle] * k * 6) / 16;
                if (*star_timer == 0 && nes_asm_aabb_overlap(mx, my_hit, fx, fy, 10, mario_dy)) {
                    *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_PIRANHA) {
            e->vel_y++;
            int phase = (e->vel_y >> 5) & 3;
            int py_off = (phase == 1) ? -8 : (phase == 2) ? -14 : 4;
            int ey_p = 172 + py_off;
            e->pos_y = ey_p << 8;
            if (phase != 0 && nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, ey_p, 12, mario_dy)) {
                if (*star_timer > 0) { e->active = 0; *score += 200; }
                else *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BOWSER) {
            e->vel_y++;
            if ((e->vel_y & 63) == 0) e->vel_x = -e->vel_x;
            e->pos_x += e->vel_x;
            /* Check if bridge under Bowser collapsed */
            int b_col = (e->pos_x >> 12);
            if (!nes_level_is_solid(lvl, b_col, 10) && !nes_level_is_solid(lvl, b_col, 11)) {
                e->pos_y += 0x0300;
                if ((e->pos_y >> 8) >= NES_SCREEN_H) e->active = 0;
            } else if (*star_timer == 0 && nes_asm_aabb_overlap(mx, my_hit, e->pos_x >> 8, e->pos_y >> 8, 20, mario_dy + 8)) {
                *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_FIREBALL) {
            e->pos_x += e->vel_x;
            int fx = e->pos_x >> 8;
            int fy = e->pos_y >> 8;
            int col_f = (fx + 4) >> 4;
            int row_f = (fy + 4 - 32) >> 4;
            if (fx < 0 || fx >= lvl->width_cols * 16 || nes_level_is_solid(lvl, col_f, row_f)) {
                e->active = 0;
                continue;
            }
            e->vel_y += 0x0030;
            if (e->vel_y > 0x0380) e->vel_y = 0x0380;
            e->pos_y += e->vel_y;
            fy = e->pos_y >> 8;
            int r_bot = (fy + 8 - 32) >> 4;
            if (nes_level_is_solid(lvl, col_f, r_bot)) {
                e->pos_y = ((r_bot * 16 + 32) - 8) << 8;
                e->vel_y = -0x0240; /* Bounce! */
            } else if (fy >= NES_SCREEN_H) {
                e->active = 0;
                continue;
            }
            for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                nes_entity_t *o = &mgr->list[j];
                if (!o->active || o->squished) continue;
                if (o->type == ENT_GOOMBA || o->type == ENT_KOOPA) {
                    if (nes_asm_aabb_overlap(fx, fy, o->pos_x >> 8, o->pos_y >> 8, 10, 10)) {
                        o->active = 0;
                        e->active = 0;
                        *score += 200;
                        audio_note(2, 260.0f, 60, 2, 95);
                        break;
                    }
                }
            }
            continue;
        }

        /* Horizontal movement + wall/pipe bounce */
        e->pos_x += e->vel_x;
        int ex = e->pos_x >> 8;
        int ey = e->pos_y >> 8;
        int r_mid = (ey + 8 - 32) >> 4;
        if (e->vel_x > 0) {
            int cr = (ex + 15) >> 4;
            if (nes_level_is_solid(lvl, cr, r_mid)) {
                e->pos_x = (cr * 16 - 16) << 8;
                e->vel_x = -e->vel_x;
            }
        } else if (e->vel_x < 0) {
            int cl = ex >> 4;
            if (nes_level_is_solid(lvl, cl, r_mid) || ex < 0) {
                e->pos_x = ((ex < 0) ? 0 : (cl + 1) * 16) << 8;
                e->vel_x = -e->vel_x;
            }
        }

        /* Gravity + floor collision */
        e->vel_y += 0x0020;
        if (e->vel_y > 0x0400) e->vel_y = 0x0400;
        e->pos_y += e->vel_y;
        ey = e->pos_y >> 8;

        int r_foot = (ey + 16 - 32) >> 4;
        int cl = (ex + 2) >> 4;
        int cr = (ex + 13) >> 4;
        if (nes_level_is_solid(lvl, cl, r_foot) || nes_level_is_solid(lvl, cr, r_foot)) {
            e->pos_y = ((r_foot * 16 + 32) - 16) << 8;
            e->vel_y = 0;
            ey = e->pos_y >> 8;
        } else if (ey >= NES_SCREEN_H) {
            e->active = 0;
            continue;
        }

        /* Moving shell knocks out other enemies via ARMv6 AABB overlap */
        ex = e->pos_x >> 8;
        if (e->type == ENT_SHELL && e->vel_x != 0) {
            for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                if (i == j) continue;
                nes_entity_t *o = &mgr->list[j];
                if (!o->active || o->squished) continue;
                if (o->type == ENT_GOOMBA || o->type == ENT_KOOPA) {
                    if (nes_asm_aabb_overlap(ex, ey, o->pos_x >> 8, o->pos_y >> 8, 12, 14)) {
                        o->active = 0;
                        *score += 100;
                        audio_note(2, 220.0f, 60, 2, 90);
                    }
                }
            }
        }

        /* Mario AABB interaction using ARMv6 assembly helper (variable hitbox) */
        if (nes_asm_aabb_overlap(mx, my_hit, ex, ey, 12, mario_dy)) {
            if (e->type == ENT_MUSHROOM) {
                e->active = 0;
                if (*is_big < 1) *is_big = 1;
                *score += 1000;
                audio_note(1, 659.25f, 120, 1, 100);
            } else if (e->type == ENT_FIREFLOWER) {
                e->active = 0;
                *is_big = 2; /* Fire Mario! */
                *score += 1000;
                audio_note(1, 783.99f, 140, 1, 100);
            } else if (e->type == ENT_STAR) {
                e->active = 0;
                *star_timer = 600; /* 10 seconds of Starman invincibility */
                *score += 1000;
                audio_note(1, 880.0f, 150, 1, 100);
            } else if (*star_timer > 0) {
                e->active = 0;
                *score += 200;
                audio_note(2, 260.0f, 55, 2, 95);
            } else if (e->type == ENT_SPINY) {
                /* Spiny cannot be stomped from above! */
                *player_hurt = 1;
            } else if (e->type == ENT_GOOMBA) {
                if (*mario_vy > 0 && (my + 12) <= (ey + 8)) {
                    e->squished = 20;
                    *mario_vy = -(0x0240);
                    *score += 100;
                    audio_note(2, 220.0f, 60, 2, 95);
                } else {
                    *player_hurt = 1;
                }
            } else if (e->type == ENT_KOOPA) {
                if (*mario_vy > 0 && (my + 12) <= (ey + 8)) {
                    e->type = ENT_SHELL;
                    e->vel_x = 0;
                    *mario_vy = -(0x0240);
                    *score += 100;
                    audio_note(2, 240.0f, 60, 2, 95);
                } else {
                    *player_hurt = 1;
                }
            } else if (e->type == ENT_SHELL) {
                if (e->vel_x == 0) {
                    /* Kick stationary shell */
                    e->vel_x = (mx < ex) ? 0x0300 : -0x0300;
                    e->pos_x += (mx < ex) ? (8 << 8) : -(8 << 8);
                    *score += 400;
                    audio_note(2, 330.0f, 60, 2, 95);
                } else if (*mario_vy > 0 && (my + 12) <= (ey + 8)) {
                    e->vel_x = 0;
                    *mario_vy = -(0x0240);
                } else {
                    *player_hurt = 1;
                }
            }
        }
    }
    (void)coins;
}

void nes_entities_render(const nes_entity_mgr_t *mgr, nes_ppu_t *ppu,
                         int cam_x, uint32_t frame, int *oam_idx)
{
    for (int i = 0; i < NES_MAX_ENEMIES && (*oam_idx + 4) <= 64; i++) {
        const nes_entity_t *e = &mgr->list[i];
        if (!e->active) continue;

        int sx = (e->pos_x >> 8) - cam_x;
        int sy = e->pos_y >> 8;
        if (sx < -16 || sx >= NES_SCREEN_W || sy < 0 || sy >= NES_SCREEN_H) continue;

        if (e->type == ENT_GOOMBA) {
            uint8_t walk_flip = (!e->squished && ((frame >> 3) & 1)) ? NES_OAM_FLIP_H : 0;
            uint8_t ty = e->squished ? (uint8_t)(sy + 8) : (uint8_t)sy;
            uint8_t tl = walk_flip ? 0x71 : 0x70;
            uint8_t tr = walk_flip ? 0x70 : 0x71;
            uint8_t bl = walk_flip ? 0x73 : 0x72;
            uint8_t br = walk_flip ? 0x72 : 0x73;

            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = ty, .tile = tl, .attr = 3 | walk_flip, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = ty, .tile = tr, .attr = 3 | walk_flip, .x = (uint8_t)(sx + 8) };
            if (!e->squished) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = bl, .attr = 3 | walk_flip, .x = (uint8_t)sx };
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = br, .attr = 3 | walk_flip, .x = (uint8_t)(sx + 8) };
            }
        } else if (e->type == ENT_KOOPA) {
            uint8_t flip = (e->vel_x > 0) ? NES_OAM_FLIP_H : 0;
            uint8_t tl = flip ? 0xA1 : 0xA0;
            uint8_t tr = flip ? 0xA0 : 0xA1;
            uint8_t bl = flip ? 0xA3 : 0xA2;
            uint8_t br = flip ? 0xA2 : 0xA3;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 4), .tile = tl, .attr = 2 | flip, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 4), .tile = tr, .attr = 2 | flip, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 4), .tile = bl, .attr = 2 | flip, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 4), .tile = br, .attr = 2 | flip, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_BULLET) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0xE7, .attr = 3, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0xE8, .attr = 3, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_LAKITU) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xB8, .attr = 2, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xB9, .attr = 2, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_SPINY) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0x9C, .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0x9D, .attr = 0, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_PLATFORM) {
            for (int k = 0; k < 3 && *oam_idx < 64; k++) {
                ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x5B, .attr = 1, .x = (uint8_t)(sx + k * 8) };
            }
        } else if (e->type == ENT_SPRING) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x50, .attr = 1, .x = (uint8_t)sx };
        } else if (e->type == ENT_TOAD_PEACH) {
            uint8_t t0 = e->vel_x ? 0xBA : 0xB8;
            uint8_t t1 = e->vel_x ? 0xBB : 0xB9;
            uint8_t b0 = e->vel_x ? 0xBE : 0xBC;
            uint8_t b1 = e->vel_x ? 0xBF : 0xBD;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = t0, .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = t1, .attr = 0, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = b0, .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = b1, .attr = 0, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_SHELL) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0x9C, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0x9D, .attr = 1, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_PIRANHA) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xE5, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xE5, .attr = 1 | NES_OAM_FLIP_H, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_CHEEP) {
            uint8_t foff = ((frame >> 3) & 1) ? 4 : 0;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = (uint8_t)(0xB2 + foff), .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = (uint8_t)(0xB3 + foff), .attr = 0, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_BLOOPER) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xDC, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xDF, .attr = 1, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_HAMMER_BRO) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 4), .tile = 0x88, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy - 4), .tile = 0x89, .attr = 1, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 4), .tile = 0x8A, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 4), .tile = 0x8B, .attr = 1, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_FIREBAR) {
            int angle = (e->vel_y >> 3) & 15;
            for (int k = 0; k <= 4 && *oam_idx < 64; k++) {
                int fx = sx + (s_sin16[(angle + 4) & 15] * k * 6) / 16;
                int fy = sy + (s_sin16[angle] * k * 6) / 16;
                if (fx >= 0 && fx < NES_SCREEN_W && fy >= 0 && fy < NES_SCREEN_H) {
                    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)fy, .tile = 0x64, .attr = 0, .x = (uint8_t)fx };
                }
            }
        } else if (e->type == ENT_STAR) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0xE4, .attr = 0, .x = (uint8_t)sx };
        } else if (e->type == ENT_BOWSER) {
            /* Bowser 24x24 boss sprites (0xC0..0xC9) */
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xC0, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xC1, .attr = 1, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0xC2, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0xC3, .attr = 1, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 16),.tile = 0xC8, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 16),.tile = 0xC9, .attr = 1, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_MUSHROOM) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0x76, .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0x77, .attr = 0, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0x78, .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0x79, .attr = 0, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_FIREFLOWER) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xD6, .attr = 0, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy,       .tile = 0xD6, .attr = NES_OAM_FLIP_H, .x = (uint8_t)(sx + 8) };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0xD7, .attr = 1, .x = (uint8_t)sx };
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)(sy + 8), .tile = 0xD7, .attr = 1 | NES_OAM_FLIP_H, .x = (uint8_t)(sx + 8) };
        } else if (e->type == ENT_FIREBALL) {
            uint8_t ft = ((frame >> 1) & 1) ? 0x64 : 0x65;
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = ft, .attr = 0, .x = (uint8_t)sx };
        } else if (e->type == ENT_COIN_POP) {
            ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){ .y = (uint8_t)sy, .tile = 0x60, .attr = 1, .x = (uint8_t)(sx + 4) };
        }
    }
}
