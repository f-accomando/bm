/*
 * nes_entities_update_asm.S - Pure ARM32 (ARMv6) SMB1 Entity AI, Physics &
 *                             Collision Update
 *
 * 1:1 port of core/src/kernel/nes_entities.c (s_sin16, is_walking_type,
 * is_enemy_collidable, nes_entities_update).
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

@ --- Local Stack Frame Layout for nes_entities_update ---
@ Pushed: {r4-r11, lr} = 36 bytes
@ Sub:    52 bytes (total 88 bytes, 8-byte aligned)
.equ FRAME_SIZE,        52
.equ CALLER_BASE,       (36 + FRAME_SIZE)

.equ LOC_MARIO_X_PTR,   16
.equ LOC_MARIO_TOP,     20
.equ LOC_MARIO_H,       24
.equ LOC_MARIO_AX,      28
.equ LOC_MARIO_AY,      32
.equ LOC_SCRATCH0,      36
.equ LOC_SCRATCH1,      40
.equ LOC_SCRATCH2,      44
.equ LOC_SCRATCH3,      48

.equ ARG_MARIO_Y,       (CALLER_BASE + 0)
.equ ARG_MARIO_VY,      (CALLER_BASE + 4)
.equ ARG_ON_GROUND,     (CALLER_BASE + 8)
.equ ARG_IS_BIG,        (CALLER_BASE + 12)
.equ ARG_IS_CROUCHING,  (CALLER_BASE + 16)
.equ ARG_STAR_TIMER,    (CALLER_BASE + 20)
.equ ARG_SCORE,         (CALLER_BASE + 24)
.equ ARG_COINS,         (CALLER_BASE + 28)
.equ ARG_LIVES,         (CALLER_BASE + 32)
.equ ARG_PLAYER_HURT,   (CALLER_BASE + 36)
.equ ARG_CLIMBING_VINE, (CALLER_BASE + 40)
.equ ARG_SFX_EVENT,     (CALLER_BASE + 44)


/* ----------------------------------------------------------------------------
 * static int is_walking_type(uint8_t t);
 *   r0 = t
 * -------------------------------------------------------------------------- */
    .type   is_walking_type, %function
is_walking_type:
    and     r0, r0, #0xFF
    sub     r1, r0, #ENT_GOOMBA
    cmp     r1, #(ENT_SHELL - ENT_GOOMBA)       @ 1..6
    movls   r0, #1
    bxls    lr
    cmp     r0, #ENT_HAMMER_BRO
    cmpne   r0, #ENT_SPINY
    cmpne   r0, #ENT_SPINY_EGG
    moveq   r0, #1
    bxeq    lr
    sub     r1, r0, #ENT_STAR
    cmp     r1, #(ENT_1UP - ENT_STAR)           @ 21..23
    movls   r0, #1
    movhi   r0, #0
    bx      lr


/* ----------------------------------------------------------------------------
 * static int is_enemy_collidable(uint8_t t);
 *   r0 = t
 * -------------------------------------------------------------------------- */
    .type   is_enemy_collidable, %function
is_enemy_collidable:
    and     r0, r0, #0xFF
    sub     r1, r0, #ENT_GOOMBA
    cmp     r1, #(ENT_BUZZY - ENT_GOOMBA)       @ 1..5
    movls   r0, #1
    bxls    lr
    cmp     r0, #ENT_SPINY
    moveq   r0, #1
    movne   r0, #0
    bx      lr


/* ----------------------------------------------------------------------------
 * Local tail-call helper for nes_aabb_hit(mx + 2, mario_top, 12, mario_h, x2, y2, w2, h2)
 * Must be called with nes_entities_update's sp active.
 *   r0 = x2, r1 = y2, r2 = w2, r3 = h2
 *   Returns r0 = 1 if overlapping, 0 otherwise.
 * -------------------------------------------------------------------------- */
    .type   mario_aabb_hit, %function
mario_aabb_hit:
    add     r12, r2, #12            @ max_dx = 12 + w2
    str     r12, [sp, #0]
    ldr     r12, [sp, #LOC_MARIO_H]
    add     r12, r12, r3            @ max_dy = mario_h + h2
    str     r12, [sp, #4]
    add     r2, r2, r0, lsl #1      @ bx = x2 * 2 + w2
    add     r3, r3, r1, lsl #1      @ by = y2 * 2 + h2
    ldr     r0, [sp, #LOC_MARIO_AX]
    ldr     r1, [sp, #LOC_MARIO_AY]
    b       nes_asm_aabb_overlap


/* ----------------------------------------------------------------------------
 * void nes_entities_update(
 *     nes_entity_mgr_t *mgr, const nes_level_t *lvl,
 *     int cam_x, int32_t *mario_x, int32_t *mario_y, int32_t *mario_vy,
 *     int *on_ground, int *is_big, int is_crouching, int *star_timer,
 *     uint32_t *score, uint32_t *coins, int *lives,
 *     int *player_hurt, int *climbing_vine, uint8_t *sfx_event);
 * -------------------------------------------------------------------------- */
    .global nes_entities_update
    .type   nes_entities_update, %function
nes_entities_update:
    push    {r4-r11, lr}
    sub     sp, sp, #FRAME_SIZE

    mov     r4, r0                  @ r4 = mgr
    mov     r5, r1                  @ r5 = lvl
    mov     r6, r2                  @ r6 = cam_x
    str     r3, [sp, #LOC_MARIO_X_PTR]

    ldr     r9, [r3]
    asr     r9, r9, #8              @ r9 = mx = *mario_x >> 8
    ldr     r0, [sp, #ARG_MARIO_Y]
    ldr     r10, [r0]
    asr     r10, r10, #8            @ r10 = my = *mario_y >> 8

    ldr     r0, [sp, #ARG_IS_BIG]
    ldr     r0, [r0]
    ldr     r1, [sp, #ARG_IS_CROUCHING]
    mov     r2, #0                  @ tall = 0
    cmp     r0, #1
    blt     .Leu_tall_done
    cmp     r1, #0
    moveq   r2, #1                  @ tall = 1
.Leu_tall_done:
    cmp     r2, #0
    subne   r1, r10, #14            @ mario_top = tall ? (my - 14) : my
    moveq   r1, r10
    movne   r3, #30                 @ mario_h = tall ? 30 : 16
    moveq   r3, #16
    str     r1, [sp, #LOC_MARIO_TOP]
    str     r3, [sp, #LOC_MARIO_H]

    lsl     r0, r9, #1
    add     r0, r0, #16             @ (mx + 2) * 2 + 12 = 2 * mx + 16
    str     r0, [sp, #LOC_MARIO_AX]
    lsl     r0, r1, #1
    add     r0, r0, r3              @ mario_top * 2 + mario_h
    str     r0, [sp, #LOC_MARIO_AY]

    ldr     r0, [sp, #ARG_ON_GROUND]
    ldr     r0, [r0]
    cmp     r0, #0
    addne   r12, r4, #2048
    movne   r1, #0
    strbne  r1, [r12, #0]           @ mgr->stomp_chain = 0

    ldr     r0, [sp, #ARG_CLIMBING_VINE]
    cmp     r0, #0
    movne   r1, #0
    strne   r1, [r0]

    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_NONE
    strbne  r1, [r0]

    @ --- Area frenzy spawners ---
    ldr     r12, =LVL_NUM_FRENZY
    ldr     r0, [r5, r12]           @ num_frenzy
    mov     r7, #0                  @ k = 0
.Leu_frenzy_scan:
    cmp     r7, r0
    bge     .Leu_frenzy_exec
    ldr     r12, =LVL_FRENZY_COLS
    add     r12, r5, r12
    lsl     r1, r7, #1
    ldrh    r2, [r12, r1]
    lsl     r2, r2, #4              @ fwx = frenzy_cols[k] * 16
    cmp     r9, r2
    blt     .Leu_frenzy_scan_next
    add     r2, r2, #32
    cmp     r9, r2
    bge     .Leu_frenzy_scan_next
    ldr     r12, =LVL_FRENZY_TYPES
    add     r12, r5, r12
    ldrb    r3, [r12, r7]
    cmp     r3, #0x4A
    moveq   r3, #0
    add     r12, r4, #2048
    strb    r3, [r12, #6]           @ mgr->active_frenzy
.Leu_frenzy_scan_next:
    add     r7, r7, #1
    b       .Leu_frenzy_scan

.Leu_frenzy_exec:
    add     r12, r4, #2048
    ldrb    r0, [r12, #6]           @ mgr->active_frenzy
    cmp     r0, #0x48
    bne     .Leu_frenzy_chk49

    ldrh    r7, [r12, #8]           @ mgr->frenzy_timer
    add     r7, r7, #1
    uxth    r7, r7
    strh    r7, [r12, #8]
    mov     r0, r7
    mov     r1, #44
    bl      nes_udivmod
    cmp     r1, #10
    bne     .Leu_loop_start

    mov     r1, #37
    mul     r0, r7, r1
    mov     r1, #192
    bl      nes_udivmod             @ r1 = (frenzy_timer * 37u) % 192u
    add     r3, r6, #32
    add     r3, r3, r1              @ cx
    mov     r0, #0x00E0
    cmp     r3, r9
    rsbge   r0, r0, #0              @ cvx = (cx < mx) ? 0x00E0 : -0x00E0
    mov     r1, #228
    str     r1, [sp, #0]
    str     r0, [sp, #4]
    mov     r1, #0x0480
    rsb     r1, r1, #0
    str     r1, [sp, #8]
    mov     r1, #1
    str     r1, [sp, #12]
    mov     r0, r4
    mov     r1, #ENT_CHEEP
    mov     r2, #0x14
    bl      nes_ent_add_sub
    b       .Leu_loop_start

.Leu_frenzy_chk49:
    cmp     r0, #0x49
    bne     .Leu_loop_start

    ldrh    r7, [r12, #8]
    add     r7, r7, #1
    uxth    r7, r7
    strh    r7, [r12, #8]
    mov     r0, r7
    mov     r1, #60
    bl      nes_udivmod
    cmp     r1, #20
    bne     .Leu_loop_start

    mov     r1, #29
    mul     r0, r7, r1
    mov     r1, #112
    bl      nes_udivmod             @ r1 = (frenzy_timer * 29u) % 112u
    add     r0, r1, #64             @ by
    str     r0, [sp, #0]
    mov     r0, #0x0180
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    mov     r0, #0
    str     r0, [sp, #8]
    mov     r0, #1
    str     r0, [sp, #12]
    mov     r0, r4
    mov     r1, #ENT_BULLET
    mov     r2, #0x17
    add     r3, r6, #NES_SCREEN_W
    bl      nes_ent_add_sub

    @ --- Main entity loop (i = 0..63) ---
.Leu_loop_start:
    mov     r8, #0                  @ i = 0
    mov     r7, r4                  @ e = &mgr->list[0]

.Leu_ent_loop:
    ldrb    r0, [r7, #ENT_ACTIVE]
    cmp     r0, #0
    beq     .Leu_next_ent

    ldr     r11, [r7, #ENT_POS_X]
    asr     r11, r11, #8            @ r11 = ex = e->pos_x >> 8

    ldrb    r0, [r7, #ENT_SPAWNED]
    cmp     r0, #0
    bne     .Leu_chk_despawn
    add     r1, r6, #(NES_SCREEN_W + 16)
    cmp     r11, r1
    bgt     .Leu_next_ent
    mov     r0, #1
    strb    r0, [r7, #ENT_SPAWNED]

.Leu_chk_despawn:
    sub     r1, r6, #64
    cmp     r11, r1
    bge     .Leu_chk_flipped
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_PLATFORM
    cmpne   r0, #ENT_TOAD_PEACH
    cmpne   r0, #ENT_LAKITU
    beq     .Leu_chk_flipped
    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

.Leu_chk_flipped:
    ldrb    r0, [r7, #ENT_FLIPPED]
    cmp     r0, #0
    beq     .Leu_chk_squished
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0028
    cmp     r0, #0x0400
    movgt   r0, #0x0400
    str     r0, [r7, #ENT_VEL_Y]
    ldr     r1, [r7, #ENT_POS_X]
    ldr     r2, [r7, #ENT_VEL_X]
    add     r1, r1, r2
    str     r1, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_POS_Y]
    add     r1, r1, r0
    str     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    cmp     r1, #248
    movgt   r0, #0
    strbgt  r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

.Leu_chk_squished:
    ldrb    r0, [r7, #ENT_SQUISHED]
    ldrb    r1, [r7, #ENT_TYPE]
    cmp     r0, #0
    beq     .Leu_chk_emerge
    cmp     r1, #ENT_SPRING
    beq     .Leu_chk_emerge
    sub     r0, r0, #1
    strb    r0, [r7, #ENT_SQUISHED]
    cmp     r1, #ENT_GOOMBA
    bne     .Leu_chk_emerge
    cmp     r0, #0
    moveq   r2, #0
    strbeq  r2, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

.Leu_chk_emerge:
    ldrb    r0, [r7, #ENT_EMERGE]
    cmp     r0, #0
    beq     .Leu_dispatch_type
    sub     r0, r0, #1
    strb    r0, [r7, #ENT_EMERGE]
    ldr     r1, [r7, #ENT_POS_Y]
    sub     r1, r1, #0x0080
    str     r1, [r7, #ENT_POS_Y]
    b       .Leu_next_ent

.Leu_dispatch_type:
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_COIN_POP
    beq     .Leu_coin_pop
    cmp     r0, #ENT_BRICK_DEBRIS
    beq     .Leu_brick_debris
    cmp     r0, #ENT_SCORE_POPUP
    beq     .Leu_score_popup
    cmp     r0, #ENT_TOAD_PEACH
    beq     .Leu_next_ent
    cmp     r0, #ENT_VINE
    beq     .Leu_vine
    cmp     r0, #ENT_PLATFORM
    beq     .Leu_platform
    cmp     r0, #ENT_SPRING
    beq     .Leu_spring
    cmp     r0, #ENT_FIREBAR
    beq     .Leu_firebar
    cmp     r0, #ENT_PODOBOO
    beq     .Leu_podoboo
    cmp     r0, #ENT_PIRANHA
    beq     .Leu_piranha
    cmp     r0, #ENT_HAMMER
    beq     .Leu_hammer
    cmp     r0, #ENT_BOWSER_FIRE
    beq     .Leu_bowser_fire
    cmp     r0, #ENT_BULLET
    beq     .Leu_bullet
    cmp     r0, #ENT_LAKITU
    beq     .Leu_lakitu
    cmp     r0, #ENT_CHEEP
    beq     .Leu_cheep
    cmp     r0, #ENT_BLOOPER
    beq     .Leu_blooper
    cmp     r0, #ENT_BOWSER
    beq     .Leu_bowser
    cmp     r0, #ENT_FIREBALL
    beq     .Leu_fireball
    b       .Leu_walking_chk

@ --- ENT_COIN_POP ---
.Leu_coin_pop:
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0028
    str     r0, [r7, #ENT_VEL_Y]
    ldr     r1, [r7, #ENT_POS_Y]
    add     r1, r1, r0
    str     r1, [r7, #ENT_POS_Y]
    cmp     r0, #0x0200
    movgt   r1, #0
    strbgt  r1, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

@ --- ENT_BRICK_DEBRIS ---
.Leu_brick_debris:
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0038
    str     r0, [r7, #ENT_VEL_Y]
    ldr     r1, [r7, #ENT_POS_X]
    ldr     r2, [r7, #ENT_VEL_X]
    add     r1, r1, r2
    str     r1, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_POS_Y]
    add     r1, r1, r0
    str     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    cmp     r1, #240
    movgt   r0, #0
    strbgt  r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

@ --- ENT_SCORE_POPUP ---
.Leu_score_popup:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]
    ldr     r1, [r7, #ENT_POS_Y]
    ldr     r2, [r7, #ENT_VEL_Y]
    add     r1, r1, r2
    str     r1, [r7, #ENT_POS_Y]
    cmp     r0, #36
    movhs   r1, #0
    strbhs  r1, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

@ --- ENT_VINE ---
.Leu_vine:
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    sub     r1, r1, #48             @ top_y = vy - 48
    add     r0, r11, #2             @ vx + 2
    mov     r2, #12
    mov     r3, #64
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r1, [sp, #ARG_CLIMBING_VINE]
    cmp     r1, #0
    movne   r2, #1
    strne   r2, [r1]
    b       .Leu_next_ent
    .ltorg

@ --- ENT_PLATFORM ---
.Leu_platform:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]

    ldrb    r1, [r7, #ENT_SUBTYPE]
    cmp     r1, #0x2B
    cmpne   r1, #0x2C
    moveq   r2, #32
    movne   r2, #48
    str     r2, [sp, #LOC_SCRATCH0] @ w_px

    cmp     r1, #0x29
    bne     .Leu_plat_chk26
    ldr     r2, [r7, #ENT_VEL_Y]
    ldr     r3, [r7, #ENT_POS_Y]
    cmp     r2, #0
    addgt   r3, r3, r2
    strgt   r3, [r7, #ENT_POS_Y]
    asr     r3, r3, #8
    cmp     r3, #244
    ble     .Leu_plat_ride
    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

.Leu_plat_chk26:
    cmp     r1, #0x26
    cmpne   r1, #0x27
    bne     .Leu_plat_chk25
    ldr     r2, [r7, #ENT_VEL_Y]
    ldr     r3, [r7, #ENT_POS_Y]
    add     r3, r3, r2
    str     r3, [r7, #ENT_POS_Y]
    asr     r1, r3, #8              @ py
    cmp     r2, #0
    ble     .Leu_plat_wrap_neg
    cmp     r1, #236
    movgt   r3, #0x2000             @ 32 << 8
    strgt   r3, [r7, #ENT_POS_Y]
    b       .Leu_plat_ride
.Leu_plat_wrap_neg:
    cmp     r2, #0
    bge     .Leu_plat_ride
    cmp     r1, #32
    movlt   r3, #0xEC00             @ 236 << 8
    strlt   r3, [r7, #ENT_POS_Y]
    b       .Leu_plat_ride

.Leu_plat_chk25:
    cmp     r1, #0x25
    bne     .Leu_plat_horiz
    mov     r1, #96
    bl      nes_udivmod
    ldr     r2, [r7, #ENT_VEL_Y]
    cmp     r1, #0
    rsbeq   r2, r2, #0
    streq   r2, [r7, #ENT_VEL_Y]
    ldr     r3, [r7, #ENT_POS_Y]
    add     r3, r3, r2
    str     r3, [r7, #ENT_POS_Y]
    b       .Leu_plat_ride

.Leu_plat_horiz:
    mov     r1, #96
    bl      nes_udivmod
    ldr     r2, [r7, #ENT_VEL_X]
    cmp     r1, #0
    rsbeq   r2, r2, #0
    streq   r2, [r7, #ENT_VEL_X]
    ldr     r3, [r7, #ENT_POS_X]
    add     r3, r3, r2
    str     r3, [r7, #ENT_POS_X]

.Leu_plat_ride:
    ldr     r3, [r7, #ENT_POS_X]
    asr     r3, r3, #8              @ px
    ldr     r11, [r7, #ENT_POS_Y]
    asr     r11, r11, #8            @ py
    ldr     r0, [sp, #ARG_MARIO_VY]
    ldr     r1, [r0]
    cmp     r1, #0
    blt     .Leu_next_ent
    add     r2, r9, #12             @ mx + 12
    cmp     r2, r3
    ble     .Leu_next_ent
    ldr     r12, [sp, #LOC_SCRATCH0]
    add     r3, r3, r12             @ px + w_px
    add     r2, r9, #2              @ mx + 2
    cmp     r2, r3
    bge     .Leu_next_ent
    add     r2, r10, #16            @ my + 16
    cmp     r2, r11
    blt     .Leu_next_ent
    add     r3, r11, #10            @ py + 10
    cmp     r2, r3
    bgt     .Leu_next_ent

    mov     r2, #0
    str     r2, [r0]                @ *mario_vy = 0
    sub     r2, r11, #16
    lsl     r2, r2, #8
    ldr     r0, [sp, #ARG_MARIO_Y]
    str     r2, [r0]                @ *mario_y = (py - 16) << 8
    ldr     r0, [sp, #LOC_MARIO_X_PTR]
    ldr     r2, [r0]
    ldr     r3, [r7, #ENT_VEL_X]
    add     r2, r2, r3
    str     r2, [r0]                @ *mario_x += e->vel_x
    ldr     r0, [sp, #ARG_ON_GROUND]
    mov     r2, #1
    str     r2, [r0]                @ *on_ground = 1
    ldrb    r0, [r7, #ENT_SUBTYPE]
    cmp     r0, #0x29
    bne     .Leu_next_ent
    ldr     r1, [r7, #ENT_VEL_Y]
    cmp     r1, #0
    moveq   r1, #0x0140
    streq   r1, [r7, #ENT_VEL_Y]
    b       .Leu_next_ent

@ --- ENT_SPRING ---
.Leu_spring:
    ldr     r2, [r7, #ENT_POS_Y]
    asr     r2, r2, #8              @ sy
    ldrb    r0, [r7, #ENT_SQUISHED]
    cmp     r0, #0
    beq     .Leu_spring_check
    sub     r0, r0, #1
    strb    r0, [r7, #ENT_SQUISHED]
    cmp     r0, #6
    movgt   r1, #6
    movle   r1, #10
    add     r1, r2, r1
    sub     r1, r1, #16
    lsl     r1, r1, #8
    ldr     r3, [sp, #ARG_MARIO_Y]
    str     r1, [r3]
    ldr     r3, [sp, #ARG_MARIO_VY]
    mov     r1, #0
    str     r1, [r3]
    ldr     r12, [sp, #ARG_ON_GROUND]
    mov     r2, #1
    str     r2, [r12]
    cmp     r0, #0
    bne     .Leu_next_ent
    add     r12, r4, #2048
    ldrb    r1, [r12, #10]          @ mgr->jump_held
    cmp     r1, #0
    movne   r1, #0x0900
    moveq   r1, #0x0580
    rsb     r1, r1, #0
    str     r1, [r3]                @ *mario_vy
    ldr     r12, [sp, #ARG_ON_GROUND]
    mov     r2, #0
    str     r2, [r12]
    mov     r0, #0
    ldr     r12, =nes_flt_587_33
    vldr    s0, [r12]
    mov     r1, #120
    mov     r2, #1
    mov     r3, #95
    bl      audio_note
    b       .Leu_next_ent

.Leu_spring_check:
    mov     r0, r11
    mov     r1, r2
    mov     r2, #16
    mov     r3, #20
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r0, [sp, #ARG_MARIO_VY]
    ldr     r1, [r0]
    cmp     r1, #0
    blt     .Leu_next_ent
    mov     r1, #12
    strb    r1, [r7, #ENT_SQUISHED]
    mov     r1, #0
    str     r1, [r0]
    b       .Leu_next_ent

@ --- ENT_FIREBAR ---
.Leu_firebar:
    ldrb    r1, [r7, #ENT_SUBTYPE]
    mov     r2, #1                  @ dir = 1
    cmp     r1, #0x1D
    cmpne   r1, #0x1E
    cmpne   r1, #0x21
    cmpne   r1, #0x22
    mvneq   r2, #0                  @ dir = -1
    mov     r3, #1                  @ spd = 1
    cmp     r1, #0x1C
    cmpne   r1, #0x1E
    cmpne   r1, #0x20
    cmpne   r1, #0x22
    moveq   r3, #2                  @ spd = 2
    cmp     r1, #0x1F
    movge   r12, #12
    movlt   r12, #6
    str     r12, [sp, #LOC_SCRATCH1] @ balls

    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]

    lsr     r0, r0, #3
    cmp     r3, #2
    lsleq   r0, r0, #1
    cmp     r2, #0
    rsblt   r0, r0, #0
    and     r0, r0, #15
    str     r0, [sp, #LOC_SCRATCH3] @ angle

    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    str     r1, [sp, #LOC_SCRATCH0] @ fy_base

    mov     r0, #1
    str     r0, [sp, #LOC_SCRATCH2] @ k = 1

.Leu_firebar_loop:
    ldr     r0, [sp, #LOC_SCRATCH2] @ k
    ldr     r1, [sp, #LOC_SCRATCH1] @ balls
    cmp     r0, r1
    bge     .Leu_next_ent

    rsb     r2, r0, r0, lsl #3      @ k * 7
    ldr     r3, [sp, #LOC_SCRATCH3] @ angle
    ldr     r12, =nes_s_sin16
    add     r0, r3, #4
    and     r0, r0, #15
    ldrsb   r0, [r12, r0]
    mul     r0, r2, r0
    cmp     r0, #0
    addlt   r0, r0, #15
    asr     r0, r0, #4
    add     r0, r11, r0             @ fx

    ldrsb   r1, [r12, r3]
    mul     r1, r2, r1
    cmp     r1, #0
    addlt   r1, r1, #15
    asr     r1, r1, #4
    ldr     r12, [sp, #LOC_SCRATCH0] @ fy_base
    add     r1, r12, r1             @ fy

    mov     r2, #8
    mov     r3, #8
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_firebar_next
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ldreq   r1, [sp, #ARG_PLAYER_HURT]
    moveq   r2, #1
    streq   r2, [r1]

.Leu_firebar_next:
    ldr     r0, [sp, #LOC_SCRATCH2]
    add     r0, r0, #1
    str     r0, [sp, #LOC_SCRATCH2]
    b       .Leu_firebar_loop

@ --- ENT_PODOBOO ---
.Leu_podoboo:
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0018
    ldr     r1, [r7, #ENT_POS_Y]
    add     r1, r1, r0
    asr     r2, r1, #8
    cmp     r2, #224
    blt     .Leu_podoboo_store
    mov     r1, #0xE000             @ 224 << 8
    mov     r0, #0x0480
    rsb     r0, r0, #0
    mov     r2, #224
.Leu_podoboo_store:
    str     r0, [r7, #ENT_VEL_Y]
    str     r1, [r7, #ENT_POS_Y]
    mov     r0, r11
    mov     r1, r2
    mov     r2, #12
    mov     r3, #12
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ldreq   r1, [sp, #ARG_PLAYER_HURT]
    moveq   r2, #1
    streq   r2, [r1]
    b       .Leu_next_ent

@ --- ENT_PIRANHA ---
.Leu_piranha:
    ldrh    r0, [r7, #ENT_TIMER]
    mov     r1, #114
    bl      nes_udivmod             @ r1 = cyc
    sub     r0, r9, r11             @ dx_m = mx + 8 - (ex + 8)
    cmp     r0, #0
    rsblt   r0, r0, #0
    cmp     r1, #0
    bne     .Leu_piranha_run
    cmp     r0, #24
    bge     .Leu_piranha_run
    ldrsh   r2, [r7, #ENT_HOME_Y]
    lsl     r2, r2, #8
    str     r2, [r7, #ENT_POS_Y]
    b       .Leu_next_ent

.Leu_piranha_run:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]

    mov     r2, #0                  @ offset = 0
    cmp     r1, #30
    blt     .Leu_piranha_off
    cmp     r1, #54
    sublt   r2, r1, #30
    blt     .Leu_piranha_off
    cmp     r1, #90
    movlt   r2, #24
    blt     .Leu_piranha_off
    sub     r2, r1, #90
    rsb     r2, r2, #24

.Leu_piranha_off:
    ldrsh   r0, [r7, #ENT_HOME_Y]
    sub     r0, r0, r2
    lsl     r1, r0, #8
    str     r1, [r7, #ENT_POS_Y]
    cmp     r2, #6
    ble     .Leu_next_ent
    mov     r1, r0                  @ e->pos_y >> 8
    add     r0, r11, #2             @ ex + 2
    mov     r2, #12
    mov     r3, #20
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ble     .Leu_piranha_hurt
    ldr     r0, [sp, #ARG_SCORE]
    str     r0, [sp, #0]
    ldr     r0, [sp, #ARG_LIVES]
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, r7
    mov     r2, #1
    mov     r3, #200
    bl      nes_ent_flip_kill
    b       .Leu_next_ent
.Leu_piranha_hurt:
    ldr     r0, [sp, #ARG_PLAYER_HURT]
    mov     r1, #1
    str     r1, [r0]
    b       .Leu_next_ent

@ --- ENT_HAMMER ---
.Leu_hammer:
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0024
    str     r0, [r7, #ENT_VEL_Y]
    ldr     r2, [r7, #ENT_POS_X]
    ldr     r3, [r7, #ENT_VEL_X]
    add     r2, r2, r3
    str     r2, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_POS_Y]
    add     r1, r1, r0
    str     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    cmp     r1, #240
    ble     .Leu_hammer_hit
    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent
.Leu_hammer_hit:
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    bne     .Leu_next_ent
    asr     r0, r2, #8
    mov     r2, #8
    mov     r3, #8
    bl      mario_aabb_hit
    cmp     r0, #0
    ldrne   r1, [sp, #ARG_PLAYER_HURT]
    movne   r2, #1
    strne   r2, [r1]
    b       .Leu_next_ent

@ --- ENT_BOWSER_FIRE ---
.Leu_bowser_fire:
    ldr     r0, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_VEL_X]
    add     r0, r0, r1
    str     r0, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_POS_Y]
    ldr     r2, [r7, #ENT_VEL_Y]
    add     r1, r1, r2
    str     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    cmp     r2, #0
    beq     .Leu_bf_hit
    ldrsh   r3, [r7, #ENT_HOME_Y]
    cmp     r1, r3
    moveq   r2, #0
    streq   r2, [r7, #ENT_VEL_Y]
.Leu_bf_hit:
    ldr     r2, [sp, #ARG_STAR_TIMER]
    ldr     r2, [r2]
    cmp     r2, #0
    bne     .Leu_next_ent
    asr     r0, r0, #8
    mov     r2, #16
    mov     r3, #8
    bl      mario_aabb_hit
    cmp     r0, #0
    ldrne   r1, [sp, #ARG_PLAYER_HURT]
    movne   r2, #1
    strne   r2, [r1]
    b       .Leu_next_ent

@ --- ENT_BULLET ---
.Leu_bullet:
    ldr     r0, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_VEL_X]
    add     r0, r0, r1
    str     r0, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8              @ ey
    str     r1, [sp, #LOC_SCRATCH0]
    asr     r0, r0, #8
    mov     r2, #14
    mov     r3, #14
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent

    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    bgt     .Leu_bullet_kill
    ldr     r1, [sp, #ARG_MARIO_VY]
    ldr     r1, [r1]
    cmp     r1, #0
    ble     .Leu_bullet_hurt
    add     r2, r10, #14            @ my + 14
    ldr     r3, [sp, #LOC_SCRATCH0] @ ey
    add     r3, r3, #8              @ ey + 8
    cmp     r2, r3
    bgt     .Leu_bullet_hurt
.Leu_bullet_kill:
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    ldr     r2, [r7, #ENT_VEL_X]
    cmp     r2, #0
    movgt   r2, #1
    movle   r2, #0
    mov     r0, r4
    mov     r1, r7
    mov     r3, #200
    bl      nes_ent_flip_kill
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ldreq   r1, [sp, #ARG_MARIO_VY]
    moveq   r2, #0x0280
    rsbeq   r2, r2, #0
    streq   r2, [r1]
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_STOMP
    strbne  r1, [r0]
    b       .Leu_next_ent
.Leu_bullet_hurt:
    ldr     r0, [sp, #ARG_PLAYER_HURT]
    mov     r1, #1
    str     r1, [r0]
    b       .Leu_next_ent

@ --- ENT_LAKITU ---
.Leu_lakitu:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]

    ldr     r12, =LVL_WIDTH_COLS
    ldr     r1, [r5, r12]
    sub     r1, r1, #24
    lsl     r1, r1, #4
    cmp     r9, r1
    movge   r2, #1
    movlt   r2, #0
    str     r2, [sp, #LOC_SCRATCH0] @ retreat

    cmp     r2, #0
    subne   r3, r6, #48             @ cam_x - 48
    bne     .Leu_lakitu_move
    lsr     r1, r0, #4
    and     r1, r1, #15
    ldr     r12, =nes_s_sin16
    ldrsb   r1, [r12, r1]
    add     r3, r9, #32
    add     r3, r3, r1, lsl #1      @ mx + 32 + s_sin16[...] * 2

.Leu_lakitu_move:
    ldr     r1, [r7, #ENT_POS_X]
    asr     r12, r1, #8
    cmp     r12, r3
    addlt   r1, r1, #0x0120
    subgt   r1, r1, #0x0120
    str     r1, [r7, #ENT_POS_X]

    cmp     r2, #0
    bne     .Leu_lakitu_hit
    mov     r1, #150
    bl      nes_udivmod
    cmp     r1, #60
    bne     .Leu_lakitu_hit

    ldr     r3, [r7, #ENT_POS_X]
    asr     r3, r3, #8              @ ex_cur
    ldr     r0, [r7, #ENT_POS_Y]
    asr     r0, r0, #8
    add     r0, r0, #8
    str     r0, [sp, #0]            @ wy
    mov     r0, #0x0040
    cmp     r9, r3
    rsblt   r0, r0, #0
    str     r0, [sp, #4]            @ vx
    mov     r0, #0x01C0
    rsb     r0, r0, #0
    str     r0, [sp, #8]            @ vy
    mov     r0, #1
    str     r0, [sp, #12]           @ spawned
    mov     r0, r4
    mov     r1, #ENT_SPINY_EGG
    mov     r2, #0
    bl      nes_ent_add_sub

.Leu_lakitu_hit:
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    str     r1, [sp, #LOC_SCRATCH0] @ ey
    ldr     r0, [r7, #ENT_POS_X]
    asr     r0, r0, #8
    mov     r2, #14
    mov     r3, #16
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent

    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    bgt     .Leu_lakitu_kill
    ldr     r1, [sp, #ARG_MARIO_VY]
    ldr     r1, [r1]
    cmp     r1, #0
    ble     .Leu_lakitu_hurt
    add     r2, r10, #14
    ldr     r3, [sp, #LOC_SCRATCH0]
    add     r3, r3, #10
    cmp     r2, r3
    bgt     .Leu_lakitu_hurt
.Leu_lakitu_kill:
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    mov     r0, r4
    mov     r1, r7
    mov     r2, #1
    mov     r3, #800
    bl      nes_ent_flip_kill
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ldreq   r1, [sp, #ARG_MARIO_VY]
    moveq   r2, #0x0280
    rsbeq   r2, r2, #0
    streq   r2, [r1]
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_STOMP
    strbne  r1, [r0]
    b       .Leu_next_ent
.Leu_lakitu_hurt:
    ldr     r0, [sp, #ARG_PLAYER_HURT]
    mov     r1, #1
    str     r1, [r0]
    b       .Leu_next_ent

@ --- ENT_CHEEP ---
.Leu_cheep:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]

    ldr     r1, [r7, #ENT_POS_X]
    ldr     r2, [r7, #ENT_VEL_X]
    add     r1, r1, r2
    str     r1, [r7, #ENT_POS_X]

    ldrb    r2, [r7, #ENT_SUBTYPE]
    cmp     r2, #0x14
    bne     .Leu_cheep_swim

    ldr     r2, [r7, #ENT_VEL_Y]
    add     r2, r2, #0x0018
    ldr     r3, [r7, #ENT_POS_Y]
    add     r3, r3, r2
    asr     r12, r3, #8
    cmp     r12, #236
    ble     .Leu_cheep_store
    mov     r3, #0xE400             @ 228 << 8
    mov     r2, #0x03C0
    rsb     r2, r2, #0
    mov     r12, #228
.Leu_cheep_store:
    str     r2, [r7, #ENT_VEL_Y]
    str     r3, [r7, #ENT_POS_Y]
    str     r12, [sp, #LOC_SCRATCH0] @ ey
    asr     r0, r1, #8
    mov     r1, r12
    mov     r2, #14
    mov     r3, #14
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent

    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    bgt     .Leu_cheep_leap_kill
    ldr     r1, [sp, #ARG_MARIO_VY]
    ldr     r1, [r1]
    cmp     r1, #0
    ble     .Leu_cheep_hurt
    add     r2, r10, #14
    ldr     r3, [sp, #LOC_SCRATCH0]
    add     r3, r3, #8
    cmp     r2, r3
    bgt     .Leu_cheep_hurt
.Leu_cheep_leap_kill:
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    mov     r0, r4
    mov     r1, r7
    mov     r2, #1
    mov     r3, #200
    bl      nes_ent_flip_kill
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ldreq   r1, [sp, #ARG_MARIO_VY]
    moveq   r2, #0x0280
    rsbeq   r2, r2, #0
    streq   r2, [r1]
    b       .Leu_next_ent

.Leu_cheep_swim:
    lsr     r0, r0, #3
    and     r0, r0, #15
    ldr     r12, =nes_s_sin16
    ldrsb   r0, [r12, r0]
    ldr     r2, [r7, #ENT_POS_Y]
    add     r2, r2, r0, lsl #2
    str     r2, [r7, #ENT_POS_Y]
    asr     r0, r1, #8
    asr     r1, r2, #8
    mov     r2, #14
    mov     r3, #14
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ble     .Leu_cheep_hurt
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    mov     r0, r4
    mov     r1, r7
    mov     r2, #1
    mov     r3, #200
    bl      nes_ent_flip_kill
    b       .Leu_next_ent

.Leu_cheep_hurt:
    ldr     r0, [sp, #ARG_PLAYER_HURT]
    mov     r1, #1
    str     r1, [r0]
    b       .Leu_next_ent

@ --- ENT_BLOOPER ---
.Leu_blooper:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]
    tst     r0, #31
    bne     .Leu_blooper_hit

    ldr     r1, [r7, #ENT_POS_X]
    mov     r2, #0x0800             @ 8 << 8
    cmp     r9, r11
    sublt   r1, r1, r2
    addge   r1, r1, r2
    str     r1, [r7, #ENT_POS_X]

    ldr     r1, [r7, #ENT_POS_Y]
    asr     r2, r1, #8
    cmp     r10, r2
    movlt   r3, #0x0A00             @ 10 << 8
    sublt   r1, r1, r3
    movge   r3, #0x0600             @ 6 << 8
    addge   r1, r1, r3
    asr     r2, r1, #8
    cmp     r2, #44
    movlt   r1, #0x2C00             @ 44 << 8
    str     r1, [r7, #ENT_POS_Y]

.Leu_blooper_hit:
    ldr     r0, [r7, #ENT_POS_X]
    asr     r0, r0, #8
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    mov     r2, #14
    mov     r3, #18
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ble     .Leu_blooper_hurt
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    mov     r0, r4
    mov     r1, r7
    mov     r2, #1
    mov     r3, #200
    bl      nes_ent_flip_kill
    b       .Leu_next_ent
.Leu_blooper_hurt:
    ldr     r0, [sp, #ARG_PLAYER_HURT]
    mov     r1, #1
    str     r1, [r0]
    b       .Leu_next_ent

@ --- ENT_BOWSER ---
.Leu_bowser:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]
    str     r0, [sp, #LOC_SCRATCH0] @ save timer

    mov     r1, #64
    bl      nes_udivmod
    cmp     r1, #0
    ldreq   r2, [r7, #ENT_VEL_X]
    rsbeq   r2, r2, #0
    streq   r2, [r7, #ENT_VEL_X]

    ldr     r0, [sp, #LOC_SCRATCH0]
    mov     r1, #120
    bl      nes_udivmod
    cmp     r1, #0
    bne     .Leu_bowser_phys
    ldr     r2, [r7, #ENT_POS_Y]
    asr     r2, r2, #8
    cmp     r2, #152
    movge   r3, #0x02C0
    rsbge   r3, r3, #0
    strge   r3, [r7, #ENT_VEL_Y]

.Leu_bowser_phys:
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0012
    ldr     r1, [r7, #ENT_POS_Y]
    add     r1, r1, r0
    asr     r2, r1, #8
    cmp     r2, #152
    movge   r1, #0x9800             @ 152 << 8
    movge   r0, #0
    str     r0, [r7, #ENT_VEL_Y]
    str     r1, [r7, #ENT_POS_Y]

    ldr     r0, [r7, #ENT_POS_X]
    ldr     r1, [r7, #ENT_VEL_X]
    add     r0, r0, r1
    ldrsh   r2, [r7, #ENT_HOME_X]
    sub     r3, r2, #48
    lsl     r3, r3, #8
    cmp     r0, r3
    movlt   r0, r3
    movlt   r1, #0x0030
    add     r3, r2, #48
    lsl     r3, r3, #8
    cmp     r0, r3
    movgt   r0, r3
    movgt   r1, #0x0030
    rsbgt   r1, r1, #0
    str     r0, [r7, #ENT_POS_X]
    str     r1, [r7, #ENT_VEL_X]

    ldr     r0, [sp, #LOC_SCRATCH0]
    mov     r1, #105
    bl      nes_udivmod
    cmp     r1, #40
    bne     .Leu_bowser_hammer

    cmp     r10, #144
    movlt   r0, #136
    movge   r0, #168
    str     r0, [sp, #LOC_SCRATCH1] @ target_y
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    mov     r2, #0x0080
    cmp     r0, r1
    rsblt   r2, r2, #0
    str     r2, [sp, #8]            @ vy
    add     r1, r1, #8
    str     r1, [sp, #0]            @ wy
    mov     r2, #0x0180
    rsb     r2, r2, #0
    str     r2, [sp, #4]            @ vx
    mov     r2, #1
    str     r2, [sp, #12]           @ spawned
    ldr     r3, [r7, #ENT_POS_X]
    asr     r3, r3, #8
    sub     r3, r3, #8              @ wx
    mov     r0, r4
    mov     r1, #ENT_BOWSER_FIRE
    mov     r2, #0
    bl      nes_ent_add_sub
    cmp     r0, #0
    ldrne   r1, [sp, #LOC_SCRATCH1]
    strhne  r1, [r0, #ENT_HOME_Y]
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_BOWSER_FLAME
    strbne  r1, [r0]

.Leu_bowser_hammer:
    ldr     r0, [sp, #LOC_SCRATCH0]
    mov     r1, #80
    bl      nes_udivmod
    cmp     r1, #10
    bne     .Leu_bowser_hit
    add     r12, r4, #2048
    ldrb    r0, [r12, #5]           @ mgr->bowser_world
    cmp     r0, #6
    blt     .Leu_bowser_hit
    ldr     r3, [r7, #ENT_POS_X]
    asr     r3, r3, #8
    ldr     r0, [r7, #ENT_POS_Y]
    asr     r0, r0, #8
    str     r0, [sp, #0]
    mov     r0, #0x0100
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    mov     r0, #0x0300
    rsb     r0, r0, #0
    str     r0, [sp, #8]
    mov     r0, #1
    str     r0, [sp, #12]
    mov     r0, r4
    mov     r1, #ENT_HAMMER
    mov     r2, #0
    bl      nes_ent_add_sub

.Leu_bowser_hit:
    ldr     r0, [r7, #ENT_POS_X]
    asr     r0, r0, #8
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    mov     r2, #28
    mov     r3, #28
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent
    ldr     r0, [sp, #ARG_STAR_TIMER]
    ldr     r0, [r0]
    cmp     r0, #0
    ldreq   r1, [sp, #ARG_PLAYER_HURT]
    moveq   r2, #1
    streq   r2, [r1]
    b       .Leu_next_ent
    .ltorg

@ --- ENT_FIREBALL ---
.Leu_fireball:
    ldr     r0, [r7, #ENT_VEL_Y]
    add     r0, r0, #0x0030
    str     r0, [r7, #ENT_VEL_Y]
    ldr     r1, [r7, #ENT_POS_X]
    ldr     r2, [r7, #ENT_VEL_X]
    add     r1, r1, r2
    str     r1, [r7, #ENT_POS_X]
    ldr     r2, [r7, #ENT_POS_Y]
    add     r2, r2, r0
    str     r2, [r7, #ENT_POS_Y]

    asr     r1, r1, #8              @ fx
    asr     r2, r2, #8              @ fy
    str     r1, [sp, #LOC_SCRATCH0] @ save fx
    str     r2, [sp, #LOC_SCRATCH1] @ save fy

    add     r1, r1, #4
    asr     r1, r1, #4              @ fcol = (fx + 4) >> 4
    sub     r2, r2, #24             @ fy + 8 - 32
    asr     r2, r2, #4              @ frow
    str     r2, [sp, #LOC_SCRATCH2] @ save frow
    mov     r0, r5
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Leu_fb_wall
    mov     r0, #0x0280
    rsb     r0, r0, #0
    str     r0, [r7, #ENT_VEL_Y]
    ldr     r2, [sp, #LOC_SCRATCH2]
    lsl     r2, r2, #4
    add     r2, r2, #24             @ (frow << 4) + 32 - 8
    lsl     r2, r2, #8
    str     r2, [r7, #ENT_POS_Y]

.Leu_fb_wall:
    ldr     r1, [sp, #LOC_SCRATCH0] @ fx
    ldr     r2, [sp, #LOC_SCRATCH1] @ fy
    cmp     r2, #240
    bgt     .Leu_fb_die
    ldr     r3, [r7, #ENT_VEL_X]
    cmp     r3, #0
    addgt   r1, r1, #8
    asr     r1, r1, #4
    sub     r2, r2, #28             @ fy + 4 - 32
    asr     r2, r2, #4
    mov     r0, r5
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Leu_fb_scan_init
.Leu_fb_die:
    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

.Leu_fb_scan_init:
    mov     r0, #0
    str     r0, [sp, #LOC_SCRATCH2] @ j = 0
    mov     r11, r4                 @ t = &mgr->list[0]
.Leu_fb_scan:
    ldrb    r0, [r11, #ENT_ACTIVE]
    cmp     r0, #0
    beq     .Leu_fb_scan_next
    ldrb    r0, [r11, #ENT_SPAWNED]
    cmp     r0, #0
    beq     .Leu_fb_scan_next
    ldrb    r0, [r11, #ENT_FLIPPED]
    cmp     r0, #0
    bne     .Leu_fb_scan_next

    ldrb    r0, [r11, #ENT_TYPE]
    bl      is_enemy_collidable
    cmp     r0, #0
    bne     .Leu_fb_chk_hit
    ldrb    r0, [r11, #ENT_TYPE]
    cmp     r0, #ENT_HAMMER_BRO
    cmpne   r0, #ENT_PIRANHA
    cmpne   r0, #ENT_BOWSER
    cmpne   r0, #ENT_SHELL
    cmpne   r0, #ENT_CHEEP
    cmpne   r0, #ENT_BLOOPER
    cmpne   r0, #ENT_LAKITU
    bne     .Leu_fb_scan_next

.Leu_fb_chk_hit:
    ldrb    r0, [r11, #ENT_TYPE]
    cmp     r0, #ENT_BOWSER
    moveq   r12, #28
    movne   r12, #16                @ tw = th = 28 or 16
    str     r12, [sp, #LOC_SCRATCH3]
    add     r0, r12, #8
    str     r0, [sp, #0]            @ max_dx = 8 + tw
    str     r0, [sp, #4]            @ max_dy = 8 + th

    ldr     r0, [sp, #LOC_SCRATCH0] @ fx
    lsl     r0, r0, #1
    add     r0, r0, #8              @ ax = fx * 2 + 8
    ldr     r1, [sp, #LOC_SCRATCH1] @ fy
    lsl     r1, r1, #1
    add     r1, r1, #8              @ ay = fy * 2 + 8
    ldr     r2, [r11, #ENT_POS_X]
    asr     r2, r2, #8
    lsl     r2, r2, #1
    add     r2, r2, r12             @ bx = tx * 2 + tw
    ldr     r3, [r11, #ENT_POS_Y]
    asr     r3, r3, #8
    lsl     r3, r3, #1
    add     r3, r3, r12             @ by = ty * 2 + th
    bl      nes_asm_aabb_overlap
    cmp     r0, #0
    beq     .Leu_fb_scan_next

    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    ldrb    r0, [r11, #ENT_TYPE]
    cmp     r0, #ENT_BUZZY
    beq     .Leu_fb_fireproof
    cmp     r0, #ENT_SHELL
    bne     .Leu_fb_chk_bowser
    ldrb    r1, [r11, #ENT_SUBTYPE]
    cmp     r1, #2
    bne     .Leu_fb_other
.Leu_fb_fireproof:
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_BUMP_KILL
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_fb_chk_bowser:
    cmp     r0, #ENT_BOWSER
    bne     .Leu_fb_other
    ldrb    r0, [r11, #ENT_HP]
    sub     r0, r0, #1
    and     r0, r0, #0xFF
    strb    r0, [r11, #ENT_HP]
    cmp     r0, #0
    bne     .Leu_fb_bowser_hp_left
    add     r12, r4, #2048
    ldrb    r1, [r12, #5]           @ mgr->bowser_world
    cmp     r1, #1
    blt     .Leu_fb_bowser_kill
    cmp     r1, #7
    bgt     .Leu_fb_bowser_kill
    sub     r1, r1, #1
    ldr     r12, =s_fake_types
    ldrb    r0, [r12, r1]
    strb    r0, [r11, #ENT_TYPE]
    cmp     r0, #ENT_BUZZY
    moveq   r2, #2
    movne   r2, #0
    strb    r2, [r11, #ENT_SUBTYPE]
.Leu_fb_bowser_kill:
    ldr     r0, [sp, #ARG_SCORE]
    str     r0, [sp, #0]
    ldr     r0, [sp, #ARG_LIVES]
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, r11
    mov     r2, #1
    ldr     r3, =5000
    bl      nes_ent_flip_kill
    b       .Leu_next_ent

.Leu_fb_bowser_hp_left:
    ldr     r0, [sp, #ARG_SCORE]
    ldr     r1, [r0]
    add     r1, r1, #100
    str     r1, [r0]
    b       .Leu_next_ent

.Leu_fb_other:
    ldr     r0, [sp, #ARG_SCORE]
    str     r0, [sp, #0]
    ldr     r0, [sp, #ARG_LIVES]
    str     r0, [sp, #4]
    ldr     r2, [r7, #ENT_VEL_X]
    cmp     r2, #0
    movgt   r2, #1
    movle   r2, #0
    mov     r0, r4
    mov     r1, r11
    mov     r3, #200
    bl      nes_ent_flip_kill
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_KICK
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_fb_scan_next:
    add     r11, r11, #ENT_SIZEOF
    ldr     r0, [sp, #LOC_SCRATCH2]
    add     r0, r0, #1
    str     r0, [sp, #LOC_SCRATCH2]
    cmp     r0, #NES_MAX_ENEMIES
    blt     .Leu_fb_scan
    b       .Leu_next_ent
    .ltorg

@ --- Walking enemies, Paratroopa, Spiny Egg & Power-Ups ---
.Leu_walking_chk:
    bl      is_walking_type
    cmp     r0, #0
    bne     .Leu_walk_enter
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_FIREFLOWER
    bne     .Leu_next_ent

.Leu_walk_enter:
    ldrh    r0, [r7, #ENT_TIMER]
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r7, #ENT_TIMER]

    ldrb    r1, [r7, #ENT_TYPE]
    ldrb    r2, [r7, #ENT_SUBTYPE]
    cmp     r1, #ENT_PARATROOPA
    bne     .Leu_walk_not_sine
    cmp     r2, #0x0F
    bne     .Leu_walk_chk_para10
    lsr     r0, r0, #3
    and     r0, r0, #15
    ldr     r12, =nes_s_sin16
    ldrsb   r0, [r12, r0]
    ldrsh   r1, [r7, #ENT_HOME_Y]
    add     r1, r1, r0, lsl #1
    lsl     r1, r1, #8
    str     r1, [r7, #ENT_POS_Y]
    b       .Leu_walk_shell_wake

.Leu_walk_chk_para10:
    cmp     r2, #0x10
    bne     .Leu_walk_phys
    lsr     r0, r0, #3
    and     r0, r0, #15
    ldr     r12, =nes_s_sin16
    ldrsb   r0, [r12, r0]
    add     r0, r0, r0, lsl #1      @ * 3
    ldrsh   r1, [r7, #ENT_HOME_X]
    add     r1, r1, r0
    lsl     r1, r1, #8
    str     r1, [r7, #ENT_POS_X]
    b       .Leu_walk_shell_wake

.Leu_walk_not_sine:
    cmp     r1, #ENT_FIREFLOWER
    beq     .Leu_walk_shell_wake

.Leu_walk_phys:
    ldr     r0, [r7, #ENT_VEL_Y]
    cmp     r1, #ENT_PARATROOPA
    addeq   r0, r0, #0x0024
    addne   r0, r0, #0x0038
    cmp     r0, #0x0400
    movgt   r0, #0x0400
    str     r0, [r7, #ENT_VEL_Y]

    ldr     r0, [r7, #ENT_POS_X]
    ldr     r2, [r7, #ENT_VEL_X]
    add     r0, r0, r2              @ nx
    str     r0, [sp, #LOC_SCRATCH0] @ save nx
    asr     r1, r0, #8
    cmp     r2, #0
    addgt   r1, r1, #14
    addle   r1, r1, #2
    asr     r1, r1, #4              @ probe_x >> 4
    str     r1, [sp, #LOC_SCRATCH1] @ save probe_col

    ldr     r2, [r7, #ENT_POS_Y]
    asr     r2, r2, #8
    sub     r2, r2, #24             @ + 8 - 32
    asr     r2, r2, #4              @ row_mid
    mov     r0, r5
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Leu_walk_chk_ledge
    ldr     r2, [r7, #ENT_VEL_X]
    rsb     r2, r2, #0
    str     r2, [r7, #ENT_VEL_X]
    b       .Leu_walk_vert

.Leu_walk_chk_ledge:
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_KOOPA_RED
    bne     .Leu_walk_apply_nx
    ldr     r1, [sp, #LOC_SCRATCH1] @ probe_col
    ldr     r2, [r7, #ENT_POS_Y]
    asr     r2, r2, #8
    sub     r2, r2, #14             @ + 18 - 32
    asr     r2, r2, #4              @ foot_row
    mov     r0, r5
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Leu_walk_apply_nx
    ldr     r2, [r7, #ENT_VEL_X]
    rsb     r2, r2, #0
    str     r2, [r7, #ENT_VEL_X]
    b       .Leu_walk_vert

.Leu_walk_apply_nx:
    ldr     r0, [sp, #LOC_SCRATCH0]
    str     r0, [r7, #ENT_POS_X]

.Leu_walk_vert:
    ldr     r0, [r7, #ENT_POS_Y]
    ldr     r1, [r7, #ENT_VEL_Y]
    add     r0, r0, r1
    str     r0, [r7, #ENT_POS_Y]
    asr     r0, r0, #8
    str     r0, [sp, #LOC_SCRATCH0] @ py

    ldr     r1, [r7, #ENT_POS_X]
    asr     r1, r1, #8
    add     r2, r1, #2
    asr     r2, r2, #4
    str     r2, [sp, #LOC_SCRATCH1] @ col_l
    add     r3, r1, #13
    asr     r3, r3, #4
    str     r3, [sp, #LOC_SCRATCH2] @ col_r
    sub     r12, r0, #16            @ py + 16 - 32
    asr     r12, r12, #4
    str     r12, [sp, #LOC_SCRATCH3] @ row_b

    ldr     r1, [r7, #ENT_VEL_Y]
    cmp     r1, #0
    blt     .Leu_walk_chk_ceil

    mov     r0, r5
    mov     r1, r2                  @ col_l
    mov     r2, r12                 @ row_b
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Leu_walk_land
    mov     r0, r5
    ldr     r1, [sp, #LOC_SCRATCH2] @ col_r
    ldr     r2, [sp, #LOC_SCRATCH3] @ row_b
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Leu_walk_chk_ceil

.Leu_walk_land:
    ldr     r0, [sp, #LOC_SCRATCH3] @ row_b
    lsl     r0, r0, #4
    add     r0, r0, #16             @ (row_b << 4) + 32 - 16
    lsl     r0, r0, #8
    str     r0, [r7, #ENT_POS_Y]

    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_STAR
    cmpne   r0, #ENT_PARATROOPA
    bne     .Leu_walk_chk_egg
    mov     r1, #0x0340
    rsb     r1, r1, #0
    str     r1, [r7, #ENT_VEL_Y]
    b       .Leu_walk_chk_ceil

.Leu_walk_chk_egg:
    cmp     r0, #ENT_SPINY_EGG
    bne     .Leu_walk_land_zero
    mov     r0, #ENT_SPINY
    strb    r0, [r7, #ENT_TYPE]
    mov     r1, #0
    str     r1, [r7, #ENT_VEL_Y]
    ldr     r2, [r7, #ENT_POS_X]
    asr     r2, r2, #8
    mov     r1, #0x0080
    cmp     r9, r2
    rsblt   r1, r1, #0
    str     r1, [r7, #ENT_VEL_X]
    b       .Leu_walk_chk_ceil

.Leu_walk_land_zero:
    mov     r1, #0
    str     r1, [r7, #ENT_VEL_Y]

.Leu_walk_chk_ceil:
    ldr     r0, [r7, #ENT_VEL_Y]
    cmp     r0, #0
    bge     .Leu_walk_chk_pit
    ldr     r2, [sp, #LOC_SCRATCH0] @ py
    sub     r2, r2, #32
    asr     r2, r2, #4              @ row_t
    str     r2, [sp, #LOC_SCRATCH3]
    mov     r0, r5
    ldr     r1, [sp, #LOC_SCRATCH1] @ col_l
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Leu_walk_ceil_zero
    mov     r0, r5
    ldr     r1, [sp, #LOC_SCRATCH2] @ col_r
    ldr     r2, [sp, #LOC_SCRATCH3] @ row_t
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Leu_walk_chk_pit
.Leu_walk_ceil_zero:
    mov     r0, #0
    str     r0, [r7, #ENT_VEL_Y]

.Leu_walk_chk_pit:
    ldr     r0, [r7, #ENT_POS_Y]
    asr     r0, r0, #8
    cmp     r0, #248
    ble     .Leu_walk_shell_wake
    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

@ --- Shell wake-up after 240 stationary frames ---
.Leu_walk_shell_wake:
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_SHELL
    bne     .Leu_walk_enemy_col
    ldr     r1, [r7, #ENT_VEL_X]
    cmp     r1, #0
    bne     .Leu_walk_enemy_col
    ldrh    r2, [r7, #ENT_TIMER]
    cmp     r2, #240
    blt     .Leu_walk_enemy_col
    ldrb    r3, [r7, #ENT_SUBTYPE]
    cmp     r3, #1
    moveq   r0, #ENT_KOOPA_RED
    beq     .Leu_walk_wake_set
    cmp     r3, #2
    moveq   r0, #ENT_BUZZY
    movne   r0, #ENT_KOOPA
.Leu_walk_wake_set:
    strb    r0, [r7, #ENT_TYPE]
    mov     r1, #0x0080
    rsb     r1, r1, #0
    str     r1, [r7, #ENT_VEL_X]
    mov     r2, #0
    strh    r2, [r7, #ENT_TIMER]

@ --- Enemy-vs-enemy turnaround ---
.Leu_walk_enemy_col:
    ldrb    r0, [r7, #ENT_TYPE]
    bl      is_enemy_collidable
    cmp     r0, #0
    beq     .Leu_walk_shell_kill

    ldr     r0, [r7, #ENT_POS_X]
    asr     r0, r0, #8
    lsl     r0, r0, #1
    add     r0, r0, #14
    str     r0, [sp, #LOC_SCRATCH0] @ ex0 * 2 + 14
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    lsl     r1, r1, #1
    add     r1, r1, #16
    str     r1, [sp, #LOC_SCRATCH1] @ ey0 * 2 + 16

    add     r0, r8, #1              @ j = i + 1
    str     r0, [sp, #LOC_SCRATCH2]
    add     r11, r7, #ENT_SIZEOF    @ o = &mgr->list[i + 1]
.Leu_eve_loop:
    ldr     r0, [sp, #LOC_SCRATCH2]
    cmp     r0, #NES_MAX_ENEMIES
    bge     .Leu_walk_shell_kill

    ldrb    r0, [r11, #ENT_ACTIVE]
    cmp     r0, #0
    beq     .Leu_eve_next
    ldrb    r0, [r11, #ENT_SPAWNED]
    cmp     r0, #0
    beq     .Leu_eve_next
    ldrb    r0, [r11, #ENT_FLIPPED]
    cmp     r0, #0
    bne     .Leu_eve_next
    ldrb    r0, [r11, #ENT_TYPE]
    bl      is_enemy_collidable
    cmp     r0, #0
    beq     .Leu_eve_next

    mov     r0, #28                 @ 14 + 14
    str     r0, [sp, #0]
    mov     r0, #32                 @ 16 + 16
    str     r0, [sp, #4]
    ldr     r0, [sp, #LOC_SCRATCH0]
    ldr     r1, [sp, #LOC_SCRATCH1]
    ldr     r2, [r11, #ENT_POS_X]
    asr     r2, r2, #8
    lsl     r2, r2, #1
    add     r2, r2, #14
    ldr     r3, [r11, #ENT_POS_Y]
    asr     r3, r3, #8
    lsl     r3, r3, #1
    add     r3, r3, #16
    bl      nes_asm_aabb_overlap
    cmp     r0, #0
    beq     .Leu_eve_next

    ldr     r0, [r7, #ENT_VEL_X]
    rsb     r0, r0, #0
    str     r0, [r7, #ENT_VEL_X]
    ldr     r0, [r11, #ENT_VEL_X]
    rsb     r0, r0, #0
    str     r0, [r11, #ENT_VEL_X]

.Leu_eve_next:
    add     r11, r11, #ENT_SIZEOF
    ldr     r0, [sp, #LOC_SCRATCH2]
    add     r0, r0, #1
    str     r0, [sp, #LOC_SCRATCH2]
    b       .Leu_eve_loop

@ --- Moving shell flip-kills ---
.Leu_walk_shell_kill:
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_SHELL
    bne     .Leu_walk_hbro
    ldr     r0, [r7, #ENT_VEL_X]
    cmp     r0, #0
    beq     .Leu_walk_hbro

    ldr     r0, [r7, #ENT_POS_X]
    asr     r0, r0, #8
    lsl     r0, r0, #1
    add     r0, r0, #14
    str     r0, [sp, #LOC_SCRATCH0] @ sx * 2 + 14
    ldr     r1, [r7, #ENT_POS_Y]
    asr     r1, r1, #8
    lsl     r1, r1, #1
    add     r1, r1, #16
    str     r1, [sp, #LOC_SCRATCH1] @ sy * 2 + 16

    mov     r0, #0
    str     r0, [sp, #LOC_SCRATCH2] @ j = 0
    mov     r11, r4                 @ t = &mgr->list[0]
.Leu_sk_loop:
    ldr     r0, [sp, #LOC_SCRATCH2]
    cmp     r0, r8
    beq     .Leu_sk_next
    ldrb    r0, [r11, #ENT_ACTIVE]
    cmp     r0, #0
    beq     .Leu_sk_next
    ldrb    r0, [r11, #ENT_SPAWNED]
    cmp     r0, #0
    beq     .Leu_sk_next
    ldrb    r0, [r11, #ENT_FLIPPED]
    cmp     r0, #0
    bne     .Leu_sk_next

    ldrb    r0, [r11, #ENT_TYPE]
    bl      is_enemy_collidable
    cmp     r0, #0
    bne     .Leu_sk_aabb
    ldrb    r0, [r11, #ENT_TYPE]
    cmp     r0, #ENT_HAMMER_BRO
    cmpne   r0, #ENT_SHELL
    cmpne   r0, #ENT_PIRANHA
    bne     .Leu_sk_next

.Leu_sk_aabb:
    mov     r0, #28
    str     r0, [sp, #0]
    mov     r0, #32
    str     r0, [sp, #4]
    ldr     r0, [sp, #LOC_SCRATCH0]
    ldr     r1, [sp, #LOC_SCRATCH1]
    ldr     r2, [r11, #ENT_POS_X]
    asr     r2, r2, #8
    lsl     r2, r2, #1
    add     r2, r2, #14
    ldr     r3, [r11, #ENT_POS_Y]
    asr     r3, r3, #8
    lsl     r3, r3, #1
    add     r3, r3, #16
    bl      nes_asm_aabb_overlap
    cmp     r0, #0
    beq     .Leu_sk_next

    add     r12, r4, #2048
    ldrb    r0, [r12, #0]           @ mgr->stomp_chain
    cmp     r0, #10
    addlo   r1, r0, #1
    strblo  r1, [r12, #0]
    movhs   r0, #10
    ldr     r12, =s_combo_pts
    lsl     r0, r0, #1
    ldrh    r3, [r12, r0]           @ pts

    ldr     r0, [sp, #ARG_SCORE]
    str     r0, [sp, #0]
    ldr     r0, [sp, #ARG_LIVES]
    str     r0, [sp, #4]
    ldr     r2, [r7, #ENT_VEL_X]
    cmp     r2, #0
    movgt   r2, #1
    movle   r2, #0
    mov     r0, r4
    mov     r1, r11
    bl      nes_ent_flip_kill

    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_KICK
    strbne  r1, [r0]

.Leu_sk_next:
    add     r11, r11, #ENT_SIZEOF
    ldr     r0, [sp, #LOC_SCRATCH2]
    add     r0, r0, #1
    str     r0, [sp, #LOC_SCRATCH2]
    cmp     r0, #NES_MAX_ENEMIES
    blt     .Leu_sk_loop

@ --- Hammer Bro hop & throw ---
.Leu_walk_hbro:
    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_HAMMER_BRO
    bne     .Leu_walk_player_hit

    ldrh    r0, [r7, #ENT_TIMER]
    mov     r1, #96
    bl      nes_udivmod
    cmp     r1, #48
    bne     .Leu_walk_hbro_hop

    ldr     r3, [r7, #ENT_POS_X]
    asr     r3, r3, #8              @ wx
    ldr     r0, [r7, #ENT_POS_Y]
    asr     r0, r0, #8
    sub     r0, r0, #8
    str     r0, [sp, #0]            @ wy
    mov     r0, #0x0120
    cmp     r9, r3
    rsblt   r0, r0, #0
    str     r0, [sp, #4]            @ vx
    mov     r0, #0x0320
    rsb     r0, r0, #0
    str     r0, [sp, #8]            @ vy
    mov     r0, #1
    str     r0, [sp, #12]           @ spawned
    mov     r0, r4
    mov     r1, #ENT_HAMMER
    mov     r2, #0
    bl      nes_ent_add_sub

.Leu_walk_hbro_hop:
    ldrh    r0, [r7, #ENT_TIMER]
    mov     r1, #160
    bl      nes_udivmod
    cmp     r1, #0
    bne     .Leu_walk_player_hit
    ldr     r0, [r7, #ENT_VEL_Y]
    cmp     r0, #0
    moveq   r0, #0x0320
    rsbeq   r0, r0, #0
    streq   r0, [r7, #ENT_VEL_Y]

@ --- Player AABB interaction ---
.Leu_walk_player_hit:
    ldr     r11, [r7, #ENT_POS_X]
    asr     r11, r11, #8            @ ex
    ldr     r2, [r7, #ENT_POS_Y]
    asr     r2, r2, #8              @ ey
    str     r2, [sp, #LOC_SCRATCH0] @ save ey
    add     r0, r11, #1
    add     r1, r2, #1
    mov     r2, #14
    mov     r3, #15
    bl      mario_aabb_hit
    cmp     r0, #0
    beq     .Leu_next_ent

    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_1UP
    bne     .Leu_wp_chk_mush
    mov     r1, #0
    strb    r1, [r7, #ENT_ACTIVE]
    ldr     r1, [sp, #ARG_LIVES]
    cmp     r1, #0
    ldrne   r2, [r1]
    addne   r2, r2, #1
    strne   r2, [r1]
    mov     r0, r4
    mov     r1, r11
    ldr     r2, [sp, #LOC_SCRATCH0]
    mov     r3, #1
    bl      nes_entities_spawn_popup
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_1UP_GET
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_wp_chk_mush:
    cmp     r0, #ENT_MUSHROOM
    cmpne   r0, #ENT_FIREFLOWER
    bne     .Leu_wp_chk_star
    mov     r1, #0
    strb    r1, [r7, #ENT_ACTIVE]
    ldr     r1, [sp, #ARG_IS_BIG]
    ldr     r2, [r1]
    cmp     r2, #1
    movlt   r2, #1
    strlt   r2, [r1]
    blt     .Leu_wp_mush_pts
    cmp     r0, #ENT_FIREFLOWER
    moveq   r2, #2
    streq   r2, [r1]
.Leu_wp_mush_pts:
    ldr     r3, =1000
    ldr     r1, [sp, #ARG_SCORE]
    ldr     r2, [r1]
    add     r2, r2, r3
    str     r2, [r1]
    mov     r0, r4
    mov     r1, r11
    ldr     r2, [sp, #LOC_SCRATCH0]
    bl      nes_entities_spawn_popup
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_POWERUP_GET
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_wp_chk_star:
    cmp     r0, #ENT_STAR
    bne     .Leu_wp_chk_starpower
    mov     r1, #0
    strb    r1, [r7, #ENT_ACTIVE]
    ldr     r1, [sp, #ARG_STAR_TIMER]
    ldr     r2, =600
    str     r2, [r1]
    ldr     r3, =1000
    ldr     r1, [sp, #ARG_SCORE]
    ldr     r2, [r1]
    add     r2, r2, r3
    str     r2, [r1]
    mov     r0, r4
    mov     r1, r11
    ldr     r2, [sp, #LOC_SCRATCH0]
    bl      nes_entities_spawn_popup
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_POWERUP_GET
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_wp_chk_starpower:
    ldr     r1, [sp, #ARG_STAR_TIMER]
    ldr     r1, [r1]
    cmp     r1, #0
    ble     .Leu_wp_chk_spiny
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    cmp     r9, r11
    movlt   r2, #1
    movge   r2, #0
    mov     r0, r4
    mov     r1, r7
    mov     r3, #200
    bl      nes_ent_flip_kill
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_KICK
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_wp_chk_spiny:
    cmp     r0, #ENT_SPINY
    cmpne   r0, #ENT_SPINY_EGG
    beq     .Leu_wp_hurt

    cmp     r0, #ENT_SHELL
    bne     .Leu_wp_stomp_enemy

    ldr     r1, [r7, #ENT_VEL_X]
    cmp     r1, #0
    bne     .Leu_wp_shell_moving
    mov     r1, #0x0300
    cmp     r9, r11
    rsbge   r1, r1, #0
    str     r1, [r7, #ENT_VEL_X]
    mov     r1, #10
    strb    r1, [r7, #ENT_SQUISHED]
    mov     r1, #0
    strh    r1, [r7, #ENT_TIMER]
    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    mov     r0, r4
    mov     r1, r11
    ldr     r2, [sp, #LOC_SCRATCH0]
    mov     r3, #2
    bl      nes_ent_award_combo
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_KICK
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_wp_shell_moving:
    ldrb    r1, [r7, #ENT_SQUISHED]
    cmp     r1, #0
    bne     .Leu_next_ent
    ldr     r1, [sp, #ARG_MARIO_VY]
    ldr     r2, [r1]
    cmp     r2, #0
    ble     .Leu_wp_hurt
    add     r2, r10, #14
    ldr     r3, [sp, #LOC_SCRATCH0]
    add     r3, r3, #10
    cmp     r2, r3
    bgt     .Leu_wp_hurt
    mov     r2, #0
    str     r2, [r7, #ENT_VEL_X]
    strh    r2, [r7, #ENT_TIMER]
    mov     r2, #0x0240
    rsb     r2, r2, #0
    str     r2, [r1]
    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_STOMP
    strbne  r1, [r0]
    b       .Leu_next_ent

.Leu_wp_stomp_enemy:
    ldr     r1, [sp, #ARG_MARIO_VY]
    ldr     r2, [r1]
    cmp     r2, #0
    ble     .Leu_wp_hurt
    add     r2, r10, #14
    ldr     r3, [sp, #LOC_SCRATCH0]
    add     r3, r3, #10
    cmp     r2, r3
    bgt     .Leu_wp_hurt

    mov     r2, #0x0280
    rsb     r2, r2, #0
    str     r2, [r1]
    ldr     r1, [sp, #ARG_ON_GROUND]
    mov     r2, #0
    str     r2, [r1]

    add     r12, r4, #2048
    ldrb    r3, [r12, #0]           @ mgr->stomp_chain
    cmp     r3, #10
    addlo   r1, r3, #1
    strblo  r1, [r12, #0]
    movhs   r3, #10

    ldr     r1, [sp, #ARG_SCORE]
    str     r1, [sp, #0]
    ldr     r1, [sp, #ARG_LIVES]
    str     r1, [sp, #4]
    mov     r0, r4
    mov     r1, r11
    ldr     r2, [sp, #LOC_SCRATCH0]
    bl      nes_ent_award_combo

    ldr     r0, [sp, #ARG_SFX_EVENT]
    cmp     r0, #0
    movne   r1, #NES_SFX_STOMP
    strbne  r1, [r0]

    ldrb    r0, [r7, #ENT_TYPE]
    cmp     r0, #ENT_GOOMBA
    bne     .Leu_wp_chk_para
    mov     r1, #24
    strb    r1, [r7, #ENT_SQUISHED]
    mov     r1, #0
    str     r1, [r7, #ENT_VEL_X]
    b       .Leu_next_ent

.Leu_wp_chk_para:
    cmp     r0, #ENT_PARATROOPA
    bne     .Leu_wp_chk_koopa
    ldrb    r1, [r7, #ENT_SUBTYPE]
    cmp     r1, #0x0F
    moveq   r0, #ENT_KOOPA_RED
    moveq   r1, #1
    movne   r0, #ENT_KOOPA
    movne   r1, #0
    strb    r0, [r7, #ENT_TYPE]
    strb    r1, [r7, #ENT_SUBTYPE]
    mov     r2, #0x0080
    rsb     r2, r2, #0
    str     r2, [r7, #ENT_VEL_X]
    b       .Leu_next_ent

.Leu_wp_chk_koopa:
    cmp     r0, #ENT_KOOPA
    cmpne   r0, #ENT_KOOPA_RED
    cmpne   r0, #ENT_BUZZY
    bne     .Leu_wp_stomp_die
    cmp     r0, #ENT_BUZZY
    moveq   r1, #2
    beq     .Leu_wp_make_shell
    cmp     r0, #ENT_KOOPA_RED
    moveq   r1, #1
    movne   r1, #0
.Leu_wp_make_shell:
    strb    r1, [r7, #ENT_SUBTYPE]
    mov     r0, #ENT_SHELL
    strb    r0, [r7, #ENT_TYPE]
    mov     r2, #0
    str     r2, [r7, #ENT_VEL_X]
    strh    r2, [r7, #ENT_TIMER]
    b       .Leu_next_ent

.Leu_wp_stomp_die:
    mov     r0, #0
    strb    r0, [r7, #ENT_ACTIVE]
    b       .Leu_next_ent

.Leu_wp_hurt:
    ldr     r0, [sp, #ARG_PLAYER_HURT]
    mov     r1, #1
    str     r1, [r0]

.Leu_next_ent:
    add     r7, r7, #ENT_SIZEOF
    add     r8, r8, #1
    cmp     r8, #NES_MAX_ENEMIES
    blt     .Leu_ent_loop

    add     sp, sp, #FRAME_SIZE
    pop     {r4-r11, pc}


/* ----------------------------------------------------------------------------
 * Read-only lookup tables
 * -------------------------------------------------------------------------- */
    .section .rodata
    .align 2
    .global nes_s_sin16
    .type   nes_s_sin16, %object
nes_s_sin16:
    .byte   0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
    .size   nes_s_sin16, 16

    .align 2
s_combo_pts:
    .hword  100, 200, 400, 500, 800, 1000, 2000, 4000, 5000, 8000, 1

s_fake_types:
    .byte   ENT_GOOMBA, ENT_KOOPA, ENT_BUZZY, ENT_SPINY
    .byte   ENT_LAKITU, ENT_BLOOPER, ENT_HAMMER_BRO
