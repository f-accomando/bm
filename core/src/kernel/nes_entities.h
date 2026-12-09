/*
 * nes_entities.h - Enemies (Goomba), Power-Ups (Mushroom), and Coin Popups
 *
 * Didactic note:
 *   On the NES, SMB1 maintains fixed-size object slots in RAM ($000F-$001E)
 *   for up to 5 active enemies plus power-ups and coin animations.
 *   Here we mirror that clean fixed-array design without dynamic allocation.
 */

#ifndef NES_ENTITIES_H
#define NES_ENTITIES_H

#include <stdint.h>
#include "nes_ppu.h"
#include "nes_level.h"

#define NES_MAX_ENEMIES 16

typedef enum {
    ENT_NONE = 0,
    ENT_GOOMBA,
    ENT_KOOPA,
    ENT_SHELL,
    ENT_PIRANHA,
    ENT_CHEEP,
    ENT_BLOOPER,
    ENT_HAMMER_BRO,
    ENT_LAKITU,
    ENT_SPINY,
    ENT_BULLET,
    ENT_PLATFORM,
    ENT_SPRING,
    ENT_FIREBAR,
    ENT_BOWSER,
    ENT_TOAD_PEACH,
    ENT_STAR,
    ENT_MUSHROOM,
    ENT_FIREFLOWER,
    ENT_FIREBALL,
    ENT_COIN_POP
} nes_entity_type_t;

typedef struct {
    uint8_t type;       /* nes_entity_type_t */
    uint8_t active;     /* 1 = updating & visible */
    uint8_t squished;   /* >0 = countdown frames for squished Goomba */
    int32_t pos_x;      /* 24.8 fixed point */
    int32_t pos_y;      /* 24.8 fixed point */
    int32_t vel_x;      /* 24.8 fixed point */
    int32_t vel_y;      /* 24.8 fixed point */
} nes_entity_t;

typedef struct {
    nes_entity_t list[NES_MAX_ENEMIES];
} nes_entity_mgr_t;

/* Populates enemies from authentic SMB1 enemy_data bytes (terminated by 0xFF). */
void nes_entities_init_stage(nes_entity_mgr_t *mgr, const uint8_t *enemy_data,
                             nes_area_type_t area_type);

/* Spawns a Coin (0), Super Mushroom (1), or Fire Flower (2) at (col, row). */
void nes_entities_spawn_powerup(nes_entity_mgr_t *mgr, int col, int row, int power_kind);

/* Spawns a bouncing fireball from Fire Mario. */
void nes_entities_spawn_fireball(nes_entity_mgr_t *mgr, int wx, int wy, int facing_left);

/*
 * Updates all active entities (gravity, wall bounce, Mario stomp/collect).
 * Updates *score, *coins, *is_big, *star_timer, and *mario_vel_y.
 */
void nes_entities_update(nes_entity_mgr_t *mgr, const nes_level_t *lvl,
                         int32_t mario_x, int32_t mario_y, int32_t *mario_vy,
                         int *on_ground, int *is_big, int *star_timer,
                         uint32_t *score, uint32_t *coins,
                         int *player_hurt);

/* Spawns Toad (is_peach=0) or Princess Peach (is_peach=1) at (wx, wy). */
void nes_entities_spawn_npc(nes_entity_mgr_t *mgr, int wx, int wy, int is_peach);

/* Appends active entity sprites to NativePPU OAM starting at *oam_idx. */
void nes_entities_render(const nes_entity_mgr_t *mgr, nes_ppu_t *ppu,
                         int cam_x, uint32_t frame, int *oam_idx);

#endif /* NES_ENTITIES_H */
