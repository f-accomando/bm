/*
 * nes_audio_asm.S - Pure ARM32 (ARMv6 + VFP) PAL 2A07 SFX Queue,
 *                   Synth Configuration & 4-Channel BGM Step/Sequencer
 *
 * 1:1 port of core/src/kernel/nes_ppu.c audio section and inline BGM sequencer.
 */

#include "nes_smb.inc"

    .syntax unified
    .arch armv6
    .fpu vfp
    .text
    .arm
    .align 2

/* ----------------------------------------------------------------------------
 * void nes_sfx_trigger(sfx_slot_t *s, int id);
 *   r0 = s (sfx_slot_t s[3]), r1 = id (SFX_COIN..SFX_PAUSE = 1..14)
 * -------------------------------------------------------------------------- */
    .global nes_sfx_trigger
    .type   nes_sfx_trigger, %function
nes_sfx_trigger:
    cmp     r1, #1
    bxlt    lr
    cmp     r1, #14
    bxgt    lr
    ldr     r2, =nes_sfx_table
    add     r2, r2, r1, lsl #3
    ldr     r3, [r2, #0]            @ p
    cmp     r3, #0
    bxeq    lr
    ldrb    r12, [r2, #4]           @ n (len)
    ldrb    r2, [r2, #5]            @ ch
    add     r0, r0, r2, lsl #3      @ &s[ch] (SFX_SLOT_SIZEOF = 8)
    str     r3, [r0, #SFX_SLOT_SEQ]
    strb    r12, [r0, #SFX_SLOT_LEN]
    mov     r3, #0
    strb    r3, [r0, #SFX_SLOT_IDX]
    mov     r3, #1
    strb    r3, [r0, #SFX_SLOT_TIMER]
    strb    r2, [r0, #SFX_SLOT_CH]
    bx      lr
    .size   nes_sfx_trigger, . - nes_sfx_trigger

/* ----------------------------------------------------------------------------
 * void nes_sfx_tick(sfx_slot_t *s);
 *   r0 = s (sfx_slot_t s[3])
 * -------------------------------------------------------------------------- */
    .global nes_sfx_tick
    .type   nes_sfx_tick, %function
nes_sfx_tick:
    push    {r4, r5, r6, lr}
    mov     r4, r0
    mov     r5, #3
.Lsfx_tick_loop:
    ldr     r0, [r4, #SFX_SLOT_SEQ]
    cmp     r0, #0
    beq     .Lsfx_tick_next
    ldrb    r1, [r4, #SFX_SLOT_TIMER]
    subs    r1, r1, #1
    strb    r1, [r4, #SFX_SLOT_TIMER]
    bne     .Lsfx_tick_next
    ldrb    r2, [r4, #SFX_SLOT_IDX]
    ldrb    r3, [r4, #SFX_SLOT_LEN]
    cmp     r2, r3
    blo     .Lsfx_tick_play
    mov     r1, #0
    str     r1, [r4, #SFX_SLOT_SEQ]
    b       .Lsfx_tick_next
.Lsfx_tick_play:
    add     r1, r2, #1
    strb    r1, [r4, #SFX_SLOT_IDX]
    add     r2, r2, r2, lsl #1      @ idx * 3
    add     r6, r0, r2, lsl #1      @ st = &seq[idx] (6 bytes per step)
    ldrb    r1, [r6, #SFX_STEP_FRAMES]
    cmp     r1, #0
    moveq   r12, #1
    movne   r12, r1
    strb    r12, [r4, #SFX_SLOT_TIMER]
    mov     r12, #NES_PAL_TICK_MS
    mul     r1, r12, r1             @ ms = st->frames * 20
    ldrh    r12, [r6, #SFX_STEP_HZ]
    vmov    s1, r12
    vcvt.f32.u32 s0, s1             @ hz_f32 -> s0
    ldrb    r0, [r4, #SFX_SLOT_CH]
    ldrb    r2, [r6, #SFX_STEP_WAVE]
    ldrb    r3, [r6, #SFX_STEP_VOL]
    bl      audio_note
.Lsfx_tick_next:
    add     r4, r4, #SFX_SLOT_SIZEOF
    subs    r5, r5, #1
    bne     .Lsfx_tick_loop
    pop     {r4, r5, r6, pc}
    .size   nes_sfx_tick, . - nes_sfx_tick

/* ----------------------------------------------------------------------------
 * void nes_audio_configure(void);
 * -------------------------------------------------------------------------- */
    .global nes_audio_configure
    .type   nes_audio_configure, %function
nes_audio_configure:
    push    {r4, lr}
    sub     sp, sp, #8
    bl      audio_reset
    bl      audio_regs
    mov     r1, #0
    mov     r2, #SYNTH_FLAG_RAW
    mov     r3, #7
.Lacfg_loop:
    strb    r1, [r0, #SYNTH_REVERB]
    strb    r2, [r0, #SYNTH_FLAGS]
    add     r0, r0, #SYNTH_VOICE_BYTES
    subs    r3, r3, #1
    bne     .Lacfg_loop

    mov     r0, #0
    mov     r1, #64
    bl      audio_duty
    mov     r0, #1
    mov     r1, #64
    bl      audio_duty
    mov     r0, #3
    mov     r1, #64
    bl      audio_duty
    mov     r0, #5
    mov     r1, #128
    bl      audio_duty

    mov     r12, #1
    str     r12, [sp, #0]
    mov     r0, #0
    mov     r1, #0
    mov     r2, #4
    mov     r3, #200
    bl      audio_envelope

    mov     r12, #2
    str     r12, [sp, #0]
    mov     r0, #1
    mov     r1, #0
    mov     r2, #8
    mov     r3, #190
    bl      audio_envelope

    mov     r12, #1
    str     r12, [sp, #0]
    mov     r0, #2
    mov     r1, #0
    mov     r2, #6
    mov     r3, #180
    bl      audio_envelope

    mov     r12, #2
    str     r12, [sp, #0]
    mov     r0, #3
    mov     r1, #0
    mov     r2, #14
    mov     r3, #155
    bl      audio_envelope

    mov     r12, #1
    str     r12, [sp, #0]
    mov     r0, #4
    mov     r1, #0
    mov     r2, #0
    mov     r3, #255
    bl      audio_envelope

    mov     r12, #2
    str     r12, [sp, #0]
    mov     r0, #5
    mov     r1, #0
    mov     r2, #14
    mov     r3, #155
    bl      audio_envelope

    mov     r12, #1
    str     r12, [sp, #0]
    mov     r0, #6
    mov     r1, #0
    mov     r2, #6
    mov     r3, #0
    bl      audio_envelope

    add     sp, sp, #8
    pop     {r4, pc}
    .size   nes_audio_configure, . - nes_audio_configure

/* ----------------------------------------------------------------------------
 * void nes_audio_silence_bgm(void);
 * -------------------------------------------------------------------------- */
    .global nes_audio_silence_bgm
    .type   nes_audio_silence_bgm, %function
nes_audio_silence_bgm:
    push    {r4, lr}
    mov     r4, #3
.Lasbgm_loop:
    mov     r0, r4
    bl      audio_note_off
    add     r4, r4, #1
    cmp     r4, #6
    ble     .Lasbgm_loop
    pop     {r4, pc}
    .size   nes_audio_silence_bgm, . - nes_audio_silence_bgm

/* ----------------------------------------------------------------------------
 * uint32_t nes_gate_ms(uint8_t len_frames, int hurry, uint32_t scale_ms);
 *   r0 = len_frames, r1 = hurry, r2 = scale_ms
 * -------------------------------------------------------------------------- */
    .global nes_gate_ms
    .type   nes_gate_ms, %function
nes_gate_ms:
    and     r0, r0, #0xFF
    cmp     r0, #0
    moveq   r0, #1
    cmp     r1, #0
    beq     .Lgms_no_hurry
    lsl     r0, r0, #1
    ldr     r3, =0xAAAAAAAB
    umull   r12, r3, r0, r3
    lsr     r0, r3, #1
    cmp     r0, #2
    movlo   r0, #2
.Lgms_no_hurry:
    mul     r0, r2, r0
    cmp     r0, #25
    movlo   r0, #25
    bx      lr
    .size   nes_gate_ms, . - nes_gate_ms

/* ----------------------------------------------------------------------------
 * void nes_play_music_step(const smb_step_t *n, int hurry);
 *   r0 = n, r1 = hurry
 * -------------------------------------------------------------------------- */
    .global nes_play_music_step
    .type   nes_play_music_step, %function
nes_play_music_step:
    push    {r4, r5, r6, lr}
    mov     r4, r0
    mov     r5, r1
    ldrb    r6, [r4, #SMB_STEP_TRIG]

    tst     r6, #0x01
    beq     .Lpms_p1
    ldrh    r0, [r4, #SMB_STEP_P2_HZ]
    cmp     r0, #0
    beq     .Lpms_p2_off
    ldrb    r0, [r4, #SMB_STEP_P2_LEN]
    mov     r1, r5
    mov     r2, #19
    bl      nes_gate_ms
    mov     r1, r0
    ldrh    r12, [r4, #SMB_STEP_P2_HZ]
    vmov    s1, r12
    vcvt.f32.u32 s0, s1
    mov     r0, #3
    mov     r2, #SYNTH_SQUARE
    mov     r3, #74
    bl      audio_note
    b       .Lpms_p1
.Lpms_p2_off:
    mov     r0, #3
    bl      audio_note_off

.Lpms_p1:
    tst     r6, #0x02
    beq     .Lpms_tri
    ldrh    r0, [r4, #SMB_STEP_P1_HZ]
    cmp     r0, #0
    beq     .Lpms_p1_off
    ldrb    r0, [r4, #SMB_STEP_P1_LEN]
    mov     r1, r5
    mov     r2, #19
    bl      nes_gate_ms
    mov     r1, r0
    ldrh    r12, [r4, #SMB_STEP_P1_HZ]
    vmov    s1, r12
    vcvt.f32.u32 s0, s1
    mov     r0, #5
    mov     r2, #SYNTH_SQUARE
    mov     r3, #66
    bl      audio_note
    b       .Lpms_tri
.Lpms_p1_off:
    mov     r0, #5
    bl      audio_note_off

.Lpms_tri:
    tst     r6, #0x04
    beq     .Lpms_noise
    ldrh    r0, [r4, #SMB_STEP_TRI_HZ]
    cmp     r0, #0
    beq     .Lpms_tri_off
    ldrb    r0, [r4, #SMB_STEP_TRI_LEN]
    mov     r1, r5
    mov     r2, #20
    bl      nes_gate_ms
    mov     r1, r0
    ldrh    r12, [r4, #SMB_STEP_TRI_HZ]
    vmov    s1, r12
    vcvt.f32.u32 s0, s1
    mov     r0, #4
    mov     r2, #SYNTH_TRIANGLE
    mov     r3, #128
    bl      audio_note
    b       .Lpms_noise
.Lpms_tri_off:
    mov     r0, #4
    bl      audio_note_off

.Lpms_noise:
    tst     r6, #0x08
    popeq   {r4, r5, r6, pc}
    ldrb    r0, [r4, #SMB_STEP_NOISE]
    cmp     r0, #0
    popeq   {r4, r5, r6, pc}
    and     r12, r0, #3
    lsl     r12, r12, #2
    ldr     r2, =nes_noise_freq_f32
    add     r2, r2, r12
    vldr    s0, [r2]
    ldr     r2, =nes_noise_gt
    ldr     r1, [r2, r12]
    ldr     r2, =nes_noise_vol
    ldr     r3, [r2, r12]
    mov     r0, #6
    mov     r2, #SYNTH_NOISE
    bl      audio_note
    pop     {r4, r5, r6, pc}
    .size   nes_play_music_step, . - nes_play_music_step

/* ----------------------------------------------------------------------------
 * void nes_bgm_tick(uint32_t *music_step, uint32_t *music_timer,
 *                   int *hurry_timer, int *hurry_step,
 *                   int cur_atype, int star_timer, int timer_sec);
 *   r0 = &music_step, r1 = &music_timer, r2 = &hurry_timer, r3 = &hurry_step
 *   [sp+0] = cur_atype, [sp+4] = star_timer, [sp+8] = timer_sec
 * -------------------------------------------------------------------------- */
    .global nes_bgm_tick
    .type   nes_bgm_tick, %function
nes_bgm_tick:
    push    {r4, r5, r6, r7, r8, r9, r10, lr}
    mov     r4, r0                  @ &music_step
    mov     r5, r1                  @ &music_timer
    mov     r6, r2                  @ &hurry_timer
    mov     r7, r3                  @ &hurry_step
    ldr     r8, [sp, #32]           @ cur_atype
    ldr     r9, [sp, #36]           @ star_timer
    ldr     r10, [sp, #40]          @ timer_sec

    ldr     r0, [r6]                @ *hurry_timer
    cmp     r0, #0
    ble     .Lbgm_check_music
    subs    r0, r0, #1
    str     r0, [r6]
    popne   {r4, r5, r6, r7, r8, r9, r10, pc}

    ldr     r1, =smb_sfx_hurry_up_len
    ldr     r1, [r1]
    ldr     r2, [r7]                @ hurry_step
    cmp     r2, r1
    bhs     .Lbgm_hurry_done
    add     r3, r2, #1
    str     r3, [r7]                @ hurry_step++
    add     r2, r2, r2, lsl #1      @ step * 3
    ldr     r0, =smb_sfx_hurry_up
    add     r0, r0, r2, lsl #2      @ n = &smb_sfx_hurry_up[step]
    ldrb    r1, [r0, #SMB_STEP_FRAMES]
    cmp     r1, #0
    moveq   r1, #6
    str     r1, [r6]                @ *hurry_timer = f
    mov     r1, #0                  @ hurry = 0
    bl      nes_play_music_step
    pop     {r4, r5, r6, r7, r8, r9, r10, pc}

.Lbgm_hurry_done:
    mov     r0, #0
    str     r0, [r6]
    mov     r0, #1
    str     r0, [r5]
    pop     {r4, r5, r6, r7, r8, r9, r10, pc}

.Lbgm_check_music:
    ldr     r0, [r5]                @ *music_timer
    cmp     r0, #0
    popeq   {r4, r5, r6, r7, r8, r9, r10, pc}
    subs    r0, r0, #1
    str     r0, [r5]
    popne   {r4, r5, r6, r7, r8, r9, r10, pc}

    cmp     r9, #0                  @ star_timer > 0
    ldrgt   r0, =smb_mus_starman
    ldrgt   r1, =smb_mus_starman_len
    bgt     .Lbgm_seq_ready

    cmp     r8, #AREA_UNDERGROUND
    ldreq   r0, =smb_mus_underground
    ldreq   r1, =smb_mus_underground_len
    beq     .Lbgm_seq_ready

    cmp     r8, #AREA_UNDERWATER
    ldreq   r0, =smb_mus_underwater
    ldreq   r1, =smb_mus_underwater_len
    beq     .Lbgm_seq_ready

    cmp     r8, #AREA_CASTLE
    ldreq   r0, =smb_mus_castle
    ldreq   r1, =smb_mus_castle_len
    beq     .Lbgm_seq_ready

    ldr     r0, =smb_mus_overworld
    ldr     r1, =smb_mus_overworld_len

.Lbgm_seq_ready:
    ldr     r1, [r1]                @ seq_len
    ldr     r2, [r4]                @ music_step
    cmp     r2, r1
    movhs   r2, #0
    add     r3, r2, #1
    str     r3, [r4]                @ music_step++
    add     r2, r2, r2, lsl #1      @ step * 3
    add     r0, r0, r2, lsl #2      @ n = &seq[step]
    ldrb    r1, [r0, #SMB_STEP_FRAMES]
    cmp     r1, #0
    moveq   r1, #8                  @ f = n->frames ? n->frames : 8u

    mov     r2, #0                  @ hurry = 0
    cmp     r10, #100
    bge     .Lbgm_no_hurry
    cmp     r9, #0
    bne     .Lbgm_no_hurry
    mov     r2, #1
    lsl     r1, r1, #1
    ldr     r3, =0xAAAAAAAB
    umull   r12, r3, r1, r3
    lsr     r1, r3, #1
    cmp     r1, #2
    movlo   r1, #2
.Lbgm_no_hurry:
    str     r1, [r5]                @ *music_timer = f
    mov     r1, r2                  @ hurry
    bl      nes_play_music_step
    pop     {r4, r5, r6, r7, r8, r9, r10, pc}
    .size   nes_bgm_tick, . - nes_bgm_tick
