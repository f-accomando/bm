/*
 * nes_game_asm.S - Pure ARM32 (ARMv6 + VFP) SMB1 Main Loop, Input Poller &
 *                  Non-Playing State Machines (0, 2, 3, 4, 5, 6)
 *
 * 1:1 port of core/src/kernel/nes_ppu.c (`nes_ppu_demo` and modes 0, 2, 3, 4, 5, 6)
 * operating on .bss `nes_ctx`, `nes_ppu`, `nes_lvl`, `nes_ents`, `nes_fb`.
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ============================================================================
 * .rodata tables & strings (from nes_ppu.c)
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
s_fw_tiles:
    .byte   0x68, 0x67, 0x66, 0x00

    .align 2
s_fw_pos:
    .byte   112, 48
    .byte   168, 64
    .byte   136, 40
    .byte   184, 52
    .byte    96, 68
    .byte   152, 44

    .align 2
s_h1up_req:
    .word   0x15, 0x23, 0x16, 0x1B, 0x17, 0x18, 0x23, 0x63

    .align 2
str_thank_luigi:
    .asciz  "THANK YOU LUIGI!"
str_thank_mario:
    .asciz  "THANK YOU MARIO!"
str_quest_over:
    .asciz  "YOUR QUEST IS OVER."
str_princess_1:
    .asciz  "BUT OUR PRINCESS IS IN"
str_princess_2:
    .asciz  "ANOTHER CASTLE!"
str_new_quest:
    .asciz  "WE PRESENT YOU A NEW QUEST."
str_push_b:
    .asciz  "PUSH BUTTON B TO SELECT A WORLD"

    .text
    .align 2

/* ============================================================================
 * void nes_present_and_wait(void);
 *   Renders frame to nes_fb, blits to CTX_FB, increments CTX_FRAME,
 *   and busy-waits until (timer_ticks() - CTX_T0) >= NES_PAL_FRAME_US.
 * ============================================================================ */
    .global nes_present_and_wait
    .type   nes_present_and_wait, %function
nes_present_and_wait:
    push    {r4, r6, r7, lr}        @ 16 bytes (8-aligned)

    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu

    mov     r0, r6
    ldr     r1, =nes_fb
    bl      nes_ppu_render_frame

    ldr     r0, [r4, #CTX_FB]
    ldr     r1, =nes_fb
    mov     r2, #NES_SCREEN_W
    mov     r3, #NES_SCREEN_H
    bl      nes_blit_scaled_to_fb

    ldr     r0, [r4, #CTX_FRAME]
    add     r0, r0, #1
    str     r0, [r4, #CTX_FRAME]

    ldr     r7, =NES_PAL_FRAME_US
.Lnpw_wait:
    bl      timer_ticks
    ldr     r1, [r4, #CTX_T0]
    sub     r0, r0, r1
    cmp     r0, r7
    blo     .Lnpw_wait

    pop     {r4, r6, r7, pc}
    .size   nes_present_and_wait, . - nes_present_and_wait
    .ltorg

/* ============================================================================
 * Internal helper: hud_update_cur
 *   r0 = hide_time (0 or 1). Assumes r4 = &nes_ctx, r6 = &nes_ppu.
 * ============================================================================ */
    .type   hud_update_cur, %function
hud_update_cur:
    push    {r9, r10, r11, lr}
    sub     sp, sp, #16             @ 32 bytes (8-aligned)

    mov     r11, r0                 @ hide_time
    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r12, =nes_stages_tbl
    add     r12, r12, r0, lsl #2
    ldrb    r3, [r12, #0]           @ world
    ldrb    r9, [r12, #1]           @ stage

    ldr     r0, [r4, #CTX_CUR_PLAYER]
    cmp     r0, #1
    moveq   r10, #1
    movne   r10, #0                 @ is_luigi

    str     r9, [sp, #0]
    ldr     r0, [r4, #CTX_TIMER_SEC]
    str     r0, [sp, #4]
    str     r10, [sp, #8]
    str     r11, [sp, #12]

    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    bl      nes_hud_update

    add     sp, sp, #16
    pop     {r9, r10, r11, pc}

/* ============================================================================
 * Internal helper: draw_black_and_hud
 *   r0 = lives_arg, r1 = mode (0=WORLD X-Y, 1=TIME UP, 2=GAME OVER).
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu.
 * ============================================================================ */
    .type   draw_black_and_hud, %function
draw_black_and_hud:
    push    {r9, r10, r11, lr}
    sub     sp, sp, #16             @ 32 bytes (8-aligned)

    mov     r3, r0                  @ lives_arg
    mov     r10, r1                 @ mode

    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r12, =nes_stages_tbl
    add     r12, r12, r0, lsl #2
    ldrb    r1, [r12, #0]           @ world
    ldrb    r2, [r12, #1]           @ stage

    ldr     r0, [r4, #CTX_CUR_PLAYER]
    cmp     r0, #1
    moveq   r11, #1
    movne   r11, #0                 @ is_luigi

    str     r11, [sp, #0]
    str     r10, [sp, #4]
    mov     r0, r6
    bl      nes_draw_black_screen

    mov     r0, #1
    bl      hud_update_cur

    add     sp, sp, #16
    pop     {r9, r10, r11, pc}

/* ============================================================================
 * Internal helper: compute_max_scroll_x
 *   Assumes r4 = &nes_ctx, r7 = &nes_lvl.
 *   Sets CTX_MAX_SCROLL_X = max(0, lvl.width_cols * 16 - NES_SCREEN_W).
 * ============================================================================ */
    .type   compute_max_scroll_x, %function
compute_max_scroll_x:
    ldr     r1, =LVL_WIDTH_COLS
    ldr     r0, [r7, r1]
    lsl     r0, r0, #4
    sub     r0, r0, #NES_SCREEN_W
    cmp     r0, #0
    movlt   r0, #0
    str     r0, [r4, #CTX_MAX_SCROLL_X]
    bx      lr

/* ============================================================================
 * Internal helper: update_scroll_cam
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu.
 *   Follows Mario horizontally during flagpole/castle walk.
 * ============================================================================ */
    .type   update_scroll_cam, %function
update_scroll_cam:
    ldr     r0, [r4, #CTX_CAM_X]
    ldr     r1, [r4, #CTX_MAX_SCROLL_X]
    cmp     r0, r1
    bxge    lr
    ldr     r2, [r4, #CTX_POS_X]
    asr     r2, r2, #8
    sub     r3, r2, r0
    cmp     r3, #120
    bxle    lr
    sub     r0, r2, #120
    cmp     r0, r1
    movgt   r0, r1
    str     r0, [r4, #CTX_CAM_X]
    ldr     r2, =511
    and     r0, r0, r2
    ldr     r3, =PPU_SCROLL_X
    strh    r0, [r6, r3]
    bx      lr

/* ============================================================================
 * Internal helper: return_to_title_reload
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu, r7 = &nes_lvl.
 *   Resets stage 0, pos_x=48<<8, mario_y=192<<8, draws title screen & HUD,
 *   sets title_armed = 0, game_state = 0.
 * ============================================================================ */
    .type   return_to_title_reload, %function
return_to_title_reload:
    push    {r9, lr}
    sub     sp, sp, #16             @ 24 bytes (8-aligned)

    mov     r0, #0
    str     r0, [r4, #CTX_IS_BIG]
    str     r0, [r4, #CTX_STAGE_IDX]
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_IN_SUBAREA]
    str     r0, [r4, #CTX_BUMP_TIMER]
    str     r0, [r4, #CTX_DEMO_MODE]
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #CTX_CAM_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r0, [r4, #CTX_TITLE_ARMED]
    str     r0, [r4, #CTX_GAME_STATE]

    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    ldr     r0, =432                @ 24 * 18
    str     r0, [r4, #CTX_DEMO_TIMER]

    mov     r0, #0
    mov     r1, #1
    bl      nes_stage_load

    bl      compute_max_scroll_x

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
    moveq   r3, #1                  @ world

    mov     r0, #1
    str     r0, [sp, #0]            @ stage = 1
    ldr     r1, [r4, #CTX_TIMER_SEC]
    str     r1, [sp, #4]            @ timer_sec
    mov     r1, #0
    str     r1, [sp, #8]            @ is_luigi = 0
    str     r0, [sp, #12]           @ hide_time = 1

    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    bl      nes_hud_update

    add     sp, sp, #16
    pop     {r9, pc}

/* ============================================================================
 * Internal helper: advance_to_next_stage
 *   Assumes r4 = &nes_ctx, r6 = &nes_ppu.
 *   Silences BGM, increments stage_idx mod 32, enters WORLD X-Y screen,
 *   sets game_state = 6, renders & waits.
 * ============================================================================ */
    .type   advance_to_next_stage, %function
advance_to_next_stage:
    push    {r9, lr}                @ 8-byte aligned

    bl      nes_audio_silence_bgm

    ldr     r0, [r4, #CTX_STAGE_IDX]
    add     r0, r0, #1
    and     r0, r0, #(NES_NUM_STAGES - 1)
    str     r0, [r4, #CTX_STAGE_IDX]

    mov     r0, #0
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_PRE_MODE]
    str     r0, [r4, #CTX_TIME_UP_FLAG]
    mov     r0, #126
    str     r0, [r4, #CTX_PRE_TIMER]

    ldr     r0, [r4, #CTX_LIVES]
    mov     r1, #0
    bl      draw_black_and_hud

    mov     r0, #6
    str     r0, [r4, #CTX_GAME_STATE]

    bl      nes_present_and_wait
    pop     {r9, pc}
    .ltorg

/* ============================================================================
 * int nes_poll_inputs(uint32_t *out_btn, uint32_t *out_edge);
 *   r0 = out_btn (may be NULL), r1 = out_edge (may be NULL).
 *   Polls input_players, hid_getc, hid_usage_held, input_remote_getc.
 *   Stores the 10 per-frame inputs into CTX_DIR..CTX_NEXT_STAGE.
 *   Returns r0 = 1 if quit requested, 0 otherwise.
 * ============================================================================ */
    .global nes_poll_inputs
    .type   nes_poll_inputs, %function
nes_poll_inputs:
    push    {r4-r11, lr}
    sub     sp, sp, #12             @ 9*4 + 12 = 48 (8-aligned)
                                    @ [sp+0]=out_btn, [sp+4]=out_edge
    str     r0, [sp, #0]
    str     r1, [sp, #4]

    ldr     r4, =nes_ctx

    mov     r0, #0
    str     r0, [r4, #CTX_QUIT]
    mvn     r0, #0                  @ -1
    str     r0, [r4, #CTX_LOCAL_PLAYER]

    add     r0, r4, #CTX_PAD_OUT
    mov     r1, #1
    add     r2, r4, #CTX_QUIT
    add     r3, r4, #CTX_LOCAL_PLAYER
    bl      input_players
    mov     r5, r0                  @ r5 = btn

    ldr     r0, [r4, #CTX_QUIT]
    cmp     r0, #0
    bne     .Lpi_quit

.Lpi_drain_hid:
    bl      hid_getc
    cmp     r0, #0
    bge     .Lpi_drain_hid

    /* Keyboard directions: arrows, WASD, keypad */
    mov     r0, #0x50
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_left
    mov     r0, #0x04
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_left
    mov     r0, #0x5C
    bl      hid_usage_held
    cmp     r0, #0
    beq     .Lpi_chk_right
.Lpi_set_left:
    orr     r5, r5, #HID_LEFT

.Lpi_chk_right:
    mov     r0, #0x4F
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_right
    mov     r0, #0x07
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_right
    mov     r0, #0x5E
    bl      hid_usage_held
    cmp     r0, #0
    beq     .Lpi_chk_up
.Lpi_set_right:
    orr     r5, r5, #HID_RIGHT

.Lpi_chk_up:
    mov     r0, #0x52
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_up
    mov     r0, #0x1A
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_up
    mov     r0, #0x60
    bl      hid_usage_held
    cmp     r0, #0
    beq     .Lpi_chk_down
.Lpi_set_up:
    orr     r5, r5, #HID_UP

.Lpi_chk_down:
    mov     r0, #0x51
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_down
    mov     r0, #0x16
    bl      hid_usage_held
    cmp     r0, #0
    bne     .Lpi_set_down
    mov     r0, #0x5A
    bl      hid_usage_held
    cmp     r0, #0
    beq     .Lpi_chk_actions
.Lpi_set_down:
    orr     r5, r5, #HID_DOWN

.Lpi_chk_actions:
    /* 'o' (0x12)->A, 'p' (0x13)->B, ',' (0x36)->SELECT, '.' (0x37)->START */
    mov     r0, #0x12
    bl      hid_usage_held
    cmp     r0, #0
    orrne   r5, r5, #HID_A

    mov     r0, #0x13
    bl      hid_usage_held
    cmp     r0, #0
    orrne   r5, r5, #HID_B

    mov     r0, #0x36
    bl      hid_usage_held
    cmp     r0, #0
    orrne   r5, r5, #HID_SELECT

    mov     r0, #0x37
    bl      hid_usage_held
    cmp     r0, #0
    orrne   r5, r5, #HID_START

    ldr     r0, [r4, #CTX_PREV_BTN]
    bic     r6, r5, r0              @ r6 = edge = btn & ~prev_btn
    str     r5, [r4, #CTX_PREV_BTN]

    ldr     r0, [sp, #0]
    cmp     r0, #0
    strne   r5, [r0]
    ldr     r0, [sp, #4]
    cmp     r0, #0
    strne   r6, [r0]

    /* Compute initial CTX_DIR .. CTX_NEXT_STAGE */
    mov     r0, #0                  @ dir
    tst     r5, #HID_LEFT
    subne   r0, r0, #1
    tst     r5, #HID_RIGHT
    addne   r0, r0, #1
    str     r0, [r4, #CTX_DIR]

    tst     r5, #HID_A
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_JUMP_HELD]

    tst     r6, #HID_A
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_JUMP_EDGE]

    tst     r5, #HID_UP
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_UP_HELD]

    tst     r5, #HID_DOWN
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_DOWN_HELD]

    tst     r5, #HID_B
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_RUN_HELD]

    tst     r6, #HID_B
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_FIRE_EDGE]

    tst     r6, #HID_SELECT
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_SELECT_PRESSED]

    tst     r6, #HID_START
    movne   r0, #1
    moveq   r0, #0
    str     r0, [r4, #CTX_START_PRESSED]

    mov     r0, #0
    str     r0, [r4, #CTX_NEXT_STAGE]

    /* UART / QEMU serial key loop */
.Lpi_remote_loop:
    bl      input_remote_getc
    cmp     r0, #0
    blt     .Lpi_ok

    cmp     r0, #'q'
    cmpne   r0, #'Q'
    cmpne   r0, #0x1B
    beq     .Lpi_remote_quit

    cmp     r0, #'a'
    cmpne   r0, #'A'
    bne     .Lpi_rem_d
    mvn     r1, #0                  @ -1
    str     r1, [r4, #CTX_REMOTE_DIR]
    mov     r1, #12
    str     r1, [r4, #CTX_REMOTE_HOLD]
    b       .Lpi_remote_loop

.Lpi_rem_d:
    cmp     r0, #'d'
    cmpne   r0, #'D'
    bne     .Lpi_rem_w
    mov     r1, #1
    str     r1, [r4, #CTX_REMOTE_DIR]
    mov     r1, #12
    str     r1, [r4, #CTX_REMOTE_HOLD]
    b       .Lpi_remote_loop

.Lpi_rem_w:
    cmp     r0, #'w'
    cmpne   r0, #'W'
    bne     .Lpi_rem_s
    mov     r1, #1
    str     r1, [r4, #CTX_UP_HELD]
    b       .Lpi_remote_loop

.Lpi_rem_s:
    cmp     r0, #'s'
    cmpne   r0, #'S'
    bne     .Lpi_rem_o
    mov     r1, #1
    str     r1, [r4, #CTX_DOWN_HELD]
    b       .Lpi_remote_loop

.Lpi_rem_o:
    cmp     r0, #'o'
    cmpne   r0, #'O'
    bne     .Lpi_rem_p
    mov     r1, #1
    str     r1, [r4, #CTX_JUMP_HELD]
    str     r1, [r4, #CTX_JUMP_EDGE]
    b       .Lpi_remote_loop

.Lpi_rem_p:
    cmp     r0, #'p'
    cmpne   r0, #'P'
    bne     .Lpi_rem_comma
    mov     r1, #1
    str     r1, [r4, #CTX_RUN_HELD]
    str     r1, [r4, #CTX_FIRE_EDGE]
    b       .Lpi_remote_loop

.Lpi_rem_comma:
    cmp     r0, #','
    bne     .Lpi_rem_dot
    mov     r1, #1
    str     r1, [r4, #CTX_SELECT_PRESSED]
    b       .Lpi_remote_loop

.Lpi_rem_dot:
    cmp     r0, #'.'
    bne     .Lpi_rem_n
    mov     r1, #1
    str     r1, [r4, #CTX_START_PRESSED]
    b       .Lpi_remote_loop

.Lpi_rem_n:
    cmp     r0, #'n'
    cmpne   r0, #'N'
    bne     .Lpi_remote_loop
    mov     r1, #1
    str     r1, [r4, #CTX_NEXT_STAGE]
    b       .Lpi_remote_loop

.Lpi_remote_quit:
    mov     r0, #1
    str     r0, [r4, #CTX_QUIT]
.Lpi_quit:
    mov     r0, #1
    add     sp, sp, #12
    pop     {r4-r11, pc}

.Lpi_ok:
    mov     r0, #0
    add     sp, sp, #12
    pop     {r4-r11, pc}
    .size   nes_poll_inputs, . - nes_poll_inputs
    .ltorg

/* ============================================================================
 * void nes_mode_title(uint32_t btn, uint32_t edge);
 *   r0 = btn, r1 = edge
 *   Handles game_state == 0 (Title Screen) + static frame render & wait
 *   (also handles static frame for any other non-1 fallback state like 2).
 * ============================================================================ */
    .global nes_mode_title
    .type   nes_mode_title, %function
nes_mode_title:
    push    {r4-r11, lr}
    sub     sp, sp, #20             @ 9*4 + 20 = 56 (8-aligned)
                                    @ [sp+0..12] outgoing, [sp+16]=oam_idx
    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl
    mov     r9, r0                  @ r9 = btn
    mov     r10, r1                 @ r10 = edge

    ldr     r0, [r4, #CTX_GAME_STATE]
    cmp     r0, #0
    bne     .Lmt_static_frame

    ldr     r0, [r4, #CTX_TITLE_ARMED]
    cmp     r0, #0
    bne     .Lmt_armed

    /* !title_armed: wait for frame >= 10 and no action/start/select held */
    ldr     r0, [r4, #CTX_FRAME]
    cmp     r0, #10
    blo     .Lmt_static_frame
    tst     r9, #(HID_A | HID_B | HID_START | HID_SELECT)
    bne     .Lmt_static_frame
    ldr     r0, [r4, #CTX_START_PRESSED]
    ldr     r1, [r4, #CTX_SELECT_PRESSED]
    orr     r0, r0, r1
    cmp     r0, #0
    bne     .Lmt_static_frame
    mov     r0, #1
    str     r0, [r4, #CTX_TITLE_ARMED]
    b       .Lmt_static_frame

.Lmt_armed:
    /* Select or Up/Down toggles 1P / 2P */
    ldr     r0, [r4, #CTX_SELECT_PRESSED]
    tst     r10, #(HID_DOWN | HID_UP)
    orrne   r0, r0, #1
    cmp     r0, #0
    beq     .Lmt_chk_world_sel
    ldr     r1, [r4, #CTX_MENU_SEL]
    eor     r1, r1, #1
    str     r1, [r4, #CTX_MENU_SEL]
    ldr     r1, =432
    str     r1, [r4, #CTX_DEMO_TIMER]

.Lmt_chk_world_sel:
    ldr     r0, [r4, #CTX_PRIMARY_HARD_MODE]
    cmp     r0, #0
    beq     .Lmt_chk_demo_timer
    ldr     r0, [r4, #CTX_FIRE_EDGE]
    cmp     r0, #0
    beq     .Lmt_chk_demo_timer
    ldr     r0, [r4, #CTX_START_PRESSED]
    cmp     r0, #0
    bne     .Lmt_chk_demo_timer

    ldr     r0, [r4, #CTX_WORLD_SEL]
    add     r0, r0, #1
    and     r0, r0, #7
    str     r0, [r4, #CTX_WORLD_SEL]
    ldr     r1, =432
    str     r1, [r4, #CTX_DEMO_TIMER]

    add     r3, r0, #1              @ world_sel + 1
    mov     r0, #1
    str     r0, [sp, #0]            @ stage = 1
    ldr     r1, [r4, #CTX_TIMER_SEC]
    str     r1, [sp, #4]            @ timer_sec
    mov     r1, #0
    str     r1, [sp, #8]            @ is_luigi = 0
    str     r0, [sp, #12]           @ hide_time = 1
    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    bl      nes_hud_update

.Lmt_chk_demo_timer:
    ldr     r0, [r4, #CTX_START_PRESSED]
    ldr     r1, [r4, #CTX_NEXT_STAGE]
    orr     r0, r0, r1
    cmp     r0, #0
    bne     .Lmt_start_game

    ldr     r0, [r4, #CTX_DEMO_TIMER]
    cmp     r0, #0
    ble     .Lmt_static_frame
    sub     r0, r0, #1
    str     r0, [r4, #CTX_DEMO_TIMER]
    cmp     r0, #0
    bne     .Lmt_static_frame

    /* Launch Attract Demo in World 1-1 */
    mov     r0, #1
    str     r0, [r4, #CTX_DEMO_MODE]
    mov     r0, #0
    str     r0, [r4, #CTX_DEMO_IDX]
    ldr     r1, =s_demo_timings
    ldrb    r1, [r1, #0]
    str     r1, [r4, #CTX_DEMO_STEP_FRAMES]

    str     r0, [r4, #CTX_PAUSED]
    str     r0, [r4, #CTX_STAGE_IDX]
    str     r0, [r4, #CTX_IS_BIG]
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_IN_SUBAREA]
    str     r0, [r4, #CTX_CLIMBING_VINE]
    str     r0, [r4, #CTX_HURRY_PLAYED]
    str     r0, [r4, #CTX_HURRY_TIMER]
    str     r0, [r4, #CTX_HURRY_STEP]
    str     r0, [r4, #CTX_WARP_TEXT_DRAWN]
    str     r0, [r4, #CTX_STAR_TIMER]
    str     r0, [r4, #CTX_INVULN]
    str     r0, [r4, #CTX_BUMP_TIMER]

    mov     r1, #1
    bl      nes_stage_load

    bl      compute_max_scroll_x

    mov     r0, #0
    str     r0, [r4, #CTX_CAM_X]
    ldr     r1, =PPU_SCROLL_X
    strh    r0, [r6, r1]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    mov     r0, #(40 << 8)
    str     r0, [r4, #CTX_POS_X]

    mov     r0, r7
    bl      nes_stage_spawn_y
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

    mov     r0, #1
    str     r0, [r4, #CTX_GAME_STATE]
    bl      nes_present_and_wait
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lmt_start_game:
    mov     r0, #0
    str     r0, [r4, #CTX_PAUSED]
    str     r0, [r4, #CTX_DEMO_MODE]

    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_TOP_SCORE]
    cmp     r1, r2
    strhi   r1, [r4, #CTX_TOP_SCORE]

    ldr     r1, [r4, #CTX_MENU_SEL]
    add     r1, r1, #1
    str     r1, [r4, #CTX_NUM_PLAYERS]
    str     r0, [r4, #CTX_CUR_PLAYER]

    ldr     r1, [r4, #CTX_PRIMARY_HARD_MODE]
    cmp     r1, #0
    ldrne   r2, [r4, #CTX_WORLD_SEL]
    bne     .Lmt_w_clamp
    ldr     r1, [r4, #CTX_RUN_HELD]
    cmp     r1, #0
    ldrne   r2, [r4, #CTX_SECONDARY_HARD_MODE]
    moveq   r2, #0
.Lmt_w_clamp:
    cmp     r2, #0
    movlt   r2, #0
    cmp     r2, #7
    movgt   r2, #0

    lsl     r3, r2, #2              @ stage_idx = start_w * 4
    str     r3, [r4, #CTX_STAGE_IDX]

    mov     r1, #3
    str     r1, [r4, #CTX_LIVES]
    str     r0, [r4, #CTX_IS_BIG]
    str     r0, [r4, #CTX_SCORE]
    str     r0, [r4, #CTX_COINS]
    str     r0, [r4, #CTX_STAGE_COINS]

    cmp     r2, #0
    moveq   r1, #1
    movne   r1, #0
    str     r1, [r4, #CTX_HIDDEN_1UP_OK]

    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_IN_SUBAREA]
    str     r0, [r4, #CTX_CLIMBING_VINE]

    /* p_save[0] & p_save[1] = { stage_idx, 3, 0, 0, 0, 0 } */
    add     r12, r4, #CTX_P_SAVE
    mov     r1, #3
    str     r3, [r12, #PSAVE_STAGE_IDX]
    str     r1, [r12, #PSAVE_LIVES]
    str     r0, [r12, #PSAVE_IS_BIG]
    str     r0, [r12, #PSAVE_CHECKPOINT]
    str     r0, [r12, #PSAVE_SCORE]
    str     r0, [r12, #PSAVE_COINS]
    add     r12, r12, #PSAVE_SIZEOF
    str     r3, [r12, #PSAVE_STAGE_IDX]
    str     r1, [r12, #PSAVE_LIVES]
    str     r0, [r12, #PSAVE_IS_BIG]
    str     r0, [r12, #PSAVE_CHECKPOINT]
    str     r0, [r12, #PSAVE_SCORE]
    str     r0, [r12, #PSAVE_COINS]

    str     r0, [r4, #CTX_PRE_MODE]
    str     r0, [r4, #CTX_TIME_UP_FLAG]
    mov     r0, #126
    str     r0, [r4, #CTX_PRE_TIMER]

    mov     r0, #3                  @ lives
    mov     r1, #0                  @ mode = 0
    bl      draw_black_and_hud

    mov     r0, #6
    str     r0, [r4, #CTX_GAME_STATE]
    bl      nes_present_and_wait
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lmt_static_frame:
    ldr     r0, =PPU_OAM
    add     r0, r6, r0
    mov     r1, #64
    bl      nes_asm_clear_oam

    mov     r0, #0
    str     r0, [sp, #16]           @ oam_idx = 0
    str     r0, [sp, #0]            @ attr = 0
    mov     r0, r6
    add     r1, sp, #16
    ldr     r2, [r4, #CTX_POS_X]
    ldr     r3, [r4, #CTX_CAM_X]
    asr     r2, r2, #8
    sub     r2, r2, r3
    ldr     r3, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r3, r3, #8
    bl      nes_draw_small_stand

    ldr     r0, [r4, #CTX_GAME_STATE]
    cmp     r0, #0
    bne     .Lmt_present

    ldr     r0, [r4, #CTX_MENU_SEL]
    cmp     r0, #0
    movne   r9, #156
    moveq   r9, #140                @ cy

    mov     r0, #0x76
    str     r0, [sp, #0]
    mov     r0, #2
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, #68
    mov     r3, r9
    bl      nes_emit_oam_ppu

    mov     r0, #0x77
    str     r0, [sp, #0]
    mov     r0, #2
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, #76
    mov     r3, r9
    bl      nes_emit_oam_ppu

    add     r9, r9, #8
    mov     r0, #0x78
    str     r0, [sp, #0]
    mov     r0, #2
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, #68
    mov     r3, r9
    bl      nes_emit_oam_ppu

    mov     r0, #0x79
    str     r0, [sp, #0]
    mov     r0, #2
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, #76
    mov     r3, r9
    bl      nes_emit_oam_ppu

.Lmt_present:
    bl      nes_present_and_wait
    add     sp, sp, #20
    pop     {r4-r11, pc}
    .size   nes_mode_title, . - nes_mode_title
    .ltorg

/* ============================================================================
 * void nes_mode_interstitial(void);
 *   Handles game_state == 6 (WORLD X-Y / TIME UP / GAME OVER).
 * ============================================================================ */
    .global nes_mode_interstitial
    .type   nes_mode_interstitial, %function
nes_mode_interstitial:
    push    {r4-r11, lr}
    sub     sp, sp, #20             @ 56 bytes (8-aligned)

    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl
    ldr     r8, =nes_ents

    ldr     r9, [r4, #CTX_PRE_TIMER]
    sub     r9, r9, #1
    str     r9, [r4, #CTX_PRE_TIMER]

    ldr     r10, [r4, #CTX_PRE_MODE]
    cmp     r10, #2
    bne     .Lmi_check_done

    ldr     r0, [r4, #CTX_MUSIC_TIMER]
    cmp     r0, #0
    ble     .Lmi_check_done
    subs    r0, r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    bne     .Lmi_check_done

    ldr     r1, =smb_sfx_gameover_len
    ldr     r1, [r1]
    ldr     r2, [r4, #CTX_MUSIC_STEP]
    cmp     r2, r1
    bhs     .Lmi_check_done
    add     r3, r2, #1
    str     r3, [r4, #CTX_MUSIC_STEP]
    add     r2, r2, r2, lsl #1
    ldr     r0, =smb_sfx_gameover
    add     r0, r0, r2, lsl #2
    ldrb    r1, [r0, #SMB_STEP_FRAMES]
    cmp     r1, #0
    moveq   r1, #8
    str     r1, [r4, #CTX_MUSIC_TIMER]
    mov     r1, #0
    bl      nes_play_music_step

.Lmi_check_done:
    cmp     r9, #0
    ble     .Lmi_transition
    cmp     r10, #2
    bne     .Lmi_present
    ldr     r0, [r4, #CTX_START_PRESSED]
    cmp     r0, #0
    beq     .Lmi_present

.Lmi_transition:
    cmp     r10, #1
    bne     .Lmi_chk_mode2

    /* pre_mode == 1 (TIME UP finished) */
    ldr     r0, [r4, #CTX_LIVES]
    cmp     r0, #0
    ble     .Lmi_to_gameover
    mov     r1, #0
    str     r1, [r4, #CTX_PRE_MODE]
    mov     r1, #126
    str     r1, [r4, #CTX_PRE_TIMER]
    mov     r1, #0
    bl      draw_black_and_hud
    b       .Lmi_present

.Lmi_to_gameover:
    mov     r0, #2
    str     r0, [r4, #CTX_PRE_MODE]
    mov     r0, #200
    str     r0, [r4, #CTX_PRE_TIMER]
    mov     r0, #0
    str     r0, [r4, #CTX_MUSIC_STEP]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    mov     r0, #0
    mov     r1, #2
    bl      draw_black_and_hud
    b       .Lmi_present

.Lmi_chk_mode2:
    cmp     r10, #2
    bne     .Lmi_start_stage

    /* pre_mode == 2 (GAME OVER finished) */
    ldr     r0, [r4, #CTX_NUM_PLAYERS]
    cmp     r0, #2
    bne     .Lmi_go_title
    ldr     r1, [r4, #CTX_CUR_PLAYER]
    eor     r2, r1, #1              @ other = cur_player ^ 1
    mov     r3, #PSAVE_SIZEOF
    mul     r3, r2, r3
    add     r12, r4, #CTX_P_SAVE
    add     r12, r12, r3
    ldr     r0, [r12, #PSAVE_LIVES]
    cmp     r0, #0
    ble     .Lmi_go_title

    str     r2, [r4, #CTX_CUR_PLAYER]
    ldr     r1, [r12, #PSAVE_STAGE_IDX]
    str     r1, [r4, #CTX_STAGE_IDX]
    str     r0, [r4, #CTX_LIVES]
    ldr     r1, [r12, #PSAVE_IS_BIG]
    str     r1, [r4, #CTX_IS_BIG]
    ldr     r1, [r12, #PSAVE_SCORE]
    str     r1, [r4, #CTX_SCORE]
    ldr     r1, [r12, #PSAVE_COINS]
    str     r1, [r4, #CTX_COINS]
    ldr     r1, [r12, #PSAVE_CHECKPOINT]
    str     r1, [r4, #CTX_CHECKPOINT_REACHED]

    mov     r1, #0
    str     r1, [r4, #CTX_PRE_MODE]
    mov     r1, #126
    str     r1, [r4, #CTX_PRE_TIMER]
    mov     r1, #0
    bl      draw_black_and_hud
    b       .Lmi_present

.Lmi_go_title:
    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r0, [r1, #0]            @ world
    sub     r0, r0, #1
    str     r0, [r4, #CTX_SECONDARY_HARD_MODE]

    ldr     r0, [r4, #CTX_SCORE]
    ldr     r1, [r4, #CTX_TOP_SCORE]
    cmp     r0, r1
    strhi   r0, [r4, #CTX_TOP_SCORE]

    mov     r0, #3
    str     r0, [r4, #CTX_LIVES]
    mov     r0, #0
    str     r0, [r4, #CTX_SCORE]
    str     r0, [r4, #CTX_COINS]
    bl      return_to_title_reload
    b       .Lmi_present

.Lmi_start_stage:
    /* pre_mode == 0 (WORLD X-Y finished -> start stage) */
    mov     r0, #0
    str     r0, [r4, #CTX_IN_SUBAREA]
    str     r0, [r4, #CTX_CLIMBING_VINE]
    str     r0, [r4, #CTX_HURRY_PLAYED]
    str     r0, [r4, #CTX_HURRY_TIMER]
    str     r0, [r4, #CTX_HURRY_STEP]
    str     r0, [r4, #CTX_WARP_TEXT_DRAWN]
    str     r0, [r4, #CTX_STAR_TIMER]
    str     r0, [r4, #CTX_INVULN]
    str     r0, [r4, #CTX_BUMP_TIMER]
    str     r0, [r4, #CTX_COIN_BLOCK_TIMER]
    str     r0, [r4, #CTX_STAGE_COINS]
    str     r0, [r4, #CTX_RUN_HOLD_TIMER]
    str     r0, [r4, #CTX_PIPE_ANIM_TIMER]
    str     r0, [r4, #CTX_FIRE_THROW_TIMER]
    str     r0, [r4, #CTX_CASTLE_LOOP_OK]
    str     r0, [r4, #CTX_CASTLE_LOOP_CHECKS]
    str     r0, [r4, #CTX_MUSIC_STEP]
    str     r0, [r4, #CTX_VEL_X]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_JUMP_LATCH)]

    mvn     r0, #0                  @ -1
    str     r0, [r4, #CTX_ACTIVE_COIN_COL]
    str     r0, [r4, #CTX_ACTIVE_COIN_ROW]
    str     r0, [r4, #CTX_LAST_LOOP_PAGE]

    mov     r0, #20
    str     r0, [r4, #CTX_GAME_TIMER_TICKS]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    mov     r0, #0x0020
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_HOLD)]
    mov     r0, #0x0070
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_FALL)]

    ldr     r0, [r4, #CTX_PRIMARY_HARD_MODE]
    ldr     r1, =EMGR_HARD_MODE
    strb    r0, [r8, r1]

    ldr     r0, [r4, #CTX_STAGE_IDX]
    mov     r1, #1
    bl      nes_stage_load

    ldr     r0, [r4, #CTX_HIDDEN_1UP_OK]
    cmp     r0, #0
    bne     .Lmi_clr_h1up_done

    ldr     r1, =LVL_WIDTH_COLS
    ldr     r9, [r7, r1]            @ width_cols
    ldr     r10, =LVL_META
    add     r10, r7, r10            @ row_ptr = &lvl.meta[0][0]
    mov     r11, #0                 @ r = 0..12
    mov     r2, #0                  @ META_NONE
.Lmi_h1_row:
    mov     r3, #0                  @ c = 0..width_cols-1
.Lmi_h1_col:
    cmp     r3, r9
    bge     .Lmi_h1_next_row
    ldrb    r0, [r10, r3]
    cmp     r0, #META_HIDDEN_1UP
    strbeq  r2, [r10, r3]
    add     r3, r3, #1
    b       .Lmi_h1_col
.Lmi_h1_next_row:
    add     r10, r10, #NES_LEVEL_MAX_COLS
    add     r11, r11, #1
    cmp     r11, #NES_LEVEL_ROWS
    blt     .Lmi_h1_row

.Lmi_clr_h1up_done:
    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r9, [r1, #0]            @ world
    ldrb    r10, [r1, #1]           @ stage
    cmp     r10, #1
    moveq   r0, #0
    streq   r0, [r4, #CTX_HIDDEN_1UP_OK]

    bl      compute_max_scroll_x

    ldr     r0, [r4, #CTX_CHECKPOINT_REACHED]
    cmp     r0, #0
    beq     .Lmi_no_cp

    mov     r0, r9
    mov     r1, r10
    bl      nes_halfway_col
    mov     r9, r0                  @ cp_col
    cmp     r9, #0
    ble     .Lmi_no_cp
    ldr     r1, =LVL_WIDTH_COLS
    ldr     r10, [r7, r1]           @ width_cols
    cmp     r9, r10
    bge     .Lmi_no_cp

    cmp     r9, #4
    subgt   r0, r9, #3
    lslgt   r0, r0, #4
    movle   r0, #0
    ldr     r1, [r4, #CTX_MAX_SCROLL_X]
    cmp     r0, r1
    movgt   r0, r1
    str     r0, [r4, #CTX_CAM_X]

    asr     r11, r0, #4             @ sc = cam_x >> 4
    mov     r0, r11                 @ c = sc
    add     r1, r11, #18            @ limit = sc + 18
    cmp     r1, r10
    movgt   r1, r10
    mov     r10, r1                 @ r10 = min(sc + 18, width_cols)
    str     r0, [sp, #16]           @ reuse [sp+16] as loop c
.Lmi_cp_stream:
    ldr     r0, [sp, #16]
    cmp     r0, r10
    bge     .Lmi_cp_stream_done
    mov     r2, r0
    mov     r0, r7
    mov     r1, r6
    bl      nes_level_stream_col
    ldr     r0, [sp, #16]
    add     r0, r0, #1
    str     r0, [sp, #16]
    b       .Lmi_cp_stream
.Lmi_cp_stream_done:
    add     r11, r11, #17
    str     r11, [r4, #CTX_LAST_STREAMED_COL]
    lsl     r0, r9, #12             @ (cp_col * 16) << 8
    str     r0, [r4, #CTX_POS_X]
    b       .Lmi_set_scroll

.Lmi_no_cp:
    mov     r0, #0
    str     r0, [r4, #CTX_CAM_X]
    mov     r0, #(48 << 8)
    str     r0, [r4, #CTX_POS_X]

.Lmi_set_scroll:
    ldr     r0, [r4, #CTX_CAM_X]
    ldr     r1, =511
    and     r0, r0, r1
    ldr     r1, =PPU_SCROLL_X
    strh    r0, [r6, r1]

    mov     r0, r7
    bl      nes_stage_spawn_y
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

    mov     r0, #0
    bl      hud_update_cur

    mov     r0, #1
    str     r0, [r4, #CTX_GAME_STATE]

.Lmi_present:
    bl      nes_present_and_wait
    add     sp, sp, #20
    pop     {r4-r11, pc}
    .size   nes_mode_interstitial, . - nes_mode_interstitial
    .ltorg

/* ============================================================================
 * void nes_mode_flagpole(void);
 *   Handles game_state == 3 (Flagpole slide -> castle walk -> timer -> fireworks).
 * ============================================================================ */
    .global nes_mode_flagpole
    .type   nes_mode_flagpole, %function
nes_mode_flagpole:
    push    {r4-r11, lr}
    sub     sp, sp, #20             @ 56 bytes (8-aligned); [sp+16]=oam_idx

    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl

    ldr     r9, [r4, #CTX_FLAG_ANIM]
    add     r9, r9, #1
    str     r9, [r4, #CTX_FLAG_ANIM]

    ldr     r10, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r10, r10, #8            @ py
    cmp     r10, #192
    bge     .Lmf_chk_walk
    cmp     r9, #80
    bge     .Lmf_chk_walk

    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    add     r0, r0, #(2 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    ldr     r0, [r4, #CTX_FLAG_Y]
    cmp     r0, #176
    addlt   r0, r0, #2
    strlt   r0, [r4, #CTX_FLAG_Y]
    b       .Lmf_music

.Lmf_chk_walk:
    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #12
    ldr     r1, =LVL_FLAG_COL
    ldr     r1, [r7, r1]
    add     r1, r1, #5
    cmp     r0, r1
    bge     .Lmf_chk_timer

    ldr     r0, [r4, #CTX_POS_X]
    add     r0, r0, #(1 << 8)
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(192 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    bl      update_scroll_cam
    b       .Lmf_music

.Lmf_chk_timer:
    ldr     r0, [r4, #CTX_TIMER_SEC]
    cmp     r0, #0
    ble     .Lmf_chk_fw_timer

    cmp     r0, #8
    movge   r1, #8
    movlt   r1, r0                  @ step
    sub     r0, r0, r1
    str     r0, [r4, #CTX_TIMER_SEC]
    mov     r2, #50
    mul     r3, r1, r2
    ldr     r0, [r4, #CTX_SCORE]
    add     r0, r0, r3
    str     r0, [r4, #CTX_SCORE]

    ldr     r12, =nes_flt_1318_5
    vldr    s0, [r12]
    mov     r0, #1
    mov     r1, #18
    mov     r2, #SYNTH_SQUARE
    mov     r3, #55
    bl      audio_note
    b       .Lmf_music

.Lmf_chk_fw_timer:
    ldr     r0, [r4, #CTX_FW_TIMER]
    cmp     r0, #0
    ble     .Lmf_chk_fireworks
    sub     r0, r0, #1
    str     r0, [r4, #CTX_FW_TIMER]
    b       .Lmf_music

.Lmf_chk_fireworks:
    ldr     r0, [r4, #CTX_FLAG_FIREWORKS]
    cmp     r0, #0
    ble     .Lmf_chk_finish

    ldr     r1, [r4, #CTX_FW_DELAY]
    cmp     r1, #0
    ble     .Lmf_spawn_fw
    sub     r1, r1, #1
    str     r1, [r4, #CTX_FW_DELAY]
    b       .Lmf_music

.Lmf_spawn_fw:
    sub     r0, r0, #1
    str     r0, [r4, #CTX_FLAG_FIREWORKS]
    ldr     r1, [r4, #CTX_FW_IDX]
    add     r1, r1, #1
    str     r1, [r4, #CTX_FW_IDX]
    mov     r1, #15
    str     r1, [r4, #CTX_FW_TIMER]
    mov     r1, #12
    str     r1, [r4, #CTX_FW_DELAY]
    ldr     r1, [r4, #CTX_SCORE]
    add     r1, r1, #500
    str     r1, [r4, #CTX_SCORE]

    ldr     r12, =nes_flt_180
    vldr    s0, [r12]
    mov     r0, #2
    mov     r1, #120
    mov     r2, #SYNTH_NOISE
    mov     r3, #95
    bl      audio_note
    b       .Lmf_music

.Lmf_chk_finish:
    cmp     r9, #170
    ble     .Lmf_music
    /* flag_fireworks == 0 and fw_timer == 0 already verified */
    ldr     r0, [r4, #CTX_STAGE_IDX]
    ldr     r1, =nes_stages_tbl
    add     r1, r1, r0, lsl #2
    ldrb    r2, [r1, #1]            @ stage
    cmp     r2, #3
    bne     .Lmf_advance
    ldrb    r0, [r1, #0]            @ world
    sub     r0, r0, #1              @ w0 = world - 1
    cmp     r0, #0
    blt     .Lmf_advance
    cmp     r0, #8
    bge     .Lmf_advance
    ldr     r1, =s_h1up_req
    ldr     r1, [r1, r0, lsl #2]
    ldr     r2, [r4, #CTX_STAGE_COINS]
    cmp     r2, r1
    movhs   r3, #1
    strhs   r3, [r4, #CTX_HIDDEN_1UP_OK]

.Lmf_advance:
    bl      advance_to_next_stage
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lmf_music:
    ldr     r0, [r4, #CTX_MUSIC_TIMER]
    cmp     r0, #0
    beq     .Lmf_render
    subs    r0, r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    bne     .Lmf_render

    ldr     r1, =smb_sfx_flagpole_len
    ldr     r1, [r1]
    ldr     r2, [r4, #CTX_MUSIC_STEP]
    cmp     r2, r1
    bhs     .Lmf_render
    add     r3, r2, #1
    str     r3, [r4, #CTX_MUSIC_STEP]
    add     r2, r2, r2, lsl #1
    ldr     r0, =smb_sfx_flagpole
    add     r0, r0, r2, lsl #2
    ldrb    r1, [r0, #SMB_STEP_FRAMES]
    cmp     r1, #0
    moveq   r1, #6
    str     r1, [r4, #CTX_MUSIC_TIMER]
    mov     r1, #0
    bl      nes_play_music_step

.Lmf_render:
    ldr     r0, =PPU_OAM
    add     r0, r6, r0
    mov     r1, #64
    bl      nes_asm_clear_oam

    mov     r0, #0
    str     r0, [sp, #16]           @ oam_idx = 0

    ldr     r0, [r4, #CTX_POS_X]
    asr     r1, r0, #12
    ldr     r2, =LVL_FLAG_COL
    ldr     r2, [r7, r2]
    add     r3, r2, #5
    cmp     r1, r3
    bge     .Lmf_draw_flag

    cmp     r10, #192
    bge     .Lmf_walk_pose
    cmp     r9, #80
    bge     .Lmf_walk_pose
    ldr     r1, [r4, #CTX_IS_BIG]
    cmp     r1, #0
    movne   r11, #7
    moveq   r11, #9
    b       .Lmf_draw_mario

.Lmf_walk_pose:
    asr     r0, r9, #2
    mov     r1, #3
    bl      nes_udivmod
    add     r11, r1, #1

.Lmf_draw_mario:
    ldr     r1, [r4, #CTX_IS_BIG]
    cmp     r1, #0
    movne   r1, #1
    moveq   r1, #0
    str     r1, [sp, #0]            @ size_mode
    str     r11, [sp, #4]           @ pose
    mov     r1, #0
    str     r1, [sp, #8]            @ facing_left = 0
    str     r1, [sp, #12]           @ behind_bg = 0

    ldr     r2, [r4, #CTX_POS_X]
    ldr     r3, [r4, #CTX_CAM_X]
    asr     r2, r2, #8
    sub     r2, r2, r3              @ mx
    ldr     r3, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r3, r3, #8              @ my
    mov     r0, r6
    add     r1, sp, #16
    bl      nes_draw_mario_sprite

.Lmf_draw_flag:
    ldr     r2, =LVL_FLAG_COL
    ldr     r2, [r7, r2]
    lsl     r2, r2, #4
    ldr     r3, [r4, #CTX_CAM_X]
    sub     r2, r2, r3
    sub     r9, r2, #8              @ fx
    ldr     r10, [r4, #CTX_FLAG_Y]  @ flag_y

    mov     r0, #0x7E
    str     r0, [sp, #0]
    mov     r0, #1
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, r10
    bl      nes_emit_oam_ppu

    add     r9, r9, #8              @ fx + 8
    mov     r0, #0x7F
    str     r0, [sp, #0]
    mov     r0, #1
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, r10
    bl      nes_emit_oam_ppu

    add     r10, r10, #8            @ flag_y + 8
    mov     r0, #0x7E
    str     r0, [sp, #0]
    mov     r0, #1
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, r10
    bl      nes_emit_oam_ppu

    /* Fireworks sprite overlay */
    ldr     r0, [r4, #CTX_FW_TIMER]
    cmp     r0, #0
    ble     .Lmf_hud

    rsb     r0, r0, #15             @ 15 - fw_timer
    mov     r1, #5
    bl      nes_sdivmod
    cmp     r0, #0
    movlt   r0, #0
    cmp     r0, #2
    movgt   r0, #2
    ldr     r1, =s_fw_tiles
    ldrb    r11, [r1, r0]           @ fwt

    ldr     r0, [r4, #CTX_FW_IDX]
    cmp     r0, #0
    subgt   r0, r0, #1
    movle   r0, #0
    mov     r1, #6
    bl      nes_udivmod             @ pi in r1
    ldr     r2, =s_fw_pos
    add     r2, r2, r1, lsl #1
    ldrb    r9, [r2, #0]            @ fwx
    ldrb    r10, [r2, #1]           @ fwy

    str     r11, [sp, #0]
    mov     r0, #2
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    mov     r3, r10
    bl      nes_emit_oam_ppu

    str     r11, [sp, #0]
    mov     r0, #(2 | NES_OAM_FLIP_H)
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    mov     r3, r10
    bl      nes_emit_oam_ppu

    str     r11, [sp, #0]
    mov     r0, #(2 | NES_OAM_FLIP_V)
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    mov     r2, r9
    add     r3, r10, #8
    bl      nes_emit_oam_ppu

    str     r11, [sp, #0]
    mov     r0, #(2 | NES_OAM_FLIP_H | NES_OAM_FLIP_V)
    str     r0, [sp, #4]
    mov     r0, r6
    add     r1, sp, #16
    add     r2, r9, #8
    add     r3, r10, #8
    bl      nes_emit_oam_ppu

.Lmf_hud:
    mov     r0, #0
    bl      hud_update_cur
    bl      nes_present_and_wait

    add     sp, sp, #20
    pop     {r4-r11, pc}
    .size   nes_mode_flagpole, . - nes_mode_flagpole
    .ltorg

/* ============================================================================
 * void nes_mode_castle(void);
 *   Handles game_state == 5 (Bridge collapse -> Bowser fall -> rescue dialog).
 * ============================================================================ */
    .global nes_mode_castle
    .type   nes_mode_castle, %function
nes_mode_castle:
    push    {r4-r11, lr}
    sub     sp, sp, #20             @ 56 bytes (8-aligned); [sp+16]=oam_idx

    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl
    ldr     r8, =nes_ents

    ldr     r9, [r4, #CTX_CASTLE_TIMER]
    add     r9, r9, #1
    str     r9, [r4, #CTX_CASTLE_TIMER]

    ldr     r10, [r4, #CTX_BRIDGE_STEP]
    cmp     r10, #13
    bge     .Lmc_bowser_fall

    mov     r0, r9
    mov     r1, #3
    bl      nes_udivmod
    cmp     r1, #1
    bne     .Lmc_bowser_fall

    ldr     r0, =LVL_AXE_COL
    ldr     r0, [r7, r0]
    sub     r0, r0, #1
    sub     r11, r0, r10            @ bc = axe_col - 1 - bridge_step
    add     r10, r10, #1
    str     r10, [r4, #CTX_BRIDGE_STEP]

    cmp     r11, #0
    blt     .Lmc_chk_bridge13
    ldr     r1, =(LVL_META + 8 * NES_LEVEL_MAX_COLS)
    add     r1, r7, r1
    ldrb    r0, [r1, r11]
    cmp     r0, #META_BRIDGE
    bne     .Lmc_chk_bridge13

    mov     r0, #META_NONE
    str     r0, [sp, #0]
    mov     r0, r7
    mov     r1, r11
    mov     r2, #8
    mov     r3, #MT_SMB_EMPTY
    bl      nes_level_set_tile

    mov     r0, r7
    mov     r1, r6
    mov     r2, r11
    bl      nes_level_stream_col

    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_BRICK
    bl      nes_sfx_trigger

.Lmc_chk_bridge13:
    cmp     r10, #13
    bne     .Lmc_bowser_fall

    mov     r0, r8
    mov     r1, #NES_MAX_ENEMIES
    mov     r2, #1
    mov     r3, #0
.Lmc_flip_bowser:
    ldrb    r12, [r0, #ENT_ACTIVE]
    cmp     r12, #0
    beq     .Lmc_fb_next
    ldrb    r12, [r0, #ENT_TYPE]
    cmp     r12, #ENT_BOWSER
    bne     .Lmc_fb_next
    strb    r2, [r0, #ENT_FLIPPED]
    str     r3, [r0, #ENT_VEL_Y]
    str     r3, [r0, #ENT_VEL_X]
.Lmc_fb_next:
    add     r0, r0, #ENT_SIZEOF
    subs    r1, r1, #1
    bne     .Lmc_flip_bowser

    add     r0, r4, #CTX_SFX
    mov     r1, #SFX_BOWSER_FALL
    bl      nes_sfx_trigger

.Lmc_bowser_fall:
    mov     r0, r8
    mov     r1, #NES_MAX_ENEMIES
    mov     r2, #0
.Lmc_fall_loop:
    ldrb    r12, [r0, #ENT_ACTIVE]
    cmp     r12, #0
    beq     .Lmc_fl_next
    ldrb    r12, [r0, #ENT_TYPE]
    cmp     r12, #ENT_BOWSER
    bne     .Lmc_fl_next
    ldrb    r12, [r0, #ENT_FLIPPED]
    cmp     r12, #0
    beq     .Lmc_fl_next
    ldr     r3, [r0, #ENT_VEL_Y]
    add     r3, r3, #0x0040
    str     r3, [r0, #ENT_VEL_Y]
    ldr     r12, [r0, #ENT_POS_Y]
    add     r12, r12, r3
    str     r12, [r0, #ENT_POS_Y]
    asr     r12, r12, #8
    cmp     r12, #(NES_SCREEN_H + 16)
    strbgt  r2, [r0, #ENT_ACTIVE]
.Lmc_fl_next:
    add     r0, r0, #ENT_SIZEOF
    subs    r1, r1, #1
    bne     .Lmc_fall_loop

    /* Walk Mario past axe if bridge_step >= 13 */
    cmp     r10, #13
    blt     .Lmc_chk_96
    ldr     r0, [r4, #CTX_POS_X]
    asr     r1, r0, #12
    ldr     r2, =LVL_AXE_COL
    ldr     r2, [r7, r2]
    add     r2, r2, #5
    cmp     r1, r2
    bge     .Lmc_chk_96
    add     r0, r0, #(1 << 8)
    str     r0, [r4, #CTX_POS_X]
    bl      update_scroll_cam
    b       .Lmc_music

.Lmc_chk_96:
    cmp     r9, #96
    bne     .Lmc_chk_144
    mov     r0, #0x30
    ldr     r1, =(PPU_PAL_BG + 2 * 4 + 1)
    strb    r0, [r6, r1]
    ldr     r0, [r4, #CTX_CUR_PLAYER]
    cmp     r0, #1
    ldreq   r0, =str_thank_luigi
    ldrne   r0, =str_thank_mario
    str     r0, [sp, #0]
    mov     r0, r6
    ldr     r1, [r4, #CTX_CAM_X]
    mov     r2, #8
    mov     r3, #9
    bl      nes_nt_puts_screen
    b       .Lmc_music

.Lmc_chk_144:
    cmp     r9, #144
    bne     .Lmc_chk_192
    ldr     r0, [r4, #CTX_STAGE_IDX]
    cmp     r0, #(NES_NUM_STAGES - 1)
    bne     .Lmc_not_final_144
    ldr     r0, =str_quest_over
    str     r0, [sp, #0]
    mov     r0, r6
    ldr     r1, [r4, #CTX_CAM_X]
    mov     r2, #6
    mov     r3, #12
    bl      nes_nt_puts_screen
    b       .Lmc_music
.Lmc_not_final_144:
    ldr     r0, =str_princess_1
    str     r0, [sp, #0]
    mov     r0, r6
    ldr     r1, [r4, #CTX_CAM_X]
    mov     r2, #5
    mov     r3, #12
    bl      nes_nt_puts_screen
    ldr     r0, =str_princess_2
    str     r0, [sp, #0]
    mov     r0, r6
    ldr     r1, [r4, #CTX_CAM_X]
    mov     r2, #8
    mov     r3, #14
    bl      nes_nt_puts_screen
    b       .Lmc_music

.Lmc_chk_192:
    ldr     r11, [r4, #CTX_STAGE_IDX]
    cmp     r11, #(NES_NUM_STAGES - 1)
    bne     .Lmc_chk_nonfinal_end
    cmp     r9, #192
    bne     .Lmc_chk_240
    ldr     r0, =str_new_quest
    str     r0, [sp, #0]
    mov     r0, r6
    ldr     r1, [r4, #CTX_CAM_X]
    mov     r2, #3
    mov     r3, #15
    bl      nes_nt_puts_screen
    b       .Lmc_music

.Lmc_chk_240:
    cmp     r9, #240
    bne     .Lmc_chk_240_gt
    ldr     r0, =str_push_b
    str     r0, [sp, #0]
    mov     r0, r6
    ldr     r1, [r4, #CTX_CAM_X]
    mov     r2, #1
    mov     r3, #18
    bl      nes_nt_puts_screen
    b       .Lmc_music

.Lmc_chk_240_gt:
    cmp     r9, #240
    ble     .Lmc_music
    ldr     r0, [r4, #CTX_FIRE_EDGE]
    ldr     r1, [r4, #CTX_NEXT_STAGE]
    orr     r0, r0, r1
    cmp     r0, #0
    beq     .Lmc_music

    bl      nes_audio_silence_bgm
    mov     r0, #1
    str     r0, [r4, #CTX_PRIMARY_HARD_MODE]
    mov     r0, #0
    str     r0, [r4, #CTX_WORLD_SEL]
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]
    str     r0, [r4, #CTX_TITLE_ARMED]
    str     r0, [r4, #CTX_GAME_STATE]
    mov     r0, #3
    str     r0, [r4, #CTX_LIVES]

    mov     r0, r6
    ldr     r1, [r4, #CTX_TOP_SCORE]
    bl      nes_draw_title_screen

    mov     r0, #1
    str     r0, [sp, #0]
    ldr     r1, [r4, #CTX_TIMER_SEC]
    str     r1, [sp, #4]
    mov     r1, #0
    str     r1, [sp, #8]
    str     r0, [sp, #12]
    mov     r0, r6
    ldr     r1, [r4, #CTX_SCORE]
    ldr     r2, [r4, #CTX_COINS]
    mov     r3, #1
    bl      nes_hud_update

    bl      nes_present_and_wait
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lmc_chk_nonfinal_end:
    cmp     r9, #260
    ble     .Lmc_music
    bl      advance_to_next_stage
    add     sp, sp, #20
    pop     {r4-r11, pc}

.Lmc_music:
    ldr     r0, [r4, #CTX_MUSIC_TIMER]
    cmp     r0, #0
    beq     .Lmc_render
    subs    r0, r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    bne     .Lmc_render

    ldr     r0, [r4, #CTX_STAGE_IDX]
    cmp     r0, #(NES_NUM_STAGES - 1)
    ldreq   r0, =smb_mus_ending
    ldreq   r1, =smb_mus_ending_len
    ldrne   r0, =smb_sfx_world_clear
    ldrne   r1, =smb_sfx_world_clear_len
    ldr     r1, [r1]
    ldr     r2, [r4, #CTX_MUSIC_STEP]
    cmp     r2, r1
    bhs     .Lmc_render
    add     r3, r2, #1
    str     r3, [r4, #CTX_MUSIC_STEP]
    add     r2, r2, r2, lsl #1
    add     r0, r0, r2, lsl #2
    ldrb    r1, [r0, #SMB_STEP_FRAMES]
    cmp     r1, #0
    moveq   r1, #6
    str     r1, [r4, #CTX_MUSIC_TIMER]
    mov     r1, #0
    bl      nes_play_music_step

.Lmc_render:
    ldr     r0, =PPU_OAM
    add     r0, r6, r0
    mov     r1, #64
    bl      nes_asm_clear_oam

    mov     r0, #0
    str     r0, [sp, #16]           @ oam_idx = 0

    mov     r11, #0                 @ pose = 0
    cmp     r10, #13
    blt     .Lmc_draw_mario
    ldr     r0, [r4, #CTX_POS_X]
    asr     r0, r0, #12
    ldr     r1, =LVL_AXE_COL
    ldr     r1, [r7, r1]
    add     r1, r1, #5
    cmp     r0, r1
    bge     .Lmc_draw_mario
    lsr     r0, r9, #2
    mov     r1, #3
    bl      nes_udivmod
    add     r11, r1, #1

.Lmc_draw_mario:
    ldr     r0, [r4, #CTX_IS_BIG]
    cmp     r0, #0
    movne   r0, #1
    moveq   r0, #0
    str     r0, [sp, #0]
    str     r11, [sp, #4]
    mov     r0, #0
    str     r0, [sp, #8]
    str     r0, [sp, #12]
    ldr     r2, [r4, #CTX_POS_X]
    ldr     r3, [r4, #CTX_CAM_X]
    asr     r2, r2, #8
    sub     r2, r2, r3
    ldr     r3, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r3, r3, #8
    mov     r0, r6
    add     r1, sp, #16
    bl      nes_draw_mario_sprite

    add     r0, sp, #16
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r6
    ldr     r2, [r4, #CTX_CAM_X]
    ldr     r3, [r4, #CTX_FRAME]
    bl      nes_entities_render

    mov     r0, #0
    bl      hud_update_cur
    bl      nes_present_and_wait

    add     sp, sp, #20
    pop     {r4-r11, pc}
    .size   nes_mode_castle, . - nes_mode_castle
    .ltorg

/* ============================================================================
 * void nes_mode_death(void);
 *   Handles game_state == 4 (Death hop + 180-frame jingle -> switch/respawn).
 * ============================================================================ */
    .global nes_mode_death
    .type   nes_mode_death, %function
nes_mode_death:
    push    {r4-r11, lr}
    sub     sp, sp, #12             @ 9*4 + 12 = 48 (8-aligned); [sp+8]=oam_idx

    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl
    ldr     r8, =nes_ents

    ldr     r9, [r4, #CTX_DEATH_TIMER]
    add     r9, r9, #1
    str     r9, [r4, #CTX_DEATH_TIMER]

    ldr     r10, [r4, #CTX_DEATH_IS_PIT]
    cmp     r10, #0
    bne     .Lmd_music
    cmp     r9, #24
    ble     .Lmd_music
    ldr     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    add     r0, r0, #0x0028
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_VEL_Y)]
    ldr     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    add     r1, r1, r0
    str     r1, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

.Lmd_music:
    ldr     r0, [r4, #CTX_MUSIC_TIMER]
    cmp     r0, #0
    beq     .Lmd_render
    subs    r0, r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    bne     .Lmd_render

    ldr     r1, =smb_sfx_death_len
    ldr     r1, [r1]
    ldr     r2, [r4, #CTX_MUSIC_STEP]
    cmp     r2, r1
    bhs     .Lmd_render
    add     r3, r2, #1
    str     r3, [r4, #CTX_MUSIC_STEP]
    add     r2, r2, r2, lsl #1
    ldr     r0, =smb_sfx_death
    add     r0, r0, r2, lsl #2
    ldrb    r1, [r0, #SMB_STEP_FRAMES]
    cmp     r1, #0
    moveq   r1, #6
    str     r1, [r4, #CTX_MUSIC_TIMER]
    mov     r1, #0
    bl      nes_play_music_step

.Lmd_render:
    ldr     r0, =PPU_OAM
    add     r0, r6, r0
    mov     r1, #64
    bl      nes_asm_clear_oam

    mov     r0, #0
    str     r0, [sp, #8]            @ oam_idx = 0

    cmp     r10, #0
    bne     .Lmd_render_ents
    ldr     r1, [r4, #CTX_POS_X]
    ldr     r2, [r4, #CTX_CAM_X]
    asr     r1, r1, #8
    sub     r1, r1, r2              @ dx
    cmp     r1, #0
    blt     .Lmd_render_ents
    cmp     r1, #(NES_SCREEN_W - 8)
    bge     .Lmd_render_ents

    ldr     r2, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]
    asr     r2, r2, #8              @ dy
    ldr     r11, =PPU_OAM
    add     r11, r6, r11            @ &ppu.oam[0]
    ldr     r3, [sp, #8]            @ oam_idx

    cmp     r2, #0
    blt     .Lmd_bot_row
    cmp     r2, #NES_SCREEN_H
    bge     .Lmd_bot_row

    add     r12, r11, r3, lsl #2
    strb    r2, [r12, #OAM_Y]
    mov     r0, #0x9E
    strb    r0, [r12, #OAM_TILE]
    mov     r0, #0
    strb    r0, [r12, #OAM_ATTR]
    strb    r1, [r12, #OAM_X]
    add     r3, r3, #1

    add     r12, r11, r3, lsl #2
    strb    r2, [r12, #OAM_Y]
    mov     r0, #0x9E
    strb    r0, [r12, #OAM_TILE]
    mov     r0, #NES_OAM_FLIP_H
    strb    r0, [r12, #OAM_ATTR]
    add     r0, r1, #8
    strb    r0, [r12, #OAM_X]
    add     r3, r3, #1

.Lmd_bot_row:
    add     r2, r2, #8              @ dy + 8
    cmp     r2, #0
    blt     .Lmd_store_oam_idx
    cmp     r2, #NES_SCREEN_H
    bge     .Lmd_store_oam_idx

    add     r12, r11, r3, lsl #2
    strb    r2, [r12, #OAM_Y]
    mov     r0, #0x9F
    strb    r0, [r12, #OAM_TILE]
    mov     r0, #0
    strb    r0, [r12, #OAM_ATTR]
    strb    r1, [r12, #OAM_X]
    add     r3, r3, #1

    add     r12, r11, r3, lsl #2
    strb    r2, [r12, #OAM_Y]
    mov     r0, #0x9F
    strb    r0, [r12, #OAM_TILE]
    mov     r0, #NES_OAM_FLIP_H
    strb    r0, [r12, #OAM_ATTR]
    add     r0, r1, #8
    strb    r0, [r12, #OAM_X]
    add     r3, r3, #1

.Lmd_store_oam_idx:
    str     r3, [sp, #8]

.Lmd_render_ents:
    add     r0, sp, #8
    str     r0, [sp, #0]
    mov     r0, r8
    mov     r1, r6
    ldr     r2, [r4, #CTX_CAM_X]
    ldr     r3, [r4, #CTX_DEATH_FREEZE_FRAME]
    bl      nes_entities_render

    mov     r0, r6
    ldr     r1, =nes_fb
    bl      nes_ppu_render_frame

    ldr     r0, [r4, #CTX_FB]
    ldr     r1, =nes_fb
    mov     r2, #NES_SCREEN_W
    mov     r3, #NES_SCREEN_H
    bl      nes_blit_scaled_to_fb

    ldr     r0, [r4, #CTX_FRAME]
    add     r0, r0, #1
    str     r0, [r4, #CTX_FRAME]

    cmp     r9, #180
    blt     .Lmd_wait

    bl      nes_audio_silence_bgm

    ldr     r0, [r4, #CTX_DEMO_MODE]
    cmp     r0, #0
    beq     .Lmd_normal_death

    bl      return_to_title_reload
    b       .Lmd_wait

.Lmd_normal_death:
    ldr     r0, [r4, #CTX_LIVES]
    sub     r0, r0, #1
    str     r0, [r4, #CTX_LIVES]
    mov     r1, #0
    str     r1, [r4, #CTX_IS_BIG]

    /* Save current player into p_save[cur_player] */
    ldr     r2, [r4, #CTX_CUR_PLAYER]
    mov     r3, #PSAVE_SIZEOF
    mul     r3, r2, r3
    add     r12, r4, #CTX_P_SAVE
    add     r12, r12, r3
    ldr     r1, [r4, #CTX_STAGE_IDX]
    str     r1, [r12, #PSAVE_STAGE_IDX]
    str     r0, [r12, #PSAVE_LIVES]
    mov     r1, #0
    str     r1, [r12, #PSAVE_IS_BIG]
    ldr     r1, [r4, #CTX_CHECKPOINT_REACHED]
    str     r1, [r12, #PSAVE_CHECKPOINT]
    ldr     r1, [r4, #CTX_SCORE]
    str     r1, [r12, #PSAVE_SCORE]
    ldr     r1, [r4, #CTX_COINS]
    str     r1, [r12, #PSAVE_COINS]

    /* If lives > 0 && num_players == 2 && p_save[other].lives > 0: switch player */
    cmp     r0, #0
    ble     .Lmd_next_screen
    ldr     r1, [r4, #CTX_NUM_PLAYERS]
    cmp     r1, #2
    bne     .Lmd_next_screen
    eor     r2, r2, #1
    mov     r3, #PSAVE_SIZEOF
    mul     r3, r2, r3
    add     r12, r4, #CTX_P_SAVE
    add     r12, r12, r3
    ldr     r1, [r12, #PSAVE_LIVES]
    cmp     r1, #0
    ble     .Lmd_next_screen

    str     r2, [r4, #CTX_CUR_PLAYER]
    ldr     r0, [r12, #PSAVE_STAGE_IDX]
    str     r0, [r4, #CTX_STAGE_IDX]
    str     r1, [r4, #CTX_LIVES]
    ldr     r0, [r12, #PSAVE_IS_BIG]
    str     r0, [r4, #CTX_IS_BIG]
    ldr     r0, [r12, #PSAVE_SCORE]
    str     r0, [r4, #CTX_SCORE]
    ldr     r0, [r12, #PSAVE_COINS]
    str     r0, [r4, #CTX_COINS]
    ldr     r0, [r12, #PSAVE_CHECKPOINT]
    str     r0, [r4, #CTX_CHECKPOINT_REACHED]

.Lmd_next_screen:
    ldr     r0, [r4, #CTX_TIME_UP_FLAG]
    cmp     r0, #0
    beq     .Lmd_chk_lives
    mov     r0, #1
    str     r0, [r4, #CTX_PRE_MODE]
    mov     r0, #126
    str     r0, [r4, #CTX_PRE_TIMER]
    ldr     r0, [r4, #CTX_LIVES]
    mov     r1, #1
    bl      draw_black_and_hud
    b       .Lmd_set_gs6

.Lmd_chk_lives:
    ldr     r0, [r4, #CTX_LIVES]
    cmp     r0, #0
    ble     .Lmd_go_mode2
    mov     r1, #0
    str     r1, [r4, #CTX_PRE_MODE]
    mov     r1, #126
    str     r1, [r4, #CTX_PRE_TIMER]
    mov     r1, #0
    bl      draw_black_and_hud
    b       .Lmd_set_gs6

.Lmd_go_mode2:
    mov     r0, #2
    str     r0, [r4, #CTX_PRE_MODE]
    mov     r0, #200
    str     r0, [r4, #CTX_PRE_TIMER]
    mov     r0, #0
    str     r0, [r4, #CTX_MUSIC_STEP]
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    mov     r0, #0
    mov     r1, #2
    bl      draw_black_and_hud

.Lmd_set_gs6:
    mov     r0, #6
    str     r0, [r4, #CTX_GAME_STATE]

.Lmd_wait:
    ldr     r7, =NES_PAL_FRAME_US
.Lmd_wait_loop:
    bl      timer_ticks
    ldr     r1, [r4, #CTX_T0]
    sub     r0, r0, r1
    cmp     r0, r7
    blo     .Lmd_wait_loop

    add     sp, sp, #12
    pop     {r4-r11, pc}
    .size   nes_mode_death, . - nes_mode_death
    .ltorg

/* ============================================================================
 * void nes_ppu_demo(framebuffer_t *fb);
 *   r0 = fb
 * ============================================================================ */
    .global nes_ppu_demo
    .type   nes_ppu_demo, %function
nes_ppu_demo:
    push    {r4-r11, lr}
    sub     sp, sp, #20             @ 9*4 + 20 = 56 (8-aligned)
                                    @ [sp+0..12] outgoing, [sp+16]=btn/edge tmp

    mov     r5, r0                  @ r5 = fb
    ldr     r4, =nes_ctx
    ldr     r6, =nes_ppu
    ldr     r7, =nes_lvl

    mov     r0, r4
    mov     r1, #CTX_SIZEOF
    bl      nes_memzero

    str     r5, [r4, #CTX_FB]

    /* Init non-zero defaults matching nes_ppu.c */
    mov     r0, #1
    str     r0, [r4, #CTX_MUSIC_TIMER]
    str     r0, [r4, #CTX_HIDDEN_1UP_OK]
    str     r0, [r4, #CTX_NUM_PLAYERS]
    str     r0, [r4, #CTX_ON_GROUND]

    mov     r0, #3
    str     r0, [r4, #CTX_LIVES]
    str     r0, [r4, #(CTX_P_SAVE + PSAVE_LIVES)]
    str     r0, [r4, #(CTX_P_SAVE + PSAVE_SIZEOF + PSAVE_LIVES)]

    mov     r0, #17
    str     r0, [r4, #CTX_INTERVAL_TIMER]
    mov     r0, #20
    str     r0, [r4, #CTX_GAME_TIMER_TICKS]
    ldr     r0, =432
    str     r0, [r4, #CTX_DEMO_TIMER]

    mov     r0, #163
    str     r0, [r4, #CTX_RETURN_COL]
    mov     r0, #48
    str     r0, [r4, #CTX_FLAG_Y]

    mvn     r0, #0                  @ -1
    str     r0, [r4, #CTX_BUMP_COL]
    str     r0, [r4, #CTX_BUMP_ROW]
    str     r0, [r4, #CTX_ACTIVE_COIN_COL]
    str     r0, [r4, #CTX_ACTIVE_COIN_ROW]
    str     r0, [r4, #CTX_PIPE_ANIM_COL]
    str     r0, [r4, #CTX_LAST_LOOP_PAGE]

    mov     r0, #0x0020
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_HOLD)]
    mov     r0, #0x0070
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_GRAV_FALL)]
    mov     r0, #(48 << 8)
    str     r0, [r4, #CTX_POS_X]
    mov     r0, #(192 << 8)
    str     r0, [r4, #(CTX_MARIO_Y + PHYS_POS_Y)]

    /* Initialize PPU & status-bar split */
    mov     r0, r6
    bl      nes_ppu_init

    mov     r0, #32
    ldr     r1, =PPU_SPLIT_Y
    strh    r0, [r6, r1]
    mov     r0, #0x30
    ldr     r1, =(PPU_PAL_BG + 2 * 4 + 1)
    strb    r0, [r6, r1]
    ldr     r0, =0xAAAAAAAA
    str     r0, [r6, #(PPU_ATTR + 0)]
    str     r0, [r6, #(PPU_ATTR + 4)]

    /* Clear bm console framebuffer to pure black */
    ldr     r0, [r5, #FB_HEIGHT]
    str     r0, [sp, #0]
    ldr     r0, =0xFF000000
    str     r0, [sp, #4]
    mov     r0, r5
    mov     r1, #0
    mov     r2, #0
    ldr     r3, [r5, #FB_WIDTH]
    bl      fb_fill_rect

    /* Load World 1-1 */
    mov     r0, #0
    mov     r1, #1
    bl      nes_stage_load
    bl      compute_max_scroll_x

    mov     r0, r6
    mov     r1, #0
    bl      nes_draw_title_screen

    mov     r0, #1
    str     r0, [sp, #0]            @ stage = 1
    ldr     r1, [r4, #CTX_TIMER_SEC]
    str     r1, [sp, #4]            @ timer_sec
    mov     r1, #0
    str     r1, [sp, #8]            @ is_luigi = 0
    str     r0, [sp, #12]           @ hide_time = 1
    mov     r0, r6
    mov     r1, #0
    mov     r2, #0
    mov     r3, #1
    bl      nes_hud_update

    /* Drain leftover keypresses */
.Ldemo_drain_rem:
    bl      input_remote_getc
    cmp     r0, #0
    bge     .Ldemo_drain_rem
.Ldemo_drain_hid:
    bl      hid_getc
    cmp     r0, #0
    bge     .Ldemo_drain_hid

    bl      nes_audio_configure

    /* Main 50 Hz PAL loop */
.Ldemo_loop:
    bl      timer_ticks
    str     r0, [r4, #CTX_T0]
    bl      watchdog_pet

    add     r0, sp, #12             @ &btn
    add     r1, sp, #16             @ &edge
    bl      nes_poll_inputs
    cmp     r0, #0
    bne     .Ldemo_exit

    add     r0, r4, #CTX_SFX
    bl      nes_sfx_tick

    ldr     r0, [r4, #CTX_GAME_STATE]
    cmp     r0, #0
    beq     .Ldemo_gs0
    cmp     r0, #6
    beq     .Ldemo_gs6
    cmp     r0, #3
    beq     .Ldemo_gs3
    cmp     r0, #5
    beq     .Ldemo_gs5
    cmp     r0, #4
    beq     .Ldemo_gs4
    cmp     r0, #1
    beq     .Ldemo_gs1

    /* Fallback static frame (e.g. game_state == 2) */
.Ldemo_gs0:
    ldr     r0, [sp, #12]           @ btn
    ldr     r1, [sp, #16]           @ edge
    bl      nes_mode_title
    b       .Ldemo_loop

.Ldemo_gs6:
    bl      nes_mode_interstitial
    b       .Ldemo_loop

.Ldemo_gs3:
    bl      nes_mode_flagpole
    b       .Ldemo_loop

.Ldemo_gs5:
    bl      nes_mode_castle
    b       .Ldemo_loop

.Ldemo_gs4:
    bl      nes_mode_death
    b       .Ldemo_loop

.Ldemo_gs1:
    mov     r0, r5                  @ fb
    bl      nes_player_step
    cmp     r0, #0
    bne     .Ldemo_loop             @ 1 or 2 -> skip BGM & render/wait

    ldr     r0, [r4, #CTX_CUR_ATYPE]
    str     r0, [sp, #0]
    ldr     r0, [r4, #CTX_STAR_TIMER]
    str     r0, [sp, #4]
    ldr     r0, [r4, #CTX_TIMER_SEC]
    str     r0, [sp, #8]
    add     r0, r4, #CTX_MUSIC_STEP
    add     r1, r4, #CTX_MUSIC_TIMER
    add     r2, r4, #CTX_HURRY_TIMER
    add     r3, r4, #CTX_HURRY_STEP
    bl      nes_bgm_tick

    ldr     r0, [r4, #CTX_DEMO_MODE]
    cmp     r0, #0
    blne    nes_audio_silence_bgm

    bl      nes_present_and_wait
    b       .Ldemo_loop

.Ldemo_exit:
    bl      hid_getc
    cmp     r0, #0
    bge     .Ldemo_exit
    bl      audio_reset

    add     sp, sp, #20
    pop     {r4-r11, pc}
    .size   nes_ppu_demo, . - nes_ppu_demo
    .ltorg
