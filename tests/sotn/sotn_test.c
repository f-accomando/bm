/*
 * tests/sotn/sotn_test.c - Host verification for native ARM32 SOTN v2 port
 */
#include "sotn_game.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_ppm_rgb565(const char *path, const uint16_t *fb)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fprintf(f, "P6\n%d %d\n255\n", SOTN_SCREEN_W, SOTN_SCREEN_H);
    for (int i = 0; i < SOTN_SCREEN_W * SOTN_SCREEN_H; i++) {
        uint16_t c = fb[i];
        uint8_t r = (uint8_t)(((c >> 11) & 0x1Fu) * 255u / 31u);
        uint8_t g = (uint8_t)(((c >> 5) & 0x3Fu) * 255u / 63u);
        uint8_t b = (uint8_t)((c & 0x1Fu) * 255u / 31u);
        uint8_t px[3] = { r, g, b };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

static int count_distinct_colors(const uint16_t *fb)
{
    uint8_t seen[65536 / 8];
    memset(seen, 0, sizeof(seen));
    int count = 0;
    for (int i = 0; i < SOTN_SCREEN_W * SOTN_SCREEN_H; i++) {
        uint16_t c = fb[i];
        if (!(seen[c >> 3] & (1u << (c & 7u)))) {
            seen[c >> 3] |= (uint8_t)(1u << (c & 7u));
            count++;
        }
    }
    return count;
}

static void test_vdp_primitives(void)
{
    uint16_t pure_red = sotn_bgr555_to_rgb565(0x001Fu);
    assert((pure_red >> 11) == 31u && ((pure_red >> 5) & 0x3Fu) == 0u && (pure_red & 0x1Fu) == 0u);
    uint16_t pure_blue = sotn_bgr555_to_rgb565(0x7C00u);
    assert((pure_blue >> 11) == 0u && (pure_blue & 0x1Fu) == 31u);

    uint16_t avg = sotn_avg565(0xFFFFu, 0x0000u);
    assert(((avg >> 11) & 0x1Fu) == 15u);
    uint16_t sat = sotn_add565(sotn_rgb565(200, 200, 200), sotn_rgb565(200, 200, 200));
    assert(sat == 0xFFFFu);

    /* Subpage 128x128 4bpp tile blitter (stride 64 bytes/row) */
    uint8_t subpage[SOTN_SUBPAGE_BYTES];
    memset(subpage, 0x20, sizeof(subpage)); /* even px=0 (transp), odd px=2 */
    uint16_t clut[16] = { 0 };
    clut[2] = 0x3333u;
    uint16_t buf[16 * 16];
    memset(buf, 0xAA, sizeof(buf));
    sotn_asm_draw_tile16_4bpp_subpage(buf, 16 * 2u, subpage, clut);
    assert(buf[0] == 0xAAAAu && buf[1] == 0x3333u);
    assert(buf[15 * 16 + 0] == 0xAAAAu && buf[15 * 16 + 1] == 0x3333u);

    uint16_t row[4] = { 0x0000u, 0x0000u, 0x0000u, 0x0000u };
    sotn_asm_blend_row_avg565(row, 4, 0xFFFFu);
    assert(row[0] == sotn_avg565(0x0000u, 0xFFFFu));

    uint8_t srow[2] = { 0x21u, 0x02u };
    row[0] = 0x1000u; row[1] = 0x0000u; row[2] = 0xF800u; row[3] = 0x0001u;
    clut[1] = 0x0800u; clut[2] = 0xF800u;
    sotn_asm_blend_row_add565(row, srow, 4, clut);
    assert(row[0] == 0x1800u && row[1] == 0xF800u && row[2] == 0xF800u && row[3] == 0x0001u);
}

static void test_cutscene_and_gameplay(void)
{
    static sotn_vdp_t vdp;
    static sotn_world_t world;
    static sotn_game_t g;
    static uint16_t fb[SOTN_SCREEN_W * SOTN_SCREEN_H];

    sotn_assets_init_fallback(&vdp, &world);
    sotn_game_init(&g, &vdp, &world);

    /* Starts directly in Room 18 Forest Cutscene */
    assert(g.phase == SOTN_PHASE_FOREST_CUTSCENE);
    assert(g.cur_room == 18);

    int saw_afterimg = 0;
    for (int f = 0; f < 160; f++) {
        sotn_game_step(&g, 0);
        for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
            if (g.afterimg[i].active) saw_afterimg = 1;
        }
    }
    assert(saw_afterimg == 1);
    sotn_game_render(&g, fb);
    assert(count_distinct_colors(fb) > 10);
    write_ppm_rgb565("build/sotn_forest.ppm", fb);

    /* Advance past cutscene + portcullis slam -> Room 0 Gatehouse playing */
    int saw_gate_slam = 0;
    for (int f = 0; f < 320; f++) {
        sotn_game_step(&g, 0);
        if (g.frame_sfx & SOTN_SFX_GATE_SLAM) saw_gate_slam = 1;
    }
    assert(saw_gate_slam == 1);
    assert(g.phase == SOTN_PHASE_PLAYING);
    assert(g.cur_room == 0);
    assert((g.phys.pos_y >> 16) == 672);
    assert(g.phys.on_ground == 1);

    /* Start skips cutscene directly to Room 0 */
    sotn_game_init(&g, &vdp, &world);
    sotn_game_step(&g, SOTN_BTN_START);
    assert(g.phase == SOTN_PHASE_PLAYING && g.cur_room == 0 && g.gate_drop == 96);

    /* Left portcullis clamp (col 6 -> x >= 118) */
    for (int f = 0; f < 50; f++) sotn_game_step(&g, SOTN_BTN_LEFT);
    assert((g.phys.pos_x >> 16) >= 118 && g.facing_left == 1);

    /* Walk right toward Room 0 candle (x = 232) and slash */
    for (int f = 0; f < 60; f++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    assert(g.facing_left == 0);
    sotn_game_step(&g, SOTN_BTN_ATTACK);
    for (int f = 0; f < 8; f++) sotn_game_step(&g, 0);
    assert(g.candles[0].alive == 0 && g.candles[0].heart_active == 1);

    sotn_game_render(&g, fb);
    assert(count_distinct_colors(fb) > 12);
    write_ppm_rgb565("build/sotn_entrance.ppm", fb);

    int hearts_before = g.hearts;
    for (int f = 0; f < 30; f++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    assert(g.hearts == hearts_before + 1);

    /* Jump + land */
    sotn_game_step(&g, SOTN_BTN_JUMP);
    assert(g.phys.on_ground == 0);
    for (int f = 0; f < 45; f++) sotn_game_step(&g, 0);
    assert(g.phys.on_ground == 1 && (g.phys.pos_y >> 16) == 672);

    /* Crouch */
    sotn_game_step(&g, SOTN_BTN_DOWN);
    assert(g.crouching == 1);
    sotn_game_step(&g, 0);
    assert(g.crouching == 0);

    /* Backdash generates blue afterimages */
    memset(g.afterimg, 0, sizeof(g.afterimg));
    int x_pre_bd = g.phys.pos_x >> 16;
    sotn_game_step(&g, SOTN_BTN_BACKDASH);
    for (int f = 0; f < 10; f++) sotn_game_step(&g, 0);
    assert((g.phys.pos_x >> 16) < x_pre_bd - 10);
    int bd_afterimg = 0;
    for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
        if (g.afterimg[i].active) bd_afterimg = 1;
    }
    assert(bd_afterimg == 1);

    /* Walk right out of Room 0 -> seamless transition into Room 2! */
    for (int f = 0; f < 240; f++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    assert(g.cur_room == 2);
    assert((g.phys.pos_y >> 16) == 208);

    /* Replay restarts Forest Cutscene */
    sotn_game_step(&g, SOTN_BTN_REPLAY);
    assert(g.phase == SOTN_PHASE_FOREST_CUTSCENE && g.cur_room == 18);
}

static void wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void test_pak2_loader(void)
{
    static sotn_vdp_t vdp;
    static sotn_world_t world;
    sotn_assets_init_fallback(&vdp, &world);

    /* Minimal valid SOTN v2 pak with 2 CLUTs + 4 TileDefs + 1 ARC frame */
    size_t payload_sz = 2 * 32 + 4 * 4 + 8 + 16;
    uint8_t *pak = calloc(1, sizeof(sotn_pak2_hdr_t) + payload_sz);
    assert(pak != NULL);
    uint8_t *pl = pak + sizeof(sotn_pak2_hdr_t);

    wr16(pl + 2, 0x001Fu); /* CLUT[0][1] = pure red BGR555 */
    /* TileDef[1]: page=0, idx=1, clut=0, coll=3 */
    pl[64 + 1] = 0; pl[64 + 4 + 1] = 1; pl[64 + 8 + 1] = 0; pl[64 + 12 + 1] = 3;
    /* ARC frame 0: off=0, w=4, h=8, ox=0, oy=0 */
    size_t aoff = 64 + 16;
    wr32(pl + aoff, 0);
    pl[aoff + 4] = 4; pl[aoff + 5] = 8;
    pl[aoff + 8] = 0x12u;

    uint32_t crc = sotn_crc32(pl, payload_sz);
    pak[0] = 'S'; pak[1] = 'O'; pak[2] = 'T'; pak[3] = 'N';
    wr16(pak + 4, SOTN_PAK_VER_V2);
    wr16(pak + 6, SOTN_PAK2_CLUTS | SOTN_PAK2_TILEDEF | SOTN_PAK2_ARCF);
    wr32(pak + 8, 0);
    wr16(pak + 12, 2);
    wr16(pak + 14, 4);
    wr16(pak + 16, 0);
    wr16(pak + 18, 1);
    wr32(pak + 20, 16);
    wr32(pak + 24, 0);
    wr32(pak + 28, crc);

    assert(sotn_assets_load_pak2_mem(&vdp, &world, pak, sizeof(sotn_pak2_hdr_t) + payload_sz) == 0);
    assert(vdp.pak_v2_loaded == 1);
    assert(vdp.clut[0][1] == sotn_bgr555_to_rgb565(0x001Fu));
    assert(vdp.num_arc_frames == 1 && vdp.arc_frames[0].w == 4 && vdp.arc_pix[0] == 0x12u);

    /* Corrupt CRC rejected */
    pak[28] ^= 0xFFu;
    assert(sotn_assets_load_pak2_mem(&vdp, &world, pak, sizeof(sotn_pak2_hdr_t) + payload_sz) < 0);
    free(pak);
}

static void render_real_pak_samples(const char *pak_path, const char *out_dir)
{
    FILE *f = fopen(pak_path, "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)sz);
    assert(buf != NULL && fread(buf, 1, (size_t)sz, f) == (size_t)sz);
    fclose(f);

    static sotn_vdp_t vdp;
    static sotn_world_t world;
    static sotn_game_t g;
    static uint16_t fb[SOTN_SCREEN_W * SOTN_SCREEN_H];

    sotn_assets_init_fallback(&vdp, &world);
    assert(sotn_assets_load_pak2_mem(&vdp, &world, buf, (size_t)sz) == 0);
    free(buf);

    sotn_game_init(&g, &vdp, &world);
    for (int i = 0; i < 330; i++) sotn_game_step(&g, 0); /* Leaping over drawbridge! */
    sotn_game_render(&g, fb);
    char p1[256], p2[256];
    snprintf(p1, sizeof(p1), "%s/verify_real_forest.ppm", out_dir);
    write_ppm_rgb565(p1, fb);

    sotn_game_step(&g, SOTN_BTN_START);
    for (int i = 0; i < 20; i++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    sotn_game_step(&g, SOTN_BTN_ATTACK);
    for (int i = 0; i < 7; i++) sotn_game_step(&g, 0);
    sotn_game_render(&g, fb);
    snprintf(p2, sizeof(p2), "%s/verify_real_entrance.ppm", out_dir);
    write_ppm_rgb565(p2, fb);
    printf("Rendered real PS1 previews: %s, %s\n", p1, p2);
}

int main(int argc, char **argv)
{
    if (argc == 3) {
        render_real_pak_samples(argv[1], argv[2]);
        return 0;
    }
    test_vdp_primitives();
    test_cutscene_and_gameplay();
    test_pak2_loader();
    printf("sotn_test: ALL CHECKS PASSED\n");
    return 0;
}
