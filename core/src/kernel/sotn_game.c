/*
 * sotn_game.c - Real Deconstructed NO3 Forest Cutscene & Castle Entrance Engine
 */
#include "sotn_game.h"
#include <stdio.h>
#include <string.h>

#define FP_ONE        0x00010000
#define ALU_HALF_W    6
#define ALU_STAND_H   42
#define ALU_CROUCH_H  26

#define CUTSCENE_RUN_END    320u
#define CUTSCENE_LEAP_END   368u
#define CUTSCENE_FADE_END   396u
#define GATE_ARRIVAL_FRAMES 28u

static const struct { int room_id, x, y; } s_candle_spawns[SOTN_MAX_CANDLES] = {
    { 0, 232, 672 },
    { 0, 384, 672 },
    { 2, 272, 208 },
    { 2, 496, 208 },
    { 2, 720, 208 },
    { 2, 1072, 208 },
    { 2, 1297, 208 }
};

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

static void cur_room_dims(const sotn_game_t *g, int *w_tiles, int *h_tiles, const uint16_t **fg)
{
    if (g->cur_room == 18) {
        *w_tiles = SOTN_R18_W; *h_tiles = SOTN_R18_H; *fg = g->world->room18_fg;
    } else if (g->cur_room == 2) {
        *w_tiles = SOTN_R2_W;  *h_tiles = SOTN_R2_H;  *fg = g->world->room2_fg;
    } else {
        *w_tiles = SOTN_R0_W;  *h_tiles = SOTN_R0_H;  *fg = g->world->room0_fg;
    }
}

static int room_is_solid(const sotn_game_t *g, int tx, int ty)
{
    int w, h;
    const uint16_t *fg;
    cur_room_dims(g, &w, &h, &fg);
    if (ty < 0 || ty >= h) return 1;
    if (tx < 0 || tx >= w) {
        /* Open room exits between Room 0 (right bottom) and Room 2 (left) */
        if (g->cur_room == 0 && tx >= w && ty >= 38 && ty <= 41) return 0;
        if (g->cur_room == 2 && tx < 0 && ty >= 9 && ty <= 12) return 0;
        return 1;
    }
    /* Closed portcullis gate at Room 0 col 6 (x=96..111) once slammed */
    if (g->cur_room == 0 && g->gate_drop >= 64 && tx == 6 && ty >= 36 && ty <= 41) {
        return 1;
    }
    uint16_t tid = fg[ty * w + tx];
    if (tid == 0 || tid >= SOTN_NUM_TILEDEFS) return 0;
    return g->vdp->tile_coll[tid] != 0;
}

static void setup_alucard_defaults(sotn_game_t *g)
{
    memset(&g->phys, 0, sizeof(g->phys));
    g->phys.grav      = 0x003400;
    g->phys.max_fall  = 0x058000;
    g->phys.max_run   = 0x01C000;
    g->phys.accel     = 0x004800;
    g->phys.decel     = 0x005800;
    g->phys.on_ground = 1;
}

static void init_candles(sotn_game_t *g)
{
    for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
        g->candles[i].room_id = s_candle_spawns[i].room_id;
        g->candles[i].x = s_candle_spawns[i].x;
        g->candles[i].y = s_candle_spawns[i].y;
        g->candles[i].alive = 1;
        g->candles[i].heart_active = 0;
        g->candles[i].hx = 0;
        g->candles[i].hy = 0;
        g->candles[i].hvy = 0;
    }
}

static void enter_castle_entrance(sotn_game_t *g, int slam_done)
{
    setup_alucard_defaults(g);
    g->cur_room = 0;
    g->phys.pos_x = 148 * FP_ONE;
    g->phys.pos_y = 672 * FP_ONE;
    g->phys.on_ground = 1;
    g->facing_left = 0;
    g->crouching = 0;
    g->attack_timer = 0;
    g->attack_crouch = 0;
    g->land_timer = 0;
    g->cam_x = 0;
    g->cam_y = 496; /* Iconic Room 0 Gatehouse framing */
    g->shake_y = 0;
    g->lightning_flash = 0;
    memset(g->afterimg, 0, sizeof(g->afterimg));
    memset(g->sparks, 0, sizeof(g->sparks));
    init_candles(g);

    if (slam_done) {
        g->phase = SOTN_PHASE_PLAYING;
        g->gate_drop = 96;
    } else {
        g->phase = SOTN_PHASE_GATE_ARRIVAL;
        g->gate_drop = 0;
    }
    g->phase_tick = 0;
}

void sotn_game_init(sotn_game_t *g, const sotn_vdp_t *vdp, const sotn_world_t *world)
{
    memset(g, 0, sizeof(*g));
    g->vdp = vdp;
    g->world = world;
    g->phase = SOTN_PHASE_FOREST_CUTSCENE;
    g->cur_room = 18;
    g->hp = 70;
    g->hp_max = 70;
    g->mp = 20;
    g->hearts = 5;
    setup_alucard_defaults(g);
    g->phys.pos_x = 64 * FP_ONE;
    g->phys.pos_y = 160 * FP_ONE;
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
        enter_castle_entrance(g, 1);
        return;
    }

    step_afterimages(g);
    g->phase_tick++;

    if (g->phase_tick == 70u || g->phase_tick == 230u) {
        g->lightning_flash = 7;
        g->frame_sfx |= SOTN_SFX_THUNDER;
    } else if (g->lightning_flash > 0) {
        g->lightning_flash--;
    }

    int px, py = 160;
    if (g->phase_tick <= CUTSCENE_RUN_END) {
        /* Sprint across the real 4608px Room 18 Forest floor (y=160) */
        px = 64 + (int)((g->phase_tick * 4160u) / CUTSCENE_RUN_END);
        g->walk_frame = (int)((g->phase_tick / 3u) % 10u);
        if ((g->phase_tick % 10u) == 0u) g->frame_sfx |= SOTN_SFX_FOOTSTEP;
        if ((g->phase_tick % 3u) == 0u) {
            push_afterimage(g, px, py, (uint8_t)(ALU_SLOT_RUN_0 + g->walk_frame), 0, 12);
        }
    } else if (g->phase_tick <= CUTSCENE_LEAP_END) {
        /* Leap across the real Room 18 drawbridge chasm into the castle gateway */
        uint32_t lt = g->phase_tick - CUTSCENE_RUN_END;
        uint32_t dur = CUTSCENE_LEAP_END - CUTSCENE_RUN_END;
        if (lt == 1u) g->frame_sfx |= SOTN_SFX_JUMP;
        px = 4224 + (int)((lt * 320u) / dur);
        int half = (int)(dur / 2u);
        int d = (int)lt - half;
        int arc = 52 - (d * d * 52) / (half * half);
        py = 160 - arc;
        if ((g->phase_tick % 3u) == 0u) {
            uint8_t slot = (lt < dur / 2u) ? ALU_SLOT_JUMP_0 : ALU_SLOT_FALL_0;
            push_afterimage(g, px, py, slot, 0, 14);
        }
    } else {
        px = 4544;
        if (g->phase_tick >= CUTSCENE_FADE_END) {
            enter_castle_entrance(g, 0);
            return;
        }
    }

    g->phys.pos_x = px * FP_ONE;
    g->phys.pos_y = py * FP_ONE;
    g->cam_x = px - 96;
    if (g->cam_x < 0) g->cam_x = 0;
    if (g->cam_x > SOTN_R18_W * SOTN_TILE_SIZE - SOTN_SCREEN_W) {
        g->cam_x = SOTN_R18_W * SOTN_TILE_SIZE - SOTN_SCREEN_W;
    }
    g->cam_y = 0;
}

static void step_gate_arrival(sotn_game_t *g, uint32_t edge)
{
    if (edge & SOTN_BTN_START) {
        enter_castle_entrance(g, 1);
        return;
    }

    g->phase_tick++;
    if (g->gate_drop < 96) {
        g->gate_drop += 12;
        if (g->gate_drop >= 96) {
            g->gate_drop = 96;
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
    if (edge & SOTN_BTN_SELECT) g->show_debug ^= 1;
    if (edge & SOTN_BTN_REPLAY) {
        sotn_game_init(g, g->vdp, g->world);
        return;
    }

    step_afterimages(g);
    for (int i = 0; i < SOTN_MAX_SPARKS; i++) {
        if (g->sparks[i].ttl > 0) g->sparks[i].ttl--;
    }

    int alu_x = g->phys.pos_x >> 16;
    int alu_y = g->phys.pos_y >> 16;
    int alu_top = alu_y - (g->crouching ? ALU_CROUCH_H : ALU_STAND_H);
    int floor_y = (g->cur_room == 0) ? 672 : 208;

    for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
        sotn_candle_t *c = &g->candles[i];
        if (!c->heart_active || c->room_id != g->cur_room) continue;
        if ((c->hy >> 16) < floor_y) {
            c->hvy += 0x002400;
            c->hy += c->hvy;
            if ((c->hy >> 16) >= floor_y) {
                c->hy = floor_y * FP_ONE;
                c->hvy = 0;
            }
        }
        int hx = c->hx >> 16;
        int hy = c->hy >> 16;
        if (hx + 6 >= alu_x - ALU_HALF_W && hx - 6 <= alu_x + ALU_HALF_W &&
            hy >= alu_top && hy - 8 <= alu_y) {
            c->heart_active = 0;
            g->hearts++;
            g->frame_sfx |= SOTN_SFX_HEART;
        }
    }

    if (g->land_timer > 0) g->land_timer--;
    if (g->phys.backdash_timer > 0) {
        g->phys.backdash_timer--;
        if ((g->phys.backdash_timer & 1) == 0) {
            push_afterimage(g, alu_x, alu_y, ALU_SLOT_BACKDASH_0, (uint8_t)g->facing_left, 10);
        }
        if (g->phys.backdash_timer == 0) g->phys.vel_x = 0;
    }
    if (g->attack_timer > 0) g->attack_timer--;

    int move_dir = 0;
    if (buttons & SOTN_BTN_LEFT)  move_dir -= 1;
    if (buttons & SOTN_BTN_RIGHT) move_dir += 1;

    if (g->attack_timer == 0 && g->phys.backdash_timer <= 0 && move_dir != 0) {
        g->facing_left = (move_dir < 0) ? 1 : 0;
    }

    g->crouching = (g->phys.on_ground && (buttons & SOTN_BTN_DOWN) && g->attack_timer == 0);
    if (g->crouching && g->phys.backdash_timer > 0) {
        g->phys.backdash_timer = 0;
        g->phys.vel_x = 0;
    }

    if ((edge & SOTN_BTN_BACKDASH) && g->phys.on_ground && g->attack_timer == 0 && !g->crouching) {
        g->phys.backdash_timer = 14;
        g->phys.vel_x = g->facing_left ? 0x039999 : -0x039999;
        g->frame_sfx |= SOTN_SFX_BACKDASH;
        push_afterimage(g, alu_x, alu_y, ALU_SLOT_BACKDASH_0, (uint8_t)g->facing_left, 10);
    }

    if ((edge & SOTN_BTN_JUMP) && g->phys.on_ground) {
        g->phys.on_ground = 0;
        g->phys.vel_y = -0x04A000;
        g->phys.backdash_timer = 0;
        g->crouching = 0;
        g->frame_sfx |= SOTN_SFX_JUMP;
    }

    if ((edge & SOTN_BTN_ATTACK) && g->attack_timer == 0) {
        g->attack_timer = 16;
        g->attack_crouch = g->crouching;
        g->phys.backdash_timer = 0;
        g->frame_sfx |= SOTN_SFX_SLASH;
    }

    int effective_dir = (g->crouching || (g->attack_timer > 0 && g->phys.on_ground)) ? 0 : move_dir;
    if (g->attack_timer > 0 && g->phys.on_ground) g->phys.vel_x = 0;

    int was_grounded = g->phys.on_ground;
    sotn_asm_alucard_phys(&g->phys, effective_dir, (buttons & SOTN_BTN_JUMP) != 0);

    int nx = g->phys.pos_x >> 16;
    int ny = g->phys.pos_y >> 16;
    int top_ty = (ny - ALU_STAND_H + 4) / SOTN_TILE_SIZE;
    int bot_ty = (ny - 2) / SOTN_TILE_SIZE;

    if (g->phys.vel_x < 0) {
        int left_tx = (nx - ALU_HALF_W) / SOTN_TILE_SIZE;
        if (nx - ALU_HALF_W < 0) left_tx = -1;
        for (int ty = top_ty; ty <= bot_ty; ty++) {
            if (room_is_solid(g, left_tx, ty)) {
                nx = (left_tx + 1) * SOTN_TILE_SIZE + ALU_HALF_W;
                g->phys.pos_x = nx * FP_ONE;
                g->phys.vel_x = 0;
                break;
            }
        }
    } else if (g->phys.vel_x > 0) {
        int right_tx = (nx + ALU_HALF_W) / SOTN_TILE_SIZE;
        for (int ty = top_ty; ty <= bot_ty; ty++) {
            if (room_is_solid(g, right_tx, ty)) {
                nx = right_tx * SOTN_TILE_SIZE - ALU_HALF_W - 1;
                g->phys.pos_x = nx * FP_ONE;
                g->phys.vel_x = 0;
                break;
            }
        }
    }

    int left_tx  = (nx - ALU_HALF_W + 1) / SOTN_TILE_SIZE;
    int right_tx = (nx + ALU_HALF_W - 1) / SOTN_TILE_SIZE;
    if (g->phys.vel_y < 0) {
        int head_ty = (ny - ALU_STAND_H) / SOTN_TILE_SIZE;
        for (int tx = left_tx; tx <= right_tx; tx++) {
            if (room_is_solid(g, tx, head_ty)) {
                ny = (head_ty + 1) * SOTN_TILE_SIZE + ALU_STAND_H;
                g->phys.pos_y = ny * FP_ONE;
                g->phys.vel_y = 0;
                break;
            }
        }
        g->phys.on_ground = 0;
    } else {
        int foot_ty = ny / SOTN_TILE_SIZE;
        int grounded_now = 0;
        for (int tx = left_tx; tx <= right_tx; tx++) {
            if (room_is_solid(g, tx, foot_ty)) {
                ny = foot_ty * SOTN_TILE_SIZE;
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

    /* Walk cycle across 10 real ARC_F run frames */
    if (g->phys.on_ground && effective_dir != 0 && g->phys.backdash_timer <= 0) {
        if ((g->phase_tick % 4u) == 0u) {
            g->walk_frame = (g->walk_frame + 1) % 10;
            if (g->walk_frame == 0 || g->walk_frame == 5) g->frame_sfx |= SOTN_SFX_FOOTSTEP;
        }
    } else if (g->phys.on_ground && effective_dir == 0) {
        g->walk_frame = 0;
    }

    /* Sword slash hit window against candles in current room */
    if (g->attack_timer >= 6 && g->attack_timer <= 12) {
        int sx0 = g->facing_left ? (nx - 36) : (nx + 4);
        int sx1 = g->facing_left ? (nx - 4)  : (nx + 36);
        int sy0 = ny - (g->attack_crouch ? 22 : 34);
        int sy1 = sy0 + 20;

        for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
            sotn_candle_t *c = &g->candles[i];
            if (!c->alive || c->room_id != g->cur_room) continue;
            if (sx1 >= c->x - 8 && sx0 <= c->x + 8 && sy1 >= c->y - 28 && sy0 <= c->y) {
                c->alive = 0;
                c->heart_active = 1;
                c->hx = c->x * FP_ONE;
                c->hy = (c->y - 14) * FP_ONE;
                c->hvy = -0x024000;
                spawn_spark(g, c->x, c->y - 16);
                g->frame_sfx |= SOTN_SFX_CANDLE_BREAK;
            }
        }
    }

    /* Seamless Room 0 <-> Room 2 transitions */
    if (g->cur_room == 0 && nx > SOTN_R0_W * SOTN_TILE_SIZE - 8) {
        g->cur_room = 2;
        nx = 20;
        ny = ny - 672 + 208;
        g->phys.pos_x = nx * FP_ONE;
        g->phys.pos_y = ny * FP_ONE;
        g->cam_x = 0;
        g->cam_y = 16;
        memset(g->afterimg, 0, sizeof(g->afterimg));
    } else if (g->cur_room == 2 && nx < 8) {
        g->cur_room = 0;
        nx = SOTN_R0_W * SOTN_TILE_SIZE - 20;
        ny = ny - 208 + 672;
        g->phys.pos_x = nx * FP_ONE;
        g->phys.pos_y = ny * FP_ONE;
        g->cam_x = SOTN_R0_W * SOTN_TILE_SIZE - SOTN_SCREEN_W;
        g->cam_y = 528;
        memset(g->afterimg, 0, sizeof(g->afterimg));
    }

    /* Camera tracking inside active room bounds */
    int rw, rh;
    const uint16_t *unused_fg;
    cur_room_dims(g, &rw, &rh, &unused_fg);
    int max_cx = rw * SOTN_TILE_SIZE - SOTN_SCREEN_W;
    int max_cy = rh * SOTN_TILE_SIZE - SOTN_SCREEN_H;
    if (max_cx < 0) max_cx = 0;
    if (max_cy < 0) max_cy = 0;

    int target_cx = nx - (SOTN_SCREEN_W / 2);
    if (target_cx < 0) target_cx = 0;
    if (target_cx > max_cx) target_cx = max_cx;
    int dx = target_cx - g->cam_x;
    if (dx > 3) g->cam_x += (dx + 3) / 4;
    else if (dx < -3) g->cam_x += (dx - 3) / 4;
    else g->cam_x = target_cx;

    int target_cy = (g->cur_room == 0) ? (ny - 176) : 16;
    if (target_cy < 0) target_cy = 0;
    if (target_cy > max_cy) target_cy = max_cy;
    int dy = target_cy - g->cam_y;
    if (dy > 3) g->cam_y += (dy + 3) / 4;
    else if (dy < -3) g->cam_y += (dy - 3) / 4;
    else g->cam_y = target_cy;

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

static int choose_alucard_arc_frame(const sotn_game_t *g)
{
    if (g->phase == SOTN_PHASE_FOREST_CUTSCENE) {
        if (g->phase_tick <= CUTSCENE_RUN_END) {
            return ALU_SLOT_RUN_0 + (g->walk_frame % 10);
        }
        uint32_t lt = g->phase_tick - CUTSCENE_RUN_END;
        uint32_t dur = CUTSCENE_LEAP_END - CUTSCENE_RUN_END;
        return (lt < dur / 2u) ? (ALU_SLOT_JUMP_0 + 1) : (ALU_SLOT_FALL_0 + 1);
    }
    if (g->phase == SOTN_PHASE_GATE_ARRIVAL) {
        return (g->phase_tick < 10u) ? ALU_SLOT_LAND_0 : ALU_SLOT_IDLE_0;
    }
    if (g->attack_timer > 0) {
        if (g->attack_crouch) return (g->attack_timer > 10) ? ALU_SLOT_CSLASH_0 : (ALU_SLOT_CSLASH_0 + 1);
        if (g->attack_timer > 11) return ALU_SLOT_SLASH_0;
        return (g->attack_timer > 6) ? (ALU_SLOT_SLASH_0 + 1) : (ALU_SLOT_SLASH_0 + 2);
    }
    if (g->phys.backdash_timer > 0) {
        return ALU_SLOT_BACKDASH_0 + ((14 - g->phys.backdash_timer) / 5) % 3;
    }
    if (!g->phys.on_ground) {
        return (g->phys.vel_y < 0) ? (ALU_SLOT_JUMP_0 + 1) : (ALU_SLOT_FALL_0 + 1);
    }
    if (g->crouching) return ALU_SLOT_CROUCH_1;
    if (g->land_timer > 0) return ALU_SLOT_LAND_0;
    if (g->phys.vel_x != 0) return ALU_SLOT_RUN_0 + (g->walk_frame % 10);
    return ((g->tick >> 5) & 1u) ? ALU_SLOT_IDLE_1 : ALU_SLOT_IDLE_0;
}

static void draw_rain(uint16_t *fb, uint32_t tick, int cam_x)
{
    uint16_t c_rain = sotn_rgb565(88, 120, 168);
    for (int i = 0; i < 32; i++) {
        int rx = ((i * 53 + (int)tick * 3 - cam_x) % 260);
        if (rx < 0) rx += 260;
        int ry = ((i * 37 + (int)tick * 7) % 240);
        for (int s = 0; s < 5; s++) {
            int px = rx - s;
            int py = ry + s * 2;
            if ((unsigned)px < SOTN_SCREEN_W && (unsigned)py < SOTN_SCREEN_H) {
                fb[py * SOTN_SCREEN_W + px] = sotn_add565(fb[py * SOTN_SCREEN_W + px], c_rain);
            }
        }
    }
}

static void draw_hud(const sotn_game_t *g, uint16_t *fb)
{
    sotn_vdp_draw_rect_blend(fb, 6, 6, 86, 26, sotn_rgb565(10, 14, 44), SOTN_BLEND_AVG);
    sotn_vdp_draw_rect_solid(fb, 6, 6, 86, 1, sotn_rgb565(176, 152, 72));
    sotn_vdp_draw_rect_solid(fb, 6, 31, 86, 1, sotn_rgb565(176, 152, 72));
    sotn_vdp_draw_rect_solid(fb, 6, 6, 1, 26, sotn_rgb565(176, 152, 72));
    sotn_vdp_draw_rect_solid(fb, 91, 6, 1, 26, sotn_rgb565(176, 152, 72));

    char txt[24];
    snprintf(txt, sizeof(txt), "%02d", g->hp);
    sotn_vdp_draw_text_5x7(fb, 11, 11, txt, sotn_rgb565(244, 236, 204), 0x0000);
    sotn_vdp_draw_rect_solid(fb, 28, 12, 58, 5, sotn_rgb565(40, 12, 16));
    int hp_w = (g->hp * 58) / (g->hp_max > 0 ? g->hp_max : 1);
    sotn_vdp_draw_rect_solid(fb, 28, 12, hp_w, 5, sotn_rgb565(220, 44, 56));

    snprintf(txt, sizeof(txt), "H %02d", g->hearts);
    sotn_vdp_draw_text_5x7(fb, 11, 21, txt, sotn_rgb565(244, 176, 192), 0x0000);
    sotn_vdp_draw_rect_solid(fb, 42, 22, 44, 4, sotn_rgb565(14, 22, 54));
    sotn_vdp_draw_rect_solid(fb, 42, 22, 34, 4, sotn_rgb565(56, 148, 232));

    if (g->show_debug) {
        char dbg[56];
        uint32_t us = g->last_frame_us;
        uint32_t fps = (us > 0) ? (1000000u / (us < 16667u ? 16667u : us)) : 60u;
        snprintf(dbg, sizeof(dbg), "%luFPS %luUS %s R%d %d,%d",
                 (unsigned long)fps, (unsigned long)us,
                 g->vdp->pak_v2_loaded ? "PS1" : "FBK",
                 g->cur_room,
                 (int)(g->phys.pos_x >> 16), (int)(g->phys.pos_y >> 16));
        sotn_vdp_draw_rect_blend(fb, 94, 6, 156, 12, sotn_rgb565(8, 8, 16), SOTN_BLEND_AVG);
        sotn_vdp_draw_text_5x7(fb, 97, 9, dbg, sotn_rgb565(180, 232, 255), 0x0000);
    }
}

void sotn_game_render(const sotn_game_t *g, uint16_t *fb)
{
    if (!g || !fb) return;

    int shake = (g->shake_y & 1) ? 2 : 0;
    uint16_t sky_top = g->lightning_flash ? sotn_rgb565(72, 88, 136) : sotn_rgb565(6, 8, 22);
    uint16_t sky_mid = g->lightning_flash ? sotn_rgb565(108, 124, 172) : sotn_rgb565(16, 20, 46);
    uint16_t sky_bot = sotn_rgb565(22, 30, 56);
    sotn_vdp_draw_sky_gradient(fb, sky_top, sky_mid, sky_bot);

    if (g->phase == SOTN_PHASE_FOREST_CUTSCENE) {
        sotn_vdp_render_ps1_layer(g->vdp, g->world->room18_bg, SOTN_BG_W, SOTN_BG_H,
                                  (g->cam_x * 3) / 10, 0, 1, fb);
        draw_rain(fb, g->tick, g->cam_x);
        sotn_vdp_render_ps1_layer(g->vdp, g->world->room18_fg, SOTN_R18_W, SOTN_R18_H,
                                  g->cam_x, 0, 0, fb);
        sotn_vdp_draw_fog_band(fb, 146, 20, (int)(g->tick * 2u),
                               sotn_rgb565(30, 46, 68), SOTN_BLEND_AVG);
    } else {
        const uint16_t *bg = (g->cur_room == 2) ? g->world->room2_bg : g->world->room0_bg;
        int rw, rh;
        const uint16_t *fg;
        cur_room_dims(g, &rw, &rh, &fg);

        sotn_vdp_render_ps1_layer(g->vdp, bg, SOTN_BG_W, SOTN_BG_H,
                                  g->cam_x / 3, (g->cam_y + shake) / 3, 1, fb);
        draw_rain(fb, g->tick, g->cam_x);
        sotn_vdp_render_ps1_layer(g->vdp, fg, rw, rh, g->cam_x, g->cam_y + shake, 0, fb);

        /* Portcullis iron gate dropping at Room 0 col 6 (x=96) */
        if (g->cur_room == 0 && g->gate_drop > 0) {
            int gx = 96 - g->cam_x;
            int gy_top = 576 - g->cam_y + shake;
            sotn_vdp_draw_rect_solid(fb, gx + 2, gy_top, 3, g->gate_drop, sotn_rgb565(72, 76, 92));
            sotn_vdp_draw_rect_solid(fb, gx + 10, gy_top, 3, g->gate_drop, sotn_rgb565(72, 76, 92));
            sotn_vdp_draw_rect_solid(fb, gx, gy_top + g->gate_drop - 6, 16, 4, sotn_rgb565(112, 118, 136));
        }

        /* Destructible candles & dropped hearts in current room */
        for (int i = 0; i < SOTN_MAX_CANDLES; i++) {
            const sotn_candle_t *c = &g->candles[i];
            if (c->room_id != g->cur_room) continue;
            if (c->alive) {
                int cx = c->x - g->cam_x;
                int cy = c->y - g->cam_y + shake;
                if (cx > -16 && cx < SOTN_SCREEN_W + 16 && cy > 0 && cy < SOTN_SCREEN_H + 32) {
                    sotn_vdp_draw_rect_solid(fb, cx - 1, cy - 20, 3, 20, sotn_rgb565(136, 112, 64));
                    sotn_vdp_draw_rect_solid(fb, cx - 3, cy - 2, 7, 2, sotn_rgb565(96, 80, 48));
                    int flick = (int)((g->tick >> 2) & 1u);
                    sotn_vdp_draw_rect_blend(fb, cx - 3, cy - 28 - flick, 7, 7,
                                             sotn_rgb565(240, 128, 32), SOTN_BLEND_ADD);
                    sotn_vdp_draw_rect_solid(fb, cx - 1, cy - 26 - flick, 3, 5, sotn_rgb565(255, 232, 120));
                }
            } else if (c->heart_active) {
                int hx = (c->hx >> 16) - g->cam_x;
                int hy = (c->hy >> 16) - g->cam_y + shake;
                sotn_vdp_draw_rect_solid(fb, hx - 3, hy - 7, 6, 5, sotn_rgb565(220, 36, 72));
                sotn_vdp_draw_rect_solid(fb, hx - 1, hy - 2, 2, 2, sotn_rgb565(255, 160, 184));
            }
        }

        /* Sparks */
        for (int i = 0; i < SOTN_MAX_SPARKS; i++) {
            if (g->sparks[i].ttl <= 0) continue;
            int sx = g->sparks[i].x - g->cam_x;
            int sy = g->sparks[i].y - g->cam_y + shake;
            sotn_vdp_draw_rect_blend(fb, sx - 6, sy - 6, 12, 12,
                                     sotn_rgb565(120, 210, 255), SOTN_BLEND_ADD);
        }
    }

    /* Alucard blue additive afterimages */
    for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
        const sotn_afterimg_t *a = &g->afterimg[i];
        if (!a->active) continue;
        sotn_vdp_draw_arc_sprite(g->vdp, a->slot, a->x - g->cam_x, a->y - g->cam_y + shake,
                                 a->facing_left, SOTN_CLUT_AFTERIMG, SOTN_BLEND_ADD, fb);
    }

    /* Main Alucard sprite */
    int ax = (g->phys.pos_x >> 16) - g->cam_x;
    int ay = (g->phys.pos_y >> 16) - g->cam_y + shake;
    sotn_vdp_draw_arc_sprite(g->vdp, choose_alucard_arc_frame(g), ax, ay,
                             g->facing_left, SOTN_CLUT_ALUCARD, SOTN_BLEND_NONE, fb);

    /* Tapered additive crescent Alucard Sword slash arc */
    if (g->phase == SOTN_PHASE_PLAYING && g->attack_timer >= 6 && g->attack_timer <= 12) {
        int dir = g->facing_left ? -1 : 1;
        int cy = ay - (g->attack_crouch ? 20 : 30);
        int cx = ax + dir * 10;
        uint16_t c_edge = sotn_rgb565(180, 235, 255);
        uint16_t c_glow = sotn_rgb565(48, 112, 210);
        for (int dy = -13; dy <= 13; dy++) {
            int reach = 24 - (dy * dy) / 8;
            if (reach <= 4) continue;
            int py = cy + dy;
            if ((unsigned)py >= SOTN_SCREEN_H) continue;
            int x_tip = cx + dir * reach;
            int x_mid = x_tip - dir * 5;
            for (int px = (dir > 0 ? x_mid : x_tip); px <= (dir > 0 ? x_tip : x_mid); px++) {
                if ((unsigned)px < SOTN_SCREEN_W) {
                    uint16_t c = (px == x_tip || px == x_tip - dir) ? c_edge : c_glow;
                    fb[py * SOTN_SCREEN_W + px] = sotn_add565(fb[py * SOTN_SCREEN_W + px], c);
                }
            }
        }
    }

    if (g->phase == SOTN_PHASE_FOREST_CUTSCENE && g->phase_tick > CUTSCENE_LEAP_END) {
        sotn_vdp_draw_rect_blend(fb, 0, 0, SOTN_SCREEN_W, SOTN_SCREEN_H,
                                 sotn_rgb565(0, 0, 4), SOTN_BLEND_AVG);
        if (g->phase_tick > CUTSCENE_LEAP_END + 18u) {
            sotn_vdp_draw_rect_solid(fb, 0, 0, SOTN_SCREEN_W, SOTN_SCREEN_H, 0x0000);
        }
    } else if (g->phase != SOTN_PHASE_FOREST_CUTSCENE) {
        draw_hud(g, fb);
    }
}
