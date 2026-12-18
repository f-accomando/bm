/*
 * nes_player_asm.S - Pure ARM32 (ARMv6) SMB1 Stage Loader & Gameplay Step
 *
 * 1:1 port of core/src/kernel/nes_ppu.c (`load_stage` and `game_state == 1`
 * gameplay loop) operating on .bss `nes_ctx`, `nes_ppu`, `nes_lvl`, `nes_ents`.
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ============================================================================
 * .rodata tables (from nes_ppu.c)
 * ============================================================================ */
    .section .rodata
    .align 2
s_demo_actions:
    .byte   0x01, 0x80, 0x02, 0x81, 0x41, 0x80, 0x01, 0x42
    .byte   0xC2, 0x02, 0x80, 0x41, 0xC1, 0x41, 0xC1, 0x01
    .byte   0xC1, 0x01, 0x02, 0x80, 0x00

    .align 2
s_demo_timings:
    .byte   0x9B, 0x10, 0x18, 0x05, 0x2C, 0x20, 0x24, 0x15
    .byte   0x5A, 0x10, 0x20, 0x28, 0x30, 0x20, 0x10, 0x80
    .byte   0x20, 0x30, 0x30, 0x01, 0xFF, 0x00

    .align 2
s_pal_vy:
    .word   -0x04CC, -0x04CC, -0x04CC, -0x0600, -0x0600
s_pal_ghold:
    .word    0x0030,  0x0030,  0x002D,  0x0038,  0x0038
s_pal_gfall:
    .word    0x00A8,  0x00A8,  0x0090,  0x00D0,  0x00D0

    .align 2
s_sfx_map:
    .byte   0, SFX_STOMP, SFX_KICK, SFX_POWERUP, SFX_1UP, SFX_BOWSER_FLAME, SFX_KICK

    .align 2
s_loop_world:
    .byte   3, 3, 6, 6, 6, 6, 6, 6, 7, 7, 7
    .align 2
s_loop_page:
    .byte   5, 9, 4, 5, 6, 8, 9, 10, 6, 11, 16
    .align 2
s_loop_ypos:
    .byte   0x40, 0xB0, 0xB0, 0x80, 0x40, 0x40, 0x80, 0x40, 0xF0, 0xF0, 0xF0

    .align 2
q_shimmer:
    .byte   0x27, 0x27, 0x27, 0x17, 0x07, 0x17

    .align 2
s_bump_dy:
    .byte   0, -1, -3, -5, -7, -7, -6, -4, -2, -1, 0

    .align 2
str_warp_welcome:
    .asciz  "WELCOME TO WARP ZONE!"
str_warp_432:
    .asciz  "4   3   2"
str_warp_876:
    .asciz  "8   7   6"
str_warp_5:
    .asciz  "5"

    .text
    .align 2

/* ============================================================================
 * nes_area_type_t nes_stage_load(int stage_idx, int reset_timer);
 *   r0 = stage_idx, r1 = reset_timer
 *   Updates nes_ctx[CTX_LAST_STREAMED_COL] = 17, nes_ctx[CTX_CUR_ATYPE] = atype,
 *   and (if reset_timer != 0) nes_ctx[CTX_TIMER_SEC]. Returns atype in r0.
 * ============================================================================ */
    .global nes_stage_load
    .type   nes_stage_load, %function
nes_stage_load:
    push    {r4-r11, lr}
    sub     sp, sp, #4              @ 9*4 + 4 = 40 (8-aligned)

    mov     r4, r0                  @ r4 = stage_idx
    mov     r5, r1                  @ r5 = reset_timer

    ldr     r2, =nes_stages_tbl
    add     r3, r2, r4, lsl #2
    ldrb    r6, [r3, #0]            @ r6 = world
    ldrb    r7, [r3, #2]            @ r7 = addr_idx

    ldr     r2, =smb_area_addrs
    ldrb    r8, [r2, r7]            @ r8 = code
    lsr     r9, r8, #5
    and     r9, r9, #3              @ r9 = atype
    and     r8, r8, #0x1F           @ r8 = aidx

    ldr     r2, =smb_area_h_ofs
    ldrb    r10, [r2, r9]
    add     r10, r10, r8            @ r10 = area_i

    ldr     r2, =smb_enemy_h_ofs
    ldrb    r11, [r2, r9]
    add     r11, r11, r8            @ r11 = enemy_i

    ldr     r0, =nes_ents
    strb    r6, [r0, #EMGR_BOWSER_WORLD]

    ldr     r0, =nes_lvl
    ldr     r2, =smb_all_areas
    ldr     r1, [r2, r10, lsl #2]
    mov     r2, r9
    bl      nes_level_decode_area

    ldr     r0, =nes_ppu
    ldr     r1, =nes_lvl
    mov     r2, r9
    bl      nes_ppu_set_area_palette

    ldr     r0, =nes_ents
    ldr     r2, =smb_all_enemies
    ldr     r1, [r2, r11, lsl #2]
    mov     r2, r9
    bl      nes_entities_init_stage

    ldr     r0, =nes_ents
    ldr     r1, =nes_lvl
    mov     r2, r4
    mov     r3, #0
    bl      nes_entities_spawn_pipe_piranhas

    mov     r6, #0                  @ c = 0..17
    ldr     r7, =nes_lvl
    ldr     r8, =nes_ppu
.Lsl_stream_loop:
    mov     r0, r7
    mov     r1, r8
    mov     r2, r6
    bl      nes_level_stream_col
    add     r6, r6, #1
    cmp     r6, #18
    blt     .Lsl_stream_loop

    ldr     r3, =nes_ctx
    mov     r0, #17
    str     r0, [r3, #CTX_LAST_STREAMED_COL]
    str     r9, [r3, #CTX_CUR_ATYPE]

    cmp     r5, #0
    beq     .Lsl_done
    add     r0, r7, #LVL_WIDTH_COLS
    ldrb    r1, [r0, #(LVL_TIMER_SETTING - LVL_WIDTH_COLS)]
    and     r1, r1, #3
    ldr     r2, =nes_stage_timers
    lsl     r1, r1, #1
    ldrh    r1, [r2, r1]
    str     r1, [r3, #CTX_TIMER_SEC]

.Lsl_done:
    mov     r0, r9
    add     sp, sp, #4
    pop     {r4-r11, pc}
    .ltorg


/* ============================================================================
 * Internal helper: render_blit_wait_frame
 *   Assumes r4 = &nes_ctx, r5 = fb, r6 = &nes_ppu.
 *   Renders frame, blits to fb, increments CTX_FRAME, waits PAL frame, returns 2.
 * ============================================================================ */
    .type   render_blit_wait_frame, %function
render_blit_wait_frame:
    push    {r7, lr}                @ 8-byte aligned
    mov     r0, r6
    ldr     r1, =nes_fb
    bl      nes_ppu_render_frame

    mov     r0, r5
    ldr     r1, =nes_fb
    mov     r2, #NES_SCREEN_W
    mov     r3, #NES_SCREEN_H
    bl      nes_blit_scaled_to_fb

    ldr     r0, [r4, #CTX_FRAME]
    add     r0, r0, #1
    str     r0, [r4, #CTX_FRAME]

    ldr     r7, =NES_PAL_FRAME_US
.Lrbw_wait:
    bl      timer_ticks
    ldr     r1, [r4, #CTX_T0]
    sub     r0, r0, r1
    cmp     r0, r7
    blo     .Lrbw_wait

    mov     r0, #2
    pop     {r7, pc}
    .ltorg


/* ============================================================================
 * Internal helper: enter_pre_stage_screen
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu.
 *   Resets checkpoint/pre_mode/pre_timer/time_up_flag, draws black screen + HUD,
 *   sets game_state = 6.
 * ============================================================================ */
    .type   enter_pre_stage_screen, %function
enter_pre_stage_screen:
    push    {r9, r10, r11, lr}
    sub     sp, sp, #16             @ 4*4 + 16 = 32 (8-aligned)

    mov     r0, #0
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_PRE_MODE]
    str     r0, [r4, #CTX_TIME_UP_FLAG]
    mov     r0, #126
    str     r0, [r4, #CTX_PRE_TIMER]

    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r9, [r1, #0]            @ world
    ldrb    r10, [r1, #1]           @ stage
    ldr     r0, [r4, #CTX_CUR_PLAYER]
    cmp     r0, #1
    moveq   r11, #1
    movne   r11, #0                 @ is_luigi

    str     r11, [sp, #0]
    mov     r0, #0
    str     r0, [sp, #4]
    mov     r0, r6
    mov     r1, r9
    mov     r2, r10
    ldr     r3, [r4, #CTX_LIVES]
    bl      nes_draw_black_screen

    str     r10, [sp, #0]
    ldr     r0, [r4, #CTX_TIMER_SEC]
    str     r0, [sp, #4]
    str     r11, [sp, #8]
    mov     r0, #1
    str     r0, [sp, #12]
    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    mov     r3, r9
    bl      nes_hud_update

    mov     r0, #6
    str     r0, [r4, #CTX_GAME_STATE]

    add     sp, sp, #16
    pop     {r9, r10, r11, pc}
    .ltorg


/* ============================================================================
 * Internal helper: stream_window_at_cam
 *   r0 = sc (starting column), assumes r4 = &nes_ctx, r6 = &nes_ppu, r7 = &nes_lvl.
 *   Streams cols [sc, min(sc+18, width_cols)), updates last_streamed_col & ppu.scroll_x.
 * ============================================================================ */
    .type   stream_window_at_cam, %function
stream_window_at_cam:
    push    {r9, r10, r11, lr}
    mov     r9, r0                  @ c = sc
    add     r10, r0, #18            @ limit = sc + 18
    add     r1, r7, #LVL_WIDTH_COLS
    ldr     r11, [r1]               @ width_cols
    cmp     r10, r11
    movgt   r10, r11

    sub     r11, r0, #0
    add     r11, r11, #17           @ sc + 17
.Lswac_loop:
    cmp     r9, r10
    bge     .Lswac_done
    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col
    add     r9, r9, #1
    b       .Lswac_loop
.Lswac_done:
    str     r11, [r4, #CTX_LAST_STREAMED_COL]
    ldr     r0, [r4, #CTX_CAM_X]
    ldr     r1, =511
    and     r0, r0, r1
    mov     r1, #PPU_SCROLL_X
    strh    r0, [r6, r1]
    pop     {r9, r10, r11, pc}
    .ltorg


/* ============================================================================
 * Internal helper: trigger_death_state
 *   r0 = death_is_pit (0 or 1), assumes r4 = &nes_ctx.
 *   Sets game_state = 4, clears sfx, silences BGM, resets music_step/timer.
 * ============================================================================ */
    .type   trigger_death_state, %function
trigger_death_state:
    push    {r9, lr}
    mov     r9, r0
    mov     r0, #4
    str     r0, [r4, #CTX_GAME_STATE]
    mov     r0, #0
    str     r0, [r4, #CTX_DEATH_TIMER]
    str     r9, [r4, #CTX_DEATH_IS_PIT]
    str     r0, [r4, #CTX_VEL_X]
    ldr     r1, [r4, #CTX_FRAME]
    str     r1, [r4, #CTX_DEATH_FREEZE_FRAME]
    cmp     r9, #0
    beq     .Ltds_hurt
    str     r0, [r4, #CTX_BUMP_TIMER]
    mov     r1, #((NES_SCREEN_H + 32) << 8)
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    b       .Ltds_audio
.Ltds_hurt:
    ldr     r1, =-0x0400
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
.Ltds_audio:
    add     r0, r4, #CTX_SFX
    mov     r1, #24
    bl      nes_memzero
    bl      nes_audio_silence_bgm
    mov     r0, #0
    str     r0, [r4, #CTX_MUSIC_STEP]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    mov     r0, #1
    pop     {r9, pc}
    .ltorg


/* ============================================================================
 * Internal helper: nes_player_pipe_slide
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu, r7 = &nes_lvl, r8 = &nes_ents.
 *   Returns r0 = 1 if game_state transitioned (skip rest of frame), else 0.
 * ============================================================================ */
    .type   nes_player_pipe_slide, %function
nes_player_pipe_slide:
    push    {r9, r10, r11, lr}

    ldr     r0, [r4, #CTX_PIPE_ANIM_SIDEWAYS]
    cmp     r0, #0
    beq     .Lpps_vert
    ldr     r1, [r4, #CTX_POS_X]
    add     r1, r1, #0x0080
    str     r1, [r4, #CTX_POS_X]
    b       .Lpps_zero_vel
.Lpps_vert:
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    add     r1, r1, #0x0100
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
.Lpps_zero_vel:
    mov     r0, #0
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]

    ldr     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    subs    r0, r0, #1
    str     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    bne     .Lpps_ret0

    ldr     r9, [r4, #CTX_PIPE_ANIM_COL]    @ p_col
    ldr     r10, [r4, #CTX_IN_SUBAREA]      @ in_subarea
    cmp     r10, #0
    bne     .Lpps_exit_subarea

    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r1, [r0, #(LVL_WARP_COL - LVL_WIDTH_COLS)]
    cmp     r1, #0
    blt     .Lpps_check_bonus
    cmp     r9, r1
    blt     .Lpps_check_bonus

    /* Warp Zone */
    ldr     r2, [r4, #CTX_STAGE_IDX]
    ldr     r3, =nes_stages_tbl
    add     r3, r3, r2, lsl #2
    ldrb    r2, [r3, #0]                    @ world
    cmp     r2, #1
    bne     .Lpps_warp_not_w1
    add     r0, r1, #5
    cmp     r9, r0
    movle   r3, #12
    ble     .Lpps_warp_set
    add     r0, r1, #9
    cmp     r9, r0
    movle   r3, #8
    movgt   r3, #4
    b       .Lpps_warp_set
.Lpps_warp_not_w1:
    ldr     r2, [r4, #CTX_CUR_ATYPE]
    cmp     r2, #AREA_OVERWORLD
    bne     .Lpps_warp_w5
    add     r0, r1, #5
    cmp     r9, r0
    movle   r3, #28
    ble     .Lpps_warp_set
    add     r0, r1, #9
    cmp     r9, r0
    movle   r3, #24
    movgt   r3, #20
    b       .Lpps_warp_set
.Lpps_warp_w5:
    mov     r3, #16
.Lpps_warp_set:
    str     r3, [r4, #CTX_STAGE_IDX]
    bl      enter_pre_stage_screen
    mov     r0, #1
    pop     {r9, r10, r11, pc}

.Lpps_check_bonus:
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r1, [r0]                        @ lvl.width_cols
    sub     r1, r1, #28
    ldr     r2, [r4, #CTX_STAGE_IDX]
    cmp     r9, r1
    blt     .Lpps_enter_bonus
    cmp     r2, #0
    bne     .Lpps_end_ug_advance

.Lpps_enter_bonus:
    mov     r0, #1
    str     r0, [r4, #CTX_IN_SUBAREA]
    cmp     r2, #0
    moveq   r0, #163
    addne   r0, r9, #64
    str     r0, [r4, #CTX_RETURN_COL]
    mov     r0, #AREA_UNDERGROUND
    str     r0, [r4, #CTX_CUR_ATYPE]

    mov     r0, r7
    ldr     r1, =smb_all_areas
    ldr     r1, [r1, #(27 * 4)]
    mov     r2, #AREA_UNDERGROUND
    bl      nes_level_decode_area

    mov     r0, r6
    mov     r1, r7
    mov     r2, #AREA_UNDERGROUND
    bl      nes_ppu_set_area_palette

    mov     r0, r8
    ldr     r1, =smb_all_enemies
    ldr     r1, [r1, #(30 * 4)]
    mov     r2, #AREA_UNDERGROUND
    bl      nes_entities_init_stage

    mov     r0, #0
    str     r0, [r4, #CTX_CAM_X]
    bl      stream_window_at_cam

    mov     r0, #0
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]

    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r0, [r0]
    lsl     r0, r0, #4
    sub     r0, r0, #NES_SCREEN_W
    cmp     r0, #0
    movlt   r0, #0
    str     r0, [r4, #CTX_MAX_SCROLL_X]

    mov     r0, #(32 << 8)
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(64 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    b       .Lpps_ret0

.Lpps_exit_subarea:
    mov     r0, #0
    str     r0, [r4, #CTX_IN_SUBAREA]
    ldr     r0, [r4, #CTX_STAGE_IDX]
    mov     r1, #0
    bl      nes_stage_load

    mov     r0, #0
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]

    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r1, [r0]                        @ width_cols
    lsl     r2, r1, #4
    sub     r2, r2, #NES_SCREEN_W
    cmp     r2, #0
    movlt   r2, #0
    str     r2, [r4, #CTX_MAX_SCROLL_X]

    ldr     r3, [r4, #CTX_RETURN_COL]
    sub     r0, r1, #6
    cmp     r3, r0
    subge   r3, r1, #12
    strge   r3, [r4, #CTX_RETURN_COL]

    cmp     r3, #7
    subgt   r0, r3, #7
    lslgt   r0, r0, #4
    movle   r0, #0
    cmp     r0, r2
    movgt   r0, r2
    str     r0, [r4, #CTX_CAM_X]

    mov     r9, r3
    asr     r0, r0, #4
    bl      stream_window_at_cam

    lsl     r0, r9, #12                     @ (return_col * 16) << 8
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(160 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    b       .Lpps_ret0

.Lpps_end_ug_advance:
    ldr     r0, [r4, #CTX_STAGE_IDX]
    add     r0, r0, #1
    and     r0, r0, #(NES_NUM_STAGES - 1)
    str     r0, [r4, #CTX_STAGE_IDX]
    bl      enter_pre_stage_screen
    mov     r0, #1
    pop     {r9, r10, r11, pc}

.Lpps_ret0:
    mov     r0, #0
    pop     {r9, r10, r11, pc}
    .ltorg


/* ============================================================================
 * Internal helper: nes_player_vine_climb
 *   Assumes r4 = &nes_ctx, r5 = fb, r6 = &nes_ppu, r7 = &nes_lvl, r8 = &nes_ents.
 *   Returns r0 = 2 if Cloud Heaven entered (rendered & waited), else 0.
 * ============================================================================ */
    .type   nes_player_vine_climb, %function
nes_player_vine_climb:
    push    {r9, lr}

    mov     r0, #0
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r0, [r4, #CTX_ON_GROUND]

    ldr     r1, [r4, #CTX_UP_HELD]
    cmp     r1, #0
    beq     .Lpvc_check_down
    ldr     r2, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    sub     r2, r2, #0x0100
    str     r2, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    b       .Lpvc_horiz
.Lpvc_check_down:
    ldr     r1, [r4, #CTX_DOWN_HELD]
    cmp     r1, #0
    beq     .Lpvc_horiz
    ldr     r2, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    add     r2, r2, #0x0140
    str     r2, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
.Lpvc_horiz:
    ldr     r1, [r4, #CTX_DIR]
    cmp     r1, #0
    beq     .Lpvc_jump
    ldr     r2, [r4, #CTX_POS_X]
    add     r2, r2, r1, lsl #7
    str     r2, [r4, #CTX_POS_X]

.Lpvc_jump:
    ldr     r0, [r4, #CTX_JUMP_EDGE]
    cmp     r0, #0
    beq     .Lpvc_check_cloud

    mov     r0, #0
    str     r0, [r4, #CTX_CLIMBING_VINE]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_JUMP_LATCH)]
    ldr     r0, =-0x0380
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    mov     r0, #0x0020
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_HOLD)]
    mov     r0, #0x0070
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_FALL)]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_JUMP
    bl      nes_sfx_trigger
    b       .Lpvc_ret0

.Lpvc_check_cloud:
    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r0, r0, #8
    cmp     r0, #36
    bge     .Lpvc_ret0

    mov     r0, #0
    str     r0, [r4, #CTX_CLIMBING_VINE]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r0, [r4, #CTX_CAM_X]
    str     r0, [r4, #CTX_MUSIC_STEP]
    mov     r0, #2
    str     r0, [r4, #CTX_IN_SUBAREA]
    ldr     r1, [r4, #CTX_POS_X]
    asr     r1, r1, #12
    add     r1, r1, #40
    str     r1, [r4, #CTX_RETURN_COL]
    mov     r0, #AREA_OVERWORLD
    str     r0, [r4, #CTX_CUR_ATYPE]

    mov     r0, r7
    ldr     r1, =smb_all_areas
    ldr     r1, [r1, #(14 * 4)]
    mov     r2, #AREA_OVERWORLD
    bl      nes_level_decode_area

    mov     r0, r6
    mov     r1, r7
    mov     r2, #AREA_OVERWORLD
    bl      nes_ppu_set_area_palette

    mov     r0, r8
    ldr     r1, =smb_all_enemies
    ldr     r1, [r1, #(14 * 4)]
    mov     r2, #AREA_OVERWORLD
    bl      nes_entities_init_stage

    mov     r0, #0
    bl      stream_window_at_cam

    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r0, [r0]
    lsl     r0, r0, #4
    sub     r0, r0, #NES_SCREEN_W
    cmp     r0, #0
    movlt   r0, #0
    str     r0, [r4, #CTX_MAX_SCROLL_X]

    mov     r0, #(48 << 8)
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(160 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

    bl      render_blit_wait_frame          @ returns r0 = 2
    pop     {r9, pc}

.Lpvc_ret0:
    mov     r0, #0
    pop     {r9, pc}
    .ltorg


/* ============================================================================
 * Internal helper: nes_player_move_and_collide(int is_water, int is_crouching, int move_dir)
 *   r0 = is_water, r1 = is_crouching, r2 = move_dir
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu, r7 = &nes_lvl, r8 = &nes_ents.
 *   Returns r0 = 1 if pit death triggered state transition, else 0.
 * ============================================================================ */
    .type   nes_player_move_and_collide, %function
nes_player_move_and_collide:
    push    {r9, r10, r11, lr}
    sub     sp, sp, #32             @ 4*4 + 32 = 48 (8-aligned)
    str     r0, [sp, #8]            @ [sp+8]  = is_water
    str     r1, [sp, #12]           @ [sp+12] = is_crouching
    str     r2, [sp, #16]           @ [sp+16] = move_dir

    /* Jump & Swim */
    ldr     r0, [r4, #CTX_JUMP_EDGE]
    cmp     r0, #0
    beq     .Lpmc_fireball
    ldr     r1, [r4, #CTX_ON_GROUND]
    ldr     r2, [sp, #8]            @ is_water
    orr     r1, r1, r2
    cmp     r1, #0
    beq     .Lpmc_fireball

    cmp     r2, #0
    beq     .Lpmc_land_jump
    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r0, r0, #8
    cmp     r0, #52
    bge     .Lpmc_swim_deep
    ldr     r0, =-0x0100
    mov     r1, #0x0004
    mov     r2, #0x0009
    b       .Lpmc_swim_set
.Lpmc_swim_deep:
    ldr     r0, =-0x0180
    mov     r1, #0x000D
    mov     r2, #0x000A
.Lpmc_swim_set:
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_GRAV_HOLD)]
    str     r2, [r4, #(CTX_MARIO_Y + PHYS_GRAV_FALL)]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_STOMP
    bl      nes_sfx_trigger
    b       .Lpmc_jump_done

.Lpmc_land_jump:
    ldr     r0, [r4, #CTX_VEL_X]
    cmp     r0, #0
    rsblt   r0, r0, #0              @ spd = abs(vel_x)
    mov     r1, #4
    cmp     r0, #0x0220
    movlt   r1, #3
    cmp     r0, #0x01D0
    movlt   r1, #2
    cmp     r0, #0x0120
    movlt   r1, #1
    cmp     r0, #0x00A0
    movlt   r1, #0

    ldr     r2, =s_pal_vy
    ldr     r0, [r2, r1, lsl #2]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    ldr     r2, =s_pal_ghold
    ldr     r0, [r2, r1, lsl #2]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_HOLD)]
    ldr     r2, =s_pal_gfall
    ldr     r0, [r2, r1, lsl #2]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_FALL)]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_JUMP
    bl      nes_sfx_trigger

.Lpmc_jump_done:
    mov     r0, #0
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_JUMP_LATCH)]
    str     r0, [r4, #CTX_ON_GROUND]

.Lpmc_fireball:
    ldr     r0, [r4, #CTX_FIRE_THROW_TIMER]
    cmp     r0, #0
    subgt   r0, r0, #1
    strgt   r0, [r4, #CTX_FIRE_THROW_TIMER]

    ldr     r0, [r4, #CTX_FIRE_EDGE]
    cmp     r0, #0
    beq     .Lpmc_move_x
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #2
    bne     .Lpmc_move_x
    ldr     r0, [sp, #12]           @ is_crouching
    cmp     r0, #0
    bne     .Lpmc_move_x
    mov     r0, r8
    bl      nes_entities_count_fireballs
    cmp     r0, #2
    bge     .Lpmc_move_x

    ldr     r1, [r4, #CTX_POS_X]
    asr     r1, r1, #8
    ldr     r3, [r4, #CTX_FACING_LEFT]
    cmp     r3, #0
    subne   r1, r1, #4
    addeq   r1, r1, #12
    ldr     r2, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r2, r2, #8
    sub     r2, r2, #8
    mov     r0, r8
    bl      nes_entities_spawn_fireball
    mov     r0, #8
    str     r0, [r4, #CTX_FIRE_THROW_TIMER]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_FIREBALL
    bl      nes_sfx_trigger

.Lpmc_move_x:
    ldr     r0, [r4, #CTX_RUN_HELD]
    ldr     r1, [r4, #CTX_RUN_HOLD_TIMER]
    cmp     r0, #0
    movne   r1, #10
    bne     .Lpmc_store_run
    cmp     r1, #0
    subgt   r1, r1, #1
.Lpmc_store_run:
    str     r1, [r4, #CTX_RUN_HOLD_TIMER]

    mov     r3, #0
    orr     r2, r0, r1
    cmp     r2, #0
    orrne   r3, r3, #1
    ldr     r2, [r4, #CTX_ON_GROUND]
    cmp     r2, #0
    orrne   r3, r3, #2
    ldr     r2, [sp, #8]            @ is_water
    cmp     r2, #0
    orrne   r3, r3, #4

    add     r0, r4, #CTX_POS_X
    add     r1, r4, #CTX_VEL_X
    ldr     r2, [sp, #16]           @ move_dir
    bl      nes_asm_player_move_x

    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r0, [r0]
    lsl     r0, r0, #4
    sub     r0, r0, #16
    lsl     r0, r0, #8              @ max_px
    ldr     r1, [r4, #CTX_POS_X]
    cmp     r1, r0
    strgt   r0, [r4, #CTX_POS_X]
    movgt   r0, #0
    strgt   r0, [r4, #CTX_VEL_X]

    /* Horizontal tile collision */
    ldr     r9, [r4, #CTX_POS_X]
    asr     r9, r9, #8              @ px
    ldr     r10, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r10, r10, #8            @ py
    ldr     r0, [r4, #CTX_IS_BIG]
    ldr     r1, [sp, #12]           @ is_crouching
    cmp     r0, #0
    cmpeq   r1, #0                  @ wait: tall = is_big && !is_crouching
    mov     r2, #0
    cmp     r0, #0
    beq     .Lpmc_tall_set
    cmp     r1, #0
    moveq   r2, #1
.Lpmc_tall_set:
    str     r2, [sp, #20]           @ [sp+20] = tall

    cmp     r2, #0
    subne   r0, r10, #44            @ py - 12 - 32
    subeq   r0, r10, #30            @ py + 2 - 32
    asr     r0, r0, #4              @ r_top
    str     r0, [sp, #24]
    sub     r0, r10, #30
    asr     r10, r0, #4             @ r10 = r_mid
    add     r0, r0, #12             @ py + 14 - 32
    asr     r11, r0, #4             @ r11 = r_bot

    ldr     r0, [r4, #CTX_VEL_X]
    cmp     r0, #0
    beq     .Lpmc_gravity
    blt     .Lpmc_wall_left

    add     r0, r9, #13
    asr     r9, r0, #4              @ c_right
    mov     r0, r7
    mov     r1, r9
    ldr     r2, [sp, #24]
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Lpmc_hit_right
    mov     r0, r7
    mov     r1, r9
    mov     r2, r10
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Lpmc_hit_right
    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Lpmc_gravity
.Lpmc_hit_right:
    lsl     r0, r9, #4
    sub     r0, r0, #14
    lsl     r0, r0, #8
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #0
    str     r0, [r4, #CTX_VEL_X]
    b       .Lpmc_gravity

.Lpmc_wall_left:
    add     r0, r9, #2
    asr     r9, r0, #4              @ c_left
    mov     r0, r7
    mov     r1, r9
    ldr     r2, [sp, #24]
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Lpmc_hit_left
    mov     r0, r7
    mov     r1, r9
    mov     r2, r10
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Lpmc_hit_left
    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Lpmc_gravity
.Lpmc_hit_left:
    add     r0, r9, #1
    lsl     r0, r0, #4
    sub     r0, r0, #2
    lsl     r0, r0, #8
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #0
    str     r0, [r4, #CTX_VEL_X]

.Lpmc_gravity:
    add     r0, r4, #CTX_MARIO_Y
    ldr     r1, [r4, #CTX_JUMP_HELD]
    bl      nes_asm_player_apply_gravity

    ldr     r0, [sp, #8]            @ is_water
    cmp     r0, #0
    beq     .Lpmc_vert_setup
    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r1, r0, #8
    cmp     r1, #40
    bge     .Lpmc_water_vy
    mov     r0, #(40 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    cmp     r1, #0
    movlt   r1, #0
    strlt   r1, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
.Lpmc_water_vy:
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    cmp     r1, #0x0180
    movgt   r1, #0x0180
    strgt   r1, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]

.Lpmc_vert_setup:
    mov     r0, #0
    str     r0, [r4, #CTX_ON_GROUND]

    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #8              @ px
    str     r0, [sp, #20]           @ [sp+20] = px
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r1, r1, #8              @ py
    str     r1, [sp, #24]           @ [sp+24] = py
    add     r2, r0, #3
    asr     r9, r2, #4              @ r9 = c_l
    add     r2, r0, #12
    asr     r10, r2, #4             @ r10 = c_r

    /* Coin pickup loop */
    ldr     r2, [r4, #CTX_IS_BIG]
    ldr     r3, [sp, #12]           @ is_crouching
    mov     r0, #0
    cmp     r2, #0
    beq     .Lpmc_cr_set
    cmp     r3, #0
    moveq   r0, #1                  @ tall
.Lpmc_cr_set:
    cmp     r0, #0
    subne   r2, r1, #44
    subeq   r2, r1, #30
    asr     r11, r2, #4             @ r11 = r (cr_top)
    sub     r2, r1, #18             @ py + 14 - 32
    asr     r2, r2, #4
    str     r2, [sp, #28]           @ [sp+28] = cr_bot

.Lpmc_coin_r_loop:
    ldr     r0, [sp, #28]
    cmp     r11, r0
    bgt     .Lpmc_vert_check
    cmp     r11, #0
    blt     .Lpmc_coin_r_next
    cmp     r11, #NES_LEVEL_ROWS
    bge     .Lpmc_coin_r_next

    mov     r0, r9                  @ c = c_l
.Lpmc_coin_c_loop:
    cmp     r0, r10
    bgt     .Lpmc_coin_r_next
    cmp     r0, #0
    blt     .Lpmc_coin_c_next
    add     r1, r7, #LVL_WIDTH_COLS
    ldr     r1, [r1]
    cmp     r0, r1
    bge     .Lpmc_coin_c_next

    add     r2, r7, r11, lsl #9
    add     r2, r2, r0
    add     r2, r2, #LVL_META
    ldrb    r3, [r2]
    cmp     r3, #META_COIN
    bne     .Lpmc_coin_c_next

    str     r0, [sp, #4]            @ save c across calls
    mov     r1, #META_NONE
    str     r1, [sp, #0]
    mov     r1, r0
    mov     r0, r7
    mov     r2, r11
    mov     r3, #MT_SMB_EMPTY
    bl      nes_level_set_tile

    mov     r0, r7
    mov     r1, r6
    ldr     r2, [sp, #4]
    bl      nes_level_stream_col

    ldr     r0, [r4, #CTX_COINS]
    add     r0, r0, #1
    str     r0, [r4, #CTX_COINS]
    ldr     r1, [r4, #CTX_STAGE_COINS]
    add     r1, r1, #1
    str     r1, [r4, #CTX_STAGE_COINS]
    ldr     r1, [r4, #CTX_SCORE]
    add     r1, r1, #200
    str     r1, [r4, #CTX_SCORE]

    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_COIN
    bl      nes_sfx_trigger

    ldr     r0, [r4, #CTX_COINS]
    cmp     r0, #100
    blo     .Lpmc_coin_c_restore
    sub     r0, r0, #100
    str     r0, [r4, #CTX_COINS]
    ldr     r0, [r4, #CTX_LIVES]
    add     r0, r0, #1
    str     r0, [r4, #CTX_LIVES]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_1UP
    bl      nes_sfx_trigger

.Lpmc_coin_c_restore:
    ldr     r0, [sp, #4]
.Lpmc_coin_c_next:
    add     r0, r0, #1
    b       .Lpmc_coin_c_loop

.Lpmc_coin_r_next:
    add     r11, r11, #1
    b       .Lpmc_coin_r_loop

.Lpmc_vert_check:
    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    cmp     r0, #0
    blt     .Lpmc_jump_up

    /* Falling: r_foot = (py + 16 - 32) >> 4 */
    ldr     r0, [sp, #24]           @ py
    sub     r0, r0, #16
    asr     r11, r0, #4             @ r11 = r_foot

    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Lpmc_landed
    mov     r0, r7
    mov     r1, r10
    mov     r2, r11
    bl      nes_level_is_solid
    cmp     r0, #0
    beq     .Lpmc_check_pit

.Lpmc_landed:
    mov     r3, #0                  @ on_spring = 0
    cmp     r11, #0
    blt     .Lpmc_snap_y
    cmp     r11, #NES_LEVEL_ROWS
    bge     .Lpmc_snap_y
    add     r0, r7, r11, lsl #9
    add     r0, r0, #LVL_META
    cmp     r9, #0
    blt     .Lpmc_chk_spring_r
    ldrb    r1, [r0, r9]
    cmp     r1, #META_SPRING
    moveq   r3, #1
.Lpmc_chk_spring_r:
    cmp     r10, #0
    blt     .Lpmc_snap_y
    ldrb    r1, [r0, r10]
    cmp     r1, #META_SPRING
    moveq   r3, #1

.Lpmc_snap_y:
    lsl     r0, r11, #4
    add     r0, r0, #16             @ (r_foot * 16 + 32) - 16
    lsl     r0, r0, #8
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

    cmp     r3, #0
    beq     .Lpmc_land_solid
    ldr     r0, [r4, #CTX_JUMP_HELD]
    cmp     r0, #0
    ldrne   r1, =-0x0680
    ldreq   r1, =-0x0480
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    mov     r1, #0x0020
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_GRAV_HOLD)]
    mov     r1, #0x0070
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_GRAV_FALL)]
    moveq   r1, #1
    movne   r1, #0
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_JUMP_LATCH)]
    mov     r1, #0
    str     r1, [r4, #CTX_ON_GROUND]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_JUMP
    bl      nes_sfx_trigger
    b       .Lpmc_ret0

.Lpmc_land_solid:
    mov     r0, #0
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    mov     r0, #1
    str     r0, [r4, #CTX_ON_GROUND]
    b       .Lpmc_ret0

.Lpmc_check_pit:
    ldr     r0, [sp, #24]           @ py
    cmp     r0, #NES_SCREEN_H
    blt     .Lpmc_ret0

    ldr     r0, [r4, #CTX_IN_SUBAREA]
    cmp     r0, #2
    bne     .Lpmc_pit_death

    /* Fall off Cloud Heaven -> return forward into stage */
    mov     r0, #0
    str     r0, [r4, #CTX_IN_SUBAREA]
    ldr     r0, [r4, #CTX_STAGE_IDX]
    mov     r1, #0
    bl      nes_stage_load

    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r1, [r0]                @ width_cols
    lsl     r2, r1, #4
    sub     r2, r2, #NES_SCREEN_W
    cmp     r2, #0
    movlt   r2, #0
    str     r2, [r4, #CTX_MAX_SCROLL_X]

    ldr     r9, [r4, #CTX_RETURN_COL]
    sub     r0, r1, #6
    cmp     r9, r0
    subge   r9, r1, #12
    strge   r9, [r4, #CTX_RETURN_COL]

    cmp     r9, #4
    subgt   r0, r9, #4
    lslgt   r0, r0, #4
    movle   r0, #0
    cmp     r0, r2
    movgt   r0, r2
    str     r0, [r4, #CTX_CAM_X]

    asr     r0, r0, #4
    bl      stream_window_at_cam

    lsl     r0, r9, #12
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(40 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    mov     r0, #0
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r0, [r4, #CTX_MUSIC_STEP]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    b       .Lpmc_ret0

.Lpmc_pit_death:
    mov     r0, #1
    bl      trigger_death_state
    add     sp, sp, #32
    pop     {r9, r10, r11, pc}

.Lpmc_jump_up:
    /* Jumping up: head_py = (is_big && !is_crouching) ? (py - 16) : py */
    ldr     r0, [sp, #24]           @ py
    ldr     r1, [r4, #CTX_IS_BIG]
    ldr     r2, [sp, #12]           @ is_crouching
    cmp     r1, #0
    beq     .Lpmc_head_set
    cmp     r2, #0
    subeq   r0, r0, #16
.Lpmc_head_set:
    sub     r0, r0, #32
    asr     r11, r0, #4             @ r11 = r_head

    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    bl      nes_level_is_bumpable
    str     r0, [sp, #28]           @ [sp+28] = hit_l

    mov     r0, r7
    mov     r1, r10
    mov     r2, r11
    bl      nes_level_is_bumpable
    mov     r3, r0                  @ r3 = hit_r
    ldr     r2, [sp, #28]           @ r2 = hit_l
    ldr     r0, [sp, #20]           @ px

    cmp     r2, #0
    beq     .Lpmc_chk_slide_r
    cmp     r3, #0
    bne     .Lpmc_pick_hit_col
    add     r1, r0, #3
    and     r1, r1, #15
    cmp     r1, #13
    blt     .Lpmc_pick_hit_col
    add     r1, r9, #1
    lsl     r1, r1, #4
    sub     r1, r1, #2
    lsl     r1, r1, #8
    str     r1, [r4, #CTX_POS_X]
    mov     r2, #0
    b       .Lpmc_pick_hit_col

.Lpmc_chk_slide_r:
    cmp     r3, #0
    beq     .Lpmc_pick_hit_col
    add     r1, r0, #12
    and     r1, r1, #15
    cmp     r1, #2
    bgt     .Lpmc_pick_hit_col
    lsl     r1, r10, #4
    sub     r1, r1, #14
    lsl     r1, r1, #8
    str     r1, [r4, #CTX_POS_X]
    mov     r3, #0

.Lpmc_pick_hit_col:
    cmp     r2, #0
    movne   r9, r9                  @ hit_col = c_l
    bne     .Lpmc_have_hit
    cmp     r3, #0
    movne   r9, r10                 @ hit_col = c_r
    bne     .Lpmc_have_hit
    b       .Lpmc_ret0

.Lpmc_have_hit:
    cmp     r9, #0
    blt     .Lpmc_ret0
    cmp     r11, #0
    blt     .Lpmc_ret0
    cmp     r11, #NES_LEVEL_ROWS
    bge     .Lpmc_ret0

    add     r0, r7, r11, lsl #9
    add     r0, r0, r9
    add     r0, r0, #LVL_META
    ldrb    r10, [r0]               @ r10 = tag

    /* Cancel active bump animation if bumping another block */
    cmp     r10, #META_BRICK_10COIN
    cmpne   r10, #META_BRICK_VINE
    cmpne   r10, #META_QBLOCK_COIN
    cmpne   r10, #META_QBLOCK_MUSH
    cmpne   r10, #META_HIDDEN_COIN
    cmpne   r10, #META_HIDDEN_1UP
    cmpne   r10, #META_BRICK_MUSH
    cmpne   r10, #META_BRICK_STAR
    cmpne   r10, #META_BRICK_1UP
    beq     .Lpmc_do_cancel_bump
    cmp     r10, #META_BRICK
    bne     .Lpmc_dispatch_tag
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    bne     .Lpmc_dispatch_tag
.Lpmc_do_cancel_bump:
    ldr     r0, [r4, #CTX_BUMP_TIMER]
    cmp     r0, #0
    ble     .Lpmc_dispatch_tag
    ldr     r1, [r4, #CTX_BUMP_COL]
    ldr     r2, [r4, #CTX_BUMP_ROW]
    add     r0, r7, r2, lsl #9
    add     r0, r0, r1
    add     r0, r0, #LVL_META
    ldrb    r0, [r0]
    str     r0, [sp, #0]
    ldrb    r3, [r4, #CTX_BUMP_MT]
    mov     r0, r7
    bl      nes_level_set_tile
    mov     r0, r7
    mov     r1, r6
    ldr     r2, [r4, #CTX_BUMP_COL]
    bl      nes_level_stream_col
    mov     r0, #0
    str     r0, [r4, #CTX_BUMP_TIMER]

.Lpmc_dispatch_tag:
    cmp     r10, #META_BRICK_10COIN
    beq     .Lpmc_tag_10coin
    cmp     r10, #META_BRICK_VINE
    beq     .Lpmc_tag_vine
    cmp     r10, #META_QBLOCK_COIN
    cmpne   r10, #META_QBLOCK_MUSH
    cmpne   r10, #META_HIDDEN_COIN
    cmpne   r10, #META_HIDDEN_1UP
    cmpne   r10, #META_BRICK_MUSH
    cmpne   r10, #META_BRICK_STAR
    cmpne   r10, #META_BRICK_1UP
    beq     .Lpmc_tag_item_block
    cmp     r10, #META_BRICK
    beq     .Lpmc_tag_brick

    /* Default solid bump */
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_BUMP
    bl      nes_sfx_trigger
    b       .Lpmc_after_tag

.Lpmc_tag_10coin:
    ldr     r0, [r4, #CTX_ACTIVE_COIN_COL]
    ldr     r1, [r4, #CTX_ACTIVE_COIN_ROW]
    cmp     r0, r9
    cmpeq   r1, r11
    beq     .Lpmc_10c_active
    str     r9, [r4, #CTX_ACTIVE_COIN_COL]
    str     r11, [r4, #CTX_ACTIVE_COIN_ROW]
    mov     r0, #198
    str     r0, [r4, #CTX_COIN_BLOCK_TIMER]
.Lpmc_10c_active:
    str     r9, [r4, #CTX_BUMP_COL]
    str     r11, [r4, #CTX_BUMP_ROW]
    mov     r0, #10
    str     r0, [r4, #CTX_BUMP_TIMER]
    ldr     r0, [r4, #CTX_COIN_BLOCK_TIMER]
    cmp     r0, #0
    ble     .Lpmc_10c_exhausted
    add     r0, r7, r11, lsl #9
    add     r0, r0, r9
    ldrb    r1, [r0]
    strb    r1, [r4, #CTX_BUMP_MT]
    mov     r1, #0
    str     r1, [r4, #CTX_BUMP_IS_USED]
    mov     r1, #MT_SMB_EMPTY
    strb    r1, [r0]
    b       .Lpmc_10c_spawn
.Lpmc_10c_exhausted:
    mov     r0, #MT_SMB_USED_BLOCK
    strb    r0, [r4, #CTX_BUMP_MT]
    mov     r0, #1
    str     r0, [r4, #CTX_BUMP_IS_USED]
    mov     r0, #META_NONE
    str     r0, [sp, #0]
    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    mov     r3, #MT_SMB_EMPTY
    bl      nes_level_set_tile
    mvn     r0, #0
    str     r0, [r4, #CTX_ACTIVE_COIN_COL]
.Lpmc_10c_spawn:
    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col

    add     r0, r4, #CTX_LIVES
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    add     r3, r4, #CTX_SCORE
    bl      nes_entities_on_block_bump

    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    mov     r3, #0
    bl      nes_entities_spawn_powerup

    ldr     r0, [r4, #CTX_COINS]
    add     r0, r0, #1
    str     r0, [r4, #CTX_COINS]
    ldr     r0, [r4, #CTX_STAGE_COINS]
    add     r0, r0, #1
    str     r0, [r4, #CTX_STAGE_COINS]
    ldr     r0, [r4, #CTX_SCORE]
    add     r0, r0, #200
    str     r0, [r4, #CTX_SCORE]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_COIN
    bl      nes_sfx_trigger
    b       .Lpmc_after_tag

.Lpmc_tag_vine:
    str     r9, [r4, #CTX_BUMP_COL]
    str     r11, [r4, #CTX_BUMP_ROW]
    mov     r0, #10
    str     r0, [r4, #CTX_BUMP_TIMER]
    mov     r0, #MT_SMB_USED_BLOCK
    strb    r0, [r4, #CTX_BUMP_MT]
    mov     r0, #1
    str     r0, [r4, #CTX_BUMP_IS_USED]

    mov     r0, #META_NONE
    str     r0, [sp, #0]
    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    mov     r3, #MT_SMB_EMPTY
    bl      nes_level_set_tile

    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col

    add     r0, r4, #CTX_LIVES
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    add     r3, r4, #CTX_SCORE
    bl      nes_entities_on_block_bump

    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    bl      nes_entities_spawn_vine

    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_SPROUT
    bl      nes_sfx_trigger
    b       .Lpmc_after_tag

.Lpmc_tag_item_block:
    str     r9, [r4, #CTX_BUMP_COL]
    str     r11, [r4, #CTX_BUMP_ROW]
    mov     r0, #10
    str     r0, [r4, #CTX_BUMP_TIMER]
    mov     r0, #MT_SMB_USED_BLOCK
    strb    r0, [r4, #CTX_BUMP_MT]
    mov     r0, #1
    str     r0, [r4, #CTX_BUMP_IS_USED]

    mov     r0, #META_NONE
    str     r0, [sp, #0]
    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    mov     r3, #MT_SMB_EMPTY
    bl      nes_level_set_tile

    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col

    add     r0, r4, #CTX_LIVES
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    add     r3, r4, #CTX_SCORE
    bl      nes_entities_on_block_bump

    mov     r3, #0                  @ pkind = 0
    cmp     r10, #META_QBLOCK_MUSH
    cmpne   r10, #META_BRICK_MUSH
    bne     .Lpmc_chk_star
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #1
    movge   r3, #2
    movlt   r3, #1
    b       .Lpmc_spawn_pu
.Lpmc_chk_star:
    cmp     r10, #META_BRICK_STAR
    moveq   r3, #3
    beq     .Lpmc_spawn_pu
    cmp     r10, #META_HIDDEN_1UP
    cmpne   r10, #META_BRICK_1UP
    moveq   r3, #4
.Lpmc_spawn_pu:
    str     r3, [sp, #28]
    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    bl      nes_entities_spawn_powerup

    ldr     r3, [sp, #28]
    cmp     r3, #0
    bne     .Lpmc_pu_sprout
    ldr     r0, [r4, #CTX_COINS]
    add     r0, r0, #1
    str     r0, [r4, #CTX_COINS]
    ldr     r0, [r4, #CTX_STAGE_COINS]
    add     r0, r0, #1
    str     r0, [r4, #CTX_STAGE_COINS]
    ldr     r0, [r4, #CTX_SCORE]
    add     r0, r0, #200
    str     r0, [r4, #CTX_SCORE]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_COIN
    bl      nes_sfx_trigger
    b       .Lpmc_after_tag
.Lpmc_pu_sprout:
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_SPROUT
    bl      nes_sfx_trigger
    b       .Lpmc_after_tag

.Lpmc_tag_brick:
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    beq     .Lpmc_brick_small

    mov     r0, #META_NONE
    str     r0, [sp, #0]
    mov     r0, r7
    mov     r1, r9
    mov     r2, r11
    mov     r3, #MT_SMB_EMPTY
    bl      nes_level_set_tile

    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col

    add     r0, r4, #CTX_LIVES
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    add     r3, r4, #CTX_SCORE
    bl      nes_entities_on_block_bump

    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    bl      nes_entities_spawn_brick_debris

    ldr     r0, [r4, #CTX_SCORE]
    add     r0, r0, #50
    str     r0, [r4, #CTX_SCORE]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_BRICK
    bl      nes_sfx_trigger
    b       .Lpmc_after_tag

.Lpmc_brick_small:
    str     r9, [r4, #CTX_BUMP_COL]
    str     r11, [r4, #CTX_BUMP_ROW]
    mov     r0, #10
    str     r0, [r4, #CTX_BUMP_TIMER]
    add     r0, r7, r11, lsl #9
    add     r0, r0, r9
    ldrb    r1, [r0]
    strb    r1, [r4, #CTX_BUMP_MT]
    mov     r1, #0
    str     r1, [r4, #CTX_BUMP_IS_USED]
    mov     r1, #MT_SMB_EMPTY
    strb    r1, [r0]

    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col

    add     r0, r4, #CTX_LIVES
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r9
    mov     r2, r11
    add     r3, r4, #CTX_SCORE
    bl      nes_entities_on_block_bump

    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_BUMP
    bl      nes_sfx_trigger

.Lpmc_after_tag:
    ldr     r0, [r4, #CTX_COINS]
    cmp     r0, #100
    blo     .Lpmc_snap_head
    sub     r0, r0, #100
    str     r0, [r4, #CTX_COINS]
    ldr     r0, [r4, #CTX_LIVES]
    add     r0, r0, #1
    str     r0, [r4, #CTX_LIVES]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_1UP
    bl      nes_sfx_trigger

.Lpmc_snap_head:
    add     r0, r11, #1
    lsl     r0, r0, #4
    add     r0, r0, #32
    ldr     r1, [r4, #CTX_IS_BIG]
    ldr     r2, [sp, #12]           @ is_crouching
    cmp     r1, #0
    beq     .Lpmc_snap_head_store
    cmp     r2, #0
    addeq   r0, r0, #16
.Lpmc_snap_head_store:
    lsl     r0, r0, #8
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    mov     r0, #0
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]

.Lpmc_ret0:
    mov     r0, #0
    add     sp, sp, #32
    pop     {r9, r10, r11, pc}
    .ltorg


/* ============================================================================
 * Internal helper: nes_player_world_events(int is_crouching)
 *   r0 = is_crouching
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu, r7 = &nes_lvl, r8 = &nes_ents.
 *   Returns r0 = 1 if state transitioned (death or castle clear), else 0.
 * ============================================================================ */
    .type   nes_player_world_events, %function
nes_player_world_events:
    push    {r9, r10, r11, lr}
    sub     sp, sp, #64             @ 4*4 + 64 = 80 (8-aligned); 0..44 outgoing args, 48=player_hurt, 52=sfx_event, 56=is_crouching, 60=prev_is_big
    str     r0, [sp, #56]

    /* Enterable pipe / Sideways Reverse-L pipe */
    ldr     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    cmp     r0, #0
    bne     .Lpwe_entities
    ldr     r0, [r4, #CTX_ON_GROUND]
    cmp     r0, #0
    beq     .Lpwe_entities
    ldr     r0, [r4, #CTX_CLIMBING_VINE]
    cmp     r0, #0
    bne     .Lpwe_entities

    ldr     r0, [r4, #CTX_DOWN_HELD]
    ldr     r1, [r4, #CTX_DIR]
    cmp     r0, #0
    bne     .Lpwe_chk_pipe
    cmp     r1, #0
    ble     .Lpwe_entities

.Lpwe_chk_pipe:
    mvn     r9, #0                  @ p_col = -1
    mvn     r10, #0                 @ p_row = -1
    mov     r11, #0                 @ p_side = 0
    add     r2, r7, #LVL_WIDTH_COLS
    ldr     r3, [r2]                @ width_cols

    cmp     r0, #0
    beq     .Lpwe_chk_side_pipe
    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #8
    add     r0, r0, #8
    asr     r0, r0, #4              @ c
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r1, r1, #8
    sub     r1, r1, #16             @ +16 - 32
    asr     r1, r1, #4              @ r
    cmp     r1, #0
    blt     .Lpwe_chk_side_pipe
    cmp     r1, #NES_LEVEL_ROWS
    bge     .Lpwe_chk_side_pipe
    cmp     r0, #0
    blt     .Lpwe_chk_side_pipe
    cmp     r0, r3
    bge     .Lpwe_chk_side_pipe

    add     r2, r7, r1, lsl #9
    add     r2, r2, r0
    add     r12, r2, #LVL_META
    ldrb    r12, [r12]
    cmp     r12, #META_PIPE_ENTER
    bne     .Lpwe_chk_side_pipe
    ldrb    r12, [r2]
    cmp     r12, #MT_SMB_PIPE_TOP_L
    cmpne   r12, #MT_SMB_PIPE_TOP_R
    bne     .Lpwe_chk_side_pipe
    mov     r9, r0
    mov     r10, r1
    mov     r11, #0

.Lpwe_chk_side_pipe:
    cmp     r9, #0
    bge     .Lpwe_pipe_trigger
    ldr     r0, [r4, #CTX_DIR]
    cmp     r0, #0
    ble     .Lpwe_entities
    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #8
    add     r0, r0, #16
    asr     r0, r0, #4              @ c
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r1, r1, #8
    sub     r1, r1, #24             @ +8 - 32
    asr     r1, r1, #4              @ r
    cmp     r1, #0
    blt     .Lpwe_entities
    cmp     r1, #NES_LEVEL_ROWS
    bge     .Lpwe_entities
    cmp     r0, #0
    blt     .Lpwe_entities
    cmp     r0, r3
    bge     .Lpwe_entities

    add     r2, r7, r1, lsl #9
    add     r2, r2, r0
    add     r12, r2, #LVL_META
    ldrb    r12, [r12]
    cmp     r12, #META_PIPE_ENTER
    bne     .Lpwe_entities
    ldrb    r12, [r2]
    cmp     r12, #MT_SMB_SIDE_PIPE_L
    cmpne   r12, #MT_SMB_LPIPE_TOP_R
    bne     .Lpwe_entities
    mov     r9, r0
    mov     r10, r1
    mov     r11, #1

.Lpwe_pipe_trigger:
    cmp     r9, #0
    blt     .Lpwe_entities
    cmp     r10, #0
    blt     .Lpwe_entities
    mov     r0, #0
    str     r0, [r4, #CTX_BUMP_TIMER]
    mov     r0, #32
    str     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    str     r11, [r4, #CTX_PIPE_ANIM_SIDEWAYS]
    str     r9, [r4, #CTX_PIPE_ANIM_COL]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_PIPE_SHRINK
    bl      nes_sfx_trigger

.Lpwe_entities:
    mov     r0, r8
    mov     r1, r7
    ldr     r2, [r4, #CTX_CAM_X]
    ldr     r3, [r4, #CTX_POS_X]
    bl      nes_entities_update_cannons

    mov     r0, #0
    str     r0, [sp, #48]           @ player_hurt = 0
    str     r0, [sp, #52]           @ sfx_event = 0
    ldr     r0, [r4, #CTX_IS_BIG]
    str     r0, [sp, #60]           @ prev_is_big

    ldr     r0, [r4, #CTX_STAR_TIMER]
    cmp     r0, #0
    subgt   r0, r0, #1
    strgt   r0, [r4, #CTX_STAR_TIMER]

    ldr     r0, [r4, #CTX_JUMP_HELD]
    cmp     r0, #0
    movne   r0, #1
    strb    r0, [r8, #EMGR_JUMP_HELD]

    add     r0, r4, #(CTX_MARIO_Y + PHYS_POS_Y)
    str     r0, [sp, #0]
    add     r0, r4, #(CTX_MARIO_Y + PHYS_VEL_Y)
    str     r0, [sp, #4]
    add     r0, r4, #CTX_ON_GROUND
    str     r0, [sp, #8]
    add     r0, r4, #CTX_IS_BIG
    str     r0, [sp, #12]
    ldr     r0, [sp, #56]           @ is_crouching
    str     r0, [sp, #16]
    add     r0, r4, #CTX_STAR_TIMER
    str     r0, [sp, #20]
    add     r0, r4, #CTX_SCORE
    str     r0, [sp, #24]
    add     r0, r4, #CTX_COINS
    str     r0, [sp, #28]
    add     r0, r4, #CTX_LIVES
    str     r0, [sp, #32]
    add     r0, sp, #48             @ &player_hurt
    str     r0, [sp, #36]
    add     r0, r4, #CTX_CLIMBING_VINE
    str     r0, [sp, #40]
    add     r0, sp, #52             @ &sfx_event
    str     r0, [sp, #44]

    mov     r0, r8
    mov     r1, r7
    ldr     r2, [r4, #CTX_CAM_X]
    add     r3, r4, #CTX_POS_X
    bl      nes_entities_update

    ldrb    r0, [sp, #52]           @ sfx_event
    cmp     r0, #0
    beq     .Lpwe_chk_grow
    cmp     r0, #6
    bhi     .Lpwe_chk_grow
    ldr     r1, =s_sfx_map
    ldrb    r1, [r1, r0]
    cmp     r1, #0
    beq     .Lpwe_chk_grow
    add     r0, r4, #CTX_SFX
    bl      nes_sfx_trigger

.Lpwe_chk_grow:
    ldr     r0, [r4, #CTX_IS_BIG]
    ldr     r1, [sp, #60]           @ prev_is_big
    cmp     r0, r1
    movgt   r0, #36
    strgt   r0, [r4, #CTX_GROW_TIMER]

    ldr     r0, [r4, #CTX_INVULN]
    cmp     r0, #0
    subgt   r0, r0, #1
    strgt   r0, [r4, #CTX_INVULN]

    ldr     r0, [sp, #48]           @ player_hurt
    cmp     r0, #0
    beq     .Lpwe_checkpoint
    ldr     r0, [r4, #CTX_INVULN]
    cmp     r0, #0
    bne     .Lpwe_checkpoint

    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    beq     .Lpwe_hurt_die
    mov     r0, #0
    str     r0, [r4, #CTX_IS_BIG]
    mov     r0, #60
    str     r0, [r4, #CTX_INVULN]
    mov     r0, #30
    str     r0, [r4, #CTX_GROW_TIMER]
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_PIPE_SHRINK
    bl      nes_sfx_trigger
    b       .Lpwe_checkpoint

.Lpwe_hurt_die:
    mov     r0, #0
    bl      trigger_death_state
    add     sp, sp, #64
    pop     {r9, r10, r11, pc}

.Lpwe_checkpoint:
    ldr     r0, [r4, #CTX_IN_SUBAREA]
    cmp     r0, #0
    bne     .Lpwe_axe
    ldr     r0, [r4, #CTX_CHECKPOINT_REACHED]
    cmp     r0, #0
    bne     .Lpwe_axe
    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r0, [r1, #0]
    ldrb    r1, [r1, #1]
    bl      nes_halfway_col
    cmp     r0, #0
    ble     .Lpwe_axe
    ldr     r1, [r4, #CTX_POS_X]
    asr     r1, r1, #12
    cmp     r1, r0
    movge   r0, #1
    strge   r0, [r4, #CTX_CHECKPOINT_REACHED]

.Lpwe_axe:
    ldr     r0, [r4, #CTX_CUR_ATYPE]
    cmp     r0, #AREA_CASTLE
    bne     .Lpwe_flagpole
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r9, [r0, #(LVL_AXE_COL - LVL_WIDTH_COLS)]
    cmp     r9, #0
    blt     .Lpwe_flagpole
    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #12
    cmp     r0, r9
    blt     .Lpwe_flagpole

    bl      nes_audio_silence_bgm
    mov     r0, r8
    add     r1, r9, #5
    lsl     r1, r1, #4
    mov     r2, #176
    ldr     r3, [r4, #CTX_STAGE_IDX]
    cmp     r3, #(NES_NUM_STAGES - 1)
    moveq   r3, #1
    movne   r3, #0
    bl      nes_entities_spawn_npc

    ldr     r0, [r4, #CTX_TIMER_SEC]
    mov     r1, #10
    mul     r0, r0, r1
    ldr     r1, =5000
    add     r0, r0, r1
    ldr     r1, [r4, #CTX_SCORE]
    add     r1, r1, r0
    str     r1, [r4, #CTX_SCORE]

    mov     r0, #5
    str     r0, [r4, #CTX_GAME_STATE]
    mov     r0, #0
    str     r0, [r4, #CTX_CASTLE_TIMER]
    str     r0, [r4, #CTX_BRIDGE_STEP]
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    add     sp, sp, #64
    pop     {r9, r10, r11, pc}

.Lpwe_flagpole:
    ldr     r0, [r4, #CTX_IN_SUBAREA]
    cmp     r0, #0
    bne     .Lpwe_ret0
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r9, [r0, #(LVL_FLAG_COL - LVL_WIDTH_COLS)]
    cmp     r9, #0
    blt     .Lpwe_ret0
    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #12
    cmp     r0, r9
    blt     .Lpwe_ret0

    bl      nes_audio_silence_bgm
    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r0, r0, #8
    cmp     r0, #72
    ldrle   r1, =5000
    ble     .Lpwe_flag_score
    cmp     r0, #104
    ldrle   r1, =2000
    ble     .Lpwe_flag_score
    cmp     r0, #136
    movle   r1, #800
    ble     .Lpwe_flag_score
    cmp     r0, #168
    movle   r1, #400
    movgt   r1, #100
.Lpwe_flag_score:
    ldr     r2, [r4, #CTX_SCORE]
    add     r2, r2, r1
    str     r2, [r4, #CTX_SCORE]

    ldr     r0, [r4, #CTX_TIMER_SEC]
    mov     r1, #10
    bl      nes_sdivmod
    cmp     r1, #1
    cmpne   r1, #3
    cmpne   r1, #6
    movne   r1, #0
    str     r1, [r4, #CTX_FLAG_FIREWORKS]

    mov     r0, #0
    str     r0, [r4, #CTX_FW_TIMER]
    str     r0, [r4, #CTX_FW_DELAY]
    str     r0, [r4, #CTX_FW_IDX]
    str     r0, [r4, #CTX_FLAG_ANIM]
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    mov     r0, #3
    str     r0, [r4, #CTX_GAME_STATE]
    mov     r0, #48
    str     r0, [r4, #CTX_FLAG_Y]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]

.Lpwe_ret0:
    mov     r0, #0
    add     sp, sp, #64
    pop     {r9, r10, r11, pc}
    .ltorg


/* ============================================================================
 * Internal helper: nes_player_camera_pose_hud(int is_water, int is_crouching, int move_dir)
 *   r0 = is_water, r1 = is_crouching, r2 = move_dir
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu, r7 = &nes_lvl, r8 = &nes_ents.
 *   Returns r0 = 1 if timer_sec == 0 triggered TIME UP death, else 0.
 * ============================================================================ */
    .type   nes_player_camera_pose_hud, %function
nes_player_camera_pose_hud:
    push    {r9, r10, r11, lr}
    sub     sp, sp, #40             @ 4*4 + 40 = 56 (8-aligned); 0..12 outgoing, 16=oam_idx, 20=is_water, 24=is_crouching, 28=move_dir, 32=world_x, 36=world
    str     r0, [sp, #20]
    str     r1, [sp, #24]
    str     r2, [sp, #28]

    add     r0, r6, #2048
    add     r0, r0, #(PPU_OAM - 2048)
    mov     r1, #64
    bl      nes_asm_clear_oam

    /* Camera follow + infinite column streaming */
    ldr     r9, [r4, #CTX_POS_X]
    asr     r9, r9, #8              @ world_x
    ldr     r10, [r4, #CTX_CAM_X]   @ cam_x
    sub     r0, r9, r10
    cmp     r0, #120
    subgt   r10, r9, #120
    ldr     r0, [r4, #CTX_MAX_SCROLL_X]
    cmp     r10, r0
    movgt   r10, r0
    str     r10, [r4, #CTX_CAM_X]

    cmp     r9, r10
    bge     .Lcph_world_x_ok
    lsl     r0, r10, #8
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #0
    str     r0, [r4, #CTX_VEL_X]
    mov     r9, r10
.Lcph_world_x_ok:
    str     r9, [sp, #32]           @ save world_x

    add     r0, r10, #NES_SCREEN_W
    asr     r11, r0, #4             @ right_col
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r9, [r0]                @ width_cols
.Lcph_stream_loop:
    ldr     r0, [r4, #CTX_LAST_STREAMED_COL]
    add     r1, r11, #1
    cmp     r0, r1
    bge     .Lcph_stream_done
    add     r2, r0, #1
    cmp     r2, r9
    bge     .Lcph_stream_done
    str     r2, [r4, #CTX_LAST_STREAMED_COL]
    mov     r0, r7
    mov     r1, r6
    bl      nes_level_stream_col
    b       .Lcph_stream_loop
.Lcph_stream_done:
    ldr     r0, =511
    and     r0, r10, r0
    mov     r1, #PPU_SCROLL_X
    strh    r0, [r6, r1]

    /* Warp Zone text */
    ldr     r0, [r4, #CTX_IN_SUBAREA]
    cmp     r0, #0
    bne     .Lcph_castle_maze
    ldr     r0, [r4, #CTX_WARP_TEXT_DRAWN]
    cmp     r0, #0
    bne     .Lcph_castle_maze
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r0, [r0, #(LVL_WARP_COL - LVL_WIDTH_COLS)]
    cmp     r0, #0
    blt     .Lcph_castle_maze
    add     r1, r0, #2
    cmp     r11, r1
    blt     .Lcph_castle_maze

    mov     r1, #1
    str     r1, [r4, #CTX_WARP_TEXT_DRAWN]
    lsl     r0, r0, #4
    sub     r0, r0, r10
    asr     r9, r0, #3              @ rel_tx
    cmp     r9, #2
    movlt   r9, #2

    ldr     r0, =str_warp_welcome
    str     r0, [sp, #0]
    mov     r0, r6
    mov     r1, r10
    add     r2, r9, #2
    mov     r3, #10
    bl      nes_nt_puts_screen

    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r0, [r1, #0]
    cmp     r0, #1
    bne     .Lcph_warp_not_w1
    ldr     r0, =str_warp_432
    add     r2, r9, #4
    b       .Lcph_warp_puts
.Lcph_warp_not_w1:
    ldr     r0, [r4, #CTX_CUR_ATYPE]
    cmp     r0, #AREA_OVERWORLD
    ldreq   r0, =str_warp_876
    addeq   r2, r9, #4
    ldrne   r0, =str_warp_5
    addne   r2, r9, #8
.Lcph_warp_puts:
    str     r0, [sp, #0]
    mov     r0, r6
    mov     r1, r10
    mov     r3, #15
    bl      nes_nt_puts_screen

.Lcph_castle_maze:
    ldr     r0, [r4, #CTX_CUR_ATYPE]
    cmp     r0, #AREA_CASTLE
    bne     .Lcph_shimmer

    ldr     r0, [r4, #CTX_POS_X]
    asr     r1, r0, #8
    cmp     r1, #16
    blt     .Lcph_shimmer

    asr     r9, r0, #16             @ mpage
    ldr     r1, [r4, #CTX_LAST_LOOP_PAGE]
    cmp     r9, r1
    beq     .Lcph_shimmer

    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r10, [r1, #0]
    sub     r10, r10, #1            @ w0
    ldr     r11, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r11, r11, #8            @ mpy

    mov     r3, #0                  @ k = 0..10
    ldr     r0, =s_loop_world
    ldr     r1, =s_loop_page
.Lcph_maze_loop:
    ldrb    r2, [r0, r3]
    cmp     r2, r10
    bne     .Lcph_maze_next
    ldrb    r2, [r1, r3]
    cmp     r2, r9
    bne     .Lcph_maze_next

    str     r9, [r4, #CTX_LAST_LOOP_PAGE]
    ldr     r0, =s_loop_ypos
    ldrb    r0, [r0, r3]
    sub     r1, r0, #24
    add     r2, r0, #24
    mov     r3, #0                  @ y_ok
    ldr     r0, [r4, #CTX_ON_GROUND]
    cmp     r0, #0
    beq     .Lcph_maze_eval
    cmp     r11, r1
    blt     .Lcph_maze_eval
    cmp     r11, r2
    movle   r3, #1

.Lcph_maze_eval:
    mov     r0, #0                  @ loop_back = 0
    cmp     r10, #6
    bne     .Lcph_maze_not_w6
    ldr     r1, [r4, #CTX_CASTLE_LOOP_OK]
    cmp     r3, #0
    addne   r1, r1, #1
    str     r1, [r4, #CTX_CASTLE_LOOP_OK]
    ldr     r2, [r4, #CTX_CASTLE_LOOP_CHECKS]
    add     r2, r2, #1
    str     r2, [r4, #CTX_CASTLE_LOOP_CHECKS]
    cmp     r2, #3
    bne     .Lcph_maze_apply
    cmp     r1, #3
    movne   r0, #1
    mov     r1, #0
    str     r1, [r4, #CTX_CASTLE_LOOP_OK]
    str     r1, [r4, #CTX_CASTLE_LOOP_CHECKS]
    b       .Lcph_maze_apply
.Lcph_maze_not_w6:
    cmp     r3, #0
    moveq   r0, #1

.Lcph_maze_apply:
    cmp     r0, #0
    beq     .Lcph_shimmer
    ldr     r0, [r4, #CTX_POS_X]
    sub     r0, r0, #(64 * 16 << 8)
    cmp     r0, #0
    movlt   r0, #0
    str     r0, [r4, #CTX_POS_X]
    asr     r1, r0, #16
    sub     r1, r1, #1
    str     r1, [r4, #CTX_LAST_LOOP_PAGE]

    ldr     r0, [r4, #CTX_CAM_X]
    sub     r0, r0, #(64 * 16)
    cmp     r0, #0
    movlt   r0, #0
    str     r0, [r4, #CTX_CAM_X]
    asr     r0, r0, #4
    bl      stream_window_at_cam
    b       .Lcph_shimmer

.Lcph_maze_next:
    add     r3, r3, #1
    cmp     r3, #11
    blt     .Lcph_maze_loop

.Lcph_shimmer:
    ldr     r0, [r4, #CTX_FRAME]
    lsr     r0, r0, #3
    mov     r1, #6
    bl      nes_udivmod             @ r1 = (frame >> 3) % 6
    ldr     r0, =q_shimmer
    ldrb    r0, [r0, r1]
    strb    r0, [r6, #(PPU_PAL_BG + 13)]

    /* Compute Mario pose -> r9 */
    ldr     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    cmp     r0, #0
    ble     .Lcph_pose_fire
    ldr     r1, [r4, #CTX_PIPE_ANIM_SIDEWAYS]
    cmp     r1, #0
    moveq   r9, #0
    beq     .Lcph_pose_zero_wp
    lsr     r0, r0, #2
    mov     r1, #3
    bl      nes_udivmod
    add     r9, r1, #1
    b       .Lcph_pose_zero_wp

.Lcph_pose_fire:
    ldr     r0, [r4, #CTX_FIRE_THROW_TIMER]
    cmp     r0, #0
    ble     .Lcph_pose_crouch
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    movne   r9, #12
    bne     .Lcph_pose_done

.Lcph_pose_crouch:
    ldr     r0, [sp, #24]           @ is_crouching
    cmp     r0, #0
    movne   r9, #6
    bne     .Lcph_pose_zero_wp

    ldr     r0, [r4, #CTX_CLIMBING_VINE]
    cmp     r0, #0
    beq     .Lcph_pose_air
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    movne   r9, #7
    moveq   r9, #9
    ldr     r0, [r4, #CTX_FRAME]
    lsr     r0, r0, #3
    and     r0, r0, #1
    add     r9, r9, r0
    b       .Lcph_pose_zero_wp

.Lcph_pose_air:
    ldr     r0, [r4, #CTX_ON_GROUND]
    cmp     r0, #0
    bne     .Lcph_pose_skid
    ldr     r0, [sp, #20]           @ is_water
    cmp     r0, #0
    moveq   r9, #4
    beq     .Lcph_pose_done
    ldr     r0, [r4, #CTX_FRAME]
    lsr     r0, r0, #2
    mov     r1, #3
    bl      nes_udivmod
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    movne   r0, #9
    moveq   r0, #6
    add     r9, r0, r1
    b       .Lcph_pose_done

.Lcph_pose_skid:
    ldr     r0, [sp, #28]           @ move_dir
    ldr     r1, [r4, #CTX_VEL_X]
    cmp     r0, #0
    beq     .Lcph_pose_walk
    ble     .Lcph_pose_skid_l
    cmp     r1, #-0x0040
    movlt   r9, #5
    blt     .Lcph_pose_done
    b       .Lcph_pose_walk_go
.Lcph_pose_skid_l:
    cmp     r1, #0x0040
    movgt   r9, #5
    bgt     .Lcph_pose_done
    b       .Lcph_pose_walk_go

.Lcph_pose_walk:
    cmp     r1, #0x0018
    bgt     .Lcph_pose_walk_go
    cmp     r1, #-0x0018
    bge     .Lcph_pose_idle
.Lcph_pose_walk_go:
    cmp     r1, #0
    rsblt   r1, r1, #0
    mov     r2, #34
    cmp     r1, #0x0080
    movge   r2, #54
    cmp     r1, #0x0190
    movge   r2, #90
    ldr     r0, [r4, #CTX_WALK_PHASE]
    add     r0, r0, r2
    str     r0, [r4, #CTX_WALK_PHASE]
    lsr     r0, r0, #8
    mov     r1, #3
    bl      nes_udivmod
    add     r9, r1, #1
    b       .Lcph_pose_done

.Lcph_pose_idle:
    mov     r9, #0
.Lcph_pose_zero_wp:
    mov     r0, #0
    str     r0, [r4, #CTX_WALK_PHASE]

.Lcph_pose_done:
    /* Mario sprite palette */
    ldr     r0, [r4, #CTX_STAR_TIMER]
    cmp     r0, #0
    ble     .Lcph_pal_fire
    ldr     r0, [r4, #CTX_FRAME]
    tst     r0, #2
    beq     .Lcph_pal_fire
    mov     r0, #0x2A
    mov     r1, #0x37
    mov     r2, #0x16
    b       .Lcph_pal_store
.Lcph_pal_fire:
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #2
    bne     .Lcph_pal_luigi
    mov     r0, #0x37
    mov     r1, #0x27
    mov     r2, #0x16
    b       .Lcph_pal_store
.Lcph_pal_luigi:
    ldr     r0, [r4, #CTX_CUR_PLAYER]
    cmp     r0, #1
    bne     .Lcph_pal_mario
    mov     r0, #0x30
    mov     r1, #0x27
    mov     r2, #0x19
    b       .Lcph_pal_store
.Lcph_pal_mario:
    mov     r0, #0x16
    mov     r1, #0x27
    mov     r2, #0x18
.Lcph_pal_store:
    strb    r0, [r6, #(PPU_PAL_SP + 1)]
    strb    r1, [r6, #(PPU_PAL_SP + 2)]
    strb    r2, [r6, #(PPU_PAL_SP + 3)]

    /* OAM drawing */
    mov     r0, #0
    str     r0, [sp, #16]           @ oam_idx = 0

    ldr     r10, [r4, #CTX_IS_BIG]
    cmp     r10, #0
    movne   r10, #1                 @ draw_size
    ldr     r0, [r4, #CTX_GROW_TIMER]
    cmp     r0, #0
    ble     .Lcph_draw_mario
    sub     r0, r0, #1
    str     r0, [r4, #CTX_GROW_TIMER]
    ldr     r1, [r4, #CTX_IS_BIG]
    cmp     r1, #0
    ble     .Lcph_shrink_anim
    rsb     r0, r0, #36             @ 36 - grow_timer
    mov     r1, #3
    bl      nes_udivmod             @ r0 = step
    tst     r0, #1
    movne   r10, #0
    bne     .Lcph_draw_mario
    cmp     r0, #4
    movlt   r10, #2
    movge   r10, #1
    b       .Lcph_draw_mario
.Lcph_shrink_anim:
    lsr     r0, r0, #2
    and     r10, r0, #1

.Lcph_draw_mario:
    ldr     r0, [r4, #CTX_INVULN]
    tst     r0, #2
    bne     .Lcph_bump_oam

    str     r10, [sp, #0]           @ draw_size
    str     r9, [sp, #4]            @ pose
    ldr     r0, [r4, #CTX_FACING_LEFT]
    str     r0, [sp, #8]
    ldr     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    cmp     r0, #0
    movgt   r0, #1
    movle   r0, #0
    str     r0, [sp, #12]

    mov     r0, r6
    add     r1, sp, #16
    ldr     r2, [sp, #32]           @ world_x
    ldr     r3, [r4, #CTX_CAM_X]
    sub     r2, r2, r3              @ mx
    ldr     r3, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r3, r3, #8              @ my
    bl      nes_draw_mario_sprite

.Lcph_bump_oam:
    ldr     r0, [r4, #CTX_BUMP_TIMER]
    cmp     r0, #0
    ble     .Lcph_flag_pennant
    sub     r0, r0, #1
    str     r0, [r4, #CTX_BUMP_TIMER]
    cmp     r0, #0
    bne     .Lcph_bump_draw
    ldr     r1, [r4, #CTX_BUMP_ROW]
    ldr     r2, [r4, #CTX_BUMP_COL]
    add     r3, r7, r1, lsl #9
    add     r3, r3, r2
    ldrb    r0, [r4, #CTX_BUMP_MT]
    strb    r0, [r3]
    mov     r0, r7
    mov     r1, r6
    bl      nes_level_stream_col
    b       .Lcph_flag_pennant

.Lcph_bump_draw:
    ldr     r1, =s_bump_dy
    ldrsb   r1, [r1, r0]
    ldr     r2, [r4, #CTX_BUMP_ROW]
    lsl     r2, r2, #4
    add     r2, r2, #32
    add     r10, r2, r1             @ by
    ldr     r2, [r4, #CTX_BUMP_COL]
    lsl     r2, r2, #4
    ldr     r3, [r4, #CTX_CAM_X]
    sub     r9, r2, r3              @ bx

    ldr     r0, [r4, #CTX_BUMP_IS_USED]
    cmp     r0, #0
    beq     .Lcph_bump_brick
    ldr     r0, [r4, #CTX_CUR_ATYPE]
    cmp     r0, #AREA_OVERWORLD
    moveq   r11, #3
    movne   r11, #1                 @ bpal

    mov     r0, #0x87
    str     r0, [sp, #0]
    str     r11, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, r10
    bl      nes_emit_oam_ppu

    mov     r0, #0x87
    str     r0, [sp, #0]
    orr     r0, r11, #NES_OAM_FLIP_H
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    mov     r3, r10
    bl      nes_emit_oam_ppu

    mov     r0, #0x87
    str     r0, [sp, #0]
    orr     r0, r11, #NES_OAM_FLIP_V
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    add     r3, r10, #8
    bl      nes_emit_oam_ppu

    mov     r0, #0x87
    str     r0, [sp, #0]
    orr     r0, r11, #(NES_OAM_FLIP_H | NES_OAM_FLIP_V)
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    add     r3, r10, #8
    bl      nes_emit_oam_ppu
    b       .Lcph_flag_pennant

.Lcph_bump_brick:
    ldr     r0, [r4, #CTX_CUR_ATYPE]
    cmp     r0, #AREA_OVERWORLD
    moveq   r11, #0x85
    movne   r11, #0x86              @ t_top

    str     r11, [sp, #0]
    mov     r0, #3
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, r10
    bl      nes_emit_oam_ppu

    str     r11, [sp, #0]
    mov     r0, #3
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    mov     r3, r10
    bl      nes_emit_oam_ppu

    mov     r0, #0x86
    str     r0, [sp, #0]
    mov     r0, #3
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    add     r3, r10, #8
    bl      nes_emit_oam_ppu

    mov     r0, #0x86
    str     r0, [sp, #0]
    mov     r0, #3
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    add     r3, r10, #8
    bl      nes_emit_oam_ppu

.Lcph_flag_pennant:
    ldr     r0, [r4, #CTX_IN_SUBAREA]
    cmp     r0, #0
    bne     .Lcph_render_ents
    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r0, [r0, #(LVL_FLAG_COL - LVL_WIDTH_COLS)]
    cmp     r0, #0
    blt     .Lcph_render_ents
    lsl     r0, r0, #4
    ldr     r1, [r4, #CTX_CAM_X]
    sub     r0, r0, r1
    sub     r9, r0, #8              @ fx

    mov     r0, #0x7E
    str     r0, [sp, #0]
    mov     r0, #1
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, #48
    bl      nes_emit_oam_ppu

    mov     r0, #0x7F
    str     r0, [sp, #0]
    mov     r0, #1
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    mov     r3, #48
    bl      nes_emit_oam_ppu

    mov     r0, #0x7E
    str     r0, [sp, #0]
    mov     r0, #1
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    mov     r3, #56
    bl      nes_emit_oam_ppu

.Lcph_render_ents:
    add     r0, sp, #16
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r6
    ldr     r2, [r4, #CTX_CAM_X]
    ldr     r3, [r4, #CTX_FRAME]
    bl      nes_entities_render

    /* PAL IntervalTimer & GameTimerCtrlTimer */
    ldr     r0, [r4, #CTX_INTERVAL_TIMER]
    cmp     r0, #0
    subgt   r0, r0, #1
    movle   r0, #17
    str     r0, [r4, #CTX_INTERVAL_TIMER]

    ldr     r0, [r4, #CTX_DEMO_MODE]
    cmp     r0, #0
    bne     .Lcph_hud
    ldr     r0, [r4, #CTX_GAME_TIMER_TICKS]
    sub     r0, r0, #1
    cmp     r0, #0
    strgt   r0, [r4, #CTX_GAME_TIMER_TICKS]
    bgt     .Lcph_hud

    mov     r0, #20
    str     r0, [r4, #CTX_GAME_TIMER_TICKS]
    ldr     r0, [r4, #CTX_TIMER_SEC]
    cmp     r0, #0
    subgt   r0, r0, #1
    strgt   r0, [r4, #CTX_TIMER_SEC]

    cmp     r0, #100
    bne     .Lcph_chk_timeup
    ldr     r1, [r4, #CTX_HURRY_PLAYED]
    cmp     r1, #0
    bne     .Lcph_chk_timeup
    mov     r1, #1
    str     r1, [r4, #CTX_HURRY_PLAYED]
    str     r1, [r4, #CTX_HURRY_TIMER]
    mov     r1, #0
    str     r1, [r4, #CTX_HURRY_STEP]

.Lcph_chk_timeup:
    cmp     r0, #0
    bne     .Lcph_hud
    mov     r0, #1
    str     r0, [r4, #CTX_TIME_UP_FLAG]
    mov     r0, #0
    bl      trigger_death_state
    add     sp, sp, #40
    pop     {r9, r10, r11, pc}

.Lcph_hud:
    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r3, [r1, #0]            @ world
    ldrb    r0, [r1, #1]            @ stage
    str     r0, [sp, #0]
    ldr     r0, [r4, #CTX_TIMER_SEC]
    str     r0, [sp, #4]
    ldr     r0, [r4, #CTX_CUR_PLAYER]
    cmp     r0, #1
    moveq   r0, #1
    movne   r0, #0
    str     r0, [sp, #8]
    mov     r0, #0
    str     r0, [sp, #12]
    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    bl      nes_hud_update

    mov     r0, #0
    add     sp, sp, #40
    pop     {r9, r10, r11, pc}
    .ltorg


/* ============================================================================
 * int nes_player_step(framebuffer_t *fb);
 *   r0 = fb
 *   Executes full game_state == 1 gameplay step on .bss nes_ctx/ppu/lvl/ents.
 *   Returns:
 *     0 = caller runs nes_bgm_tick + render + blit + frame wait
 *     1 = state transitioned inside (skip BGM & render; continue loop)
 *     2 = next_stage / demo exit / paused / Cloud exit already rendered & waited
 * ============================================================================ */
    .global nes_player_step
    .type   nes_player_step, %function
nes_player_step:
    push    {r4-r11, lr}
    sub     sp, sp, #20             @ 9*4 + 20 = 56 (8-aligned); 0..12 outgoing args

    ldr     r4, =nes_ctx
    mov     r5, r0                  @ r5 = fb
    str     r5, [r4, #CTX_FB]
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl
    ldr     r8, =nes_ents

    /* next_stage shortcut ('n'/'N') */
    ldr     r0, [r4, #CTX_NEXT_STAGE]
    cmp     r0, #0
    beq     .Lps_check_demo

    mov     r0, #0
    str     r0, [r4, #CTX_PAUSED]
    str     r0, [r4, #CTX_BUMP_TIMER]
    bl      nes_audio_silence_bgm
    ldr     r0, [r4, #CTX_STAGE_IDX]
    add     r0, r0, #1
    and     r0, r0, #(NES_NUM_STAGES - 1)
    str     r0, [r4, #CTX_STAGE_IDX]
    bl      enter_pre_stage_screen
    bl      render_blit_wait_frame
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lps_check_demo:
    ldr     r0, [r4, #CTX_DEMO_MODE]
    cmp     r0, #0
    beq     .Lps_check_pause

    ldr     r1, [r4, #CTX_START_PRESSED]
    ldr     r2, [r4, #CTX_SELECT_PRESSED]
    orr     r1, r1, r2
    cmp     r1, #0
    bne     .Lps_demo_exit

    ldr     r9, [r4, #CTX_DEMO_IDX]
    cmp     r9, #21
    bge     .Lps_demo_exit
    ldr     r1, =s_demo_actions
    ldrb    r10, [r1, r9]           @ da
    cmp     r10, #0
    bne     .Lps_demo_advance

.Lps_demo_exit:
    bl      nes_audio_silence_bgm
    mov     r0, #0
    str     r0, [r4, #CTX_DEMO_MODE]
    str     r0, [r4, #CTX_IS_BIG]
    str     r0, [r4, #CTX_STAGE_IDX]
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_IN_SUBAREA]
    str     r0, [r4, #CTX_BUMP_TIMER]
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #CTX_CAM_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r0, [r4, #CTX_TITLE_ARMED]
    str     r0, [r4, #CTX_GAME_STATE]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    ldr     r0, =(24 * 18)
    str     r0, [r4, #CTX_DEMO_TIMER]

    mov     r0, #0
    mov     r1, #1
    bl      nes_stage_load

    add     r0, r7, #LVL_WIDTH_COLS
    ldr     r0, [r0]
    lsl     r0, r0, #4
    sub     r0, r0, #NES_SCREEN_W
    cmp     r0, #0
    movlt   r0, #0
    str     r0, [r4, #CTX_MAX_SCROLL_X]

    mov     r0, #(48 << 8)
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(192 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

    mov     r0, r6
    ldr     r1, [r4, #CTX_TOP_SCORE]
    bl      nes_draw_title_screen

    ldr     r0, [r4, #CTX_PRIMARY_HARD_MODE]
    cmp     r0, #0
    ldrne   r3, [r4, #CTX_WORLD_SEL]
    addne   r3, r3, #1
    moveq   r3, #1
    mov     r0, #1
    str     r0, [sp, #0]
    ldr     r0, [r4, #CTX_TIMER_SEC]
    str     r0, [sp, #4]
    mov     r0, #0
    str     r0, [sp, #8]
    mov     r0, #1
    str     r0, [sp, #12]
    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    bl      nes_hud_update

    bl      render_blit_wait_frame
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lps_demo_advance:
    mov     r0, #0
    tst     r10, #0x01
    movne   r0, #1
    bne     .Lps_demo_dir_set
    tst     r10, #0x02
    mvnne   r0, #0
.Lps_demo_dir_set:
    str     r0, [r4, #CTX_DIR]

    ldr     r11, [r4, #CTX_DEMO_STEP_FRAMES]
    mov     r1, #0                  @ prev_da_a = 0
    cmp     r9, #0
    ble     .Lps_demo_prev_chk
    ldr     r2, =s_demo_timings
    ldrb    r2, [r2, r9]
    cmp     r11, r2
    beq     .Lps_demo_prev_done
.Lps_demo_prev_chk:
    tst     r10, #0x80
    movne   r1, #1
.Lps_demo_prev_done:
    tst     r10, #0x80
    movne   r2, #1
    moveq   r2, #0                  @ jump_held
    str     r2, [r4, #CTX_JUMP_HELD]
    cmp     r2, #0
    beq     .Lps_demo_jedge0
    cmp     r1, #0
    moveq   r3, #1
    movne   r3, #0
    b       .Lps_demo_jedge_set
.Lps_demo_jedge0:
    mov     r3, #0
.Lps_demo_jedge_set:
    str     r3, [r4, #CTX_JUMP_EDGE]
    tst     r10, #0x40
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_RUN_HELD]
    mov     r0, #0
    str     r0, [r4, #CTX_FIRE_EDGE]
    str     r0, [r4, #CTX_UP_HELD]
    str     r0, [r4, #CTX_DOWN_HELD]

    sub     r11, r11, #1
    cmp     r11, #0
    bgt     .Lps_demo_step_store
    add     r9, r9, #1
    str     r9, [r4, #CTX_DEMO_IDX]
    cmp     r9, #21
    ldrlt   r2, =s_demo_timings
    ldrblt  r11, [r2, r9]
.Lps_demo_step_store:
    str     r11, [r4, #CTX_DEMO_STEP_FRAMES]

.Lps_check_pause:
    ldr     r0, [r4, #CTX_PAUSE_DEBOUNCE]
    cmp     r0, #0
    ble     .Lps_chk_start_pause
    sub     r0, r0, #1
    str     r0, [r4, #CTX_PAUSE_DEBOUNCE]
    b       .Lps_if_paused

.Lps_chk_start_pause:
    ldr     r0, [r4, #CTX_DEMO_MODE]
    cmp     r0, #0
    bne     .Lps_if_paused
    ldr     r0, [r4, #CTX_START_PRESSED]
    cmp     r0, #0
    beq     .Lps_if_paused

    ldr     r0, [r4, #CTX_PAUSED]
    eor     r0, r0, #1
    str     r0, [r4, #CTX_PAUSED]
    mov     r1, #0x2B
    str     r1, [r4, #CTX_PAUSE_DEBOUNCE]
    cmp     r0, #0
    beq     .Lps_if_paused
    bl      nes_audio_silence_bgm
    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_PAUSE
    bl      nes_sfx_trigger

.Lps_if_paused:
    ldr     r0, [r4, #CTX_PAUSED]
    cmp     r0, #0
    beq     .Lps_remote_dir
    bl      render_blit_wait_frame
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lps_remote_dir:
    ldr     r0, [r4, #CTX_DIR]
    cmp     r0, #0
    bne     .Lps_facing
    ldr     r1, [r4, #CTX_REMOTE_HOLD]
    cmp     r1, #0
    ble     .Lps_facing
    ldr     r0, [r4, #CTX_REMOTE_DIR]
    str     r0, [r4, #CTX_DIR]
    sub     r1, r1, #1
    str     r1, [r4, #CTX_REMOTE_HOLD]

.Lps_facing:
    cmp     r0, #0
    movlt   r1, #1
    strlt   r1, [r4, #CTX_FACING_LEFT]
    movgt   r1, #0
    strgt   r1, [r4, #CTX_FACING_LEFT]

    /* r9 = is_water, r10 = is_crouching, r11 = move_dir */
    ldr     r1, [r4, #CTX_CUR_ATYPE]
    cmp     r1, #AREA_UNDERWATER
    moveq   r9, #1
    movne   r9, #0

    mov     r10, #0
    ldr     r1, [r4, #CTX_CLIMBING_VINE]
    cmp     r1, #0
    bne     .Lps_crouch_set
    ldr     r1, [r4, #CTX_PIPE_ANIM_TIMER]
    cmp     r1, #0
    bne     .Lps_crouch_set
    ldr     r1, [r4, #CTX_IS_BIG]
    cmp     r1, #1
    blt     .Lps_crouch_set
    ldr     r1, [r4, #CTX_ON_GROUND]
    cmp     r1, #0
    beq     .Lps_crouch_set
    ldr     r1, [r4, #CTX_DOWN_HELD]
    cmp     r1, #0
    movne   r10, #1
.Lps_crouch_set:
    cmp     r10, #0
    movne   r11, #0
    moveq   r11, r0

    ldr     r0, [r4, #CTX_COIN_BLOCK_TIMER]
    cmp     r0, #0
    subgt   r0, r0, #1
    strgt   r0, [r4, #CTX_COIN_BLOCK_TIMER]

    /* Dispatch: pipe_anim_timer > 0 | climbing_vine | normal move_and_collide */
    ldr     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    cmp     r0, #0
    ble     .Lps_chk_vine
    bl      nes_player_pipe_slide
    cmp     r0, #0
    bne     .Lps_done
    b       .Lps_world_events

.Lps_chk_vine:
    ldr     r0, [r4, #CTX_CLIMBING_VINE]
    cmp     r0, #0
    beq     .Lps_move_collide
    bl      nes_player_vine_climb
    cmp     r0, #0
    bne     .Lps_done
    b       .Lps_world_events

.Lps_move_collide:
    mov     r0, r9
    mov     r1, r10
    mov     r2, r11
    bl      nes_player_move_and_collide
    cmp     r0, #0
    bne     .Lps_done

.Lps_world_events:
    mov     r0, r10
    bl      nes_player_world_events
    cmp     r0, #0
    bne     .Lps_done

    mov     r0, r9
    mov     r1, r10
    mov     r2, r11
    bl      nes_player_camera_pose_hud

.Lps_done:
    add     sp, sp, #20
    pop     {r4-r11, pc}
    .ltorg
