/*
 * sotn_vdp_asm.S - ARM1176JZF-S (ARMv6 A32) Hot-Paths for Native SOTN Port
 *
 * Strictly ARMv6 A32 unified syntax (no movw/movt, no sdiv/udiv, no Thumb-2).
 */

    .syntax unified
    .arch armv6
    .text
    .align 2

/* ----------------------------------------------------------------------------
 * void sotn_asm_draw_tile16_4bpp_subpage(
 *     uint16_t       *dst,              // r0: destination RGB565 pointer
 *     uint32_t        dst_stride_bytes, // r1: bytes per row in dst buffer
 *     const uint8_t  *src_subpage_tile, // r2: top-left inside 128x128 4bpp sub-page (stride 64)
 *     const uint16_t *clut16            // r3: 16 RGB565 colors
 * );
 * Color index 0 is transparent (skipped). Advances src by +64 per row.
 * -------------------------------------------------------------------------- */
    .global sotn_asm_draw_tile16_4bpp_subpage
    .type   sotn_asm_draw_tile16_4bpp_subpage, %function
sotn_asm_draw_tile16_4bpp_subpage:
    push    {r4, r5, r6, r7, r8, lr}
    mov     r4, #16                 @ 16 rows
.Lsub_row:
    mov     r7, r0                  @ r7 = dst row cursor
    mov     r5, #8                  @ 8 packed bytes = 16 pixels
.Lsub_pair:
    ldrb    r6, [r2], #1
    ands    r8, r6, #0x0F
    lslne   r8, r8, #1
    ldrhne  r8, [r3, r8]
    strhne  r8, [r7]
    add     r7, r7, #2

    lsrs    r6, r6, #4
    lslne   r6, r6, #1
    ldrhne  r6, [r3, r6]
    strhne  r6, [r7]
    add     r7, r7, #2

    subs    r5, r5, #1
    bne     .Lsub_pair

    add     r2, r2, #56             @ 8 + 56 = 64 bytes per 128px 4bpp sub-page row
    add     r0, r0, r1
    subs    r4, r4, #1
    bne     .Lsub_row
    pop     {r4, r5, r6, r7, r8, pc}


/* ----------------------------------------------------------------------------
 * void sotn_asm_draw_tile16_4bpp_opaque(
 *     uint16_t       *dst,              // r0
 *     uint32_t        dst_stride_bytes, // r1
 *     const uint8_t  *tile_4bpp,        // r2: 128 bytes linear packed 4bpp
 *     const uint16_t *clut16            // r3
 * );
 * -------------------------------------------------------------------------- */
    .global sotn_asm_draw_tile16_4bpp_opaque
    .type   sotn_asm_draw_tile16_4bpp_opaque, %function
sotn_asm_draw_tile16_4bpp_opaque:
    push    {r4, r5, r6, r7, r8, lr}
    mov     r4, #16
.Lopa_row:
    mov     r7, r0
    mov     r5, #8
.Lopa_pair:
    ldrb    r6, [r2], #1
    and     r8, r6, #0x0F
    lsl     r8, r8, #1
    ldrh    r8, [r3, r8]
    strh    r8, [r7], #2

    lsr     r6, r6, #4
    lsl     r6, r6, #1
    ldrh    r6, [r3, r6]
    strh    r6, [r7], #2

    subs    r5, r5, #1
    bne     .Lopa_pair

    add     r0, r0, r1
    subs    r4, r4, #1
    bne     .Lopa_row
    pop     {r4, r5, r6, r7, r8, pc}


/* ----------------------------------------------------------------------------
 * void sotn_asm_draw_tile16_4bpp_trans(...)
 * -------------------------------------------------------------------------- */
    .global sotn_asm_draw_tile16_4bpp_trans
    .type   sotn_asm_draw_tile16_4bpp_trans, %function
sotn_asm_draw_tile16_4bpp_trans:
    push    {r4, r5, r6, r7, r8, lr}
    mov     r4, #16
.Ltrn_row:
    mov     r7, r0
    mov     r5, #8
.Ltrn_pair:
    ldrb    r6, [r2], #1
    ands    r8, r6, #0x0F
    lslne   r8, r8, #1
    ldrhne  r8, [r3, r8]
    strhne  r8, [r7]
    add     r7, r7, #2

    lsrs    r6, r6, #4
    lslne   r6, r6, #1
    ldrhne  r6, [r3, r6]
    strhne  r6, [r7]
    add     r7, r7, #2

    subs    r5, r5, #1
    bne     .Ltrn_pair

    add     r0, r0, r1
    subs    r4, r4, #1
    bne     .Ltrn_row
    pop     {r4, r5, r6, r7, r8, pc}


/* ----------------------------------------------------------------------------
 * void sotn_asm_blend_row_avg565(uint16_t *dst, uint32_t count, uint16_t tint565);
 * -------------------------------------------------------------------------- */
    .global sotn_asm_blend_row_avg565
    .type   sotn_asm_blend_row_avg565, %function
sotn_asm_blend_row_avg565:
    cmp     r1, #0
    bxeq    lr
    push    {r4, lr}
    ldr     r3, .Lavg_mask
    and     r2, r2, r3
    lsr     r2, r2, #1
.Lavg_loop:
    ldrh    r4, [r0]
    and     r4, r4, r3
    add     r4, r2, r4, lsr #1
    strh    r4, [r0], #2
    subs    r1, r1, #1
    bne     .Lavg_loop
    pop     {r4, pc}

    .align 2
.Lavg_mask:
    .word   0x0000F7DE


/* ----------------------------------------------------------------------------
 * void sotn_asm_blend_row_add565(
 *     uint16_t       *dst,          // r0
 *     const uint8_t  *src_4bpp_row, // r1
 *     uint32_t        count,        // r2
 *     const uint16_t *clut16        // r3
 * );
 * -------------------------------------------------------------------------- */
    .global sotn_asm_blend_row_add565
    .type   sotn_asm_blend_row_add565, %function
sotn_asm_blend_row_add565:
    cmp     r2, #0
    bxeq    lr
    push    {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    mov     r11, #0
    mov     r12, #0
.Ladd_loop:
    cmp     r11, #0
    ldrbeq  r12, [r1], #1
    andeq   r4, r12, #0x0F
    lsrne   r4, r12, #4
    eor     r11, r11, #1

    cmp     r4, #0
    beq     .Ladd_skip

    lsl     r4, r4, #1
    ldrh    r5, [r3, r4]
    ldrh    r6, [r0]

    and     r7, r5, #0x1F
    and     r8, r6, #0x1F
    add     r7, r7, r8
    cmp     r7, #31
    movgt   r7, #31

    lsr     r8, r5, #5
    and     r8, r8, #0x3F
    lsr     r9, r6, #5
    and     r9, r9, #0x3F
    add     r8, r8, r9
    cmp     r8, #63
    movgt   r8, #63

    lsr     r9, r5, #11
    lsr     r10, r6, #11
    add     r9, r9, r10
    cmp     r9, #31
    movgt   r9, #31

    orr     r7, r7, r8, lsl #5
    orr     r7, r7, r9, lsl #11
    strh    r7, [r0]

.Ladd_skip:
    add     r0, r0, #2
    subs    r2, r2, #1
    bne     .Ladd_loop

    pop     {r4, r5, r6, r7, r8, r9, r10, r11, pc}


/* ----------------------------------------------------------------------------
 * void sotn_asm_alucard_phys(sotn_phys_t *p, int move_dir, int jump_held);
 * -------------------------------------------------------------------------- */
    .global sotn_asm_alucard_phys
    .type   sotn_asm_alucard_phys, %function
sotn_asm_alucard_phys:
    push    {r4, r5, r6, lr}

    ldr     r3, [r0, #8]            @ r3 = p->vel_x
    ldr     r4, [r0, #40]           @ r4 = p->backdash_timer
    cmp     r4, #0
    bgt     .Lphys_vert

    ldr     r4, [r0, #24]           @ r4 = p->max_run
    cmp     r1, #0
    bgt     .Lphys_right
    blt     .Lphys_left

    ldr     r5, [r0, #32]           @ decel
    cmp     r3, #0
    bgt     .Lphys_dec_pos
    blt     .Lphys_dec_neg
    b       .Lphys_store_vx
.Lphys_dec_pos:
    subs    r3, r3, r5
    movlt   r3, #0
    b       .Lphys_store_vx
.Lphys_dec_neg:
    adds    r3, r3, r5
    movgt   r3, #0
    b       .Lphys_store_vx

.Lphys_right:
    ldr     r5, [r0, #28]           @ accel
    add     r3, r3, r5
    cmp     r3, r4
    movgt   r3, r4
    b       .Lphys_store_vx

.Lphys_left:
    ldr     r5, [r0, #28]
    sub     r3, r3, r5
    rsb     r6, r4, #0
    cmp     r3, r6
    movlt   r3, r6

.Lphys_store_vx:
    str     r3, [r0, #8]

.Lphys_vert:
    ldr     r4, [r0, #12]           @ vel_y
    ldr     r5, [r0, #36]           @ on_ground
    cmp     r5, #0
    bne     .Lphys_integrate

    cmp     r2, #0
    bne     .Lphys_grav
    ldr     r6, .Ljump_cut
    cmp     r4, r6
    asrlt   r4, r4, #1

.Lphys_grav:
    ldr     r5, [r0, #16]
    ldr     r6, [r0, #20]
    add     r4, r4, r5
    cmp     r4, r6
    movgt   r4, r6
    str     r4, [r0, #12]

.Lphys_integrate:
    ldr     r5, [r0, #0]
    add     r5, r5, r3
    str     r5, [r0, #0]

    ldr     r5, [r0, #4]
    add     r5, r5, r4
    str     r5, [r0, #4]

    pop     {r4, r5, r6, pc}

    .align 2
.Ljump_cut:
    .word   0xFFFE8000
    .ltorg
