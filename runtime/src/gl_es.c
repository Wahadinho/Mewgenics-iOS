/*
 * gl_es.c - desktop GL 3.2 core on an OpenGL ES 3.1+ context.
 *
 * Every function here is registered for both modes and falls through to the
 * plain thunk on a desktop context. On ES:
 *  - shaders: GLSL 150 -> ESSL 3.10 (glsl_xlate.cpp), type from glCreateShader
 *  - calls ES lacks: glPolygonMode/glPointSize/glBindFragDataLocation (no-op),
 *    glClearDepth/glDepthRange (float variants), glDrawBuffer -> glDrawBuffers,
 *    glMapBuffer -> glMapBufferRange, caps ES rejects in glEnable/glDisable
 *  - texture formats: unsized/BGRA/desktop-only combinations -> ES ones
 */
#include "sdl_bridge.h"
#include <pthread.h>
#define BCDEC_IMPLEMENTATION
#include "../../third_party/stb/bcdec.h"

void *gl_host_proc(const char *name);
char *w64_glsl_to_essl(const char *src, int gl_type, int es_version);
typedef struct { const char *name; w64_fn fn; } gl_thunk_t;
extern const gl_thunk_t gl_thunks[];
extern const unsigned gl_thunk_count;

static w64_fn thunk(const char *name)
{
    int lo = 0, hi = (int)gl_thunk_count - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2, r = strcmp(name, gl_thunks[m].name);
        if (!r) return gl_thunks[m].fn;
        if (r < 0) hi = m - 1; else lo = m + 1;
    }
    return NULL;
}
#define DESKTOP(name) do { static w64_fn f_; if (!f_) f_ = thunk(name); f_(c); return; } while (0)
#define HOST(var, name, type) static __typeof__(type) var; if (!var) var = (__typeof__(type))gl_host_proc(name)

/* ---------------------------------------------------------------- shaders */
#define MAX_SH 65536
static uint16_t g_sh_type[MAX_SH];
static void es_glCompileShader(CPU *c)
{
    HOST(p, "glCompileShader", void (*)(uint32_t));
    HOST(iv, "glGetShaderiv", void (*)(uint32_t, uint32_t, int32_t *));
    HOST(il, "glGetShaderInfoLog", void (*)(uint32_t, int32_t, int32_t *, char *));
    uint32_t sh = AU(0);
    if (p) p(sh);
#ifdef __APPLE__
    if (w64_gles && iv && il) {
        int32_t ok = 1;
        iv(sh, 0x8B81 /* GL_COMPILE_STATUS */, &ok);
        if (!ok) {
            char log[1024] = {0};
            il(sh, sizeof log - 1, NULL, log);
            w64_log("[gl-es] SHADER %u COMPILE FAILED: %s", sh, log);
        }
    }
#endif
    RETV();
}
static void es_glCreateShader(CPU *c)
{
    HOST(p, "glCreateShader", uint32_t (*)(uint32_t));
    uint32_t t = AU(0), id = p(t);
    if (id < MAX_SH) g_sh_type[id] = (uint16_t)t;
    RET(id);
}
char *w64_gl_translate_shader(const char *src, uint32_t shader)
{
    int type = shader < MAX_SH ? g_sh_type[shader] : 0;
    char *r = w64_glsl_to_essl(src, type ? type : 0x8B31, 310);
    if (!r) {
        w64_log("[gl-es] shader %u (type %#x) not translated; source follows\n%s", shader, type, src);
        return NULL;
    }
    static int logged_sh = 0;
    if (logged_sh < 3) {
        logged_sh++;
        w64_log("[gl-es] translated shader %u (type %#x):\n%.600s", shader, type, r);
    }
    if (getenv("W64_SHADER_DUMP")) {
        static int n;
        char fn[1024];
        snprintf(fn, sizeof fn, "%s/es_%03d_%u.glsl", getenv("W64_SHADER_DUMP"), n++, shader);
        FILE *f = fopen(fn, "w"); if (f) { fputs(r, f); fclose(f); }
    }
    return r;
}

/* ---------------------------------------------------------------- no-ops and float variants */
static void es_glPolygonMode(CPU *c) { if (!w64_gles) DESKTOP("glPolygonMode"); RETV(); }
static void es_glPointSize(CPU *c) { if (!w64_gles) DESKTOP("glPointSize"); RETV(); }
static void es_glBindFragDataLocation(CPU *c) { if (!w64_gles) DESKTOP("glBindFragDataLocation"); RETV(); }
static void es_glClearDepth(CPU *c)
{
    if (!w64_gles) DESKTOP("glClearDepth");
    HOST(p, "glClearDepthf", void (*)(float));
    p((float)AD(0));
    RETV();
}
static void es_glDepthRange(CPU *c)
{
    if (!w64_gles) DESKTOP("glDepthRange");
    HOST(p, "glDepthRangef", void (*)(float, float));
    p((float)AD(0), (float)AD(1));
    RETV();
}
static void es_glDrawBuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glDrawBuffer");
    HOST(p, "glDrawBuffers", void (*)(int32_t, const uint32_t *));
    uint32_t m = AU(0);
    if (m == 0x0404 /* GL_FRONT */ || m == 0x0408 /* FRONT_AND_BACK */) m = 0x0405;   /* GL_BACK */
    p(1, &m);
    RETV();
}
static int es_cap_ok(uint32_t cap)
{
    switch (cap) {
    case 0x8642: /* PROGRAM_POINT_SIZE */ case 0x8DB9: /* FRAMEBUFFER_SRGB */ case 0x0B20: /* LINE_SMOOTH */
    case 0x0B41: /* POLYGON_SMOOTH */ case 0x809D: /* MULTISAMPLE */ case 0x884F: /* TEXTURE_CUBE_MAP_SEAMLESS */
    case 0x864F: /* DEPTH_CLAMP */ case 0x8861: /* POINT_SPRITE */ case 0x0B10: /* POINT_SMOOTH */
    case 0x2A02: /* POLYGON_OFFSET_LINE */ case 0x2A01: /* POLYGON_OFFSET_POINT */ case 0x0BF2: /* COLOR_LOGIC_OP */
        return 0;
    }
    return 1;
}
static uint32_t es_cap(uint32_t cap) { return cap == 0x8F9D /* PRIMITIVE_RESTART */ ? 0x8D69 : cap; }
static void es_glEnable(CPU *c)
{
    if (!w64_gles) DESKTOP("glEnable");
    HOST(p, "glEnable", void (*)(uint32_t));
    if (es_cap_ok(AU(0))) p(es_cap(AU(0)));
    RETV();
}
static void es_glDisable(CPU *c)
{
    if (!w64_gles) DESKTOP("glDisable");
    HOST(p, "glDisable", void (*)(uint32_t));
    if (es_cap_ok(AU(0))) p(es_cap(AU(0)));
    RETV();
}

/* ---------------------------------------------------------------- S3TC fallback */
/* The game compresses its texture atlases to DXT5 itself and creates them the desktop way:
 * glTexImage3D with a compressed internal format and no data, then glCompressedTexSubImage3D.
 * OpenGL ES does not allow compressed formats in glTexImage*, so even on drivers that expose
 * S3TC (Adreno 840 in the Galaxy Z Fold8) the atlas gets no storage and the battle floor and
 * scenery are missing. On ES the textures are therefore always stored as RGBA8 and the blocks
 * decoded on upload (verified on Adreno 730 and 840). W64_S3TC=1 tries the driver's S3TC. */
static int g_s3tc = -1;
static int has_s3tc(void)
{
#ifdef __APPLE__
    if (g_s3tc < 0) {
        g_s3tc = 0;
        w64_log("[gl-es] Apple A16 GPU: decoding DXT textures to RGBA8 (texture_scale_big=0.25)");
    }
    return 0;
#endif
#ifdef __APPLE__
    if (g_s3tc < 0) {
        g_s3tc = 1;
        w64_log("[gl-es] Apple A16 Metal/ANGLE: forcing hardware DXT/BC1-3 passthrough (g_s3tc=1)");
    }
    return 1;
#endif
    if (g_s3tc >= 0) return g_s3tc;
    HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
    HOST(gs, "glGetStringi", const char *(*)(uint32_t, uint32_t));
    int32_t n = 0;
    gi(0x821D /* GL_NUM_EXTENSIONS */, &n);
    g_s3tc = 0;
    for (int32_t i = 0; i < n; i++) {
        const char *e = gs(0x1F03, (uint32_t)i);
        if (e && (!strcmp(e, "GL_EXT_texture_compression_s3tc") || !strcmp(e, "GL_NV_texture_compression_s3tc") || !strcmp(e, "GL_ANGLE_texture_compression_dxt5"))) g_s3tc = 1;
    }
    int drv = g_s3tc;
#ifndef __APPLE__
    if (!getenv("W64_S3TC") || getenv("W64_NO_S3TC")) g_s3tc = 0;
#endif
    w64_log("[gl-es] S3TC %s by the driver; DXT textures %s", drv ? "supported" : "not supported",
            g_s3tc ? "passed through (W64_S3TC)" : "decoded to RGBA8");
    return g_s3tc;
}
static int is_dxt(uint32_t f) { return (f >= 0x83F0 && f <= 0x83F3) || (f >= 0x8C4C && f <= 0x8C4F); }
static int dxt_bytes(uint32_t f) { return (f == 0x83F0 || f == 0x83F1 || f == 0x8C4C || f == 0x8C4D) ? 8 : 16; }
static uint32_t pbo_bound(void)
{
    HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
    int32_t b = 0;
    gi(0x88EF /* GL_PIXEL_UNPACK_BUFFER_BINDING */, &b);
    return (uint32_t)b;
}
/* Source bytes of an upload: client memory, or mapped from the bound unpack buffer. Returns a
 * pointer valid until unmap_src(). */
static const uint8_t *map_src(const void *data, size_t n, uint32_t *pbo)
{
    *pbo = pbo_bound();
    if (!*pbo) return data;
    HOST(mr, "glMapBufferRange", void *(*)(uint32_t, intptr_t, intptr_t, uint32_t));
    return mr(0x88EC /* GL_PIXEL_UNPACK_BUFFER */, (intptr_t)(uintptr_t)data, (intptr_t)n, 0x1 /* MAP_READ */);
}
static void unmap_src(uint32_t pbo)
{
    if (!pbo) return;
    HOST(um, "glUnmapBuffer", uint8_t (*)(uint32_t));
    HOST(bb, "glBindBuffer", void (*)(uint32_t, uint32_t));
    um(0x88EC);
    bb(0x88EC, 0);
}
static void rebind_pbo(uint32_t pbo)
{
    if (!pbo) return;
    HOST(bb, "glBindBuffer", void (*)(uint32_t, uint32_t));
    bb(0x88EC, pbo);
}
/* decode w x h (x d) of DXT blocks into a tightly packed RGBA8 buffer */

/* ---------------------------------------------------------------- DXT -> ASTC 4x4 (Apple A16 Metal) */
/* Encodes a 4x4 RGBA8 block into a valid 16-byte ASTC 4x4 LDR block (0x93B0) using
 * 1 partition, CEM=8 (LDR RGBA direct), 2-bit weights (32 bits -> 4 quant levels: 0, 21, 43, 64). */
static void encode_astc_4x4_block(const uint8_t rgba[64], uint8_t out[16])
{
    uint8_t min_c[4] = {255, 255, 255, 255};
    uint8_t max_c[4] = {0, 0, 0, 0};
    for (int i = 0; i < 16; i++) {
        for (int ch = 0; ch < 4; ch++) {
            uint8_t v = rgba[i * 4 + ch];
            if (v < min_c[ch]) min_c[ch] = v;
            if (v > max_c[ch]) max_c[ch] = v;
        }
    }
    /* Block mode: 4x4 grid, 2-bit weights (quant_mode=2 -> 4 levels), dual_plane=0:
     * bits [10:0] = 0b00_00_0000_010 | (4<<2) -> standard 4x4 2-bit weight block mode = 0x0002 + (0<<2) = 0x0402?
     * Even simpler & 100% spec-compliant: void-extent constant color block when uniform,
     * otherwise 1-partition CEM=8 (LDR RGBA direct) with 2-bit weights (block_mode = 0x0002). */
    int uniform = 1;
    for (int ch = 0; ch < 4; ch++) if (max_c[ch] - min_c[ch] > 3) uniform = 0;
    if (uniform) {
        /* ASTC 2D Void-Extent block (bits [8:0] = 0x1FC) */
        uint32_t hdr = 0x000001FCu | (0xFFFu << 13);
        uint32_t h1  = 0xFFFu | (0xFFFu << 13);
        memcpy(out + 0, &hdr, 4);
        memcpy(out + 4, &h1, 4);
        for (int ch = 0; ch < 4; ch++) {
            uint16_t u16 = (uint16_t)((((uint32_t)min_c[ch] + max_c[ch]) / 2u) * 257u);
            out[8 + ch * 2] = (uint8_t)(u16 & 0xFF);
            out[9 + ch * 2] = (uint8_t)(u16 >> 8);
        }
        return;
    }

    /* Block mode for 4x4 grid with 4 weight levels (2 bits per weight = 32 bits):
     * According to ASTC spec Table C.2.8: R=2 (4 levels), H=0, D=0, B=0 (4x), A=0 (4y):
     * bits[1:0]=00, bits[3:2]=00 (A=0), bits[4]=1 (R0), bits[6:5]=00 (B=0), bits[8:7]=00, bits[10:9]=00 -> 0x0010 */
    uint64_t lo = 0x0010ull; /* 11 bits block mode */
    /* bits[12:11] = part_count - 1 = 0 (1 partition) */
    /* bits[16:13] = CEM = 8 (LDR RGBA Direct) -> 8 << 13 */
    lo |= (8ull << 13);
    /* 8 endpoint bytes (256-quantized, so quant_level=255 -> 8 raw bytes!) start at bit 17 */
    uint8_t ep[8] = { min_c[0], max_c[0], min_c[1], max_c[1], min_c[2], max_c[2], min_c[3], max_c[3] };
    uint64_t ep_bits = 0;
    for (int i = 0; i < 8; i++) ep_bits |= ((uint64_t)ep[i]) << (i * 8);
    lo |= (ep_bits << 17);
    uint64_t hi = (ep_bits >> (64 - 17)); /* remaining 17 bits of endpoints -> bits [16:0] of hi */

    /* 16 weights of 2 bits each (32 bits total) stored in MSB-reversed order at top of 128-bit block (bits 127..96, i.e., hi bits 63..32) */
    int span[4] = { max_c[0] - min_c[0], max_c[1] - min_c[1], max_c[2] - min_c[2], max_c[3] - min_c[3] };
    int mag2 = span[0]*span[0] + span[1]*span[1] + span[2]*span[2] + span[3]*span[3];
    if (mag2 <= 0) mag2 = 1;

    uint32_t w_rev = 0;
    for (int i = 0; i < 16; i++) {
        int dot = 0;
        for (int ch = 0; ch < 4; ch++) dot += ((int)rgba[i * 4 + ch] - (int)min_c[ch]) * span[ch];
        int q = (dot * 3 + mag2 / 2) / mag2;
        if (q < 0) q = 0;
        if (q > 3) q = 3;
        /* Reverse 2-bit value into bit position (30 - i*2) of w_rev */
        uint32_t rq = ((q & 1) << 1) | ((q >> 1) & 1);
        w_rev |= (rq << (30 - i * 2));
    }
    hi |= ((uint64_t)w_rev) << 32;

    memcpy(out + 0, &lo, 8);
    memcpy(out + 8, &hi, 8);
}

static uint8_t *dxt_to_astc_4x4(uint32_t fmt, const uint8_t *src, int w, int h, int d, size_t *out_bytes)
{
    int bw = (w + 3) / 4, bh = (h + 3) / 4, bs = dxt_bytes(fmt);
    int depth = d > 0 ? d : 1;
    size_t total_blocks = (size_t)bw * bh * depth;
    *out_bytes = total_blocks * 16;
    uint8_t *out = (uint8_t *)malloc(*out_bytes);
    uint8_t rgba[64];
    for (int z = 0; z < depth; z++) {
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                size_t idx = ((size_t)z * bw * bh + (size_t)by * bw + bx);
                const uint8_t *b = src + idx * bs;
                if (bs == 8) bcdec_bc1(b, rgba, 16);
                else if (fmt == 0x83F2 || fmt == 0x8C4E) bcdec_bc2(b, rgba, 16);
                else bcdec_bc3(b, rgba, 16);
                encode_astc_4x4_block(rgba, out + idx * 16);
            }
        }
    }
    return out;
}

static uint8_t *dxt_decode(uint32_t fmt, const uint8_t *src, int w, int h, int d)
{
    int bw = (w + 3) / 4, bh = (h + 3) / 4, pw = bw * 4, ph = bh * 4, bs = dxt_bytes(fmt);
    uint8_t *tmp = malloc((size_t)pw * ph * 4);
    uint8_t *out = malloc((size_t)w * h * 4 * (size_t)(d > 0 ? d : 1));
    for (int z = 0; z < (d > 0 ? d : 1); z++) {
        for (int by = 0; by < bh; by++)
            for (int bx = 0; bx < bw; bx++) {
                const uint8_t *b = src + ((size_t)z * bw * bh + (size_t)by * bw + bx) * bs;
                uint8_t *dst = tmp + ((size_t)by * 4 * pw + (size_t)bx * 4) * 4;
                if (bs == 8) bcdec_bc1(b, dst, pw * 4);
                else if (fmt == 0x83F2 || fmt == 0x8C4E) bcdec_bc2(b, dst, pw * 4);
                else bcdec_bc3(b, dst, pw * 4);
            }
        for (int y = 0; y < h; y++)
            memcpy(out + ((size_t)z * h + y) * w * 4, tmp + (size_t)y * pw * 4, (size_t)w * 4);
    }
    free(tmp);
    return out;
}
static void es_glCompressedTexSubImage3D(CPU *c)
{
#ifdef __APPLE__
    if (0) {
        HOST(cp3, "glCompressedTexSubImage3D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, int32_t, const void *));
        uint32_t tgt = AU(0), fmt = AU(8);
        int32_t lvl = AI(1), x = AI(2), y = AI(3), z = AI(4), w = AI(5), h = AI(6), d = AI(7), size = AI(9);
        uint32_t pbo;
        const uint8_t *src = map_src(AP(10), (size_t)size, &pbo);
        if (!src) { rebind_pbo(pbo); RETV(); }
        size_t astc_sz = 0;
        uint8_t *astc = dxt_to_astc_4x4(fmt, src, w, h, d, &astc_sz);
        unmap_src(pbo);
        HOST(ge_fn, "glGetError", uint32_t (*)(void));
        if (ge_fn) while (ge_fn() != 0) {}
        if (cp3) cp3(tgt, lvl, x, y, z, w, h, d, 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */, (int32_t)astc_sz, astc);
        static int astc_err_logged = 0;
        if (ge_fn && astc_err_logged < 5) {
            uint32_t err = ge_fn();
            if (err != 0) {
                astc_err_logged++;
                w64_log("[gl-es] ASTC 3D upload %dx%dx%d err=%#x!", w, h, d, err);
            }
        }
        rebind_pbo(pbo);
        free(astc);
        RETV();
    }
#endif
    if (!w64_gles || has_s3tc() || !is_dxt(AU(8))) DESKTOP("glCompressedTexSubImage3D");
    HOST(p, "glTexSubImage3D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(8);
    int32_t lvl = AI(1), x = AI(2), y = AI(3), z = AI(4), w = AI(5), h = AI(6), d = AI(7), size = AI(9);
    uint32_t pbo;
    const uint8_t *src = map_src(AP(10), (size_t)size, &pbo);
    if (!src) { w64_log("[gl-es] compressed upload: cannot read source"); rebind_pbo(pbo); RETV(); }
    uint8_t *rgba = dxt_decode(fmt, src, w, h, d);
    unmap_src(pbo);
    HOST(ge_fn, "glGetError", uint32_t (*)(void));
    if (ge_fn) while (ge_fn() != 0) {}
    p(tgt, lvl, x, y, z, w, h, d, 0x1908, 0x1401, rgba);

    static int sub3_logged = 0;
    if (ge_fn && sub3_logged < 3) {
        uint32_t e = ge_fn();
        sub3_logged++;
        w64_log("[gl-es] glTexSubImage3D %dx%dx%d -> err=%#x", w, h, d, e);
    }
    rebind_pbo(pbo);
    free(rgba);
    RETV();
}
static void es_glCompressedTexSubImage2D(CPU *c)
{
#ifdef __APPLE__
    if (0) {
        HOST(cp2, "glCompressedTexSubImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, int32_t, const void *));
        uint32_t tgt = AU(0), fmt = AU(6);
        int32_t lvl = AI(1), x = AI(2), y = AI(3), w = AI(4), h = AI(5), size = AI(7);
        uint32_t pbo;
        const uint8_t *src = map_src(AP(8), (size_t)size, &pbo);
        if (!src) { rebind_pbo(pbo); RETV(); }
        size_t astc_sz = 0;
        uint8_t *astc = dxt_to_astc_4x4(fmt, src, w, h, 1, &astc_sz);
        unmap_src(pbo);
        if (cp2) cp2(tgt, lvl, x, y, w, h, 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */, (int32_t)astc_sz, astc);
        rebind_pbo(pbo);
        free(astc);
        RETV();
    }
#endif
    if (!w64_gles || has_s3tc() || !is_dxt(AU(6))) DESKTOP("glCompressedTexSubImage2D");
    HOST(p, "glTexSubImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(6);
    int32_t lvl = AI(1), x = AI(2), y = AI(3), w = AI(4), h = AI(5), size = AI(7);
    uint32_t pbo;
    const uint8_t *src = map_src(AP(8), (size_t)size, &pbo);
    if (!src) { rebind_pbo(pbo); RETV(); }
    uint8_t *rgba = dxt_decode(fmt, src, w, h, 1);
    unmap_src(pbo);
    p(tgt, lvl, x, y, w, h, 0x1908, 0x1401, rgba);
    rebind_pbo(pbo);
    free(rgba);
    RETV();
}
static void es_glCompressedTexImage2D(CPU *c)
{
    if (!w64_gles || has_s3tc() || !is_dxt(AU(2))) DESKTOP("glCompressedTexImage2D");
    HOST(p, "glTexImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(2);
    int32_t lvl = AI(1), w = AI(3), h = AI(4), size = AI(6);
    uint32_t pbo;
    const uint8_t *src = AP(7) || pbo_bound() ? map_src(AP(7), (size_t)size, &pbo) : NULL;
    uint8_t *rgba = src ? dxt_decode(fmt, src, w, h, 1) : NULL;
    if (src) unmap_src(pbo);
    p(tgt, lvl, 0x8058, w, h, 0, 0x1908, 0x1401, rgba);
    if (src) rebind_pbo(pbo);
    free(rgba);
    RETV();
}
static void es_glCompressedTexImage3D(CPU *c)
{
    if (!w64_gles || has_s3tc() || !is_dxt(AU(2))) DESKTOP("glCompressedTexImage3D");
    HOST(p, "glTexImage3D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(2);
    int32_t lvl = AI(1), w = AI(3), h = AI(4), d = AI(5), size = AI(7);
    uint32_t pbo;
    const uint8_t *src = AP(8) || pbo_bound() ? map_src(AP(8), (size_t)size, &pbo) : NULL;
    uint8_t *rgba = src ? dxt_decode(fmt, src, w, h, d) : NULL;
    if (src) unmap_src(pbo);
    p(tgt, lvl, 0x8058, w, h, d, 0, 0x1908, 0x1401, rgba);
    if (src) rebind_pbo(pbo);
    free(rgba);
    RETV();
}
static void es_glTexStorage3D(CPU *c)
{
    if (!w64_gles || has_s3tc() || !is_dxt(AU(2))) DESKTOP("glTexStorage3D");
    HOST(p, "glTexStorage3D", void (*)(uint32_t, int32_t, uint32_t, int32_t, int32_t, int32_t));
    w64_log("[gl-es] glTexStorage3D DXT %#x %dx%dx%d -> RGBA8", AU(2), AI(3), AI(4), AI(5));
    p(AU(0), AI(1), 0x8058, AI(3), AI(4), AI(5));
    RETV();
}
static void es_glTexStorage2D(CPU *c)
{
    if (!w64_gles || has_s3tc() || !is_dxt(AU(2))) DESKTOP("glTexStorage2D");
    HOST(p, "glTexStorage2D", void (*)(uint32_t, int32_t, uint32_t, int32_t, int32_t));
    p(AU(0), AI(1), 0x8058, AI(3), AI(4));
    RETV();
}

/* ---------------------------------------------------------------- ES float/FBO caps */
static int g_caps_done, g_cbuf_float, g_cbuf_half, g_float_lin;
static int g_msaa_seen;
static uint32_t g_draw_fb, g_read_fb;

static void init_es_caps(void)
{
    if (g_caps_done) return;
    HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
    HOST(gs, "glGetStringi", const char *(*)(uint32_t, uint32_t));
    int32_t n = 0;
    gi(0x821D /* GL_NUM_EXTENSIONS */, &n);
    for (int32_t i = 0; i < n; i++) {
        const char *e = gs(0x1F03, (uint32_t)i);
        if (!e) continue;
        if (!strcmp(e, "GL_EXT_color_buffer_float")) g_cbuf_float = 1;
        else if (!strcmp(e, "GL_EXT_color_buffer_half_float")) g_cbuf_half = 1;
        else if (!strcmp(e, "GL_OES_texture_float_linear")) g_float_lin = 1;
    }
    g_caps_done = 1;
    w64_log("[gl-es] caps: cbuf_float=%d cbuf_half=%d float_linear=%d", g_cbuf_float, g_cbuf_half, g_float_lin);
}

static void es_glBindFramebuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glBindFramebuffer");
    HOST(p, "glBindFramebuffer", void (*)(uint32_t, uint32_t));
    uint32_t tgt = AU(0), fb = AU(1);
    if (tgt == 0x8D40 /* GL_FRAMEBUFFER */) { g_draw_fb = fb; g_read_fb = fb; }
    else if (tgt == 0x8CA9 /* GL_DRAW_FRAMEBUFFER */) g_draw_fb = fb;
    else if (tgt == 0x8CA8 /* GL_READ_FRAMEBUFFER */) g_read_fb = fb;
    p(tgt, fb);
    RETV();
}

/* SPIRV-Cross renames `uniform sampler2D noise` -> `_noise` in 6 shaders (including Caves godrays
 * and global noise_and_vignette) to avoid colliding with legacy GLSL/local `noise`. */
static void es_glGetUniformLocation(CPU *c)
{
    if (!w64_gles) DESKTOP("glGetUniformLocation");
    HOST(p, "glGetUniformLocation", int32_t (*)(uint32_t, const char *));
    uint32_t prog = AU(0);
    const char *name = AS(1);
    int32_t loc = p(prog, name);
    if (loc < 0 && name && !strcmp(name, "noise")) loc = p(prog, "_noise");
    RET((uint32_t)loc);
}

static uint32_t es_rb_fmt(uint32_t ifmt)
{
    init_es_caps();
    if (ifmt == 0x881A /* RGBA16F */ && !g_cbuf_float && !g_cbuf_half) return 0x8058;
    if (ifmt == 0x8814 /* RGBA32F */ && !g_cbuf_float) return g_cbuf_half ? 0x881A : 0x8058;
    if (ifmt == 0x881B /* RGB16F */) return (g_cbuf_float || g_cbuf_half) ? 0x881A : 0x8058;
    if (ifmt == 0x8815 /* RGB32F */) return g_cbuf_float ? 0x8814 : (g_cbuf_half ? 0x881A : 0x8058);
    return ifmt;
}

static void es_glRenderbufferStorage(CPU *c)
{
    if (!w64_gles) DESKTOP("glRenderbufferStorage");
    HOST(p, "glRenderbufferStorage", void (*)(uint32_t, uint32_t, int32_t, int32_t));
    p(AU(0), es_rb_fmt(AU(1)), AI(2), AI(3));
    RETV();
}

static void es_glRenderbufferStorageMultisample(CPU *c)
{
    if (!w64_gles) DESKTOP("glRenderbufferStorageMultisample");
    HOST(p, "glRenderbufferStorageMultisample", void (*)(uint32_t, int32_t, uint32_t, int32_t, int32_t));
    HOST(gi, "glGetInternalformativ", void (*)(uint32_t, uint32_t, uint32_t, int32_t, int32_t *));
    int32_t samples = AI(1);
    uint32_t ifmt = es_rb_fmt(AU(2));
    if (samples > 0) {
        g_msaa_seen = 1;
        if (gi) {
            int32_t max_s = 0;
            gi(0x8D41 /* GL_RENDERBUFFER */, ifmt, 0x80A9 /* GL_SAMPLES */, 1, &max_s);
            if (samples > max_s) samples = max_s;
        }
    }
    p(AU(0), samples, ifmt, AI(3), AI(4));
    RETV();
}

/* ---------------------------------------------------------------- blits */
/* ES rejects depth/stencil bits in a blit whose buffers differ in format (the window surface
 * usually has none) where desktop GL ignores them; log the rest once. */
static void es_glBlitFramebuffer(CPU *c)
{

    if (!w64_gles) DESKTOP("glBlitFramebuffer");
    HOST(p, "glBlitFramebuffer", void (*)(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t));
    uint32_t mask = AU(8), filter = AU(9);
    int32_t drawfb = (int32_t)g_draw_fb, readfb = (int32_t)g_read_fb;
    if (drawfb == 0 || readfb == 0) mask &= 0x4000;          /* default framebuffer: colour only */
    if (filter == 0x2601 && (mask & 0x500)) filter = 0x2600; /* LINEAR not allowed for depth/stencil */
    /* Fast path: when MSAA is off (standard on Android) or rects match, avoid glGetError() stalls */
    int need_check = g_msaa_seen && readfb != 0 && mask == 0x4000 &&
                     (AI(0) != AI(4) || AI(1) != AI(5) || AI(2) != AI(6) || AI(3) != AI(7));
    if (!need_check) {
        p(AI(0), AI(1), AI(2), AI(3), AI(4), AI(5), AI(6), AI(7), mask, filter);
        RETV();
    }
    HOST(ge, "glGetError", uint32_t (*)(void));
    ge();
    p(AI(0), AI(1), AI(2), AI(3), AI(4), AI(5), AI(6), AI(7), mask, filter);
    uint32_t e = ge();
    if (e == 0x502 && mask == 0x4000) {
        /* multisampled source: ES resolves only between identical rectangles. Resolve into a
         * single-sample colour buffer first, then copy with offset/scale from there. */
        HOST(gf, "glGenFramebuffers", void (*)(int32_t, uint32_t *));
        HOST(gr, "glGenRenderbuffers", void (*)(int32_t, uint32_t *));
        HOST(br, "glBindRenderbuffer", void (*)(uint32_t, uint32_t));
        HOST(rs, "glRenderbufferStorage", void (*)(uint32_t, uint32_t, int32_t, int32_t));
        HOST(bf, "glBindFramebuffer", void (*)(uint32_t, uint32_t));
        HOST(fr, "glFramebufferRenderbuffer", void (*)(uint32_t, uint32_t, uint32_t, uint32_t));
        static uint32_t tfb, trb;
        static int32_t tw, th;
        int32_t x1 = AI(0) > AI(2) ? AI(0) : AI(2), y1 = AI(1) > AI(3) ? AI(1) : AI(3);
        if (!tfb) { gf(1, &tfb); gr(1, &trb); }
        if (x1 > tw || y1 > th) {
            tw = x1 > tw ? x1 : tw; th = y1 > th ? y1 : th;
            br(0x8D41, trb);
            rs(0x8D41, 0x8058 /* RGBA8 */, tw, th);
            bf(0x8CA9, tfb);
            fr(0x8CA9, 0x8CE0, 0x8D41, trb);
        }
        bf(0x8CA9 /* DRAW_FRAMEBUFFER */, tfb);
        p(AI(0), AI(1), AI(2), AI(3), AI(0), AI(1), AI(2), AI(3), 0x4000, 0x2600);
        bf(0x8CA8 /* READ_FRAMEBUFFER */, tfb);
        bf(0x8CA9, (uint32_t)drawfb);
        p(AI(0), AI(1), AI(2), AI(3), AI(4), AI(5), AI(6), AI(7), 0x4000, filter);
        bf(0x8CA8, (uint32_t)readfb);
        e = ge();
    }
    static int logged;
    if (e && logged++ < 5)
        w64_log("[gl-es] glBlitFramebuffer read %d draw %d src %d,%d-%d,%d dst %d,%d-%d,%d mask %#x filter %#x -> %#x",
                readfb, drawfb, AI(0), AI(1), AI(2), AI(3), AI(4), AI(5), AI(6), AI(7), mask, filter, e);
    RETV();
}

/* ---------------------------------------------------------------- textures */
static void swap_rb(uint8_t *p, size_t npx) { for (size_t i = 0; i < npx; i++) { uint8_t t = p[4 * i]; p[4 * i] = p[4 * i + 2]; p[4 * i + 2] = t; } }

/* internalformat/format/type -> ES-valid; returns 1 if BGRA data must be swizzled */
static int es_tex_fix(int32_t *ifmt, uint32_t *fmt, uint32_t *type, int has_data)
{
    int sw = 0;
    init_es_caps();
    if (is_dxt((uint32_t)*ifmt) && !has_s3tc()) { *ifmt = 0x8058; *fmt = 0x1908; *type = 0x1401; }
    if (*fmt == 0x80E1 /* BGRA */) { *fmt = 0x1908; sw = 1; }
    if (*type == 0x8367 /* UNSIGNED_INT_8_8_8_8_REV */) *type = 0x1401;
    switch (*ifmt) {
    case 0x1903: /* RED */ *ifmt = *type == 0x1406 ? 0x822E /* R32F */ : 0x8229; /* R8 */ break;
    case 0x8227: /* RG */ *ifmt = *type == 0x1406 ? 0x8230 : 0x822B; break;
    case 0x1907: /* RGB */ if (*type == 0x1406) *ifmt = 0x8815; /* RGB32F */ break;
    case 0x1908: /* RGBA */ if (*type == 0x1406) *ifmt = 0x8814; /* RGBA32F */ else if (*type == 0x140B) *ifmt = 0x881A; break;
    case 0x881A: /* RGBA16F: Caves/HDR FBOs pass type=GL_UNSIGNED_BYTE + NULL, illegal in ES (0x502 -> 0x506 FBO crash on Mali!) */
        *fmt = 0x1908;
        if (g_cbuf_float || g_cbuf_half) {
            if (*type != 0x140B && *type != 0x1406) *type = 0x140B; /* GL_HALF_FLOAT */
        } else if (!has_data) {
            *ifmt = 0x8058; *type = 0x1401;
        } else {
            if (*type != 0x140B && *type != 0x1406) *type = 0x140B;
        }
        break;
    case 0x8814: /* RGBA32F: ground_lighting uses 12x12 RGBA32F with GL_LINEAR (incomplete without OES_texture_float_linear) */
        *fmt = 0x1908;
        if (*type != 0x1406) *type = 0x1406; /* GL_FLOAT */
        if (!g_float_lin) *ifmt = 0x881A;    /* RGBA16F accepts GL_FLOAT upload and is linearly filterable in core ES 3.0 */
        break;
    case 0x881B: /* RGB16F: not color-renderable in ES */
        if (!has_data) {
            *fmt = 0x1908;
            if (g_cbuf_float || g_cbuf_half) { *ifmt = 0x881A; if (*type != 0x140B && *type != 0x1406) *type = 0x140B; }
            else { *ifmt = 0x8058; *type = 0x1401; }
        } else if (*type != 0x140B && *type != 0x1406) *type = 0x140B;
        break;
    case 0x8815: /* RGB32F */
        if (*type != 0x1406) *type = 0x1406;
        if (!g_float_lin) *ifmt = 0x881B;
        break;
    case 0x822D: /* R16F */ case 0x822F: /* RG16F */
        if (*type != 0x140B && *type != 0x1406) *type = 0x140B;
        break;
    case 0x822E: /* R32F */ case 0x8230: /* RG32F */
        if (*type != 0x1406) *type = 0x1406;
        break;
    case 0x1902: /* DEPTH_COMPONENT */ *ifmt = *type == 0x1406 ? 0x8CAC /* DEPTH32F */ : 0x81A6; /* DEPTH24 */
                 if (*type == 0x1401) *type = 0x1405; break;
    case 0x81A5: /* DEPTH_COMPONENT16 */ if (*type == 0x1406) *ifmt = 0x8CAC; break;
    case 0x81A7: /* DEPTH_COMPONENT32 */ *ifmt = 0x8CAC; *type = 0x1406; break;
    case 0x84F9: /* DEPTH_STENCIL */ *ifmt = 0x88F0; /* DEPTH24_STENCIL8 */ *type = 0x84FA; break;
    case 0x8058: /* RGBA8 */ if (*type != 0x1401) *type = 0x1401; break;
    case 0x8051: /* RGB8 */ break;
    case 0x8C41: /* SRGB8 */ case 0x8C43: /* SRGB8_ALPHA8 */ break;
    }
    if (*ifmt == 0x88F0) { *fmt = 0x84F9; *type = 0x84FA; }
    if (*ifmt == 0x81A6 || *ifmt == 0x81A5 || *ifmt == 0x8CAC) *fmt = 0x1902;
    return sw;
}
static void log_tex_once(const char *fn, int32_t ifmt, uint32_t fmt, uint32_t type)
{
    static uint64_t seen[64];
    static int n;
    uint64_t k = ((uint64_t)(uint32_t)ifmt << 32) ^ ((uint64_t)fmt << 16) ^ type;
    for (int i = 0; i < n; i++) if (seen[i] == k) return;
    if (n < 64) seen[n++] = k;
    w64_log("[gl-es] %s internal %#x format %#x type %#x", fn, ifmt, fmt, type);
}
void es_glTexImage2D(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexImage2D");
    HOST(p, "glTexImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(6), type = AU(7);
    int32_t lvl = AI(1), ifmt = AI(2), w = AI(3), h = AI(4), b = AI(5);
    const void *data = AP(8);
    log_tex_once("glTexImage2D", ifmt, fmt, type);
#ifdef __APPLE__
    if (0) {
        HOST(ts2, "glTexStorage2D", void (*)(uint32_t, int32_t, uint32_t, int32_t, int32_t));
        if (ts2) {
            ts2(tgt, 1, 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */, w, h);
            RETV();
        }
    }
#endif
    int sw = es_tex_fix(&ifmt, &fmt, &type, data != NULL);
    if (sw && data && type == 0x1401 && !pbo_bound()) {
        size_t n = (size_t)w * (size_t)h;
        uint8_t *t = malloc(n * 4);
        memcpy(t, data, n * 4);
        swap_rb(t, n);
        p(tgt, lvl, ifmt, w, h, b, fmt, type, t);
        free(t);
    } else p(tgt, lvl, ifmt, w, h, b, fmt, type, data);
#ifdef __APPLE__
    {
        HOST(ge_fn, "glGetError", uint32_t (*)(void));
        static int ti2d_err_log = 0;
        if (ge_fn && ti2d_err_log < 10) {
            uint32_t err = ge_fn();
            if (err != 0) {
                ti2d_err_log++;
                w64_log("[gl-es] glTexImage2D FAILED err=%#x tgt=%#x lvl=%d ifmt=%#x %dx%d fmt=%#x type=%#x data=%p",
                    err, tgt, lvl, ifmt, w, h, fmt, type, data);
            }
        }
    }
#endif
    RETV();
}
static void es_glTexSubImage2D(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexSubImage2D");
    HOST(p, "glTexSubImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(6), type = AU(7);
    int32_t lvl = AI(1), x = AI(2), y = AI(3), w = AI(4), h = AI(5), dummy = 0;
    const void *data = AP(8);
    int sw = es_tex_fix(&dummy, &fmt, &type, data != NULL);
    if (sw && data && type == 0x1401 && !pbo_bound()) {
        size_t n = (size_t)w * (size_t)h;
        uint8_t *t = malloc(n * 4);
        memcpy(t, data, n * 4);
        swap_rb(t, n);
        p(tgt, lvl, x, y, w, h, fmt, type, t);
        free(t);
    } else p(tgt, lvl, x, y, w, h, fmt, type, data);
    RETV();
}
static void es_glTexImage3D(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexImage3D");
    HOST(p, "glTexImage3D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(7), type = AU(8);
    int32_t lvl = AI(1), ifmt = AI(2), w = AI(3), h = AI(4), d = AI(5), b = AI(6);
    const void *data = AP(9);
    log_tex_once("glTexImage3D", ifmt, fmt, type);
    if (getenv("W64_TEXLOG")) w64_log("[gl-es] glTexImage3D %dx%dx%d internal %#x", w, h, d, ifmt);
#ifdef __APPLE__
    if (0) {
        HOST(ts3, "glTexStorage3D", void (*)(uint32_t, int32_t, uint32_t, int32_t, int32_t, int32_t));
        if (ts3) {
            ts3(tgt, 1, 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */, w, h, d);
            RETV();
        }
    }
#endif
    int sw = es_tex_fix(&ifmt, &fmt, &type, data != NULL);
    if (sw && data && type == 0x1401 && !pbo_bound()) {
        size_t n = (size_t)w * (size_t)h * (size_t)d;
        uint8_t *t = malloc(n * 4);
        memcpy(t, data, n * 4);
        swap_rb(t, n);
        p(tgt, lvl, ifmt, w, h, d, b, fmt, type, t);
        free(t);
    } else p(tgt, lvl, ifmt, w, h, d, b, fmt, type, data);
    RETV();
}
static void es_glTexSubImage3D(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexSubImage3D");
    HOST(p, "glTexSubImage3D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    uint32_t tgt = AU(0), fmt = AU(8), type = AU(9);
    int32_t lvl = AI(1), x = AI(2), y = AI(3), z = AI(4), w = AI(5), h = AI(6), d = AI(7), dummy = 0;
    const void *data = AP(10);
    int sw = es_tex_fix(&dummy, &fmt, &type, data != NULL);
    if (sw && data && type == 0x1401 && !pbo_bound()) {
        size_t n = (size_t)w * (size_t)h * (size_t)d;
        uint8_t *t = malloc(n * 4);
        memcpy(t, data, n * 4);
        swap_rb(t, n);
        p(tgt, lvl, x, y, z, w, h, d, fmt, type, t);
        free(t);
    } else p(tgt, lvl, x, y, z, w, h, d, fmt, type, data);
    RETV();
}
static void es_glTexParameteri(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexParameteri");
    HOST(p, "glTexParameteri", void (*)(uint32_t, uint32_t, int32_t));
    uint32_t pn = AU(1);
    int32_t v = AI(2);
    if (v == 0x2900 /* GL_CLAMP */) v = 0x812F;
    if (pn == 0x8501 /* TEXTURE_LOD_BIAS */) RETV();
    p(AU(0), pn, v);
    RETV();
}

/* W64_GLSTAT=1: glCopyTexSubImage2D calls and copied pixels per frame (5 s averages) */
uint64_t w64_frame_count(void);
static void es_glCopyTexSubImage2D(CPU *c)
{
    HOST(p, "glCopyTexSubImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t));
    static int stat = -1;
    if (stat < 0) stat = getenv("W64_GLSTAT") != NULL;
    int32_t w = AI(6), h = AI(7);
    if (stat) {
        static uint64_t n, px, f0, maxw, maxh;
        uint64_t f = w64_frame_count();
        if (!f0) f0 = f;
        n++; px += (uint64_t)w * (uint64_t)h;
        if ((uint64_t)w * h > maxw * maxh) { maxw = (uint64_t)w; maxh = (uint64_t)h; }
        if (f - f0 >= 300) {
            w64_log("[glstat] glCopyTexSubImage2D %.1f calls/frame, %.2f Mpx/frame, largest %llux%llu",
                    (double)n / (double)(f - f0), (double)px / 1e6 / (double)(f - f0), (unsigned long long)maxw, (unsigned long long)maxh);
            n = px = maxw = maxh = 0; f0 = f;
        }
    }
    p(AU(0), AI(1), AI(2), AI(3), AI(4), AI(5), w, h);
    RETV();
}

/*
 * Mali (and strict GLES 3.2 drivers) can reject glTexBuffer/glTexBufferRange when:
 *   1. `buf` is a bare glGenBuffers() name that has never been bound yet (0x502), OR
 *   2. `buf` has no backing data store yet (GL_BUFFER_SIZE == 0): Mewgenics calls
 *      glTexBuffer(GL_TEXTURE_BUFFER, GL_R32F, buf) BEFORE glBufferData(GL_TEXTURE_BUFFER, ...),
 *      and older Mali Bifrost/Valhall drivers (e.g. Mali-G52 r18p0) validate glTexBuffer
 *      through glTexBufferRange(0, buffer_size) -> GL_INVALID_VALUE (0x501) when size == 0,
 *      leaving `bitmap_atlas_info` completely detached (washing every bitmap sprite white!).
 *   3. Later glBufferData(GL_TEXTURE_BUFFER, ...) reallocates `buf` without re-calling
 *      glTexBuffer, which can leave older Mali TBO descriptors pointing at the old/0-byte store.
 *
 * IMPORTANT (Issue #10): Keep steady-state glTexBuffer/glBindBuffer/glBufferData completely
 * free of glGetError() stalls via an O(1) bitset + TBO-only target checks.
 */
#define TEXBUF_SEEN_MAX 65536u
static uint64_t g_texbuf_seen[TEXBUF_SEEN_MAX / 64u];

typedef struct {
    uint32_t tex;
    uint32_t ifmt;
    uint32_t buf;
} tbo_link_t;
#define TBO_LINK_MAX 16
#define TBO_TEX_UNITS 32
static tbo_link_t g_tbo_links[TBO_LINK_MAX];
static int g_tbo_link_count;
static uint32_t g_bound_tbo_buf;
static uint32_t g_active_tex_unit;
static uint32_t g_bound_tbo_tex[TBO_TEX_UNITS];
static int g_tbo_reattach_needed = -1; /* 1 on ARM Mali or after glTexBuffer 0x501/0x502, 0 on Adreno */

static int es_needs_tbo_reattach(void)
{
    if (g_tbo_reattach_needed >= 0) return g_tbo_reattach_needed;
    HOST(gs, "glGetString", const char *(*)(uint32_t));
    const char *r = gs ? gs(0x1F01 /* GL_RENDERER */) : NULL;
    g_tbo_reattach_needed = (r && (strstr(r, "Mali") || strstr(r, "MALI") || strstr(r, "mali"))) ? 1 : 0;
    return g_tbo_reattach_needed;
}

static inline int texbuf_is_seen(uint32_t buf)
{
    return buf == 0 || (buf < TEXBUF_SEEN_MAX && ((g_texbuf_seen[buf >> 6] >> (buf & 63u)) & 1ull));
}

static inline void texbuf_mark_seen(uint32_t buf)
{
    if (buf > 0 && buf < TEXBUF_SEEN_MAX)
        g_texbuf_seen[buf >> 6] |= (1ull << (buf & 63u));
}

static void tbo_link_record(uint32_t tex, uint32_t ifmt, uint32_t buf)
{
    if (!tex) return;
    for (int i = 0; i < g_tbo_link_count; i++) {
        if (g_tbo_links[i].tex == tex) {
            if (!buf) {
                g_tbo_links[i] = g_tbo_links[--g_tbo_link_count];
            } else {
                g_tbo_links[i].ifmt = ifmt;
                g_tbo_links[i].buf = buf;
            }
            return;
        }
    }
    if (buf && g_tbo_link_count < TBO_LINK_MAX) {
        g_tbo_links[g_tbo_link_count].tex = tex;
        g_tbo_links[g_tbo_link_count].ifmt = ifmt;
        g_tbo_links[g_tbo_link_count].buf = buf;
        g_tbo_link_count++;
    }
}

static void (*resolve_glTexBuffer(void))(uint32_t, uint32_t, uint32_t)
{
    static void (*p)(uint32_t, uint32_t, uint32_t);
    if (!p) p = (void (*)(uint32_t, uint32_t, uint32_t))gl_host_proc("glTexBuffer");
    if (!p) p = (void (*)(uint32_t, uint32_t, uint32_t))gl_host_proc("glTexBufferEXT");
    if (!p) p = (void (*)(uint32_t, uint32_t, uint32_t))gl_host_proc("glTexBufferOES");
    return p;
}

static void es_glBindBuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glBindBuffer");
    HOST(p, "glBindBuffer", void (*)(uint32_t, uint32_t));
    uint32_t tgt = AU(0), buf = AU(1);
    if (tgt == 0x8C2A /* GL_TEXTURE_BUFFER */) g_bound_tbo_buf = buf;
    if (p) p(tgt, buf);
    RETV();
}

static void es_glActiveTexture(CPU *c)
{
    if (!w64_gles) DESKTOP("glActiveTexture");
    HOST(p, "glActiveTexture", void (*)(uint32_t));
    uint32_t unit = AU(0);
    if (unit >= 0x84C0u /* GL_TEXTURE0 */ && unit < 0x84C0u + TBO_TEX_UNITS)
        g_active_tex_unit = unit - 0x84C0u;
    if (p) p(unit);
    RETV();
}

static void es_glBindTexture(CPU *c)
{
    if (!w64_gles) DESKTOP("glBindTexture");
    HOST(p, "glBindTexture", void (*)(uint32_t, uint32_t));
    uint32_t tgt = AU(0), tex = AU(1);
    if (tgt == 0x8C2A /* GL_TEXTURE_BUFFER */) {
        if (g_active_tex_unit < TBO_TEX_UNITS) g_bound_tbo_tex[g_active_tex_unit] = tex;
#ifdef __APPLE__
        if (p) p(0x0DE1 /* GL_TEXTURE_2D */, tex);
        RETV();
#endif
    }
    if (tgt != 0x0DE1 && tgt != 0x8C1A && tgt != 0x8513 && tgt != 0x806F) {
        static int bad_bt_log = 0;
        if (bad_bt_log < 8) {
            bad_bt_log++;
            w64_log("[gl-es] glBindTexture unsupported target %#x (tex=%u)", tgt, tex);
        }
    }
    if (p) p(tgt, tex);
    RETV();
}

static void es_glDeleteTextures(CPU *c)
{
    if (!w64_gles) DESKTOP("glDeleteTextures");
    int32_t n = (int32_t)A(0);
    const uint32_t *texs = (const uint32_t *)(uintptr_t)A(1);
    if (n > 0 && texs) {
        for (int32_t i = 0; i < n; i++) {
            uint32_t t = texs[i];
            if (!t) continue;
            for (uint32_t u = 0; u < TBO_TEX_UNITS; u++) {
                if (g_bound_tbo_tex[u] == t) g_bound_tbo_tex[u] = 0;
            }
            for (int j = 0; j < g_tbo_link_count; ) {
                if (g_tbo_links[j].tex == t)
                    g_tbo_links[j] = g_tbo_links[--g_tbo_link_count];
                else
                    j++;
            }
        }
    }
    HOST(p, "glDeleteTextures", void (*)(int32_t, const uint32_t *));
    if (p) p(n, texs);
    RETV();
}

static void es_glDeleteBuffers(CPU *c)
{
    if (!w64_gles) DESKTOP("glDeleteBuffers");
    int32_t n = (int32_t)A(0);
    const uint32_t *bufs = (const uint32_t *)(uintptr_t)A(1);
    if (n > 0 && bufs) {
        for (int32_t i = 0; i < n; i++) {
            uint32_t b = bufs[i];
            if (!b) continue;
            if (b < TEXBUF_SEEN_MAX)
                g_texbuf_seen[b >> 6] &= ~(1ull << (b & 63u));
            if (g_bound_tbo_buf == b) g_bound_tbo_buf = 0;
            for (int j = 0; j < g_tbo_link_count; ) {
                if (g_tbo_links[j].buf == b)
                    g_tbo_links[j] = g_tbo_links[--g_tbo_link_count];
                else
                    j++;
            }
        }
    }
    HOST(p, "glDeleteBuffers", void (*)(int32_t, const uint32_t *));
    if (p) p(n, bufs);
    RETV();
}

/* Ensure `buf` is materialized as a real GL buffer object AND has non-zero backing storage.
 * Returns 1 if it materialized the buffer or seeded initial storage (worth retrying glTexBuffer). */
static int es_prepare_tex_buffer(uint32_t buf, int32_t *out_old_sz)
{
    if (out_old_sz) *out_old_sz = -1;
    if (!buf) return 0;
    HOST(is_buf, "glIsBuffer", uint8_t (*)(uint32_t));
    HOST(bind_buf, "glBindBuffer", void (*)(uint32_t, uint32_t));
    HOST(get_int, "glGetIntegerv", void (*)(uint32_t, int32_t *));
    HOST(get_bp, "glGetBufferParameteriv", void (*)(uint32_t, uint32_t, int32_t *));
    HOST(buf_data, "glBufferData", void (*)(uint32_t, intptr_t, const void *, uint32_t));
    if (!is_buf || !bind_buf || !get_int) return 0;
    int was_buf = is_buf(buf) != 0;
    int32_t old_ab = 0;
    get_int(0x8894 /* GL_ARRAY_BUFFER_BINDING */, &old_ab);
    bind_buf(0x8892 /* GL_ARRAY_BUFFER */, buf);
    int32_t sz = 0;
    if (get_bp) get_bp(0x8892, 0x8764 /* GL_BUFFER_SIZE */, &sz);
    if (out_old_sz) *out_old_sz = sz;
    int seeded = 0;
    if (sz <= 0 && buf_data) {
        static const float zero4[4] = { 0.f, 0.f, 0.f, 0.f };
        buf_data(0x8892, (intptr_t)sizeof(zero4), zero4, 0x88E8 /* GL_DYNAMIC_DRAW */);
        seeded = 1;
    }
    bind_buf(0x8892 /* GL_ARRAY_BUFFER */, (uint32_t)old_ab);
    return (!was_buf || seeded) ? 1 : 0;
}

#ifdef __APPLE__
typedef struct {
    uint32_t buf;
    uint8_t *data;
    size_t size;
} apple_tbo_buf_t;
#define APPLE_TBO_BUF_MAX 32
static apple_tbo_buf_t g_apple_tbo_bufs[APPLE_TBO_BUF_MAX];

static apple_tbo_buf_t *apple_get_tbo_buf(uint32_t buf, int create)
{
    if (!buf) return NULL;
    for (int i = 0; i < APPLE_TBO_BUF_MAX; i++) {
        if (g_apple_tbo_bufs[i].buf == buf) return &g_apple_tbo_bufs[i];
    }
    if (!create) return NULL;
    for (int i = 0; i < APPLE_TBO_BUF_MAX; i++) {
        if (g_apple_tbo_bufs[i].buf == 0) {
            g_apple_tbo_bufs[i].buf = buf;
            return &g_apple_tbo_bufs[i];
        }
    }
    return NULL;
}

static void apple_upload_tbo_2d(uint32_t tex, const void *data, intptr_t size);

static void apple_sync_tbo_buf(uint32_t buf)
{
    apple_tbo_buf_t *b = apple_get_tbo_buf(buf, 0);
    const void *ptr = b ? b->data : NULL;
    intptr_t sz = b ? (intptr_t)b->size : 16;
    for (int i = 0; i < g_tbo_link_count; i++) {
        if (g_tbo_links[i].buf == buf) {
            apple_upload_tbo_2d(g_tbo_links[i].tex, ptr, sz);
        }
    }
}

static void apple_upload_tbo_2d(uint32_t tex, const void *data, intptr_t size)
{
    if (!tex) return;
    HOST(bt, "glBindTexture", void (*)(uint32_t, uint32_t));
    HOST(ti, "glTexImage2D", void (*)(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, const void *));
    HOST(tp, "glTexParameteri", void (*)(uint32_t, uint32_t, int32_t));
    HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
    if (!bt || !ti) return;
    int32_t prev2d = 0;
    if (gi) gi(0x8069 /* GL_TEXTURE_BINDING_2D */, &prev2d);
    bt(0x0DE1, tex);
    if (tp) {
        tp(0x0DE1, 0x2801 /* MIN_FILTER */, 0x2600 /* NEAREST */);
        tp(0x0DE1, 0x2800 /* MAG_FILTER */, 0x2600 /* NEAREST */);
        tp(0x0DE1, 0x2802 /* WRAP_S */, 0x812F /* CLAMP_TO_EDGE */);
        tp(0x0DE1, 0x2803 /* WRAP_T */, 0x812F /* CLAMP_TO_EDGE */);
    }
    int32_t nfloats = size > 0 ? (int32_t)(size / 4) : 4;
    if (nfloats < 4) nfloats = 4;
    int32_t rows = (nfloats + 1023) / 1024;
    size_t total = (size_t)rows * 1024 * sizeof(float);
    float *pad = (float *)calloc(1, total);
    if (data && size > 0) memcpy(pad, data, (size_t)size < total ? (size_t)size : total);
    static int tbo_up_log = 0;
    if (data && size > 16 && tbo_up_log < 3) {
        tbo_up_log++;
        w64_log("[gl-es] apple_upload_tbo_2d tex=%u size=%ld rows=%d first_f=%.2f", tex, (long)size, rows, pad[0]);
    }
    ti(0x0DE1, 0, 0x822E /* GL_R32F */, 1024, rows, 0, 0x1903 /* GL_RED */, 0x1406 /* GL_FLOAT */, pad);
    free(pad);
    bt(0x0DE1, (uint32_t)prev2d);
}
#endif
static void es_glMapBuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glMapBuffer");
#ifdef __APPLE__
    if (AU(0) == 0x8C2A /* GL_TEXTURE_BUFFER */) {
        apple_tbo_buf_t *b = apple_get_tbo_buf(g_bound_tbo_buf, 0);
        RET(b ? (uintptr_t)b->data : 0);
    }
#endif
    HOST(sz, "glGetBufferParameteri64v", void (*)(uint32_t, uint32_t, int64_t *));
    HOST(mr, "glMapBufferRange", void *(*)(uint32_t, intptr_t, intptr_t, uint32_t));
    uint32_t t = AU(0), acc = AU(1);
    int64_t n = 0;
    sz(t, 0x8764 /* GL_BUFFER_SIZE */, &n);
    uint32_t bits = acc == 0x88B8 ? 0x1 : acc == 0x88B9 ? 0x2 : 0x3;
    RET((uintptr_t)mr(t, 0, (intptr_t)n, bits));
}

static void es_glMapBufferRange(CPU *c)
{
    if (!w64_gles) DESKTOP("glMapBufferRange");
    HOST(mr, "glMapBufferRange", void *(*)(uint32_t, intptr_t, intptr_t, uint32_t));
    uint32_t tgt = AU(0), bits = AU(3);
    intptr_t off = (intptr_t)A(1), len = (intptr_t)A(2);
#ifdef __APPLE__
    if (tgt == 0x8C2A /* GL_TEXTURE_BUFFER */) {
        apple_tbo_buf_t *b = apple_get_tbo_buf(g_bound_tbo_buf, 1);
        if (b && off >= 0 && len > 0) {
            size_t need = (size_t)(off + len);
            if (need > b->size) {
                uint8_t *nd = (uint8_t *)calloc(1, need);
                if (b->data && b->size > 0) memcpy(nd, b->data, b->size);
                free(b->data);
                b->data = nd;
                b->size = need;
            }
            RET((uintptr_t)(b->data + off));
        }
        RET(0);
    }
#endif
    RET(mr ? (uintptr_t)mr(tgt, off, len, bits) : 0);
}

static void es_glUnmapBuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glUnmapBuffer");
    HOST(um, "glUnmapBuffer", uint8_t (*)(uint32_t));
    uint32_t tgt = AU(0);
#ifdef __APPLE__
    if (tgt == 0x8C2A /* GL_TEXTURE_BUFFER */) {
        apple_sync_tbo_buf(g_bound_tbo_buf);
        RET(1);
    }
#endif
    RET(um ? (uint64_t)um(tgt) : 1);
}

static void es_glBufferSubData(CPU *c)
{
    if (!w64_gles) DESKTOP("glBufferSubData");
    HOST(p, "glBufferSubData", void (*)(uint32_t, intptr_t, intptr_t, const void *));
    uint32_t tgt = AU(0);
    intptr_t off = (intptr_t)A(1), size = (intptr_t)A(2);
    const void *data = AP(3);
#ifdef __APPLE__
    if (tgt == 0x8C2A /* GL_TEXTURE_BUFFER */) {
        apple_tbo_buf_t *b = apple_get_tbo_buf(g_bound_tbo_buf, 0);
        if (b && b->data && data && off >= 0 && size > 0 && (size_t)(off + size) <= b->size) {
            memcpy(b->data + off, data, (size_t)size);
            apple_sync_tbo_buf(g_bound_tbo_buf);
        }
        RETV();
    }
#endif
    if (p) p(tgt, off, size, data);
    RETV();
}

static void es_glBufferData(CPU *c)
{
    if (!w64_gles) DESKTOP("glBufferData");
    HOST(p, "glBufferData", void (*)(uint32_t, intptr_t, const void *, uint32_t));
    uint32_t tgt = AU(0), usage = AU(3);
    intptr_t size = (intptr_t)A(1);
    const void *data = AP(2);
#ifdef __APPLE__
    if (tgt == 0x8C2A /* GL_TEXTURE_BUFFER */) {
        apple_tbo_buf_t *b = apple_get_tbo_buf(g_bound_tbo_buf, 1);
        if (b && size > 0) {
            free(b->data);
            b->data = (uint8_t *)calloc(1, (size_t)size);
            b->size = (size_t)size;
            if (data) memcpy(b->data, data, (size_t)size);
            apple_sync_tbo_buf(g_bound_tbo_buf);
        }
        RETV();
    }
#endif
    if (p) p(tgt, size, data, usage);
    if (tgt != 0x8C2A /* GL_TEXTURE_BUFFER */ || !g_bound_tbo_buf || size <= 0 ||
        g_tbo_link_count == 0 || !es_needs_tbo_reattach())
        RETV();
    void (*tb)(uint32_t, uint32_t, uint32_t) = resolve_glTexBuffer();
    HOST(bt, "glBindTexture", void (*)(uint32_t, uint32_t));
    if (!tb || !bt) RETV();
    uint32_t prev_tex = (g_active_tex_unit < TBO_TEX_UNITS) ? g_bound_tbo_tex[g_active_tex_unit] : 0;
    static int reattach_logged = 0;
    HOST(ge, "glGetError", uint32_t (*)(void));
    for (int i = 0; i < g_tbo_link_count; i++) {
        if (g_tbo_links[i].buf != g_bound_tbo_buf) continue;
        if (g_tbo_links[i].tex != prev_tex) bt(0x8C2A, g_tbo_links[i].tex);
        if (reattach_logged < 8 && ge) while (ge() != 0) {}
        tb(0x8C2A, g_tbo_links[i].ifmt, g_tbo_links[i].buf);
        if (reattach_logged < 8) {
            uint32_t err = ge ? ge() : 0;
            if (err == 0) texbuf_mark_seen(g_tbo_links[i].buf);
            w64_log("[gl-es] glBufferData(TBO buf=%u, sz=%ld) -> re-attached tex=%u ifmt=%#x unit=%u prev=%u err=%#x",
                    g_tbo_links[i].buf, (long)size, g_tbo_links[i].tex, g_tbo_links[i].ifmt,
                    g_active_tex_unit, prev_tex, err);
            reattach_logged++;
        }
        if (g_tbo_links[i].tex != prev_tex) bt(0x8C2A, prev_tex);
    }
    RETV();
}

static void es_glTexBuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexBuffer");
#ifdef __APPLE__
    {
        uint32_t ifmt = AU(1), buf = AU(2);
        uint32_t cur_tex = (g_active_tex_unit < TBO_TEX_UNITS) ? g_bound_tbo_tex[g_active_tex_unit] : 0;
        if (!cur_tex) {
            HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
            int32_t t2d = 0;
            if (gi) gi(0x8069 /* GL_TEXTURE_BINDING_2D */, &t2d);
            cur_tex = (uint32_t)t2d;
            if (cur_tex && g_active_tex_unit < TBO_TEX_UNITS) g_bound_tbo_tex[g_active_tex_unit] = cur_tex;
        }
        tbo_link_record(cur_tex, ifmt, buf);
        apple_tbo_buf_t *b = apple_get_tbo_buf(buf, 0);
        static int tb_log = 0;
        if (tb_log < 6) {
            tb_log++;
            w64_log("[gl-es] apple glTexBuffer unit=%u tex=%u buf=%u shadow_sz=%zu",
                g_active_tex_unit, cur_tex, buf, b ? b->size : 0);
        }
        apple_upload_tbo_2d(cur_tex, b ? b->data : NULL, b ? (intptr_t)b->size : 16);
        RETV();
    }
#endif
    void (*p)(uint32_t, uint32_t, uint32_t) = resolve_glTexBuffer();
    uint32_t tgt = AU(0), ifmt = AU(1), buf = AU(2);
    if (p) {
        uint32_t cur_tex = (g_active_tex_unit < TBO_TEX_UNITS) ? g_bound_tbo_tex[g_active_tex_unit] : 0;
        if (!cur_tex) {
            HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
            int32_t t = 0;
            if (gi) gi(0x8C2C /* GL_TEXTURE_BINDING_BUFFER */, &t);
            cur_tex = (uint32_t)t;
        }
        tbo_link_record(cur_tex, ifmt, buf);
        if (texbuf_is_seen(buf)) {
            p(tgt, ifmt, buf);
            RETV();
        }
        HOST(ge, "glGetError", uint32_t (*)(void));
        if (ge) while (ge() != 0) {}
        p(tgt, ifmt, buf);
        uint32_t err = ge ? ge() : 0;
        static int logged = 0;
        int32_t old_sz = -1;
        if ((err == 0x501 /* GL_INVALID_VALUE */ || err == 0x502 /* GL_INVALID_OPERATION */) &&
            es_prepare_tex_buffer(buf, &old_sz)) {
            g_tbo_reattach_needed = 1;
            p(tgt, ifmt, buf);
            uint32_t err2 = ge ? ge() : 0;
            if (err2 == 0) texbuf_mark_seen(buf);
            if (logged < 8) {
                w64_log("[gl-es] glTexBuffer(tgt=%#x, ifmt=%#x, buf=%u, tex=%u): err=%#x -> prepared(old_sz=%d), retry err=%#x",
                        tgt, ifmt, buf, cur_tex, err, old_sz, err2);
                logged++;
            }
        } else {
            if (err == 0) texbuf_mark_seen(buf);
            if (logged < 4 || (err && logged < 12)) {
                w64_log("[gl-es] glTexBuffer(tgt=%#x, ifmt=%#x, buf=%u, tex=%u) -> err=%#x",
                        tgt, ifmt, buf, cur_tex, err);
                logged++;
            }
        }
    }
    RETV();
}

static void es_glTextureBuffer(CPU *c)
{
    if (!w64_gles) DESKTOP("glTextureBuffer");
    uint32_t tex = AU(0), ifmt = AU(1), buf = AU(2);
#ifdef __APPLE__
    tbo_link_record(tex, ifmt, buf);
    apple_tbo_buf_t *b = apple_get_tbo_buf(buf, 0);
    w64_log("[gl-es] apple glTextureBuffer(tex=%u, ifmt=%#x, buf=%u, shadow_sz=%zu)",
        tex, ifmt, buf, b ? b->size : 0);
    apple_upload_tbo_2d(tex, b ? b->data : NULL, b ? (intptr_t)b->size : 16);
    RETV();
#endif
    HOST(p, "glTextureBuffer", void (*)(uint32_t, uint32_t, uint32_t));
    if (p) p(tex, ifmt, buf);
    RETV();
}

static void es_glTextureBufferEXT(CPU *c)
{
    if (!w64_gles) DESKTOP("glTextureBufferEXT");
    uint32_t tex = AU(0), ifmt = AU(2), buf = AU(3);
#ifdef __APPLE__
    tbo_link_record(tex, ifmt, buf);
    apple_tbo_buf_t *b = apple_get_tbo_buf(buf, 0);
    w64_log("[gl-es] apple glTextureBufferEXT(tex=%u, ifmt=%#x, buf=%u, shadow_sz=%zu)",
        tex, ifmt, buf, b ? b->size : 0);
    apple_upload_tbo_2d(tex, b ? b->data : NULL, b ? (intptr_t)b->size : 16);
    RETV();
#endif
    HOST(p, "glTextureBufferEXT", void (*)(uint32_t, uint32_t, uint32_t, uint32_t));
    if (p) p(tex, AU(1), ifmt, buf);
    RETV();
}

static void es_glTexBufferRange(CPU *c)
{
    if (!w64_gles) DESKTOP("glTexBufferRange");
    static void (*p)(uint32_t, uint32_t, uint32_t, intptr_t, intptr_t);
    if (!p) p = (void (*)(uint32_t, uint32_t, uint32_t, intptr_t, intptr_t))gl_host_proc("glTexBufferRange");
    if (!p) p = (void (*)(uint32_t, uint32_t, uint32_t, intptr_t, intptr_t))gl_host_proc("glTexBufferRangeEXT");
    if (!p) p = (void (*)(uint32_t, uint32_t, uint32_t, intptr_t, intptr_t))gl_host_proc("glTexBufferRangeOES");
    uint32_t tgt = AU(0), ifmt = AU(1), buf = AU(2);
    intptr_t off = (intptr_t)A(3), sz = (intptr_t)A(4);
    if (p) {
        if (texbuf_is_seen(buf)) {
            p(tgt, ifmt, buf, off, sz);
            RETV();
        }
        HOST(ge, "glGetError", uint32_t (*)(void));
        if (ge) while (ge() != 0) {}
        p(tgt, ifmt, buf, off, sz);
        uint32_t err = ge ? ge() : 0;
        static int logged = 0;
        int32_t old_sz = -1;
        if ((err == 0x501 /* GL_INVALID_VALUE */ || err == 0x502 /* GL_INVALID_OPERATION */) &&
            es_prepare_tex_buffer(buf, &old_sz)) {
            p(tgt, ifmt, buf, off, sz);
            uint32_t err2 = ge ? ge() : 0;
            if (err2 == 0) texbuf_mark_seen(buf);
            if (logged < 8) {
                w64_log("[gl-es] glTexBufferRange(tgt=%#x, ifmt=%#x, buf=%u, off=%ld, sz=%ld): err=%#x -> prepared(old_sz=%d), retry err=%#x",
                        tgt, ifmt, buf, (long)off, (long)sz, err, old_sz, err2);
                logged++;
            }
        } else {
            if (err == 0) texbuf_mark_seen(buf);
            if (logged < 4 || (err && logged < 12)) {
                w64_log("[gl-es] glTexBufferRange(tgt=%#x, ifmt=%#x, buf=%u, off=%ld, sz=%ld) -> err=%#x",
                        tgt, ifmt, buf, (long)off, (long)sz, err);
                logged++;
            }
        }
    }
    RETV();
}

static void es_glDrawElementsBaseVertex(CPU *c)
{
    uint32_t mode = AU(0), type = AU(2);
    int32_t count = AI(1), basev = AI(4);
    const void *indices = AP(3);
    HOST(p_de, "glDrawElements", void (*)(uint32_t, int32_t, uint32_t, const void *));
    if (!w64_gles) {
        HOST(p_ext, "glDrawElementsBaseVertex", void (*)(uint32_t, int32_t, uint32_t, const void *, int32_t));
        if (p_ext) p_ext(mode, count, type, indices, basev);
    } else if (basev == 0 || count <= 0) {
        if (p_de) p_de(mode, count, type, indices);
    } else {
        /* Pure ES 3.0 emulation: add basev to each index in a scratch EBO */
        HOST(gi, "glGetIntegerv", void (*)(uint32_t, int32_t *));
        HOST(bb, "glBindBuffer", void (*)(uint32_t, uint32_t));
        HOST(gb, "glGenBuffers", void (*)(int32_t, uint32_t *));
        HOST(bd, "glBufferData", void (*)(uint32_t, intptr_t, const void *, uint32_t));
        HOST(mr, "glMapBufferRange", void *(*)(uint32_t, intptr_t, intptr_t, uint32_t));
        HOST(um, "glUnmapBuffer", uint8_t (*)(uint32_t));
        int32_t old_ebo = 0;
        if (gi) gi(0x8895 /* GL_ELEMENT_ARRAY_BUFFER_BINDING */, &old_ebo);
        size_t esz = (type == 0x1405 /* UNSIGNED_INT */) ? 4 : (type == 0x1403 /* UNSIGNED_SHORT */) ? 2 : 1;
        size_t bytes = (size_t)count * esz;
        const void *src = indices;
        int mapped = 0;
        if (old_ebo != 0 && mr) {
            src = mr(0x8893 /* GL_ELEMENT_ARRAY_BUFFER */, (intptr_t)(uintptr_t)indices, (intptr_t)bytes, 0x1 /* GL_MAP_READ_BIT */);
            mapped = (src != NULL);
        }
        static uint8_t *scratch = NULL;
        static size_t scratch_cap = 0;
        static uint32_t scratch_ebo = 0;
        if (bytes > scratch_cap) {
            scratch = (uint8_t *)realloc(scratch, bytes);
            scratch_cap = bytes;
        }
        if (src && scratch) {
            if (esz == 4) {
                const uint32_t *in = (const uint32_t *)src;
                uint32_t *out = (uint32_t *)scratch;
                for (int32_t i = 0; i < count; i++) out[i] = (uint32_t)((int32_t)in[i] + basev);
            } else if (esz == 2) {
                const uint16_t *in = (const uint16_t *)src;
                uint16_t *out = (uint16_t *)scratch;
                for (int32_t i = 0; i < count; i++) out[i] = (uint16_t)((int32_t)in[i] + basev);
            } else {
                const uint8_t *in = (const uint8_t *)src;
                for (int32_t i = 0; i < count; i++) scratch[i] = (uint8_t)((int32_t)in[i] + basev);
            }
        }
        if (mapped && um) um(0x8893);
        if (!scratch_ebo && gb) gb(1, &scratch_ebo);
        if (scratch_ebo && bb && bd && p_de && src && scratch) {
            bb(0x8893, scratch_ebo);
            bd(0x8893, (intptr_t)bytes, scratch, 0x88E0 /* GL_STREAM_DRAW */);
            p_de(mode, count, type, (const void *)0);
            bb(0x8893, (uint32_t)old_ebo);
        }
    }
    extern int w64_glcheck; extern void gl_check(const char *);
    if (w64_glcheck) gl_check("glDrawElementsBaseVertex");
    RETV();
}

static const w64_export_t es_exports[] = {
    { "OPENGL32.dll", "glBindFramebuffer", es_glBindFramebuffer },
    { "OPENGL32.dll", "glGetUniformLocation", es_glGetUniformLocation },
    { "OPENGL32.dll", "glRenderbufferStorage", es_glRenderbufferStorage },
    { "OPENGL32.dll", "glRenderbufferStorageMultisample", es_glRenderbufferStorageMultisample },
    { "OPENGL32.dll", "glCopyTexSubImage2D", es_glCopyTexSubImage2D },
    { "OPENGL32.dll", "glCreateShader", es_glCreateShader },
    { "OPENGL32.dll", "glCompileShader", es_glCompileShader },
    { "OPENGL32.dll", "glPolygonMode", es_glPolygonMode },
    { "OPENGL32.dll", "glPointSize", es_glPointSize },
    { "OPENGL32.dll", "glBindFragDataLocation", es_glBindFragDataLocation },
    { "OPENGL32.dll", "glClearDepth", es_glClearDepth },
    { "OPENGL32.dll", "glDepthRange", es_glDepthRange },
    { "OPENGL32.dll", "glDrawBuffer", es_glDrawBuffer },
    { "OPENGL32.dll", "glMapBuffer", es_glMapBuffer },
    { "OPENGL32.dll", "glMapBufferRange", es_glMapBufferRange },
    { "OPENGL32.dll", "glMapBufferRangeEXT", es_glMapBufferRange },
    { "OPENGL32.dll", "glUnmapBuffer", es_glUnmapBuffer },
    { "OPENGL32.dll", "glUnmapBufferOES", es_glUnmapBuffer },
    { "OPENGL32.dll", "glEnable", es_glEnable },
    { "OPENGL32.dll", "glDisable", es_glDisable },
    { "OPENGL32.dll", "glTexImage2D", es_glTexImage2D },
    { "OPENGL32.dll", "glTexSubImage2D", es_glTexSubImage2D },
    { "OPENGL32.dll", "glTexImage3D", es_glTexImage3D },
    { "OPENGL32.dll", "glTexSubImage3D", es_glTexSubImage3D },
    { "OPENGL32.dll", "glTexParameteri", es_glTexParameteri },
    { "OPENGL32.dll", "glCompressedTexSubImage3D", es_glCompressedTexSubImage3D },
    { "OPENGL32.dll", "glCompressedTexSubImage2D", es_glCompressedTexSubImage2D },
    { "OPENGL32.dll", "glCompressedTexImage2D", es_glCompressedTexImage2D },
    { "OPENGL32.dll", "glCompressedTexImage3D", es_glCompressedTexImage3D },
    { "OPENGL32.dll", "glTexStorage3D", es_glTexStorage3D },
    { "OPENGL32.dll", "glTexStorage2D", es_glTexStorage2D },
    { "OPENGL32.dll", "glBlitFramebuffer", es_glBlitFramebuffer },
    { "OPENGL32.dll", "glDrawElementsBaseVertex", es_glDrawElementsBaseVertex },
    { "OPENGL32.dll", "glBindBuffer", es_glBindBuffer },
    { "OPENGL32.dll", "glBindBufferARB", es_glBindBuffer },
    { "OPENGL32.dll", "glBufferData", es_glBufferData },
    { "OPENGL32.dll", "glBufferSubData", es_glBufferSubData },
    { "OPENGL32.dll", "glBufferSubDataARB", es_glBufferSubData },
    { "OPENGL32.dll", "glBufferDataARB", es_glBufferData },
    { "OPENGL32.dll", "glActiveTexture", es_glActiveTexture },
    { "OPENGL32.dll", "glActiveTextureARB", es_glActiveTexture },
    { "OPENGL32.dll", "glBindTexture", es_glBindTexture },
    { "OPENGL32.dll", "glDeleteTextures", es_glDeleteTextures },
    { "OPENGL32.dll", "glDeleteBuffers", es_glDeleteBuffers },
    { "OPENGL32.dll", "glTexBuffer", es_glTexBuffer },
    { "OPENGL32.dll", "glTexBufferARB", es_glTexBuffer },
    { "OPENGL32.dll", "glTexBufferEXT", es_glTexBuffer },
    { "OPENGL32.dll", "glTexBufferOES", es_glTexBuffer },
    { "OPENGL32.dll", "glTextureBuffer", es_glTextureBuffer },
    { "OPENGL32.dll", "glTextureBufferEXT", es_glTextureBufferEXT },
    { "OPENGL32.dll", "glTexBufferRange", es_glTexBufferRange },
    { "OPENGL32.dll", "glTexBufferRangeEXT", es_glTexBufferRange },
    { "OPENGL32.dll", "glTexBufferRangeOES", es_glTexBufferRange },
    { 0 }
};

/* registered before gl_bridge's import table so these win in w64_find */
__attribute__((constructor(101))) static void gl_es_init(void) { w64_register(es_exports); }
