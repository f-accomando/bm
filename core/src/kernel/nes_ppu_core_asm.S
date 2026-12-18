/*
 * nes_ppu_core_asm.S - Pure ARM32 (ARMv6) Native NES Software PPU & Aspect Blitter
 *
 * 1:1 port of core/src/kernel/nes_ppu.c lines 46-329:
 *   - nes_rgb565_to_fb32
 *   - nes_ppu_init
 *   - nes_ppu_render_frame (with internal get_attr_pal)
 *   - nes_blit_scaled_to_fb (with internal blend565)
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ----------------------------------------------------------------------------
 * uint32_t nes_rgb565_to_fb32(const framebuffer_t *fb, uint16_t c565);
 *   r0 = fb, r1 = c565
 *   Converts 16-bit RGB565 to 32-bit XRGB8888/XBGR8888 using nes_lut_5to8
 *   and nes_lut_6to8, respecting fb->is_rgb.
 *   Preserves r4-r11, sp, lr.
 * -------------------------------------------------------------------------- */
    .global nes_rgb565_to_fb32
    .type   nes_rgb565_to_fb32, %function
nes_rgb565_to_fb32:
    ldr     r2, =nes_lut_5to8
    lsr     r12, r1, #11
    and     r12, r12, #0x1F
    ldrb    r12, [r2, r12]          @ r12 = r
    and     r3, r1, #0x1F
    ldrb    r3, [r2, r3]            @ r3 = b
    ldr     r2, =nes_lut_6to8
    lsr     r1, r1, #5
    and     r1, r1, #0x3F
    ldrb    r1, [r2, r1]            @ r1 = g
    ldr     r0, [r0, #FB_IS_RGB]
    cmp     r0, #0
    mov     r0, #0xFF000000
    orr     r0, r0, r1, lsl #8      @ 0xFF000000 | (g << 8)
    orrne   r0, r0, r12             @ is_rgb != 0: | r
    orrne   r0, r0, r3, lsl #16     @              | (b << 16)
    orreq   r0, r0, r3              @ is_rgb == 0: | b
    orreq   r0, r0, r12, lsl #16    @              | (r << 16)
    bx      lr

/* ----------------------------------------------------------------------------
 * void nes_ppu_init(nes_ppu_t *ppu);
 *   r0 = ppu
 * -------------------------------------------------------------------------- */
    .global nes_ppu_init
    .type   nes_ppu_init, %function
nes_ppu_init:
    push    {r4, lr}
    mov     r4, r0

    ldr     r1, =PPU_SIZEOF
    bl      nes_memzero

    mov     r0, r4
    mov     r1, #0x24
    mov     r2, #1920
    bl      nes_memset8

    ldr     r0, =PPU_OAM
    add     r0, r4, r0
    mov     r1, #64
    bl      nes_asm_clear_oam

    ldr     r0, =.Linit_pals
    add     r1, r4, #PPU_PAL_BG
    mov     r2, #32
.Linit_pal_loop:
    ldrb    r3, [r0], #1
    strb    r3, [r1], #1
    subs    r2, r2, #1
    bne     .Linit_pal_loop

    pop     {r4, pc}

/* ----------------------------------------------------------------------------
 * Internal helper: uint8_t get_attr_pal(const nes_ppu_t *ppu, int nt, int tx, int ty)
 *   r0 = ppu, r1 = nt (0..1), r2 = tx (0..31), r3 = ty (0..29)
 *   Returns r0 = pal_id (0..3). Clobbers r1-r3, r12. Preserves r4-r11, sp, lr.
 * -------------------------------------------------------------------------- */
    .type   get_attr_pal, %function
get_attr_pal:
    lsr     r12, r3, #2             @ ty >> 2
    lsl     r12, r12, #3            @ (ty >> 2) * 8
    add     r12, r12, r2, lsr #2    @ attr_idx = (ty >> 2) * 8 + (tx >> 2)
    add     r12, r12, r1, lsl #6    @ + nt * 64
    add     r0, r0, #PPU_ATTR       @ ppu + 1920
    ldrb    r0, [r0, r12]           @ byte = ppu->attr[nt][attr_idx]
    and     r3, r3, #2              @ ty & 2
    and     r2, r2, #2              @ tx & 2
    orr     r2, r2, r3, lsl #1      @ shift = ((ty & 2) << 1) | (tx & 2)
    lsr     r0, r0, r2
    and     r0, r0, #3
    bx      lr

/* ----------------------------------------------------------------------------
 * void nes_ppu_render_frame(const nes_ppu_t *ppu, uint16_t *out_rgb565);
 *   r0 = ppu, r1 = out_rgb565
 * -------------------------------------------------------------------------- */
.equ RF_BG_PAL,         0           @ uint16_t bg_pal565[4][4]  (32 bytes)
.equ RF_HUD_PAL,        32          @ uint16_t hud_pal565[4][4] (32 bytes)
.equ RF_PPU,            64
.equ RF_OUT,            68
.equ RF_FINE_X,         72
.equ RF_DST_ROW,        76
.equ RF_MSK_ROW,        80
.equ RF_TILE_ID,        84
.equ RF_COUNT,          88
.equ RF_TR,             92
.equ RF_TILE_PX,        96
.equ RF_RY,             100
.equ RF_FRAME_SIZE,     108         @ + 36 pushed = 144 (8-byte aligned)

    .global nes_ppu_render_frame
    .type   nes_ppu_render_frame, %function
nes_ppu_render_frame:
    push    {r4-r11, lr}
    sub     sp, sp, #RF_FRAME_SIZE

    mov     r4, r0                  @ r4 = ppu
    mov     r5, r1                  @ r5 = out_rgb565
    str     r4, [sp, #RF_PPU]
    str     r5, [sp, #RF_OUT]

    @ Build bg_pal565[4][4] & hud_pal565[4][4]
    ldr     r6, =nes_master_pal
    add     r7, r4, #PPU_PAL_BG
    ldrb    r8, [r7]                @ ppu->pal_bg[0][0]
    and     r8, r8, #0x3F
    lsl     r8, r8, #1
    ldrh    r8, [r6, r8]            @ univ_bg_565

    mov     r9, #0                  @ i = 0..15
.Lpal_loop:
    tst     r9, #3
    moveq   r0, r8
    beq     .Lpal_store
    ldrb    r0, [r7, r9]
    and     r0, r0, #0x3F
    lsl     r0, r0, #1
    ldrh    r0, [r6, r0]
.Lpal_store:
    lsl     r1, r9, #1
    strh    r0, [sp, r1]            @ bg_pal565
    add     r1, r1, #RF_HUD_PAL
    strh    r0, [sp, r1]            @ hud_pal565
    add     r9, r9, #1
    cmp     r9, #16
    blt     .Lpal_loop

    ldrh    r0, [r6, #(0x30 * 2)]   @ nes_master_pal[0x30]
    strh    r0, [sp, #(RF_HUD_PAL + 18)] @ hud_pal565[2][1]

    @ --- Pass 1: Background Nametables + Opaque BG Priority Mask ---
    mov     r6, #0                  @ ty = 0..29
.Lbg_ty_loop:
    lsl     r0, r6, #3              @ py = ty * 8
    add     r1, r4, #PPU_SCROLL_X
    ldrh    r2, [r1, #2]            @ ppu->split_y
    cmp     r0, r2
    movlt   r3, #0                  @ sx = 0
    addlt   r7, sp, #RF_HUD_PAL     @ row_pal = hud_pal565
    ldrhge  r3, [r1, #0]            @ sx = ppu->scroll_x
    addge   r7, sp, #RF_BG_PAL      @ row_pal = bg_pal565

    and     r0, r3, #7              @ fine_x = sx & 7
    lsr     r8, r3, #3
    and     r8, r8, #63             @ start_col = (sx >> 3) & 63
    cmp     r0, #0
    bne     .Lbg_fine_nz

    @ Branch 1: fine_x == 0
    mov     r9, #0                  @ col = 0..31
.Lfine0_col_loop:
    add     r0, r8, r9
    and     r0, r0, #63             @ vcol
    lsr     r1, r0, #5
    and     r1, r1, #1              @ nt
    and     r2, r0, #31             @ tx

    rsb     r0, r1, r1, lsl #4      @ nt * 15
    lsl     r0, r0, #6              @ nt * 960
    add     r0, r0, r6, lsl #5      @ + ty * 32
    add     r0, r0, r2              @ + tx
    ldrb    r11, [r4, r0]           @ tile_id

    mov     r0, r4
    mov     r3, r6
    bl      get_attr_pal            @ r0 = pal_id

    add     r1, r11, #256           @ CHR_BG_BASE + tile_id
    ldr     r10, =nes_chr_tiles
    add     r10, r10, r1, lsl #6    @ tp

    add     r3, r7, r0, lsl #3      @ row_pal[pal_id]
    lsl     r0, r6, #12             @ py * 256 * 2
    add     r0, r0, r9, lsl #4      @ + col * 8 * 2
    add     r0, r5, r0              @ dst
    mov     r1, #512                @ NES_SCREEN_W * sizeof(uint16_t)
    mov     r2, r10                 @ tp
    bl      nes_asm_draw_bg_tile_8x8

    ldr     r0, =nes_bg_opaque
    add     r0, r0, r6, lsl #11     @ py * 256
    add     r0, r0, r9, lsl #3      @ + col * 8 (mp)
    cmp     r11, #0x24
    beq     .Lmask_zero_8x8

    mov     r1, #8
.Lmask_row_loop:
    mov     r2, #8
    mov     r3, r0
.Lmask_col_loop:
    ldrb    r12, [r10], #1
    cmp     r12, #0
    movne   r12, #1
    strb    r12, [r3], #1
    subs    r2, r2, #1
    bne     .Lmask_col_loop
    add     r0, r0, #256
    subs    r1, r1, #1
    bne     .Lmask_row_loop
    b       .Lfine0_next_col

.Lmask_zero_8x8:
    mov     r1, #8
    mov     r2, #0
.Lmask_zero_loop:
    str     r2, [r0]
    str     r2, [r0, #4]
    add     r0, r0, #256
    subs    r1, r1, #1
    bne     .Lmask_zero_loop

.Lfine0_next_col:
    add     r9, r9, #1
    cmp     r9, #NES_TILE_COLS
    blt     .Lfine0_col_loop
    b       .Lbg_ty_next

    @ Branch 2: fine_x != 0
.Lbg_fine_nz:
    str     r0, [sp, #RF_FINE_X]
    mov     r10, #0                 @ row = 0..7
.Lspan_row_loop:
    add     r0, r10, r6, lsl #3     @ py + row
    add     r1, r5, r0, lsl #9      @ dst_row
    str     r1, [sp, #RF_DST_ROW]
    ldr     r2, =nes_bg_opaque
    add     r2, r2, r0, lsl #8      @ msk_row
    str     r2, [sp, #RF_MSK_ROW]

    mov     r11, #0                 @ x_out = 0
    mov     r9, #0                  @ col = 0..32
.Lspan_col_loop:
    add     r0, r8, r9
    and     r0, r0, #63             @ vcol
    lsr     r1, r0, #5
    and     r1, r1, #1              @ nt
    and     r2, r0, #31             @ tx

    rsb     r0, r1, r1, lsl #4      @ nt * 15
    lsl     r0, r0, #6              @ nt * 960
    add     r0, r0, r6, lsl #5      @ + ty * 32
    add     r0, r0, r2              @ + tx
    ldrb    r0, [r4, r0]            @ tile_id
    str     r0, [sp, #RF_TILE_ID]

    mov     r0, r4
    mov     r3, r6
    bl      get_attr_pal            @ r0 = pal_id

    cmp     r9, #0
    ldreq   r1, [sp, #RF_FINE_X]    @ start_lx = (col == 0) ? fine_x : 0
    movne   r1, #0
    rsb     r3, r1, #8              @ count = 8 - start_lx
    add     r2, r11, r3
    cmp     r2, #NES_SCREEN_W
    rsbgt   r3, r11, #NES_SCREEN_W  @ if (x_out + count > 256) count = 256 - x_out
    cmp     r3, #0
    ble     .Lspan_next_col
    str     r3, [sp, #RF_COUNT]

    ldr     r12, [sp, #RF_TILE_ID]
    add     r12, r12, #256          @ CHR_BG_BASE + tile_id
    ldr     r2, =nes_chr_tiles
    add     r2, r2, r12, lsl #6
    add     r2, r2, r10, lsl #3
    add     r1, r2, r1              @ tr = &nes_chr_tiles[...][row * 8 + start_lx]
    str     r1, [sp, #RF_TR]

    add     r2, r7, r0, lsl #3      @ row_pal[pal_id]
    ldr     r0, [sp, #RF_DST_ROW]
    add     r0, r0, r11, lsl #1     @ dst_row + x_out
    bl      nes_asm_draw_bg_span

    ldr     r0, [sp, #RF_MSK_ROW]
    add     r0, r0, r11             @ msk_row + x_out
    ldr     r1, [sp, #RF_TR]
    ldr     r2, [sp, #RF_COUNT]
    ldr     r3, [sp, #RF_TILE_ID]
    add     r11, r11, r2            @ x_out += count
    cmp     r3, #0x24
    beq     .Lspan_mask_zero

.Lspan_mask_loop:
    ldrb    r12, [r1], #1
    cmp     r12, #0
    movne   r12, #1
    strb    r12, [r0], #1
    subs    r2, r2, #1
    bne     .Lspan_mask_loop
    b       .Lspan_next_col

.Lspan_mask_zero:
    mov     r12, #0
.Lspan_mask_zero_loop:
    strb    r12, [r0], #1
    subs    r2, r2, #1
    bne     .Lspan_mask_zero_loop

.Lspan_next_col:
    add     r9, r9, #1
    cmp     r9, #NES_TILE_COLS
    ble     .Lspan_col_loop

    add     r10, r10, #1
    cmp     r10, #8
    blt     .Lspan_row_loop

.Lbg_ty_next:
    add     r6, r6, #1
    cmp     r6, #NES_TILE_ROWS
    blt     .Lbg_ty_loop

    @ --- Pass 2: OAM Sprites (63..0) ---
    mov     r0, r4                  @ save ppu in r0 momentarily
    ldr     r4, =nes_master_pal     @ r4 = nes_master_pal
    ldr     r7, =nes_bg_opaque      @ r7 = nes_bg_opaque
    mov     r6, #63                 @ i = 63..0
.Loam_spr_loop:
    ldr     r1, =PPU_OAM
    add     r1, r0, r1
    add     r1, r1, r6, lsl #2      @ s = &ppu->oam[i]
    ldrb    r8, [r1, #OAM_Y]
    cmp     r8, #NES_SCREEN_H
    bhs     .Loam_next_spr

    ldrb    r9, [r1, #OAM_ATTR]
    ldrb    r10, [r1, #OAM_X]
    ldrb    r2, [r1, #OAM_TILE]
    ldr     r3, =nes_chr_tiles
    add     r3, r3, r2, lsl #6      @ tile_px (CHR_SP_BASE == 0)
    str     r3, [sp, #RF_TILE_PX]

    and     r2, r9, #NES_OAM_PAL_MASK
    add     r3, r0, #PPU_PAL_SP
    add     r11, r3, r2, lsl #2     @ &ppu->pal_sp[pal_id][0]

    mov     r12, #0                 @ ry = 0..7
.Lspr_ry_loop:
    add     r1, r8, r12             @ dy = s->y + ry
    cmp     r1, #NES_SCREEN_H
    bhs     .Loam_next_spr
    str     r12, [sp, #RF_RY]

    tst     r9, #NES_OAM_FLIP_V
    rsbne   r0, r12, #7             @ sy = 7 - ry
    moveq   r0, r12                 @ sy = ry
    ldr     r2, [sp, #RF_TILE_PX]
    add     r0, r2, r0, lsl #3      @ tile_row = tile_px + sy * 8
    lsl     r1, r1, #8              @ dy * 256
    mov     r2, #0                  @ rx = 0..7

.Lspr_rx_loop:
    add     r3, r10, r2             @ dx = s->x + rx
    cmp     r3, #NES_SCREEN_W
    bhs     .Lspr_next_ry

    tst     r9, #NES_OAM_FLIP_H
    rsbne   r12, r2, #7
    moveq   r12, r2
    ldrb    r12, [r0, r12]          @ c = tile_row[sx_px]
    cmp     r12, #0
    beq     .Lspr_next_rx

    add     r3, r1, r3              @ px_off = dy * 256 + dx
    tst     r9, #NES_OAM_BEHIND_BG
    beq     .Lspr_draw_px
    ldrb    lr, [r7, r3]            @ bg_opaque[px_off]
    cmp     lr, #0
    bne     .Lspr_next_rx

.Lspr_draw_px:
    ldrb    r12, [r11, r12]         @ ppu->pal_sp[pal_id][c]
    and     r12, r12, #0x3F
    lsl     r12, r12, #1
    ldrh    r12, [r4, r12]          @ nes_master_pal[...]
    lsl     r3, r3, #1
    strh    r12, [r5, r3]           @ out_rgb565[px_off]

.Lspr_next_rx:
    add     r2, r2, #1
    cmp     r2, #8
    blt     .Lspr_rx_loop

.Lspr_next_ry:
    ldr     r12, [sp, #RF_RY]
    add     r12, r12, #1
    cmp     r12, #8
    blt     .Lspr_ry_loop

    ldr     r0, [sp, #RF_PPU]       @ restore ppu into r0 for next sprite
    b       .Loam_next_spr_ok

.Loam_next_spr:
    ldr     r0, [sp, #RF_PPU]
.Loam_next_spr_ok:
    subs    r6, r6, #1
    bge     .Loam_spr_loop

    add     sp, sp, #RF_FRAME_SIZE
    pop     {r4-r11, pc}

/* ----------------------------------------------------------------------------
 * Internal helper: uint16_t blend565(uint16_t a, uint16_t b, uint32_t w_b)
 *   r0 = a, r1 = b, r2 = w_b (0..256)
 *   Returns r0 = blended RGB565. Clobbers r1-r3, r12. Preserves r4-r11, sp, lr.
 * -------------------------------------------------------------------------- */
    .type   blend565, %function
blend565:
    push    {r4, r5}
    rsb     r3, r2, #256            @ w_a = 256 - w_b

    lsr     r4, r0, #11
    and     r4, r4, #0x1F
    lsr     r5, r1, #11
    and     r5, r5, #0x1F
    mul     r4, r4, r3
    mla     r4, r5, r2, r4
    lsr     r4, r4, #8
    lsl     r12, r4, #11            @ r << 11

    lsr     r4, r0, #5
    and     r4, r4, #0x3F
    lsr     r5, r1, #5
    and     r5, r5, #0x3F
    mul     r4, r4, r3
    mla     r4, r5, r2, r4
    lsr     r4, r4, #8
    orr     r12, r12, r4, lsl #5    @ | (g << 5)

    and     r4, r0, #0x1F
    and     r5, r1, #0x1F
    mul     r4, r4, r3
    mla     r4, r5, r2, r4
    lsr     r4, r4, #8
    orr     r0, r12, r4             @ | bl

    pop     {r4, r5}
    bx      lr

/* ----------------------------------------------------------------------------
 * void nes_blit_scaled_to_fb(framebuffer_t *fb, const uint16_t *src,
 *                            int src_w, int src_h);
 *   r0 = fb, r1 = src, r2 = src_w, r3 = src_h
 * -------------------------------------------------------------------------- */
.equ BS_FB,             0
.equ BS_SRC,            4
.equ BS_SRC_W,          8
.equ BS_SRC_H,          12
.equ BS_DST_W,          16
.equ BS_DST_H,          20
.equ BS_DST_X,          24
.equ BS_DST_Y,          28
.equ BS_CLAMP_W,        32
.equ BS_STEP_Y,         36
.equ BS_VY,             40
.equ BS_DY,             44
.equ BS_FRAME_SIZE,     52          @ + 36 pushed = 88 (8-byte aligned)

    .global nes_blit_scaled_to_fb
    .type   nes_blit_scaled_to_fb, %function
nes_blit_scaled_to_fb:
    push    {r4-r11, lr}
    sub     sp, sp, #BS_FRAME_SIZE

    str     r0, [sp, #BS_FB]
    str     r1, [sp, #BS_SRC]
    str     r2, [sp, #BS_SRC_W]
    str     r3, [sp, #BS_SRC_H]

    mov     r4, r0                  @ fb
    mov     r5, r1                  @ src
    mov     r6, r2                  @ src_w
    mov     r7, r3                  @ src_h

    ldr     r8, [r4, #FB_HEIGHT]    @ dst_h = fb->height
    mul     r0, r8, r6
    mov     r1, r7
    bl      nes_udivmod
    mov     r9, r0                  @ dst_w = (dst_h * src_w) / src_h

    ldr     r10, [r4, #FB_WIDTH]
    cmp     r9, r10
    ble     .Lbs_dims_ok
    mov     r9, r10                 @ dst_w = fb->width
    mul     r0, r9, r7
    mov     r1, r6
    bl      nes_udivmod
    mov     r8, r0                  @ dst_h = (dst_w * src_h) / src_w

.Lbs_dims_ok:
    cmp     r9, #0
    cmpgt   r8, #0
    ble     .Lbs_ret

    sub     r0, r10, r9
    asr     r0, r0, #1
    str     r0, [sp, #BS_DST_X]
    ldr     r1, [r4, #FB_HEIGHT]
    sub     r1, r1, r8
    asr     r1, r1, #1
    str     r1, [sp, #BS_DST_Y]

    mov     r0, #2048
    cmp     r9, r0
    movle   r10, r9
    movgt   r10, r0                 @ clamp_w
    str     r9, [sp, #BS_DST_W]
    str     r8, [sp, #BS_DST_H]
    str     r10, [sp, #BS_CLAMP_W]

    mov     r0, r8
    mov     r1, r7
    bl      nes_udivmod             @ dst_h % src_h in r1
    cmp     r1, #0
    bne     .Lbs_bilinear
    mov     r0, r9
    mov     r1, r6
    bl      nes_udivmod             @ dst_w % src_w in r1
    cmp     r1, #0
    bne     .Lbs_bilinear

    @ --- Exact Integer Nearest-Neighbor Path ---
    ldr     r11, =nes_x_idx
    mov     r4, #0                  @ dx
.Lex_x_loop:
    mul     r0, r4, r6              @ dx * src_w
    mov     r1, r9                  @ dst_w
    bl      nes_udivmod
    str     r0, [r11, r4, lsl #2]
    add     r4, r4, #1
    cmp     r4, r10
    blt     .Lex_x_loop

    mov     r4, #0                  @ dy
.Lex_y_loop:
    ldr     r0, [sp, #BS_SRC_H]
    mul     r0, r4, r0              @ dy * src_h
    ldr     r1, [sp, #BS_DST_H]
    bl      nes_udivmod             @ sy = r0
    ldr     r1, [sp, #BS_SRC_W]
    mul     r0, r0, r1
    add     r7, r5, r0, lsl #1      @ srow = &src[sy * src_w]

    ldr     r0, [sp, #BS_DST_Y]
    add     r0, r0, r4              @ fy = dst_y + dy
    ldr     r10, [sp, #BS_FB]       @ fb
    ldr     r1, [r10, #FB_PITCH]
    ldr     r2, [r10, #FB_BASE]
    mla     r6, r0, r1, r2          @ fb->base + fy * fb->pitch

    ldr     r0, [sp, #BS_DST_X]
    ldr     r9, [sp, #BS_CLAMP_W]
    ldr     r8, [r10, #FB_DEPTH]
    mov     r1, #0                  @ dx = 0
    cmp     r8, #16
    bne     .Lex_32bpp

    add     r6, r6, r0, lsl #1
.Lex_16_loop:
    ldr     r2, [r11, r1, lsl #2]
    lsl     r2, r2, #1
    ldrh    r2, [r7, r2]
    strh    r2, [r6], #2
    add     r1, r1, #1
    cmp     r1, r9
    blt     .Lex_16_loop
    b       .Lex_y_next

.Lex_32bpp:
    add     r6, r6, r0, lsl #2
    mov     r8, r1                  @ dx = 0
.Lex_32_loop:
    mov     r0, r10                 @ fb
    ldr     r1, [r11, r8, lsl #2]
    lsl     r1, r1, #1
    ldrh    r1, [r7, r1]
    bl      nes_rgb565_to_fb32
    str     r0, [r6], #4
    add     r8, r8, #1
    cmp     r8, r9
    blt     .Lex_32_loop

.Lex_y_next:
    add     r4, r4, #1
    ldr     r0, [sp, #BS_DST_H]
    cmp     r4, r0
    blt     .Lex_y_loop
    b       .Lbs_ret

    @ --- 16.16 Fixed-Point Bilinear Filtering Path ---
.Lbs_bilinear:
    sub     r0, r6, #1              @ src_w - 1
    lsl     r0, r0, #16
    cmp     r9, #1
    subgt   r1, r9, #1
    movle   r1, #1
    bl      nes_udivmod
    mov     r4, r0                  @ step_x

    sub     r0, r7, #1              @ src_h - 1
    lsl     r0, r0, #16
    cmp     r8, #1
    subgt   r1, r8, #1
    movle   r1, #1
    bl      nes_udivmod
    str     r0, [sp, #BS_STEP_Y]

    ldr     r11, =nes_x_idx
    ldr     r8, =nes_x_frac
    mov     r9, #0                  @ dx
    sub     r12, r6, #1             @ src_w - 1
    sub     r3, r6, #2              @ src_w - 2
.Lbilin_x_pre:
    mul     r0, r9, r4              @ fx = dx * step_x
    lsr     r1, r0, #16             @ ix = fx >> 16
    cmp     r1, r12
    movge   r1, r3
    movge   r2, #256
    lsrlt   r2, r0, #8
    andlt   r2, r2, #0xFF
    str     r1, [r11], #4
    strh    r2, [r8], #2
    add     r9, r9, #1
    cmp     r9, r10
    blt     .Lbilin_x_pre

    mov     r0, #0
    str     r0, [sp, #BS_DY]
.Lbilin_y_loop:
    ldr     r0, [sp, #BS_DY]
    ldr     r1, [sp, #BS_STEP_Y]
    mul     r2, r0, r1              @ fy_fp = dy * step_y
    lsr     r3, r2, #16             @ iy = fy_fp >> 16
    lsr     r12, r2, #8
    and     r12, r12, #0xFF         @ vy
    ldr     r1, [sp, #BS_SRC_H]
    sub     r0, r1, #1
    cmp     r3, r0
    subge   r3, r1, #2
    movge   r12, #256
    str     r12, [sp, #BS_VY]

    ldr     r0, [sp, #BS_SRC_W]
    ldr     r1, [sp, #BS_SRC]
    mul     r2, r3, r0
    add     r4, r1, r2, lsl #1      @ r0_ptr = &src[iy * src_w]
    add     r5, r4, r0, lsl #1      @ r1_ptr = &src[(iy + 1) * src_w]
    ldr     r6, =nes_x_idx
    ldr     r7, =nes_x_frac
    ldr     r8, =nes_row_tmp
    ldr     r9, [sp, #BS_CLAMP_W]

.Lbilin_px:
    ldr     r12, [r6], #4           @ ix
    ldrh    r11, [r7], #2           @ x_frac[dx]
    add     r0, r4, r12, lsl #1
    ldrh    r1, [r0, #2]            @ r0[ix + 1]
    ldrh    r0, [r0]                @ r0[ix]
    mov     r2, r11
    bl      blend565
    mov     r10, r0                 @ p0

    ldr     r12, [r6, #-4]          @ ix
    add     r0, r5, r12, lsl #1
    ldrh    r1, [r0, #2]            @ r1[ix + 1]
    ldrh    r0, [r0]                @ r1[ix]
    mov     r2, r11
    bl      blend565
    mov     r1, r0                  @ p1

    mov     r0, r10                 @ p0
    ldr     r2, [sp, #BS_VY]        @ vy
    bl      blend565
    strh    r0, [r8], #2
    subs    r9, r9, #1
    bne     .Lbilin_px

    ldr     r0, [sp, #BS_DY]
    ldr     r1, [sp, #BS_DST_Y]
    add     r1, r1, r0              @ fy = dst_y + dy
    ldr     r4, [sp, #BS_FB]        @ fb
    ldr     r2, [r4, #FB_PITCH]
    ldr     r3, [r4, #FB_BASE]
    mla     r6, r1, r2, r3          @ fb->base + fy * fb->pitch

    ldr     r0, [sp, #BS_DST_X]
    ldr     r7, =nes_row_tmp
    ldr     r8, [sp, #BS_CLAMP_W]
    ldr     r2, [r4, #FB_DEPTH]
    cmp     r2, #16
    bne     .Lbilin_32bpp

    add     r6, r6, r0, lsl #1
.Lbilin_16_loop:
    ldrh    r1, [r7], #2
    strh    r1, [r6], #2
    subs    r8, r8, #1
    bne     .Lbilin_16_loop
    b       .Lbilin_y_next

.Lbilin_32bpp:
    add     r6, r6, r0, lsl #2
.Lbilin_32_loop:
    mov     r0, r4
    ldrh    r1, [r7], #2
    bl      nes_rgb565_to_fb32
    str     r0, [r6], #4
    subs    r8, r8, #1
    bne     .Lbilin_32_loop

.Lbilin_y_next:
    ldr     r0, [sp, #BS_DY]
    add     r0, r0, #1
    str     r0, [sp, #BS_DY]
    ldr     r1, [sp, #BS_DST_H]
    cmp     r0, r1
    blt     .Lbilin_y_loop

.Lbs_ret:
    add     sp, sp, #BS_FRAME_SIZE
    pop     {r4-r11, pc}

    .section .rodata
    .align 2
.Linit_pals:
    .byte   0x22, 0x2A, 0x1A, 0x0F  @ pal_bg[0]
    .byte   0x22, 0x36, 0x17, 0x0F  @ pal_bg[1]
    .byte   0x22, 0x30, 0x21, 0x0F  @ pal_bg[2]
    .byte   0x22, 0x27, 0x17, 0x0F  @ pal_bg[3]
    .byte   0x22, 0x16, 0x27, 0x18  @ pal_sp[0]
    .byte   0x22, 0x1A, 0x30, 0x27  @ pal_sp[1]
    .byte   0x22, 0x16, 0x30, 0x27  @ pal_sp[2]
    .byte   0x22, 0x0F, 0x36, 0x17  @ pal_sp[3]
