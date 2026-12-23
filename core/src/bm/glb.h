/*
 * A glTF binary (.glb) becomes a model of the MESH section (the files of
 * the image-to-3D services, or any .glb): the meshes of the scene with
 * their node transforms, the positions welded, the faces wound as the
 * console shows them (clockwise from the side that shows: glTF's z
 * changes sign), the base colour texture decoded (PNG or JPEG) and
 * shrunk to the sprite sheet, the model framed (feet at y = 0, a given
 * height) and reduced (decimate.c). Plain C, kernel and PC; the same
 * conversion as core/tools/meshy2mesh.py.
 */
#ifndef GLB_H
#define GLB_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    float height;               /* the model's height in blocks (0: as it is) */
    int max_faces;              /* reduce to at most this many triangles (0: no) */
    int sheet;                  /* the texture's side on the sheet (256) */
    int format_limit;           /* 1: only the format's limits (65535 vertices and triangles), refused with a message; 0: 4096 / 16384, reduced */
    int keep_parts;             /* 1: keep separate .glb mesh nodes unwelded as distinct parts; 0: weld all touching nodes */
} glb_opts_t;

typedef struct {
    uint8_t *record;            /* the model record (name16, counts, vertices, faces): textured if there is a texture */
    size_t record_len;
    uint8_t *flat;              /* the same faces with colours sampled from the texture; NULL without a texture */
    size_t flat_len;
    uint8_t *texture;           /* sheet x sheet RGBA, or NULL */
    int nv, nf;                 /* of the record */
    int textured;
    int sheet;                  /* the side of the texture (0 without one) */
} glb_model_t;

/* 0, or -1 with err. glb_model_free(out) after. */
int glb_to_model(const uint8_t *glb, size_t len, const char *name, const glb_opts_t *opts, glb_model_t *out,
                 char *err, size_t errlen);
void glb_model_free(glb_model_t *m);

/* The records and the sheet texture of a mesh (decimate.h's arrays, the
 * texture corners in sheet pixels x 8 of a side x side sheet) with its
 * texture `tex` (w x h RGBA, or NULL): 0, or -1 without memory. For the
 * other makers of models (cutout.c). */
struct dec_mesh;
int glb_pack(const char *name, const struct dec_mesh *m, const uint8_t *tex, int tw, int th, int side, glb_model_t *out);

#endif
