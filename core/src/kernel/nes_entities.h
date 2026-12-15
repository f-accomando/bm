/*
 * nes_entities.h - Authentic SMB1 Enemies, Power-Ups & Camera-Window Spawning
 *
 * Didactic note:
 *   On the NES, SMB1 keeps 5 active enemy slots in RAM ($000F-$0013) and
 *   streams new enemies from PRG-ROM only when their X coordinate enters the
 *   right edge of the camera (cam_x + 256). Here we pre-decode the stage's
 *   enemy table into up to 64 slots with `spawned = 0` and wake each entity
 *   only when it enters the camera window, preventing off-screen enemies from
 *   walking into pits before Mario arrives.
 */

#ifndef NES_ENTITIES_H
#define NES_ENTITIES_H

#include <stdint.h>
#include "nes_ppu.h"
#include "nes_level.h"

#define NES_MAX_ENEMIES 64

typedef enum {
    ENT_NONE = 0,
    ENT_GOOMBA,
    ENT_KOOPA,
    ENT_KOOPA_RED,
    ENT_PARATROOPA,
    ENT_BUZZY,
    ENT_SHELL,
    ENT_PIRANHA,
    ENT_CHEEP,
    ENT_BLOOPER,
    ENT_HAMMER_BRO,
    ENT_LAKITU,
    ENT_SPINY,
    ENT_SPINY_EGG,
    ENT_BULLET,
    ENT_PODOBOO,
    ENT_PLATFORM,
    ENT_SPRING,
    ENT_FIREBAR,
    ENT_BOWSER,
    ENT_TOAD_PEACH,
    ENT_STAR,
    ENT_MUSHROOM,
    ENT_1UP,
    ENT_FIREFLOWER,
    ENT_VINE,
    ENT_FIREBALL,
    ENT_HAMMER,
    ENT_BOWSER_FIRE,
    ENT_COIN_POP,
    ENT_BRICK_DEBRIS,
    ENT_SCORE_POPUP
} nes_entity_type_t;

/* SFX triggers emitted by entity interactions */
enum {
    NES_SFX_NONE = 0,
    NES_SFX_STOMP,
    NES_SFX_KICK,
    NES_SFX_POWERUP_GET,
    NES_SFX_1UP_GET,
    NES_SFX_BOWSER_FLAME,
    NES_SFX_BUMP_KILL
};

typedef struct {
    uint8_t  type;       /* nes_entity_type_t */
    uint8_t  subtype;    /* Original ROM eid / shell species (0=G,1=R,2=Buzzy) / popup */
    uint8_t  active;     /* 1 = exists in level */
    uint8_t  spawned;    /* 1 = entered camera window and is updating */
    uint8_t  squished;   /* >0 = countdown frames for squished Goomba / kick cooldown */
    uint8_t  emerge;     /* >0 = rising 16 px from inside bumped block */
    uint8_t  flipped;    /* 1 = upside-down death arc (NES_OAM_FLIP_V) */
    uint8_t  hp;         /* Hit points (Bowser = 5) */
    uint16_t timer;      /* Per-entity AI / animation / lifetime counter */
    int16_t  home_x;     /* Origin X for Piranha / Paratroopa / Platforms */
    int16_t  home_y;     /* Origin Y for Piranha / Paratroopa / Platforms */
    int32_t  pos_x;      /* 24.8 fixed point */
    int32_t  pos_y;      /* 24.8 fixed point */
    int32_t  vel_x;      /* 24.8 fixed point */
    int32_t  vel_y;      /* 24.8 fixed point */
} nes_entity_t;

typedef struct {
    nes_entity_t list[NES_MAX_ENEMIES];
    uint8_t      stomp_chain;   /* Reset on_ground: 100,200,400,500,800,1000,2000,4000,5000,8000,1UP */
    uint16_t     cannon_timer;  /* Shared Bill Blaster firing cadence */
    uint8_t      hard_mode;     /* PrimaryHardMode ($076A): Goomba->Buzzy & faster enemy walk */
    uint8_t      bowser_world;  /* 1..8 for Fake Bowser ($D736) & World>=6 hammer throw */
    uint8_t      active_frenzy; /* 0=none, 0x48=Cheep leap frenzy, 0x49=Bullet frenzy */
    uint16_t     frenzy_timer;  /* Cadence counter for active frenzy spawner */
    uint8_t      jump_held;     /* HID_A held for Jumpspring -0x0900 super bounce */
} nes_entity_mgr_t;

/* Populates enemies from authentic SMB1 enemy_data bytes (terminated by 0xFF). */
void nes_entities_init_stage(nes_entity_mgr_t *mgr, const uint8_t *enemy_data,
                             nes_area_type_t area_type);

/* Spawns Piranha Plants inside vertical pipes (ROM $98F2, skipped in 1-1, subareas, water, warp). */
void nes_entities_spawn_pipe_piranhas(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                                      int stage_idx, int in_subarea);

/* Spawns a Coin (0), Super Mushroom (1), Fire Flower (2), or Star (3) at (col, row). */
void nes_entities_spawn_powerup(nes_entity_mgr_t *mgr, int col, int row, int power_kind);

/* Spawns a bouncing fireball from Fire Mario. */
void nes_entities_spawn_fireball(nes_entity_mgr_t *mgr, int wx, int wy, int facing_left);

/* Spawns 4 brick debris shards when Big Mario breaks a brick. */
void nes_entities_spawn_brick_debris(nes_entity_mgr_t *mgr, int col, int row);

/* Spawns Toad (is_peach=0) or Princess Peach (is_peach=1) at (wx, wy). */
void nes_entities_spawn_npc(nes_entity_mgr_t *mgr, int wx, int wy, int is_peach);

/* Spawns a floating score popup (val: 100..8000, or 1 for 1UP). */
void nes_entities_spawn_popup(nes_entity_mgr_t *mgr, int wx, int wy, uint16_t val);

/* Spawns a climbing vine rising from brick (col, row). */
void nes_entities_spawn_vine(nes_entity_mgr_t *mgr, int col, int row);

/* Handles enemy flip-kills and mushroom bounces when block (col, row) is bumped. */
void nes_entities_on_block_bump(nes_entity_mgr_t *mgr, int col, int row,
                                uint32_t *score, int *lives);

/* Returns number of currently active Mario fireballs (ROM caps at 2). */
int nes_entities_count_fireballs(const nes_entity_mgr_t *mgr);

/* Fires Bullet Bills from visible Bill Blaster cannons on a ROM cadence. */
void nes_entities_update_cannons(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                                 int cam_x, int32_t mario_x);

/*
 * Updates all spawned entities (waking dormant ones at cam_x + 272).
 * Updates *mario_x and *mario_y (moving platforms), *mario_vy, *score, *coins, *is_big, *star_timer.
 */
void nes_entities_update(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                         int cam_x, int32_t *mario_x, int32_t *mario_y, int32_t *mario_vy,
                         int *on_ground, int *is_big, int is_crouching, int *star_timer,
                         uint32_t *score, uint32_t *coins, int *lives,
                         int *player_hurt, int *climbing_vine, uint8_t *sfx_event);

/* Appends active, visible entity sprites to NativePPU OAM starting at *oam_idx. */
void nes_entities_render(const nes_entity_mgr_t *mgr, nes_ppu_t *ppu,
                         int cam_x, uint32_t frame, int *oam_idx);

#endif /* NES_ENTITIES_H */
