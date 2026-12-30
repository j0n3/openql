// SPDX-License-Identifier: GPL-2.0-or-later
// cc -DARCH_STRING='"x86_64"' tests/crosshair.c -lm -o crosshair
#include "../code/qcommon/crosshair.h"
#include <assert.h>

static struct {
    void* (*Malloc)(size_t);
} ri = {malloc};

#include "../code/renderercommon/tr_image_crosshair.h"

int Q_stricmp(const char* a, const char* b) {
    return strcmp(a, b);
}

static void checkMask(qboolean classic) {
    int w, h, x, y;
    byte* pixels = R_MakeRoundCrosshair(classic, &w, &h);
    int peak = classic ? 160 : 255;
    double area = 0, tint = 0;

    assert(w == h);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const byte* p = pixels + (y * w + x) * 4;
            assert(!memcmp(p, pixels + (x * w + y) * 4, 4));
            assert(!memcmp(p, pixels + (y * w + w - 1 - x) * 4, 4));
            assert(p[3] <= peak);
            assert(p[0] == p[1] && p[1] == p[2]);
            if (classic && p[3] < peak) {
                assert(!p[0]); // No white fringe around the black border.
            }
            area += (double)p[3] / peak;
            tint += (double)p[0] * p[3] / (255 * peak);
        }
    }
    assert(fabs(sqrt(area / M_PI) / w - (classic ? 7.0 / 64 : 0.25)) < 0.001);
    assert(fabs(sqrt(tint / M_PI) / w - (classic ? 2.2 / 64 : 0.25)) < 0.001);
    free(pixels);
}

static void checkDot(const chGeometry_t* g, int pass, float diameter) {
    const float* rect = g->rect[pass][0];
    assert(CH_IsDotPass(pass) && g->count[pass] == 1);
    assert(rect[0] == 960 - diameter && rect[1] == 540 - diameter);
    assert(rect[2] == diameter * 2 && rect[3] == diameter * 2);
}

int main(void) {
    chGeometry_t g;
    chStyle_t style = {0};
    byte replacement[64 * 64 * 4] = {0};

    assert(!R_IsStockCrosshair11("gfx/2d/crosshair11.png", replacement, 64, 64));
    checkMask(qfalse);
    checkMask(qtrue);
    style.shape = CH_SHAPE_DOT;
    style.dotSize = 10;
    style.outline = 1;
    style.outlineThickness = 1;
    CH_Build(&style, 1, 1, 960, 540, &g);
    assert(!g.count[CH_PASS_INNER] && !g.count[CH_PASS_OUTLINE]);
    checkDot(&g, CH_PASS_DOT, 10);
    checkDot(&g, CH_PASS_DOT_OUTLINE, 12);

    style.shape = CH_SHAPE_SQUARE;
    style.thickness = 2;
    style.gap = 8;
    style.outline = 0;
    CH_Build(&style, 1, 1, 960, 540, &g);
    assert(g.count[CH_PASS_INNER] == 4 && !g.count[CH_PASS_DOT]);
    style.dot = 1;
    CH_Build(&style, 0.5f, 1, 960, 540, &g);
    assert(g.count[CH_PASS_INNER] == 4 && !g.count[CH_PASS_DOT_OUTLINE]);
    checkDot(&g, CH_PASS_DOT, 5);
    puts("Crosshair tests passed");
    return 0;
}
