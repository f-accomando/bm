/*
 * nes_data_music.S - Pure-ARM32 .rodata for SMB1 Music Tracks, SFX Tables & Audio Constants
 * Parsed verbatim from core/src/kernel/nes_smb_music.h and core/src/kernel/nes_ppu.c.
 */

#include "nes_smb.inc"

    .syntax unified
    .section .rodata

    .align 2
    .global smb_mus_overworld
    .type   smb_mus_overworld, %object
smb_mus_overworld:
    .hword   662,  371,  148
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   662,  371,  148
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   662,  371,  148
    .byte   2, 0x0F, 12, 12, 12, 12
    .hword   525,  371,  148
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   662,  371,  148
    .byte   2, 0x0F, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   787,  495,  394
    .byte   2, 0x0F, 24, 12, 24, 12
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword     0,  394,  197
    .byte   0, 0x07,  0, 24, 24,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  331,  197
    .byte   1, 0x0F, 18, 18, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   394,  263,  165
    .byte   0, 0x07, 18, 18, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0, 12
    .hword   331,  197,  132
    .byte   3, 0x0F, 18, 18, 18,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  6
    .hword   442,  263,  176
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 12, 12, 12,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword   468,  279,  186
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   442,  263,  176
    .byte   3, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   394,  263,  165
    .byte   1, 0x0F,  8,  8,  8,  8
    .hword   662,  394,  262
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   787,  495,  331
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   888,  525,  349
    .byte   2, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   697,  442,  295
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   787,  495,  331
    .byte   0, 0x07, 12, 12,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x0C,  0,  0,  0,  6
    .hword   662,  442,  262
    .byte   0, 0x07, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   3, 0x0C,  0,  0,  0,  6
    .hword   525,  331,  221
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  351,  247
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 18, 18, 18,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   525,  331,  197
    .byte   1, 0x0F, 18, 18, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   394,  263,  165
    .byte   0, 0x07, 18, 18, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0, 12
    .hword   331,  197,  132
    .byte   3, 0x0F, 18, 18, 18,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  6
    .hword   442,  263,  176
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 12, 12, 12,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword   468,  279,  186
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   442,  263,  176
    .byte   3, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   394,  263,  165
    .byte   1, 0x0F,  8,  8,  8,  8
    .hword   662,  394,  262
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   787,  495,  331
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   888,  525,  349
    .byte   2, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   697,  442,  295
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   787,  495,  331
    .byte   0, 0x07, 12, 12,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x0C,  0,  0,  0,  6
    .hword   662,  442,  262
    .byte   0, 0x07, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   3, 0x0C,  0,  0,  0,  6
    .hword   525,  331,  221
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  351,  247
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 18, 18, 18,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 18, 12
    .hword   787,  662,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   742,  626,  197
    .byte   0, 0x07,  6,  6, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   697,  590,    0
    .byte   2, 0x0B,  6,  6,  0,  6
    .hword   626,  495,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  262
    .byte   3, 0x0D,  0,  0, 12,  6
    .hword   662,  525,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  176
    .byte   1, 0x0F,  0,  0, 18,  6
    .hword   417,  331,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   525,  394,  262
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  262
    .byte   2, 0x0F,  0,  0, 12,  6
    .hword   442,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   525,  331,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   590,  351,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 18, 12
    .hword   787,  662,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   742,  626,  165
    .byte   0, 0x07,  6,  6, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   697,  590,    0
    .byte   2, 0x0B,  6,  6,  0,  6
    .hword   626,  495,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  197
    .byte   3, 0x0D,  0,  0,  6,  6
    .hword   662,  525,  262
    .byte   0, 0x07,  6,  6, 12,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x0B,  0,  0,  0,  6
    .hword  1050,  697,  775
    .byte   0, 0x07,  6, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x09,  0,  0,  0,  6
    .hword  1050,  697,  775
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword  1050,  697,  775
    .byte   2, 0x0F, 24,  6, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  6
    .hword     0,    0,  197
    .byte   3, 0x0C,  0,  0, 12,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 18, 12
    .hword   787,  662,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   742,  626,  197
    .byte   0, 0x07,  6,  6, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   697,  590,    0
    .byte   2, 0x0B,  6,  6,  0,  6
    .hword   626,  495,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  262
    .byte   3, 0x0D,  0,  0, 12,  6
    .hword   662,  525,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  176
    .byte   1, 0x0F,  0,  0, 18,  6
    .hword   417,  331,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   525,  394,  262
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  262
    .byte   2, 0x0F,  0,  0, 12,  6
    .hword   442,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   525,  331,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   590,  351,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 12, 12
    .hword   626,  417,  209
    .byte   3, 0x0F, 18,  6, 18,  6
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword   590,  351,  234
    .byte   0, 0x07, 18,  6, 18,  6
    .hword     0,    0,    0
    .byte   3, 0x0A,  0,  0,  0,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   525,  331,  262
    .byte   1, 0x0F, 24, 24, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  197
    .byte   2, 0x0F,  0,  0, 12, 12
    .hword     0,    0,  132
    .byte   3, 0x0C,  0,  0, 12,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 18, 12
    .hword   787,  662,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   742,  626,  197
    .byte   0, 0x07,  6,  6, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   697,  590,    0
    .byte   2, 0x0B,  6,  6,  0,  6
    .hword   626,  495,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  262
    .byte   3, 0x0D,  0,  0, 12,  6
    .hword   662,  525,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  176
    .byte   1, 0x0F,  0,  0, 18,  6
    .hword   417,  331,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   525,  394,  262
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  262
    .byte   2, 0x0F,  0,  0, 12,  6
    .hword   442,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   525,  331,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   590,  351,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 18, 12
    .hword   787,  662,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   742,  626,  165
    .byte   0, 0x07,  6,  6, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   697,  590,    0
    .byte   2, 0x0B,  6,  6,  0,  6
    .hword   626,  495,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  197
    .byte   3, 0x0D,  0,  0,  6,  6
    .hword   662,  525,  262
    .byte   0, 0x07,  6,  6, 12,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x0B,  0,  0,  0,  6
    .hword  1050,  697,  775
    .byte   0, 0x07,  6, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x09,  0,  0,  0,  6
    .hword  1050,  697,  775
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword  1050,  697,  775
    .byte   2, 0x0F, 24,  6, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  6
    .hword     0,    0,  197
    .byte   3, 0x0C,  0,  0, 12,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 18, 12
    .hword   787,  662,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   742,  626,  197
    .byte   0, 0x07,  6,  6, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   697,  590,    0
    .byte   2, 0x0B,  6,  6,  0,  6
    .hword   626,  495,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  262
    .byte   3, 0x0D,  0,  0, 12,  6
    .hword   662,  525,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  176
    .byte   1, 0x0F,  0,  0, 18,  6
    .hword   417,  331,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   525,  394,  262
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  262
    .byte   2, 0x0F,  0,  0, 12,  6
    .hword   442,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   525,  331,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   590,  351,    0
    .byte   0, 0x03,  6,  6,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  132
    .byte   1, 0x0F,  0,  0, 12, 12
    .hword   626,  417,  209
    .byte   3, 0x0F, 18,  6, 18,  6
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword   590,  351,  234
    .byte   0, 0x07, 18,  6, 18,  6
    .hword     0,    0,    0
    .byte   3, 0x0A,  0,  0,  0,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   525,  331,  262
    .byte   1, 0x0F, 24, 24, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,  197
    .byte   2, 0x0F,  0,  0, 12, 12
    .hword     0,    0,  132
    .byte   3, 0x0C,  0,  0, 12,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   525,  417,  104
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  417,    0
    .byte   0, 0x03, 12, 12,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  156
    .byte   2, 0x0F, 12, 12, 18, 12
    .hword   525,  417,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   590,  468,  209
    .byte   2, 0x0F,  6, 12, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   662,  394,  197
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  331,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   442,  331,  132
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   394,  263,    0
    .byte   0, 0x03, 24, 24,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,   99
    .byte   3, 0x0C,  0,  0, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  104
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  417,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x09,  0,  0,  0,  6
    .hword   525,  417,  156
    .byte   2, 0x0F,  6, 12, 18,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   525,  417,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   590,  468,  209
    .byte   2, 0x0F,  6,  6, 12,  6
    .hword   662,  394,    0
    .byte   0, 0x03, 18, 18,  0,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 18, 12
    .hword     0,    0,    0
    .byte   0, 0x03,  0,  0,  0,  6
    .hword     0,    0,  132
    .byte   2, 0x0C,  0,  0, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x09,  0,  0,  0,  6
    .hword     0,    0,   99
    .byte   3, 0x0C,  0,  0, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  104
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  417,    0
    .byte   0, 0x03, 12, 12,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  156
    .byte   2, 0x0F, 12, 12, 18, 12
    .hword   525,  417,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   590,  468,  209
    .byte   2, 0x0F,  6, 12, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   662,  394,  197
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  331,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   442,  331,  132
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   394,  263,    0
    .byte   0, 0x03, 24, 24,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,   99
    .byte   3, 0x0C,  0,  0, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   662,  371,  148
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   662,  371,  148
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   662,  371,  148
    .byte   2, 0x0F, 12, 12, 12, 12
    .hword   525,  371,  148
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   662,  371,  148
    .byte   2, 0x0F, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   787,  495,  394
    .byte   2, 0x0F, 24, 12, 24, 12
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword     0,  394,  197
    .byte   0, 0x07,  0, 24, 24,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  331,  197
    .byte   1, 0x0F, 18, 18, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   394,  263,  165
    .byte   0, 0x07, 18, 18, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0, 12
    .hword   331,  197,  132
    .byte   3, 0x0F, 18, 18, 18,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  6
    .hword   442,  263,  176
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 12, 12, 12,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword   468,  279,  186
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   442,  263,  176
    .byte   3, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   394,  263,  165
    .byte   1, 0x0F,  8,  8,  8,  8
    .hword   662,  394,  262
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   787,  495,  331
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   888,  525,  349
    .byte   2, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   697,  442,  295
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   787,  495,  331
    .byte   0, 0x07, 12, 12,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x0C,  0,  0,  0,  6
    .hword   662,  442,  262
    .byte   0, 0x07, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   3, 0x0C,  0,  0,  0,  6
    .hword   525,  331,  221
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  351,  247
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 18, 18, 18,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   525,  331,  197
    .byte   1, 0x0F, 18, 18, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   394,  263,  165
    .byte   0, 0x07, 18, 18, 18,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0, 12
    .hword   331,  197,  132
    .byte   3, 0x0F, 18, 18, 18,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  6
    .hword   442,  263,  176
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 12, 12, 12,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword   468,  279,  186
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   442,  263,  176
    .byte   3, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   394,  263,  165
    .byte   1, 0x0F,  8,  8,  8,  8
    .hword   662,  394,  262
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   787,  495,  331
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   888,  525,  349
    .byte   2, 0x0F,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   697,  442,  295
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   787,  495,  331
    .byte   0, 0x07, 12, 12,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword     0,    0,    0
    .byte   1, 0x0C,  0,  0,  0,  6
    .hword   662,  442,  262
    .byte   0, 0x07, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   3, 0x0C,  0,  0,  0,  6
    .hword   525,  331,  221
    .byte   0, 0x07,  6,  6,  6,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  351,  247
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   495,  295,  197
    .byte   0, 0x07, 18, 18, 18,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  8
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   662,  525,  132
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   525,  442,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  331,  186
    .byte   3, 0x0F, 18, 18,  6,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 12, 12
    .hword   417,  331,  262
    .byte   3, 0x0F, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   697,  525,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  176
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   697,  525,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   442,  351,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   495,  394,  148
    .byte   3, 0x0F,  8,  8, 18,  8
    .hword   888,  697,    0
    .byte   0, 0x03,  8,  8,  0,  8
    .hword   888,  697,    0
    .byte   0, 0x03,  8,  8,  0,  2
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword   888,  697,  197
    .byte   2, 0x0F,  8,  8, 12,  8
    .hword   787,  662,    0
    .byte   0, 0x03,  8,  8,  0,  4
    .hword     0,    0,  247
    .byte   3, 0x0C,  0,  0, 12,  4
    .hword   697,  590,    0
    .byte   0, 0x03,  8,  8,  0,  8
    .hword   662,  525,  197
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   525,  442,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   394,  331,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  197
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   662,  525,  132
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   525,  442,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  331,  186
    .byte   3, 0x0F, 18, 18,  6,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 12, 12
    .hword   417,  331,  262
    .byte   3, 0x0F, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   697,  525,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  176
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   697,  525,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   442,  351,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   495,  394,  197
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   697,  590,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   697,  590,  197
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   697,  590,  197
    .byte   2, 0x0F,  8,  8,  8,  8
    .hword   662,  525,  221
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  495,  247
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   525,  394,  262
    .byte   3, 0x0F, 24,  6, 12,  6
    .hword     0,  331,    0
    .byte   0, 0x02,  0, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12,  6
    .hword     0,  331,    0
    .byte   3, 0x0A,  0,  6,  0,  6
    .hword     0,  263,  132
    .byte   2, 0x0F,  0, 24, 24, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0, 12
    .hword   662,  525,  132
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   525,  442,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  331,  186
    .byte   3, 0x0F, 18, 18,  6,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 12, 12
    .hword   417,  331,  262
    .byte   3, 0x0F, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   697,  525,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  176
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   697,  525,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   442,  351,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   495,  394,  148
    .byte   3, 0x0F,  8,  8, 18,  8
    .hword   888,  697,    0
    .byte   0, 0x03,  8,  8,  0,  8
    .hword   888,  697,    0
    .byte   0, 0x03,  8,  8,  0,  2
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword   888,  697,  197
    .byte   2, 0x0F,  8,  8, 12,  8
    .hword   787,  662,    0
    .byte   0, 0x03,  8,  8,  0,  4
    .hword     0,    0,  247
    .byte   3, 0x0C,  0,  0, 12,  4
    .hword   697,  590,    0
    .byte   0, 0x03,  8,  8,  0,  8
    .hword   662,  525,  197
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   525,  442,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   394,  331,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  197
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   662,  525,  132
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   525,  442,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  331,  186
    .byte   3, 0x0F, 18, 18,  6,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 12, 12
    .hword   417,  331,  262
    .byte   3, 0x0F, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   697,  525,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  176
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   697,  525,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   442,  351,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   495,  394,  197
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   697,  590,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   697,  590,  197
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   697,  590,  197
    .byte   2, 0x0F,  8,  8,  8,  8
    .hword   662,  525,  221
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  495,  247
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   525,  394,  262
    .byte   3, 0x0F, 24,  6, 12,  6
    .hword     0,  331,    0
    .byte   0, 0x02,  0, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12,  6
    .hword     0,  331,    0
    .byte   3, 0x0A,  0,  6,  0,  6
    .hword     0,  263,  132
    .byte   2, 0x0F,  0, 24, 24, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0, 12
    .hword   525,  417,  104
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  417,    0
    .byte   0, 0x03, 12, 12,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  156
    .byte   2, 0x0F, 12, 12, 18, 12
    .hword   525,  417,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   590,  468,  209
    .byte   2, 0x0F,  6, 12, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   662,  394,  197
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  331,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   442,  331,  132
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   394,  263,    0
    .byte   0, 0x03, 24, 24,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,   99
    .byte   3, 0x0C,  0,  0, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  104
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  417,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x09,  0,  0,  0,  6
    .hword   525,  417,  156
    .byte   2, 0x0F,  6, 12, 18,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   525,  417,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   590,  468,  209
    .byte   2, 0x0F,  6,  6, 12,  6
    .hword   662,  394,    0
    .byte   0, 0x03, 18, 18,  0,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 18, 12
    .hword     0,    0,    0
    .byte   0, 0x03,  0,  0,  0,  6
    .hword     0,    0,  132
    .byte   2, 0x0C,  0,  0, 18, 12
    .hword     0,    0,    0
    .byte   3, 0x09,  0,  0,  0,  6
    .hword     0,    0,   99
    .byte   3, 0x0C,  0,  0, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  104
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  417,    0
    .byte   0, 0x03, 12, 12,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   525,  417,  156
    .byte   2, 0x0F, 12, 12, 18, 12
    .hword   525,  417,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   590,  468,  209
    .byte   2, 0x0F,  6, 12, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   662,  394,  197
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   525,  331,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   442,  331,  132
    .byte   2, 0x0F,  6,  6, 18,  6
    .hword   394,  263,    0
    .byte   0, 0x03, 24, 24,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,   99
    .byte   3, 0x0C,  0,  0, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   662,  371,  148
    .byte   2, 0x0F,  6,  6,  6,  6
    .hword   662,  371,  148
    .byte   0, 0x07, 12, 12, 12,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   662,  371,  148
    .byte   2, 0x0F, 12, 12, 12, 12
    .hword   525,  371,  148
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   662,  371,  148
    .byte   2, 0x0F, 12, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   787,  495,  394
    .byte   2, 0x0F, 24, 12, 24, 12
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  6
    .hword     0,  394,  197
    .byte   0, 0x07,  0, 24, 24,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword   662,  525,  132
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   525,  442,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  331,  186
    .byte   3, 0x0F, 18, 18,  6,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 12, 12
    .hword   417,  331,  262
    .byte   3, 0x0F, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   697,  525,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  176
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   697,  525,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   442,  351,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   495,  394,  148
    .byte   3, 0x0F,  8,  8, 18,  8
    .hword   888,  697,    0
    .byte   0, 0x03,  8,  8,  0,  8
    .hword   888,  697,    0
    .byte   0, 0x03,  8,  8,  0,  2
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword   888,  697,  197
    .byte   2, 0x0F,  8,  8, 12,  8
    .hword   787,  662,    0
    .byte   0, 0x03,  8,  8,  0,  4
    .hword     0,    0,  247
    .byte   3, 0x0C,  0,  0, 12,  4
    .hword   697,  590,    0
    .byte   0, 0x03,  8,  8,  0,  8
    .hword   662,  525,  197
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   525,  442,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   442,  351,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   394,  331,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  197
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   662,  525,  132
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   525,  442,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  331,  186
    .byte   3, 0x0F, 18, 18,  6,  6
    .hword     0,    0,  197
    .byte   2, 0x0C,  0,  0, 12, 12
    .hword   417,  331,  262
    .byte   3, 0x0F, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   3, 0x0F,  6,  6, 12,  6
    .hword   697,  525,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,  176
    .byte   0, 0x05,  0,  0, 12,  6
    .hword   697,  525,    0
    .byte   3, 0x0B,  6,  6,  0,  6
    .hword   442,  351,  262
    .byte   2, 0x0F, 24, 24,  6,  6
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  6,  6
    .hword     0,    0,  176
    .byte   3, 0x0C,  0,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  6
    .hword   495,  394,  197
    .byte   3, 0x0F,  6,  6, 18,  6
    .hword   697,  590,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   697,  590,  197
    .byte   3, 0x0F,  6,  6,  6,  6
    .hword   697,  590,  197
    .byte   2, 0x0F,  8,  8,  8,  8
    .hword   662,  525,  221
    .byte   0, 0x07,  8,  8,  8,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  4
    .hword   590,  495,  247
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   525,  394,  262
    .byte   3, 0x0F, 24,  6, 12,  6
    .hword     0,  331,    0
    .byte   0, 0x02,  0, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12,  6
    .hword     0,  331,    0
    .byte   3, 0x0A,  0,  6,  0,  6
    .hword     0,  263,  132
    .byte   2, 0x0F,  0, 24, 24, 12
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0, 12
    .size   smb_mus_overworld, 7008

    .align 2
    .global smb_mus_overworld_len
    .type   smb_mus_overworld_len, %object
smb_mus_overworld_len:
    .word   584
    .size   smb_mus_overworld_len, 4

    .align 2
    .global smb_mus_underground
    .type   smb_mus_underground, %object
smb_mus_underground:
    .hword   263,    0,  132
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   525,    0,  262
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   221,    0,  111
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   442,    0,  221
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   235,    0,  117
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   468,    0,  234
    .byte   0, 0x05,  6,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0, 36
    .hword   263,    0,  132
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   525,    0,  262
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   221,    0,  111
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   442,    0,  221
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   235,    0,  117
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   468,    0,  234
    .byte   0, 0x05,  6,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0, 36
    .hword   176,    0,   88
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   351,    0,  176
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   148,    0,   74
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   295,    0,  148
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   156,    0,   78
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   313,    0,  156
    .byte   0, 0x05,  6,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0, 36
    .hword   176,    0,   88
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   351,    0,  176
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   148,    0,   74
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   295,    0,  148
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   156,    0,   78
    .byte   0, 0x05,  6,  0,  6,  6
    .hword   313,    0,  156
    .byte   0, 0x05,  6,  0,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0, 24
    .hword   313,    0,  156
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   295,    0,  148
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   279,    0,  139
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   263,    0,  132
    .byte   0, 0x05, 12,  0, 12, 12
    .hword   313,    0,  156
    .byte   0, 0x05, 12,  0, 12, 12
    .hword   295,    0,  148
    .byte   0, 0x05, 12,  0, 12, 12
    .hword   209,    0,  104
    .byte   0, 0x05, 12,  0, 12, 12
    .hword   197,    0,   99
    .byte   0, 0x05, 12,  0, 12, 12
    .hword   279,    0,  139
    .byte   0, 0x05, 12,  0, 12, 12
    .hword   263,    0,  132
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   371,    0,  186
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   351,    0,  176
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   331,    0,  165
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   468,    0,  234
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   442,    0,  221
    .byte   0, 0x05,  4,  0,  4,  4
    .hword   417,    0,  209
    .byte   0, 0x05,  8,  0,  8,  8
    .hword   313,    0,  156
    .byte   0, 0x05,  8,  0,  8,  8
    .hword   249,    0,  124
    .byte   0, 0x05,  8,  0,  8,  8
    .hword   235,    0,  117
    .byte   0, 0x05,  8,  0,  8,  8
    .hword   221,    0,  111
    .byte   0, 0x05,  8,  0,  8,  8
    .hword   209,    0,  104
    .byte   0, 0x05,  8,  0,  8,  8
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0, 36
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0, 36
    .size   smb_mus_underground, 612

    .align 2
    .global smb_mus_underground_len
    .type   smb_mus_underground_len, %object
smb_mus_underground_len:
    .word   51
    .size   smb_mus_underground_len, 4

    .align 2
    .global smb_mus_underwater
    .type   smb_mus_underwater, %object
smb_mus_underwater:
    .hword   295,  295,    0
    .byte   0, 0x07, 12, 12,  0, 12
    .hword   331,  279,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   371,  263,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   394,  249,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   442,  263,    0
    .byte   0, 0x07, 12, 12,  0, 12
    .hword   468,  279,    0
    .byte   0, 0x03, 12, 12,  0, 12
    .hword   495,  295,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   495,  295,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   495,  295,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x03,  0,  0,  0,  6
    .hword   495,  331,  197
    .byte   0, 0x07,  6,  6, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x03,  0,  0,  0,  6
    .hword   495,  351,  197
    .byte   0, 0x07, 24, 36, 36, 24
    .hword   394,    0,    0
    .byte   0, 0x01, 12,  0,  0, 12
    .hword   662,  394,  132
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   626,  371,  124
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  247
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   662,  394,  132
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  165
    .byte   0, 0x07,  0,  0, 12,  6
    .hword   394,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   442,    0,  197
    .byte   0, 0x05,  6,  0, 12,  6
    .hword   495,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   525,    0,  262
    .byte   0, 0x05,  6,  0, 12,  6
    .hword   590,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   662,  394,  132
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   626,  371,  124
    .byte   0, 0x07, 24, 24, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   697,  442,  247
    .byte   0, 0x07, 12, 12, 12, 12
    .hword   662,  394,  132
    .byte   0, 0x07, 48, 48, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  165
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x07,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12,  6
    .hword   394,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   590,  351,  148
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  247
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   556,  331,  139
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  186
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  234
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   590,  351,  148
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  247
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  124
    .byte   0, 0x07,  0,  0, 12,  6
    .hword   394,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   442,    0,  197
    .byte   0, 0x05,  6,  0, 12,  6
    .hword   495,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   525,    0,  247
    .byte   0, 0x05,  6,  0, 12,  6
    .hword   556,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   590,  351,  148
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  247
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   394,  249,  124
    .byte   0, 0x07, 24, 24, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   697,  442,  247
    .byte   0, 0x07, 12, 12, 12, 12
    .hword   662,  394,  132
    .byte   0, 0x07, 48, 48, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,   99
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x07,  0,  0, 12, 12
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 12,  6
    .hword   394,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   787,  662,  132
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  331
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   787,  590,  124
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  295
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   787,  556,  117
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  278
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   787,    0,  139
    .byte   0, 0x07, 12,  0, 12, 12
    .hword   888,    0,  197
    .byte   0, 0x05,  6,  0, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword     0,    0,  331
    .byte   0, 0x04,  0,  0, 12,  6
    .hword   787,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   697,  590,  148
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  221
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  349
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   697,  556,  139
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  221
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  349
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   697,  525,  132
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  221
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  349
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   697,    0,  124
    .byte   0, 0x07, 12,  0, 12, 12
    .hword   787,    0,  197
    .byte   0, 0x05,  6,  0, 12,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword     0,    0,  349
    .byte   0, 0x04,  0,  0, 12,  6
    .hword   697,    0,    0
    .byte   0, 0x01,  6,  0,  0,  6
    .hword   662,  263,   66
    .byte   0, 0x07, 36, 36, 12, 12
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12, 12
    .hword     0,    0,  331
    .byte   0, 0x04,  0,  0, 12, 12
    .hword   442,  351,   99
    .byte   0, 0x07, 12, 12, 12, 12
    .hword   495,  394,  197
    .byte   0, 0x07, 12, 12, 12, 12
    .hword   697,  495,  197
    .byte   0, 0x07, 12, 12, 12, 12
    .hword   662,  495,  176
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   662,  495,  176
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   662,  495,  176
    .byte   0, 0x07, 18, 18, 18, 18
    .hword   495,  351,  124
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   525,  331,  132
    .byte   0, 0x07, 36, 36, 36, 36
    .size   smb_mus_underwater, 1308

    .align 2
    .global smb_mus_underwater_len
    .type   smb_mus_underwater_len, %object
smb_mus_underwater_len:
    .word   109
    .size   smb_mus_underwater_len, 4

    .align 2
    .global smb_mus_castle
    .type   smb_mus_castle, %object
smb_mus_castle:
    .hword   394,    0,  156
    .byte   0, 0x07,  4,  0, 64,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   417,  525,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   495,  626,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,  148
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   417,  525,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,  186
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   495,  626,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   394,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,  176
    .byte   0, 0x05,  4,  0, 64,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   417,  525,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   417,  525,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,  165
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   417,  525,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,  234
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   468,  590,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   442,  556,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   371,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   417,  525,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,  221
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   590,  697,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   626,  742,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   590,  697,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   556,  662,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,  165
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   590,  697,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   556,  662,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   525,  626,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   556,  662,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,  156
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   590,  697,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   626,  742,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   590,  697,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   556,  662,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,  165
    .byte   0, 0x05,  4,  0, 32,  4
    .hword   590,  697,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   556,  662,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   525,  626,    0
    .byte   0, 0x03,  4,  8,  0,  4
    .hword   468,    0,    0
    .byte   0, 0x01,  4,  0,  0,  4
    .hword   556,  662,    0
    .byte   0, 0x03,  4,  4,  0,  4
    .size   smb_mus_castle, 1152

    .align 2
    .global smb_mus_castle_len
    .type   smb_mus_castle_len, %object
smb_mus_castle_len:
    .word   96
    .size   smb_mus_castle_len, 4

    .align 2
    .global smb_mus_starman
    .type   smb_mus_starman, %object
smb_mus_starman:
    .hword   525,  351,  148
    .byte   1, 0x0F,  9,  9, 18,  9
    .hword   525,  351,    0
    .byte   3, 0x0B,  9,  9,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  3
    .hword   525,  351,  221
    .byte   2, 0x0F,  9,  9, 13,  9
    .hword     0,  295,    0
    .byte   3, 0x0B,  0,  5,  0,  4
    .hword     0,    0,  295
    .byte   0, 0x04,  0,  0, 13,  1
    .hword   525,  351,    0
    .byte   0, 0x03,  5,  9,  0,  1
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  3
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  1
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  4
    .hword     0,  351,    0
    .byte   0, 0x02,  0,  9,  0,  1
    .hword   525,    0,    0
    .byte   0, 0x01, 13,  0,  0,  2
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  1
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  5
    .hword     0,  295,    0
    .byte   0, 0x02,  0,  5,  0,  1
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  2
    .hword     0,    0,  221
    .byte   0, 0x04,  0,  0,  9,  1
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  1
    .hword   525,  351,    0
    .byte   0, 0x03,  9,  5,  0,  5
    .hword     0,  295,    0
    .byte   0, 0x02,  0,  5,  0,  2
    .hword     0,    0,  295
    .byte   0, 0x04,  0,  0,  9,  1
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  1
    .hword   525,    0,    0
    .byte   0, 0x01,  9,  0,  0,  1
    .hword     0,  351,    0
    .byte   0, 0x02,  0,  9,  0,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  2
    .hword     0,    0,  132
    .byte   0, 0x04,  0,  0, 18,  1
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  1
    .hword   495,    0,    0
    .byte   0, 0x01,  9,  0,  0,  1
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  9,  0,  7
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  1
    .hword   495,    0,    0
    .byte   0, 0x01,  9,  0,  0,  1
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  9,  0,  4
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  2
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 13,  1
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  1
    .hword   495,    0,    0
    .byte   0, 0x01,  9,  0,  0,  1
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  9,  0,  7
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  1
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  1
    .hword     0,  263,    0
    .byte   0, 0x02,  0,  5,  0,  1
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0, 13,  3
    .hword   495,    0,    0
    .byte   3, 0x09,  5,  0,  0,  1
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  9,  0,  2
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  2
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  5
    .hword   495,  331,    0
    .byte   0, 0x07, 13,  9,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  1
    .hword     0,  263,  197
    .byte   0, 0x06,  0,  5,  9,  2
    .hword     0,    0,    0
    .byte   2, 0x08,  0,  0,  0,  2
    .hword   495,    0,    0
    .byte   0, 0x01,  9,  0,  0,  1
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  5,  0,  4
    .hword     0,    0,  262
    .byte   0, 0x04,  0,  0,  9,  1
    .hword     0,  263,    0
    .byte   0, 0x02,  0,  5,  0,  1
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  2
    .hword   495,    0,    0
    .byte   0, 0x01,  9,  0,  0,  2
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  7,  0,  2
    .hword     0,    0,    0
    .byte   3, 0x08,  0,  0,  0,  1
    .hword     0,    0,  186
    .byte   0, 0x04,  0,  0,  4,  2
    .hword     0,    0,    0
    .byte   1, 0x08,  0,  0,  0,  2
    .size   smb_mus_starman, 720

    .align 2
    .global smb_mus_starman_len
    .type   smb_mus_starman_len, %object
smb_mus_starman_len:
    .word   60
    .size   smb_mus_starman_len, 4

    .align 2
    .global smb_sfx_flagpole
    .type   smb_sfx_flagpole, %object
smb_sfx_flagpole:
    .hword     0,  197,    0
    .byte   0, 0x07,  0,  6,  0,  6
    .hword   166,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   197,  331,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   263,  394,  132
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   331,  525,  165
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   394,  662,  197
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   525,  787,  331
    .byte   0, 0x07, 18, 18, 18, 18
    .hword   394,  662,  262
    .byte   0, 0x07, 18, 18,  9,  9
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  9
    .hword     0,  209,    0
    .byte   0, 0x07,  0,  6,  0,  6
    .hword   156,  263,    0
    .byte   0, 0x03,  6,  6,  0,  3
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  3
    .hword   209,  313,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   263,  417,  132
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   313,  525,  156
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   417,  626,  209
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   525,  831,  313
    .byte   0, 0x07, 18, 18, 18, 18
    .hword   417,  626,  262
    .byte   0, 0x07, 18, 18,  9,  9
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0,  9
    .hword     0,  235,    0
    .byte   0, 0x07,  0,  6,  0,  6
    .hword   176,  295,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   235,  351,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   295,  468,  148
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   351,  590,  176
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   468,  697,  234
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   590,  936,  349
    .byte   0, 0x07, 18, 18, 18, 18
    .hword   590,  936,  295
    .byte   0, 0x07, 18,  6,  6,  6
    .hword     0,  936,  295
    .byte   0, 0x06,  0,  6,  6,  6
    .hword     0,  936,  295
    .byte   0, 0x06,  0,  6,  6,  6
    .hword  1050,  662,  262
    .byte   0, 0x07, 27, 27, 27, 27
    .size   smb_sfx_flagpole, 360

    .align 2
    .global smb_sfx_flagpole_len
    .type   smb_sfx_flagpole_len, %object
smb_sfx_flagpole_len:
    .word   30
    .size   smb_sfx_flagpole_len, 4

    .align 2
    .global smb_sfx_world_clear
    .type   smb_sfx_world_clear, %object
smb_sfx_world_clear:
    .hword   525,  331,  132
    .byte   0, 0x07,  6,  6, 36,  6
    .hword   394,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   331,  197,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   525,  331,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   394,  263,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   331,  197,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   525,  331,  132
    .byte   0, 0x07, 18,  6,  6,  6
    .hword     0,  331,  132
    .byte   0, 0x06,  0,  3,  3,  3
    .hword     0,  331,  132
    .byte   0, 0x06,  0,  3,  3,  3
    .hword     0,  331,  132
    .byte   0, 0x06,  0,  6,  6,  6
    .hword     0,  331,  132
    .byte   0, 0x07,  0,  6,  6,  6
    .hword     0,  331,  132
    .byte   0, 0x06,  0,  6,  6,  6
    .hword     0,  331,  132
    .byte   0, 0x06,  0,  6,  6,  6
    .hword   556,  351,  139
    .byte   0, 0x07,  6,  6, 36,  6
    .hword   417,  279,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   351,  209,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   556,  351,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   417,  279,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   351,  209,    0
    .byte   0, 0x03,  6,  6,  0,  6
    .hword   556,  351,  139
    .byte   0, 0x07, 18,  6,  6,  6
    .hword     0,  351,  139
    .byte   0, 0x06,  0,  3,  3,  3
    .hword     0,  351,  139
    .byte   0, 0x06,  0,  3,  3,  3
    .hword     0,  351,  139
    .byte   0, 0x06,  0,  6,  6,  6
    .hword     0,  351,  139
    .byte   0, 0x07,  0,  6,  6,  6
    .hword     0,  351,  139
    .byte   0, 0x06,  0,  6,  6,  6
    .hword     0,  351,  139
    .byte   0, 0x06,  0,  6,  6,  6
    .hword   626,  394,  234
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   468,  313,  197
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   394,  235,  156
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   626,  394,  234
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   468,  313,  197
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   394,  235,  156
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   626,  394,  234
    .byte   0, 0x07, 18,  6,  6,  6
    .hword     0,  394,  234
    .byte   0, 0x06,  0,  3,  3,  3
    .hword     0,  394,  234
    .byte   0, 0x06,  0,  3,  3,  3
    .hword     0,  394,  234
    .byte   0, 0x06,  0,  6,  6,  6
    .hword   697,  442,  262
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   697,  442,  262
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   697,  442,  262
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   787,  495,  295
    .byte   0, 0x07, 48, 48, 48, 48
    .size   smb_sfx_world_clear, 480

    .align 2
    .global smb_sfx_world_clear_len
    .type   smb_sfx_world_clear_len, %object
smb_sfx_world_clear_len:
    .word   40
    .size   smb_sfx_world_clear_len, 4

    .align 2
    .global smb_sfx_death
    .type   smb_sfx_death, %object
smb_sfx_death:
    .hword     0,  468,    0
    .byte   0, 0x07,  0,  2,  0,  2
    .hword     0,  495,    0
    .byte   0, 0x02,  0,  2,  0,  2
    .hword     0,  525,    0
    .byte   0, 0x02,  0,  2,  0,  2
    .hword     0,    0,    0
    .byte   0, 0x02,  0,  0,  0, 18
    .hword   495,  394,  197
    .byte   0, 0x07,  6,  6, 18,  6
    .hword   697,  590,    0
    .byte   0, 0x03,  6, 12,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x01,  0,  0,  0,  6
    .hword   697,  590,  197
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   697,  590,  197
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   662,  525,  221
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   590,  495,  247
    .byte   0, 0x07,  8,  8,  8,  8
    .hword   525,  394,  262
    .byte   0, 0x07, 24,  6, 12,  6
    .hword     0,  331,    0
    .byte   0, 0x02,  0, 12,  0,  6
    .hword     0,    0,  197
    .byte   0, 0x04,  0,  0, 12,  6
    .hword     0,  331,    0
    .byte   0, 0x02,  0,  6,  0,  6
    .hword     0,  263,  132
    .byte   0, 0x07,  0, 24, 24, 24
    .size   smb_sfx_death, 192

    .align 2
    .global smb_sfx_death_len
    .type   smb_sfx_death_len, %object
smb_sfx_death_len:
    .word   16
    .size   smb_sfx_death_len, 4

    .align 2
    .global smb_sfx_gameover
    .type   smb_sfx_gameover, %object
smb_sfx_gameover:
    .hword   525,  331,  197
    .byte   0, 0x07,  6,  6,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x07,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   394,  263,  165
    .byte   0, 0x07,  6,  6,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x07,  0,  0,  0,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   331,  197,  132
    .byte   0, 0x07, 12, 12, 12, 12
    .hword   442,  351,  176
    .byte   0, 0x07,  8, 24, 24,  8
    .hword   495,    0,    0
    .byte   0, 0x01,  8,  0,  0,  8
    .hword   442,    0,    0
    .byte   0, 0x01,  8,  0,  0,  8
    .hword   417,  351,  139
    .byte   0, 0x07, 12, 36, 36, 12
    .hword   468,    0,    0
    .byte   0, 0x01, 12,  0,  0, 12
    .hword   417,    0,    0
    .byte   0, 0x01, 12,  0,  0, 12
    .hword   394,  331,  132
    .byte   0, 0x07, 36,  6, 36,  6
    .hword     0,  295,    0
    .byte   0, 0x02,  0,  6,  0,  6
    .hword     0,  331,    0
    .byte   0, 0x02,  0, 24,  0, 24
    .size   smb_sfx_gameover, 192

    .align 2
    .global smb_sfx_gameover_len
    .type   smb_sfx_gameover_len, %object
smb_sfx_gameover_len:
    .word   16
    .size   smb_sfx_gameover_len, 4

    .align 2
    .global smb_mus_ending
    .type   smb_mus_ending, %object
smb_mus_ending:
    .hword     0,  394,  124
    .byte   0, 0x07,  0,  8, 24,  8
    .hword     0,  371,    0
    .byte   0, 0x02,  0,  8,  0,  8
    .hword     0,  394,    0
    .byte   0, 0x02,  0,  8,  0,  8
    .hword   197,  331,  132
    .byte   0, 0x07, 48, 48, 24, 24
    .hword     0,    0,    0
    .byte   0, 0x04,  0,  0,  0, 24
    .hword   221,  351,  148
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   235,  371,  156
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   249,  394,  165
    .byte   0, 0x07, 48, 48, 24, 24
    .hword     0,    0,  132
    .byte   0, 0x04,  0,  0, 24, 24
    .hword   331,  525,  221
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   394,  662,  197
    .byte   0, 0x07, 24, 18, 24, 18
    .hword     0,  662,    0
    .byte   0, 0x02,  0,  6,  0,  6
    .hword   351,  590,  176
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   394,  662,  165
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   442,  697,  148
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   295,  495,  176
    .byte   0, 0x07, 24, 24, 24, 24
    .hword   351,  590,  197
    .byte   0, 0x07, 24, 48, 24, 24
    .hword     0,    0,   99
    .byte   0, 0x05,  0,  0, 24, 24
    .hword   331,  525,  132
    .byte   0, 0x07, 24, 24, 24, 24
    .size   smb_mus_ending, 228

    .align 2
    .global smb_mus_ending_len
    .type   smb_mus_ending_len, %object
smb_mus_ending_len:
    .word   19
    .size   smb_mus_ending_len, 4

    .align 2
    .global smb_sfx_hurry_up
    .type   smb_sfx_hurry_up, %object
smb_sfx_hurry_up:
    .hword   331,  166,  247
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   590,  417,  495
    .byte   0, 0x07,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   590,  417,  495
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   590,  417,  495
    .byte   0, 0x07,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   351,  176,  262
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   626,  442,  525
    .byte   0, 0x07,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   626,  442,  525
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   626,  442,  525
    .byte   0, 0x07,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   371,  186,  278
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   662,  468,  559
    .byte   0, 0x07,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   662,  468,  559
    .byte   0, 0x07,  6,  6,  6,  6
    .hword   662,  468,  559
    .byte   0, 0x07,  6, 12,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x05,  0,  0,  0,  6
    .hword   697,  495,  197
    .byte   0, 0x07,  6,  6,  6,  6
    .hword     0,    0,    0
    .byte   0, 0x07,  0,  0,  0,  6
    .hword   697,  495,  197
    .byte   0, 0x07, 48, 48, 48, 48
    .size   smb_sfx_hurry_up, 252

    .align 2
    .global smb_sfx_hurry_up_len
    .type   smb_sfx_hurry_up_len, %object
smb_sfx_hurry_up_len:
    .word   21
    .size   smb_sfx_hurry_up_len, 4

    .align 2
    .global s_sfx_coin
    .type   s_sfx_coin, %object
s_sfx_coin:
    .hword   988
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  1319
    .byte   18, SYNTH_SQUARE, 95, 0
    .size   s_sfx_coin, 12

    .align 2
    .global s_sfx_jump
    .type   s_sfx_jump, %object
s_sfx_jump:
    .hword   260
    .byte    2, SYNTH_SQUARE, 85, 0
    .hword   330
    .byte    2, SYNTH_SQUARE, 85, 0
    .hword   420
    .byte    2, SYNTH_SQUARE, 85, 0
    .hword   520
    .byte    3, SYNTH_SQUARE, 80, 0
    .size   s_sfx_jump, 24

    .align 2
    .global s_sfx_sprout
    .type   s_sfx_sprout, %object
s_sfx_sprout:
    .hword   330
    .byte    3, SYNTH_SQUARE, 80, 0
    .hword   392
    .byte    3, SYNTH_SQUARE, 80, 0
    .hword   494
    .byte    3, SYNTH_SQUARE, 80, 0
    .hword   587
    .byte    3, SYNTH_SQUARE, 80, 0
    .hword   659
    .byte    4, SYNTH_SQUARE, 80, 0
    .hword   784
    .byte    5, SYNTH_SQUARE, 80, 0
    .size   s_sfx_sprout, 36

    .align 2
    .global s_sfx_power
    .type   s_sfx_power, %object
s_sfx_power:
    .hword   523
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   659
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   784
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword  1047
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   587
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   740
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   880
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword  1175
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  1047
    .byte    6, SYNTH_SQUARE, 95, 0
    .size   s_sfx_power, 54

    .align 2
    .global s_sfx_1up
    .type   s_sfx_1up, %object
s_sfx_1up:
    .hword  1319
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  1568
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  2637
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  2093
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  2349
    .byte    4, SYNTH_SQUARE, 95, 0
    .hword  3136
    .byte    8, SYNTH_SQUARE, 95, 0
    .size   s_sfx_1up, 36

    .align 2
    .global s_sfx_pipe
    .type   s_sfx_pipe, %object
s_sfx_pipe:
    .hword   440
    .byte    3, SYNTH_TRIANGLE, 95, 0
    .hword   330
    .byte    3, SYNTH_TRIANGLE, 95, 0
    .hword   220
    .byte    4, SYNTH_TRIANGLE, 95, 0
    .hword   440
    .byte    3, SYNTH_TRIANGLE, 95, 0
    .hword   330
    .byte    3, SYNTH_TRIANGLE, 95, 0
    .hword   180
    .byte    5, SYNTH_TRIANGLE, 95, 0
    .size   s_sfx_pipe, 36

    .align 2
    .global s_sfx_stomp
    .type   s_sfx_stomp, %object
s_sfx_stomp:
    .hword   180
    .byte    1, SYNTH_SQUARE, 95, 0
    .hword   340
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   210
    .byte    2, SYNTH_SQUARE, 85, 0
    .size   s_sfx_stomp, 18

    .align 2
    .global s_sfx_kick
    .type   s_sfx_kick, %object
s_sfx_kick:
    .hword   320
    .byte    2, SYNTH_SQUARE, 95, 0
    .hword   540
    .byte    3, SYNTH_SQUARE, 90, 0
    .size   s_sfx_kick, 12

    .align 2
    .global s_sfx_fire
    .type   s_sfx_fire, %object
s_sfx_fire:
    .hword   780
    .byte    2, SYNTH_SQUARE, 80, 0
    .hword   540
    .byte    2, SYNTH_SQUARE, 75, 0
    .size   s_sfx_fire, 12

    .align 2
    .global s_sfx_brick
    .type   s_sfx_brick, %object
s_sfx_brick:
    .hword   220
    .byte    2, SYNTH_NOISE, 90, 0
    .hword   140
    .byte    3, SYNTH_NOISE, 85, 0
    .size   s_sfx_brick, 12

    .align 2
    .global s_sfx_bump
    .type   s_sfx_bump, %object
s_sfx_bump:
    .hword   160
    .byte    2, SYNTH_TRIANGLE, 75, 0
    .hword   120
    .byte    2, SYNTH_TRIANGLE, 65, 0
    .size   s_sfx_bump, 12

    .align 2
    .global s_sfx_bflame
    .type   s_sfx_bflame, %object
s_sfx_bflame:
    .hword   180
    .byte    4, SYNTH_NOISE, 85, 0
    .hword   120
    .byte    8, SYNTH_NOISE, 75, 0
    .size   s_sfx_bflame, 12

    .align 2
    .global s_sfx_bfall
    .type   s_sfx_bfall, %object
s_sfx_bfall:
    .hword   330
    .byte    4, SYNTH_TRIANGLE, 95, 0
    .hword   260
    .byte    4, SYNTH_TRIANGLE, 95, 0
    .hword   196
    .byte    5, SYNTH_TRIANGLE, 95, 0
    .hword   130
    .byte    8, SYNTH_TRIANGLE, 95, 0
    .size   s_sfx_bfall, 24

    .align 2
    .global s_sfx_pause
    .type   s_sfx_pause, %object
s_sfx_pause:
    .hword  1319
    .byte    3, SYNTH_SQUARE, 85, 0
    .hword  1047
    .byte    3, SYNTH_SQUARE, 85, 0
    .hword  1319
    .byte    3, SYNTH_SQUARE, 85, 0
    .hword  1568
    .byte    6, SYNTH_SQUARE, 85, 0
    .size   s_sfx_pause, 24

    .align 2
    .global nes_sfx_table
    .type   nes_sfx_table, %object
nes_sfx_table:
    .word   0
    .byte   0, 0, 0, 0                      /* 0: none */
    .word   s_sfx_coin
    .byte   2, 1, 0, 0                      /* 1: SFX_COIN */
    .word   s_sfx_jump
    .byte   4, 0, 0, 0                      /* 2: SFX_JUMP */
    .word   s_sfx_sprout
    .byte   6, 1, 0, 0                      /* 3: SFX_SPROUT */
    .word   s_sfx_power
    .byte   9, 1, 0, 0                      /* 4: SFX_POWERUP */
    .word   s_sfx_1up
    .byte   6, 1, 0, 0                      /* 5: SFX_1UP */
    .word   s_sfx_pipe
    .byte   6, 2, 0, 0                      /* 6: SFX_PIPE_SHRINK */
    .word   s_sfx_stomp
    .byte   3, 2, 0, 0                      /* 7: SFX_STOMP */
    .word   s_sfx_kick
    .byte   2, 2, 0, 0                      /* 8: SFX_KICK */
    .word   s_sfx_fire
    .byte   2, 0, 0, 0                      /* 9: SFX_FIREBALL */
    .word   s_sfx_brick
    .byte   2, 2, 0, 0                      /* 10: SFX_BRICK */
    .word   s_sfx_bfall
    .byte   4, 2, 0, 0                      /* 11: SFX_BOWSER_FALL */
    .word   s_sfx_bflame
    .byte   2, 2, 0, 0                      /* 12: SFX_BOWSER_FLAME */
    .word   s_sfx_bump
    .byte   2, 2, 0, 0                      /* 13: SFX_BUMP */
    .word   s_sfx_pause
    .byte   4, 1, 0, 0                      /* 14: SFX_PAUSE */
    .size   nes_sfx_table, 120

    .align 2
    .global nes_noise_freq_f32
    .type   nes_noise_freq_f32, %object
nes_noise_freq_f32:
    .float  0.0, 1400.0, 11000.0, 11000.0
    .size   nes_noise_freq_f32, 16

    .align 2
    .global nes_noise_gt
    .type   nes_noise_gt, %object
nes_noise_gt:
    .word   0, 35, 52, 22
    .size   nes_noise_gt, 16

    .align 2
    .global nes_noise_vol
    .type   nes_noise_vol, %object
nes_noise_vol:
    .word   0, 64, 56, 46
    .size   nes_noise_vol, 16

    .align 2
    .global nes_flt_130
    .type   nes_flt_130, %object
nes_flt_130:
    .float  130.0
    .size   nes_flt_130, 4

    .align 2
    .global nes_flt_587_33
    .type   nes_flt_587_33, %object
nes_flt_587_33:
    .float  587.33
    .size   nes_flt_587_33, 4

    .align 2
    .global nes_flt_1318_5
    .type   nes_flt_1318_5, %object
nes_flt_1318_5:
    .float  1318.5
    .size   nes_flt_1318_5, 4

    .align 2
    .global nes_flt_180
    .type   nes_flt_180, %object
nes_flt_180:
    .float  180.0
    .size   nes_flt_180, 4

