@ nes_smb.inc - Shared GNU Assembler Constants & Struct Offsets for Native SMB1
@ Pure GNU .equ definitions only (zero C syntax).

@ --- Screen, Timing & Dimension Constants ---
.equ NES_SCREEN_W,          256
.equ NES_SCREEN_H,          240
.equ NES_TILE_COLS,         32
.equ NES_TILE_ROWS,         30
.equ NES_NAMETABLE_SIZE,    960
.equ NES_PAL_FRAME_US,      20000
.equ NES_PAL_TICK_MS,       20
.equ NES_LEVEL_ROWS,        13
.equ NES_LEVEL_MAX_COLS,    512
.equ NES_MAX_ENEMIES,       64
.equ NES_NUM_STAGES,        32
.equ INPUT_PLAYERS,         4

@ --- OAM Sprite Attribute Flags ---
.equ NES_OAM_PAL_MASK,      0x03
.equ NES_OAM_BEHIND_BG,     0x20
.equ NES_OAM_FLIP_H,        0x40
.equ NES_OAM_FLIP_V,        0x80

@ --- framebuffer_t (core/src/drivers/fb.h) ---
.equ FB_WIDTH,              0
.equ FB_HEIGHT,             4
.equ FB_PITCH,              8
.equ FB_IS_RGB,             12
.equ FB_BASE,               16
.equ FB_SIZE,               20
.equ FB_MEM,                24
.equ FB_BUFFERS,            28
.equ FB_SHOWN,              32
.equ FB_VSYNC,              36
.equ FB_DEPTH,              40
.equ FB_BUS,                44
.equ FB_SIZEOF,             48

@ --- nes_oam_entry_t (core/src/kernel/nes_ppu.h) ---
.equ OAM_Y,                 0
.equ OAM_TILE,              1
.equ OAM_ATTR,              2
.equ OAM_X,                 3
.equ OAM_SIZEOF,            4

@ --- nes_ppu_t (core/src/kernel/nes_ppu.h) ---
.equ PPU_NAMETABLE,         0
.equ PPU_ATTR,              1920
.equ PPU_PAL_BG,            2048
.equ PPU_PAL_SP,            2064
.equ PPU_SCROLL_X,          2080
.equ PPU_SPLIT_Y,           2082
.equ PPU_OAM,               2084
.equ PPU_SIZEOF,            2340

@ --- nes_player_phys_t (core/src/kernel/nes_ppu.h) ---
.equ PHYS_POS_Y,            0
.equ PHYS_VEL_Y,            4
.equ PHYS_GRAV_HOLD,        8
.equ PHYS_GRAV_FALL,        12
.equ PHYS_JUMP_LATCH,       16
.equ PHYS_SIZEOF,           20

@ --- nes_level_t (core/src/kernel/nes_level.h) ---
.equ LVL_GRID,              0
.equ LVL_META,              6656
.equ LVL_MULTI_COIN_LEFT,   13312
.equ LVL_WIDTH_COLS,        13824
.equ LVL_AREA_TYPE,         13828
.equ LVL_BG_COLOR,          13829
.equ LVL_FG_SCENERY,        13830
.equ LVL_ENTRANCE_MODE,     13831
.equ LVL_AREA_STYLE,        13832
.equ LVL_TIMER_SETTING,     13833
.equ LVL_START_ROW,         13836
.equ LVL_AXE_COL,           13840
.equ LVL_FLAG_COL,          13844
.equ LVL_WARP_COL,          13848
.equ LVL_SCROLL_STOP_COLS,  13852
.equ LVL_NUM_SCROLL_STOPS,  13868
.equ LVL_CANNON_COL,        13872
.equ LVL_CANNON_ROW,        13904
.equ LVL_NUM_CANNONS,       13920
.equ LVL_PIPE_COL,          13924
.equ LVL_PIPE_ROW,          13956
.equ LVL_NUM_PIPES,         13972
.equ LVL_FRENZY_COLS,       13976
.equ LVL_FRENZY_TYPES,      14000
.equ LVL_NUM_FRENZY,        14012
.equ LVL_LOOP_COLS,         14016
.equ LVL_NUM_LOOPS,         14040
.equ LVL_SIZEOF,            14044

@ --- nes_entity_t (core/src/kernel/nes_entities.h) ---
.equ ENT_TYPE,              0
.equ ENT_SUBTYPE,           1
.equ ENT_ACTIVE,            2
.equ ENT_SPAWNED,           3
.equ ENT_SQUISHED,          4
.equ ENT_EMERGE,            5
.equ ENT_FLIPPED,           6
.equ ENT_HP,                7
.equ ENT_TIMER,             8
.equ ENT_HOME_X,            10
.equ ENT_HOME_Y,            12
.equ ENT_POS_X,             16
.equ ENT_POS_Y,             20
.equ ENT_VEL_X,             24
.equ ENT_VEL_Y,             28
.equ ENT_SIZEOF,            32

@ --- nes_entity_type_t (core/src/kernel/nes_entities.h) ---
.equ ENT_NONE,              0
.equ ENT_GOOMBA,            1
.equ ENT_KOOPA,             2
.equ ENT_KOOPA_RED,         3
.equ ENT_PARATROOPA,        4
.equ ENT_BUZZY,             5
.equ ENT_SHELL,             6
.equ ENT_PIRANHA,           7
.equ ENT_CHEEP,             8
.equ ENT_BLOOPER,           9
.equ ENT_HAMMER_BRO,        10
.equ ENT_LAKITU,            11
.equ ENT_SPINY,             12
.equ ENT_SPINY_EGG,         13
.equ ENT_BULLET,            14
.equ ENT_PODOBOO,           15
.equ ENT_PLATFORM,          16
.equ ENT_SPRING,            17
.equ ENT_FIREBAR,           18
.equ ENT_BOWSER,            19
.equ ENT_TOAD_PEACH,        20
.equ ENT_STAR,              21
.equ ENT_MUSHROOM,          22
.equ ENT_1UP,               23
.equ ENT_FIREFLOWER,        24
.equ ENT_VINE,              25
.equ ENT_FIREBALL,          26
.equ ENT_HAMMER,            27
.equ ENT_BOWSER_FIRE,       28
.equ ENT_COIN_POP,          29
.equ ENT_BRICK_DEBRIS,      30
.equ ENT_SCORE_POPUP,       31

@ --- nes_entity_mgr_t (core/src/kernel/nes_entities.h) ---
.equ EMGR_LIST,             0
.equ EMGR_STOMP_CHAIN,      2048
.equ EMGR_CANNON_TIMER,     2050
.equ EMGR_HARD_MODE,        2052
.equ EMGR_BOWSER_WORLD,     2053
.equ EMGR_ACTIVE_FRENZY,    2054
.equ EMGR_FRENZY_TIMER,     2056
.equ EMGR_JUMP_HELD,        2058
.equ EMGR_SIZEOF,           2060

@ --- smb_step_t (core/src/kernel/nes_smb_music.h) ---
.equ SMB_STEP_P2_HZ,        0
.equ SMB_STEP_P1_HZ,        2
.equ SMB_STEP_TRI_HZ,       4
.equ SMB_STEP_NOISE,        6
.equ SMB_STEP_TRIG,         7
.equ SMB_STEP_P2_LEN,       8
.equ SMB_STEP_P1_LEN,       9
.equ SMB_STEP_TRI_LEN,      10
.equ SMB_STEP_FRAMES,       11
.equ SMB_STEP_SIZEOF,       12

@ --- sfx_step_t & sfx_slot_t (core/src/kernel/nes_ppu.c) ---
.equ SFX_STEP_HZ,           0
.equ SFX_STEP_FRAMES,       2
.equ SFX_STEP_WAVE,         3
.equ SFX_STEP_VOL,          4
.equ SFX_STEP_SIZEOF,       6

.equ SFX_SLOT_SEQ,          0
.equ SFX_SLOT_LEN,          4
.equ SFX_SLOT_IDX,          5
.equ SFX_SLOT_TIMER,        6
.equ SFX_SLOT_CH,           7
.equ SFX_SLOT_SIZEOF,       8

@ --- smb_player_save_t (core/src/kernel/nes_ppu.c) ---
.equ PSAVE_STAGE_IDX,       0
.equ PSAVE_LIVES,           4
.equ PSAVE_IS_BIG,          8
.equ PSAVE_CHECKPOINT,      12
.equ PSAVE_SCORE,           16
.equ PSAVE_COINS,           20
.equ PSAVE_SIZEOF,          24

@ --- nes_ppu_demo Context (nes_ppu.c:855-963 + loop locals, 4-aligned, SIZEOF 8-aligned) ---
.equ CTX_STAGE_IDX,         0
.equ CTX_LAST_STREAMED_COL, 4
.equ CTX_TIMER_SEC,         8
.equ CTX_CUR_ATYPE,         12
.equ CTX_MUSIC_STEP,        16
.equ CTX_MUSIC_TIMER,       20
.equ CTX_SFX,               24      @ sfx_slot_t sfx[3] (24 bytes)
.equ CTX_IN_SUBAREA,        48
.equ CTX_RETURN_COL,        52
.equ CTX_FLAG_ANIM,         56
.equ CTX_FLAG_Y,            60
.equ CTX_GROW_TIMER,        64
.equ CTX_DEATH_TIMER,       68
.equ CTX_DEATH_IS_PIT,      72
.equ CTX_DEATH_FREEZE_FRAME, 76
.equ CTX_WALK_PHASE,        80
.equ CTX_PRE_TIMER,         84
.equ CTX_PRE_MODE,          88
.equ CTX_TIME_UP_FLAG,      92
.equ CTX_HURRY_PLAYED,      96
.equ CTX_HURRY_TIMER,       100
.equ CTX_HURRY_STEP,        104
.equ CTX_BUMP_COL,          108
.equ CTX_BUMP_ROW,          112
.equ CTX_BUMP_TIMER,        116
.equ CTX_BUMP_IS_USED,      120
.equ CTX_BUMP_MT,           124     @ uint8_t padded to 4 bytes
.equ CTX_COIN_BLOCK_TIMER,  128
.equ CTX_ACTIVE_COIN_COL,   132
.equ CTX_ACTIVE_COIN_ROW,   136
.equ CTX_STAGE_COINS,       140
.equ CTX_HIDDEN_1UP_OK,     144
.equ CTX_RUN_HOLD_TIMER,    148
.equ CTX_PIPE_ANIM_TIMER,   152
.equ CTX_PIPE_ANIM_SIDEWAYS, 156
.equ CTX_PIPE_ANIM_COL,     160
.equ CTX_BRIDGE_STEP,       164
.equ CTX_CHECKPOINT_REACHED, 168
.equ CTX_CLIMBING_VINE,     172
.equ CTX_WARP_TEXT_DRAWN,   176
.equ CTX_FIRE_THROW_TIMER,  180
.equ CTX_CASTLE_LOOP_OK,    184
.equ CTX_CASTLE_LOOP_CHECKS, 188
.equ CTX_LAST_LOOP_PAGE,    192
.equ CTX_P_SAVE,            196     @ smb_player_save_t p_save[2] (48 bytes)
.equ CTX_NUM_PLAYERS,       244
.equ CTX_CUR_PLAYER,        248
.equ CTX_POS_X,             252
.equ CTX_VEL_X,             256
.equ CTX_MARIO_Y,           260     @ nes_player_phys_t mario_y (20 bytes)
.equ CTX_ON_GROUND,         280
.equ CTX_FACING_LEFT,       284
.equ CTX_FRAME,             288
.equ CTX_SCORE,             292
.equ CTX_TOP_SCORE,         296
.equ CTX_COINS,             300
.equ CTX_LIVES,             304
.equ CTX_IS_BIG,            308
.equ CTX_INVULN,            312
.equ CTX_STAR_TIMER,        316
.equ CTX_PAUSE_DEBOUNCE,    320
.equ CTX_INTERVAL_TIMER,    324
.equ CTX_GAME_TIMER_TICKS,  328
.equ CTX_DEMO_TIMER,        332
.equ CTX_DEMO_MODE,         336
.equ CTX_DEMO_IDX,          340
.equ CTX_DEMO_STEP_FRAMES,  344
.equ CTX_PRIMARY_HARD_MODE, 348
.equ CTX_SECONDARY_HARD_MODE, 352
.equ CTX_WORLD_SEL,         356
.equ CTX_MENU_SEL,          360
.equ CTX_PAUSED,            364
.equ CTX_GAME_STATE,        368
.equ CTX_FLAG_FIREWORKS,    372
.equ CTX_FW_TIMER,          376
.equ CTX_FW_DELAY,          380
.equ CTX_FW_IDX,            384
.equ CTX_CASTLE_TIMER,      388
.equ CTX_MAX_SCROLL_X,      392
.equ CTX_CAM_X,             396
.equ CTX_TITLE_ARMED,       400
.equ CTX_PREV_BTN,          404
.equ CTX_REMOTE_DIR,        408
.equ CTX_REMOTE_HOLD,       412
.equ CTX_PAD_OUT,           416     @ uint32_t pad_out[4] (16 bytes)
.equ CTX_QUIT,              432
.equ CTX_LOCAL_PLAYER,      436
.equ CTX_FB,                440
.equ CTX_T0,                444
.equ CTX_DIR,               448
.equ CTX_JUMP_HELD,         452
.equ CTX_JUMP_EDGE,         456
.equ CTX_UP_HELD,           460
.equ CTX_DOWN_HELD,         464
.equ CTX_RUN_HELD,          468
.equ CTX_FIRE_EDGE,         472
.equ CTX_SELECT_PRESSED,    476
.equ CTX_START_PRESSED,     480
.equ CTX_NEXT_STAGE,        484
.equ CTX_SIZEOF,            488     @ 8-aligned (61 * 8)

@ --- SYNTH_* Constants (core/src/audio/synth.h) ---
.equ SYNTH_VOICES,          8
.equ SYNTH_VOICE_BYTES,     32
.equ SYNTH_REG_BYTES,       256
.equ SYNTH_FREQ_LO,         0
.equ SYNTH_FREQ_HI,         1
.equ SYNTH_WAVEFORM,        2
.equ SYNTH_DUTY,            3
.equ SYNTH_VOLUME,          4
.equ SYNTH_ATTACK,          5
.equ SYNTH_DECAY,           6
.equ SYNTH_SUSTAIN,         7
.equ SYNTH_RELEASE,         8
.equ SYNTH_CONTROL,         9
.equ SYNTH_FREQ_FRAC,       10
.equ SYNTH_CUTOFF,          11
.equ SYNTH_RESONANCE,       12
.equ SYNTH_FILTER,          13
.equ SYNTH_FENV,            14
.equ SYNTH_FDECAY,          15
.equ SYNTH_PAN,             16
.equ SYNTH_MOD1,            17
.equ SYNTH_MOD2,            18
.equ SYNTH_MODDECAY,        19
.equ SYNTH_NOISEMIX,        20
.equ SYNTH_DRIVE,           21
.equ SYNTH_REVERB,          22
.equ SYNTH_ECHO,            23
.equ SYNTH_LFO_RATE,        24
.equ SYNTH_LFO_CUT,         25
.equ SYNTH_LFO_PWM,         26
.equ SYNTH_FMFB,            27
.equ SYNTH_FLAGS,           28
.equ SYNTH_CRUSH,           29
.equ SYNTH_TREMOLO,         30
.equ SYNTH_CHORUS,          31
.equ SYNTH_GATE,            0x01
.equ SYNTH_RAW,             0x02
.equ SYNTH_FLAG_RAW,        0x01
.equ SYNTH_FLAG_COLOR,      0x06
.equ SYNTH_FLAG_CURVE,      0x38
.equ SYNTH_FLAG_REVERSE,    0x40
.equ SYNTH_FLAG_6581,       0x80
.equ SYNTH_SQUARE,          0
.equ SYNTH_TRIANGLE,        1
.equ SYNTH_SAW,             2
.equ SYNTH_NOISE,           3
.equ SYNTH_SINE,            4
.equ SYNTH_METAL,           5
.equ SYNTH_FM,              6
.equ SYNTH_PLUCK,           7
.equ SYNTH_SUPERSAW,        8
.equ SYNTH_ORGAN,           9
.equ SYNTH_SAMPLE,          10
.equ SYNTH_PINK,            11
.equ SYNTH_BROWN,           12
.equ SYNTH_CRACKLE,         13
.equ SYNTH_SID,             14
.equ SYNTH_WAVES,           15

@ --- HID_* Constants (core/src/usb/hid.h) ---
.equ HID_LEFT,              0x0001
.equ HID_RIGHT,             0x0002
.equ HID_UP,                0x0004
.equ HID_DOWN,              0x0008
.equ HID_A,                 0x0010
.equ HID_B,                 0x0020
.equ HID_START,             0x0040
.equ HID_SELECT,            0x0080
.equ HID_X,                 0x0100
.equ HID_Y,                 0x0200
.equ HID_L1,                0x0400
.equ HID_R1,                0x0800
.equ HID_L2,                0x1000
.equ HID_R2,                0x2000
.equ HID_L3,                0x4000
.equ HID_R3,                0x8000
.equ HID_PLAYERS,           4
.equ HID_QUIT_KEY,          1
.equ HID_QUIT_PS,           2
.equ HID_QUIT_MONITOR,      4
.equ HID_QUIT_ESC,          8

@ --- MT_SMB_* Metatile IDs (core/src/kernel/nes_level.h) ---
.equ MT_SMB_EMPTY,          0x00
.equ MT_SMB_BLACK,          0x01
.equ MT_SMB_BUSH_L,         0x02
.equ MT_SMB_BUSH_M,         0x03
.equ MT_SMB_BUSH_R,         0x04
.equ MT_SMB_HILL_L,         0x05
.equ MT_SMB_HILL_FILL_L,    0x06
.equ MT_SMB_HILL_TOP,       0x07
.equ MT_SMB_HILL_R,         0x08
.equ MT_SMB_HILL_FILL_R,    0x09
.equ MT_SMB_HILL_SOLID,     0x0A
.equ MT_SMB_BRIDGE_ROPE,    0x0B
.equ MT_SMB_TREE_L,         0x0D
.equ MT_SMB_TREE_TOP,       0x0E
.equ MT_SMB_TREE_M,         0x0F
.equ MT_SMB_PIPE_TOP_L,     0x10
.equ MT_SMB_PIPE_TOP_R,     0x11
.equ MT_SMB_PIPE_SHAFT_L,   0x14
.equ MT_SMB_PIPE_SHAFT_R,   0x15
.equ MT_SMB_MUSH_L,         0x16
.equ MT_SMB_MUSH_M,         0x17
.equ MT_SMB_MUSH_R,         0x18
.equ MT_SMB_CANNON_TOP,     0x19
.equ MT_SMB_CANNON_MID,     0x1A
.equ MT_SMB_CANNON_BASE,    0x1B
.equ MT_SMB_SIDE_PIPE_L,    0x1C
.equ MT_SMB_SIDE_PIPE_R,    0x1D
.equ MT_SMB_LPIPE_TOP_L,    0x1E
.equ MT_SMB_LPIPE_TOP_R,    0x1F
.equ MT_SMB_LPIPE_BOT_L,    0x20
.equ MT_SMB_LPIPE_BOT_R,    0x21
.equ MT_SMB_FLAGPOLE_TOP,   0x24
.equ MT_SMB_FLAGPOLE_SHAFT, 0x25
.equ MT_SMB_ROPE,           0x40
.equ MT_SMB_BALANCE_ROPE,   0x41
.equ MT_SMB_CASTLE_TOP,     0x45
.equ MT_SMB_CASTLE_WIN_L,   0x46
.equ MT_SMB_CASTLE_BRICK,   0x47
.equ MT_SMB_CASTLE_WIN_R,   0x48
.equ MT_SMB_CASTLE_DOOR_T,  0x4A
.equ MT_SMB_CASTLE_DOOR_B,  0x4B
.equ MT_SMB_CORAL,          0x4D
.equ MT_SMB_TREE_TRUNK,     0x4E
.equ MT_SMB_BARK_TOP,       0x4F
.equ MT_SMB_BARK,           0x50
.equ MT_SMB_BRICK,          0x51
.equ MT_SMB_UG_BRICK,       0x52
.equ MT_SMB_GROUND,         0x54
.equ MT_SMB_SOLID_BLOCK,    0x61
.equ MT_SMB_BRIDGE,         0x62
.equ MT_SMB_CHAIN,          0x63
.equ MT_SMB_SPRING_T,       0x64
.equ MT_SMB_SPRING_B,       0x65
.equ MT_SMB_UG_FLOOR,       0x69
.equ MT_SMB_CLOUD_TL,       0x80
.equ MT_SMB_CLOUD_TM,       0x81
.equ MT_SMB_CLOUD_TR,       0x82
.equ MT_SMB_CLOUD_BL,       0x83
.equ MT_SMB_CLOUD_BM,       0x84
.equ MT_SMB_CLOUD_BR,       0x85
.equ MT_SMB_WATER_TOP,      0x86
.equ MT_SMB_WATER_BODY,     0x87
.equ MT_SMB_CLOUD_BLOCK,    0x88
.equ MT_SMB_QBLOCK,         0xC0
.equ MT_SMB_COIN,           0xC2
.equ MT_SMB_UW_COIN,        0xC3
.equ MT_SMB_USED_BLOCK,     0xC4
.equ MT_SMB_AXE,            0xC5

@ --- nes_meta_tag_t (core/src/kernel/nes_level.h) ---
.equ META_NONE,             0
.equ META_QBLOCK_COIN,      1
.equ META_QBLOCK_MUSH,      2
.equ META_HIDDEN_COIN,      3
.equ META_HIDDEN_1UP,       4
.equ META_BRICK,            5
.equ META_BRICK_MUSH,       6
.equ META_BRICK_STAR,       7
.equ META_BRICK_10COIN,     8
.equ META_BRICK_1UP,        9
.equ META_BRICK_VINE,       10
.equ META_COIN,             11
.equ META_FLAGPOLE,         12
.equ META_AXE,              13
.equ META_PIPE_ENTER,       14
.equ META_BRIDGE,           15
.equ META_SPRING,           16

@ --- nes_area_type_t (core/src/kernel/nes_level.h) ---
.equ AREA_UNDERWATER,       0
.equ AREA_OVERWORLD,        1
.equ AREA_UNDERGROUND,      2
.equ AREA_CASTLE,           3

@ --- SFX_* (core/src/kernel/nes_ppu.c) ---
.equ SFX_COIN,              1
.equ SFX_JUMP,              2
.equ SFX_SPROUT,            3
.equ SFX_POWERUP,           4
.equ SFX_1UP,               5
.equ SFX_PIPE_SHRINK,       6
.equ SFX_STOMP,             7
.equ SFX_KICK,              8
.equ SFX_FIREBALL,          9
.equ SFX_BRICK,             10
.equ SFX_BOWSER_FALL,       11
.equ SFX_BOWSER_FLAME,      12
.equ SFX_BUMP,              13
.equ SFX_PAUSE,             14

@ --- NES_SFX_* (core/src/kernel/nes_entities.h) ---
.equ NES_SFX_NONE,          0
.equ NES_SFX_STOMP,         1
.equ NES_SFX_KICK,          2
.equ NES_SFX_POWERUP_GET,   3
.equ NES_SFX_1UP_GET,       4
.equ NES_SFX_BOWSER_FLAME,  5
.equ NES_SFX_BUMP_KILL,     6
