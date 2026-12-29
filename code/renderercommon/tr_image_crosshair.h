#ifndef TR_IMAGE_CROSSHAIR_H
#define TR_IMAGE_CROSSHAIR_H

#include "../qcommon/q_shared.h"

static qboolean R_IsStockCrosshair11(const char* name, const byte* rgba, int width, int height) {
    uint32_t hash = 2166136261u;
    int i;

    // The stock shader requests a .tga, which resolves to the .png on disk.
    if (width != 64 || height != 64 ||
        (Q_stricmp(name, "gfx/2d/crosshair11.tga") && Q_stricmp(name, "gfx/2d/crosshair11.png") &&
         Q_stricmp(name, "gfx/2d/crosshair11"))) {
        return qfalse;
    }

    // Match the original decoded RGBA (FNV-1a) to preserve custom replacements.
    for (i = 0; i < width * height * 4; i++) {
        hash = (hash ^ rgba[i]) * 16777619u;
    }
    return (qboolean)(hash == 0x1c892b9eu);
}

// Render the stock 14/64 diameter and its small tinted center at 4x resolution.
// The custom dot fills half the quad so the filtered edge has transparent padding.
static byte* R_MakeRoundCrosshair(qboolean classic, int* width, int* height) {
    const int size = classic ? 256 : 128;
    const float radius = classic ? 7.0f * 4 : size * 0.25f;
    const float centerRadius = 2.2f * 4;
    const int opacity = classic ? 160 : 255;
    byte* rgba = ri.Malloc(size * size * 4);
    int x, y;

    *width = *height = size;
    for (y = 0; y < size; y++) {
        for (x = 0; x < size; x++) {
            byte* pixel = rgba + (y * size + x) * 4;
            float dx = x + 0.5f - size * 0.5f;
            float dy = y + 0.5f - size * 0.5f;
            float distance = sqrtf(dx * dx + dy * dy);
            float alpha = MIN(1.0f, MAX(0.0f, radius + 0.5f - distance));
            float tint = classic ? MIN(1.0f, MAX(0.0f, centerRadius + 0.5f - distance)) : 1.0f;

            pixel[0] = pixel[1] = pixel[2] = (byte)(255 * tint + 0.5f);
            pixel[3] = (byte)(opacity * alpha + 0.5f);
        }
    }
    return rgba;
}

#endif
