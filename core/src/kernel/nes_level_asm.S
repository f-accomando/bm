/*
 * nes_level_asm.S - Pure ARM32 (ARMv6) SMB1 AreaParser & Level Queries
 *
 * 1:1 port of core/src/kernel/nes_level.c plus nes_halfway_col (from nes_ppu.c).
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .text
    .align 2

/* ----------------------------------------------------------------------------
 * Internal helper: put_mt
 *   r0 = lvl (preserved)
 *   r1 = col (preserved)
 *   r2 = row (preserved)
 *   r3 = mt | (meta << 8) (preserved)
 *   Clobbers: r12, CPSR
 * -------------------------------------------------------------------------- */
put_mt:
    cmp     r1, #NES_LEVEL_MAX_COLS
    bxhs    lr
    cmp     r2, #NES_LEVEL_ROWS
    bxhs    lr
    add     r12, r0, r1
    add     r12, r12, r2, lsl #9
    strb    r3, [r12]
    add     r12, r12, #LVL_META
    ror     r3, r3, #8
    strb    r3, [r12]
    ror     r3, r3, #24
    bx      lr


/* ----------------------------------------------------------------------------
 * Internal helper: apply_terrain_col(lvl, col, terrain_ctrl, area_type)
 *   r0 = lvl, r1 = col, r2 = terrain_ctrl, r3 = area_type
 * -------------------------------------------------------------------------- */
apply_terrain_col:
    push    {r4, r5, r6, r7, lr}
    and     r2, r2, #0x0F
    lsl     r2, r2, #1
    ldr     r12, =smb_terrain_list
    ldrb    r4, [r12, r2]           @ r4 = ceil_mask
    add     r2, r2, #1
    ldrb    r5, [r12, r2]           @ r5 = floor_mask

    @ ceil_mt: OVERWORLD -> MT_SMB_GROUND, UNDERWATER -> MT_SMB_UG_FLOOR, else -> MT_SMB_UG_BRICK
    cmp     r3, #AREA_OVERWORLD
    moveq   r6, #MT_SMB_GROUND
    beq     .Latc_floor_mt
    cmp     r3, #AREA_UNDERWATER
    moveq   r6, #MT_SMB_UG_FLOOR
    movne   r6, #MT_SMB_UG_BRICK

.Latc_floor_mt:
    @ floor_mt: UNDERWATER -> MT_SMB_UG_FLOOR, CASTLE -> MT_SMB_UG_BRICK, else -> MT_SMB_GROUND
    cmp     r3, #AREA_UNDERWATER
    moveq   r7, #MT_SMB_UG_FLOOR
    beq     .Latc_ceil_loop_init
    cmp     r3, #AREA_CASTLE
    moveq   r7, #MT_SMB_UG_BRICK
    movne   r7, #MT_SMB_GROUND

.Latc_ceil_loop_init:
    mov     r2, #0                  @ r = 0..7
    mov     r3, r6                  @ ceil_mt | (META_NONE << 8)
.Latc_ceil_loop:
    mov     r12, #1
    tst     r4, r12, lsl r2
    blne    put_mt
    add     r2, r2, #1
    cmp     r2, #8
    blt     .Latc_ceil_loop

    mov     r2, #8                  @ row = 8 + b (b = 0..4)
    mov     r3, r7                  @ floor_mt | (META_NONE << 8)
    mov     r4, #0                  @ b = 0
.Latc_floor_loop:
    mov     r12, #1
    tst     r5, r12, lsl r4
    blne    put_mt
    add     r2, r2, #1
    add     r4, r4, #1
    cmp     r4, #5
    blt     .Latc_floor_loop

    pop     {r4, r5, r6, r7, pc}


/* ----------------------------------------------------------------------------
 * Internal helper: apply_scenery_col(lvl, col, scenery_style, fg_style)
 *   r0 = lvl, r1 = col, r2 = scenery_style, r3 = fg_style
 * -------------------------------------------------------------------------- */
apply_scenery_col:
    push    {r4, r5, r6, r7, r8, lr}
    mov     r4, r0                  @ r4 = lvl
    mov     r5, r1                  @ r5 = col
    mov     r6, r2                  @ r6 = scenery_style
    mov     r7, r3                  @ r7 = fg_style

    sub     r12, r6, #1
    cmp     r12, #3
    bhs     .Lasc_fg

    @ (smb_back_scenery_ofs[scenery_style - 1] + (col % 48)) % 144
    mov     r0, r5
    mov     r1, #48
    bl      nes_udivmod             @ r1 = col % 48
    ldr     r12, =smb_back_scenery_ofs
    sub     r6, r6, #1
    ldrb    r0, [r12, r6]
    add     r0, r0, r1
    mov     r1, #144
    bl      nes_udivmod             @ r1 = index % 144
    ldr     r12, =smb_back_scenery_raw
    ldrb    r3, [r12, r1]           @ code
    cmp     r3, #0
    beq     .Lasc_fg

    lsr     r6, r3, #4              @ row = (code >> 4) & 0x0F
    and     r3, r3, #0x0F
    sub     r3, r3, #1              @ strip = (code & 0x0F) - 1
    cmp     r3, #12
    bhs     .Lasc_fg

    add     r3, r3, r3, lsl #1      @ strip * 3
    ldr     r8, =smb_back_scenery_mt
    add     r8, r8, r3              @ &smb_back_scenery_mt[strip * 3]
    mov     r0, r4                  @ lvl
    mov     r1, r5                  @ col
    mov     r2, r6                  @ row + k
    mov     r6, #3                  @ k countdown
.Lasc_back_loop:
    cmp     r2, #11
    bge     .Lasc_fg
    ldrb    r3, [r8], #1
    cmp     r3, #0
    blne    put_mt
    add     r2, r2, #1
    subs    r6, r6, #1
    bne     .Lasc_back_loop

.Lasc_fg:
    sub     r12, r7, #1
    cmp     r12, #3
    bhs     .Lasc_done

    @ smb_fore_scenery[fg_style - 1][0..12] (stride 13)
    sub     r7, r7, #1
    mov     r12, #13
    mul     r7, r7, r12
    ldr     r8, =smb_fore_scenery
    add     r8, r8, r7
    mov     r0, r4                  @ lvl
    mov     r1, r5                  @ col
    mov     r2, #0                  @ r = 0..12
.Lasc_fg_loop:
    ldrb    r3, [r8], #1
    cmp     r3, #0
    blne    put_mt
    add     r2, r2, #1
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Lasc_fg_loop

.Lasc_done:
    pop     {r4, r5, r6, r7, r8, pc}


/* ----------------------------------------------------------------------------
 * Internal helper: draw_pipe(lvl, col, top_row, height, enterable_in_r12)
 *   r0 = lvl, r1 = col, r2 = top_row, r3 = height, r12 = enterable
 * -------------------------------------------------------------------------- */
draw_pipe:
    push    {r4, r5, r6, r7, r8, lr}
    mov     r4, r0                  @ r4 = lvl
    mov     r5, r1                  @ r5 = col
    mov     r6, r2                  @ r6 = top_row
    mov     r7, r3                  @ r7 = height

    cmp     r12, #0
    movne   r8, #(META_PIPE_ENTER << 8)
    moveq   r8, #0

    mov     r3, #MT_SMB_PIPE_TOP_L
    orr     r3, r3, r8
    bl      put_mt
    add     r1, r5, #1
    mov     r3, #MT_SMB_PIPE_TOP_R
    orr     r3, r3, r8
    bl      put_mt

    mov     r8, #1                  @ r = 1
    b       .Ldp_cond
.Ldp_loop:
    mov     r1, r5
    mov     r3, #MT_SMB_PIPE_SHAFT_L
    bl      put_mt
    add     r1, r5, #1
    mov     r3, #MT_SMB_PIPE_SHAFT_R
    bl      put_mt
    add     r8, r8, #1
.Ldp_cond:
    cmp     r8, r7
    bge     .Ldp_record
    add     r2, r6, r8
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Ldp_loop

.Ldp_record:
    ldr     r2, =LVL_NUM_PIPES
    ldr     r3, [r4, r2]
    cmp     r3, #16
    bge     .Ldp_done
    add     r12, r4, r3, lsl #1
    ldr     r1, =LVL_PIPE_COL
    strh    r5, [r12, r1]
    add     r12, r4, r3
    ldr     r1, =LVL_PIPE_ROW
    strb    r6, [r12, r1]
    add     r3, r3, #1
    str     r3, [r4, r2]

.Ldp_done:
    pop     {r4, r5, r6, r7, r8, pc}


/* ----------------------------------------------------------------------------
 * Internal helper: draw_reverse_l_pipe_at(lvl, col, top_row)
 *   r0 = lvl, r1 = col, r2 = top_row
 * -------------------------------------------------------------------------- */
draw_reverse_l_pipe_at:
    push    {r4, r5, lr}
    cmp     r2, #1
    movlt   r2, #1
    cmp     r2, #10
    movgt   r2, #10

    mov     r4, r1                  @ r4 = col
    mov     r5, r2                  @ r5 = top_row

    mov     r2, #0                  @ r = 0..top_row-1
    b       .Lrlp_shaft_cond
.Lrlp_shaft_loop:
    add     r1, r4, #2
    mov     r3, #MT_SMB_PIPE_SHAFT_L
    bl      put_mt
    add     r1, r4, #3
    mov     r3, #MT_SMB_PIPE_SHAFT_R
    bl      put_mt
    add     r2, r2, #1
.Lrlp_shaft_cond:
    cmp     r2, r5
    blt     .Lrlp_shaft_loop

    @ top_row
    mov     r1, r4
    mov     r2, r5
    mov     r3, #MT_SMB_SIDE_PIPE_L
    orr     r3, r3, #(META_PIPE_ENTER << 8)
    bl      put_mt

    add     r1, r4, #1
    mov     r3, #MT_SMB_SIDE_PIPE_R
    bl      put_mt

    add     r1, r4, #2
    mov     r3, #MT_SMB_LPIPE_TOP_L
    bl      put_mt

    add     r1, r4, #3
    mov     r3, #MT_SMB_PIPE_SHAFT_R
    bl      put_mt

    @ top_row + 1
    add     r2, r5, #1
    mov     r1, r4
    mov     r3, #MT_SMB_LPIPE_TOP_R
    orr     r3, r3, #(META_PIPE_ENTER << 8)
    bl      put_mt

    add     r1, r4, #1
    mov     r3, #MT_SMB_LPIPE_BOT_L
    bl      put_mt

    add     r1, r4, #2
    mov     r3, #MT_SMB_LPIPE_BOT_R
    bl      put_mt

    add     r1, r4, #3
    mov     r3, #MT_SMB_PIPE_SHAFT_R
    bl      put_mt

    pop     {r4, r5, pc}


/* ----------------------------------------------------------------------------
 * Internal helper: draw_castle(lvl, col, start_row)
 *   r0 = lvl, r1 = col, r2 = start_row
 * -------------------------------------------------------------------------- */
draw_castle:
    push    {r4, r5, r6, r7, lr}
    cmp     r2, #0
    movlt   r2, #0
    cmp     r2, #6
    movgt   r2, #6

    mov     r4, r1                  @ base col
    mov     r5, r2                  @ start_row + dr
    ldr     r6, =smb_castle_mt      @ row pointer in smb_castle_mt (dr * 5)
    b       .Ldc_row_cond
.Ldc_row_loop:
    mov     r7, #0                  @ dx = 0..4
.Ldc_col_loop:
    rsb     r12, r7, #4             @ 4 - dx
    ldrb    r3, [r6, r12]
    cmp     r3, #0
    beq     .Ldc_next_col
    add     r1, r4, r7              @ col + dx
    mov     r2, r5                  @ start_row + dr
    bl      put_mt
.Ldc_next_col:
    add     r7, r7, #1
    cmp     r7, #5
    blt     .Ldc_col_loop

    add     r6, r6, #5
    add     r5, r5, #1
.Ldc_row_cond:
    cmp     r5, #11
    blt     .Ldc_row_loop

    pop     {r4, r5, r6, r7, pc}


/* ----------------------------------------------------------------------------
 * void nes_level_decode_area(nes_level_t *lvl, const uint8_t *area_data,
 *                            nes_area_type_t area_type);
 *   r0 = lvl, r1 = area_data, r2 = area_type
 * -------------------------------------------------------------------------- */
    .global nes_level_decode_area
    .type   nes_level_decode_area, %function
nes_level_decode_area:
    push    {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    sub     sp, sp, #8              @ 8-byte aligned scratch: [sp,#0]=terrain, [sp,#4]=scenery

    mov     r4, r0                  @ r4 = lvl
    mov     r5, r1                  @ r5 = area_data
    mov     r6, r2                  @ r6 = area_type

    @ Zero-fill lvl and init multi_coin_left to 10
    ldr     r1, =LVL_SIZEOF
    bl      nes_memzero

    add     r0, r4, #LVL_MULTI_COIN_LEFT
    mov     r1, #10
    mov     r2, #NES_LEVEL_MAX_COLS
    bl      nes_memset8

    ldr     r12, =LVL_AREA_TYPE
    strb    r6, [r4, r12]

    mvn     r3, #0
    ldr     r12, =LVL_AXE_COL
    add     r12, r4, r12
    str     r3, [r12, #0]           @ axe_col = -1
    str     r3, [r12, #4]           @ flag_col = -1
    str     r3, [r12, #8]           @ warp_col = -1

    @ 1. Parse 2-byte Area Header
    ldrb    r0, [r5, #0]            @ h0
    ldrb    r1, [r5, #1]            @ h1

    lsr     r2, r0, #6
    and     r2, r2, #0x03
    ldr     r12, =LVL_TIMER_SETTING
    strb    r2, [r4, r12]

    lsr     r2, r0, #3
    and     r2, r2, #0x07
    ldr     r12, =LVL_ENTRANCE_MODE
    strb    r2, [r4, r12]

    cmp     r2, #1
    movle   r3, #2
    movgt   r3, #9
    ldr     r12, =LVL_START_ROW
    str     r3, [r4, r12]

    and     r2, r0, #0x07           @ low3
    cmp     r2, #4
    movlo   r3, r2                  @ fg_scenery = low3
    movlo   r0, #0                  @ bg_color = 0
    movhs   r3, #0                  @ fg_scenery = 0
    movhs   r0, r2                  @ bg_color = low3
    ldr     r12, =LVL_FG_SCENERY
    strb    r3, [r4, r12]
    ldr     r12, =LVL_BG_COLOR
    strb    r0, [r4, r12]

    lsr     r2, r1, #6
    and     r2, r2, #0x03
    ldr     r12, =LVL_AREA_STYLE
    strb    r2, [r4, r12]

    lsr     r2, r1, #4
    and     r2, r2, #0x03           @ scenery
    and     r1, r1, #0x0F           @ terrain
    str     r1, [sp, #0]
    str     r2, [sp, #4]

    @ 2. Pre-scan y == 14 terrain/scenery/fg/bg changes using nes_level_tmp (1536 B)
    ldr     r7, =nes_level_tmp      @ +0=col_terrain, +512=col_scenery, +1024=col_fg
    mov     r8, r3                  @ save initial fg_scenery

    mov     r0, r7
    ldr     r1, [sp, #0]            @ terrain
    mov     r2, #NES_LEVEL_MAX_COLS
    bl      nes_memset8

    add     r0, r7, #512
    ldr     r1, [sp, #4]            @ scenery
    mov     r2, #NES_LEVEL_MAX_COLS
    bl      nes_memset8

    add     r0, r7, #1024
    mov     r1, r8                  @ fg_scenery
    mov     r2, #NES_LEVEL_MAX_COLS
    bl      nes_memset8

    add     r8, r5, #2              @ p = area_data + 2
    mov     r9, #0                  @ page = 0
.Lprescan_loop:
    ldrb    r0, [r8]
    cmp     r0, #0xFD
    beq     .Lprescan_apply
    ldrb    r1, [r8, #1]
    add     r8, r8, #2

    lsr     r2, r0, #4              @ x_in_page
    and     r3, r0, #0x0F           @ y
    tst     r1, #0x80
    addne   r9, r9, #1              @ page++
    and     r1, r1, #0x7F           @ obj

    cmp     r3, #13
    bne     .Lps_chk14
    tst     r1, #0x40
    andeq   r9, r1, #0x1F           @ page = obj & 0x1F
    b       .Lprescan_loop

.Lps_chk14:
    cmp     r3, #14
    bne     .Lprescan_loop

    add     r10, r2, r9, lsl #4     @ col = page * 16 + x_in_page
    cmp     r10, #NES_LEVEL_MAX_COLS
    bge     .Lprescan_loop

    tst     r1, #0x40
    bne     .Lps_fg

    and     r11, r1, #0x0F          @ new_t
    lsr     r1, r1, #4
    and     r1, r1, #0x03           @ new_s
    rsb     r2, r10, #NES_LEVEL_MAX_COLS
    add     r0, r7, r10
    str     r1, [sp, #0]            @ temp save new_s
    mov     r1, r11
    bl      nes_memset8

    add     r0, r7, #512
    add     r0, r0, r10
    ldr     r1, [sp, #0]            @ new_s
    rsb     r2, r10, #NES_LEVEL_MAX_COLS
    bl      nes_memset8
    b       .Lprescan_loop

.Lps_fg:
    and     r1, r1, #0x07           @ v = obj & 0x07
    cmp     r1, #4
    movlo   r11, r1                 @ nf = (v < 4) ? v : 0
    movhs   r11, #0
    blo     .Lps_fg_fill
    ldr     r12, =LVL_BG_COLOR
    ldrb    r2, [r4, r12]
    cmp     r2, #0
    strbeq  r1, [r4, r12]           @ if (v >= 4 && lvl->bg_color == 0) lvl->bg_color = v
.Lps_fg_fill:
    add     r0, r7, #1024
    add     r0, r0, r10
    mov     r1, r11
    rsb     r2, r10, #NES_LEVEL_MAX_COLS
    bl      nes_memset8
    b       .Lprescan_loop

.Lprescan_apply:
    mov     r9, #0                  @ c = 0..511
.Lapply_cols_loop:
    mov     r0, r4                  @ lvl
    mov     r1, r9                  @ c
    add     r12, r7, #512
    ldrb    r2, [r12, r9]           @ col_scenery[c]
    add     r12, r7, #1024
    ldrb    r3, [r12, r9]           @ col_fg[c]
    bl      apply_scenery_col

    mov     r0, r4                  @ lvl
    mov     r1, r9                  @ c
    ldrb    r2, [r7, r9]            @ col_terrain[c]
    mov     r3, r6                  @ area_type
    bl      apply_terrain_col

    add     r9, r9, #1
    cmp     r9, #NES_LEVEL_MAX_COLS
    blt     .Lapply_cols_loop

    @ 3. Decode all 2-byte AreaParser objects until 0xFD
    add     r5, r5, #2              @ r5 = p = area_data + 2
    mov     r7, #0                  @ r7 = page
    mov     r8, #32                 @ r8 = max_col

.Lobj_loop:
    ldrb    r0, [r5]
    cmp     r0, #0xFD
    beq     .Lobj_done
    ldrb    r1, [r5, #1]
    add     r5, r5, #2

    lsr     r2, r0, #4              @ x_in_page
    and     r10, r0, #0x0F          @ r10 = y
    tst     r1, #0x80
    addne   r7, r7, #1              @ page++
    and     r11, r1, #0x7F          @ r11 = obj

    add     r9, r2, r7, lsl #4      @ r9 = col = page * 16 + x_in_page

    cmp     r10, #13
    bne     .Lobj_not_pg
    tst     r11, #0x40
    andeq   r7, r11, #0x1F          @ page = obj & 0x1F
    beq     .Lobj_loop

.Lobj_not_pg:
    add     r12, r9, #8
    cmp     r12, r8
    movgt   r8, r12                 @ max_col = max(max_col, col + 8)

    cmp     r10, #12
    blt     .Ly_lt_12
    beq     .Ly_eq_12
    cmp     r10, #13
    beq     .Ly_eq_13
    cmp     r10, #15
    beq     .Ly_eq_15
    b       .Lobj_loop              @ y == 14

/* --- y < 12 --- */
.Ly_lt_12:
    mov     r0, r4                  @ lvl
    mov     r1, r9                  @ col
    mov     r2, r10                 @ y

    cmp     r11, #0x0C
    bhi     .Ly_lt_12_hi

    @ Dispatch obj 0x00..0x0C
    cmp     r11, #0x00
    bne     .Lobj_01
    mov     r3, #MT_SMB_QBLOCK
    orr     r3, r3, #(META_QBLOCK_MUSH << 8)
    bl      put_mt
    b       .Lobj_loop

.Lobj_01:
    cmp     r11, #0x01
    bne     .Lobj_02
    mov     r3, #MT_SMB_QBLOCK
    orr     r3, r3, #(META_QBLOCK_COIN << 8)
    bl      put_mt
    b       .Lobj_loop

.Lobj_02:
    cmp     r11, #0x02
    bne     .Lobj_03
    mov     r3, #MT_SMB_EMPTY
    orr     r3, r3, #(META_HIDDEN_COIN << 8)
    bl      put_mt
    b       .Lobj_loop

.Lobj_03:
    cmp     r11, #0x03
    bne     .Lobj_04_08
    mov     r3, #MT_SMB_EMPTY
    orr     r3, r3, #(META_HIDDEN_1UP << 8)
    bl      put_mt
    b       .Lobj_loop

.Lobj_04_08:
    cmp     r11, #0x08
    bhi     .Lobj_09_0C

    @ obj 0x04..0x08: powerup/10-coin/vine bricks
    ldr     r12, =.Lbrick_tags
    sub     r11, r11, #0x04
    ldrb    r12, [r12, r11]
    cmp     r6, #AREA_OVERWORLD
    moveq   r3, #MT_SMB_BRICK
    movne   r3, #MT_SMB_UG_BRICK
    orr     r3, r3, r12, lsl #8
    bl      put_mt
    b       .Lobj_loop

.Lobj_09_0C:
    cmp     r11, #0x09
    bne     .Lobj_0A_0C
    mov     r3, #MT_SMB_SIDE_PIPE_L
    orr     r3, r3, #(META_PIPE_ENTER << 8)
    bl      put_mt
    add     r1, r9, #1
    mov     r3, #MT_SMB_SIDE_PIPE_R
    bl      put_mt
    add     r2, r10, #1
    mov     r1, r9
    mov     r3, #MT_SMB_LPIPE_TOP_R
    orr     r3, r3, #(META_PIPE_ENTER << 8)
    bl      put_mt
    add     r1, r9, #1
    mov     r3, #MT_SMB_LPIPE_BOT_L
    bl      put_mt
    b       .Lobj_loop

.Lobj_0A_0C:
    cmp     r11, #0x0A
    bne     .Lobj_0B_0C
    mov     r3, #MT_SMB_USED_BLOCK
    bl      put_mt
    b       .Lobj_loop

.Lobj_0B_0C:
    cmp     r11, #0x0B
    bne     .Lobj_0C
    mov     r3, #MT_SMB_SPRING_T
    orr     r3, r3, #(META_SPRING << 8)
    bl      put_mt
    add     r2, r10, #1
    mov     r3, #MT_SMB_SPRING_B
    orr     r3, r3, #(META_SPRING << 8)
    bl      put_mt
    b       .Lobj_loop

.Lobj_0C:
    mov     r2, #9
    bl      draw_reverse_l_pipe_at
    b       .Lobj_loop

.Ly_lt_12_hi:
    and     r12, r11, #0xF0
    cmp     r12, #0x10
    beq     .Lobj_10
    cmp     r12, #0x20
    beq     .Lobj_20
    cmp     r12, #0x30
    beq     .Lobj_30
    cmp     r12, #0x40
    beq     .Lobj_40
    cmp     r12, #0x50
    beq     .Lobj_50
    cmp     r12, #0x60
    beq     .Lobj_60
    cmp     r12, #0x70
    beq     .Lobj_70
    b       .Lobj_loop

/* (obj & 0xF0) == 0x10: AreaStyle-dependent platform / cannon */
.Lobj_10:
    and     r11, r11, #0x0F
    add     r11, r11, #1            @ r11 = len (1..16)
    ldr     r12, =LVL_AREA_STYLE
    ldrb    r3, [r4, r12]
    cmp     r3, #2
    beq     .Lstyle_cannon
    cmp     r3, #3
    beq     .Lstyle_cloud
    cmp     r3, #1
    beq     .Lstyle_mush

    @ area_style == 0: Green Tree platform + wide bark trunk
    mov     r12, #0                 @ i = 0..len-1
    str     r12, [sp, #0]           @ store i on stack (r12 clobbered by put_mt)
.Ltree_top_loop:
    ldr     r12, [sp, #0]
    cmp     r12, #0
    moveq   r3, #MT_SMB_TREE_L
    beq     .Ltree_top_put
    sub     r3, r11, #1
    cmp     r12, r3
    moveq   r3, #MT_SMB_TREE_M
    movne   r3, #MT_SMB_TREE_TOP
.Ltree_top_put:
    add     r1, r9, r12
    mov     r2, r10
    bl      put_mt
    ldr     r12, [sp, #0]
    add     r12, r12, #1
    str     r12, [sp, #0]
    cmp     r12, r11
    blt     .Ltree_top_loop

    mov     r12, #1                 @ i = 1..len-2
    sub     r11, r11, #1            @ len - 1
    b       .Ltree_bark_col_cond
.Ltree_bark_col_loop:
    add     r1, r9, r12
    add     r2, r10, #1             @ r = y + 1 .. 12
    b       .Ltree_bark_row_cond
.Ltree_bark_row_loop:
    add     r3, r10, #1
    cmp     r2, r3
    moveq   r3, #MT_SMB_BARK_TOP
    movne   r3, #MT_SMB_BARK
    str     r12, [sp, #0]
    bl      put_mt
    ldr     r12, [sp, #0]
    add     r2, r2, #1
.Ltree_bark_row_cond:
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Ltree_bark_row_loop
    add     r12, r12, #1
.Ltree_bark_col_cond:
    cmp     r12, r11
    blt     .Ltree_bark_col_loop
    b       .Lobj_loop

.Lstyle_mush:
    mov     r12, #0
    str     r12, [sp, #0]
.Lmush_top_loop:
    ldr     r12, [sp, #0]
    cmp     r12, #0
    moveq   r3, #MT_SMB_MUSH_L
    beq     .Lmush_top_put
    sub     r3, r11, #1
    cmp     r12, r3
    moveq   r3, #MT_SMB_MUSH_R
    movne   r3, #MT_SMB_MUSH_M
.Lmush_top_put:
    add     r1, r9, r12
    mov     r2, r10
    bl      put_mt
    ldr     r12, [sp, #0]
    add     r12, r12, #1
    str     r12, [sp, #0]
    cmp     r12, r11
    blt     .Lmush_top_loop

    add     r1, r9, r11, lsr #1     @ stem_col = col + len / 2
    add     r2, r10, #1             @ r = y + 1 .. 12
    mov     r3, #MT_SMB_TREE_TRUNK
    b       .Lmush_stem_cond
.Lmush_stem_loop:
    bl      put_mt
    add     r2, r2, #1
.Lmush_stem_cond:
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Lmush_stem_loop
    b       .Lobj_loop

.Lstyle_cloud:
    mov     r3, #MT_SMB_CLOUD_BLOCK
.Lcloud_loop:
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Lcloud_loop
    b       .Lobj_loop

.Lstyle_cannon:
    mov     r3, #MT_SMB_CANNON_TOP
    bl      put_mt
    cmp     r11, #1
    ble     .Lcannon_record
    add     r2, r10, #1
    mov     r3, #MT_SMB_CANNON_MID
    bl      put_mt
    mov     r3, #MT_SMB_CANNON_BASE
    add     r2, r10, #2             @ y + r (r = 2)
    add     r11, r10, r11           @ y + len
    b       .Lcannon_base_cond
.Lcannon_base_loop:
    bl      put_mt
    add     r2, r2, #1
.Lcannon_base_cond:
    cmp     r2, r11
    bge     .Lcannon_record
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Lcannon_base_loop

.Lcannon_record:
    ldr     r2, =LVL_NUM_CANNONS
    ldr     r3, [r4, r2]
    cmp     r3, #16
    bge     .Lobj_loop
    add     r12, r4, r3, lsl #1
    ldr     r1, =LVL_CANNON_COL
    strh    r9, [r12, r1]
    add     r12, r4, r3
    ldr     r1, =LVL_CANNON_ROW
    strb    r10, [r12, r1]
    add     r3, r3, #1
    str     r3, [r4, r2]
    b       .Lobj_loop

/* (obj & 0xF0) == 0x20: horizontal bricks */
.Lobj_20:
    and     r11, r11, #0x0F
    add     r11, r11, #1
    cmp     r6, #AREA_OVERWORLD
    moveq   r3, #MT_SMB_BRICK
    movne   r3, #MT_SMB_UG_BRICK
    orr     r3, r3, #(META_BRICK << 8)
.Lobj_20_loop:
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Lobj_20_loop
    b       .Lobj_loop

/* (obj & 0xF0) == 0x30: horizontal solid blocks */
.Lobj_30:
    and     r11, r11, #0x0F
    add     r11, r11, #1
    mov     r3, #MT_SMB_SOLID_BLOCK
.Lobj_30_loop:
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Lobj_30_loop
    b       .Lobj_loop

/* (obj & 0xF0) == 0x40: horizontal coins */
.Lobj_40:
    and     r11, r11, #0x0F
    add     r11, r11, #1
    cmp     r6, #AREA_UNDERWATER
    moveq   r3, #MT_SMB_UW_COIN
    movne   r3, #MT_SMB_COIN
    orr     r3, r3, #(META_COIN << 8)
.Lobj_40_loop:
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Lobj_40_loop
    b       .Lobj_loop

/* (obj & 0xF0) == 0x50: vertical bricks */
.Lobj_50:
    and     r11, r11, #0x0F
    add     r11, r11, #1
    cmp     r6, #AREA_OVERWORLD
    moveq   r3, #MT_SMB_BRICK
    movne   r3, #MT_SMB_UG_BRICK
    orr     r3, r3, #(META_BRICK << 8)
.Lobj_50_loop:
    bl      put_mt
    add     r2, r2, #1
    subs    r11, r11, #1
    bne     .Lobj_50_loop
    b       .Lobj_loop

/* (obj & 0xF0) == 0x60: vertical coral / solid blocks */
.Lobj_60:
    and     r11, r11, #0x0F
    add     r11, r11, #1
    cmp     r6, #AREA_UNDERWATER
    moveq   r3, #MT_SMB_CORAL
    movne   r3, #MT_SMB_SOLID_BLOCK
.Lobj_60_loop:
    bl      put_mt
    add     r2, r2, #1
    subs    r11, r11, #1
    bne     .Lobj_60_loop
    b       .Lobj_loop

/* (obj & 0xF0) == 0x70: vertical pipe */
.Lobj_70:
    and     r3, r11, #0x07
    add     r3, r3, #1              @ height
    and     r12, r11, #0x08         @ enterable != 0
    bl      draw_pipe
    b       .Lobj_loop


/* --- y == 12 --- */
.Ly_eq_12:
    mov     r0, r4                  @ lvl
    and     r12, r11, #0xF0         @ sub
    and     r11, r11, #0x0F
    add     r11, r11, #1            @ len = (obj & 0x0F) + 1

    cmp     r12, #0x00
    beq     .Ly12_pit
    cmp     r12, #0x10
    beq     .Ly12_rope
    cmp     r12, #0x40
    bls     .Ly12_bridge            @ 0x20, 0x30, 0x40
    cmp     r12, #0x50
    beq     .Ly12_water
    cmp     r12, #0x70
    bls     .Ly12_qblock            @ 0x60, 0x70
    b       .Lobj_loop

.Ly12_pit:
    mov     r1, r9                  @ col
    mov     r3, #MT_SMB_EMPTY
.Ly12_pit_col:
    mov     r2, #8
.Ly12_pit_row:
    bl      put_mt
    add     r2, r2, #1
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Ly12_pit_row
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Ly12_pit_col
    b       .Lobj_loop

.Ly12_rope:
    mov     r1, r9
    mov     r2, #1
    mov     r3, #MT_SMB_BALANCE_ROPE
.Ly12_rope_loop:
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Ly12_rope_loop
    b       .Lobj_loop

.Ly12_bridge:
    cmp     r12, #0x20
    moveq   r10, #7
    beq     .Ly12_bridge_go
    cmp     r12, #0x30
    moveq   r10, #8
    movne   r10, #10
.Ly12_bridge_go:
    mov     r1, r9
.Ly12_bridge_loop:
    sub     r2, r10, #1
    mov     r3, #MT_SMB_BRIDGE_ROPE
    bl      put_mt
    mov     r2, r10
    mov     r3, #MT_SMB_BRIDGE
    orr     r3, r3, #(META_BRIDGE << 8)
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Ly12_bridge_loop
    b       .Lobj_loop

.Ly12_water:
    mov     r1, r9
.Ly12_water_loop:
    mov     r2, #10
    mov     r3, #MT_SMB_WATER_TOP
    bl      put_mt
    mov     r2, #11
    mov     r3, #MT_SMB_WATER_BODY
    bl      put_mt
    mov     r2, #12
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Ly12_water_loop
    b       .Lobj_loop

.Ly12_qblock:
    cmp     r12, #0x60
    moveq   r2, #3
    movne   r2, #7
    mov     r1, r9
    mov     r3, #MT_SMB_QBLOCK
    orr     r3, r3, #(META_QBLOCK_COIN << 8)
.Ly12_qblock_loop:
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Ly12_qblock_loop
    b       .Lobj_loop


/* --- y == 13 (obj & 0x40 != 0) --- */
.Ly_eq_13:
    mov     r0, r4                  @ lvl
    mov     r1, r9                  @ col

    cmp     r11, #0x40
    bne     .Ly13_41
    mov     r2, #9
    bl      draw_reverse_l_pipe_at
    b       .Lobj_loop

.Ly13_41:
    cmp     r11, #0x41
    bne     .Ly13_42
    ldr     r12, =LVL_FLAG_COL
    str     r9, [r4, r12]
    mov     r2, #0
    mov     r3, #MT_SMB_FLAGPOLE_TOP
    orr     r3, r3, #(META_FLAGPOLE << 8)
    bl      put_mt
    mov     r2, #1
    mov     r3, #MT_SMB_FLAGPOLE_SHAFT
    orr     r3, r3, #(META_FLAGPOLE << 8)
.Ly13_flag_loop:
    bl      put_mt
    add     r2, r2, #1
    cmp     r2, #9
    ble     .Ly13_flag_loop
    mov     r2, #10
    mov     r3, #MT_SMB_SOLID_BLOCK
    bl      put_mt
    b       .Lobj_loop

.Ly13_42:
    cmp     r11, #0x42
    bne     .Ly13_43
    ldr     r12, =LVL_AXE_COL
    str     r9, [r4, r12]
    mov     r2, #6
    mov     r3, #MT_SMB_AXE
    orr     r3, r3, #(META_AXE << 8)
    bl      put_mt
    b       .Lobj_loop

.Ly13_43:
    cmp     r11, #0x43
    bne     .Ly13_44
    mov     r2, #7
    mov     r3, #MT_SMB_CHAIN
    bl      put_mt
    b       .Lobj_loop

.Ly13_44:
    cmp     r11, #0x44
    bne     .Ly13_45_47
    mov     r11, #13
.Ly13_44_loop:
    mov     r2, #8
    mov     r3, #MT_SMB_BRIDGE
    orr     r3, r3, #(META_BRIDGE << 8)
    bl      put_mt
    mov     r3, #MT_SMB_EMPTY
    mov     r2, #9
    bl      put_mt
    mov     r2, #10
    bl      put_mt
    mov     r2, #11
    bl      put_mt
    mov     r2, #12
    bl      put_mt
    add     r1, r1, #1
    subs    r11, r11, #1
    bne     .Ly13_44_loop
    b       .Lobj_loop

.Ly13_45_47:
    cmp     r11, #0x47
    bhi     .Ly13_48_4A
    cmp     r11, #0x45
    ldreq   r12, =LVL_WARP_COL
    streq   r9, [r4, r12]
    ldr     r2, =LVL_NUM_SCROLL_STOPS
    ldr     r3, [r4, r2]
    cmp     r3, #4
    bge     .Lobj_loop
    add     r12, r4, r3, lsl #2
    ldr     r1, =LVL_SCROLL_STOP_COLS
    str     r9, [r12, r1]
    add     r3, r3, #1
    str     r3, [r4, r2]
    b       .Lobj_loop

.Ly13_48_4A:
    cmp     r11, #0x4A
    bhi     .Ly13_4B
    ldr     r2, =LVL_NUM_FRENZY
    ldr     r3, [r4, r2]
    cmp     r3, #12
    bge     .Lobj_loop
    add     r12, r4, r3, lsl #1
    ldr     r1, =LVL_FRENZY_COLS
    strh    r9, [r12, r1]
    add     r12, r4, r3
    ldr     r1, =LVL_FRENZY_TYPES
    strb    r11, [r12, r1]
    add     r3, r3, #1
    str     r3, [r4, r2]
    b       .Lobj_loop

.Ly13_4B:
    cmp     r11, #0x4B
    bne     .Lobj_loop
    ldr     r2, =LVL_NUM_LOOPS
    ldr     r3, [r4, r2]
    cmp     r3, #12
    bge     .Lobj_loop
    add     r12, r4, r3, lsl #1
    ldr     r1, =LVL_LOOP_COLS
    strh    r9, [r12, r1]
    add     r3, r3, #1
    str     r3, [r4, r2]
    b       .Lobj_loop


/* --- y == 15 --- */
.Ly_eq_15:
    mov     r0, r4                  @ lvl
    and     r12, r11, #0xF0
    cmp     r12, #0x10
    bls     .Ly15_rope              @ 0x00 or 0x10
    cmp     r12, #0x20
    beq     .Ly15_castle
    cmp     r12, #0x30
    beq     .Ly15_stair
    cmp     r12, #0x40
    beq     .Ly15_rlpipe
    b       .Lobj_loop

.Ly15_rope:
    cmp     r12, #0x00
    moveq   r3, #MT_SMB_ROPE
    movne   r3, #MT_SMB_BALANCE_ROPE
    mov     r1, r9
    mov     r2, #0
.Ly15_rope_loop:
    bl      put_mt
    add     r2, r2, #1
    cmp     r2, #NES_LEVEL_ROWS
    blt     .Ly15_rope_loop
    b       .Lobj_loop

.Ly15_castle:
    mov     r1, r9
    and     r2, r11, #0x0F
    bl      draw_castle
    b       .Lobj_loop

.Ly15_stair:
    and     r11, r11, #0x0F
    add     r11, r11, #1            @ h
    cmp     r11, #9
    movgt   r11, #9
    mov     r10, #0                 @ step = 0..h-1
    mov     r3, #MT_SMB_SOLID_BLOCK
.Ly15_stair_step:
    cmp     r10, #7
    movle   r12, r10
    movgt   r12, #7                 @ sh
    add     r1, r9, r10             @ col + step
    rsb     r2, r12, #10            @ r = 10 - sh .. 10
.Ly15_stair_row:
    bl      put_mt
    add     r2, r2, #1
    cmp     r2, #10
    ble     .Ly15_stair_row
    add     r10, r10, #1
    cmp     r10, r11
    blt     .Ly15_stair_step
    b       .Lobj_loop

.Ly15_rlpipe:
    and     r2, r11, #0x0F
    sub     r2, r2, #1
    cmp     r2, #1
    movlt   r2, #1
    cmp     r2, #10
    movgt   r2, #10
    mov     r1, r9
    bl      draw_reverse_l_pipe_at
    b       .Lobj_loop

.Lobj_done:
    cmp     r8, #NES_LEVEL_MAX_COLS
    movgt   r8, #NES_LEVEL_MAX_COLS
    ldr     r12, =LVL_WIDTH_COLS
    str     r8, [r4, r12]

    add     sp, sp, #8
    pop     {r4, r5, r6, r7, r8, r9, r10, r11, pc}

.Lbrick_tags:
    .byte   META_BRICK_MUSH, META_BRICK_VINE, META_BRICK_STAR, META_BRICK_10COIN, META_BRICK_1UP
    .align 2
    .ltorg


/* ----------------------------------------------------------------------------
 * void nes_level_stream_col(const nes_level_t *lvl, nes_ppu_t *ppu, int col);
 *   r0 = lvl, r1 = ppu, r2 = col
 * -------------------------------------------------------------------------- */
    .global nes_level_stream_col
    .type   nes_level_stream_col, %function
nes_level_stream_col:
    cmp     r2, #NES_LEVEL_MAX_COLS
    bxhs    lr

    push    {r4, r5, r6, r7, r8, r9, r10, lr}

    add     r4, r0, r2              @ r4 = &lvl->grid[0][col] (step +512/row)

    @ nt = (col >> 4) & 1
    lsr     r12, r2, #4
    and     r12, r12, #1
    cmp     r12, #0
    movne   r0, #NES_NAMETABLE_SIZE
    moveq   r0, #0                  @ r0 = nt * 960

    and     r3, r2, #15
    lsl     r3, r3, #1              @ r3 = tx = (col & 15) * 2

    @ r5 = &ppu->nametable[nt][4 * 32 + tx] (step +64/row)
    add     r5, r1, r0
    add     r5, r5, #128
    add     r5, r5, r3

    @ r6 = &ppu->attr[nt][tx >> 2]
    ldr     r6, =PPU_ATTR
    add     r6, r1, r6
    cmp     r12, #0
    addne   r6, r6, #64
    add     r6, r6, r3, lsr #2

    and     r8, r3, #2              @ r8 = tx & 2
    ldr     r9, =smb_metatile_gfx
    mov     r7, #4                  @ r7 = ty = 4, 6, ..., 28

.Lstream_row:
    ldrb    r10, [r4], #512         @ mt = lvl->grid[row][col]
    lsr     r0, r10, #6             @ pal = (mt >> 6) & 3
    add     r10, r9, r10, lsl #2    @ t = smb_metatile_gfx + mt * 4 (pal*64+idx == mt)

    ldrb    r1, [r10, #0]           @ t[0] TL
    ldrb    r2, [r10, #1]           @ t[1] BL
    ldrb    r3, [r10, #2]           @ t[2] TR
    ldrb    r12, [r10, #3]          @ t[3] BR
    strb    r1, [r5, #0]
    strb    r3, [r5, #1]
    strb    r2, [r5, #32]
    strb    r12, [r5, #33]
    add     r5, r5, #64

    @ attr_idx = (ty >> 2) * 8 + (tx >> 2)
    lsr     r12, r7, #2
    add     r12, r6, r12, lsl #3    @ &ppu->attr[nt][attr_idx]

    @ shift = ((ty & 2) << 1) | (tx & 2)
    and     r3, r7, #2
    lsl     r3, r3, #1
    orr     r3, r3, r8              @ shift

    mov     r1, #0x03
    lsl     r1, r1, r3              @ mask = 0x03 << shift
    ldrb    r2, [r12]
    bic     r2, r2, r1
    orr     r2, r2, r0, lsl r3
    strb    r2, [r12]

    add     r7, r7, #2
    cmp     r7, #30
    blt     .Lstream_row

    pop     {r4, r5, r6, r7, r8, r9, r10, pc}


/* ----------------------------------------------------------------------------
 * int nes_level_is_solid(const nes_level_t *lvl, int col, int row);
 *   r0 = lvl, r1 = col, r2 = row
 * -------------------------------------------------------------------------- */
    .global nes_level_is_solid
    .type   nes_level_is_solid, %function
nes_level_is_solid:
    add     r12, r0, #LVL_WIDTH_COLS
    ldr     r12, [r12]
    cmp     r1, #0
    movlt   r0, #1
    bxlt    lr
    cmp     r1, r12
    movge   r0, #1
    bxge    lr

    cmp     r2, #0
    bge     .Lis_solid_nonneg
    ldrb    r3, [r0, r1]            @ lvl->grid[0][col]
    cmp     r3, #MT_SMB_UG_BRICK
    cmpne   r3, #MT_SMB_GROUND
    moveq   r0, #1
    movne   r0, #0
    bx      lr

.Lis_solid_nonneg:
    cmp     r2, #NES_LEVEL_ROWS
    movge   r0, #0
    bxge    lr

    add     r12, r0, r1
    ldrb    r3, [r12, r2, lsl #9]   @ mt = lvl->grid[row][col]

    sub     r12, r3, #0x0D
    cmp     r12, #(0x21 - 0x0D)
    movls   r0, #1
    bxls    lr

    cmp     r3, #MT_SMB_CORAL
    moveq   r0, #1
    bxeq    lr

    sub     r12, r3, #0x51
    cmp     r12, #(0x6C - 0x51)
    movls   r0, #1
    bxls    lr

    cmp     r3, #MT_SMB_CLOUD_BLOCK
    moveq   r0, #1
    bxeq    lr

    cmp     r3, #MT_SMB_QBLOCK
    cmpne   r3, #0xC1
    cmpne   r3, #MT_SMB_USED_BLOCK
    moveq   r0, #1
    movne   r0, #0
    bx      lr


/* ----------------------------------------------------------------------------
 * int nes_level_is_bumpable(const nes_level_t *lvl, int col, int row);
 *   r0 = lvl, r1 = col, r2 = row
 * -------------------------------------------------------------------------- */
    .global nes_level_is_bumpable
    .type   nes_level_is_bumpable, %function
nes_level_is_bumpable:
    cmp     r1, #0
    blt     nes_level_is_solid
    add     r12, r0, #LVL_WIDTH_COLS
    ldr     r12, [r12]
    cmp     r1, r12
    bge     nes_level_is_solid
    cmp     r2, #NES_LEVEL_ROWS
    bhs     nes_level_is_solid

    add     r12, r0, r1
    add     r12, r12, r2, lsl #9
    add     r12, r12, #LVL_META
    ldrb    r3, [r12]
    cmp     r3, #META_HIDDEN_COIN
    cmpne   r3, #META_HIDDEN_1UP
    moveq   r0, #1
    bxeq    lr
    b       nes_level_is_solid


/* ----------------------------------------------------------------------------
 * void nes_level_set_tile(nes_level_t *lvl, int col, int row, uint8_t mt, uint8_t meta);
 *   r0 = lvl, r1 = col, r2 = row, r3 = mt, [sp, #0] = meta
 * -------------------------------------------------------------------------- */
    .global nes_level_set_tile
    .type   nes_level_set_tile, %function
nes_level_set_tile:
    add     r12, r0, #LVL_WIDTH_COLS
    ldr     r12, [r12]
    cmp     r1, #0
    bxlt    lr
    cmp     r1, r12
    bxge    lr
    cmp     r2, #NES_LEVEL_ROWS
    bxhs    lr

    add     r12, r0, r1
    add     r12, r12, r2, lsl #9
    strb    r3, [r12]
    ldrb    r3, [sp, #0]
    add     r12, r12, #LVL_META
    strb    r3, [r12]
    bx      lr


/* ----------------------------------------------------------------------------
 * int nes_halfway_col(int world_1based, int stage_1based);
 *   r0 = world_1based, r1 = stage_1based
 *   Returns checkpoint column (pg * 16) or 0.
 * -------------------------------------------------------------------------- */
    .global nes_halfway_col
    .type   nes_halfway_col, %function
nes_halfway_col:
    sub     r0, r0, #1              @ w
    sub     r1, r1, #1              @ l
    cmp     r0, #7
    movhi   r0, #0
    bxhi    lr
    cmp     r1, #3
    movhi   r0, #0
    bxhi    lr

    lsr     r2, r1, #1
    add     r2, r2, r0, lsl #1      @ w * 2 + (l >> 1)
    ldr     r3, =smb_halfway_page
    ldrb    r2, [r3, r2]
    tst     r1, #1
    andne   r0, r2, #0x0F
    lsreq   r0, r2, #4
    lsl     r0, r0, #4
    bx      lr
