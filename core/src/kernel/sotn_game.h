/*
 * sotn_game.h - Real Deconstructed NO3 Forest Cutscene & Castle Entrance Engine
 */
#ifndef SOTN_GAME_H
#define SOTN_GAME_H

#include "sotn_assets.h"

#define SOTN_BTN_LEFT     (1u << 0)
#define SOTN_BTN_RIGHT    (1u << 1)
#define SOTN_BTN_UP       (1u << 2)
#define SOTN_BTN_DOWN     (1u << 3)
#define SOTN_BTN_JUMP     (1u << 4)
#define SOTN_BTN_ATTACK   (1u << 5)
#define SOTN_BTN_BACKDASH (1u << 6)
#define SOTN_BTN_START    (1u << 7)
#define SOTN_BTN_SELECT   (1u << 8)
#define SOTN_BTN_REPLAY   (1u << 9)

#define SOTN_SFX_FOOTSTEP     (1u << 0)
#define SOTN_SFX_JUMP         (1u << 1)
#define SOTN_SFX_LAND         (1u << 2)
#define SOTN_SFX_SLASH        (1u << 3)
#define SOTN_SFX_BACKDASH     (1u << 4)
#define SOTN_SFX_CANDLE_BREAK (1u << 5)
#define SOTN_SFX_HEART        (1u << 6)
#define SOTN_SFX_GATE_SLAM    (1u << 7)
#define SOTN_SFX_THUNDER      (1u << 8)

typedef enum {
    SOTN_PHASE_FOREST_CUTSCENE = 0,
    SOTN_PHASE_GATE_ARRIVAL    = 1,
    SOTN_PHASE_PLAYING         = 2
} sotn_phase_t;

#define SOTN_MAX_AFTERIMG 6
#define SOTN_MAX_CANDLES  7
#define SOTN_MAX_SPARKS   8

typedef struct {
    int     active;
    int     x, y;
    uint8_t slot;
    uint8_t facing_left;
    uint8_t ttl;
} sotn_afterimg_t;

typedef struct {
    int     room_id;
    int     x, y;
    int     alive;
    int     heart_active;
    int32_t hx, hy, hvy;
} sotn_candle_t;

typedef struct {
    int x, y;
    int ttl;
} sotn_spark_t;

typedef struct {
    const sotn_vdp_t   *vdp;
    const sotn_world_t *world;

    sotn_phase_t phase;
    int          cur_room; /* 18 = Forest, 0 = Gatehouse, 2 = Entrance Hall */
    uint32_t     tick;
    uint32_t     phase_tick;
    uint32_t     prev_btn;
    uint32_t     frame_sfx;

    sotn_phys_t  phys;
    int          facing_left;
    int          crouching;
    int          attack_timer;
    int          attack_crouch;
    int          land_timer;
    int          walk_frame;

    int          cam_x;
    int          cam_y;
    int          shake_y;
    int          gate_drop; /* 0..96 px portcullis drop */
    int          lightning_flash;

    int          hp;
    int          hp_max;
    int          mp;
    int          hearts;
    int          show_debug;
    uint32_t     last_frame_us;

    sotn_afterimg_t afterimg[SOTN_MAX_AFTERIMG];
    int             afterimg_head;
    sotn_candle_t   candles[SOTN_MAX_CANDLES];
    sotn_spark_t    sparks[SOTN_MAX_SPARKS];
} sotn_game_t;

void sotn_game_init(sotn_game_t *g, const sotn_vdp_t *vdp, const sotn_world_t *world);
void sotn_game_step(sotn_game_t *g, uint32_t buttons);
void sotn_game_render(const sotn_game_t *g, uint16_t *fb_rgb565);

#if defined(__arm__) && !defined(SOTN_HOST_BUILD)
#include "drivers/fb.h"
void sotn_demo(framebuffer_t *fb);
#endif

#endif
