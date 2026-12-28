/*
 * R-04: r_ssgi (code/renderergl2/glsl/ssgi_fp.glsl) must not turn a bad texel
 * or a lit wall into a light that burns the frame white.  Seen on oly_stadium
 * under preset-ultra (r_pbr 1, r_ssr 1, r_edgeChip 1, r_ssgi 1): white frost
 * along the foot of the hurdles and the walls, a white smear on the blue
 * barrier, fiery hurdles, and a yellow green wash around a start box.
 *
 * Three things, modelled here on the shaders' own arithmetic:
 *
 * 1. lightall's PBR path ends in sqrt(colour).  A channel a hair below zero
 *    (rounding, or a negative term somewhere in the sum) makes it NaN, which
 *    shows as nothing on screen but feeds the post process.  The fix takes the
 *    root of max(x, 0).
 * 2. A NaN texel of the lit frame was blitted into SSGI's low resolution copy
 *    and spread through every mip over it; the gather's min(lit, maxLight)
 *    returns the other operand for NaN on NVIDIA (GLSL leaves it undefined),
 *    so the patch became a light at 32 times white.  The fix: PASS_HOT draws
 *    the copy and gives no light for what is not finite.
 * 3. Texels near white on screen sent three times their colour (fire, lamps),
 *    judged with last frame's bounce in them: a wall the bounce lit close to
 *    white became a lamp, lit itself and its neighbours whiter, and in a few
 *    frames ran up to the cap.  The fix judges it, as lava already was,
 *    without last frame's bounce.
 *
 * From the repository root:
 *
 * cc tests/renderer_ssgi_regression.c -lm -o build/renderer-ssgi-test && build/renderer-ssgi-test
 *
 * -DR04_OLD_LOGIC models the shaders as they were before R-04; the test must
 * fail then.
 */
#include <math.h>
#include <stdio.h>

static int failures;

static void Check(int ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

/* the constants of ssgi_fp.glsl */
#define MAX_LIGHT 32.0f
#define EMISSIVE 3.0f

static float Smoothstep(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

static float NearWhite(float luma) {
    return EMISSIVE * Smoothstep(0.4f, 0.9f, luma) / (luma > 1.0f ? luma : 1.0f);
}

/* GLSL min() as NVIDIA evaluates it: the operand that is a number */
static float GpuMin(float a, float b) {
    if (isnan(a))
        return b;
    if (isnan(b))
        return a;
    return a < b ? a : b;
}

/* GLSL sqrt(): NaN below zero */
static float GpuSqrt(float x) {
    return x < 0.0f ? NAN : sqrtf(x);
}

/* 1: lightall's last step under USE_PBR */
static float LightallPbrOut(float linear) {
#ifdef R04_OLD_LOGIC
    return GpuSqrt(linear);
#else
    return GpuSqrt(linear > 0.0f ? linear : 0.0f);
#endif
}

/* 2: what PASS_HOT leaves in the low resolution copy, then what the gather
   takes from it (maxLight = MAX_LIGHT / exposure, exposure 1 here) */
static float HotCopy(float frame) {
#ifdef R04_OLD_LOGIC
    return frame; /* a blit */
#else
    if (isnan(frame) || isinf(frame))
        return 0.0f;
    return frame > 0.0f ? frame : 0.0f;
#endif
}

static float Gathered(float frame) {
    return GpuMin(HotCopy(frame), MAX_LIGHT);
}

/* 3: a white wall facing itself across a corner.  Each frame its pixel shows
   its direct light plus last frame's bounce times its albedo; the gather sends
   that back, times the share of the hemisphere the wall fills, the strength,
   and the emitter rule.  Grey (luma = value), exposure 1. */
static float WallAfter(int frames, float direct) {
    const float albedo = 0.85f, share = 0.35f, strength = 2.0f;
    float bounce = 0.0f, shown = direct;
    int i;

    for (i = 0; i < frames; i++) {
        float own = shown - bounce > 0.0f ? shown - bounce : 0.0f;
        float send;

        shown = shown < MAX_LIGHT ? shown : MAX_LIGHT;
#ifdef R04_OLD_LOGIC
        send = shown * (shown / (shown + 0.05f) + NearWhite(shown));
#else
        send = shown * shown / (shown + 0.05f) + own * NearWhite(own);
#endif
        bounce = strength * share * send;
        shown = direct + albedo * bounce;
    }
    return shown;
}

int main(void) {
    float out = LightallPbrOut(-1e-7f);
    float lamp;

    Check(!isnan(out) && out == 0.0f, "lightall PBR: the root of a hair below zero is 0, not NaN");
    Check(LightallPbrOut(0.25f) == 0.5f, "lightall PBR: the root of a plain colour is unchanged");

    Check(Gathered(NAN) == 0.0f, "ssgi: a NaN texel of the frame sends no light (was MAX_LIGHT)");
    Check(Gathered(INFINITY) == 0.0f, "ssgi: an Inf texel of the frame sends no light");
    Check(Gathered(-1.0f) == 0.0f, "ssgi: a texel below zero sends no light");
    Check(Gathered(0.6f) == 0.6f, "ssgi: a plain texel sends its colour");

    /* a wall in sunlight that shows 0.45 by itself must settle well below the
       cap, and not much above what one bounce gives */
    Check(WallAfter(200, 0.45f) < 2.0f, "ssgi: a sunlit white wall settles below 2x white");
    Check(WallAfter(200, 0.45f) - WallAfter(100, 0.45f) < 1e-3f, "ssgi: and stays there");

    /* a real emitter, near white without any bounce, still sends its extra */
    lamp = 0.95f * NearWhite(0.95f);
    Check(lamp > 2.5f, "ssgi: a texel near white by itself still sends about 3x its colour");

    printf("WallAfter(200) = %.3f\n", WallAfter(200, 0.45f));
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("renderer ssgi regression OK\n");
    return 0;
}
