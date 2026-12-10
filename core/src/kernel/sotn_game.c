/*
 * sotn_game.c - Forest Entry Cutscene & Castle Entrance (NO3) Playable Engine
 *
 * Portable C11 implementation shared between bare-metal ARM32 and host tests.
 */
#include "sotn_game.h"
#include <stdio.h>
#include <string.h>

#define FP_ONE        0x00010000
#define FP_HALF       0x00008000
#define ALU_HALF_W    6
#define ALU_STAND_H   38
#define ALU_CROUCH_H  24

#define CUTSCENE_RUN_END    240u
#define CUTSCENE_LEAP_END   315u
#define CUTSCENE_FADE_END   360u
#define GATE_ARRIVAL_FRAMES 32u

static const int s_candle_x[SOTN_MAX_CANDLES] = { 128, 224, 352, 464, 624 };

static void push_afterimage(sotn_game_t *g, int x, int y, uint8_t slot, uint8_t facing_left, uint8_t ttl)
{
    sotn_afterimg_t *a = &g->afterimg[g->afterimg_head];
    g->afterimg_head = (g->afterimg_head + 1) % SOTN_MAX_AFTERIMG;
    a->active = 1;
    a->x = x;
    a->y = y;
    a->slot = slot;
    a->facing_left = facing_left;
    a->ttl = ttl;
}

static void spawn_spark(sotn_game_t *g, int x, int y)
{
    for (int i = 0; i < SOTN_MAX_SPARKS; i++) {
        if (g->sparks[i].ttl <= 0) {
            g->sparks[i].x = x;
            g->sparks[i].y = y;
            g->sparks[i].ttl = 8;
            return;
        }
    }
    g->sparks[0].x = x;
    g->sparks[0].y = y;
    g->sparks[0].ttl = 8;
}

static uint8_t room_coll_at(const sotn_room_t *r, int tx, int ty)
{
    if (tx < 0 || tx >= r->w_tiles) return SOTN_COLL_SOLID;
    if (ty < 0) return SOTN_COLL_SOLID;
    if (ty >= r->h_tiles) return SOTN_COLL_SOLID;
    return r->coll[ty * r->w_tiles + tx];
}

static void setup_alucard_defaults(sotn_game_t *g)
{
    memset(&g->phys, 0, sizeof(g->phys));
    g->phys.grav     = 0x003400; /* ~0.203 px/frame^2 */
    g->phys.max_fall = 0x058000; /* 5.5 px/frame */
    g->phys.max_run  = 0x01C000; /* 1.75 px/frame */
    g->phys.accel    = 0x004800;
    g->phys.decel    = 0x005800;
    g->phys.on_ground = 1;
}

static void init_candles(sotn_game_t *g)
{
    for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
        g->candles[i].x = s_candle_x[i];
        g->candles[i].y = 192;
        g->candles[i].alive = 1;
        g->candles[i].heart_active = 0;
        g->candles[i].hx = 0;
        g->candles[i].hy = 0;
        g->candles[i].hvy = 0;
    }
}

static void enter_playable_entrance(sotn_game_t *g, int slam_already_done)
{
    setup_alucard_defaults(g);
    g->phys.pos_x = 56 * FP_ONE;
    g->phys.pos_y = 192 * FP_ONE;
    g->phys.on_ground = 1;
    g->facing_left = 0;
    g->crouching = 0;
    g->attack_timer = 0;
    g->attack_crouch = 0;
    g->land_timer = 0;
    g->cam_x = 0;
    g->cam_y = 0;
    g->shake_y = 0;
    g->lightning_flash = 0;
    memset(g->afterimg, 0, sizeof(g->afterimg));
    memset(g->sparks, 0, sizeof(g->sparks));
    init_candles(g);

    if (slam_already_done) {
        g->phase = SOTN_PHASE_PLAYING;
        g->gate_y = 144;
    } else {
        g->phase = SOTN_PHASE_GATE_ARRIVAL;
        g->gate_y = 0;
    }
    g->phase_tick = 0;
}

void sotn_game_init(sotn_game_t *g, const sotn_vdp_t *vdp, sotn_room_t *room)
{
    memset(g, 0, sizeof(*g));
    g->vdp = vdp;
    g->room = room;
    g->phase = SOTN_PHASE_FOREST_CUTSCENE;
    g->hp = 70;
    g->hp_max = 70;
    g->mp = 20;
    g->hearts = 5;
    setup_alucard_defaults(g);
    g->phys.pos_x = 40 * FP_ONE;
    g->phys.pos_y = 192 * FP_ONE;
    init_candles(g);
}

static void step_afterimages(sotn_game_t *g)
{
    for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
        if (g->afterimg[i].active) {
            if (g->afterimg[i].ttl > 1) g->afterimg[i].ttl--;
            else g->afterimg[i].active = 0;
        }
    }
}

static void step_forest_cutscene(sotn_game_t *g, uint32_t edge)
{
    if (edge & SOTN_BTN_START) {
        enter_playable_entrance(g, 1);
        return;
    }

    step_afterimages(g);
    g->phase_tick++;

    /* Periodic distant lightning flash & thunder */
    if (g->phase_tick == 65u || g->phase_tick == 195u) {
        g->lightning_flash = 7;
        g->frame_sfx |= SOTN_SFX_THUNDER;
    } else if (g->lightning_flash > 0) {
        g->lightning_flash--;
    }

    if (g->phase_tick <= CUTSCENE_RUN_END) {
        /* Sprint through the moonlit forest */
        int px = 52 + (int)(g->phase_tick / 6u);
        if (px > 100) px = 100;
        g->phys.pos_x = px * FP_ONE;
        g->phys.pos_y = 192 * FP_ONE;
        g->walk_frame = (int)((g->phase_tick / 5u) & 3u);
        if ((g->phase_tick % 10u) == 0u) g->frame_sfx |= SOTN_SFX_FOOTSTEP;
        if ((g->phase_tick % 3u) == 0u) {
            push_afterimage(g, px, 192, (uint8_t)(ALU_RUN_0 + g->walk_frame), 0, 12);
        }
    } else if (g->phase_tick <= CUTSCENE_LEAP_END) {
        /* Leap over the drawbridge into the open castle gateway */
        uint32_t lt = g->phase_tick - CUTSCENE_RUN_END;
        uint32_t dur = CUTSCENE_LEAP_END - CUTSCENE_RUN_END;
        if (lt == 1u) g->frame_sfx |= SOTN_SFX_JUMP;
        int px = 100 + (int)((lt * 132u) / dur);
        int norm = (int)lt - (int)(dur / 2u);
        int arc = 54 - (norm * norm * 54) / (int)((dur / 2u) * (dur / 2u));
        int py = 192 - arc;
        g->phys.pos_x = px * FP_ONE;
        g->phys.pos_y = py * FP_ONE;
        if ((g->phase_tick % 3u) == 0u) {
            uint8_t slot = (lt < dur / 2u) ? ALU_JUMP : ALU_FALL;
            push_afterimage(g, px, py, slot, 0, 14);
        }
    } else if (g->phase_tick >= CUTSCENE_FADE_END) {
        enter_playable_entrance(g, 0);
    }
}

static void step_gate_arrival(sotn_game_t *g, uint32_t edge)
{
    if (edge & SOTN_BTN_START) {
        enter_playable_entrance(g, 1);
        return;
    }

    g->phase_tick++;
    if (g->gate_y < 144) {
        g->gate_y += 12;
        if (g->gate_y >= 144) {
            g->gate_y = 144;
            g->shake_y = 6;
            g->frame_sfx |= SOTN_SFX_GATE_SLAM;
        }
    } else if (g->shake_y > 0) {
        g->shake_y--;
    }

    if (g->phase_tick >= GATE_ARRIVAL_FRAMES) {
        g->shake_y = 0;
        g->phase = SOTN_PHASE_PLAYING;
        g->phase_tick = 0;
    }
}

static void step_playable_entrance(sotn_game_t *g, uint32_t buttons, uint32_t edge)
{
    if (edge & SOTN_BTN_SELECT) {
        g->show_debug ^= 1;
    }
    if (edge & SOTN_BTN_REPLAY) {
        sotn_game_init(g, g->vdp, g->room);
        return;
    }

    step_afterimages(g);
    for (int i = 0; i < SOTN_MAX_SPARKS; i++) {
        if (g->sparks[i].ttl > 0) g->sparks[i].ttl--;
    }

    /* Update candle heart drops */
    int alu_x = g->phys.pos_x >> 16;
    int alu_y = g->phys.pos_y >> 16;
    int alu_top = alu_y - (g->crouching ? ALU_CROUCH_H : ALU_STAND_H);

    for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
        sotn_candle_t *c = &g->candles[i];
        if (!c->heart_active) continue;
        if ((c->hy >> 16) < 192) {
            c->hvy += 0x002400;
            c->hy += c->hvy;
            if ((c->hy >> 16) >= 192) {
                c->hy = 192 * FP_ONE;
                c->hvy = 0;
            }
        }
        int hx = c->hx >> 16;
        int hy = c->hy >> 16;
        if (hx + 5 >= alu_x - ALU_HALF_W && hx - 5 <= alu_x + ALU_HALF_W &&
            hy >= alu_top && hy - 8 <= alu_y) {
            c->heart_active = 0;
            g->hearts++;
            g->frame_sfx |= SOTN_SFX_HEART;
        }
    }

    /* Timers */
    if (g->land_timer > 0) g->land_timer--;
    if (g->phys.backdash_timer > 0) {
        g->phys.backdash_timer--;
        if ((g->phys.backdash_timer & 1) == 0) {
            push_afterimage(g, alu_x, alu_y, ALU_BACKDASH, (uint8_t)g->facing_left, 10);
        }
        if (g->phys.backdash_timer == 0) {
            g->phys.vel_x = 0;
        }
    }
    if (g->attack_timer > 0) g->attack_timer--;

    int move_dir = 0;
    if (buttons & SOTN_BTN_LEFT)  move_dir -= 1;
    if (buttons & SOTN_BTN_RIGHT) move_dir += 1;

    /* Facing direction (locked during attack or active backdash) */
    if (g->attack_timer == 0 && g->phys.backdash_timer <= 0 && move_dir != 0) {
        g->facing_left = (move_dir < 0) ? 1 : 0;
    }

    /* Crouch (cancels backdash when grounded) */
    g->crouching = (g->phys.on_ground && (buttons & SOTN_BTN_DOWN) && g->attack_timer == 0);
    if (g->crouching && g->phys.backdash_timer > 0) {
        g->phys.backdash_timer = 0;
        g->phys.vel_x = 0;
    }

    /* Backdash (grounded, not attacking) */
    if ((edge & SOTN_BTN_BACKDASH) && g->phys.on_ground && g->attack_timer == 0 && !g->crouching) {
        g->phys.backdash_timer = 14;
        g->phys.vel_x = g->facing_left ? 0x039999 : -0x039999; /* ~3.6 px/frame backward */
        g->frame_sfx |= SOTN_SFX_BACKDASH;
        push_afterimage(g, alu_x, alu_y, ALU_BACKDASH, (uint8_t)g->facing_left, 10);
    }

    /* Jump (cancels backdash/crouch) */
    if ((edge & SOTN_BTN_JUMP) && g->phys.on_ground) {
        g->phys.on_ground = 0;
        g->phys.vel_y = -0x04A000; /* ~4.625 px/frame */
        g->phys.backdash_timer = 0;
        g->crouching = 0;
        g->frame_sfx |= SOTN_SFX_JUMP;
    }

    /* Sword slash (standing, crouching, or air) */
    if ((edge & SOTN_BTN_ATTACK) && g->attack_timer == 0) {
        g->attack_timer = 16;
        g->attack_crouch = g->crouching;
        g->phys.backdash_timer = 0;
        g->frame_sfx |= SOTN_SFX_SLASH;
    }

    int effective_dir = (g->crouching || (g->attack_timer > 0 && g->phys.on_ground)) ? 0 : move_dir;
    if (g->attack_timer > 0 && g->phys.on_ground) {
        g->phys.vel_x = 0;
    }

    int32_t prev_y = g->phys.pos_y;
    int was_grounded = g->phys.on_ground;

    /* ARMv6 assembly physics integration */
    sotn_asm_alucard_phys(&g->phys, effective_dir, (buttons & SOTN_BTN_JUMP) != 0);

    /* Horizontal tile collision */
    int nx = g->phys.pos_x >> 16;
    int ny = g->phys.pos_y >> 16;
    int top_ty = (ny - ALU_STAND_H + 4) / SOTN_TILE_SIZE;
    int bot_ty = (ny - 2) / SOTN_TILE_SIZE;

    if (g->phys.vel_x < 0) {
        int left_tx = (nx - ALU_HALF_W) / SOTN_TILE_SIZE;
        for (int ty = top_ty; ty <= bot_ty; ty++) {
            if (room_coll_at(g->room, left_tx, ty) == SOTN_COLL_SOLID) {
                nx = (left_tx + 1) * SOTN_TILE_SIZE + ALU_HALF_W;
                g->phys.pos_x = nx * FP_ONE;
                g->phys.vel_x = 0;
                break;
            }
        }
    } else if (g->phys.vel_x > 0) {
        int right_tx = (nx + ALU_HALF_W) / SOTN_TILE_SIZE;
        for (int ty = top_ty; ty <= bot_ty; ty++) {
            if (room_coll_at(g->room, right_tx, ty) == SOTN_COLL_SOLID) {
                nx = right_tx * SOTN_TILE_SIZE - ALU_HALF_W - 1;
                g->phys.pos_x = nx * FP_ONE;
                g->phys.vel_x = 0;
                break;
            }
        }
    }

    /* Vertical tile collision */
    int left_tx  = (nx - ALU_HALF_W + 1) / SOTN_TILE_SIZE;
    int right_tx = (nx + ALU_HALF_W - 1) / SOTN_TILE_SIZE;

    if (g->phys.vel_y < 0) {
        int head_ty = (ny - ALU_STAND_H) / SOTN_TILE_SIZE;
        for (int tx = left_tx; tx <= right_tx; tx++) {
            if (room_coll_at(g->room, tx, head_ty) == SOTN_COLL_SOLID) {
                ny = (head_ty + 1) * SOTN_TILE_SIZE + ALU_STAND_H;
                g->phys.pos_y = ny * FP_ONE;
                g->phys.vel_y = 0;
                break;
            }
        }
        g->phys.on_ground = 0;
    } else {
        int prev_ny = prev_y >> 16;
        int foot_ty = ny / SOTN_TILE_SIZE;
        int grounded_now = 0;
        for (int tx = left_tx; tx <= right_tx; tx++) {
            uint8_t c = room_coll_at(g->room, tx, foot_ty);
            int tile_top = foot_ty * SOTN_TILE_SIZE;
            if (c == SOTN_COLL_SOLID || (c == SOTN_COLL_ONEWAY && prev_ny <= tile_top)) {
                ny = tile_top;
                g->phys.pos_y = ny * FP_ONE;
                g->phys.vel_y = 0;
                grounded_now = 1;
                break;
            }
        }
        g->phys.on_ground = grounded_now;
        if (!was_grounded && grounded_now) {
            g->land_timer = 5;
            g->frame_sfx |= SOTN_SFX_LAND;
        }
    }

    /* Walk stride animation & footstep SFX */
    if (g->phys.on_ground && effective_dir != 0 && g->phys.backdash_timer <= 0) {
        if ((g->phase_tick % 7u) == 0u) {
            g->walk_frame = (g->walk_frame + 1) & 3;
            if (g->walk_frame == 0 || g->walk_frame == 2) {
                g->frame_sfx |= SOTN_SFX_FOOTSTEP;
            }
        }
    } else if (g->phys.on_ground && effective_dir == 0) {
        g->walk_frame = 0;
    }

    /* Sword slash active window (frames 12..6 remaining -> ticks 4..10) */
    if (g->attack_timer >= 6 && g->attack_timer <= 12) {
        int sx0 = g->facing_left ? (nx - 36) : (nx + 4);
        int sx1 = g->facing_left ? (nx - 4)  : (nx + 36);
        int sy0 = ny - (g->attack_crouch ? 22 : 34);
        int sy1 = sy0 + 20;

        for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
            sotn_candle_t *c = &g->candles[i];
            if (!c->alive) continue;
            if (sx1 >= c->x - 6 && sx0 <= c->x + 6 && sy1 >= c->y - 28 && sy0 <= c->y) {
                c->alive = 0;
                c->heart_active = 1;
                c->hx = c->x * FP_ONE;
                c->hy = (c->y - 16) * FP_ONE;
                c->hvy = -0x024000;
                spawn_spark(g, c->x, c->y - 16);
                g->frame_sfx |= SOTN_SFX_CANDLE_BREAK;
            }
        }
    }

    /* Smooth horizontal camera tracking */
    int target_cam = nx - (SOTN_SCREEN_W / 2);
    int max_cam = g->room->w_tiles * SOTN_TILE_SIZE - SOTN_SCREEN_W;
    if (max_cam < 0) max_cam = 0;
    if (target_cam < 0) target_cam = 0;
    if (target_cam > max_cam) target_cam = max_cam;

    int diff = target_cam - g->cam_x;
    if (diff > 3) g->cam_x += (diff + 3) / 4;
    else if (diff < -3) g->cam_x += (diff - 3) / 4;
    else g->cam_x = target_cam;

    g->phase_tick++;
}

void sotn_game_step(sotn_game_t *g, uint32_t buttons)
{
    uint32_t edge = buttons & ~g->prev_btn;
    g->prev_btn = buttons;
    g->frame_sfx = 0;
    g->tick++;

    switch (g->phase) {
    case SOTN_PHASE_FOREST_CUTSCENE:
        step_forest_cutscene(g, edge);
        break;
    case SOTN_PHASE_GATE_ARRIVAL:
        step_gate_arrival(g, edge);
        break;
    case SOTN_PHASE_PLAYING:
        step_playable_entrance(g, buttons, edge);
        break;
    }
}

static uint8_t choose_alucard_slot(const sotn_game_t *g)
{
    if (g->phase == SOTN_PHASE_FOREST_CUTSCENE) {
        if (g->phase_tick <= CUTSCENE_RUN_END) {
            return (uint8_t)(ALU_RUN_0 + (g->walk_frame & 3));
        }
        uint32_t lt = g->phase_tick - CUTSCENE_RUN_END;
        uint32_t dur = CUTSCENE_LEAP_END - CUTSCENE_RUN_END;
        return (lt < dur / 2u) ? ALU_JUMP : ALU_FALL;
    }
    if (g->phase == SOTN_PHASE_GATE_ARRIVAL) {
        return (g->phase_tick < 8u) ? ALU_LAND : ALU_IDLE_0;
    }
    if (g->attack_timer > 0) {
        if (g->attack_crouch) return ALU_CROUCH_SLASH;
        return (g->attack_timer > 11) ? ALU_SLASH_0 : ALU_SLASH_1;
    }
    if (g->phys.backdash_timer > 0) return ALU_BACKDASH;
    if (!g->phys.on_ground) return (g->phys.vel_y < 0) ? ALU_JUMP : ALU_FALL;
    if (g->crouching) return ALU_CROUCH;
    if (g->land_timer > 0) return ALU_LAND;
    if (g->phys.vel_x != 0) return (uint8_t)(ALU_RUN_0 + (g->walk_frame & 3));
    return ((g->tick >> 5) & 1u) ? ALU_IDLE_1 : ALU_IDLE_0;
}

static void draw_alucard_sprite(const sotn_vdp_t *vdp, uint16_t *fb,
                                int screen_x, int screen_y,
                                uint8_t slot, int facing_left, uint8_t clut, uint8_t blend)
{
    int col = slot & 7;
    int row = slot >> 3;
    sotn_spr_cmd_t cmd = {
        .x = screen_x - 16,
        .y = screen_y - 46,
        .u = (uint8_t)(col * 32),
        .v = (uint8_t)(row * 48),
        .w = 32,
        .h = 48,
        .clut_id = clut,
        .blend = blend,
        .flags = facing_left ? SOTN_SPR_FLIP_H : 0
    };
    sotn_vdp_draw_sprite(vdp, &cmd, fb);
}

static void draw_rain(uint16_t *fb, uint32_t tick, int cam_x, int x0, int x1, int y0, int y1)
{
    uint16_t c_rain = sotn_rgb565(96, 128, 176);
    for (int i = 0; i < 36; i++) {
        int rx = ((i * 53 + (int)tick * 3 - cam_x) % 260);
        if (rx < 0) rx += 260;
        int ry = ((i * 37 + (int)tick * 7) % 240);
        if (rx < x0 || rx >= x1) continue;
        for (int s = 0; s < 5; s++) {
            int px = rx - s;
            int py = ry + s * 2;
            if (px >= x0 && px < x1 && py >= y0 && py < y1) {
                fb[py * SOTN_SCREEN_W + px] = sotn_add565(fb[py * SOTN_SCREEN_W + px], c_rain);
            }
        }
    }
}

static void render_forest_cutscene(const sotn_game_t *g, uint16_t *fb)
{
    uint16_t sky_top = g->lightning_flash ? sotn_rgb565(64, 80, 128) : sotn_rgb565(6, 8, 22);
    uint16_t sky_mid = g->lightning_flash ? sotn_rgb565(104, 120, 168) : sotn_rgb565(16, 22, 52);
    uint16_t sky_bot = sotn_rgb565(24, 34, 62);
    sotn_vdp_draw_sky_gradient(fb, sky_top, sky_mid, sky_bot);

    /* Harvest moon in upper right sky */
    sotn_spr_cmd_t moon = {
        .x = 188 - (int)(g->phase_tick / 18u),
        .y = 20,
        .u = 0, .v = 128, .w = 48, .h = 48,
        .clut_id = SOTN_CLUT_MOON,
        .blend = SOTN_BLEND_NONE,
        .flags = 0
    };
    sotn_vdp_draw_sprite(g->vdp, &moon, fb);

    /* Distant Dracula's Castle silhouette looming closer */
    sotn_layer_t bg = { .w_tiles = 18, .h_tiles = 15 };
    bg.scroll_x = (int)(g->phase_tick / 8u) % 32;
    bg.scroll_y = 0;
    for (int tx = 0; tx < 18; tx++) {
        if (tx >= 11 && tx <= 15) {
            bg.cells[6 * 18 + tx] = (tx & 1) ? SOTN_CELL(SOTN_T_CASTLE_SPIRE, SOTN_CLUT_MOON, 0, 0) : 0;
            bg.cells[7 * 18 + tx] = SOTN_CELL(SOTN_T_CASTLE_WALL, SOTN_CLUT_MOON, 0, 0);
            bg.cells[8 * 18 + tx] = SOTN_CELL(SOTN_T_CASTLE_WALL, SOTN_CLUT_MOON, 0, 0);
        }
        /* Mid-distance forest canopy */
        bg.cells[9 * 18 + tx]  = SOTN_CELL(SOTN_T_FOREST_CANOPY, SOTN_CLUT_FOREST, 0, 0);
        bg.cells[10 * 18 + tx] = SOTN_CELL(SOTN_T_TREE_TRUNK, SOTN_CLUT_FOREST, 0, 0);
        bg.cells[11 * 18 + tx] = SOTN_CELL(SOTN_T_TREE_TRUNK, SOTN_CLUT_FOREST, 0, 0);
    }
    sotn_vdp_render_layer(g->vdp, &bg, fb);

    /* Foreground scrolling forest floor & castle gate drawbridge */
    sotn_layer_t fg = { .w_tiles = 32, .h_tiles = 15 };
    int world_scroll = (int)(g->phase_tick * 3u);
    if (world_scroll > 256) world_scroll = 256;
    fg.scroll_x = world_scroll & 255;
    if (g->phase_tick >= 200u) {
        fg.scroll_x = (int)(g->phase_tick - 180u) * 2;
        if (fg.scroll_x > 256) fg.scroll_x = 256;
    }

    for (int tx = 0; tx < 32; tx++) {
        if (tx < 22) {
            if ((tx % 3) == 1) {
                fg.cells[2 * 32 + tx] = SOTN_CELL(SOTN_T_FOREST_CANOPY, SOTN_CLUT_FOREST, 0, 0);
                fg.cells[3 * 32 + tx] = SOTN_CELL(SOTN_T_TREE_BRANCH, SOTN_CLUT_FOREST, 0, 0);
                for (int r = 4; r <= 11; r++) {
                    fg.cells[r * 32 + tx] = SOTN_CELL(SOTN_T_TREE_TRUNK, SOTN_CLUT_FOREST, 0, 0);
                }
            }
            fg.cells[12 * 32 + tx] = SOTN_CELL(SOTN_T_FOREST_FLOOR, SOTN_CLUT_FOREST, 0, 1);
            fg.cells[13 * 32 + tx] = SOTN_CELL(SOTN_T_FLOOR_SUB, SOTN_CLUT_FOREST, 0, 1);
            fg.cells[14 * 32 + tx] = SOTN_CELL(SOTN_T_FLOOR_SUB, SOTN_CLUT_FOREST, 0, 1);
        } else if (tx < 26) {
            /* Drawbridge over chasm */
            fg.cells[12 * 32 + tx] = SOTN_CELL(SOTN_T_DRAWBRIDGE, SOTN_CLUT_IRON, 0, 0);
        } else {
            /* Castle outer stone gatehouse */
            for (int r = 0; r <= 14; r++) {
                if (tx == 26 && r >= 6 && r <= 11) continue; /* open gateway */
                uint16_t tid = (r == 12) ? SOTN_T_FLOOR_TOP : SOTN_T_STONE_WALL;
                fg.cells[r * 32 + tx] = SOTN_CELL(tid, SOTN_CLUT_STONE, 0, 1);
            }
            if (tx == 26) {
                fg.cells[5 * 32 + tx] = SOTN_CELL(SOTN_T_ARCH_TOP, SOTN_CLUT_STONE, 0, 1);
            }
        }
    }
    sotn_vdp_render_layer(g->vdp, &fg, fb);

    /* Rain & semi-transparent ground mist */
    draw_rain(fb, g->tick, fg.scroll_x, 0, SOTN_SCREEN_W, 0, 210);
    sotn_vdp_draw_fog_band(fb, 174, 24, (int)(g->tick * 2u), sotn_rgb565(36, 52, 74), SOTN_BLEND_AVG);

    /* Alucard additive blue afterimages + main sprite */
    for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
        const sotn_afterimg_t *a = &g->afterimg[i];
        if (!a->active) continue;
        draw_alucard_sprite(g->vdp, fb, a->x, a->y, a->slot, a->facing_left,
                            SOTN_CLUT_AFTERIMG, SOTN_BLEND_ADD);
    }

    int ax = g->phys.pos_x >> 16;
    int ay = g->phys.pos_y >> 16;
    draw_alucard_sprite(g->vdp, fb, ax, ay, choose_alucard_slot(g), 0,
                        SOTN_CLUT_ALUCARD, SOTN_BLEND_NONE);

    /* Smooth dark fade into Castle Entrance */
    if (g->phase_tick > CUTSCENE_LEAP_END) {
        sotn_vdp_draw_rect_blend(fb, 0, 0, SOTN_SCREEN_W, SOTN_SCREEN_H,
                                 sotn_rgb565(0, 0, 4), SOTN_BLEND_AVG);
        if (g->phase_tick > CUTSCENE_LEAP_END + 22u) {
            sotn_vdp_draw_rect_solid(fb, 0, 0, SOTN_SCREEN_W, SOTN_SCREEN_H, 0x0000);
        }
    }
}

static void render_castle_entrance(const sotn_game_t *g, uint16_t *fb)
{
    int shake = (g->shake_y & 1) ? 2 : 0;

    /* Stormy night sky visible through the tall Gothic windows */
    sotn_vdp_draw_sky_gradient(fb, sotn_rgb565(8, 10, 26),
                               sotn_rgb565(18, 24, 52),
                               sotn_rgb565(26, 36, 62));

    draw_rain(fb, g->tick, g->cam_x, 0, SOTN_SCREEN_W, 32, 176);

    sotn_layer_t bg = g->room->bg_layer;
    bg.scroll_x = g->cam_x;
    bg.scroll_y = g->cam_y + shake;
    sotn_vdp_render_layer(g->vdp, &bg, fb);

    /* Wall torches along pillars/walls */
    int torch_frame = (int)((g->tick / 6u) % 3u);
    for (int tx = 5; tx < g->room->w_tiles; tx += 8) {
        int sx = tx * 16 - g->cam_x;
        if (sx < -24 || sx > SOTN_SCREEN_W + 24) continue;
        sotn_spr_cmd_t halo = {
            .x = sx, .y = 92 + shake,
            .u = 152, .v = 96, .w = 16, .h = 16,
            .clut_id = SOTN_CLUT_FIRE, .blend = SOTN_BLEND_ADD, .flags = 0
        };
        sotn_vdp_draw_sprite(g->vdp, &halo, fb);
        sotn_spr_cmd_t flame = {
            .x = sx, .y = 88 + shake,
            .u = (uint8_t)(64 + torch_frame * 16), .v = 96, .w = 16, .h = 24,
            .clut_id = SOTN_CLUT_FIRE, .blend = SOTN_BLEND_NONE, .flags = 0
        };
        sotn_vdp_draw_sprite(g->vdp, &flame, fb);
    }

    sotn_layer_t fg = g->room->fg_layer;
    fg.scroll_x = g->cam_x;
    fg.scroll_y = g->cam_y + shake;
    sotn_vdp_render_layer(g->vdp, &fg, fb);

    /* Dynamic portcullis gate at col 1 (x = 16) */
    int gate_sx = 16 - g->cam_x;
    if (gate_sx > -16 && gate_sx < SOTN_SCREEN_W) {
        int bottom_px = 48 + g->gate_y;
        for (int gy = 48; gy < bottom_px; gy += 16) {
            int tile_id = (gy + 16 >= bottom_px) ? SOTN_T_GATE_SPIKE : SOTN_T_GATE_BARS;
            if (gy + 16 > 192) continue;
            const uint8_t *tbytes = g->vdp->tiles[tile_id];
            const uint16_t *pal = g->vdp->clut[SOTN_CLUT_IRON];
            if (gate_sx >= 0 && gate_sx + 16 <= SOTN_SCREEN_W) {
                sotn_asm_draw_tile16_4bpp_trans(&fb[(gy + shake) * SOTN_SCREEN_W + gate_sx],
                                                SOTN_SCREEN_W * 2u, tbytes, pal);
            }
        }
    }

    /* Floor mist drift */
    sotn_vdp_draw_fog_band(fb, 180 + shake, 16, (int)g->tick + g->cam_x,
                           sotn_rgb565(26, 38, 56), SOTN_BLEND_AVG);

    /* Destructible candelabras & dropped hearts */
    for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
        const sotn_candle_t *c = &g->candles[i];
        if (c->alive) {
            int cx = c->x - 8 - g->cam_x;
            sotn_spr_cmd_t cspr = {
                .x = cx, .y = c->y - 32 + shake,
                .u = 112, .v = 96, .w = 16, .h = 32,
                .clut_id = SOTN_CLUT_FIRE, .blend = SOTN_BLEND_NONE, .flags = 0
            };
            sotn_vdp_draw_sprite(g->vdp, &cspr, fb);
        } else if (c->heart_active) {
            sotn_spr_cmd_t hspr = {
                .x = (c->hx >> 16) - 4 - g->cam_x,
                .y = (c->hy >> 16) - 8 + shake,
                .u = 128, .v = 96, .w = 8, .h = 8,
                .clut_id = SOTN_CLUT_SLASH, .blend = SOTN_BLEND_NONE, .flags = 0
            };
            sotn_vdp_draw_sprite(g->vdp, &hspr, fb);
        }
    }

    /* Sparks */
    for (int i = 0; i < SOTN_MAX_SPARKS; i++) {
        if (g->sparks[i].ttl <= 0) continue;
        sotn_spr_cmd_t sspr = {
            .x = g->sparks[i].x - 8 - g->cam_x,
            .y = g->sparks[i].y - 8 + shake,
            .u = 136, .v = 96, .w = 16, .h = 16,
            .clut_id = SOTN_CLUT_SLASH, .blend = SOTN_BLEND_ADD, .flags = 0
        };
        sotn_vdp_draw_sprite(g->vdp, &sspr, fb);
    }

    /* Alucard afterimages */
    for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
        const sotn_afterimg_t *a = &g->afterimg[i];
        if (!a->active) continue;
        draw_alucard_sprite(g->vdp, fb, a->x - g->cam_x, a->y + shake,
                            a->slot, a->facing_left, SOTN_CLUT_AFTERIMG, SOTN_BLEND_ADD);
    }

    /* Alucard */
    int ax = (g->phys.pos_x >> 16) - g->cam_x;
    int ay = (g->phys.pos_y >> 16) + shake;
    draw_alucard_sprite(g->vdp, fb, ax, ay, choose_alucard_slot(g), g->facing_left,
                        SOTN_CLUT_ALUCARD, SOTN_BLEND_NONE);

    /* Additive Crescent Sword Slash Arc */
    if (g->attack_timer >= 6 && g->attack_timer <= 12) {
        int arc_frame = (g->attack_timer > 9) ? 0 : 1;
        int sx = g->facing_left ? (ax - 36) : (ax + 4);
        int sy = ay - (g->attack_crouch ? 24 : 36);
        sotn_spr_cmd_t arc = {
            .x = sx, .y = sy,
            .u = (uint8_t)(arc_frame * 32), .v = 96, .w = 32, .h = 32,
            .clut_id = SOTN_CLUT_SLASH,
            .blend = SOTN_BLEND_ADD,
            .flags = g->facing_left ? SOTN_SPR_FLIP_H : 0
        };
        sotn_vdp_draw_sprite(g->vdp, &arc, fb);
    }

    /* SOTN-style ornate top-left HUD */
    sotn_vdp_draw_rect_blend(fb, 6, 6, 86, 24, sotn_rgb565(12, 16, 48), SOTN_BLEND_AVG);
    sotn_vdp_draw_rect_solid(fb, 6, 6, 86, 1, sotn_rgb565(176, 152, 72));
    sotn_vdp_draw_rect_solid(fb, 6, 29, 86, 1, sotn_rgb565(176, 152, 72));
    sotn_vdp_draw_rect_solid(fb, 6, 6, 1, 24, sotn_rgb565(176, 152, 72));
    sotn_vdp_draw_rect_solid(fb, 91, 6, 1, 24, sotn_rgb565(176, 152, 72));

    char hud_txt[24];
    snprintf(hud_txt, sizeof(hud_txt), "HP %02d", g->hp);
    sotn_vdp_draw_text_5x7(fb, 10, 10, hud_txt, sotn_rgb565(240, 232, 200), 0x0000);
    sotn_vdp_draw_rect_solid(fb, 46, 11, 40, 4, sotn_rgb565(40, 12, 16));
    int hp_w = (g->hp * 40) / (g->hp_max > 0 ? g->hp_max : 1);
    sotn_vdp_draw_rect_solid(fb, 46, 11, hp_w, 4, sotn_rgb565(220, 44, 56));

    snprintf(hud_txt, sizeof(hud_txt), "H %02d", g->hearts);
    sotn_vdp_draw_text_5x7(fb, 10, 20, hud_txt, sotn_rgb565(244, 160, 180), 0x0000);
    sotn_vdp_draw_rect_solid(fb, 46, 21, 40, 4, sotn_rgb565(16, 24, 56));
    sotn_vdp_draw_rect_solid(fb, 46, 21, 32, 4, sotn_rgb565(64, 152, 236));

    if (g->show_debug) {
        char dbg[48];
        uint32_t us = g->last_frame_us;
        uint32_t fps = (us > 0) ? (1000000u / (us < 16667u ? 16667u : us)) : 60u;
        snprintf(dbg, sizeof(dbg), "%luFPS %luUS %s X:%d Y:%d",
                 (unsigned long)fps, (unsigned long)us,
                 g->vdp->assets_from_pak ? "PAK" : "INT",
                 (int)(g->phys.pos_x >> 16), (int)(g->phys.pos_y >> 16));
        sotn_vdp_draw_rect_blend(fb, 96, 6, 154, 12, sotn_rgb565(8, 8, 16), SOTN_BLEND_AVG);
        sotn_vdp_draw_text_5x7(fb, 99, 9, dbg, sotn_rgb565(180, 232, 255), 0x0000);
    }
}

void sotn_game_render(const sotn_game_t *g, uint16_t *fb_rgb565)
{
    if (!g || !fb_rgb565) return;
    if (g->phase == SOTN_PHASE_FOREST_CUTSCENE) {
        render_forest_cutscene(g, fb_rgb565);
    } else {
        render_castle_entrance(g, fb_rgb565);
    }
}
