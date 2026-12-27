/*
 * R-01: opengl1 and opengl2 must agree on the overbright bits they keep and on
 * the scale the last colour step puts on the screen, and that scale must be
 * the one the lightmaps were darkened by (2^bits), for every combination of
 * r_enablePostProcess, r_enableColorCorrect, FBO (opengl1 r_fbo, opengl2 FBO
 * support), r_overBrightBits 0..3, windowed/fullscreen, hardware gamma and
 * colour depth.  The decisions are the pure functions every renderer calls
 * (code/renderercommon/tr_overbright.h); the cvar -> state chain around them
 * is modelled here from the renderers' code (named per step).
 * From the repository root, no build needed:
 *
 * cc tests/renderer_overbright_regression.c -Icode/qcommon -o build/renderer-overbright-test \
 *    && build/renderer-overbright-test
 *
 * -DR01_OLD_LOGIC models opengl2 and the colour correct scale as they were
 * before R-01; the test must fail then.
 *
 * R-02: the skybox shows its texels as they are, so its colour times the
 * screen scale must be 1.0 in every combination: the skybox draw colour is
 * tr.identityLight (opengl1 RB_StageIteratorSky qglColor4f, opengl2
 * DrawSkySide UNIFORM_BASECOLOR).  -DR02_OLD_LOGIC models opengl2's skybox
 * before R-02 (a base colour of 1.0); the test must fail then.
 */
#include "../code/qcommon/q_shared.h"
#include "../code/renderercommon/tr_overbright.h"
#include <stdio.h>

typedef struct {
    int post, colorCorrect, fbo, bits, hardwareGamma, fullscreen, colorBits;
} combo_t;

typedef struct {
    int bits;      /* tr.overbrightBits: the lightmaps are 1 / 2^bits dark */
    float screen;  /* what the last colour step multiplies the screen by */
    float sky;     /* a skybox texel of 1.0 on the screen */
} result_t;

static float ColorCorrectScale(const combo_t* c, int effectiveBits) {
#ifdef R01_OLD_LOGIC
    /* gl1 tr_qlpost.c:619, gl2 tr_qlpost.c:296, vk.c:5329 before R-01 */
    (void)effectiveBits;
    return MAX(2.0f * c->bits, 1.0f);
#else
    (void)c;
    return R_OverbrightScale(effectiveBits);
#endif
}

/* the screen scale when no post gamma pass runs: the hardware ramp
   (s_gammatable shifted by the bits) in fullscreen, else nothing */
static float RampScale(const combo_t* c, int effectiveBits) {
    return c->hardwareGamma ? R_OverbrightScale(effectiveBits) : 1.0f;
}

static result_t Gl1(const combo_t* c) {
    result_t r;
    int fboEnabled = c->fbo;                                         /* tr_arb.c FBO_Init, r_fbo */
    int colorCorrectActive = c->post && c->colorCorrect && fboEnabled; /* tr_qlpost.c R_QLPostInit */
    int postGamma = colorCorrectActive || fboEnabled;                /* tr_image.c R_SetColorMappings */

    r.bits = R_OverbrightBits(c->bits, postGamma, c->hardwareGamma, c->fullscreen, c->colorBits);
    if (colorCorrectActive) {
        r.screen = ColorCorrectScale(c, r.bits);  /* RB_QLColorCorrect */
    } else if (postGamma) {
        r.screen = R_OverbrightScale(r.bits);     /* FBO_PostProcess obScale */
    } else {
        r.screen = RampScale(c, r.bits);
    }
    /* tr_image.c tr.identityLight, tr_sky.c RB_StageIteratorSky qglColor4f */
    r.sky = R_OverbrightIdentityLight(r.bits) * r.screen;
    return r;
}

static result_t Gl2(const combo_t* c) {
    result_t r;
    int postProcessActive = c->post && c->fbo;  /* tr_qlpost.c R_QLPostInit */
    int renderFbo, colorCorrectActive, postGamma;

    /* tr_fbo.c FBO_Init, with HDR, MSAA and the scene effects off */
#ifdef R01_OLD_LOGIC
    renderFbo = c->fbo && postProcessActive;
#else
    renderFbo = c->fbo && (postProcessActive ||
                           R_OverbrightWantsFbo(c->bits, c->hardwareGamma, c->fullscreen, c->colorBits));
#endif
    colorCorrectActive = postProcessActive && c->colorCorrect && renderFbo;
    /* tr_image.c R_PostGammaActive */
#ifdef R01_OLD_LOGIC
    postGamma = colorCorrectActive;
#else
    postGamma = colorCorrectActive || renderFbo;
#endif

    r.bits = R_OverbrightBits(c->bits, postGamma, c->hardwareGamma, c->fullscreen, c->colorBits);
    if (colorCorrectActive) {
        r.screen = ColorCorrectScale(c, r.bits);  /* RB_ColorCorrect */
    } else if (postGamma) {
        r.screen = R_OverbrightScale(r.bits);     /* RB_ColorCorrect, R-01 */
    } else {
        r.screen = RampScale(c, r.bits);
    }
    /* tr_sky.c DrawSkySide UNIFORM_BASECOLOR */
#ifdef R02_OLD_LOGIC
    r.sky = 1.0f * r.screen;
#else
    r.sky = R_OverbrightIdentityLight(r.bits) * r.screen;
#endif
    return r;
}

static int failures;

static void Check(int ok, const combo_t* c, const char* what, result_t a, result_t b) {
    if (ok) {
        return;
    }
    failures++;
    printf("FAIL %s: post %d cc %d fbo %d r_overBrightBits %d hwgamma %d fullscreen %d colorbits %d"
           " -> gl1 bits %d screen x%g sky %g, gl2 bits %d screen x%g sky %g\n",
           what, c->post, c->colorCorrect, c->fbo, c->bits, c->hardwareGamma, c->fullscreen, c->colorBits,
           a.bits, a.screen, a.sky, b.bits, b.screen, b.sky);
}

int main(void) {
    static const int colorBits[] = {32, 16};
    combo_t c;
    int n = 0, cb;

    for (c.post = 0; c.post < 2; c.post++)
    for (c.colorCorrect = 0; c.colorCorrect < 2; c.colorCorrect++)
    for (c.fbo = 0; c.fbo < 2; c.fbo++)
    for (c.bits = 0; c.bits < 4; c.bits++)
    for (c.hardwareGamma = 0; c.hardwareGamma < 2; c.hardwareGamma++)
    for (c.fullscreen = 0; c.fullscreen < 2; c.fullscreen++)
    for (cb = 0; cb < 2; cb++) {
        result_t g1, g2;
        int maxBits;

        c.colorBits = colorBits[cb];
        g1 = Gl1(&c);
        g2 = Gl2(&c);
        n++;

        Check(g1.bits == g2.bits, &c, "gl1 and gl2 keep different overbright bits", g1, g2);
        Check(g1.screen == g2.screen, &c, "gl1 and gl2 scale the screen differently", g1, g2);
        Check(g1.screen == R_OverbrightScale(g1.bits), &c, "gl1 screen scale is not the lightmap scale", g1, g2);
        Check(g2.screen == R_OverbrightScale(g2.bits), &c, "gl2 screen scale is not the lightmap scale", g1, g2);
        Check(g1.sky == 1.0f, &c, "gl1 skybox is not its texels", g1, g2);
        Check(g2.sky == 1.0f, &c, "gl2 skybox is not its texels", g1, g2);

        /* with an FBO nothing can drop the bits: only the colour depth clamps */
        maxBits = c.colorBits > 16 ? 2 : 1;
        if (c.fbo) {
            Check(g2.bits == MIN(c.bits, maxBits), &c, "gl2 drops overbright with an FBO", g1, g2);
        }
    }

    /* the pure functions on their own */
    Check(R_OverbrightBits(1, 0, 1, 1, 32) == 1, &c, "fullscreen hardware gamma keeps the bits", Gl1(&c), Gl2(&c));
    Check(R_OverbrightBits(1, 0, 1, 0, 32) == 0, &c, "windowed without a post pass drops the bits", Gl1(&c), Gl2(&c));
    Check(R_OverbrightBits(3, 1, 0, 0, 32) == 2, &c, "32 bit colour clamps to 2", Gl1(&c), Gl2(&c));
    Check(R_OverbrightBits(3, 1, 0, 0, 16) == 1, &c, "16 bit colour clamps to 1", Gl1(&c), Gl2(&c));
    Check(R_OverbrightBits(-1, 1, 0, 0, 32) == 0, &c, "negative bits clamp to 0", Gl1(&c), Gl2(&c));
    Check(!R_OverbrightWantsFbo(1, 1, 1, 32), &c, "fullscreen hardware gamma needs no FBO", Gl1(&c), Gl2(&c));
    Check(R_OverbrightWantsFbo(1, 1, 0, 32), &c, "windowed needs the FBO", Gl1(&c), Gl2(&c));
    Check(R_OverbrightIdentityLight(0) == 1.0f && R_OverbrightIdentityLight(1) == 0.5f &&
          R_OverbrightIdentityLight(2) == 0.25f, &c, "identityLight is 1 / 2^bits", Gl1(&c), Gl2(&c));
    Check(!R_OverbrightWantsFbo(0, 0, 0, 32), &c, "no overbright needs no FBO", Gl1(&c), Gl2(&c));

    if (failures) {
        printf("renderer overbright regression: %d failures in %d combinations\n", failures, n);
        return 1;
    }
    printf("renderer overbright regression: %d combinations OK\n", n);
    return 0;
}
