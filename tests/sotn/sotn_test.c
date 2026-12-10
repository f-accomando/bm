/*
 * tests/sotn/sotn_test.c - Host verification for native ARM32 SOTN slice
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
    /* 1. BGR555 -> RGB565 */
    uint16_t pure_red = sotn_bgr555_to_rgb565(0x001Fu);
    assert((pure_red >> 11) == 31u && ((pure_red >> 5) & 0x3Fu) == 0u && (pure_red & 0x1Fu) == 0u);
    uint16_t pure_blue = sotn_bgr555_to_rgb565(0x7C00u);
    assert((pure_blue >> 11) == 0u && (pure_blue & 0x1Fu) == 31u);

    /* ABR=0 average and ABR=1 saturating additive */
    uint16_t avg = sotn_avg565(0xFFFFu, 0x0000u);
    assert(((avg >> 11) & 0x1Fu) == 15u);
    uint16_t sat = sotn_add565(sotn_rgb565(200, 200, 200), sotn_rgb565(200, 200, 200));
    assert(sat == 0xFFFFu);

    /* 2. 4bpp tile blitting + row blends */
    uint8_t tile[128];
    memset(tile, 0x21, sizeof(tile)); /* low nibble 1, high nibble 2 */
    uint16_t clut[16] = { 0 };
    clut[1] = 0x1111u;
    clut[2] = 0x2222u;
    uint16_t buf[16 * 16];
    memset(buf, 0, sizeof(buf));
    sotn_asm_draw_tile16_4bpp_opaque(buf, 16 * 2u, tile, clut);
    assert(buf[0] == 0x1111u && buf[1] == 0x2222u);

    memset(tile, 0x20, sizeof(tile)); /* low nibble 0 = transparent, high = 2 */
    memset(buf, 0xAA, sizeof(buf));
    sotn_asm_draw_tile16_4bpp_trans(buf, 16 * 2u, tile, clut);
    assert(buf[0] == 0xAAAAu && buf[1] == 0x2222u);

    uint16_t row[4] = { 0x0000u, 0x0000u, 0x0000u, 0x0000u };
    sotn_asm_blend_row_avg565(row, 4, 0xFFFFu);
    assert(row[0] == sotn_avg565(0x0000u, 0xFFFFu));

    uint8_t srow[2] = { 0x21u, 0x02u }; /* pixels: 1, 2, 2, 0 */
    row[0] = 0x1000u; row[1] = 0x0000u; row[2] = 0xF800u; row[3] = 0x0001u;
    clut[1] = 0x0800u; clut[2] = 0xF800u;
    sotn_asm_blend_row_add565(row, srow, 4, clut);
    assert(row[0] == 0x1800u && row[1] == 0xF800u && row[2] == 0xF800u && row[3] == 0x0001u);
}

static void test_cutscene_and_gameplay(void)
{
    static sotn_vdp_t vdp;
    static sotn_room_t room;
    static sotn_game_t g;
    static uint16_t fb[SOTN_SCREEN_W * SOTN_SCREEN_H];

    sotn_assets_init_fallback(&vdp, &room);
    sotn_game_init(&g, &vdp, &room);

    /* 3. Starts directly in Forest Entry Cutscene (no title, no Richter) */
    assert(g.phase == SOTN_PHASE_FOREST_CUTSCENE);

    int saw_afterimg = 0;
    for (int f = 0; f < 120; f++) {
        sotn_game_step(&g, 0);
        for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
            if (g.afterimg[i].active) saw_afterimg = 1;
        }
    }
    assert(saw_afterimg == 1);

    /* Render frame 120 of Forest Cutscene */
    sotn_game_render(&g, fb);
    int forest_colors = count_distinct_colors(fb);
    assert(forest_colors > 12);
    write_ppm_rgb565("build/sotn_forest.ppm", fb);

    /* Advance past cutscene + portcullis slam -> playable Castle Entrance */
    int saw_gate_slam = 0;
    for (int f = 0; f < 320; f++) {
        sotn_game_step(&g, 0);
        if (g.frame_sfx & SOTN_SFX_GATE_SLAM) saw_gate_slam = 1;
    }
    assert(saw_gate_slam == 1);
    assert(g.phase == SOTN_PHASE_PLAYING);
    assert((g.phys.pos_y >> 16) == 192);
    assert(g.phys.on_ground == 1);

    /* 4. Start button skips cutscene straight into SOTN_PHASE_PLAYING */
    sotn_game_init(&g, &vdp, &room);
    assert(g.phase == SOTN_PHASE_FOREST_CUTSCENE);
    sotn_game_step(&g, SOTN_BTN_START);
    assert(g.phase == SOTN_PHASE_PLAYING);
    assert(g.gate_y == 144);

    /* 5. Left portcullis wall collision clamp */
    for (int f = 0; f < 40; f++) sotn_game_step(&g, SOTN_BTN_LEFT);
    assert((g.phys.pos_x >> 16) >= 38);
    assert(g.facing_left == 1);

    /* Walk right toward first candelabra (x = 128) and slash it */
    for (int f = 0; f < 42; f++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    assert(g.facing_left == 0);
    int x_before_slash = g.phys.pos_x >> 16;
    assert(x_before_slash > 80 && x_before_slash < 125);

    sotn_game_step(&g, SOTN_BTN_ATTACK);
    for (int f = 0; f < 8; f++) sotn_game_step(&g, 0);
    assert(g.candles[0].alive == 0);
    assert(g.candles[0].heart_active == 1);

    /* Render Castle Entrance playable frame while slashing */
    sotn_game_render(&g, fb);
    int ent_colors = count_distinct_colors(fb);
    assert(ent_colors > 15);
    write_ppm_rgb565("build/sotn_entrance.ppm", fb);

    /* Finish slash and walk to pick up dropped heart */
    int hearts_before = g.hearts;
    for (int f = 0; f < 30; f++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    assert(g.hearts == hearts_before + 1);

    /* Jump + variable-height cut + land */
    sotn_game_step(&g, SOTN_BTN_JUMP);
    assert(g.phys.on_ground == 0);
    for (int f = 0; f < 5; f++) sotn_game_step(&g, SOTN_BTN_JUMP);
    int y_peak_hold = g.phys.pos_y >> 16;
    assert(y_peak_hold < 192);
    for (int f = 0; f < 45; f++) sotn_game_step(&g, 0);
    assert(g.phys.on_ground == 1 && (g.phys.pos_y >> 16) == 192);

    /* Crouch */
    sotn_game_step(&g, SOTN_BTN_DOWN);
    assert(g.crouching == 1);
    sotn_game_step(&g, 0);
    assert(g.crouching == 0);

    /* Backdash generates blue afterimages */
    memset(g.afterimg, 0, sizeof(g.afterimg));
    int x_pre_bd = g.phys.pos_x >> 16;
    sotn_game_step(&g, SOTN_BTN_BACKDASH);
    assert(g.phys.backdash_timer > 0);
    for (int f = 0; f < 10; f++) sotn_game_step(&g, 0);
    assert((g.phys.pos_x >> 16) < x_pre_bd - 10);
    int bd_afterimg = 0;
    for (int i = 0; i < SOTN_MAX_AFTERIMG; i++) {
        if (g.afterimg[i].active) bd_afterimg = 1;
    }
    assert(bd_afterimg == 1);

    /* Camera scroll tracking when walking deeper into Room 0 */
    for (int f = 0; f < 120; f++) sotn_game_step(&g, SOTN_BTN_RIGHT);
    assert(g.cam_x > 0);

    /* Replay key restarts Forest Cutscene */
    sotn_game_step(&g, SOTN_BTN_REPLAY);
    assert(g.phase == SOTN_PHASE_FOREST_CUTSCENE);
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

static void test_pak_loader(void)
{
    static sotn_vdp_t vdp;
    static sotn_room_t room;
    sotn_assets_init_fallback(&vdp, &room);

    /* Build a minimal valid .pak with 1 CLUT + 2 tiles */
    uint8_t pak[24 + 32 + 256];
    memset(pak, 0, sizeof(pak));
    uint8_t *payload = pak + 24;
    wr16(payload + 2, 0x001Fu); /* CLUT[0][1] = pure red BGR555 */
    payload[32 + 128] = 0x11u;  /* Tile 1 pixel data */
    uint32_t crc = sotn_crc32(payload, 32 + 256);

    pak[0] = 'S'; pak[1] = 'O'; pak[2] = 'T'; pak[3] = 'N';
    wr16(pak + 4, SOTN_PAK_VERSION);
    wr16(pak + 6, SOTN_PAK_HAS_CLUTS | SOTN_PAK_HAS_TILES);
    wr16(pak + 8, 1);
    wr16(pak + 10, 2);
    wr32(pak + 12, 0);
    wr16(pak + 16, 0);
    wr16(pak + 18, 0);
    wr32(pak + 20, crc);

    assert(sotn_assets_load_pak_mem(&vdp, &room, pak, sizeof(pak)) == 0);
    assert(vdp.assets_from_pak == 1);
    assert(vdp.clut[0][1] == sotn_bgr555_to_rgb565(0x001Fu));
    assert(vdp.tiles[1][0] == 0x11u);

    /* Corrupt CRC leaves fallback intact */
    sotn_assets_init_fallback(&vdp, &room);
    uint16_t orig_c1 = vdp.clut[0][1];
    pak[20] ^= 0xFFu;
    assert(sotn_assets_load_pak_mem(&vdp, &room, pak, sizeof(pak)) < 0);
    assert(vdp.assets_from_pak == 0);
    assert(vdp.clut[0][1] == orig_c1);

    /* Bad magic rejected */
    pak[0] = 'X';
    assert(sotn_assets_load_pak_mem(&vdp, &room, pak, sizeof(pak)) < 0);
}

int main(void)
{
    test_vdp_primitives();
    test_cutscene_and_gameplay();
    test_pak_loader();
    printf("sotn_test: ALL CHECKS PASSED\n");
    return 0;
}
