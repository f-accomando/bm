/*
 * nes_entities.c - Authentic 1:1 SMB1 Enemies, Power-Ups, Cannons & Boss AI
 *
 * All CHR tile indices follow prg.bin's EnemyGraphicsTable ($E744-$E7ED)
 * and PowerUpGfxHandler ($E6C5-$E6D8). Uses exact top-left bounding-box checks
 * via nes_aabb_hit() -> ARMv6 nes_asm_aabb_overlap().
 */

#include "nes_entities.h"
#include "audio/audio.h"
#include <string.h>

static const uint16_t s_combo_pts[11] = {
    100, 200, 400, 500, 800, 1000, 2000, 4000, 5000, 8000, 1
};

/* 16-entry signed sin LUT scaled by 16 for Firebars, Paratroopas, Cheeps */
static const int8_t s_sin16[16] = {
    0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
};

static nes_entity_t *add_entity_sub(nes_entity_mgr_t *mgr, uint8_t type, uint8_t subtype,
                                    int wx, int wy, int32_t vx, int32_t vy, uint8_t spawned)
{
    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        if (!mgr->list[i].active) {
            mgr->list[i] = (nes_entity_t){
                .type     = type,
                .subtype  = subtype,
                .active   = 1,
                .spawned  = spawned,
                .squished = 0,
                .emerge   = 0,
                .flipped  = 0,
                .hp       = (type == ENT_BOWSER) ? 5 : 1,
                .timer    = 0,
                .home_x   = (int16_t)wx,
                .home_y   = (int16_t)wy,
                .pos_x    = wx << 8,
                .pos_y    = wy << 8,
                .vel_x    = vx,
                .vel_y    = (type == ENT_COIN_POP) ? -(0x0380) : vy
            };
            return &mgr->list[i];
        }
    }
    return NULL;
}

static void add_entity(nes_entity_mgr_t *mgr, uint8_t type, int wx, int wy,
                       int32_t vx, uint8_t spawned)
{
    add_entity_sub(mgr, type, 0, wx, wy, vx, 0, spawned);
}

static void award_combo(nes_entity_mgr_t *mgr, int wx, int wy,
                        uint8_t idx, uint32_t *score, int *lives)
{
    if (idx > 10) idx = 10;
    uint16_t v = s_combo_pts[idx];
    if (v == 1) {
        if (lives) (*lives)++;
        nes_entities_spawn_popup(mgr, wx, wy, 1);
    } else {
        *score += v;
        nes_entities_spawn_popup(mgr, wx, wy, v);
    }
}

static void flip_kill_entity(nes_entity_mgr_t *mgr, nes_entity_t *e,
                             int dir_right, uint16_t pts, uint32_t *score, int *lives)
{
    e->flipped = 1;
    e->squished = 0;
    e->vel_y = -(0x0300);
    e->vel_x = dir_right ? 0x0080 : -0x0080;
    if (pts == 1) {
        if (lives) (*lives)++;
        nes_entities_spawn_popup(mgr, e->pos_x >> 8, e->pos_y >> 8, 1);
    } else if (pts > 0) {
        *score += pts;
        nes_entities_spawn_popup(mgr, e->pos_x >> 8, e->pos_y >> 8, pts);
    }
}

void nes_entities_init_stage(nes_entity_mgr_t *mgr, const uint8_t *enemy_data,
                             nes_area_type_t area_type)
{
    uint8_t hm = mgr->hard_mode;
    uint8_t bw = mgr->bowser_world;
    memset(mgr, 0, sizeof(*mgr));
    mgr->hard_mode = hm;
    mgr->bowser_world = bw;
    (void)area_type;
    int32_t wvx = hm ? -0x00C0 : -0x0080;
    uint8_t goomba_type = hm ? ENT_BUZZY : ENT_GOOMBA;
    uint8_t goomba_sub  = hm ? 2 : 0;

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
        /* ROM $C1DF/$C278: y_row < 13 places the 16px enemy's FEET at row y_row
         * (top Y = y_row*16 + 16, i.e. 16px above the row's top edge when y_row*16+32). */
        int wy = (y_row < 13) ? (y_row * 16 + 16) : 192;
        if (wy < 32) wy = 32;
        if (wy > 192) wy = 192;
        int wy_obj = (y_row < 13) ? (y_row * 16 + 32) : 192;

        if (eid == 0x06) {
            add_entity_sub(mgr, goomba_type, goomba_sub, wx, wy, wvx, 0, 0);
        } else if (eid == 0x37 || eid == 0x39) {
            /* GroupEnemy ($C721): 0x37 -> ground (192), 0x39 -> brick ledge (128) */
            int gwy = (eid == 0x39) ? 128 : 192;
            add_entity_sub(mgr, goomba_type, goomba_sub, wx, gwy, wvx, 0, 0);
            add_entity_sub(mgr, goomba_type, goomba_sub, wx + 24, gwy, wvx, 0, 0);
        } else if (eid == 0x38 || eid == 0x3A) {
            int gwy = (eid == 0x3A) ? 128 : 192;
            add_entity_sub(mgr, goomba_type, goomba_sub, wx, gwy, wvx, 0, 0);
            add_entity_sub(mgr, goomba_type, goomba_sub, wx + 24, gwy, wvx, 0, 0);
            add_entity_sub(mgr, goomba_type, goomba_sub, wx + 48, gwy, wvx, 0, 0);
        } else if (eid == 0x00 || eid == 0x04) {
            add_entity_sub(mgr, ENT_KOOPA, 0, wx, wy, wvx, 0, 0);
        } else if (eid == 0x01 || eid == 0x03) {
            add_entity_sub(mgr, ENT_KOOPA_RED, 1, wx, wy, wvx, 0, 0);
        } else if (eid == 0x3B) {
            add_entity_sub(mgr, ENT_KOOPA, 0, wx, 192, wvx, 0, 0);
            add_entity_sub(mgr, ENT_KOOPA, 0, wx + 24, 192, wvx, 0, 0);
        } else if (eid == 0x3C) {
            add_entity_sub(mgr, ENT_KOOPA, 0, wx, 192, wvx, 0, 0);
            add_entity_sub(mgr, ENT_KOOPA, 0, wx + 24, 192, wvx, 0, 0);
            add_entity_sub(mgr, ENT_KOOPA, 0, wx + 48, 192, wvx, 0, 0);
        } else if (eid == 0x02) {
            add_entity_sub(mgr, ENT_BUZZY, 2, wx, wy, wvx, 0, 0);
        } else if (eid == 0x09 || eid == 0x0E || eid == 0x0F || eid == 0x10) {
            add_entity_sub(mgr, ENT_PARATROOPA, eid, wx, wy,
                           (eid == 0x0F) ? 0 : wvx, 0, 0);
        } else if (eid == 0x05) {
            add_entity(mgr, ENT_HAMMER_BRO, wx, wy, -0x0050, 0);
        } else if (eid == 0x07) {
            add_entity(mgr, ENT_BLOOPER, wx, wy_obj, -0x0060, 0);
        } else if (eid == 0x08 || eid == 0x17) {
            add_entity_sub(mgr, ENT_BULLET, eid, wx, (eid == 0x17) ? wy_obj : wy, -0x0180, 0, 0);
        } else if (eid == 0x0A || eid == 0x0B || eid == 0x14 || eid == 0x15) {
            uint8_t cs = (eid == 0x15) ? 0x14 : eid;
            int32_t cvx = (cs == 0x0A) ? -0x00A0 : (cs == 0x14 ? -0x00C0 : -0x0060);
            add_entity_sub(mgr, ENT_CHEEP, cs, wx, (cs == 0x14) ? 224 : wy_obj,
                           cvx, (cs == 0x14) ? -(0x03C0) : 0, 0);
        } else if (eid == 0x0C) {
            add_entity(mgr, ENT_PODOBOO, wx, 224, 0, 0);
        } else if (eid == 0x0D) {
            add_entity_sub(mgr, ENT_PIRANHA, 0, wx + 8, wy_obj, 0, 0, 0);
        } else if (eid == 0x11) {
            add_entity(mgr, ENT_LAKITU, wx, 56, 0x0100, 0);
        } else if (eid == 0x12) {
            add_entity(mgr, ENT_SPINY, wx, wy, wvx, 0);
        } else if (eid >= 0x1B && eid <= 0x22) {
            add_entity_sub(mgr, ENT_FIREBAR, eid, wx + 4, wy_obj + 4, 0, 0, 0);
        } else if (eid >= 0x24 && eid <= 0x2C) {
            int32_t pvx = (eid == 0x28 || eid == 0x24) ? 0x0060 : (eid == 0x2B || eid == 0x2C ? 0x0080 : 0);
            int32_t pvy = (eid == 0x25 || eid == 0x26) ? 0x0080 : (eid == 0x27 ? -0x0080 : 0);
            add_entity_sub(mgr, ENT_PLATFORM, eid, wx, wy_obj, pvx, pvy, 0);
        } else if (eid == 0x2D) {
            add_entity(mgr, ENT_BOWSER, wx, 152, -0x0030, 0);
        } else if (eid == 0x2F) {
            add_entity(mgr, ENT_SPRING, wx, wy, 0, 0);
        } else if (eid == 0x35) {
            add_entity_sub(mgr, ENT_TOAD_PEACH, (bw >= 8) ? 1 : 0, wx, 176, 0, 0, 0);
        } else if (eid == 0x34) {
            /* Warp Zone marker in EnemyData (geometry already mapped via lvl->warp_col) */
        }
    }
}

void nes_entities_spawn_pipe_piranhas(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                                      int stage_idx, int in_subarea)
{
    if (stage_idx <= 0 || in_subarea || lvl->area_type == AREA_UNDERWATER) return;
    for (int k = 0; k < lvl->num_pipes; k++) {
        int col = lvl->pipe_col[k];
        if (lvl->warp_col >= 0 && col >= lvl->warp_col) continue;
        int wx = col * 16 + 8;
        int wy = (int)lvl->pipe_row[k] * 16 + 32;
        add_entity_sub(mgr, ENT_PIRANHA, 0, wx, wy, 0, 0, 0);
    }
}

void nes_entities_spawn_powerup(nes_entity_mgr_t *mgr, int col, int row, int power_kind)
{
    int wx = col * 16;
    if (power_kind == 0) {
        add_entity(mgr, ENT_COIN_POP, wx, row * 16 + 32 - 16, 0, 1);
        return;
    }
    /* Power-ups spawn inside the block and rise smoothly 16 px behind BG tiles */
    int wy = row * 16 + 32;
    uint8_t type = ENT_MUSHROOM;
    int32_t vx = 0x00A0;
    if (power_kind == 2)      { type = ENT_FIREFLOWER; vx = 0; }
    else if (power_kind == 3) { type = ENT_STAR;       vx = 0x00C0; }
    else if (power_kind == 4) { type = ENT_1UP;        vx = 0x00A0; }
    nes_entity_t *e = add_entity_sub(mgr, type, 0, wx, wy, vx, 0, 1);
    if (e) e->emerge = 32;
}

void nes_entities_spawn_vine(nes_entity_mgr_t *mgr, int col, int row)
{
    nes_entity_t *e = add_entity_sub(mgr, ENT_VINE, 0, col * 16, row * 16 + 32, 0, -(0x0080), 1);
    if (e) e->emerge = 48;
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
        add_entity_sub(mgr, ENT_BRICK_DEBRIS, 0, wx, wy + (k >= 2 ? 8 : 0), vxs[k], vys[k], 1);
    }
}

void nes_entities_spawn_npc(nes_entity_mgr_t *mgr, int wx, int wy, int is_peach)
{
    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        nes_entity_t *e = &mgr->list[i];
        if (e->active && e->type == ENT_TOAD_PEACH) {
            e->subtype = (uint8_t)is_peach;
            e->pos_x   = wx << 8;
            e->pos_y   = wy << 8;
            e->spawned = 1;
            return;
        }
    }
    add_entity_sub(mgr, ENT_TOAD_PEACH, (uint8_t)is_peach, wx, wy, 0, 0, 1);
}

void nes_entities_spawn_popup(nes_entity_mgr_t *mgr, int wx, int wy, uint16_t val)
{
    uint8_t code = 1; /* 100 */
    if (val == 1)          code = 0; /* 1UP */
    else if (val == 200)   code = 2;
    else if (val == 400)   code = 3;
    else if (val == 500)   code = 4;
    else if (val == 800)   code = 5;
    else if (val == 1000)  code = 6;
    else if (val == 2000)  code = 7;
    else if (val == 4000)  code = 8;
    else if (val == 5000)  code = 9;
    else if (val >= 8000)  code = 10;
    add_entity_sub(mgr, ENT_SCORE_POPUP, code, wx, wy, 0, -(0x0080), 1);
}

int nes_entities_count_fireballs(const nes_entity_mgr_t *mgr)
{
    int cnt = 0;
    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        if (mgr->list[i].active && mgr->list[i].type == ENT_FIREBALL) cnt++;
    }
    return cnt;
}

void nes_entities_update_cannons(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                                 int cam_x, int32_t mario_x)
{
    if (lvl->num_cannons <= 0) return;
    mgr->cannon_timer++;
    if ((mgr->cannon_timer % 150u) != 40u) return;
    int mx = mario_x >> 8;
    for (int c = 0; c < lvl->num_cannons; c++) {
        int cx = (int)lvl->cannon_col[c] * 16;
        int cy = (int)lvl->cannon_row[c] * 16 + 32;
        if (cx < cam_x - 8 || cx >= cam_x + NES_SCREEN_W) continue;
        int dx = mx - cx;
        if (dx < 0) dx = -dx;
        if (dx < 24) continue; /* Mario standing right beside cannon suppresses firing */
        int32_t vx = (mx < cx) ? -0x0180 : 0x0180;
        add_entity_sub(mgr, ENT_BULLET, 0, cx, cy, vx, 0, 1);
        audio_note(2, 130.0f, 40, 3, 75);
        break;
    }
}

void nes_entities_on_block_bump(nes_entity_mgr_t *mgr, int col, int row,
                                uint32_t *score, int *lives)
{
    int bx = col * 16;
    int top_y = (row - 1) * 16 + 32;
    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        nes_entity_t *e = &mgr->list[i];
        if (!e->active || !e->spawned || e->flipped || e->squished) continue;
        int ex = e->pos_x >> 8;
        int ey = e->pos_y >> 8;
        if (nes_aabb_hit(bx, top_y - 4, 16, 20, ex, ey, 16, 16)) {
            if (e->type == ENT_MUSHROOM || e->type == ENT_1UP || e->type == ENT_STAR) {
                e->vel_y = -(0x0240);
                e->vel_x = (ex < bx) ? -e->vel_x : (e->vel_x < 0 ? -e->vel_x : e->vel_x);
            } else if (e->type == ENT_GOOMBA || e->type == ENT_KOOPA ||
                       e->type == ENT_KOOPA_RED || e->type == ENT_BUZZY ||
                       e->type == ENT_SPINY || e->type == ENT_HAMMER_BRO) {
                flip_kill_entity(mgr, e, ex >= bx, 100, score, lives);
            } else if (e->type == ENT_SHELL) {
                e->vel_y = -(0x0240);
                e->vel_x = (ex < bx) ? -0x0200 : 0x0200;
            }
        }
    }
}

static int is_walking_type(uint8_t t)
{
    return (t == ENT_GOOMBA || t == ENT_KOOPA || t == ENT_KOOPA_RED ||
            t == ENT_PARATROOPA || t == ENT_BUZZY || t == ENT_SHELL ||
            t == ENT_SPINY || t == ENT_SPINY_EGG || t == ENT_HAMMER_BRO ||
            t == ENT_MUSHROOM || t == ENT_1UP || t == ENT_STAR);
}

static int is_enemy_collidable(uint8_t t)
{
    return (t == ENT_GOOMBA || t == ENT_KOOPA || t == ENT_KOOPA_RED ||
            t == ENT_PARATROOPA || t == ENT_BUZZY || t == ENT_SPINY);
}

void nes_entities_update(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                         int cam_x, int32_t *mario_x, int32_t *mario_y, int32_t *mario_vy,
                         int *on_ground, int *is_big, int is_crouching, int *star_timer,
                         uint32_t *score, uint32_t *coins, int *lives,
                         int *player_hurt, int *climbing_vine, uint8_t *sfx_event)
{
    int mx = *mario_x >> 8;
    int my = *mario_y >> 8;
    int tall = (*is_big >= 1 && !is_crouching);
    int mario_top = tall ? (my - 14) : my;
    int mario_h   = tall ? 30 : 16;

    if (*on_ground) mgr->stomp_chain = 0;
    if (climbing_vine) *climbing_vine = 0;
    if (sfx_event) *sfx_event = NES_SFX_NONE;

    /* Area frenzy spawners ($0712 / $48 Cheep leap, $49 Bullet volley, $4A Stop) */
    for (int k = 0; k < lvl->num_frenzy; k++) {
        int fwx = (int)lvl->frenzy_cols[k] * 16;
        if (mx >= fwx && mx < fwx + 32) {
            mgr->active_frenzy = (lvl->frenzy_types[k] == 0x4A) ? 0 : lvl->frenzy_types[k];
        }
    }
    if (mgr->active_frenzy == 0x48) {
        mgr->frenzy_timer++;
        if ((mgr->frenzy_timer % 44u) == 10u) {
            int cx = cam_x + 32 + (int)((mgr->frenzy_timer * 37u) % 192u);
            int32_t cvx = (cx < mx) ? 0x00E0 : -0x00E0;
            add_entity_sub(mgr, ENT_CHEEP, 0x14, cx, 228, cvx, -0x0480, 1);
        }
    } else if (mgr->active_frenzy == 0x49) {
        mgr->frenzy_timer++;
        if ((mgr->frenzy_timer % 60u) == 20u) {
            int by = 64 + (int)((mgr->frenzy_timer * 29u) % 112u);
            add_entity_sub(mgr, ENT_BULLET, 0x17, cam_x + NES_SCREEN_W, by, -0x0180, 0, 1);
        }
    }

    for (int i = 0; i < NES_MAX_ENEMIES; i++) {
        nes_entity_t *e = &mgr->list[i];
        if (!e->active) continue;

        int ex = e->pos_x >> 8;
        if (!e->spawned) {
            if (ex <= cam_x + NES_SCREEN_W + 16) e->spawned = 1;
            else continue;
        }
        if (ex < cam_x - 64 && e->type != ENT_PLATFORM &&
            e->type != ENT_TOAD_PEACH && e->type != ENT_LAKITU) {
            e->active = 0;
            continue;
        }

        /* Upside-down flip death arc */
        if (e->flipped) {
            e->vel_y += 0x0028;
            if (e->vel_y > 0x0400) e->vel_y = 0x0400;
            e->pos_x += e->vel_x;
            e->pos_y += e->vel_y;
            if ((e->pos_y >> 8) > 248) e->active = 0;
            continue;
        }

        /* Squished Goomba countdown / shell kick grace */
        if (e->squished > 0 && e->type != ENT_SPRING) {
            e->squished--;
            if (e->type == ENT_GOOMBA && e->squished == 0) e->active = 0;
            if (e->type == ENT_GOOMBA) continue;
        }

        /* Smooth 16 px emergence from bumped block (0.5 px/frame * 32 = 16 px, or 48*0.5 = 24 px vine) */
        if (e->emerge > 0) {
            e->emerge--;
            e->pos_y -= 0x0080;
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

        if (e->type == ENT_VINE) {
            int vx = e->pos_x >> 8;
            int vy = e->pos_y >> 8;
            int top_y = vy - 48;
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, vx + 2, top_y, 12, 64)) {
                if (climbing_vine) *climbing_vine = 1;
            }
            continue;
        }

        if (e->type == ENT_PLATFORM) {
            e->timer++;
            int w_px = (e->subtype == 0x2B || e->subtype == 0x2C) ? 32 : 48;
            if (e->subtype == 0x29) {
                if (e->vel_y > 0) e->pos_y += e->vel_y;
                if ((e->pos_y >> 8) > 244) { e->active = 0; continue; }
            } else if (e->subtype == 0x26 || e->subtype == 0x27) {
                /* Continuous wrap-around elevators */
                e->pos_y += e->vel_y;
                int py = e->pos_y >> 8;
                if (e->vel_y > 0 && py > 236) e->pos_y = 32 << 8;
                else if (e->vel_y < 0 && py < 32) e->pos_y = 236 << 8;
            } else if (e->subtype == 0x25) {
                if ((e->timer % 96u) == 0) e->vel_y = -e->vel_y;
                e->pos_y += e->vel_y;
            } else {
                if ((e->timer % 96u) == 0) e->vel_x = -e->vel_x;
                e->pos_x += e->vel_x;
            }
            int px = e->pos_x >> 8;
            int py = e->pos_y >> 8;
            if (*mario_vy >= 0 && mx + 12 > px && mx + 2 < px + w_px &&
                my + 16 >= py && my + 16 <= py + 10) {
                *mario_vy = 0;
                *mario_y = (py - 16) << 8;
                *mario_x += e->vel_x;
                *on_ground = 1;
                if (e->subtype == 0x29 && e->vel_y == 0) e->vel_y = 0x0140;
            }
            continue;
        }

        if (e->type == ENT_SPRING) {
            int sy = e->pos_y >> 8;
            if (e->squished > 0) {
                e->squished--;
                int comp_off = (e->squished > 6) ? 6 : 10;
                *mario_y = ((sy + comp_off) - 16) << 8;
                *mario_vy = 0;
                *on_ground = 1;
                if (e->squished == 0) {
                    *mario_vy = mgr->jump_held ? -(0x0900) : -(0x0580);
                    *on_ground = 0;
                    audio_note(0, 587.33f, 120, 1, 95);
                }
            } else if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, ex, sy, 16, 20) && *mario_vy >= 0) {
                e->squished = 12;
                *mario_vy = 0;
            }
            continue;
        }

        if (e->type == ENT_FIREBAR) {
            int dir = (e->subtype == 0x1D || e->subtype == 0x1E || e->subtype == 0x21 || e->subtype == 0x22) ? -1 : 1;
            int spd = (e->subtype == 0x1C || e->subtype == 0x1E || e->subtype == 0x20 || e->subtype == 0x22) ? 2 : 1;
            int balls = (e->subtype >= 0x1F) ? 12 : 6;
            e->timer++;
            int angle = ((int)(e->timer >> 3) * spd * dir) & 15;
            int fy_base = e->pos_y >> 8;
            for (int k = 1; k < balls; k++) {
                int fx = ex + (s_sin16[(angle + 4) & 15] * k * 7) / 16;
                int fy = fy_base + (s_sin16[angle] * k * 7) / 16;
                if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, fx, fy, 8, 8)) {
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
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, ex, e->pos_y >> 8, 12, 12)) {
                if (*star_timer == 0) *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_PIRANHA) {
            /* Smooth emergence cycle: 30 wait -> 24 rise -> 36 hold -> 24 sink */
            int cyc = (int)(e->timer % 114u);
            int dx_m = mx + 8 - (ex + 8);
            if (dx_m < 0) dx_m = -dx_m;
            if (cyc == 0 && dx_m < 24) {
                e->pos_y = e->home_y << 8;
                continue;
            }
            e->timer++;
            int offset = 0;
            if (cyc >= 30 && cyc < 54)      offset = cyc - 30;
            else if (cyc >= 54 && cyc < 90) offset = 24;
            else if (cyc >= 90)             offset = 24 - (cyc - 90);
            e->pos_y = (e->home_y - offset) << 8;
            if (offset > 6) {
                if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, ex + 2, e->pos_y >> 8, 12, 20)) {
                    if (*star_timer > 0) {
                        flip_kill_entity(mgr, e, 1, 200, score, lives);
                    } else {
                        *player_hurt = 1;
                    }
                }
            }
            continue;
        }

        if (e->type == ENT_HAMMER) {
            e->vel_y += 0x0024;
            e->pos_x += e->vel_x;
            e->pos_y += e->vel_y;
            if ((e->pos_y >> 8) > 240) { e->active = 0; continue; }
            if (*star_timer == 0 && nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, e->pos_y >> 8, 8, 8)) {
                *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BOWSER_FIRE) {
            e->pos_x += e->vel_x;
            e->pos_y += e->vel_y;
            if (e->vel_y != 0 && (e->pos_y >> 8) == e->home_y) e->vel_y = 0;
            if (*star_timer == 0 && nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, e->pos_y >> 8, 16, 8)) {
                *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BULLET) {
            e->pos_x += e->vel_x;
            int ey = e->pos_y >> 8;
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, ey, 14, 14)) {
                if (*star_timer > 0 || (*mario_vy > 0 && (my + 14) <= (ey + 8))) {
                    flip_kill_entity(mgr, e, e->vel_x > 0, 200, score, lives);
                    if (*star_timer == 0) *mario_vy = -(0x0280);
                    if (sfx_event) *sfx_event = NES_SFX_STOMP;
                } else {
                    *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_LAKITU) {
            e->timer++;
            int retreat = (mx >= (lvl->width_cols - 24) * 16);
            int target_x = retreat ? (cam_x - 48) : (mx + 32 + s_sin16[(e->timer >> 4) & 15] * 2);
            if ((e->pos_x >> 8) < target_x) e->pos_x += 0x0120;
            else if ((e->pos_x >> 8) > target_x) e->pos_x -= 0x0120;
            if (!retreat && (e->timer % 150u) == 60u) {
                add_entity_sub(mgr, ENT_SPINY_EGG, 0, e->pos_x >> 8, (e->pos_y >> 8) + 8,
                               (mx < (e->pos_x >> 8)) ? -0x0040 : 0x0040, -(0x01C0), 1);
            }
            int ey = e->pos_y >> 8;
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, ey, 14, 16)) {
                if (*star_timer > 0 || (*mario_vy > 0 && (my + 14) <= (ey + 10))) {
                    flip_kill_entity(mgr, e, 1, 800, score, lives);
                    if (*star_timer == 0) *mario_vy = -(0x0280);
                    if (sfx_event) *sfx_event = NES_SFX_STOMP;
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
                e->vel_y += 0x0018;
                e->pos_y += e->vel_y;
                if ((e->pos_y >> 8) > 236) {
                    e->pos_y = 228 << 8;
                    e->vel_y = -(0x03C0);
                }
                int ey = e->pos_y >> 8;
                if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, ey, 14, 14)) {
                    if (*star_timer > 0 || (*mario_vy > 0 && (my + 14) <= (ey + 8))) {
                        flip_kill_entity(mgr, e, 1, 200, score, lives);
                        if (*star_timer == 0) *mario_vy = -(0x0280);
                    } else {
                        *player_hurt = 1;
                    }
                }
            } else {
                e->pos_y += (s_sin16[(e->timer >> 3) & 15] << 2);
                if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, e->pos_y >> 8, 14, 14)) {
                    if (*star_timer > 0) flip_kill_entity(mgr, e, 1, 200, score, lives);
                    else *player_hurt = 1;
                }
            }
            continue;
        }

        if (e->type == ENT_BLOOPER) {
            e->timer++;
            if ((e->timer & 31u) == 0) {
                e->pos_x += (mx < ex) ? -(8 << 8) : (8 << 8);
                e->pos_y += (my < (e->pos_y >> 8)) ? -(10 << 8) : (6 << 8);
                if ((e->pos_y >> 8) < 44) e->pos_y = 44 << 8;
            }
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, e->pos_y >> 8, 14, 18)) {
                if (*star_timer > 0) flip_kill_entity(mgr, e, 1, 200, score, lives);
                else *player_hurt = 1;
            }
            continue;
        }

        if (e->type == ENT_BOWSER) {
            e->timer++;
            if ((e->timer % 64u) == 0) e->vel_x = -e->vel_x;
            /* Periodic jump so Mario can run underneath Bowser */
            if ((e->timer % 120u) == 0 && (e->pos_y >> 8) >= 152) e->vel_y = -(0x02C0);
            e->vel_y += 0x0012;
            e->pos_y += e->vel_y;
            if ((e->pos_y >> 8) >= 152) { e->pos_y = 152 << 8; e->vel_y = 0; }
            e->pos_x += e->vel_x;
            if (e->pos_x < ((e->home_x - 48) << 8)) { e->pos_x = (e->home_x - 48) << 8; e->vel_x = 0x0030; }
            if (e->pos_x > ((e->home_x + 48) << 8)) { e->pos_x = (e->home_x + 48) << 8; e->vel_x = -0x0030; }

            if ((e->timer % 105u) == 40u) {
                int target_y = (my < 144) ? 136 : 168;
                nes_entity_t *bf = add_entity_sub(mgr, ENT_BOWSER_FIRE, 0,
                                                  (e->pos_x >> 8) - 8, (e->pos_y >> 8) + 8,
                                                  -0x0180, (target_y < (e->pos_y >> 8)) ? -0x0080 : 0x0080, 1);
                if (bf) bf->home_y = (int16_t)target_y;
                if (sfx_event) *sfx_event = NES_SFX_BOWSER_FLAME;
            }
            /* Hammers thrown in World 6+ castles (ROM WorldNumber >= 5) */
            if ((e->timer % 80u) == 10u && (mgr->bowser_world >= 6)) {
                add_entity_sub(mgr, ENT_HAMMER, 0, e->pos_x >> 8, e->pos_y >> 8, -0x0100, -0x0300, 1);
            }
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, e->pos_x >> 8, e->pos_y >> 8, 28, 28)) {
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
                if (!t->active || !t->spawned || t->flipped) continue;
                if (is_enemy_collidable(t->type) || t->type == ENT_HAMMER_BRO ||
                    t->type == ENT_PIRANHA || t->type == ENT_BOWSER || t->type == ENT_SHELL ||
                    t->type == ENT_CHEEP || t->type == ENT_BLOOPER || t->type == ENT_LAKITU) {
                    int tw = (t->type == ENT_BOWSER) ? 28 : 16;
                    int th = (t->type == ENT_BOWSER) ? 28 : 16;
                    if (nes_aabb_hit(fx, fy, 8, 8, t->pos_x >> 8, t->pos_y >> 8, tw, th)) {
                        e->active = 0;
                        if (t->type == ENT_BUZZY || (t->type == ENT_SHELL && t->subtype == 2)) {
                            /* Buzzy Beetle shell is fireproof! */
                            if (sfx_event) *sfx_event = NES_SFX_BUMP_KILL;
                        } else if (t->type == ENT_BOWSER) {
                            if (--t->hp == 0) {
                                /* ROM $D736 FakeBowser reveal in Worlds 1..7 when killed by fireballs */
                                static const uint8_t s_fake_types[7] = {
                                    ENT_GOOMBA, ENT_KOOPA, ENT_BUZZY, ENT_SPINY,
                                    ENT_LAKITU, ENT_BLOOPER, ENT_HAMMER_BRO
                                };
                                if (mgr->bowser_world >= 1 && mgr->bowser_world <= 7) {
                                    t->type = s_fake_types[mgr->bowser_world - 1];
                                    t->subtype = (t->type == ENT_BUZZY) ? 2 : 0;
                                }
                                flip_kill_entity(mgr, t, 1, 5000, score, lives);
                            } else {
                                *score += 100;
                            }
                        } else {
                            flip_kill_entity(mgr, t, e->vel_x > 0, 200, score, lives);
                            if (sfx_event) *sfx_event = NES_SFX_KICK;
                        }
                        break;
                    }
                }
            }
            continue;
        }

        /* Walking enemies, Paratroopa, Spiny Egg & Power-Ups */
        if (is_walking_type(e->type) || e->type == ENT_FIREFLOWER) {
            e->timer++;
            if (e->type == ENT_PARATROOPA && e->subtype == 0x0F) {
                /* Red vertical sine Paratroopa */
                e->pos_y = (e->home_y + s_sin16[(e->timer >> 3) & 15] * 2) << 8;
            } else if (e->type == ENT_PARATROOPA && e->subtype == 0x10) {
                /* Green horizontal sine Paratroopa */
                e->pos_x = (e->home_x + s_sin16[(e->timer >> 3) & 15] * 3) << 8;
            } else if (e->type != ENT_FIREFLOWER) {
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
                    } else if (e->type == ENT_SPINY_EGG) {
                        e->type = ENT_SPINY;
                        e->vel_y = 0;
                        e->vel_x = (mx < (e->pos_x >> 8)) ? -0x0080 : 0x0080;
                    } else {
                        e->vel_y = 0;
                    }
                }
                if (e->vel_y < 0) {
                    int row_t = (py - 32) >> 4;
                    if (nes_level_is_solid(lvl, col_l, row_t) || nes_level_is_solid(lvl, col_r, row_t)) {
                        e->vel_y = 0;
                    }
                }
                if ((e->pos_y >> 8) > 248) { e->active = 0; continue; }
            }

            /* Shell wake-up after 240 stationary frames */
            if (e->type == ENT_SHELL && e->vel_x == 0) {
                if (e->timer >= 240) {
                    e->type = (e->subtype == 1) ? ENT_KOOPA_RED :
                              (e->subtype == 2) ? ENT_BUZZY : ENT_KOOPA;
                    e->vel_x = -0x0080;
                    e->timer = 0;
                }
            }

            /* Enemy-vs-enemy turnaround for walking enemies */
            if (is_enemy_collidable(e->type)) {
                int ex0 = e->pos_x >> 8, ey0 = e->pos_y >> 8;
                for (int j = i + 1; j < NES_MAX_ENEMIES; j++) {
                    nes_entity_t *o = &mgr->list[j];
                    if (!o->active || !o->spawned || o->flipped || !is_enemy_collidable(o->type)) continue;
                    if (nes_aabb_hit(ex0, ey0, 14, 16, o->pos_x >> 8, o->pos_y >> 8, 14, 16)) {
                        e->vel_x = -e->vel_x;
                        o->vel_x = -o->vel_x;
                    }
                }
            }

            /* Moving shell flip-kills other enemies with shell combo chain */
            if (e->type == ENT_SHELL && e->vel_x != 0) {
                int sx = e->pos_x >> 8, sy = e->pos_y >> 8;
                for (int j = 0; j < NES_MAX_ENEMIES; j++) {
                    if (i == j) continue;
                    nes_entity_t *t = &mgr->list[j];
                    if (!t->active || !t->spawned || t->flipped) continue;
                    if (is_enemy_collidable(t->type) || t->type == ENT_HAMMER_BRO ||
                        t->type == ENT_SHELL || t->type == ENT_PIRANHA) {
                        if (nes_aabb_hit(sx, sy, 14, 16, t->pos_x >> 8, t->pos_y >> 8, 14, 16)) {
                            uint8_t idx = (mgr->stomp_chain < 10) ? mgr->stomp_chain++ : 10;
                            flip_kill_entity(mgr, t, e->vel_x > 0, s_combo_pts[idx], score, lives);
                            if (sfx_event) *sfx_event = NES_SFX_KICK;
                        }
                    }
                }
            }

            /* Hammer Bro periodically hops and throws a hammer toward Mario */
            if (e->type == ENT_HAMMER_BRO) {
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
            if (nes_aabb_hit(mx + 2, mario_top, 12, mario_h, ex + 1, ey + 1, 14, 15)) {
                if (e->type == ENT_1UP) {
                    e->active = 0;
                    if (lives) (*lives)++;
                    nes_entities_spawn_popup(mgr, ex, ey, 1);
                    if (sfx_event) *sfx_event = NES_SFX_1UP_GET;
                } else if (e->type == ENT_MUSHROOM || e->type == ENT_FIREFLOWER) {
                    e->active = 0;
                    if (*is_big < 1) *is_big = 1;
                    else if (e->type == ENT_FIREFLOWER) *is_big = 2;
                    *score += 1000;
                    nes_entities_spawn_popup(mgr, ex, ey, 1000);
                    if (sfx_event) *sfx_event = NES_SFX_POWERUP_GET;
                } else if (e->type == ENT_STAR) {
                    e->active = 0;
                    *star_timer = 600;
                    *score += 1000;
                    nes_entities_spawn_popup(mgr, ex, ey, 1000);
                    if (sfx_event) *sfx_event = NES_SFX_POWERUP_GET;
                } else if (*star_timer > 0) {
                    flip_kill_entity(mgr, e, mx < ex, 200, score, lives);
                    if (sfx_event) *sfx_event = NES_SFX_KICK;
                } else if (e->type == ENT_SPINY || e->type == ENT_SPINY_EGG) {
                    *player_hurt = 1;
                } else if (e->type == ENT_SHELL) {
                    if (e->vel_x == 0) {
                        e->vel_x = (mx < ex) ? 0x0300 : -0x0300;
                        e->squished = 10;
                        e->timer = 0;
                        award_combo(mgr, ex, ey, 2, score, lives); /* 400 pt */
                        if (sfx_event) *sfx_event = NES_SFX_KICK;
                    } else if (e->squished > 0) {
                        /* Kick cooldown frames */
                    } else if (*mario_vy > 0 && (my + 14) <= (ey + 10)) {
                        e->vel_x = 0;
                        e->timer = 0;
                        *mario_vy = -(0x0240);
                        if (sfx_event) *sfx_event = NES_SFX_STOMP;
                    } else {
                        *player_hurt = 1;
                    }
                } else {
                    if (*mario_vy > 0 && (my + 14) <= (ey + 10)) {
                        *mario_vy = -(0x0280);
                        *on_ground = 0;
                        uint8_t idx = (mgr->stomp_chain < 10) ? mgr->stomp_chain++ : 10;
                        award_combo(mgr, ex, ey, idx, score, lives);
                        if (sfx_event) *sfx_event = NES_SFX_STOMP;
                        if (e->type == ENT_GOOMBA) {
                            e->squished = 24;
                            e->vel_x = 0;
                        } else if (e->type == ENT_PARATROOPA) {
                            e->type = (e->subtype == 0x0F) ? ENT_KOOPA_RED : ENT_KOOPA;
                            e->subtype = (e->type == ENT_KOOPA_RED) ? 1 : 0;
                            e->vel_x = -0x0080;
                        } else if (e->type == ENT_KOOPA || e->type == ENT_KOOPA_RED || e->type == ENT_BUZZY) {
                            e->subtype = (e->type == ENT_BUZZY) ? 2 : (e->type == ENT_KOOPA_RED ? 1 : 0);
                            e->type = ENT_SHELL;
                            e->vel_x = 0;
                            e->timer = 0;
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

static inline void emit_oam(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
                            uint8_t tile, uint8_t attr)
{
    if (*oam_idx >= 64) return;
    if (sx < 0 || sx >= NES_SCREEN_W || sy < 0 || sy >= NES_SCREEN_H) return;
    ppu->oam[(*oam_idx)++] = (nes_oam_entry_t){
        .y = (uint8_t)sy, .tile = tile, .attr = attr, .x = (uint8_t)sx
    };
}

static void emit_2x2(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
                     uint8_t t0, uint8_t t1, uint8_t t2, uint8_t t3, uint8_t attr)
{
    if (*oam_idx + 4 > 64) return;
    uint8_t flip_h = attr & NES_OAM_FLIP_H;
    uint8_t flip_v = attr & NES_OAM_FLIP_V;
    uint8_t tl = flip_h ? t1 : t0, tr = flip_h ? t0 : t1;
    uint8_t bl = flip_h ? t3 : t2, br = flip_h ? t2 : t3;
    if (flip_v) {
        uint8_t tmp = tl; tl = bl; bl = tmp;
        tmp = tr; tr = br; br = tmp;
    }
    emit_oam(ppu, oam_idx, sx,     sy,     tl, attr);
    emit_oam(ppu, oam_idx, sx + 8, sy,     tr, attr);
    emit_oam(ppu, oam_idx, sx,     sy + 8, bl, attr);
    emit_oam(ppu, oam_idx, sx + 8, sy + 8, br, attr);
}

static void emit_2x2_sym(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
                         uint8_t top_t, uint8_t bot_t, uint8_t attr)
{
    if (*oam_idx + 4 > 64) return;
    uint8_t tl = top_t, tr = top_t, bl = bot_t, br = bot_t;
    if (attr & NES_OAM_FLIP_V) {
        uint8_t tmp = tl; tl = bl; bl = tmp;
        tmp = tr; tr = br; br = tmp;
    }
    emit_oam(ppu, oam_idx, sx,     sy,     tl, attr & (uint8_t)~NES_OAM_FLIP_H);
    emit_oam(ppu, oam_idx, sx + 8, sy,     tr, attr | NES_OAM_FLIP_H);
    emit_oam(ppu, oam_idx, sx,     sy + 8, bl, attr & (uint8_t)~NES_OAM_FLIP_H);
    emit_oam(ppu, oam_idx, sx + 8, sy + 8, br, attr | NES_OAM_FLIP_H);
}

void nes_entities_render(const nes_entity_mgr_t *mgr, nes_ppu_t *ppu,
                         int cam_x, uint32_t frame, int *oam_idx)
{
    for (int i = 0; i < NES_MAX_ENEMIES && (*oam_idx + 4) <= 64; i++) {
        const nes_entity_t *e = &mgr->list[i];
        if (!e->active || !e->spawned) continue;

        int sx = (e->pos_x >> 8) - cam_x;
        int sy = e->pos_y >> 8;
        if (sx < -48 || sx >= NES_SCREEN_W || sy < -32 || sy >= NES_SCREEN_H) continue;

        uint8_t walk = (uint8_t)((frame >> 3) & 1);
        uint8_t behind = (e->emerge > 0) ? NES_OAM_BEHIND_BG : 0;
        uint8_t vflip  = e->flipped ? NES_OAM_FLIP_V : 0;

        if (e->type == ENT_GOOMBA) {
            if (e->squished) {
                emit_oam(ppu, oam_idx, sx,     sy + 8, 0xEF, 3);
                emit_oam(ppu, oam_idx, sx + 8, sy + 8, 0xEF, 3 | NES_OAM_FLIP_H);
            } else {
                emit_2x2(ppu, oam_idx, sx, sy, 0x70, 0x71, 0x72, 0x73, 3 | (walk ? NES_OAM_FLIP_H : 0) | vflip);
            }
        } else if (e->type == ENT_KOOPA || e->type == ENT_KOOPA_RED || e->type == ENT_PARATROOPA) {
            /* Overworld/UG Palettes: Pal 1 = Green (1A 30 27), Pal 2 = Red (16 30 27) */
            uint8_t pal = (e->type == ENT_KOOPA_RED || (e->type == ENT_PARATROOPA && e->subtype == 0x0F)) ? 2 : 1;
            if (e->flipped) {
                emit_2x2_sym(ppu, oam_idx, sx, sy, 0x6E, 0x6F, pal | NES_OAM_FLIP_V);
            } else {
                /* CHR-ROM Koopa sprites face RIGHT; H-flip when moving left (vel_x <= 0) */
                uint8_t flip = (e->vel_x <= 0) ? NES_OAM_FLIP_H : 0;
                uint8_t head = walk ? 0xA0 : 0xA5;
                uint8_t wing = walk ? 0x6B : 0x69;
                uint8_t m_l  = (e->type == ENT_PARATROOPA) ? (walk ? 0x6C : 0x6A) : (walk ? 0xA1 : 0xA6);
                uint8_t m_r  = walk ? 0xA2 : 0xA7;
                uint8_t b_l  = walk ? 0xA3 : 0xA8;
                uint8_t b_r  = walk ? 0xA4 : 0xA9;
                if (*oam_idx + 6 <= 64) {
                    emit_oam(ppu, oam_idx, flip ? sx : sx + 8, sy - 8, head, pal | flip);
                    if (e->type == ENT_PARATROOPA) {
                        emit_oam(ppu, oam_idx, flip ? sx + 8 : sx, sy - 8, wing, pal | flip);
                    }
                    emit_2x2(ppu, oam_idx, sx, sy, m_l, m_r, b_l, b_r, pal | flip);
                }
            }
        } else if (e->type == ENT_BUZZY) {
            uint8_t flip = (e->vel_x <= 0) ? NES_OAM_FLIP_H : 0;
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0xAE, 0xAF, 0xB0, 0xB1, 3 | flip | vflip);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0xAA, 0xAB, 0xAC, 0xAD, 3 | flip | vflip);
        } else if (e->type == ENT_SHELL) {
            uint8_t pal = (e->subtype == 1) ? 2 : (e->subtype == 2 ? 3 : 1);
            uint8_t waking = (e->vel_x == 0 && e->timer > 180 && ((frame >> 2) & 1)) ? 1 : 0;
            uint8_t bt = waking ? 0x6D : 0x6F;
            emit_2x2_sym(ppu, oam_idx, sx, sy, 0x6E, bt, pal | vflip);
        } else if (e->type == ENT_SPINY_EGG) {
            emit_2x2(ppu, oam_idx, sx, sy, 0x8E, 0x8F, 0x94, 0x95, 2 | (walk ? NES_OAM_FLIP_H : 0));
        } else if (e->type == ENT_SPINY) {
            uint8_t flip = (e->vel_x <= 0) ? NES_OAM_FLIP_H : 0;
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0x9A, 0x9B, 0x9C, 0x9D, 2 | flip | vflip);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0x96, 0x97, 0x98, 0x99, 2 | flip | vflip);
        } else if (e->type == ENT_BLOOPER) {
            uint8_t bt = walk ? 0xDF : 0xDD;
            emit_2x2_sym(ppu, oam_idx, sx, sy, 0xDC, bt, 3 | vflip);
        } else if (e->type == ENT_CHEEP) {
            uint8_t flip = (e->vel_x <= 0) ? NES_OAM_FLIP_H : 0;
            uint8_t pal  = (e->subtype == 0x0B) ? 1 : 2;
            if (walk) emit_2x2(ppu, oam_idx, sx, sy, 0xB6, 0xB3, 0xB7, 0xB5, pal | flip | vflip);
            else      emit_2x2(ppu, oam_idx, sx, sy, 0xB2, 0xB3, 0xB4, 0xB5, pal | flip | vflip);
        } else if (e->type == ENT_LAKITU) {
            if (*oam_idx + 6 <= 64) {
                emit_oam(ppu, oam_idx, sx,     sy - 8, 0xB9, 1 | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy - 8, 0xB8, 1 | vflip);
                emit_oam(ppu, oam_idx, sx,     sy,     0xBB, 1 | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy,     0xBA, 1 | vflip);
                emit_oam(ppu, oam_idx, sx,     sy + 8, 0xBC, 1 | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy + 8, 0xBC, 1 | NES_OAM_FLIP_H | vflip);
            }
        } else if (e->type == ENT_HAMMER_BRO) {
            if (*oam_idx + 6 <= 64) {
                emit_oam(ppu, oam_idx, sx,     sy - 8, 0x7A, 1 | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy - 8, 0x7B, 1 | vflip);
                emit_2x2(ppu, oam_idx, sx, sy, 0xDA, 0xDB, 0xD8, 0xD8, 1 | vflip);
            }
        } else if (e->type == ENT_PIRANHA) {
            uint8_t t0 = walk ? 0xEC : 0xE5;
            uint8_t t1 = walk ? 0xED : 0xE6;
            uint8_t t2 = walk ? 0xEE : 0xEB;
            if (*oam_idx + 6 <= 64) {
                emit_oam(ppu, oam_idx, sx,     sy,      t0, 1 | NES_OAM_BEHIND_BG | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy,      t0, 1 | NES_OAM_FLIP_H | NES_OAM_BEHIND_BG | vflip);
                emit_oam(ppu, oam_idx, sx,     sy + 8,  t1, 1 | NES_OAM_BEHIND_BG | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy + 8,  t1, 1 | NES_OAM_FLIP_H | NES_OAM_BEHIND_BG | vflip);
                emit_oam(ppu, oam_idx, sx,     sy + 16, t2, 1 | NES_OAM_BEHIND_BG | vflip);
                emit_oam(ppu, oam_idx, sx + 8, sy + 16, t2, 1 | NES_OAM_FLIP_H | NES_OAM_BEHIND_BG | vflip);
            }
        } else if (e->type == ENT_BULLET) {
            uint8_t flip = (e->vel_x <= 0) ? NES_OAM_FLIP_H : 0;
            emit_2x2(ppu, oam_idx, sx, sy, 0xE7, 0xE8, 0xE9, 0xEA, 3 | flip | vflip);
        } else if (e->type == ENT_PODOBOO) {
            emit_oam(ppu, oam_idx, sx, sy, 0x64, 2 | (e->vel_y > 0 ? NES_OAM_FLIP_V : 0));
        } else if (e->type == ENT_PLATFORM) {
            int n_tiles = (e->subtype == 0x2B || e->subtype == 0x2C) ? 4 : 6;
            for (int k = 0; k < n_tiles && *oam_idx < 64; k++) {
                emit_oam(ppu, oam_idx, sx + k * 8, sy, 0x5B, 2);
            }
        } else if (e->type == ENT_SPRING) {
            uint8_t st = (e->squished > 0) ? 0x51 : 0x50;
            int comp_dy = (e->squished > 6) ? 4 : (e->squished > 0 ? 8 : 0);
            emit_oam(ppu, oam_idx, sx,     sy + comp_dy, st, 2);
            emit_oam(ppu, oam_idx, sx + 8, sy + comp_dy, st, 2 | NES_OAM_FLIP_H);
        } else if (e->type == ENT_TOAD_PEACH) {
            if (*oam_idx + 6 <= 64) {
                if (e->subtype) {
                    /* Princess Peach ($E7EC: 7D 7C / D1 8C / D3 D2, H-flipped facing left) */
                    emit_oam(ppu, oam_idx, sx,     sy - 8, 0x7C, 2 | NES_OAM_FLIP_H);
                    emit_oam(ppu, oam_idx, sx + 8, sy - 8, 0x7D, 2 | NES_OAM_FLIP_H);
                    emit_2x2(ppu, oam_idx, sx, sy, 0xD1, 0x8C, 0xD3, 0xD2, 2 | NES_OAM_FLIP_H);
                } else {
                    emit_oam(ppu, oam_idx, sx,     sy - 8, 0xCD, 2);
                    emit_oam(ppu, oam_idx, sx + 8, sy - 8, 0xCD, 2 | NES_OAM_FLIP_H);
                    emit_2x2_sym(ppu, oam_idx, sx, sy, 0xCE, 0xCF, 2);
                }
            }
        } else if (e->type == ENT_FIREBAR) {
            int dir = (e->subtype == 0x1D || e->subtype == 0x1E || e->subtype == 0x21 || e->subtype == 0x22) ? -1 : 1;
            int spd = (e->subtype == 0x1C || e->subtype == 0x1E || e->subtype == 0x20 || e->subtype == 0x22) ? 2 : 1;
            int balls = (e->subtype >= 0x1F) ? 12 : 6;
            int angle = ((int)(e->timer >> 3) * spd * dir) & 15;
            for (int k = 0; k < balls && *oam_idx < 64; k++) {
                int fx = sx + (s_sin16[(angle + 4) & 15] * k * 7) / 16;
                int fy = sy + (s_sin16[angle] * k * 7) / 16;
                emit_oam(ppu, oam_idx, fx, fy, 0x64, 2);
            }
        } else if (e->type == ENT_SCORE_POPUP) {
            static const uint8_t s_pop_l[11] = { 0xFD, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA };
            uint8_t tl = s_pop_l[e->subtype < 11 ? e->subtype : 1];
            uint8_t tr = (e->subtype == 0) ? 0xFE : 0xFB;
            if (*oam_idx + 3 <= 64) {
                emit_oam(ppu, oam_idx, sx,     sy, tl, 1);
                emit_oam(ppu, oam_idx, sx + 8, sy, tr, 1);
                if (e->subtype >= 6) {
                    emit_oam(ppu, oam_idx, sx + 12, sy, 0xFB, 1);
                }
            }
        } else if (e->type == ENT_STAR) {
            uint8_t spal = (uint8_t)((frame >> 1) & 3u);
            emit_2x2_sym(ppu, oam_idx, sx, sy, 0x8D, 0xE4, spal | behind);
        } else if (e->type == ENT_VINE) {
            int segs = 4;
            for (int k = 0; k < segs && *oam_idx + 2 <= 64; k++) {
                int vy = sy - k * 16;
                if (vy >= 32) {
                    emit_oam(ppu, oam_idx, sx, vy,     0xE0, 1 | NES_OAM_BEHIND_BG);
                    emit_oam(ppu, oam_idx, sx, vy + 8, 0xE1, 1 | NES_OAM_BEHIND_BG);
                }
            }
        } else if (e->type == ENT_BOWSER) {
            if (*oam_idx + 16 <= 64) {
                emit_2x2(ppu, oam_idx, sx,      sy,      0xC0, 0xC1, 0xC2, 0xC3, 1 | vflip);
                emit_2x2(ppu, oam_idx, sx + 16, sy,      0xC4, 0xC5, 0xC6, 0xC7, 1 | vflip);
                emit_2x2(ppu, oam_idx, sx,      sy + 16, 0xC8, 0xC9, 0xCA, 0xCB, 1 | vflip);
                emit_2x2(ppu, oam_idx, sx + 16, sy + 16, 0xCC, 0xC5, walk ? 0xF0 : 0xF2, walk ? 0xF1 : 0xF3, 1 | vflip);
            }
        } else if (e->type == ENT_MUSHROOM) {
            emit_2x2(ppu, oam_idx, sx, sy, 0x76, 0x77, 0x78, 0x79, 2 | behind);
        } else if (e->type == ENT_1UP) {
            emit_2x2(ppu, oam_idx, sx, sy, 0x76, 0x77, 0x78, 0x79, 1 | behind);
        } else if (e->type == ENT_HAMMER) {
            uint8_t ht = ((frame >> 2) & 1) ? 0xD4 : 0xD5;
            emit_oam(ppu, oam_idx, sx, sy, ht, 2);
        } else if (e->type == ENT_BOWSER_FIRE) {
            uint8_t bf = ((frame >> 2) & 1) ? 0xF4 : 0xF5;
            emit_oam(ppu, oam_idx, sx,     sy, bf, 2);
            emit_oam(ppu, oam_idx, sx + 8, sy, bf, 2 | NES_OAM_FLIP_V);
        } else if (e->type == ENT_FIREFLOWER) {
            uint8_t fpal = (uint8_t)((frame >> 1) & 3u);
            emit_2x2_sym(ppu, oam_idx, sx, sy, 0xD6, 0xD9, fpal | behind);
        } else if (e->type == ENT_FIREBALL) {
            uint8_t ft = ((frame >> 1) & 1) ? 0x64 : 0x65;
            emit_oam(ppu, oam_idx, sx, sy, ft, 2);
        } else if (e->type == ENT_COIN_POP) {
            uint8_t ct = (uint8_t)(0x60 + ((frame >> 1) & 3u));
            emit_oam(ppu, oam_idx, sx + 4, sy,     ct, 2);
            emit_oam(ppu, oam_idx, sx + 4, sy + 8, ct, 2 | NES_OAM_FLIP_V);
        } else if (e->type == ENT_BRICK_DEBRIS) {
            uint8_t rot = ((frame >> 2) & 1) ? NES_OAM_FLIP_H : 0;
            emit_oam(ppu, oam_idx, sx, sy, 0x84, 3 | rot);
        }
    }
}
