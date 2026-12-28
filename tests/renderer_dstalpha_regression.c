/*
 * R-03: a shader that blends with the destination alpha must look the same on
 * opengl1 and opengl2, with and without the render FBO, and the same as on a
 * frame buffer with no alpha channel (the game window, sdl_glimp.c
 * SDL_GL_ALPHA_SIZE 0), where the destination alpha reads as 1.  That is how
 * the stock Quake III / Quake Live shaders were made to look.
 *
 * The case is textures/base_support/support1shiny (QL pak00.pk3,
 * scripts/base_support.shader):
 *   { map textures/effects/tinfx.tga  tcGen environment  rgbGen identity }
 *   { map textures/base_support/support1shiny.tga  blendfunc blend }
 *   { map $lightmap  blendfunc GL_DST_COLOR GL_ONE_MINUS_DST_ALPHA }
 * The blend arithmetic is modelled here; the factor names each renderer ends
 * up with come from the pure function they call
 * (code/renderercommon/tr_dstalpha.h).  From the repository root:
 *
 * cc tests/renderer_dstalpha_regression.c -Icode/qcommon -o build/renderer-dstalpha-test \
 *    && build/renderer-dstalpha-test
 *
 * -DR03_OLD_LOGIC models opengl1 as it was before R-03 (dst alpha factors
 * parsed as they are); the test must fail then.
 */
#include "../code/qcommon/q_shared.h"
#include "../code/renderercommon/tr_dstalpha.h"
#include <math.h>
#include <stdio.h>

/* q_shared.c is not linked in; a plain case-insensitive compare is enough */
int Q_stricmp(const char* a, const char* b) {
    int ca, cb;
    do {
        ca = *a++;
        cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca -= 'a' - 'A';
        if (cb >= 'a' && cb <= 'z') cb -= 'a' - 'A';
        if (ca != cb) return ca < cb ? -1 : 1;
    } while (ca);
    return 0;
}

typedef struct { float r, g, b, a; } rgba_t;

static int failures;

/* one blend factor as GL computes it; dstAlpha is what the target reads */
static float Factor(const char* name, float channelSrc, float channelDst, rgba_t src, float dstAlpha) {
    if (!Q_stricmp(name, "GL_ONE")) return 1.0f;
    if (!Q_stricmp(name, "GL_ZERO")) return 0.0f;
    if (!Q_stricmp(name, "GL_SRC_COLOR")) return channelSrc;
    if (!Q_stricmp(name, "GL_ONE_MINUS_SRC_COLOR")) return 1.0f - channelSrc;
    if (!Q_stricmp(name, "GL_DST_COLOR")) return channelDst;
    if (!Q_stricmp(name, "GL_ONE_MINUS_DST_COLOR")) return 1.0f - channelDst;
    if (!Q_stricmp(name, "GL_SRC_ALPHA")) return src.a;
    if (!Q_stricmp(name, "GL_ONE_MINUS_SRC_ALPHA")) return 1.0f - src.a;
    if (!Q_stricmp(name, "GL_DST_ALPHA")) return dstAlpha;
    if (!Q_stricmp(name, "GL_ONE_MINUS_DST_ALPHA")) return 1.0f - dstAlpha;
    printf("unknown factor %s\n", name);
    failures++;
    return 0.0f;
}

/* draw src over dst; a target without alpha bits reads alpha as 1 and keeps it */
static rgba_t Blend(rgba_t dst, rgba_t src, const char* sf, const char* df, int targetHasAlpha) {
    float da = targetHasAlpha ? dst.a : 1.0f;
    rgba_t o;
    o.r = src.r * Factor(sf, src.r, dst.r, src, da) + dst.r * Factor(df, src.r, dst.r, src, da);
    o.g = src.g * Factor(sf, src.g, dst.g, src, da) + dst.g * Factor(df, src.g, dst.g, src, da);
    o.b = src.b * Factor(sf, src.b, dst.b, src, da) + dst.b * Factor(df, src.b, dst.b, src, da);
    o.a = src.a * Factor(sf, src.a, da, src, da) + da * Factor(df, src.a, da, src, da);
    o.a = targetHasAlpha ? o.a : 1.0f;
    return o;
}

typedef enum { R_REFERENCE, R_GL1, R_GL2 } renderer_t;

/* the factor name a renderer parses for a blendfunc word */
static const char* Parsed(renderer_t r, const char* name) {
    switch (r) {
        case R_GL1:
#ifdef R03_OLD_LOGIC
            return name; /* renderergl1 tr_shader.c NameTo*BlendMode before R-03 */
#else
            return R_OpaqueTargetBlendName(name); /* renderergl1 tr_shader.c NameTo*BlendMode */
#endif
        case R_GL2:
            return R_OpaqueTargetBlendName(name); /* renderergl2 tr_shader.c, r_ignoreDstAlpha 1 */
        default:
            return name;
    }
}

/* support1shiny on a cleared pixel (glClearColor 0,0,0,1) */
static rgba_t Support1Shiny(renderer_t r, int targetHasAlpha, rgba_t tinfx, rgba_t shiny, rgba_t lightmap) {
    rgba_t px = {0.0f, 0.0f, 0.0f, 1.0f};
    px = Blend(px, tinfx, Parsed(r, "GL_ONE"), Parsed(r, "GL_ZERO"), targetHasAlpha);
    px = Blend(px, shiny, Parsed(r, "GL_SRC_ALPHA"), Parsed(r, "GL_ONE_MINUS_SRC_ALPHA"), targetHasAlpha);
    px = Blend(px, lightmap, Parsed(r, "GL_DST_COLOR"), Parsed(r, "GL_ONE_MINUS_DST_ALPHA"), targetHasAlpha);
    return px;
}

static int Near(float a, float b) { return fabsf(a - b) < 1e-5f; }

static void CheckShader(void) {
    static const float alphas[] = {0.0f, 0.25f, 0.5f, 0.8f, 1.0f};
    static const struct { renderer_t r; int fbo; const char* what; } paths[] = {
        {R_GL1, 1, "opengl1 r_fbo 1 (RGBA8/RGBA16 render FBO)"},
        {R_GL1, 0, "opengl1 r_fbo 0 (window, no alpha)"},
        {R_GL2, 1, "opengl2 with render FBO (RGBA8/16/16F)"},
        {R_GL2, 0, "opengl2 without render FBO (window)"},
    };
    size_t i, p, q;
    int checked = 0;

    for (i = 0; i < ARRAY_LEN(alphas); i++) {
        for (q = 0; q < ARRAY_LEN(alphas); q++) {
            rgba_t tinfx = {0.6f, 0.55f, 0.5f, alphas[q]};
            rgba_t shiny = {0.35f, 0.3f, 0.28f, alphas[i]};
            rgba_t lightmap = {0.4f, 0.38f, 0.36f, 1.0f};
            rgba_t ref = Support1Shiny(R_REFERENCE, 0, tinfx, shiny, lightmap);

            for (p = 0; p < ARRAY_LEN(paths); p++) {
                rgba_t got = Support1Shiny(paths[p].r, paths[p].fbo, tinfx, shiny, lightmap);
                checked++;
                if (!Near(got.r, ref.r) || !Near(got.g, ref.g) || !Near(got.b, ref.b)) {
                    printf("FAIL support1shiny, %s, tinfx alpha %.2f, shiny alpha %.2f: "
                           "%.4f %.4f %.4f, window gives %.4f %.4f %.4f\n",
                           paths[p].what, alphas[q], alphas[i], got.r, got.g, got.b, ref.r, ref.g, ref.b);
                    failures++;
                }
            }
        }
    }
    printf("support1shiny: %d renderer/alpha cases checked\n", checked);
}

/* the substitution itself: on any target alpha it gives what alpha 1 gives */
static void CheckFactors(void) {
    static const char* names[] = {
        "GL_ONE", "GL_ZERO", "GL_SRC_COLOR", "GL_ONE_MINUS_SRC_COLOR", "GL_DST_COLOR",
        "GL_ONE_MINUS_DST_COLOR", "GL_SRC_ALPHA", "GL_ONE_MINUS_SRC_ALPHA", "GL_DST_ALPHA",
        "GL_ONE_MINUS_DST_ALPHA", "gl_one_minus_dst_alpha", "gl_dst_alpha",
    };
    static const float alphas[] = {0.0f, 0.3f, 0.7f, 1.0f};
    rgba_t src = {0.2f, 0.4f, 0.6f, 0.5f};
    size_t i, j;

    for (i = 0; i < ARRAY_LEN(names); i++) {
        float want = Factor(names[i], 0.3f, 0.7f, src, 1.0f);
        for (j = 0; j < ARRAY_LEN(alphas); j++) {
            float got = Factor(Parsed(R_GL1, names[i]), 0.3f, 0.7f, src, alphas[j]);
            if (!Near(got, want)) {
                printf("FAIL opengl1 parses %s so that dst alpha %.2f gives %.3f, a window gives %.3f\n",
                       names[i], alphas[j], got, want);
                failures++;
            }
        }
    }
}

int main(void) {
    CheckFactors();
    CheckShader();
    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("renderer dst alpha regression OK\n");
    return 0;
}
