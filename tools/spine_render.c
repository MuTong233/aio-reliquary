#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <spine/spine.h>
#include <spine/extension.h>

typedef struct {
    int w;
    int h;
    uint8_t *rgba; /* premultiplied RGBA8888 */
} raw_tex_t;

static raw_tex_t g_tex = {0};

void _spAtlasPage_createTexture(spAtlasPage *self, const char *path) {
    (void)path;
    self->rendererObject = &g_tex;
    if (self->width == 0) self->width = g_tex.w;
    if (self->height == 0) self->height = g_tex.h;
}

void _spAtlasPage_disposeTexture(spAtlasPage *self) {
    self->rendererObject = NULL;
}

char *_spUtil_readFile(const char *path, int *length) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (length) *length = 0;
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1U);
    if (!buf) {
        fclose(f);
        if (length) *length = 0;
        return NULL;
    }
    size_t got = fread(buf, 1U, (size_t)sz, f);
    buf[got] = '\0';
    fclose(f);
    if (length) *length = (int)got;
    return buf;
}

static inline float clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

static void sample_tex_bilinear(const raw_tex_t *tex, float u, float v,
                                float *or_, float *og, float *ob, float *oa) {
    float fx = clampf(u, 0.0f, 1.0f) * (float)(tex->w - 1);
    float fy = clampf(v, 0.0f, 1.0f) * (float)(tex->h - 1);
    int x0 = (int)floorf(fx);
    int y0 = (int)floorf(fy);
    int x1 = (x0 + 1 < tex->w) ? x0 + 1 : x0;
    int y1 = (y0 + 1 < tex->h) ? y0 + 1 : y0;
    float tx = fx - (float)x0;
    float ty = fy - (float)y0;

    const uint8_t *p00 = &tex->rgba[(y0 * tex->w + x0) * 4];
    const uint8_t *p10 = &tex->rgba[(y0 * tex->w + x1) * 4];
    const uint8_t *p01 = &tex->rgba[(y1 * tex->w + x0) * 4];
    const uint8_t *p11 = &tex->rgba[(y1 * tex->w + x1) * 4];

    float w00 = (1.0f - tx) * (1.0f - ty);
    float w10 = tx * (1.0f - ty);
    float w01 = (1.0f - tx) * ty;
    float w11 = tx * ty;

    *or_ = (p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11) / 255.0f;
    *og  = (p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11) / 255.0f;
    *ob  = (p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11) / 255.0f;
    *oa  = (p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11) / 255.0f;
}

static inline float edge_fn(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static void draw_tri(float *fb, int cw, int ch,
                     float x0, float y0, float u0, float v0,
                     float x1, float y1, float u1, float v1,
                     float x2, float y2, float u2, float v2,
                     float tr, float tg, float tb, float ta,
                     spBlendMode blend, const raw_tex_t *tex) {
    float area = edge_fn(x0, y0, x1, y1, x2, y2);
    if (fabsf(area) < 1e-4f) return;

    int min_x = (int)floorf(fminf(x0, fminf(x1, x2)));
    int max_x = (int)ceilf(fmaxf(x0, fmaxf(x1, x2)));
    int min_y = (int)floorf(fminf(y0, fminf(y1, y2)));
    int max_y = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= cw) max_x = cw - 1;
    if (max_y >= ch) max_y = ch - 1;

    float inv_area = 1.0f / area;
    for (int py = min_y; py <= max_y; py++) {
        float cy = (float)py + 0.5f;
        for (int px = min_x; px <= max_x; px++) {
            float cx = (float)px + 0.5f;
            float w0 = edge_fn(x1, y1, x2, y2, cx, cy) * inv_area;
            float w1 = edge_fn(x2, y2, x0, y0, cx, cy) * inv_area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;

            float u = w0 * u0 + w1 * u1 + w2 * u2;
            float v = w0 * v0 + w1 * v1 + w2 * v2;
            float sr, sg, sb, sa;
            sample_tex_bilinear(tex, u, v, &sr, &sg, &sb, &sa);

            sr *= tr * ta;
            sg *= tg * ta;
            sb *= tb * ta;
            sa *= ta;
            if (sa <= 1e-4f && sr <= 1e-4f && sg <= 1e-4f && sb <= 1e-4f) continue;

            float *dst = &fb[(py * cw + px) * 4];
            float dr = dst[0], dg = dst[1], db = dst[2], da = dst[3];
            if (blend == SP_BLEND_MODE_ADDITIVE) {
                dst[0] = clampf(dr + sr, 0.0f, 1.0f);
                dst[1] = clampf(dg + sg, 0.0f, 1.0f);
                dst[2] = clampf(db + sb, 0.0f, 1.0f);
                dst[3] = clampf(da + sa * (1.0f - da), 0.0f, 1.0f);
            } else if (blend == SP_BLEND_MODE_MULTIPLY) {
                dst[0] = clampf(sr * dr + dr * (1.0f - sa), 0.0f, 1.0f);
                dst[1] = clampf(sg * dg + dg * (1.0f - sa), 0.0f, 1.0f);
                dst[2] = clampf(sb * db + db * (1.0f - sa), 0.0f, 1.0f);
                dst[3] = clampf(sa + da * (1.0f - sa), 0.0f, 1.0f);
            } else if (blend == SP_BLEND_MODE_SCREEN) {
                dst[0] = clampf(sr + dr * (1.0f - sr), 0.0f, 1.0f);
                dst[1] = clampf(sg + dg * (1.0f - sg), 0.0f, 1.0f);
                dst[2] = clampf(sb + db * (1.0f - sb), 0.0f, 1.0f);
                dst[3] = clampf(sa + da * (1.0f - sa), 0.0f, 1.0f);
            } else {
                float inv = 1.0f - sa;
                dst[0] = sr + dr * inv;
                dst[1] = sg + dg * inv;
                dst[2] = sb + db * inv;
                dst[3] = sa + da * inv;
            }
        }
    }
}

static void render_skeleton(spSkeleton *skel, spSkeletonClipping *clipper,
                            float *fb, int cw, int ch,
                            float scale, float off_x, float off_y,
                            float *min_wx, float *max_wx, float *min_wy, float *max_wy) {
    static float world_verts[4096];
    static const unsigned short quad_tris[6] = {0, 1, 2, 2, 3, 0};

    for (int i = 0; i < skel->slotsCount; i++) {
        spSlot *slot = skel->drawOrder[i];
        spAttachment *att = slot->attachment;
        if (!att) {
            spSkeletonClipping_clipEnd(clipper, slot);
            continue;
        }

        if (att->type == SP_ATTACHMENT_CLIPPING) {
            spSkeletonClipping_clipStart(clipper, slot, (spClippingAttachment *)att);
            continue;
        }

        const float *verts = NULL;
        int verts_len = 0;
        const float *uvs = NULL;
        const unsigned short *tris = NULL;
        int tris_cnt = 0;
        float ar = 1.0f, ag = 1.0f, ab = 1.0f, aa = 1.0f;

        if (att->type == SP_ATTACHMENT_REGION) {
            spRegionAttachment *reg = (spRegionAttachment *)att;
            spRegionAttachment_computeWorldVertices(reg, slot->bone, world_verts, 0, 2);
            verts = world_verts;
            verts_len = 8;
            uvs = reg->uvs;
            tris = quad_tris;
            tris_cnt = 6;
            ar = reg->color.r; ag = reg->color.g; ab = reg->color.b; aa = reg->color.a;
        } else if (att->type == SP_ATTACHMENT_MESH) {
            spMeshAttachment *mesh = (spMeshAttachment *)att;
            if (mesh->super.worldVerticesLength > (int)(sizeof(world_verts) / sizeof(world_verts[0]))) {
                spSkeletonClipping_clipEnd(clipper, slot);
                continue;
            }
            spVertexAttachment_computeWorldVertices(SUPER(mesh), slot, 0,
                                                    mesh->super.worldVerticesLength,
                                                    world_verts, 0, 2);
            verts = world_verts;
            verts_len = mesh->super.worldVerticesLength;
            uvs = mesh->uvs;
            tris = mesh->triangles;
            tris_cnt = mesh->trianglesCount;
            ar = mesh->color.r; ag = mesh->color.g; ab = mesh->color.b; aa = mesh->color.a;
        } else {
            spSkeletonClipping_clipEnd(clipper, slot);
            continue;
        }

        for (int vi = 0; vi + 1 < verts_len; vi += 2) {
            float wx = verts[vi];
            float wy = verts[vi + 1];
            if (wx < *min_wx) *min_wx = wx;
            if (wx > *max_wx) *max_wx = wx;
            if (wy < *min_wy) *min_wy = wy;
            if (wy > *max_wy) *max_wy = wy;
        }

        float tr = skel->color.r * slot->color.r * ar;
        float tg = skel->color.g * slot->color.g * ag;
        float tb = skel->color.b * slot->color.b * ab;
        float ta = skel->color.a * slot->color.a * aa;

        if (fb && ta > 1e-4f) {
            const float *d_verts = verts;
            const float *d_uvs = uvs;
            const unsigned short *d_tris = tris;
            int d_tris_cnt = tris_cnt;

            if (spSkeletonClipping_isClipping(clipper)) {
                spSkeletonClipping_clipTriangles(clipper, (float *)verts, verts_len,
                                                 (unsigned short *)tris, tris_cnt,
                                                 (float *)uvs, 2);
                d_verts = clipper->clippedVertices->items;
                d_uvs = clipper->clippedUVs->items;
                d_tris = clipper->clippedTriangles->items;
                d_tris_cnt = clipper->clippedTriangles->size;
            }

            for (int t = 0; t + 2 < d_tris_cnt; t += 3) {
                int i0 = d_tris[t] * 2;
                int i1 = d_tris[t + 1] * 2;
                int i2 = d_tris[t + 2] * 2;
                float sx0 = off_x + d_verts[i0] * scale;
                float sy0 = (float)ch - off_y - d_verts[i0 + 1] * scale;
                float sx1 = off_x + d_verts[i1] * scale;
                float sy1 = (float)ch - off_y - d_verts[i1 + 1] * scale;
                float sx2 = off_x + d_verts[i2] * scale;
                float sy2 = (float)ch - off_y - d_verts[i2 + 1] * scale;

                draw_tri(fb, cw, ch,
                         sx0, sy0, d_uvs[i0], d_uvs[i0 + 1],
                         sx1, sy1, d_uvs[i1], d_uvs[i1 + 1],
                         sx2, sy2, d_uvs[i2], d_uvs[i2 + 1],
                         tr, tg, tb, ta,
                         slot->data->blendMode, &g_tex);
            }
        }

        spSkeletonClipping_clipEnd(clipper, slot);
    }
    spSkeletonClipping_clipEnd2(clipper);
}

int main(int argc, char **argv) {
    if (argc < 7) {
        fprintf(stderr, "Usage: %s <atlas> <skel> <raw_rgba> <tex_w> <tex_h> --inspect | <out_dir> <cw> <ch> <scale> <off_x> <off_y> <anim:N>...\n", argv[0]);
        return 1;
    }

    const char *atlas_path = argv[1];
    const char *skel_path = argv[2];
    const char *rgba_path = argv[3];
    g_tex.w = atoi(argv[4]);
    g_tex.h = atoi(argv[5]);

    size_t tex_bytes = (size_t)g_tex.w * (size_t)g_tex.h * 4U;
    g_tex.rgba = (uint8_t *)malloc(tex_bytes);
    FILE *tf = fopen(rgba_path, "rb");
    if (!tf || fread(g_tex.rgba, 1U, tex_bytes, tf) != tex_bytes) {
        fprintf(stderr, "Failed to read raw RGBA %s\n", rgba_path);
        return 1;
    }
    fclose(tf);

    spAtlas *atlas = spAtlas_createFromFile(atlas_path, NULL);
    spSkeletonBinary *bin = spSkeletonBinary_create(atlas);
    spSkeletonData *sdata = spSkeletonBinary_readSkeletonDataFile(bin, skel_path);
    if (!sdata) {
        fprintf(stderr, "Failed to load skeleton: %s\n", bin->error ? bin->error : "?");
        return 1;
    }

    spSkeleton *skel = spSkeleton_create(sdata);
    spAnimationStateData *adata = spAnimationStateData_create(sdata);
    spAnimationState *astate = spAnimationState_create(adata);
    spSkeletonClipping *clipper = spSkeletonClipping_create();

    if (strcmp(argv[6], "--inspect") == 0) {
        printf("Animations (%d):\n", sdata->animationsCount);
        for (int a = 0; a < sdata->animationsCount; a++) {
            spAnimation *anim = sdata->animations[a];
            spSkeleton_setToSetupPose(skel);
            spAnimationState_setAnimation(astate, 0, anim, 1);
            float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
            int steps = 20;
            for (int k = 0; k < steps; k++) {
                float dt = (k == 0) ? 0.0f : (anim->duration / (float)steps);
                spAnimationState_update(astate, dt);
                spAnimationState_apply(astate, skel);
                spSkeleton_updateWorldTransform(skel);
                render_skeleton(skel, clipper, NULL, 0, 0, 1.0f, 0.0f, 0.0f, &minx, &maxx, &miny, &maxy);
            }
            printf("  %-14s dur=%.3fs  x=[%.1f, %.1f] y=[%.1f, %.1f]\n",
                   anim->name, anim->duration, minx, maxx, miny, maxy);
        }
        return 0;
    }

    if (argc < 13) {
        fprintf(stderr, "Missing render args\n");
        return 1;
    }

    const char *out_dir = argv[6];
    int cw = atoi(argv[7]);
    int ch = atoi(argv[8]);
    float scale = (float)atof(argv[9]);
    float off_x = (float)atof(argv[10]);
    float off_y = (float)atof(argv[11]);

    float *fb = (float *)malloc((size_t)cw * (size_t)ch * 4U * sizeof(float));
    uint8_t *out_rgba = (uint8_t *)malloc((size_t)cw * (size_t)ch * 4U);

    for (int argi = 12; argi < argc; argi++) {
        char spec[64];
        snprintf(spec, sizeof(spec), "%s", argv[argi]);
        char *colon = strchr(spec, ':');
        if (!colon) continue;
        *colon = '\0';
        const char *anim_name = spec;
        int nframes = atoi(colon + 1);

        spAnimation *anim = spSkeletonData_findAnimation(sdata, anim_name);
        if (!anim) {
            fprintf(stderr, "Animation not found: %s\n", anim_name);
            return 1;
        }

        spSkeleton_setToSetupPose(skel);
        spAnimationState_setAnimation(astate, 0, anim, 1);

        float dt = (nframes > 0 && anim->duration > 0.0f) ? (anim->duration / (float)nframes) : 0.1f;
        for (int f = 0; f < nframes; f++) {
            spAnimationState_update(astate, (f == 0) ? 0.0f : dt);
            spAnimationState_apply(astate, skel);
            spSkeleton_updateWorldTransform(skel);

            memset(fb, 0, (size_t)cw * (size_t)ch * 4U * sizeof(float));
            float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
            render_skeleton(skel, clipper, fb, cw, ch, scale, off_x, off_y, &minx, &maxx, &miny, &maxy);

            size_t n_px = (size_t)cw * (size_t)ch;
            for (size_t p = 0; p < n_px; p++) {
                float r = fb[p * 4 + 0];
                float g = fb[p * 4 + 1];
                float b = fb[p * 4 + 2];
                float a = fb[p * 4 + 3];
                if (a > 1e-4f) {
                    r = clampf(r / a, 0.0f, 1.0f);
                    g = clampf(g / a, 0.0f, 1.0f);
                    b = clampf(b / a, 0.0f, 1.0f);
                } else {
                    r = g = b = 0.0f;
                }
                out_rgba[p * 4 + 0] = (uint8_t)lroundf(r * 255.0f);
                out_rgba[p * 4 + 1] = (uint8_t)lroundf(g * 255.0f);
                out_rgba[p * 4 + 2] = (uint8_t)lroundf(b * 255.0f);
                out_rgba[p * 4 + 3] = (uint8_t)lroundf(clampf(a, 0.0f, 1.0f) * 255.0f);
            }

            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s_%02d.rgba", out_dir, anim_name, f);
            FILE *of = fopen(fpath, "wb");
            fwrite(out_rgba, 1U, n_px * 4U, of);
            fclose(of);
        }
        printf("Rendered %s: %d frames (dur=%.3fs, step=%.0fms)\n",
               anim_name, nframes, anim->duration, dt * 1000.0f);
    }

    free(out_rgba);
    free(fb);
    spSkeletonClipping_dispose(clipper);
    spAnimationState_dispose(astate);
    spAnimationStateData_dispose(adata);
    spSkeleton_dispose(skel);
    spSkeletonData_dispose(sdata);
    spSkeletonBinary_dispose(bin);
    spAtlas_dispose(atlas);
    free(g_tex.rgba);
    return 0;
}
