/*
 * nes_entities_render_asm.S - Pure ARM32 (ARMv6) SMB1 Entity OAM Rendering
 *
 * 1:1 port of core/src/kernel/nes_entities.c (emit_oam, emit_2x2,
 * emit_2x2_sym, nes_entities_render).
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ----------------------------------------------------------------------------
 * static void emit_oam(int sx, int sy, uint8_t tile, uint8_t attr)
 *   Inputs:  r0 = sx, r1 = sy, r2 = tile, r3 = attr
 *            r6 = ppu->oam base (ppu + PPU_OAM), r7 = oam_idx (int *)
 *   Clobbers: r12, flags. Preserves r0-r11, sp, lr.
 * -------------------------------------------------------------------------- */
    .type   emit_oam, %function
emit_oam:
    ldr     r12, [r7]
    cmp     r12, #64
    bxge    lr
    cmp     r0, #NES_SCREEN_W
    cmplo   r1, #NES_SCREEN_H
    bxhs    lr
    add     r12, r12, #1
    str     r12, [r7]
    add     r12, r6, r12, lsl #2
    strb    r1, [r12, #(OAM_Y - 4)]
    strb    r2, [r12, #(OAM_TILE - 4)]
    strb    r3, [r12, #(OAM_ATTR - 4)]
    strb    r0, [r12, #(OAM_X - 4)]
    bx      lr

/* ----------------------------------------------------------------------------
 * static void emit_2x2(int sx, int sy, uint32_t packed_tiles, uint8_t attr)
 *   packed_tiles = t0 | (t1 << 8) | (t2 << 16) | (t3 << 24)
 *   Inputs:  r0 = sx, r1 = sy, r2 = packed_tiles, r3 = attr
 *            r6 = ppu->oam base, r7 = oam_idx
 *   Clobbers: r0, r1, r2, r12, flags. Preserves r3-r11.
 * -------------------------------------------------------------------------- */
    .type   emit_2x2, %function
emit_2x2:
    ldr     r12, [r7]
    cmp     r12, #60
    bxgt    lr
    tst     r3, #NES_OAM_FLIP_H
    rev16ne r2, r2
    tst     r3, #NES_OAM_FLIP_V
    movne   r2, r2, ror #16
    push    {r4, lr}
    mov     r4, r2
    and     r2, r4, #0xFF               @ tl
    bl      emit_oam
    add     r0, r0, #8
    mov     r2, r4, lsr #8
    and     r2, r2, #0xFF               @ tr
    bl      emit_oam
    sub     r0, r0, #8
    add     r1, r1, #8
    mov     r2, r4, lsr #16
    and     r2, r2, #0xFF               @ bl
    bl      emit_oam
    add     r0, r0, #8
    mov     r2, r4, lsr #24             @ br
    bl      emit_oam
    pop     {r4, pc}

/* ----------------------------------------------------------------------------
 * static void emit_2x2_sym(int sx, int sy, uint32_t packed_tiles, uint8_t attr)
 *   packed_tiles = top_t | (bot_t << 8)
 *   Inputs:  r0 = sx, r1 = sy, r2 = packed_tiles, r3 = attr
 *            r6 = ppu->oam base, r7 = oam_idx
 *   Clobbers: r0, r1, r2, r3, r12, flags. Preserves r4-r11.
 * -------------------------------------------------------------------------- */
    .type   emit_2x2_sym, %function
emit_2x2_sym:
    ldr     r12, [r7]
    cmp     r12, #60
    bxgt    lr
    tst     r3, #NES_OAM_FLIP_V
    rev16ne r2, r2
    push    {r4, lr}
    mov     r4, r2
    and     r2, r4, #0xFF               @ top (or bot if vflip)
    bic     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    add     r0, r0, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    sub     r0, r0, #8
    add     r1, r1, #8
    mov     r2, r4, lsr #8
    and     r2, r2, #0xFF               @ bot (or top if vflip)
    bic     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    add     r0, r0, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    pop     {r4, pc}

/* ----------------------------------------------------------------------------
 * void nes_entities_render(const nes_entity_mgr_t *mgr, nes_ppu_t *ppu,
 *                          int cam_x, uint32_t frame, int *oam_idx);
 *   r0 = mgr, r1 = ppu, r2 = cam_x, r3 = frame, [sp+0] = oam_idx
 * -------------------------------------------------------------------------- */
    .global nes_entities_render
    .type   nes_entities_render, %function
nes_entities_render:
    push    {r4-r11, lr}
    sub     sp, sp, #4                  @ 8-byte stack alignment (40 bytes total)
    add     r4, r0, #EMGR_LIST          @ e = &mgr->list[0]
    mov     r5, #0                      @ i = 0
    add     r6, r1, #(PPU_OAM & 0xFF00)
    add     r6, r6, #(PPU_OAM & 0xFF)   @ ppu->oam
    ldr     r7, [sp, #40]               @ oam_idx (5th arg at caller sp+0)
    mov     r8, r2                      @ cam_x
    mov     r9, r3                      @ frame

.Lloop:
    cmp     r5, #NES_MAX_ENEMIES
    bge     .Ldone
    ldr     r12, [r7]
    cmp     r12, #60                    @ (*oam_idx + 4) <= 64
    bgt     .Ldone

    ldrb    r0, [r4, #ENT_ACTIVE]
    cmp     r0, #0
    beq     .Lnext
    ldrb    r0, [r4, #ENT_SPAWNED]
    cmp     r0, #0
    beq     .Lnext

    ldr     r11, [r4, #ENT_POS_Y]
    asr     r11, r11, #8                @ sy = pos_y >> 8
    ldr     r10, [r4, #ENT_POS_X]
    asr     r10, r10, #8
    sub     r10, r10, r8                @ sx = (pos_x >> 8) - cam_x

    mvn     r0, #47                     @ -48
    cmp     r10, r0
    blt     .Lnext
    cmp     r10, #NES_SCREEN_W
    bge     .Lnext
    mvn     r0, #31                     @ -32
    cmp     r11, r0
    blt     .Lnext
    cmp     r11, #NES_SCREEN_H
    bge     .Lnext

    ldrb    r0, [r4, #ENT_TYPE]
    cmp     r0, #ENT_SCORE_POPUP
    bhi     .Lnext
    ldr     pc, [pc, r0, lsl #2]
    nop
.Ltype_jt:
    .word   .Lnext                      @ 0: ENT_NONE
    .word   .Lent_goomba                @ 1: ENT_GOOMBA
    .word   .Lent_koopa                 @ 2: ENT_KOOPA
    .word   .Lent_koopa                 @ 3: ENT_KOOPA_RED
    .word   .Lent_koopa                 @ 4: ENT_PARATROOPA
    .word   .Lent_buzzy                 @ 5: ENT_BUZZY
    .word   .Lent_shell                 @ 6: ENT_SHELL
    .word   .Lent_piranha               @ 7: ENT_PIRANHA
    .word   .Lent_cheep                 @ 8: ENT_CHEEP
    .word   .Lent_blooper               @ 9: ENT_BLOOPER
    .word   .Lent_hammer_bro            @ 10: ENT_HAMMER_BRO
    .word   .Lent_lakitu                @ 11: ENT_LAKITU
    .word   .Lent_spiny                 @ 12: ENT_SPINY
    .word   .Lent_spiny_egg             @ 13: ENT_SPINY_EGG
    .word   .Lent_bullet                @ 14: ENT_BULLET
    .word   .Lent_podoboo               @ 15: ENT_PODOBOO
    .word   .Lent_platform              @ 16: ENT_PLATFORM
    .word   .Lent_spring                @ 17: ENT_SPRING
    .word   .Lent_firebar               @ 18: ENT_FIREBAR
    .word   .Lent_bowser                @ 19: ENT_BOWSER
    .word   .Lent_toad_peach            @ 20: ENT_TOAD_PEACH
    .word   .Lent_star                  @ 21: ENT_STAR
    .word   .Lent_mushroom              @ 22: ENT_MUSHROOM
    .word   .Lent_1up                   @ 23: ENT_1UP
    .word   .Lent_fireflower            @ 24: ENT_FIREFLOWER
    .word   .Lent_vine                  @ 25: ENT_VINE
    .word   .Lent_fireball              @ 26: ENT_FIREBALL
    .word   .Lent_hammer                @ 27: ENT_HAMMER
    .word   .Lent_bowser_fire           @ 28: ENT_BOWSER_FIRE
    .word   .Lent_coin_pop              @ 29: ENT_COIN_POP
    .word   .Lent_brick_debris          @ 30: ENT_BRICK_DEBRIS
    .word   .Lent_score_popup           @ 31: ENT_SCORE_POPUP

.Lent_goomba:
    ldrb    r0, [r4, #ENT_SQUISHED]
    cmp     r0, #0
    beq     .Lgoomba_walk
    mov     r0, r10
    add     r1, r11, #8
    mov     r2, #0xEF
    mov     r3, #3
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    b       .Lnext
.Lgoomba_walk:
    mov     r3, #3
    tst     r9, #8
    orrne   r3, r3, #NES_OAM_FLIP_H
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0x73727170
    bl      emit_2x2
    b       .Lnext

.Lent_koopa:
    ldrb    r1, [r4, #ENT_SUBTYPE]
    mov     r3, #1
    cmp     r0, #ENT_KOOPA_RED
    moveq   r3, #2
    cmp     r0, #ENT_PARATROOPA
    cmpeq   r1, #0x0F
    moveq   r3, #2
    ldrb    r1, [r4, #ENT_FLIPPED]
    cmp     r1, #0
    beq     .Lkoopa_upright
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0x6F6E
    orr     r3, r3, #NES_OAM_FLIP_V
    bl      emit_2x2_sym
    b       .Lnext
.Lkoopa_upright:
    ldr     r12, [r7]
    cmp     r12, #58                    @ (*oam_idx + 6) <= 64
    bgt     .Lnext
    ldr     r1, [r4, #ENT_VEL_X]
    cmp     r1, #0
    orrle   r3, r3, #NES_OAM_FLIP_H     @ pal | flip
    tst     r3, #NES_OAM_FLIP_H
    movne   r0, r10
    addeq   r0, r10, #8
    sub     r1, r11, #8
    tst     r9, #8
    movne   r2, #0xA0
    moveq   r2, #0xA5
    bl      emit_oam
    ldrb    r12, [r4, #ENT_TYPE]
    cmp     r12, #ENT_PARATROOPA
    bne     .Lkoopa_body
    tst     r3, #NES_OAM_FLIP_H
    addne   r0, r10, #8
    moveq   r0, r10
    tst     r9, #8
    movne   r2, #0x6B
    moveq   r2, #0x69
    bl      emit_oam
.Lkoopa_body:
    mov     r0, r10
    mov     r1, r11
    ldrb    r12, [r4, #ENT_TYPE]
    tst     r9, #8
    beq     .Lkoopa_walk0
    ldr     r2, =0xA4A3A2A1
    cmp     r12, #ENT_PARATROOPA
    biceq   r2, r2, #0xFF
    orreq   r2, r2, #0x6C
    bl      emit_2x2
    b       .Lnext
.Lkoopa_walk0:
    ldr     r2, =0xA9A8A7A6
    cmp     r12, #ENT_PARATROOPA
    biceq   r2, r2, #0xFF
    orreq   r2, r2, #0x6A
    bl      emit_2x2
    b       .Lnext

.Lent_buzzy:
    mov     r3, #3
    ldr     r0, [r4, #ENT_VEL_X]
    cmp     r0, #0
    orrle   r3, r3, #NES_OAM_FLIP_H
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    tst     r9, #8
    ldrne   r2, =0xB1B0AFAE
    ldreq   r2, =0xADACABAA
    bl      emit_2x2
    b       .Lnext

.Lent_shell:
    ldrb    r0, [r4, #ENT_SUBTYPE]
    cmp     r0, #1
    moveq   r3, #2
    beq     .Lshell_pal_ok
    cmp     r0, #2
    moveq   r3, #3
    movne   r3, #1
.Lshell_pal_ok:
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r2, #0x6E
    ldr     r0, [r4, #ENT_VEL_X]
    cmp     r0, #0
    bne     .Lshell_calm
    ldrh    r0, [r4, #ENT_TIMER]
    cmp     r0, #180
    bls     .Lshell_calm
    tst     r9, #4
    orrne   r2, r2, #0x6D00
    bne     .Lshell_emit
.Lshell_calm:
    orr     r2, r2, #0x6F00
.Lshell_emit:
    mov     r0, r10
    mov     r1, r11
    bl      emit_2x2_sym
    b       .Lnext

.Lent_piranha:
    ldr     r12, [r7]
    cmp     r12, #58                    @ (*oam_idx + 6) <= 64
    bgt     .Lnext
    mov     r3, #(1 | NES_OAM_BEHIND_BG)
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    tst     r9, #8
    movne   r2, #0xEC
    moveq   r2, #0xE5
    mov     r0, r10
    mov     r1, r11
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    bic     r3, r3, #NES_OAM_FLIP_H
    tst     r9, #8
    movne   r2, #0xED
    moveq   r2, #0xE6
    mov     r0, r10
    add     r1, r11, #8
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    bic     r3, r3, #NES_OAM_FLIP_H
    tst     r9, #8
    movne   r2, #0xEE
    moveq   r2, #0xEB
    mov     r0, r10
    add     r1, r11, #16
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    b       .Lnext

.Lent_cheep:
    ldrb    r0, [r4, #ENT_SUBTYPE]
    cmp     r0, #0x0B
    moveq   r3, #1
    movne   r3, #2
    ldr     r0, [r4, #ENT_VEL_X]
    cmp     r0, #0
    orrle   r3, r3, #NES_OAM_FLIP_H
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    tst     r9, #8
    ldrne   r2, =0xB5B7B3B6
    ldreq   r2, =0xB5B4B3B2
    bl      emit_2x2
    b       .Lnext

.Lent_blooper:
    mov     r3, #3
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    tst     r9, #8
    ldrne   r2, =0xDFDC
    ldreq   r2, =0xDDDC
    bl      emit_2x2_sym
    b       .Lnext

.Lent_hammer_bro:
    ldr     r12, [r7]
    cmp     r12, #58                    @ (*oam_idx + 6) <= 64
    bgt     .Lnext
    mov     r3, #1
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    sub     r1, r11, #8
    mov     r2, #0x7A
    bl      emit_oam
    add     r0, r10, #8
    mov     r2, #0x7B
    bl      emit_oam
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xD8D8DBDA
    bl      emit_2x2
    b       .Lnext

.Lent_lakitu:
    ldr     r12, [r7]
    cmp     r12, #58                    @ (*oam_idx + 6) <= 64
    bgt     .Lnext
    mov     r3, #1
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    sub     r1, r11, #8
    mov     r2, #0xB9
    bl      emit_oam
    add     r0, r10, #8
    mov     r2, #0xB8
    bl      emit_oam
    mov     r0, r10
    mov     r1, r11
    mov     r2, #0xBB
    bl      emit_oam
    add     r0, r10, #8
    mov     r2, #0xBA
    bl      emit_oam
    mov     r0, r10
    add     r1, r11, #8
    mov     r2, #0xBC
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    b       .Lnext

.Lent_spiny:
    mov     r3, #2
    ldr     r0, [r4, #ENT_VEL_X]
    cmp     r0, #0
    orrle   r3, r3, #NES_OAM_FLIP_H
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    tst     r9, #8
    ldrne   r2, =0x9D9C9B9A
    ldreq   r2, =0x99989796
    bl      emit_2x2
    b       .Lnext

.Lent_spiny_egg:
    mov     r3, #2
    tst     r9, #8
    orrne   r3, r3, #NES_OAM_FLIP_H
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0x95948F8E
    bl      emit_2x2
    b       .Lnext

.Lent_bullet:
    mov     r3, #3
    ldr     r0, [r4, #ENT_VEL_X]
    cmp     r0, #0
    orrle   r3, r3, #NES_OAM_FLIP_H
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xEAE9E8E7
    bl      emit_2x2
    b       .Lnext

.Lent_podoboo:
    mov     r3, #2
    ldr     r0, [r4, #ENT_VEL_Y]
    cmp     r0, #0
    orrgt   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    mov     r2, #0x64
    bl      emit_oam
    b       .Lnext

.Lent_platform:
    ldrb    r0, [r4, #ENT_SUBTYPE]
    push    {r8, r9}
    cmp     r0, #0x2B
    cmpne   r0, #0x2C
    moveq   r8, #4
    movne   r8, #6
    mov     r9, r10
    mov     r1, r11
    mov     r2, #0x5B
    mov     r3, #2
.Lplat_loop:
    ldr     r12, [r7]
    cmp     r12, #64
    bge     .Lplat_done
    mov     r0, r9
    bl      emit_oam
    add     r9, r9, #8
    subs    r8, r8, #1
    bne     .Lplat_loop
.Lplat_done:
    pop     {r8, r9}
    b       .Lnext

.Lent_spring:
    ldrb    r0, [r4, #ENT_SQUISHED]
    cmp     r0, #0
    movne   r2, #0x51
    moveq   r2, #0x50
    cmp     r0, #6
    movgt   r1, #4
    bgt     .Lspring_dy_ok
    cmp     r0, #0
    movne   r1, #8
    moveq   r1, #0
.Lspring_dy_ok:
    add     r1, r11, r1
    mov     r0, r10
    mov     r3, #2
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    b       .Lnext

.Lent_firebar:
    ldrb    r0, [r4, #ENT_SUBTYPE]
    ldrh    r1, [r4, #ENT_TIMER]
    lsr     r1, r1, #3
    cmp     r0, #0x1C
    cmpne   r0, #0x1E
    cmpne   r0, #0x20
    cmpne   r0, #0x22
    lsleq   r1, r1, #1                  @ spd = 2
    cmp     r0, #0x1D
    cmpne   r0, #0x1E
    cmpne   r0, #0x21
    cmpne   r0, #0x22
    rsbeq   r1, r1, #0                  @ dir = -1
    and     r1, r1, #15                 @ angle = (...) & 15
    push    {r4, r5, r8, r9}
    cmp     r0, #0x1F
    movhs   r8, #12
    movlo   r8, #6                      @ balls
    ldr     r12, =nes_s_sin16
    ldrsb   r5, [r12, r1]               @ s_sin16[angle]
    rsb     r5, r5, r5, lsl #3          @ s_sin16[angle] * 7
    add     r1, r1, #4
    and     r1, r1, #15
    ldrsb   r4, [r12, r1]               @ s_sin16[(angle + 4) & 15]
    rsb     r4, r4, r4, lsl #3          @ s_sin16[(angle + 4) & 15] * 7
    mov     r9, #0                      @ k = 0
    mov     r2, #0x64
    mov     r3, #2
.Lfb_loop:
    ldr     r12, [r7]
    cmp     r12, #64
    bge     .Lfb_done
    mul     r0, r9, r4                  @ s_sin16[(angle+4)&15] * 7 * k
    cmp     r0, #0
    addlt   r0, r0, #15
    add     r0, r10, r0, asr #4
    mul     r1, r9, r5                  @ s_sin16[angle] * 7 * k
    cmp     r1, #0
    addlt   r1, r1, #15
    add     r1, r11, r1, asr #4
    bl      emit_oam
    add     r9, r9, #1
    cmp     r9, r8
    blt     .Lfb_loop
.Lfb_done:
    pop     {r4, r5, r8, r9}
    b       .Lnext

.Lent_bowser:
    ldr     r12, [r7]
    cmp     r12, #48                    @ (*oam_idx + 16) <= 64
    bgt     .Lnext
    mov     r3, #1
    ldrb    r0, [r4, #ENT_FLIPPED]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_FLIP_V
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xC3C2C1C0
    bl      emit_2x2
    add     r0, r10, #16
    mov     r1, r11
    ldr     r2, =0xC7C6C5C4
    bl      emit_2x2
    mov     r0, r10
    add     r1, r11, #16
    ldr     r2, =0xCBCAC9C8
    bl      emit_2x2
    add     r0, r10, #16
    add     r1, r11, #16
    tst     r9, #8
    ldrne   r2, =0xF1F0C5CC
    ldreq   r2, =0xF3F2C5CC
    bl      emit_2x2
    b       .Lnext

.Lent_toad_peach:
    ldr     r12, [r7]
    cmp     r12, #58                    @ (*oam_idx + 6) <= 64
    bgt     .Lnext
    ldrb    r0, [r4, #ENT_SUBTYPE]
    cmp     r0, #0
    beq     .Ltoad
    mov     r0, r10
    sub     r1, r11, #8
    mov     r2, #0x7C
    mov     r3, #(2 | NES_OAM_FLIP_H)
    bl      emit_oam
    add     r0, r10, #8
    mov     r2, #0x7D
    bl      emit_oam
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xD2D38CD1
    bl      emit_2x2
    b       .Lnext
.Ltoad:
    mov     r0, r10
    sub     r1, r11, #8
    mov     r2, #0xCD
    mov     r3, #2
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_H
    bl      emit_oam
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xCFCE
    mov     r3, #2
    bl      emit_2x2_sym
    b       .Lnext

.Lent_star:
    mov     r3, r9, lsr #1
    and     r3, r3, #3
    ldrb    r0, [r4, #ENT_EMERGE]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_BEHIND_BG
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xE48D
    bl      emit_2x2_sym
    b       .Lnext

.Lent_mushroom:
    mov     r3, #2
    ldrb    r0, [r4, #ENT_EMERGE]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_BEHIND_BG
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0x79787776
    bl      emit_2x2
    b       .Lnext

.Lent_1up:
    mov     r3, #1
    ldrb    r0, [r4, #ENT_EMERGE]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_BEHIND_BG
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0x79787776
    bl      emit_2x2
    b       .Lnext

.Lent_fireflower:
    mov     r3, r9, lsr #1
    and     r3, r3, #3
    ldrb    r0, [r4, #ENT_EMERGE]
    cmp     r0, #0
    orrne   r3, r3, #NES_OAM_BEHIND_BG
    mov     r0, r10
    mov     r1, r11
    ldr     r2, =0xD9D6
    bl      emit_2x2_sym
    b       .Lnext

.Lent_vine:
    push    {r8, r9}
    mov     r8, #4
    mov     r9, r11                     @ vy = sy
    mov     r3, #(1 | NES_OAM_BEHIND_BG)
.Lvine_loop:
    ldr     r12, [r7]
    cmp     r12, #62                    @ (*oam_idx + 2) <= 64
    bgt     .Lvine_done
    cmp     r9, #32
    blt     .Lvine_skip
    mov     r0, r10
    mov     r1, r9
    mov     r2, #0xE0
    bl      emit_oam
    add     r1, r9, #8
    mov     r2, #0xE1
    bl      emit_oam
.Lvine_skip:
    sub     r9, r9, #16
    subs    r8, r8, #1
    bne     .Lvine_loop
.Lvine_done:
    pop     {r8, r9}
    b       .Lnext

.Lent_fireball:
    tst     r9, #2
    movne   r2, #0x64
    moveq   r2, #0x65
    mov     r0, r10
    mov     r1, r11
    mov     r3, #2
    bl      emit_oam
    b       .Lnext

.Lent_hammer:
    tst     r9, #4
    movne   r2, #0xD4
    moveq   r2, #0xD5
    mov     r0, r10
    mov     r1, r11
    mov     r3, #2
    bl      emit_oam
    b       .Lnext

.Lent_bowser_fire:
    tst     r9, #4
    movne   r2, #0xF4
    moveq   r2, #0xF5
    mov     r0, r10
    mov     r1, r11
    mov     r3, #2
    bl      emit_oam
    add     r0, r10, #8
    orr     r3, r3, #NES_OAM_FLIP_V
    bl      emit_oam
    b       .Lnext

.Lent_coin_pop:
    mov     r2, r9, lsr #1
    and     r2, r2, #3
    add     r2, r2, #0x60
    add     r0, r10, #4
    mov     r1, r11
    mov     r3, #2
    bl      emit_oam
    add     r1, r11, #8
    orr     r3, r3, #NES_OAM_FLIP_V
    bl      emit_oam
    b       .Lnext

.Lent_brick_debris:
    mov     r3, #3
    tst     r9, #4
    orrne   r3, r3, #NES_OAM_FLIP_H
    mov     r0, r10
    mov     r1, r11
    mov     r2, #0x84
    bl      emit_oam
    b       .Lnext

.Lent_score_popup:
    ldr     r12, [r7]
    cmp     r12, #61                    @ (*oam_idx + 3) <= 64
    bgt     .Lnext
    ldrb    r12, [r4, #ENT_SUBTYPE]
    cmp     r12, #11
    movhs   r0, #1
    movlo   r0, r12
    ldr     r1, =s_pop_l
    ldrb    r2, [r1, r0]
    mov     r0, r10
    mov     r1, r11
    mov     r3, #1
    bl      emit_oam
    ldrb    r12, [r4, #ENT_SUBTYPE]
    cmp     r12, #0
    moveq   r2, #0xFE
    movne   r2, #0xFB
    add     r0, r10, #8
    bl      emit_oam
    ldrb    r12, [r4, #ENT_SUBTYPE]
    cmp     r12, #6
    blo     .Lnext
    add     r0, r10, #12
    mov     r2, #0xFB
    bl      emit_oam

.Lnext:
    add     r4, r4, #ENT_SIZEOF
    add     r5, r5, #1
    b       .Lloop

.Ldone:
    add     sp, sp, #4
    pop     {r4-r11, pc}

    .ltorg

/* ----------------------------------------------------------------------------
 * Read-only lookup tables
 * -------------------------------------------------------------------------- */
    .section .rodata
    .align 2
s_pop_l:
    .byte   0xFD, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA
