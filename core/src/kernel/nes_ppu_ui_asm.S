/*
 * nes_ppu_ui_asm.S - Pure ARM32 (ARMv6) SMB1 Nametable Text, HUD, Palettes,
 *                    Title/Interstitial Screens & Mario Sprite Renderer
 *
 * 1:1 port of core/src/kernel/nes_ppu.c (ascii_to_chr .. draw_title_screen
 * and emit_oam_ppu .. draw_black_screen).
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ----------------------------------------------------------------------------
 * uint8_t nes_ascii_to_chr(char c);
 *   r0 = c
 *   Preserves r1-r12, sp, lr.
 * -------------------------------------------------------------------------- */
    .global nes_ascii_to_chr
    .type   nes_ascii_to_chr, %function
nes_ascii_to_chr:
    and     r0, r0, #0xFF
    cmp     r0, #'0'
    blo     .Lachr_not_digit
    cmp     r0, #'9'
    subls   r0, r0, #'0'
    bxls    lr
.Lachr_not_digit:
    cmp     r0, #'A'
    blo     .Lachr_special
    cmp     r0, #'Z'
    subls   r0, r0, #('A' - 0x0A)
    bxls    lr
.Lachr_special:
    cmp     r0, #'-'
    moveq   r0, #0x28
    bxeq    lr
    cmp     r0, #'*'
    moveq   r0, #0x29
    bxeq    lr
    cmp     r0, #'!'
    moveq   r0, #0x2B
    bxeq    lr
    cmp     r0, #'.'
    moveq   r0, #0xAF
    bxeq    lr
    cmp     r0, #'@'
    moveq   r0, #0xCF
    movne   r0, #0x24
    bx      lr

/* ----------------------------------------------------------------------------
 * void nes_nt_puts(nes_ppu_t *ppu, int nt, int tx, int ty, const char *s);
 *   r0 = ppu, r1 = nt, r2 = tx, r3 = ty, [sp+0] = s
 * -------------------------------------------------------------------------- */
    .global nes_nt_puts
    .type   nes_nt_puts, %function
nes_nt_puts:
    ldr     r12, [sp, #0]           @ s
    push    {r4, r5, r6, lr}
    rsb     r1, r1, r1, lsl #4      @ nt * 15
    lsl     r1, r1, #6              @ nt * 960
    add     r1, r1, r3, lsl #5      @ + ty * 32
    add     r4, r0, r1
    add     r4, r4, r2              @ dst = &ppu->nametable[nt][ty*32 + tx]
    mov     r5, r2                  @ col = tx + i
    mov     r6, r12                 @ s
.Lntp_loop:
    ldrb    r0, [r6], #1
    cmp     r0, #0
    popeq   {r4, r5, r6, pc}
    cmp     r5, #NES_TILE_COLS
    popge   {r4, r5, r6, pc}
    bl      nes_ascii_to_chr
    strb    r0, [r4], #1
    add     r5, r5, #1
    b       .Lntp_loop

/* ----------------------------------------------------------------------------
 * void nes_nt_puts_screen(nes_ppu_t *ppu, int cam_x, int scr_tx, int ty, const char *s);
 *   r0 = ppu, r1 = cam_x, r2 = scr_tx, r3 = ty, [sp+0] = s
 * -------------------------------------------------------------------------- */
    .global nes_nt_puts_screen
    .type   nes_nt_puts_screen, %function
nes_nt_puts_screen:
    ldr     r12, [sp, #0]           @ s
    push    {r4, r5, r6, r7, r8, lr}
    mov     r4, r0                  @ ppu
    add     r5, r2, r1, asr #3      @ base = (cam_x >> 3) + scr_tx
    mov     r6, r12                 @ s
    mov     r7, r3                  @ ty
.Lntps_loop:
    ldrb    r0, [r6], #1
    cmp     r0, #0
    popeq   {r4, r5, r6, r7, r8, pc}
    bl      nes_ascii_to_chr
    and     r1, r5, #63             @ vcol = (base + i) & 63
    lsr     r2, r1, #5              @ nt = (vcol >> 5) & 1
    and     r3, r1, #31             @ tx = vcol & 31
    rsb     r12, r2, r2, lsl #4     @ nt * 15
    lsl     r12, r12, #6            @ nt * 960
    add     r12, r12, r7, lsl #5    @ + ty * 32
    add     r12, r12, r3            @ + tx
    strb    r0, [r4, r12]
    asr     r12, r7, #2             @ ty >> 2
    lsl     r12, r12, #3            @ (ty >> 2) * 8
    add     r12, r12, r3, lsr #2    @ attr_idx
    add     r12, r12, r2, lsl #6    @ + nt * 64
    add     r12, r12, #PPU_ATTR
    ldrb    r0, [r4, r12]
    and     r1, r7, #2              @ ty & 2
    and     r3, r3, #2              @ tx & 2
    orr     r1, r3, r1, lsl #1      @ shift = ((ty & 2) << 1) | (tx & 2)
    mov     r2, #0x03
    lsl     r2, r2, r1              @ mask = 0x03 << shift
    bic     r0, r0, r2
    mov     r2, #2
    lsl     r2, r2, r1              @ 2 << shift
    orr     r0, r0, r2
    strb    r0, [r4, r12]
    add     r5, r5, #1
    b       .Lntps_loop

/* ----------------------------------------------------------------------------
 * void nes_hud_update(nes_ppu_t *ppu, uint32_t score, uint32_t coins,
 *                     int world, int stage, int timer_sec, int is_luigi, int hide_time);
 *   r0 = ppu, r1 = score, r2 = coins, r3 = world
 *   [sp+0] = stage, [sp+4] = timer_sec, [sp+8] = is_luigi, [sp+12] = hide_time
 * -------------------------------------------------------------------------- */
    .global nes_hud_update
    .type   nes_hud_update, %function
nes_hud_update:
    push    {r4, r5, r6, r7, r8, r9, r10, lr}
    sub     sp, sp, #24             @ [sp+0]=arg4, [sp+8..19]=buf[12]; total frame=56
    mov     r4, r0                  @ ppu
    mov     r5, r1                  @ score
    mov     r6, r2                  @ coins
    mov     r7, r3                  @ world
    add     r9, sp, #8              @ buf

    @ nt_puts(ppu, 0, 2, 1, is_luigi ? "LUIGI" : "MARIO")
    ldr     r12, [sp, #64]          @ is_luigi
    cmp     r12, #0
    ldrne   r0, =.Lstr_luigi
    ldreq   r0, =.Lstr_mario
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #2
    mov     r3, #1
    bl      nes_nt_puts

    @ Format 6-digit score into buf[0..5]
    mov     r8, #5
.Lhud_score_loop:
    mov     r0, r5
    mov     r1, #10
    bl      nes_udivmod
    mov     r5, r0
    add     r1, r1, #'0'
    strb    r1, [r9, r8]
    subs    r8, r8, #1
    bge     .Lhud_score_loop
    mov     r0, #0
    strb    r0, [r9, #6]
    str     r9, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #2
    mov     r3, #2
    bl      nes_nt_puts

    @ Shimmering HUD coin icon (0x2E, Pal 3) at (9, 2) + "*00" at (10, 2)
    mov     r0, #0x2E
    strb    r0, [r4, #(2 * NES_TILE_COLS + 9)]
    add     r12, r4, #PPU_ATTR
    ldrb    r0, [r12, #2]
    orr     r0, r0, #0x30
    strb    r0, [r12, #2]
    mov     r0, #'*'
    strb    r0, [r9, #0]
    mov     r0, r6
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #2]
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #1]
    mov     r0, #0
    strb    r0, [r9, #3]
    str     r9, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #10
    mov     r3, #2
    bl      nes_nt_puts

    @ "WORLD" + "W-S"
    ldr     r0, =.Lstr_world
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #16
    mov     r3, #1
    bl      nes_nt_puts

    mov     r0, r7                  @ world
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #0]
    mov     r0, #'-'
    strb    r0, [r9, #1]
    ldr     r0, [sp, #56]           @ stage
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #2]
    mov     r0, #0
    strb    r0, [r9, #3]
    str     r9, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #17
    mov     r3, #2
    bl      nes_nt_puts

    @ "TIME" + 3 digits or "   "
    ldr     r0, =.Lstr_time
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #24
    mov     r3, #1
    bl      nes_nt_puts

    ldr     r0, [sp, #68]           @ hide_time
    cmp     r0, #0
    bne     .Lhud_hide_time
    ldr     r0, [sp, #60]           @ timer_sec
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #2]
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #1]
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #0]
    mov     r0, #0
    strb    r0, [r9, #3]
    str     r9, [sp, #0]
    b       .Lhud_put_time
.Lhud_hide_time:
    ldr     r0, =.Lstr_3spaces
    str     r0, [sp, #0]
.Lhud_put_time:
    mov     r0, r4
    mov     r1, #0
    mov     r2, #25
    mov     r3, #2
    bl      nes_nt_puts

    add     sp, sp, #24
    pop     {r4, r5, r6, r7, r8, r9, r10, pc}

/* ----------------------------------------------------------------------------
 * void nes_ppu_set_area_palette(nes_ppu_t *ppu, const nes_level_t *lvl,
 *                               nes_area_type_t area);
 *   r0 = ppu, r1 = lvl, r2 = area
 * -------------------------------------------------------------------------- */
    .global nes_ppu_set_area_palette
    .type   nes_ppu_set_area_palette, %function
nes_ppu_set_area_palette:
    push    {r4, r5, r6, lr}
    add     r4, r0, #PPU_PAL_BG     @ r4 = &ppu->pal_bg[0][0]

    @ Universal sky color
    mov     r3, #0x22
    cmp     r2, #AREA_UNDERGROUND
    cmpne   r2, #AREA_CASTLE
    moveq   r3, #0x0F
    cmp     r2, #AREA_UNDERWATER
    moveq   r3, #0x21

    mov     r5, #0                  @ r5 = bg_color (if lvl != NULL)
    cmp     r1, #0
    beq     .Lsap_sky_set
    ldr     r12, =LVL_BG_COLOR
    ldrb    r5, [r1, r12]
    cmp     r5, #4
    blo     .Lsap_sky_set
    and     r6, r5, #7
    ldr     r12, =smb_bg_sky_tbl
    ldrb    r3, [r12, r6]
.Lsap_sky_set:
    strb    r3, [r4, #0]
    strb    r3, [r4, #4]
    strb    r3, [r4, #8]
    strb    r3, [r4, #12]

    @ Foliage/pipe Palette 0 (Overworld default unless overridden below)
    cmp     r1, #0
    beq     .Lsap_fol_default
    ldr     r12, =LVL_AREA_STYLE
    ldrb    r6, [r1, r12]
    cmp     r6, #1
    ldreq   r3, =.Lpal_fol_mush
    beq     .Lsap_fol_copy
    cmp     r5, #7
    ldreq   r3, =.Lpal_fol_snow
    beq     .Lsap_fol_copy
.Lsap_fol_default:
    ldr     r3, =.Lpal_fol_day
.Lsap_fol_copy:
    ldrb    r6, [r3, #0]
    strb    r6, [r4, #1]
    ldrb    r6, [r3, #1]
    strb    r6, [r4, #2]
    ldrb    r6, [r3, #2]
    strb    r6, [r4, #3]

    @ Area-specific BG[0..3][1..3] and SP[1..3][1..3]
    cmp     r2, #AREA_UNDERGROUND
    ldreq   r3, =.Lpal_underground
    beq     .Lsap_apply_full
    cmp     r2, #AREA_CASTLE
    ldreq   r3, =.Lpal_castle
    beq     .Lsap_apply_full
    cmp     r2, #AREA_UNDERWATER
    ldreq   r3, =.Lpal_underwater
    beq     .Lsap_apply_full

    @ Overworld: keep pal_bg[0][1..3], copy remaining 6 triplets
    cmp     r1, #0
    beq     .Lsap_ow_norm
    cmp     r5, #7
    ldreq   r3, =.Lpal_ow_snow
    beq     .Lsap_apply_rest
.Lsap_ow_norm:
    ldr     r3, =.Lpal_ow_day
    b       .Lsap_apply_rest

.Lsap_apply_full:
    ldrb    r6, [r3], #1
    strb    r6, [r4, #1]
    ldrb    r6, [r3], #1
    strb    r6, [r4, #2]
    ldrb    r6, [r3], #1
    strb    r6, [r4, #3]
.Lsap_apply_rest:
    @ Copy pal_bg[1..3][1..3] (offsets +5..7, +9..11, +13..15)
    add     r12, r4, #4
    mov     r5, #3
.Lsap_bg_loop:
    ldrb    r6, [r3], #1
    strb    r6, [r12, #1]
    ldrb    r6, [r3], #1
    strb    r6, [r12, #2]
    ldrb    r6, [r3], #1
    strb    r6, [r12, #3]
    add     r12, r12, #4
    subs    r5, r5, #1
    bne     .Lsap_bg_loop

    @ Copy pal_sp[1..3][1..3] (r12 is at pal_sp[0]; advance +4 to pal_sp[1])
    add     r12, r12, #4
    mov     r5, #3
.Lsap_sp_loop:
    ldrb    r6, [r3], #1
    strb    r6, [r12, #1]
    ldrb    r6, [r3], #1
    strb    r6, [r12, #2]
    ldrb    r6, [r3], #1
    strb    r6, [r12, #3]
    add     r12, r12, #4
    subs    r5, r5, #1
    bne     .Lsap_sp_loop

    pop     {r4, r5, r6, pc}

/* ----------------------------------------------------------------------------
 * int nes_stage_spawn_y(const nes_level_t *lvl);
 *   r0 = lvl
 * -------------------------------------------------------------------------- */
    .global nes_stage_spawn_y
    .type   nes_stage_spawn_y, %function
nes_stage_spawn_y:
    push    {r4, r5, r6, lr}
    mov     r4, r0
    mov     r5, #4                  @ r = 4
.Lssy_loop:
    mov     r0, r4
    mov     r1, #3
    mov     r2, r5
    bl      nes_level_is_solid
    cmp     r0, #0
    bne     .Lssy_found
    add     r5, r5, #1
    cmp     r5, #NES_LEVEL_ROWS
    blt     .Lssy_loop
    mov     r0, #(192 << 8)
    pop     {r4, r5, r6, pc}
.Lssy_found:
    add     r0, r5, #1
    lsl     r0, r0, #12             @ ((r - 1) * 16 + 32) << 8
    pop     {r4, r5, r6, pc}

/* ----------------------------------------------------------------------------
 * void nes_draw_title_screen(nes_ppu_t *ppu, uint32_t top_score);
 *   r0 = ppu, r1 = top_score
 * -------------------------------------------------------------------------- */
    .global nes_draw_title_screen
    .type   nes_draw_title_screen, %function
nes_draw_title_screen:
    push    {r4, r5, r6, r7, r8, r9, r10, lr}
    sub     sp, sp, #24             @ [sp+0]=arg4, [sp+8..19]=buf[12]; total frame=56
    mov     r4, r0                  @ ppu
    mov     r5, r1                  @ top_score

    @ ppu->scroll_x = 0
    mov     r0, #0
    ldr     r12, =PPU_SCROLL_X
    strh    r0, [r4, r12]

    @ Decode smb_title_ppu_data
    ldr     r6, =smb_title_ppu_data
.Lts_pkt_loop:
    ldrb    r7, [r6]
    cmp     r7, #0
    beq     .Lts_pkt_done
    ldrb    r1, [r6, #1]
    orr     r7, r1, r7, lsl #8      @ addr = (p[0] << 8) | p[1]
    ldrb    r8, [r6, #2]            @ ctrl = p[2]
    add     r6, r6, #3
    tst     r8, #0x80
    movne   r9, #32                 @ v_inc = 32
    moveq   r9, #1                  @ v_inc = 1
    and     r10, r8, #0x3F          @ len = ctrl & 0x3F
    cmp     r10, #0
    moveq   r10, #64
    tst     r8, #0x40               @ rle?
    ldrbne  r12, [r6], #1           @ val = *p++
    mov     r0, #0                  @ k = 0
.Lts_byte_loop:
    tst     r8, #0x40
    ldrbeq  r1, [r6], #1            @ b = *p++
    movne   r1, r12                 @ b = val
    mla     r2, r0, r9, r7          @ addr + k * v_inc
    uxth    r2, r2                  @ a = (uint16_t)(...)
    sub     r3, r2, #0x2000
    cmp     r3, #0x3C0
    bhs     .Lts_chk_attr
    strb    r1, [r4, r3]
    b       .Lts_next_byte
.Lts_chk_attr:
    ldr     lr, =0x23C0
    sub     r3, r2, lr
    cmp     r3, #0x40
    bhs     .Lts_next_byte
    add     r3, r3, #PPU_ATTR
    strb    r1, [r4, r3]
.Lts_next_byte:
    add     r0, r0, #1
    cmp     r0, r10
    blt     .Lts_byte_loop
    b       .Lts_pkt_loop

.Lts_pkt_done:
    @ ppu->pal_bg[3][1..3] = 0x36, 0x16, 0x0F
    @ ppu->pal_bg[2][1..3] = 0x30, 0x21, 0x0F
    ldr     r12, =PPU_PAL_BG
    add     r12, r4, r12
    mov     r0, #0x36
    strb    r0, [r12, #13]
    mov     r0, #0x16
    strb    r0, [r12, #14]
    mov     r0, #0x0F
    strb    r0, [r12, #15]
    mov     r0, #0x30
    strb    r0, [r12, #9]
    mov     r0, #0x21
    strb    r0, [r12, #10]
    mov     r0, #0x0F
    strb    r0, [r12, #11]

    @ Attribute overrides: ay=1..3, ax=1..6 -> 0xFF; ay=4..5, ax=2..6 -> 0xAA
    add     r12, r4, #PPU_ATTR
    mov     r0, #0xFF
    mov     r1, #1                  @ ay = 1..3
.Lts_ay1:
    add     r2, r12, r1, lsl #3
    mov     r3, #1                  @ ax = 1..6
.Lts_ax1:
    strb    r0, [r2, r3]
    add     r3, r3, #1
    cmp     r3, #6
    ble     .Lts_ax1
    add     r1, r1, #1
    cmp     r1, #3
    ble     .Lts_ay1

    mov     r0, #0xAA
    mov     r1, #4                  @ ay = 4..5
.Lts_ay2:
    add     r2, r12, r1, lsl #3
    mov     r3, #2                  @ ax = 2..6
.Lts_ax2:
    strb    r0, [r2, r3]
    add     r3, r3, #1
    cmp     r3, #6
    ble     .Lts_ax2
    add     r1, r1, #1
    cmp     r1, #5
    ble     .Lts_ay2

    @ Format "TOP- 000000" with top_score in buf[5..10]
    add     r9, sp, #8
    mov     r0, #'T'
    strb    r0, [r9, #0]
    mov     r0, #'O'
    strb    r0, [r9, #1]
    mov     r0, #'P'
    strb    r0, [r9, #2]
    mov     r0, #'-'
    strb    r0, [r9, #3]
    mov     r0, #' '
    strb    r0, [r9, #4]
    mov     r0, #0
    strb    r0, [r9, #11]

    mov     r8, #10
.Lts_top_loop:
    mov     r0, r5
    mov     r1, #10
    bl      nes_udivmod
    mov     r5, r0
    add     r1, r1, #'0'
    strb    r1, [r9, r8]
    sub     r8, r8, #1
    cmp     r8, #5
    bge     .Lts_top_loop

    str     r9, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #12
    mov     r3, #23
    bl      nes_nt_puts

    add     sp, sp, #24
    pop     {r4, r5, r6, r7, r8, r9, r10, pc}

/* ----------------------------------------------------------------------------
 * void nes_emit_oam_ppu(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
 *                       uint8_t tile, uint8_t attr);
 *   r0 = ppu, r1 = oam_idx, r2 = sx, r3 = sy, [sp+0] = tile, [sp+4] = attr
 * -------------------------------------------------------------------------- */
    .global nes_emit_oam_ppu
    .type   nes_emit_oam_ppu, %function
nes_emit_oam_ppu:
    ldr     r12, [r1]
    cmp     r12, #64
    bxge    lr
    cmp     r2, #NES_SCREEN_W
    cmplo   r3, #NES_SCREEN_H
    bxhs    lr
    add     r12, r12, #1
    str     r12, [r1]
    add     r0, r0, #2080
    add     r0, r0, #4              @ r0 = ppu + PPU_OAM (2084)
    add     r0, r0, r12, lsl #2     @ + (idx + 1) * 4
    ldrb    r1, [sp, #0]            @ tile
    ldrb    r12, [sp, #4]           @ attr
    strb    r3, [r0, #(OAM_Y - 4)]
    strb    r1, [r0, #(OAM_TILE - 4)]
    strb    r12, [r0, #(OAM_ATTR - 4)]
    strb    r2, [r0, #(OAM_X - 4)]
    bx      lr

/* ----------------------------------------------------------------------------
 * Internal helper: emit a 2-tile (16x8) row of Mario sprite
 *   r4 = ppu, r5 = oam_idx, r6 = sx, r9 = attr, r10 = p_attr
 *   r0 = lt, r1 = rt, r2 = ry, r8 = facing_left
 *   Uses [sp+0] and [sp+4] as outgoing stack args to nes_emit_oam_ppu.
 *   Clobbers r0-r3, r12, lr. Preserves r4-r11.
 * -------------------------------------------------------------------------- */
    .type   emit_mario_row, %function
emit_mario_row:
    push    {r7, lr}                @ 8 bytes
    sub     sp, sp, #16             @ [sp+0]=tile, [sp+4]=attr, [sp+8]=2nd tile; 24 bytes total
    mov     r7, r2                  @ ry
    cmp     r0, r1
    bne     .Lemr_asym
    @ Symmetric row: emit(sx, ry, lt, p_attr), emit(sx+8, ry, lt, FLIP_H | p_attr)
    str     r0, [sp, #8]            @ save lt across bl
    str     r0, [sp, #0]            @ tile = lt
    str     r10, [sp, #4]           @ attr = p_attr
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    mov     r3, r7
    bl      nes_emit_oam_ppu
    ldr     r12, [sp, #8]
    str     r12, [sp, #0]           @ tile = lt
    orr     r12, r10, #NES_OAM_FLIP_H
    str     r12, [sp, #4]           @ attr = FLIP_H | p_attr
    mov     r0, r4
    mov     r1, r5
    add     r2, r6, #8
    mov     r3, r7
    bl      nes_emit_oam_ppu
    add     sp, sp, #16
    pop     {r7, pc}

.Lemr_asym:
    cmp     r8, #0
    moveq   r12, r0                 @ !facing_left: left=lt, right=rt
    streq   r1, [sp, #8]            @ save right=rt
    movne   r12, r1                 @ facing_left:  left=rt, right=lt
    strne   r0, [sp, #8]            @ save right=lt
    str     r12, [sp, #0]
    str     r9, [sp, #4]
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    mov     r3, r7
    bl      nes_emit_oam_ppu
    ldr     r12, [sp, #8]
    str     r12, [sp, #0]
    str     r9, [sp, #4]
    mov     r0, r4
    mov     r1, r5
    add     r2, r6, #8
    mov     r3, r7
    bl      nes_emit_oam_ppu
    add     sp, sp, #16
    pop     {r7, pc}

/* ----------------------------------------------------------------------------
 * void nes_draw_mario_sprite(nes_ppu_t *ppu, int *oam_idx, int sx, int sy,
 *                            int size_mode, int pose, int facing_left, int behind_bg);
 *   r0 = ppu, r1 = oam_idx, r2 = sx, r3 = sy
 *   [sp+0] = size_mode, [sp+4] = pose, [sp+8] = facing_left, [sp+12] = behind_bg
 * -------------------------------------------------------------------------- */
    .global nes_draw_mario_sprite
    .type   nes_draw_mario_sprite, %function
nes_draw_mario_sprite:
    push    {r4, r5, r6, r7, r8, r9, r10, r11, lr}  @ 9 regs = 36 bytes
    sub     sp, sp, #4              @ 40 bytes total (8-byte aligned!)
    mov     r4, r0                  @ ppu
    mov     r5, r1                  @ oam_idx
    mov     r6, r2                  @ sx
    mov     r7, r3                  @ sy
    ldr     r0, [sp, #40]           @ size_mode
    ldr     r1, [sp, #44]           @ pose
    ldr     r8, [sp, #48]           @ facing_left
    ldr     r11, [sp, #52]          @ behind_bg

    cmp     r11, #0
    movne   r10, #NES_OAM_BEHIND_BG @ p_attr
    moveq   r10, #0
    cmp     r8, #0
    orrne   r9, r10, #NES_OAM_FLIP_H
    moveq   r9, r10                 @ attr

    cmp     r0, #0
    bne     .Ldms_big_or_med

    @ Small Mario (2 rows: y=sy, sy+8)
    cmp     r1, #11
    movhs   r1, #0                  @ clamp <0 or >=11 to 0
    ldr     r2, =s_small_gfx
    add     r11, r2, r1, lsl #2     @ g = &s_small_gfx[pose][0]
    ldrb    r0, [r11, #0]
    ldrb    r1, [r11, #1]
    mov     r2, r7
    bl      emit_mario_row
    ldrb    r0, [r11, #2]
    ldrb    r1, [r11, #3]
    add     r2, r7, #8
    bl      emit_mario_row
    add     sp, sp, #4
    pop     {r4, r5, r6, r7, r8, r9, r10, r11, pc}

.Ldms_big_or_med:
    cmp     r0, #2
    ldreq   r11, =s_med_grow
    beq     .Ldms_big_loop_init
    cmp     r1, #13
    movhs   r1, #0                  @ clamp <0 or >=13 to 0
    ldr     r2, =s_big_gfx
    add     r11, r2, r1, lsl #3     @ g = &s_big_gfx[pose][0]
.Ldms_big_loop_init:
    sub     r7, r7, #16             @ ry = sy - 16
    mov     r3, #4                  @ 4 rows
.Ldms_big_loop:
    ldrb    r0, [r11], #1           @ lt
    ldrb    r1, [r11], #1           @ rt
    cmp     r0, #0xFC
    cmpeq   r1, #0xFC
    beq     .Ldms_big_skip
    mov     r2, r7
    push    {r3}                    @ save row counter; align sp with dummy?
    sub     sp, sp, #4              @ keep 8-byte alignment
    bl      emit_mario_row
    add     sp, sp, #4
    pop     {r3}
.Ldms_big_skip:
    add     r7, r7, #8
    subs    r3, r3, #1
    bne     .Ldms_big_loop

    add     sp, sp, #4
    pop     {r4, r5, r6, r7, r8, r9, r10, r11, pc}

/* ----------------------------------------------------------------------------
 * void nes_draw_small_stand(nes_ppu_t *ppu, int *oam_idx, int sx, int sy, uint8_t attr);
 *   r0 = ppu, r1 = oam_idx, r2 = sx, r3 = sy, [sp+0] = attr
 * -------------------------------------------------------------------------- */
    .global nes_draw_small_stand
    .type   nes_draw_small_stand, %function
nes_draw_small_stand:
    ldrb    r12, [sp, #0]
    push    {r4, lr}
    sub     sp, sp, #16
    mov     r4, #0
    str     r4, [sp, #0]            @ size_mode = 0
    str     r4, [sp, #4]            @ pose = 0
    tst     r12, #NES_OAM_FLIP_H
    movne   r12, #1
    moveq   r12, #0
    str     r12, [sp, #8]           @ facing_left
    str     r4, [sp, #12]           @ behind_bg = 0
    bl      nes_draw_mario_sprite
    add     sp, sp, #16
    pop     {r4, pc}

/* ----------------------------------------------------------------------------
 * void nes_draw_black_screen(nes_ppu_t *ppu, int world, int stage, int lives,
 *                            int is_luigi, int mode);
 *   r0 = ppu, r1 = world, r2 = stage, r3 = lives, [sp+0] = is_luigi, [sp+4] = mode
 * -------------------------------------------------------------------------- */
    .global nes_draw_black_screen
    .type   nes_draw_black_screen, %function
nes_draw_black_screen:
    push    {r4, r5, r6, r7, r8, r9, r10, lr}
    sub     sp, sp, #32             @ [sp+0]=arg4, [sp+4]=oam_idx, [sp+8..23]=buf[16]; total=64
    mov     r4, r0                  @ ppu
    mov     r5, r1                  @ world
    mov     r6, r2                  @ stage
    mov     r7, r3                  @ lives
    add     r9, sp, #8              @ buf

    @ ppu->scroll_x = 0
    mov     r0, #0
    ldr     r12, =PPU_SCROLL_X
    strh    r0, [r4, r12]

    @ memset(ppu->nametable, 0x24, 1920)
    mov     r0, r4
    mov     r1, #0x24
    mov     r2, #1920
    bl      nes_memset8

    @ memset(ppu->attr, 0xAA, 128)
    add     r0, r4, #PPU_ATTR
    mov     r1, #0xAA
    mov     r2, #128
    bl      nes_memset8

    @ pal_bg[0..3][0] = 0x0F; pal_bg[2][1..3] = 0x30, 0x21, 0x0F; pal_bg[3][1..3] = 0x27, 0x17, 0x0F
    ldr     r12, =PPU_PAL_BG
    add     r12, r4, r12
    mov     r0, #0x0F
    strb    r0, [r12, #0]
    strb    r0, [r12, #4]
    strb    r0, [r12, #8]
    strb    r0, [r12, #12]
    strb    r0, [r12, #11]
    strb    r0, [r12, #15]
    mov     r0, #0x30
    strb    r0, [r12, #9]
    mov     r0, #0x21
    strb    r0, [r12, #10]
    mov     r0, #0x27
    strb    r0, [r12, #13]
    mov     r0, #0x17
    strb    r0, [r12, #14]

    @ nes_asm_clear_oam(ppu->oam, 64)
    add     r0, r4, #2080
    add     r0, r0, #4
    mov     r1, #64
    bl      nes_asm_clear_oam

    ldr     r8, [sp, #64]           @ is_luigi
    ldr     r10, [sp, #68]          @ mode
    cmp     r10, #2
    beq     .Ldbs_gameover
    cmp     r10, #1
    beq     .Ldbs_timeup

    @ mode == 0 (PRE_STAGE): "WORLD W-S", "* LL", Mario stand sprite
    mov     r0, #'W'
    strb    r0, [r9, #0]
    mov     r0, #'O'
    strb    r0, [r9, #1]
    mov     r0, #'R'
    strb    r0, [r9, #2]
    mov     r0, #'L'
    strb    r0, [r9, #3]
    mov     r0, #'D'
    strb    r0, [r9, #4]
    mov     r0, #' '
    strb    r0, [r9, #5]
    mov     r0, r5                  @ world
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #6]
    mov     r0, #'-'
    strb    r0, [r9, #7]
    mov     r0, r6                  @ stage
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #8]
    mov     r0, #0
    strb    r0, [r9, #9]
    str     r9, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #11
    mov     r3, #10
    bl      nes_nt_puts

    mov     r0, #'*'
    strb    r0, [r9, #0]
    mov     r0, #' '
    strb    r0, [r9, #1]
    mov     r0, r7                  @ lives
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #3]
    mov     r1, #10
    bl      nes_udivmod
    add     r1, r1, #'0'
    strb    r1, [r9, #2]
    mov     r0, #0
    strb    r0, [r9, #4]
    str     r9, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #15
    mov     r3, #14
    bl      nes_nt_puts

    ldr     r12, =PPU_PAL_SP
    add     r12, r4, r12
    cmp     r8, #0
    movne   r0, #0x30
    moveq   r0, #0x16
    strb    r0, [r12, #1]
    mov     r0, #0x27
    strb    r0, [r12, #2]
    movne   r0, #0x1A
    moveq   r0, #0x18
    strb    r0, [r12, #3]

    mov     r0, #0
    str     r0, [sp, #4]            @ oam_idx = 0
    str     r0, [sp, #0]            @ attr = 0
    mov     r0, r4
    add     r1, sp, #4
    mov     r2, #96
    mov     r3, #104
    bl      nes_draw_small_stand
    b       .Ldbs_done

.Ldbs_timeup:
    ldr     r0, =.Lstr_timeup
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #12
    mov     r3, #14
    bl      nes_nt_puts
    b       .Ldbs_done

.Ldbs_gameover:
    cmp     r8, #0
    ldrne   r0, =.Lstr_luigi
    ldreq   r0, =.Lstr_mario
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #12
    mov     r3, #12
    bl      nes_nt_puts

    ldr     r0, =.Lstr_gameover
    str     r0, [sp, #0]
    mov     r0, r4
    mov     r1, #0
    mov     r2, #11
    mov     r3, #14
    bl      nes_nt_puts

.Ldbs_done:
    add     sp, sp, #32
    pop     {r4, r5, r6, r7, r8, r9, r10, pc}

/* ----------------------------------------------------------------------------
 * Read-Only Data: Mario Sprite Pose Tables & UI Strings
 * -------------------------------------------------------------------------- */
    .section .rodata
    .align 2

    .global s_small_gfx
    .type   s_small_gfx, %object
s_small_gfx:
    .byte   0x3A, 0x37, 0x4F, 0x4F  @  0: Stand
    .byte   0x32, 0x33, 0x34, 0x35  @  1: Walk 1
    .byte   0x36, 0x37, 0x38, 0x39  @  2: Walk 2
    .byte   0x3A, 0x37, 0x3B, 0x3C  @  3: Walk 3
    .byte   0x32, 0x41, 0x42, 0x43  @  4: Jump
    .byte   0x3D, 0x3E, 0x3F, 0x40  @  5: Skid
    .byte   0x32, 0x33, 0x44, 0x45  @  6: Swim 1
    .byte   0x32, 0x33, 0x44, 0x47  @  7: Swim 2
    .byte   0x32, 0x33, 0x48, 0x49  @  8: Swim 3
    .byte   0x32, 0x33, 0x90, 0x91  @  9: Climb 1
    .byte   0x3A, 0x37, 0x92, 0x93  @ 10: Climb 2
    .size   s_small_gfx, 44

    .global s_big_gfx
    .type   s_big_gfx, %object
s_big_gfx:
    .byte   0x00, 0x01, 0x4C, 0x4D, 0x4A, 0x4A, 0x4B, 0x4B  @  0: Stand
    .byte   0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07  @  1: Walk 1
    .byte   0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F  @  2: Walk 2
    .byte   0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17  @  3: Walk 3
    .byte   0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27  @  4: Jump
    .byte   0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F  @  5: Skid
    .byte   0xFC, 0xFC, 0x08, 0x09, 0x58, 0x59, 0x5A, 0x5A  @  6: Crouch
    .byte   0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x5C, 0x5D  @  7: Climb 1
    .byte   0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x5E, 0x5F  @  8: Climb 2
    .byte   0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D  @  9: Swim 1
    .byte   0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x30, 0x2C, 0x2D  @ 10: Swim 2
    .byte   0x08, 0x09, 0x0A, 0x0B, 0x2E, 0x2F, 0x2C, 0x2D  @ 11: Swim 3
    .byte   0x08, 0x09, 0x28, 0x29, 0x2A, 0x2B, 0x0E, 0x0F  @ 12: Fire Throw
    .size   s_big_gfx, 104

    .global s_med_grow
    .type   s_med_grow, %object
s_med_grow:
    .byte   0xFC, 0xFC, 0x00, 0x01, 0x4C, 0x4D, 0x4E, 0x4E
    .size   s_med_grow, 8

.Lpal_fol_mush:
    .byte   0x16, 0x27, 0x18
.Lpal_fol_snow:
    .byte   0x30, 0x10, 0x00
.Lpal_fol_day:
    .byte   0x29, 0x1A, 0x0F

.Lpal_underground:
    .byte   0x29, 0x1A, 0x09      @ pal_bg[0][1..3]
    .byte   0x3C, 0x1C, 0x0F      @ pal_bg[1][1..3]
    .byte   0x30, 0x21, 0x1C      @ pal_bg[2][1..3]
    .byte   0x27, 0x17, 0x1C      @ pal_bg[3][1..3]
    .byte   0x1C, 0x36, 0x17      @ pal_sp[1][1..3]
    .byte   0x16, 0x30, 0x27      @ pal_sp[2][1..3]
    .byte   0x0C, 0x3C, 0x1C      @ pal_sp[3][1..3]

.Lpal_castle:
    .byte   0x30, 0x10, 0x00
    .byte   0x30, 0x10, 0x00
    .byte   0x30, 0x16, 0x00
    .byte   0x27, 0x17, 0x00
    .byte   0x1C, 0x36, 0x17
    .byte   0x16, 0x30, 0x27
    .byte   0x00, 0x30, 0x10

.Lpal_underwater:
    .byte   0x15, 0x12, 0x25
    .byte   0x3A, 0x1A, 0x0F
    .byte   0x30, 0x12, 0x0F
    .byte   0x27, 0x12, 0x0F
    .byte   0x10, 0x30, 0x27
    .byte   0x16, 0x30, 0x27
    .byte   0x0F, 0x30, 0x10

.Lpal_ow_snow:
    .byte   0x30, 0x21, 0x0F
    .byte   0x30, 0x21, 0x0F
    .byte   0x27, 0x17, 0x0F
    .byte   0x1A, 0x30, 0x27
    .byte   0x16, 0x30, 0x27
    .byte   0x0F, 0x36, 0x17

.Lpal_ow_day:
    .byte   0x36, 0x17, 0x0F
    .byte   0x30, 0x21, 0x0F
    .byte   0x27, 0x17, 0x0F
    .byte   0x1A, 0x30, 0x27
    .byte   0x16, 0x30, 0x27
    .byte   0x0F, 0x36, 0x17

.Lstr_luigi:
    .asciz  "LUIGI"
.Lstr_mario:
    .asciz  "MARIO"
.Lstr_world:
    .asciz  "WORLD"
.Lstr_time:
    .asciz  "TIME"
.Lstr_3spaces:
    .asciz  "   "
.Lstr_timeup:
    .asciz  "TIME UP"
.Lstr_gameover:
    .asciz  "GAME OVER"
