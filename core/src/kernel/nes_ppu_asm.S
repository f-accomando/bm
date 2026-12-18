/*
 * nes_ppu_asm.S - ARM1176JZF-S (ARMv6 A32) Assembly Routines for Native NES Port
 *
 * Didactic note (6502 vs ARMv6):
 *   - The NES 6502 is an 8-bit CPU with 3 general registers (A, X, Y) and no
 *     hardware multiplier. Every 16-bit addition requires CLC + two ADC pairs.
 *   - The Pi Zero W 1.1 (ARM1176JZF-S) is a 32-bit RISC CPU with 16 registers
 *     (r0-r15), barrel shifter on ALU operands, and conditional execution on
 *     almost every instruction (e.g. MOVGT = move only if signed greater-than).
 *
 * Calling convention (ARM EABI / AAPCS):
 *   - Arguments 1..4 are passed in r0, r1, r2, r3.
 *   - Return value goes in r0.
 *   - r0-r3 and r12 are caller-saved (scratch).
 *   - r4-r11 and lr must be preserved if modified (push/pop).
 */

    .syntax unified
    .arch armv6
    .text
    .align 2

/* ----------------------------------------------------------------------------
 * void nes_asm_draw_bg_tile_8x8(
 *     uint16_t       *dst,              // r0: destination RGB565 pixel pointer
 *     uint32_t        dst_stride_bytes, // r1: bytes per row in dst buffer
 *     const uint8_t  *tile_px,          // r2: 64 bytes of pre-decoded 0..3 indices
 *     const uint16_t *pal4              // r3: 4 RGB565 colors (uint16_t[4])
 * );
 *
 * Didactic comparison:
 *   On the NES, drawing a tile does not exist in CPU code: the 2C02 PPU fetches
 *   2 bitplanes from CHR-ROM per scanline in hardware.
 *   Here, on bare-metal ARM, we blit 8x8 pre-decoded pixels straight into RAM
 *   using post-indexed loads/stores ([r2], #1 and [r7], #2) which increment
 *   the pointer in the same instruction with zero extra cost.
 * -------------------------------------------------------------------------- */
    .global nes_asm_draw_bg_tile_8x8
    .type   nes_asm_draw_bg_tile_8x8, %function
nes_asm_draw_bg_tile_8x8:
    push    {r4, r5, r6, r7, lr}    @ Save callee-saved registers

    mov     r4, #8                  @ r4 = outer row counter (8 rows)
.Lrow_loop:
    mov     r7, r0                  @ r7 = write pointer for current row
    mov     r5, #8                  @ r5 = inner column counter (8 pixels)
.Lcol_loop:
    ldrb    r6, [r2], #1            @ r6 = *tile_px++ (2-bit color index 0..3)
    lsl     r6, r6, #1              @ r6 *= 2 (offset in bytes into uint16_t pal4[4])
    ldrh    r6, [r3, r6]            @ r6 = pal4[index] (16-bit RGB565 color)
    strh    r6, [r7], #2            @ *dst_row++ = r6 (write pixel, advance 2 bytes)

    subs    r5, r5, #1              @ col-- and update CPSR Z/N flags
    bne     .Lcol_loop              @ Repeat for remaining pixels in row

    add     r0, r0, r1              @ Advance row start pointer by dst_stride_bytes
    subs    r4, r4, #1              @ row-- and update flags
    bne     .Lrow_loop              @ Repeat for remaining rows

    pop     {r4, r5, r6, r7, pc}    @ Restore registers and return (pc = lr)


/* ----------------------------------------------------------------------------
 * void nes_asm_draw_bg_span(
 *     uint16_t       *dst,      // r0: destination RGB565 pixel pointer
 *     const uint8_t  *tile_row, // r1: pointer inside 8-byte tile row
 *     const uint16_t *pal4,     // r2: 4 RGB565 colors
 *     uint32_t        count     // r3: number of pixels (1..8)
 * );
 * Used for fine horizontal scrolling (scroll_x % 8 != 0) in ARMv6 ASM.
 * -------------------------------------------------------------------------- */
    .global nes_asm_draw_bg_span
    .type   nes_asm_draw_bg_span, %function
nes_asm_draw_bg_span:
    push    {r4, lr}
.Lspan_loop:
    ldrb    r4, [r1], #1            @ r4 = *tile_row++
    lsl     r4, r4, #1              @ r4 *= 2
    ldrh    r4, [r2, r4]            @ r4 = pal4[index]
    strh    r4, [r0], #2            @ *dst++ = r4
    subs    r3, r3, #1
    bne     .Lspan_loop
    pop     {r4, pc}


/* ----------------------------------------------------------------------------
 * void nes_asm_player_apply_gravity(nes_player_phys_t *p, int jump_held);
 *   r0 = p ([pos_y, vel_y, grav_hold, grav_fall, jump_latch]), r1 = jump_held
 *
 * Authentic SMB1 3-tier variable-height jump with release latch:
 *   - Once jump_held == 0 in mid-air, jump_latch is set to 1 until landing
 *     so re-pressing A cannot reduce gravity mid-flight.
 *   - Uses p->grav_hold when vel_y < 0 and jump_latch == 0; else p->grav_fall.
 * -------------------------------------------------------------------------- */
    .global nes_asm_player_apply_gravity
    .type   nes_asm_player_apply_gravity, %function
nes_asm_player_apply_gravity:
    ldr     r2, [r0, #0]            @ r2 = p->pos_y
    ldr     r3, [r0, #4]            @ r3 = p->vel_y

    cmp     r1, #0                  @ jump_held == 0?
    moveq   r12, #1
    streq   r12, [r0, #16]          @ latch release until next jump/bounce

    ldr     r12, [r0, #12]          @ default r12 = p->grav_fall
    cmp     r12, #0
    moveq   r12, #0x70              @ safety fallback
    cmp     r3, #0                  @ rising (vel_y < 0)?
    bge     .Lgrav_apply
    ldr     r1, [r0, #16]           @ check p->jump_latch
    cmp     r1, #0
    ldreq   r12, [r0, #8]           @ if rising AND unlatched, use p->grav_hold
    cmp     r12, #0
    moveq   r12, #0x20
.Lgrav_apply:

    add     r3, r3, r12             @ vel_y += gravity (1/256 px/frame^2)
    mov     r1, #0x0500             @ SMB1 ImposeGravity ($C009/$BF5E): max fall speed = 5.0 px/f
    cmp     r3, r1
    movgt   r3, r1                  @ clamp vel_y <= 0x0500 without branch

    add     r2, r2, r3              @ pos_y += vel_y
    str     r2, [r0, #0]
    str     r3, [r0, #4]
    bx      lr


/* ----------------------------------------------------------------------------
 * void nes_asm_player_move_x(int32_t *pos_x, int32_t *vel_x, int32_t dir, int flags);
 *   r0 = pos_x, r1 = vel_x, r2 = dir (-1/0/+1)
 *   r3 = flags: bit0=run(B/hold), bit1=on_ground, bit2=underwater
 *
 * Exact PAL Rev A constants ($B440..$B449, $B51C..$B622):
 *   - MaxLeft/Right: run +/-0x0300 (3.00 px/f), walk +/-0x01C0 (1.75 px/f),
 *     water swim +/-0x0130, water walk +/-0x00E0.
 *   - Accel/Friction: run +0x1C, walk +0x10, coast 0x18 (when fast) / 0x10.
 *   - Ground skid decel: 2x accel (0x38 running / 0x20 walking); air reverse 0x10.
 *   - Skid zero-snap threshold ($B5B6): |vel_x| < 0x00D0 snaps to 0 cleanly.
 * -------------------------------------------------------------------------- */
    .global nes_asm_player_move_x
    .type   nes_asm_player_move_x, %function
nes_asm_player_move_x:
    push    {r4, r5, lr}
    mov     r5, r3                  @ r5 = flags (bit0=run, bit1=ground, bit2=water)
    ldr     r3, [r1]                @ r3 = *vel_x

    cmp     r2, #0
    bgt     .Laccel_right
    blt     .Laccel_left

    /* dir == 0: SMB1 ground deceleration ($B5CC): 0x18 if fast (>=0x01C0), else 0x10 */
    tst     r5, #2
    beq     .Lmove_apply
    cmp     r3, #0x01C0
    cmnle   r3, #0x01C0
    mov     r4, #0x10
    movgt   r4, #0x18
    cmp     r3, #0
    beq     .Lmove_apply
    blt     .Lcoast_neg
    subs    r3, r3, r4
    movlt   r3, #0
    b       .Lmove_apply
.Lcoast_neg:
    adds    r3, r3, r4
    movgt   r3, #0
    b       .Lmove_apply

.Laccel_right:
    cmp     r3, #0                  @ skidding (vel_x < 0 while pressing right)?
    bge     .Lwalk_right
    cmn     r3, #0x00D0             @ |vel_x| < 0x00D0 -> snap to 0 ($B5B6)
    movgt   r3, #0
    bgt     .Lwalk_right
    tst     r5, #2                  @ on ground?
    beq     .Lair_rev_r
    tst     r5, #1
    movne   r4, #0x38               @ 2x run skid decel
    moveq   r4, #0x20               @ 2x walk skid decel
    b       .Lapply_right_spd
.Lair_rev_r:
    mov     r4, #0x10               @ air deceleration without 2x
    b       .Lapply_right_spd
.Lwalk_right:
    tst     r5, #1
    movne   r4, #0x1C               @ PAL run accel ($B447+0 -> 0x01C0>>4)
    moveq   r4, #0x10               @ PAL walk accel ($B447+1 -> 0x0100>>4)
.Lapply_right_spd:
    add     r3, r3, r4
    tst     r5, #4                  @ underwater?
    bne     .Lwater_cap_r
    tst     r5, #1
    movne   r4, #0x0300             @ PAL max run speed ($B443+0 = 0x30)
    moveq   r4, #0x01C0             @ PAL max walk speed ($B443+1 = 0x1C)
    b       .Lclamp_r
.Lwater_cap_r:
    tst     r5, #2
    movne   r4, #0x00E0             @ PAL water walk cap ($B443+3 = 0x0E)
    moveq   r4, #0x0130             @ PAL water swim cap ($B443+2 = 0x13)
.Lclamp_r:
    cmp     r3, r4
    movgt   r3, r4
    b       .Lmove_apply

.Laccel_left:
    cmp     r3, #0                  @ skidding (vel_x > 0 while pressing left)?
    ble     .Lwalk_left
    cmp     r3, #0x00D0             @ |vel_x| < 0x00D0 -> snap to 0 ($B5B6)
    movlt   r3, #0
    blt     .Lwalk_left
    tst     r5, #2
    beq     .Lair_rev_l
    tst     r5, #1
    movne   r4, #0x38               @ 2x run skid decel
    moveq   r4, #0x20               @ 2x walk skid decel
    b       .Lapply_left_spd
.Lair_rev_l:
    mov     r4, #0x10
    b       .Lapply_left_spd
.Lwalk_left:
    tst     r5, #1
    movne   r4, #0x1C
    moveq   r4, #0x10
.Lapply_left_spd:
    sub     r3, r3, r4
    tst     r5, #4
    bne     .Lwater_cap_l
    tst     r5, #1
    movne   r4, #0x0300
    moveq   r4, #0x01C0
    b       .Lclamp_l
.Lwater_cap_l:
    tst     r5, #2
    movne   r4, #0x00E0
    moveq   r4, #0x0130
.Lclamp_l:
    rsb     r4, r4, #0              @ -max_speed
    cmp     r3, r4
    movlt   r3, r4

.Lmove_apply:
    ldr     r4, [r0]
    add     r4, r4, r3
    cmp     r4, #0
    movlt   r4, #0
    movlt   r3, #0
    str     r4, [r0]
    str     r3, [r1]
    pop     {r4, r5, pc}


/* ----------------------------------------------------------------------------
 * int nes_asm_aabb_overlap(int32_t ax, int32_t ay, int32_t bx, int32_t by,
 *                          int32_t max_dx, int32_t max_dy);
 *   r0..r3 = ax, ay, bx, by
 *   [sp, #0] = max_dx, [sp, #4] = max_dy
 * -------------------------------------------------------------------------- */
    .global nes_asm_aabb_overlap
    .type   nes_asm_aabb_overlap, %function
nes_asm_aabb_overlap:
    ldr     r12, [sp, #0]           @ r12 = max_dx
    sub     r0, r0, r2              @ dx = ax - bx
    cmp     r0, #0
    rsblt   r0, r0, #0              @ abs(dx)
    cmp     r0, r12
    movge   r0, #0
    bxge    lr                      @ early conditional return

    ldr     r12, [sp, #4]           @ r12 = max_dy
    sub     r1, r1, r3              @ dy = ay - by
    cmp     r1, #0
    rsblt   r1, r1, #0              @ abs(dy)
    cmp     r1, r12
    movlt   r0, #1
    movge   r0, #0
    bx      lr


/* ----------------------------------------------------------------------------
 * void nes_asm_clear_oam(nes_oam_entry_t *oam, uint32_t count);
 *   r0 = pointer to ppu.oam[0] (each entry is 4 bytes, y is at offset 0)
 *   r1 = count (64)
 *
 * Didactic comparison vs 6502:
 *   On 6502 (SMB1 ClearSprites): LDX #$00 / LDA #$F8 / STA $0200,X / INX*4 / BNE.
 *   On ARMv6: `strb r2, [r0], #4` writes 0xF8 and advances by 4 bytes in 1 insn!
 * -------------------------------------------------------------------------- */
    .global nes_asm_clear_oam
    .type   nes_asm_clear_oam, %function
nes_asm_clear_oam:
    mov     r2, #0xF8               @ Y = 248 (off-screen)
.Loam_loop:
    strb    r2, [r0], #4            @ oam[i].y = 0xF8; oam++
    subs    r1, r1, #1
    bne     .Loam_loop
    bx      lr


/* ----------------------------------------------------------------------------
 * uint64_t nes_udivmod(uint32_t n, uint32_t d);
 *   r0 = n (dividend), r1 = d (divisor)
 *   Returns quotient in r0, remainder in r1 (d == 0 -> q = 0, r = 0).
 *   ARMv6 shifting restoring division using CLZ alignment.
 * -------------------------------------------------------------------------- */
    .global nes_udivmod
    .type   nes_udivmod, %function
nes_udivmod:
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    cmp     r0, r1
    movlo   r1, r0
    movlo   r0, #0
    bxlo    lr

    clz     r2, r0
    clz     r3, r1
    sub     r3, r3, r2
    lsl     r1, r1, r3
    mov     r12, #1
    lsl     r12, r12, r3
    mov     r2, #0
.Ludiv_loop:
    cmp     r0, r1
    subhs   r0, r0, r1
    orrhs   r2, r2, r12
    lsr     r1, r1, #1
    lsrs    r12, r12, #1
    bne     .Ludiv_loop

    mov     r1, r0
    mov     r0, r2
    bx      lr


/* ----------------------------------------------------------------------------
 * int64_t nes_sdivmod(int32_t n, int32_t d);
 *   r0 = n (dividend), r1 = d (divisor)
 *   Returns signed quotient in r0, remainder in r1 (d == 0 -> q = 0, r = 0).
 *   Truncates toward zero (C99 semantics: sign(r) == sign(n)).
 * -------------------------------------------------------------------------- */
    .global nes_sdivmod
    .type   nes_sdivmod, %function
nes_sdivmod:
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr

    push    {r4, r5, lr}
    eor     r4, r0, r1              @ bit 31 set if quotient is negative
    mov     r5, r0                  @ bit 31 set if remainder is negative
    cmp     r0, #0
    rsblt   r0, r0, #0              @ |n| (unsigned; works for INT32_MIN)
    cmp     r1, #0
    rsblt   r1, r1, #0              @ |d| (unsigned; works for INT32_MIN)
    bl      nes_udivmod
    cmp     r4, #0
    rsblt   r0, r0, #0
    cmp     r5, #0
    rsblt   r1, r1, #0
    pop     {r4, r5, pc}


/* ----------------------------------------------------------------------------
 * void *nes_memzero(void *dst, uint32_t bytes);
 *   r0 = dst, r1 = bytes
 *   Zero-fills `bytes` bytes at `dst`, returning `dst` in r0.
 * -------------------------------------------------------------------------- */
    .global nes_memzero
    .type   nes_memzero, %function
nes_memzero:
    mov     r2, r1
    mov     r1, #0
    b       nes_memset8


/* ----------------------------------------------------------------------------
 * void *nes_memset8(void *dst, uint32_t val, uint32_t bytes);
 *   r0 = dst, r1 = val (low 8 bits), r2 = bytes
 *   Fills `bytes` bytes at `dst` with `(uint8_t)val`, returning `dst` in r0.
 * -------------------------------------------------------------------------- */
    .global nes_memset8
    .type   nes_memset8, %function
nes_memset8:
    cmp     r2, #0
    bxeq    lr

    and     r1, r1, #0xFF
    orr     r1, r1, r1, lsl #8
    orr     r1, r1, r1, lsl #16
    mov     r3, r0

.Lmset_head:
    tst     r3, #3
    beq     .Lmset_aligned
    strb    r1, [r3], #1
    subs    r2, r2, #1
    bne     .Lmset_head
    bx      lr

.Lmset_aligned:
    cmp     r2, #16
    blo     .Lmset_words
    push    {r4, r5}
    mov     r4, r1
    mov     r5, r1
    mov     r12, r1
.Lmset_16:
    stmia   r3!, {r1, r4, r5, r12}
    sub     r2, r2, #16
    cmp     r2, #16
    bhs     .Lmset_16
    pop     {r4, r5}

.Lmset_words:
    cmp     r2, #4
    blo     .Lmset_tail
    str     r1, [r3], #4
    sub     r2, r2, #4
    b       .Lmset_words

.Lmset_tail:
    cmp     r2, #0
    bxeq    lr
.Lmset_tail_loop:
    strb    r1, [r3], #1
    subs    r2, r2, #1
    bne     .Lmset_tail_loop
    bx      lr
