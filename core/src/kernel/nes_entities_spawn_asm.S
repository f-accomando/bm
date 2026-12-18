/*
 * nes_entities_spawn_asm.S - Pure ARM32 (ARMv6) SMB1 Entity Init, Spawning,
 *                            Cannons & Block-Bump Logic
 *
 * 1:1 port of core/src/kernel/nes_entities.c:13-331.
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ----------------------------------------------------------------------------
 * nes_entity_t *nes_ent_add_sub(
 *     nes_entity_mgr_t *mgr, uint8_t type, uint8_t subtype,
 *     int wx, int wy, int32_t vx, int32_t vy, uint8_t spawned);
 *   r0 = mgr, r1 = type, r2 = subtype, r3 = wx
 *   [sp, #0] = wy, [sp, #4] = vx, [sp, #8] = vy, [sp, #12] = spawned
 * -------------------------------------------------------------------------- */
    .global nes_ent_add_sub
    .type   nes_ent_add_sub, %function
nes_ent_add_sub:
    push    {r4, r5}
    mov     r4, #NES_MAX_ENEMIES
.Laes_scan:
    ldrb    r5, [r0, #ENT_ACTIVE]
    cmp     r5, #0
    beq     .Laes_found
    add     r0, r0, #ENT_SIZEOF
    subs    r4, r4, #1
    bne     .Laes_scan
    mov     r0, #0
    pop     {r4, r5}
    bx      lr

.Laes_found:
    and     r1, r1, #0xFF
    and     r2, r2, #0xFF
    ldrb    r5, [sp, #20]           @ spawned
    orr     r4, r1, r2, lsl #8
    orr     r4, r4, #0x00010000     @ active = 1
    orr     r4, r4, r5, lsl #24
    str     r4, [r0, #0]

    cmp     r1, #ENT_BOWSER
    moveq   r4, #0x05000000         @ squished=0, emerge=0, flipped=0, hp=5
    movne   r4, #0x01000000         @ squished=0, emerge=0, flipped=0, hp=1
    str     r4, [r0, #4]

    uxth    r4, r3
    lsl     r4, r4, #16             @ timer=0, home_x=(int16_t)wx
    str     r4, [r0, #8]

    ldr     r5, [sp, #8]            @ wy
    uxth    r4, r5                  @ home_y=(int16_t)wy, pad=0
    str     r4, [r0, #12]

    lsl     r3, r3, #8
    str     r3, [r0, #ENT_POS_X]
    lsl     r5, r5, #8
    str     r5, [r0, #ENT_POS_Y]

    ldr     r4, [sp, #12]           @ vx
    str     r4, [r0, #ENT_VEL_X]

    cmp     r1, #ENT_COIN_POP
    moveq   r4, #0x0380
    rsbeq   r4, r4, #0
    ldrne   r4, [sp, #16]           @ vy
    str     r4, [r0, #ENT_VEL_Y]

    pop     {r4, r5}
    bx      lr


/* ----------------------------------------------------------------------------
 * void nes_ent_award_combo(
 *     nes_entity_mgr_t *mgr, int wx, int wy,
 *     uint8_t idx, uint32_t *score, int *lives);
 *   r0 = mgr, r1 = wx, r2 = wy, r3 = idx
 *   [sp, #0] = score, [sp, #4] = lives
 * -------------------------------------------------------------------------- */
    .global nes_ent_award_combo
    .type   nes_ent_award_combo, %function
nes_ent_award_combo:
    push    {r4, lr}
    and     r3, r3, #0xFF
    cmp     r3, #10
    movhi   r3, #10
    ldr     r12, =s_combo_pts
    lsl     r3, r3, #1
    ldrh    r3, [r12, r3]
    cmp     r3, #1
    bne     .Lac_score

    ldr     r4, [sp, #12]           @ lives
    cmp     r4, #0
    ldrne   r12, [r4]
    addne   r12, r12, #1
    strne   r12, [r4]
    bl      nes_entities_spawn_popup
    pop     {r4, pc}

.Lac_score:
    ldr     r4, [sp, #8]            @ score
    ldr     r12, [r4]
    add     r12, r12, r3
    str     r12, [r4]
    bl      nes_entities_spawn_popup
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_ent_flip_kill(
 *     nes_entity_mgr_t *mgr, nes_entity_t *e,
 *     int dir_right, uint16_t pts, uint32_t *score, int *lives);
 *   r0 = mgr, r1 = e, r2 = dir_right, r3 = pts
 *   [sp, #0] = score, [sp, #4] = lives
 * -------------------------------------------------------------------------- */
    .global nes_ent_flip_kill
    .type   nes_ent_flip_kill, %function
nes_ent_flip_kill:
    push    {r4, lr}
    mov     r12, #1
    strb    r12, [r1, #ENT_FLIPPED]
    mov     r12, #0
    strb    r12, [r1, #ENT_SQUISHED]

    mov     r12, #0x0300
    rsb     r12, r12, #0
    str     r12, [r1, #ENT_VEL_Y]

    mov     r12, #0x0080
    cmp     r2, #0
    rsbeq   r12, r12, #0
    str     r12, [r1, #ENT_VEL_X]

    uxth    r3, r3
    cmp     r3, #1
    beq     .Lfk_1up
    cmp     r3, #0
    popeq   {r4, pc}

    ldr     r4, [sp, #8]            @ score
    ldr     r12, [r4]
    add     r12, r12, r3
    str     r12, [r4]
    b       .Lfk_popup

.Lfk_1up:
    ldr     r4, [sp, #12]           @ lives
    cmp     r4, #0
    ldrne   r12, [r4]
    addne   r12, r12, #1
    strne   r12, [r4]

.Lfk_popup:
    ldr     r12, [r1, #ENT_POS_X]
    ldr     r2, [r1, #ENT_POS_Y]
    asr     r1, r12, #8
    asr     r2, r2, #8
    bl      nes_entities_spawn_popup
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_init_stage(
 *     nes_entity_mgr_t *mgr, const uint8_t *enemy_data, nes_area_type_t area_type);
 *   r0 = mgr, r1 = enemy_data, r2 = area_type (unused)
 * -------------------------------------------------------------------------- */
    .global nes_entities_init_stage
    .type   nes_entities_init_stage, %function
nes_entities_init_stage:
    push    {r4-r11, lr}
    sub     sp, sp, #20

    mov     r4, r0                  @ r4 = mgr
    mov     r5, r1                  @ r5 = p (enemy_data)

    add     r12, r4, #2048
    ldrb    r7, [r12, #4]           @ hm = mgr->hard_mode
    ldrb    r8, [r12, #5]           @ bw = mgr->bowser_world

    ldr     r1, =EMGR_SIZEOF
    bl      nes_memzero

    add     r12, r4, #2048
    strb    r7, [r12, #4]           @ mgr->hard_mode = hm
    strb    r8, [r12, #5]           @ mgr->bowser_world = bw

    cmp     r7, #0
    movne   r8, #ENT_BUZZY          @ goomba_type
    moveq   r8, #ENT_GOOMBA
    movne   r9, #2                  @ goomba_sub
    moveq   r9, #0
    movne   r7, #0x00C0             @ wvx = hm ? -0x00C0 : -0x0080
    moveq   r7, #0x0080
    rsb     r7, r7, #0

    mov     r6, #0                  @ page = 0
    str     r6, [sp, #12]           @ spawned = 0 for all stage entities

.Lis_loop:
    cmp     r5, #0
    beq     .Lis_done
    ldrb    r0, [r5]
    cmp     r0, #0xFF
    beq     .Lis_done
    ldrb    r0, [r5], #1            @ b0 = *p++

    and     r1, r0, #0x0F           @ y_row = b0 & 0x0F
    cmp     r1, #0x0F
    bne     .Lis_chk_0e
    ldrb    r2, [r5]
    cmp     r2, #0xFF
    beq     .Lis_done
    ldrb    r2, [r5], #1
    and     r6, r2, #0x1F
    b       .Lis_loop

.Lis_chk_0e:
    cmp     r1, #0x0E
    bne     .Lis_enemy
    ldrb    r2, [r5]
    cmp     r2, #0xFF
    beq     .Lis_0e_b2
    ldrb    r2, [r5], #1
    tst     r2, #0x80
    addne   r6, r6, #1
.Lis_0e_b2:
    ldrb    r2, [r5]
    cmp     r2, #0xFF
    addne   r5, r5, #1
    b       .Lis_loop

.Lis_enemy:
    ldrb    r2, [r5]
    cmp     r2, #0xFF
    beq     .Lis_done
    ldrb    r2, [r5], #1            @ b1 = *p++
    tst     r2, #0x80
    addne   r6, r6, #1              @ if (b1 & 0x80) page++
    and     r3, r2, #0x3F           @ r3 = eid

    lsr     r0, r0, #4              @ x_in_page
    add     r11, r0, r6, lsl #4     @ page * 16 + x_in_page
    lsl     r11, r11, #4            @ r11 = wx

    cmp     r1, #13
    bge     .Lis_wy_192
    lsl     r10, r1, #4
    add     r12, r10, #32           @ wy_obj = y_row * 16 + 32
    add     r10, r10, #16           @ wy = y_row * 16 + 16
    cmp     r10, #32
    movlt   r10, #32
    cmp     r10, #192
    movgt   r10, #192
    b       .Lis_wy_done
.Lis_wy_192:
    mov     r10, #192
    mov     r12, #192
.Lis_wy_done:
    str     r12, [sp, #16]          @ save wy_obj
    mov     r0, #0
    str     r0, [sp, #8]            @ default vy = 0

    @ Dispatch on eid (r3)
    cmp     r3, #0x06
    bne     .Lis_not_06
    str     r10, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, r8
    mov     r2, r9
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_06:
    cmp     r3, #0x37
    cmpne   r3, #0x39
    bne     .Lis_not_37_39
    cmp     r3, #0x39
    moveq   r0, #128
    movne   r0, #192
    str     r0, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, r8
    mov     r2, r9
    mov     r3, r11
    bl      nes_ent_add_sub
    mov     r0, r4
    mov     r1, r8
    mov     r2, r9
    add     r3, r11, #24
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_37_39:
    cmp     r3, #0x38
    cmpne   r3, #0x3A
    bne     .Lis_not_38_3a
    cmp     r3, #0x3A
    moveq   r0, #128
    movne   r0, #192
    str     r0, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, r8
    mov     r2, r9
    mov     r3, r11
    bl      nes_ent_add_sub
    mov     r0, r4
    mov     r1, r8
    mov     r2, r9
    add     r3, r11, #24
    bl      nes_ent_add_sub
    mov     r0, r4
    mov     r1, r8
    mov     r2, r9
    add     r3, r11, #48
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_38_3a:
    cmp     r3, #0x00
    cmpne   r3, #0x04
    bne     .Lis_not_00_04
    str     r10, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_KOOPA
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_00_04:
    cmp     r3, #0x01
    cmpne   r3, #0x03
    bne     .Lis_not_01_03
    str     r10, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_KOOPA_RED
    mov     r2, #1
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_01_03:
    cmp     r3, #0x3B
    bne     .Lis_not_3b
    mov     r0, #192
    str     r0, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_KOOPA
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    mov     r0, r4
    mov     r1, #ENT_KOOPA
    mov     r2, #0
    add     r3, r11, #24
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_3b:
    cmp     r3, #0x3C
    bne     .Lis_not_3c
    mov     r0, #192
    str     r0, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_KOOPA
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    mov     r0, r4
    mov     r1, #ENT_KOOPA
    mov     r2, #0
    add     r3, r11, #24
    bl      nes_ent_add_sub
    mov     r0, r4
    mov     r1, #ENT_KOOPA
    mov     r2, #0
    add     r3, r11, #48
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_3c:
    cmp     r3, #0x02
    bne     .Lis_not_02
    str     r10, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_BUZZY
    mov     r2, #2
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_02:
    cmp     r3, #0x09
    cmpne   r3, #0x0E
    cmpne   r3, #0x0F
    cmpne   r3, #0x10
    bne     .Lis_not_para
    str     r10, [sp, #0]
    cmp     r3, #0x0F
    moveq   r0, #0
    movne   r0, r7
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_PARATROOPA
    mov     r2, r3
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_para:
    cmp     r3, #0x05
    bne     .Lis_not_05
    str     r10, [sp, #0]
    mov     r0, #0x0050
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_HAMMER_BRO
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_05:
    cmp     r3, #0x07
    bne     .Lis_not_07
    ldr     r0, [sp, #16]
    str     r0, [sp, #0]
    mov     r0, #0x0060
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_BLOOPER
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_07:
    cmp     r3, #0x08
    cmpne   r3, #0x17
    bne     .Lis_not_bullet
    cmp     r3, #0x17
    ldreq   r0, [sp, #16]
    movne   r0, r10
    str     r0, [sp, #0]
    mov     r0, #0x0180
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_BULLET
    mov     r2, r3
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_bullet:
    cmp     r3, #0x0A
    cmpne   r3, #0x0B
    cmpne   r3, #0x14
    cmpne   r3, #0x15
    bne     .Lis_not_cheep
    cmp     r3, #0x15
    moveq   r2, #0x14               @ cs
    movne   r2, r3
    cmp     r2, #0x0A
    moveq   r0, #0x00A0
    beq     .Lis_cheep_vx
    cmp     r2, #0x14
    moveq   r0, #0x00C0
    movne   r0, #0x0060
.Lis_cheep_vx:
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    cmp     r2, #0x14
    moveq   r0, #224
    ldrne   r0, [sp, #16]
    str     r0, [sp, #0]
    moveq   r0, #0x03C0
    rsbeq   r0, r0, #0
    movne   r0, #0
    str     r0, [sp, #8]
    mov     r0, r4
    mov     r1, #ENT_CHEEP
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_cheep:
    cmp     r3, #0x0C
    bne     .Lis_not_0c
    mov     r0, #224
    str     r0, [sp, #0]
    mov     r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_PODOBOO
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_0c:
    cmp     r3, #0x0D
    bne     .Lis_not_0d
    ldr     r0, [sp, #16]
    str     r0, [sp, #0]
    mov     r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_PIRANHA
    mov     r2, #0
    add     r3, r11, #8
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_0d:
    cmp     r3, #0x11
    bne     .Lis_not_11
    mov     r0, #56
    str     r0, [sp, #0]
    mov     r0, #0x0100
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_LAKITU
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_11:
    cmp     r3, #0x12
    bne     .Lis_not_12
    str     r10, [sp, #0]
    str     r7, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_SPINY
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_12:
    sub     r12, r3, #0x1B
    cmp     r12, #(0x22 - 0x1B)
    bhi     .Lis_not_firebar
    ldr     r0, [sp, #16]
    add     r0, r0, #4
    str     r0, [sp, #0]
    mov     r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_FIREBAR
    mov     r2, r3
    add     r3, r11, #4
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_firebar:
    sub     r12, r3, #0x24
    cmp     r12, #(0x2C - 0x24)
    bhi     .Lis_not_platform
    ldr     r0, [sp, #16]
    str     r0, [sp, #0]
    mov     r0, #0
    cmp     r3, #0x24
    cmpne   r3, #0x28
    moveq   r0, #0x0060
    cmp     r3, #0x2B
    cmpne   r3, #0x2C
    moveq   r0, #0x0080
    str     r0, [sp, #4]

    mov     r0, #0
    cmp     r3, #0x25
    cmpne   r3, #0x26
    moveq   r0, #0x0080
    cmp     r3, #0x27
    moveq   r0, #0x0080
    rsbeq   r0, r0, #0
    str     r0, [sp, #8]

    mov     r0, r4
    mov     r1, #ENT_PLATFORM
    mov     r2, r3
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_platform:
    cmp     r3, #0x2D
    bne     .Lis_not_2d
    mov     r0, #152
    str     r0, [sp, #0]
    mov     r0, #0x0030
    rsb     r0, r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_BOWSER
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_2d:
    cmp     r3, #0x2F
    bne     .Lis_not_2f
    str     r10, [sp, #0]
    mov     r0, #0
    str     r0, [sp, #4]
    mov     r0, r4
    mov     r1, #ENT_SPRING
    mov     r2, #0
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_not_2f:
    cmp     r3, #0x35
    bne     .Lis_loop
    mov     r0, #176
    str     r0, [sp, #0]
    mov     r0, #0
    str     r0, [sp, #4]
    add     r12, r4, #2048
    ldrb    r2, [r12, #5]           @ bw = mgr->bowser_world
    cmp     r2, #8
    movhs   r2, #1
    movlo   r2, #0
    mov     r0, r4
    mov     r1, #ENT_TOAD_PEACH
    mov     r3, r11
    bl      nes_ent_add_sub
    b       .Lis_loop

.Lis_done:
    add     sp, sp, #20
    pop     {r4-r11, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_pipe_piranhas(
 *     nes_entity_mgr_t *mgr, const nes_level_t *lvl, int stage_idx, int in_subarea);
 *   r0 = mgr, r1 = lvl, r2 = stage_idx, r3 = in_subarea
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_pipe_piranhas
    .type   nes_entities_spawn_pipe_piranhas, %function
nes_entities_spawn_pipe_piranhas:
    cmp     r2, #0
    bxle    lr
    cmp     r3, #0
    bxne    lr
    ldr     r12, =LVL_AREA_TYPE
    ldrb    r12, [r1, r12]
    cmp     r12, #AREA_UNDERWATER
    bxeq    lr

    push    {r4-r8, lr}
    sub     sp, sp, #16
    mov     r4, r0                  @ mgr
    mov     r5, r1                  @ lvl
    mov     r6, #0                  @ k = 0
    ldr     r12, =LVL_NUM_PIPES
    ldr     r7, [r5, r12]           @ num_pipes
    ldr     r12, =LVL_WARP_COL
    ldr     r8, [r5, r12]           @ warp_col

    mov     r0, #0
    str     r0, [sp, #4]            @ vx = 0
    str     r0, [sp, #8]            @ vy = 0
    str     r0, [sp, #12]           @ spawned = 0

.Lspp_loop:
    cmp     r6, r7
    bge     .Lspp_done
    ldr     r12, =LVL_PIPE_COL
    add     r12, r5, r12
    lsl     r0, r6, #1
    ldrh    r3, [r12, r0]           @ col = lvl->pipe_col[k]
    cmp     r8, #0
    blt     .Lspp_spawn
    cmp     r3, r8
    bge     .Lspp_next

.Lspp_spawn:
    lsl     r3, r3, #4
    add     r3, r3, #8              @ wx = col * 16 + 8
    ldr     r12, =LVL_PIPE_ROW
    add     r12, r12, r6
    ldrb    r0, [r5, r12]
    lsl     r0, r0, #4
    add     r0, r0, #32             @ wy = pipe_row[k] * 16 + 32
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #ENT_PIRANHA
    mov     r2, #0
    bl      nes_ent_add_sub

.Lspp_next:
    add     r6, r6, #1
    b       .Lspp_loop

.Lspp_done:
    add     sp, sp, #16
    pop     {r4-r8, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_powerup(
 *     nes_entity_mgr_t *mgr, int col, int row, int power_kind);
 *   r0 = mgr, r1 = col, r2 = row, r3 = power_kind
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_powerup
    .type   nes_entities_spawn_powerup, %function
nes_entities_spawn_powerup:
    push    {r4, lr}
    sub     sp, sp, #16

    lsl     r1, r1, #4              @ wx = col * 16
    mov     r12, #0
    str     r12, [sp, #8]           @ vy = 0
    mov     r12, #1
    str     r12, [sp, #12]          @ spawned = 1

    cmp     r3, #0
    bne     .Lspw_powerup

    lsl     r2, r2, #4
    add     r2, r2, #16             @ row * 16 + 32 - 16
    str     r2, [sp, #0]
    mov     r12, #0
    str     r12, [sp, #4]           @ vx = 0
    mov     r3, r1                  @ wx
    mov     r1, #ENT_COIN_POP
    mov     r2, #0
    bl      nes_ent_add_sub
    add     sp, sp, #16
    pop     {r4, pc}

.Lspw_powerup:
    lsl     r2, r2, #4
    add     r2, r2, #32             @ wy = row * 16 + 32
    str     r2, [sp, #0]

    mov     r4, #ENT_MUSHROOM
    mov     r12, #0x00A0
    cmp     r3, #2
    moveq   r4, #ENT_FIREFLOWER
    moveq   r12, #0
    cmp     r3, #3
    moveq   r4, #ENT_STAR
    moveq   r12, #0x00C0
    cmp     r3, #4
    moveq   r4, #ENT_1UP
    moveq   r12, #0x00A0

    str     r12, [sp, #4]           @ vx
    mov     r3, r1                  @ wx
    mov     r1, r4                  @ type
    mov     r2, #0                  @ subtype
    bl      nes_ent_add_sub
    cmp     r0, #0
    movne   r12, #32
    strbne  r12, [r0, #ENT_EMERGE]

    add     sp, sp, #16
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_vine(nes_entity_mgr_t *mgr, int col, int row);
 *   r0 = mgr, r1 = col, r2 = row
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_vine
    .type   nes_entities_spawn_vine, %function
nes_entities_spawn_vine:
    push    {r4, lr}
    sub     sp, sp, #16

    lsl     r3, r1, #4              @ col * 16
    lsl     r2, r2, #4
    add     r2, r2, #32             @ row * 16 + 32
    str     r2, [sp, #0]
    mov     r12, #0
    str     r12, [sp, #4]           @ vx = 0
    mov     r12, #0x0080
    rsb     r12, r12, #0
    str     r12, [sp, #8]           @ vy = -0x0080
    mov     r12, #1
    str     r12, [sp, #12]          @ spawned = 1
    mov     r1, #ENT_VINE
    mov     r2, #0
    bl      nes_ent_add_sub
    cmp     r0, #0
    movne   r12, #48
    strbne  r12, [r0, #ENT_EMERGE]

    add     sp, sp, #16
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_fireball(
 *     nes_entity_mgr_t *mgr, int wx, int wy, int facing_left);
 *   r0 = mgr, r1 = wx, r2 = wy, r3 = facing_left
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_fireball
    .type   nes_entities_spawn_fireball, %function
nes_entities_spawn_fireball:
    push    {r4, lr}
    sub     sp, sp, #16

    str     r2, [sp, #0]            @ wy
    mov     r12, #0x0380
    cmp     r3, #0
    rsbne   r12, r12, #0
    str     r12, [sp, #4]           @ vx
    mov     r12, #0
    str     r12, [sp, #8]           @ vy = 0
    mov     r12, #1
    str     r12, [sp, #12]          @ spawned = 1
    mov     r3, r1                  @ wx
    mov     r1, #ENT_FIREBALL
    mov     r2, #0
    bl      nes_ent_add_sub

    add     sp, sp, #16
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_brick_debris(nes_entity_mgr_t *mgr, int col, int row);
 *   r0 = mgr, r1 = col, r2 = row
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_brick_debris
    .type   nes_entities_spawn_brick_debris, %function
nes_entities_spawn_brick_debris:
    push    {r4-r8, lr}
    sub     sp, sp, #16

    mov     r4, r0                  @ mgr
    lsl     r5, r1, #4
    add     r5, r5, #4              @ wx = col * 16 + 4
    lsl     r6, r2, #4
    add     r6, r6, #32             @ wy = row * 16 + 32
    mov     r7, #0                  @ k = 0
    ldr     r8, =s_debris_vx
    mov     r0, #1
    str     r0, [sp, #12]           @ spawned = 1

.Lsbd_loop:
    cmp     r7, #2
    addge   r0, r6, #8
    movlt   r0, r6
    str     r0, [sp, #0]
    lsl     r12, r7, #2
    ldr     r0, [r8, r12]
    str     r0, [sp, #4]
    add     r12, r12, #16
    ldr     r0, [r8, r12]
    str     r0, [sp, #8]

    mov     r0, r4
    mov     r1, #ENT_BRICK_DEBRIS
    mov     r2, #0
    mov     r3, r5
    bl      nes_ent_add_sub

    add     r7, r7, #1
    cmp     r7, #4
    blt     .Lsbd_loop

    add     sp, sp, #16
    pop     {r4-r8, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_npc(
 *     nes_entity_mgr_t *mgr, int wx, int wy, int is_peach);
 *   r0 = mgr, r1 = wx, r2 = wy, r3 = is_peach
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_npc
    .type   nes_entities_spawn_npc, %function
nes_entities_spawn_npc:
    push    {r4, lr}
    mov     r4, r0                  @ e = &mgr->list[0]
    mov     r12, #NES_MAX_ENEMIES
.Lsnpc_scan:
    ldrb    lr, [r4, #ENT_ACTIVE]
    cmp     lr, #0
    beq     .Lsnpc_next
    ldrb    lr, [r4, #ENT_TYPE]
    cmp     lr, #ENT_TOAD_PEACH
    bne     .Lsnpc_next

    strb    r3, [r4, #ENT_SUBTYPE]
    lsl     r1, r1, #8
    str     r1, [r4, #ENT_POS_X]
    lsl     r2, r2, #8
    str     r2, [r4, #ENT_POS_Y]
    mov     lr, #1
    strb    lr, [r4, #ENT_SPAWNED]
    pop     {r4, pc}

.Lsnpc_next:
    add     r4, r4, #ENT_SIZEOF
    subs    r12, r12, #1
    bne     .Lsnpc_scan

    sub     sp, sp, #16
    str     r2, [sp, #0]            @ wy
    mov     r12, #0
    str     r12, [sp, #4]           @ vx = 0
    str     r12, [sp, #8]           @ vy = 0
    mov     r12, #1
    str     r12, [sp, #12]          @ spawned = 1
    and     r2, r3, #0xFF           @ subtype = (uint8_t)is_peach
    mov     r3, r1                  @ wx
    mov     r1, #ENT_TOAD_PEACH
    bl      nes_ent_add_sub
    add     sp, sp, #16
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_spawn_popup(
 *     nes_entity_mgr_t *mgr, int wx, int wy, uint16_t val);
 *   r0 = mgr, r1 = wx, r2 = wy, r3 = val
 * -------------------------------------------------------------------------- */
    .global nes_entities_spawn_popup
    .type   nes_entities_spawn_popup, %function
nes_entities_spawn_popup:
    push    {r4, lr}
    sub     sp, sp, #16

    uxth    r3, r3
    mov     r4, #1                  @ code = 1 (100)
    cmp     r3, #1
    moveq   r4, #0
    beq     .Lsp_add
    cmp     r3, #200
    moveq   r4, #2
    beq     .Lsp_add
    cmp     r3, #400
    moveq   r4, #3
    beq     .Lsp_add
    cmp     r3, #500
    moveq   r4, #4
    beq     .Lsp_add
    cmp     r3, #800
    moveq   r4, #5
    beq     .Lsp_add
    cmp     r3, #1000
    moveq   r4, #6
    beq     .Lsp_add
    cmp     r3, #2000
    moveq   r4, #7
    beq     .Lsp_add
    cmp     r3, #4000
    moveq   r4, #8
    beq     .Lsp_add
    ldr     r12, =5000
    cmp     r3, r12
    moveq   r4, #9
    beq     .Lsp_add
    cmp     r3, #8000
    movhs   r4, #10

.Lsp_add:
    str     r2, [sp, #0]            @ wy
    mov     r12, #0
    str     r12, [sp, #4]           @ vx = 0
    mov     r12, #0x0080
    rsb     r12, r12, #0
    str     r12, [sp, #8]           @ vy = -0x0080
    mov     r12, #1
    str     r12, [sp, #12]          @ spawned = 1
    mov     r3, r1                  @ wx
    mov     r2, r4                  @ code
    mov     r1, #ENT_SCORE_POPUP
    bl      nes_ent_add_sub

    add     sp, sp, #16
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * int nes_entities_count_fireballs(const nes_entity_mgr_t *mgr);
 *   r0 = mgr
 * -------------------------------------------------------------------------- */
    .global nes_entities_count_fireballs
    .type   nes_entities_count_fireballs, %function
nes_entities_count_fireballs:
    mov     r1, r0
    mov     r0, #0
    mov     r2, #NES_MAX_ENEMIES
.Lcf_loop:
    ldrb    r3, [r1, #ENT_ACTIVE]
    cmp     r3, #0
    beq     .Lcf_next
    ldrb    r3, [r1, #ENT_TYPE]
    cmp     r3, #ENT_FIREBALL
    addeq   r0, r0, #1
.Lcf_next:
    add     r1, r1, #ENT_SIZEOF
    subs    r2, r2, #1
    bne     .Lcf_loop
    bx      lr


/* ----------------------------------------------------------------------------
 * void nes_entities_update_cannons(
 *     nes_entity_mgr_t *mgr, const nes_level_t *lvl, int cam_x, int32_t mario_x);
 *   r0 = mgr, r1 = lvl, r2 = cam_x, r3 = mario_x
 * -------------------------------------------------------------------------- */
    .global nes_entities_update_cannons
    .type   nes_entities_update_cannons, %function
nes_entities_update_cannons:
    ldr     r12, =LVL_NUM_CANNONS
    ldr     r12, [r1, r12]
    cmp     r12, #0
    bxle    lr

    push    {r4-r10, lr}
    sub     sp, sp, #16

    mov     r4, r0                  @ mgr
    mov     r5, r1                  @ lvl
    mov     r6, r2                  @ cam_x
    asr     r7, r3, #8              @ mx = mario_x >> 8
    mov     r8, r12                 @ num_cannons
    mov     r9, #0                  @ c = 0

    add     r12, r4, #2048
    ldrh    r0, [r12, #2]           @ mgr->cannon_timer
    add     r0, r0, #1
    uxth    r0, r0
    strh    r0, [r12, #2]
    mov     r1, #150
    bl      nes_udivmod             @ r1 = cannon_timer % 150u
    cmp     r1, #40
    bne     .Luc_done

.Luc_loop:
    cmp     r9, r8
    bge     .Luc_done

    ldr     r12, =LVL_CANNON_COL
    add     r12, r5, r12
    lsl     r0, r9, #1
    ldrh    r3, [r12, r0]
    lsl     r3, r3, #4              @ cx = cannon_col[c] * 16

    sub     r0, r6, #8              @ cam_x - 8
    cmp     r3, r0
    blt     .Luc_next
    add     r0, r6, #NES_SCREEN_W   @ cam_x + 256
    cmp     r3, r0
    bge     .Luc_next

    sub     r0, r7, r3              @ dx = mx - cx
    cmp     r0, #0
    rsblt   r0, r0, #0
    cmp     r0, #24
    blt     .Luc_next

    ldr     r12, =LVL_CANNON_ROW
    add     r12, r12, r9
    ldrb    r0, [r5, r12]
    lsl     r0, r0, #4
    add     r0, r0, #32             @ cy = cannon_row[c] * 16 + 32
    str     r0, [sp, #0]

    mov     r0, #0x0180
    cmp     r7, r3                  @ mx < cx?
    rsblt   r0, r0, #0
    str     r0, [sp, #4]            @ vx
    mov     r0, #0
    str     r0, [sp, #8]            @ vy = 0
    mov     r0, #1
    str     r0, [sp, #12]           @ spawned = 1

    mov     r0, r4
    mov     r1, #ENT_BULLET
    mov     r2, #0
    bl      nes_ent_add_sub

    mov     r0, #2
    ldr     r12, =nes_flt_130
    vldr    s0, [r12]
    mov     r1, #40
    mov     r2, #3
    mov     r3, #75
    bl      audio_note
    b       .Luc_done

.Luc_next:
    add     r9, r9, #1
    b       .Luc_loop

.Luc_done:
    add     sp, sp, #16
    pop     {r4-r10, pc}


/* ----------------------------------------------------------------------------
 * void nes_entities_on_block_bump(
 *     nes_entity_mgr_t *mgr, int col, int row, uint32_t *score, int *lives);
 *   r0 = mgr, r1 = col, r2 = row, r3 = score, [sp, #0] = lives
 * -------------------------------------------------------------------------- */
    .global nes_entities_on_block_bump
    .type   nes_entities_on_block_bump, %function
nes_entities_on_block_bump:
    push    {r4-r11, lr}
    sub     sp, sp, #12

    mov     r4, r0                  @ mgr
    lsl     r5, r1, #4              @ bx = col * 16
    lsl     r8, r5, #1
    add     r8, r8, #16             @ ax = bx * 2 + 16
    sub     r9, r2, #1
    lsl     r9, r9, #4
    add     r9, r9, #28             @ top_y - 4 = (row - 1) * 16 + 32 - 4
    lsl     r9, r9, #1
    add     r9, r9, #20             @ ay = (top_y - 4) * 2 + 20

    mov     r10, r3                 @ score
    ldr     r11, [sp, #48]          @ lives (36 + 12 = 48)
    mov     r6, r4                  @ e = &mgr->list[0]
    mov     r7, #NES_MAX_ENEMIES

.Lbb_loop:
    ldrb    r0, [r6, #ENT_ACTIVE]
    cmp     r0, #0
    beq     .Lbb_next
    ldrb    r0, [r6, #ENT_SPAWNED]
    cmp     r0, #0
    beq     .Lbb_next
    ldrb    r0, [r6, #ENT_FLIPPED]
    cmp     r0, #0
    bne     .Lbb_next
    ldrb    r0, [r6, #ENT_SQUISHED]
    cmp     r0, #0
    bne     .Lbb_next

    ldr     r2, [r6, #ENT_POS_X]
    ldr     r3, [r6, #ENT_POS_Y]
    asr     r2, r2, #8              @ ex
    asr     r3, r3, #8              @ ey
    lsl     r2, r2, #1
    add     r2, r2, #16             @ bx_center = ex * 2 + 16
    lsl     r3, r3, #1
    add     r3, r3, #16             @ by_center = ey * 2 + 16
    mov     r0, #32                 @ w1 + w2 = 16 + 16
    str     r0, [sp, #0]
    mov     r0, #36                 @ h1 + h2 = 20 + 16
    str     r0, [sp, #4]
    mov     r0, r8
    mov     r1, r9
    bl      nes_asm_aabb_overlap
    cmp     r0, #0
    beq     .Lbb_next

    ldrb    r0, [r6, #ENT_TYPE]
    ldr     r2, [r6, #ENT_POS_X]
    asr     r2, r2, #8              @ ex

    cmp     r0, #ENT_MUSHROOM
    cmpne   r0, #ENT_1UP
    cmpne   r0, #ENT_STAR
    bne     .Lbb_chk_enemy

    mov     r1, #0x0240
    rsb     r1, r1, #0
    str     r1, [r6, #ENT_VEL_Y]
    ldr     r1, [r6, #ENT_VEL_X]
    cmp     r2, r5                  @ ex < bx?
    blt     .Lbb_neg_vx
    cmp     r1, #0
    bge     .Lbb_store_vx
.Lbb_neg_vx:
    rsb     r1, r1, #0
.Lbb_store_vx:
    str     r1, [r6, #ENT_VEL_X]
    b       .Lbb_next

.Lbb_chk_enemy:
    cmp     r0, #ENT_GOOMBA
    cmpne   r0, #ENT_KOOPA
    cmpne   r0, #ENT_KOOPA_RED
    cmpne   r0, #ENT_BUZZY
    cmpne   r0, #ENT_SPINY
    cmpne   r0, #ENT_HAMMER_BRO
    bne     .Lbb_chk_shell

    str     r10, [sp, #0]           @ score
    str     r11, [sp, #4]           @ lives
    mov     r0, r4                  @ mgr
    mov     r1, r6                  @ e
    cmp     r2, r5                  @ ex >= bx?
    movge   r2, #1
    movlt   r2, #0
    mov     r3, #100
    bl      nes_ent_flip_kill
    b       .Lbb_next

.Lbb_chk_shell:
    cmp     r0, #ENT_SHELL
    bne     .Lbb_next
    mov     r1, #0x0240
    rsb     r1, r1, #0
    str     r1, [r6, #ENT_VEL_Y]
    mov     r1, #0x0200
    cmp     r2, r5                  @ ex < bx?
    rsblt   r1, r1, #0
    str     r1, [r6, #ENT_VEL_X]

.Lbb_next:
    add     r6, r6, #ENT_SIZEOF
    subs    r7, r7, #1
    bne     .Lbb_loop

    add     sp, sp, #12
    pop     {r4-r11, pc}


    .section .rodata
    .align 2
s_combo_pts:
    .hword  100, 200, 400, 500, 800, 1000, 2000, 4000, 5000, 8000, 1

    .align 2
s_debris_vx:
    .word   -0x0120, 0x0120, -0x00C0, 0x00C0
s_debris_vy:
    .word   -0x0380, -0x0380, -0x0240, -0x0240
