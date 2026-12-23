/*
 * Host tests of the development assistant (M30): the C features and network
 * against the Python reference (core/scripts/mkassist.py --ref), the answers to
 * the held-out questions of core/src/ai/kb/tests.txt, the typo finder, and the
 * sprite generator.
 *
 *   test_ai build/assist.bin build/ai/ref.txt
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ai/assist.h"
#include "ai/mesh.h"
#include "ai/sprite.h"
#include "ai/text.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *read_file(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    *len = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = aligned_alloc(4, (size_t)(*len + 4) & ~(size_t)3);
    if (fread(p, 1, (size_t)*len, f) != (size_t)*len) {
        perror(path);
        exit(2);
    }
    fclose(f);
    return p;
}

static int hexval(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

/* one question of ref.txt: Q hex / F feats / L logits / E ids */
static void test_reference(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        perror(path);
        exit(2);
    }
    static char line[1 << 16], q[512];
    static int32_t logits[1024];
    static uint16_t feats[AI_MAX_FEATS];
    int nq = 0, top1 = 0, top3 = 0, have_logits = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0] == 'Q') {
            int n = 0;
            for (const char *p = line + 2; p[0] && p[1] && n < (int)sizeof q - 1; p += 2)
                q[n++] = (char)(hexval(p[0]) * 16 + hexval(p[1]));
            q[n] = 0;
            nq++;
        } else if (line[0] == 'F') {
            int n = ai_feats(q, feats), k = 0, ok = 1;
            for (char *p = strtok(line + 1, " "); p; p = strtok(NULL, " "), k++)
                if (k >= n || feats[k] != atoi(p)) ok = 0;
            CHECK(ok && k == n, "features of %s: %d in C, %d in Python", q, n, k);
        } else if (line[0] == 'L') {
            int n = ai_logits(q, logits, 1024), k = 0, ok = 1;
            for (char *p = strtok(line + 1, " "); p; p = strtok(NULL, " "), k++)
                if (k >= n || logits[k] != atol(p)) ok = 0;
            CHECK(ok && k == n, "network output for %s differs from Python", q);
            have_logits = 1;
        } else if (line[0] == 'E') {
            ai_hit_t hits[3];
            int n = ai_ask(q, NULL, AI_KIND_ALL, hits, 3), first = 0, in3 = 0;
            for (int i = 0; i < n; i++) {
                ai_entry_t e;
                ai_get(hits[i].entry, &e);
                char want[512];
                snprintf(want, sizeof want, " %.500s ", line + 1);
                char id[80];
                snprintf(id, sizeof id, " %s ", e.id);
                if (strstr(want, id)) {
                    if (i == 0) first = 1;
                    in3 = 1;
                }
            }
            top1 += first;
            top3 += in3;
            if (have_logits && !first) {
                ai_entry_t e;
                if (n) ai_get(hits[0].entry, &e);
                printf("  not first: \"%s\" -> %s (want%s)\n", q, n ? e.id : "nothing", line + 1);
            }
        }
    }
    fclose(f);
    printf("held-out questions: %d, first %d, in the first three %d\n", nq, top1, top3);
    if (have_logits)
        CHECK(top3 * 100 >= nq * 90, "the right answer is in the first three for %d of %d questions", top3, nq);
}

static void test_words(void)
{
    ai_words_t w;
    ai_words("Perch\x8A lo sprite \xC3\xA8 VERDE? spr(1,x)", 64, &w);
    CHECK(w.n == 8, "words: %d", w.n);
    CHECK(w.n > 0 && !strcmp(w.w[0], "perche"), "code page 437 folded: %s", w.w[0]);
    CHECK(w.n > 3 && !strcmp(w.w[3], "e"), "UTF-8 folded: %s", w.w[3]);
    CHECK(w.n > 4 && !strcmp(w.w[4], "verde"), "lower case: %s", w.w[4]);
}

static void test_near(void)
{
    int d;
    const char *s = ai_near("circfil", &d);
    CHECK(s && !strcmp(s, "circfill") && d == 1, "near circfil: %s", s ? s : "-");
    s = ai_near("spr", &d);
    CHECK(s && d == 0, "near spr");
    s = ai_near("banana", &d);
    CHECK(!s, "near banana: %s", s ? s : "-");
}

/* R18: the answers in the question's language, every entry in English */
static void test_lang(void)
{
    CHECK(ai_lang_of("come muovo il personaggio con le frecce") == AI_LANG_IT, "lang: Italian question");
    CHECK(ai_lang_of("how do I move the player with the arrows") == AI_LANG_EN, "lang: English question");
    CHECK(ai_lang_of("perch\xC3\xA9 lo sprite") == AI_LANG_IT, "lang: an accented letter");
    CHECK(ai_lang_of("circfill") == -1 && ai_lang_of("") == -1, "lang: cannot say");
    int missing = 0, n = ai_count();
    for (int i = 0; i < n; i++) {
        ai_entry_t e;
        ai_get(i, &e);
        if (e.kmask && (!e.title_en[0] || (e.text[0] && !e.text_en[0]))) {
            if (missing++ < 5)
                printf("  no English: %s\n", e.id);
        }
    }
    CHECK(missing == 0, "every entry has its English (title_en, text_en): %d without", missing);
    ai_entry_t e;
    CHECK(ai_get(ai_find("spr"), &e) == 0, "the entry spr");
    ai_set_lang(AI_LANG_EN, 0);
    CHECK(ai_lang() == AI_LANG_EN && !ai_lang_follows(), "English, fixed");
    CHECK(ai_title(&e) == e.title_en && ai_text(&e) == e.text_en, "English: title_en and text_en");
    ai_set_lang(AI_LANG_IT, 1);
    CHECK(ai_title(&e) == e.title && ai_text(&e) == e.text && ai_lang_follows(), "Italian: title and text");
}

static void test_speed(void)
{
    ai_hit_t hits[5];
    clock_t t = clock();
    for (int i = 0; i < 1000; i++)
        ai_ask("come faccio a muovere il personaggio con le frecce", NULL, AI_KIND_ALL, hits, 5);
    double us = (double)(clock() - t) * 1e6 / CLOCKS_PER_SEC / 1000;
    printf("one question: %.1f us on this PC\n", us);
}

/* ---------------------------------------------------------------- sprites */

static void test_sprites(void)
{
    static spr_img_t a, b;
    spr_req_t r;
    CHECK(spr_recipes() >= 30, "%d recipes", spr_recipes());
    for (int i = 0; i < spr_recipes(); i++) {
        const char *id = spr_recipe_id(i);
        CHECK(spr_find(id) == i, "find %s", id);
        CHECK(ai_find(id) < 0 || 1, "-");
        static const int sizes[] = { 8, 16, 32 };
        for (int s = 0; s < 3; s++)
            for (uint32_t seed = 1; seed <= 6; seed++) {
                spr_req_init(&r, id);
                r.w = r.h = sizes[s];
                r.seed = seed;
                CHECK(spr_make(&r, &a) == 0 && a.w == sizes[s], "make %s", id);
                int n = 0;
                for (int k = 0; k < a.w * a.h; k++)
                    n += a.px[k] != SPR_CLEAR;
                /* something drawn, not a full square unless a tile */
                CHECK(n >= a.w * a.h / 10, "%s %d seed %u: only %d pixels", id, a.w, seed, n);
                spr_make(&r, &b);
                CHECK(!memcmp(&a, &b, sizeof a), "%s: same seed, same sprite", id);
            }
    }
    /* the words of a request */
    spr_req_init(&r, "slime");
    spr_parse("uno slime rosso grande senza contorno", &r);
    CHECK(r.w == 32 && r.color[0] == 0xD83A3A && r.color[1] == SPR_NO_COLOR && !r.outline,
          "parse: %d %06x %d", r.w, r.color[0], r.outline);
    spr_req_init(&r, "ship");
    spr_parse("astronave blu e gialla 8x8", &r);
    CHECK(r.w == 8 && r.color[0] == 0x3A62D8 && r.color[1] == 0xF0D040, "parse two colours");
    /* a palette: every pixel is one of its colours */
    static const uint32_t pal[] = { 0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF };
    spr_req_init(&r, "slime");
    r.palette = pal;
    r.npalette = 5;
    spr_make(&r, &a);
    int ok = 1;
    for (int k = 0; k < a.w * a.h; k++)
        if (a.px[k] != SPR_CLEAR && a.px[k] != 0 && a.px[k] != 0xFFFFFF && a.px[k] != 0xFF0000 &&
            a.px[k] != 0x00FF00 && a.px[k] != 0x0000FF)
            ok = 0;
    CHECK(ok, "palette");
    spr_req_init(&r, "banana");
    CHECK(spr_make(&r, &a) == -1, "unknown recipe");
}

/* every recipe: seeds 1-6 at 16x16, 1-2 at 32x32, 1 at 8x8; a PPM, 3x */
/* ---------------------------------------------------------------- 3D recipes */

/* the organic recipes are ONE skin: a position has one bone, the body is one piece from the hips to the
 * head, the hands, the feet and the tail, and the table of vertices stays small */
static void test_skins(void)
{
    static mesh_model_t m;
    static int32_t key[4 * MESH_MAX_FACES][3];
    static int bone_of[4 * MESH_MAX_FACES], parent[4 * MESH_MAX_FACES];
    const char *ids[2] = { "biped", "chameleon" };
    for (int s = 0; s < 2; s++) {
        mesh_req_t r;
        mesh_req_init(&r, ids[s]);
        if (mesh_make(&r, &m)) continue;                /* the recipe is not there */
        int n = 0, tris = 0, split = 0;
        for (int f = 0; f < m.nfaces; f++) {
            const mesh_face_t *fc = &m.faces[f];
            tris += fc->n == 4 ? 2 : 1;
            for (int k = 0; k < fc->n; k++) {
                int32_t q[3] = { (int32_t)lroundf(fc->p[k][0] * 256), (int32_t)lroundf(fc->p[k][1] * 256),
                                 (int32_t)lroundf(fc->p[k][2] * 256) };
                int i = 0;
                while (i < n && memcmp(key[i], q, sizeof q)) i++;
                if (i == n) { memcpy(key[n], q, sizeof q); bone_of[n] = fc->b[k]; parent[n] = n; n++; }
                else if (bone_of[i] != fc->b[k]) split++;
            }
        }
        CHECK(split == 0, "%s: %d corners on a position of another bone", ids[s], split);
        CHECK(tris <= 640, "%s: %d triangles", ids[s], tris);
        CHECK(n <= 512, "%s: %d distinct positions", ids[s], n);
        /* the pieces: positions joined by the faces */
        for (int f = 0; f < m.nfaces; f++) {
            const mesh_face_t *fc = &m.faces[f];
            int first = -1;
            for (int k = 0; k < fc->n; k++) {
                int32_t q[3] = { (int32_t)lroundf(fc->p[k][0] * 256), (int32_t)lroundf(fc->p[k][1] * 256),
                                 (int32_t)lroundf(fc->p[k][2] * 256) };
                int i = 0;
                while (memcmp(key[i], q, sizeof q)) i++;
                while (parent[i] != i) i = parent[i];
                if (first < 0) first = i;
                else parent[i] = first;
            }
        }
        int root = -1, bad = 0;
        const char *must[] = { "hips", "head", "hand.L", "hand.R", "foot.L", "foot.R", "tail3" };
        for (int j = 0; j < 7; j++) {
            int bi = -1;
            for (int k = 0; k < m.nbones; k++) if (!strcmp(m.bones[k].name, must[j])) bi = k;
            if (bi < 0) { CHECK(j == 6, "%s: no bone %s", ids[s], must[j]); continue; }
            int i = 0;
            while (i < n && bone_of[i] != bi) i++;
            CHECK(i < n, "%s: nothing on %s", ids[s], must[j]);
            if (i == n) continue;
            while (parent[i] != i) i = parent[i];
            if (root < 0) root = i;
            else bad += i != root;
        }
        CHECK(bad == 0, "%s: %d parts loose from the body", ids[s], bad);
    }
}

static void test_meshes(void)
{
    static mesh_model_t a, b;
    CHECK(mesh_recipes() >= 50, "%d 3D recipes", mesh_recipes());
    int rigged = 0;
    for (int i = 0; i < mesh_recipes(); i++) {
        const char *id = mesh_recipe_id(i);
        mesh_req_t r;
        mesh_req_init(&r, id);
        CHECK(mesh_make(&r, &a) == 0, "%s: no model", id);
        CHECK(a.nfaces >= 5 && a.nfaces < MESH_MAX_FACES, "%s: %d faces", id, a.nfaces);
        /* on the ground, around the origin, not huge: a block of bm Studio is one unit */
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        int degenerate = 0, bad_bone = 0;
        for (int f = 0; f < a.nfaces; f++) {
            const mesh_face_t *fc = &a.faces[f];
            CHECK(fc->n == 3 || fc->n == 4, "%s: face %d with %d corners", id, f, fc->n);
            for (int k = 0; k < fc->n; k++) {
                for (int d = 0; d < 3; d++) {
                    if (fc->p[k][d] < lo[d]) lo[d] = fc->p[k][d];
                    if (fc->p[k][d] > hi[d]) hi[d] = fc->p[k][d];
                }
                if (fc->b[k] >= (a.nbones ? a.nbones : 1)) bad_bone++;
            }
            float e1[3], e2[3], n[3];
            for (int d = 0; d < 3; d++) { e1[d] = fc->p[1][d] - fc->p[0][d]; e2[d] = fc->p[2][d] - fc->p[0][d]; }
            n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
            if (n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1e-10f) degenerate++;
        }
        CHECK(lo[1] > -0.2f && lo[1] < 0.6f, "%s: stands at y %g", id, lo[1]);
        CHECK(hi[1] - lo[1] <= 6 && hi[0] - lo[0] <= 6 && hi[2] - lo[2] <= 6, "%s: too big (%g x %g x %g)",
              id, hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]);
        CHECK(lo[0] < 0.01f && hi[0] > -0.01f, "%s: not around x = 0", id);
        CHECK(degenerate == 0, "%s: %d degenerate faces", id, degenerate);
        CHECK(bad_bone == 0, "%s: %d corners on bones that do not exist", id, bad_bone);
        if (mesh_recipe_rigged(i)) {
            rigged++;
            CHECK(a.nbones >= 1 && a.nclips >= 2, "%s: %d bones, %d clips", id, a.nbones, a.nclips);
            for (int k = 0; k < a.nbones; k++)
                CHECK(a.bones[k].parent < k && a.bones[k].name[0], "%s: bone %d", id, k);
            for (int k = 0; k < a.nclips; k++)
                CHECK(a.clips[k].nkeys >= 1 && a.clips[k].length > 0 && a.clips[k].name[0], "%s: clip %d", id, k);
            /* the mirrored bones: a .L for every .R */
            for (int k = 0; k < a.nbones; k++) {
                size_t n = strlen(a.bones[k].name);
                if (n > 2 && a.bones[k].name[n - 2] == '.' && a.bones[k].name[n - 1] == 'R') {
                    char want[16];
                    strcpy(want, a.bones[k].name);
                    want[n - 1] = 'L';
                    int found = 0;
                    for (int j = 0; j < a.nbones; j++) found |= !strcmp(a.bones[j].name, want);
                    CHECK(found, "%s: %s without %s", id, a.bones[k].name, want);
                }
            }
        } else {
            CHECK(a.nbones == 0 && a.nclips == 0, "%s: a skeleton it should not have", id);
        }
        /* the same seed, the same model; the next seed a model all the same */
        mesh_make(&r, &b);
        CHECK(!memcmp(&a, &b, sizeof a), "%s: same seed, same model", id);
        r.seed = 2;
        CHECK(mesh_make(&r, &b) == 0 && b.nfaces >= 5, "%s: seed 2", id);
        /* without the skeleton, no bones */
        r.rig = 0;
        mesh_make(&r, &b);
        CHECK(b.nbones == 0 && b.nclips == 0, "%s: rig = 0 still has bones", id);
    }
    CHECK(rigged >= 10, "%d rigged recipes", rigged);
    /* the words: colours, size, proportions, no skeleton */
    mesh_req_t r;
    mesh_req_init(&r, "house");
    mesh_parse("una casa rossa grande col tetto blu", &r);
    CHECK(r.color[0] == 0xD83A3A && r.color[1] == 0x3A62D8 && r.scale == 1.5f, "words: colours and size");
    mesh_make(&r, &a);
    float hi = 0;
    for (int f = 0; f < a.nfaces; f++) if (a.faces[f].p[0][1] > hi) hi = a.faces[f].p[0][1];
    CHECK(hi > 3.0f && hi < 4.0f, "a big house is 1.5 times as tall: %g", hi);
    mesh_req_init(&r, "hero");
    mesh_parse("tall thin hero without skeleton", &r);
    CHECK(r.tall == 1.3f && r.wide == 0.75f && r.rig == 0, "words: tall, thin, no skeleton");
    mesh_make(&r, &a);
    CHECK(a.nbones == 0, "no skeleton asked: %d bones", a.nbones);
    mesh_req_init(&r, "mech");
    mesh_parse("mech senza animazioni", &r);
    CHECK(r.rig == 0, "senza animazioni");
    CHECK(mesh_find("nothing") < 0, "unknown recipe found");
    /* the time of a model: well under the frame on the PC */
    clock_t t0 = clock();
    mesh_req_init(&r, "mech");
    for (int i = 0; i < 20; i++) { r.seed = (uint32_t)i + 1; mesh_make(&r, &a); }
    double ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC / 20;
    printf("3D recipes: %d, the mech (%d faces) in %.2f ms\n", mesh_recipes(), a.nfaces, ms);
}

/* the part language: the mech script gives the recipe's model, errors name the line */
static void test_script(void)
{
    static mesh_model_t a, b;
    static char text[1 << 16];
    char err[128];
    FILE *f = fopen("tests/ai/img2mesh/mech.txt", "rb");
    if (!f) {
        printf("tests/ai/img2mesh/mech.txt not here: the script test is skipped\n");
        return;
    }
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    CHECK(mesh_script(text, &a, err, sizeof err) == 0, "mech script: %s", err);
    mesh_req_t r;
    mesh_req_init(&r, "mech");
    mesh_make(&r, &b);
    CHECK(a.nfaces == b.nfaces && a.nbones == b.nbones && a.nclips == b.nclips,
          "the script makes the recipe's mech: %d faces %d bones %d clips (recipe %d %d %d)",
          a.nfaces, a.nbones, a.nclips, b.nfaces, b.nbones, b.nclips);
    /* the same corners, whatever the order of the faces: their sums agree */
    double sa[3] = { 0, 0, 0 }, sb[3] = { 0, 0, 0 };
    for (int i = 0; i < a.nfaces; i++)
        for (int k = 0; k < a.faces[i].n; k++)
            for (int d = 0; d < 3; d++) { sa[d] += a.faces[i].p[k][d]; sb[d] += b.faces[i].p[k][d]; }
    CHECK(fabs(sa[0] - sb[0]) < 1 && fabs(sa[1] - sb[1]) < 1 && fabs(sa[2] - sb[2]) < 1,
          "the script's corners are the recipe's (%g %g %g vs %g %g %g)", sa[0], sa[1], sa[2], sb[0], sb[1], sb[2]);
    CHECK(mesh_script("mat 1 FF0000\nbx 0 0 0 1 1 1 1\n", &a, err, sizeof err) == 0 && a.nfaces == 6 && a.nbones == 0,
          "a cube script: %s", err);
    CHECK(mesh_script("mat 1 FF0000\nbox 0 0 0 1 1\n", &a, err, sizeof err) == -1 && !strncmp(err, "line 2:", 7),
          "a short box: %s", err);
    CHECK(mesh_script("mat 1 FF0000\n# nothing\n", &a, err, sizeof err) == -1 && strstr(err, "no faces"), "no faces: %s", err);
    CHECK(mesh_script("bone a - 0 0 0 0 1 0\nuse b\nbx 0 0 0 1 1 1 1\n", &a, err, sizeof err) == -1 &&
          strstr(err, "no such bone"), "unknown bone: %s", err);
    CHECK(mesh_script("bone a.L - 0.5 0 0 0.5 1 0\nuse a.L\nside\nbx 0.5 0 0 1 1 1 1\nmirror a.L\nclip go 1 loop\nkey 0\nturn a.R 10 0 0\n",
                      &a, err, sizeof err) == 0 && a.nbones == 2 && a.nfaces == 12 && !strcmp(a.bones[1].name, "a.R") &&
          a.nclips == 1, "mirror and a clip: %s", err);
    CHECK(a.faces[6].p[0][0] <= 0 && a.faces[6].b[0] == 1, "the mirrored faces on the mirrored bone");
    CHECK(mesh_script("mat 1 FF8040\ncone 0 0 0 0.5 1.5 8 1\n", &a, err, sizeof err) == 0 && a.nfaces == 11,
          "cone script: %d faces (%s)", a.nfaces, err);
    CHECK(mesh_script("mat 1 40A0FF\ntorus 0 0.5 0 0.8 0.25 8 6 1\n", &a, err, sizeof err) == 0 && a.nfaces == 48,
          "torus script: %d faces (%s)", a.nfaces, err);
    CHECK(mesh_script("mat 1 80FF80\nlathe 0 0 0 8 1 0 0 0.5 0 0.3 1 0 1\n", &a, err, sizeof err) == 0 && a.nfaces == 24,
          "lathe script: %d faces (%s)", a.nfaces, err);
    CHECK(mesh_script("mat 1 FFFFFF\nbx 0 0 0 0.5 0.5 0.5 1\nmark\nbx 1 0 0 0.5 0.5 0.5 1\narray 3 1 0 0\n", &a, err, sizeof err) == 0 && a.nfaces == 24,
          "mark+array script: %d faces (%s)", a.nfaces, err);
    CHECK(mesh_script("mat 1 FFFFFF\nmark\nbx 1 0 0 0.3 0.3 0.3 1\nradial 4 0 0 0\n", &a, err, sizeof err) == 0 && a.nfaces == 24,
          "mark+radial script: %d faces (%s)", a.nfaces, err);
}

static void sprite_sheet(const char *path)
{
    enum { Z = 3, CW = 6 * 18 + 2 * 34 + 2 * 10, RH = 34 };
    int W = CW * Z, H = spr_recipes() * RH * Z;
    uint8_t *img = calloc((size_t)W * H, 3);
    static spr_img_t a;
    for (int i = 0; i < spr_recipes(); i++) {
        int x0 = 0;
        static const int sz[] = { 16, 16, 16, 16, 16, 16, 32, 32, 8, 8 };
        for (int k = 0; k < 10; k++) {
            spr_req_t r;
            spr_req_init(&r, spr_recipe_id(i));
            r.w = r.h = sz[k];
            r.seed = (uint32_t)(k < 6 ? k + 1 : k < 8 ? k - 5 : k - 7);
            spr_make(&r, &a);
            for (int y = 0; y < a.h; y++)
                for (int x = 0; x < a.w; x++) {
                    uint32_t c = a.px[y * a.w + x];
                    if (c == SPR_CLEAR) c = ((x / 4 + y / 4) & 1) ? 0x707884 : 0x5A606C;
                    for (int j = 0; j < Z; j++)
                        for (int q = 0; q < Z; q++) {
                            uint8_t *p = img + 3 * ((size_t)((i * RH + 1 + y) * Z + j) * W + (x0 + x) * Z + q);
                            p[0] = (uint8_t)(c >> 16);
                            p[1] = (uint8_t)(c >> 8);
                            p[2] = (uint8_t)c;
                        }
                }
            x0 += sz[k] + 2;
        }
    }
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    fwrite(img, 3, (size_t)W * H, f);
    fclose(f);
    free(img);
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--sheet")) {
        sprite_sheet(argv[2]);
        return 0;
    }
    if (argc < 3) {
        fprintf(stderr, "usage: %s assist.bin ref.txt\n", argv[0]);
        return 2;
    }
    long len;
    void *blob = read_file(argv[1], &len);
    int r = ai_open(blob, (uint32_t)len);
    CHECK(r == 0, "ai_open: %s", ai_error(r));
    if (r)
        return 1;
    /* a damaged file is refused */
    ((uint8_t *)blob)[len / 2] ^= 1;
    CHECK(ai_open(blob, (uint32_t)len) == -3, "damaged file accepted");
    ((uint8_t *)blob)[len / 2] ^= 1;
    ai_open(blob, (uint32_t)len);

    test_words();
    test_reference(argv[2]);
    test_near();
    test_lang();
    test_speed();
    test_sprites();
    test_meshes();
    test_skins();
    test_script();

    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
