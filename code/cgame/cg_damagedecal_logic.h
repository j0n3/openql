/*
===========================================================================
Copyright (C) 2026 OpenQL contributors

This file is part of OpenQL source code.

OpenQL source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenQL source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenQL source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

/*
FX-70: the bookkeeping of the damage decals (cg_damagedecals.c) that needs
neither engine nor renderer, in a header so tests/impactfx_regression.c can
check it: when a decal fades and goes, which slot a new one takes, which
light direction tile it uses, and which variants a material and a weapon
choose from.  Plain C, no cgame headers.
*/
#ifndef CG_DAMAGEDECAL_LOGIC_H
#define CG_DAMAGEDECAL_LOGIC_H

#include <math.h>

#ifdef _MSC_VER
#define DD_INLINE __inline
#else
#define DD_INLINE inline
#endif

#define DD_POOL_MAX 1024 // cg_damageDecalsMax at most
#define DD_POOL_MIN 16
#define DD_VARIANTS 8    // columns of gfx/impact/dmg_*.png (gen_impact_assets.py DMG_VARIANTS)
#define DD_AZIMUTHS 8    // rows: the light from k * 45 degrees round the decal

// the variants, in the atlas' column order
enum { DDV_CRATER, DDV_POCKED, DDV_CRACKS, DDV_SCORCH, DDV_SCRAPES, DDV_GOUGE, DDV_PIT, DDV_CHIPPED };

// the impact debris materials (cg_impactdebris.c dbrMatId_t, same order)
enum { DD_MAT_STONE, DD_MAT_METAL, DD_MAT_WOOD, DD_MAT_DIRT, DD_MAT_SNOW, DD_NUM_MATS };

// what hit
enum { DD_HIT_EXPLOSIVE, DD_HIT_RAIL, DD_HIT_BULLET, DD_NUM_HITS };

typedef struct {
    int born; // the time it was made (ms)
    int life; // how long it lasts from then (ms); 0: a free slot
} ddAge_t;

/*
How strong a decal is at age (ms) of life: full for the first two thirds,
then down to nothing along a smooth curve; 0 before it was born and once its
life is over.
*/
static DD_INLINE float DD_FadeAt(int age, int life) {
    int fade = life / 3, left = life - age;
    float f;

    if (life <= 0 || age < 0 || left <= 0) {
        return 0.0f;
    }
    if (left >= fade || fade <= 0) {
        return 1.0f;
    }
    f = (float)left / (float)fade;
    return f * f * (3.0f - 2.0f * f);
}

/* Is the slot free at now (never used, over, or born after now: a seek back). */
static DD_INLINE int DD_SlotFree(const ddAge_t* a, int now) {
    return a->life <= 0 || now - a->born >= a->life || a->born > now;
}

/*
The slot a new decal takes among the first count: a free one if there is
one, else the oldest (the full pool drops its oldest mark).
*/
static DD_INLINE int DD_PickSlot(const ddAge_t* ages, int count, int now) {
    int i, oldest = 0;

    for (i = 0; i < count; i++) {
        if (DD_SlotFree(&ages[i], now)) {
            return i;
        }
        if (ages[i].born < ages[oldest].born) {
            oldest = i;
        }
    }
    return oldest;
}

/* The atlas row of a light that comes from angle (radians, 0 along +s, pi/2 along +t). */
static DD_INLINE int DD_AzimuthBin(float angle) {
    const float step = 6.28318531f / DD_AZIMUTHS;
    int k = (int)floorf(angle / step + 0.5f);

    k %= DD_AZIMUTHS;
    return k < 0 ? k + DD_AZIMUTHS : k;
}

/* What a material shows when a weapon hits it: up to four variants, -1 ends. */
static const signed char ddVariantSets[DD_NUM_MATS][DD_NUM_HITS][4] = {
    /* stone */ {{DDV_CRATER, DDV_POCKED, DDV_CRACKS, DDV_SCORCH}, {DDV_POCKED, DDV_CRACKS, -1, -1}, {DDV_PIT, DDV_CHIPPED, -1, -1}},
    /* metal */ {{DDV_SCORCH, DDV_SCRAPES, DDV_GOUGE, -1}, {DDV_SCRAPES, DDV_GOUGE, -1, -1}, {DDV_PIT, DDV_SCRAPES, -1, -1}},
    /* wood  */ {{DDV_POCKED, DDV_SCORCH, DDV_GOUGE, -1}, {DDV_GOUGE, DDV_POCKED, -1, -1}, {DDV_CHIPPED, DDV_PIT, -1, -1}},
    /* dirt  */ {{DDV_POCKED, DDV_SCORCH, -1, -1}, {DDV_POCKED, -1, -1, -1}, {DDV_CHIPPED, -1, -1, -1}},
    /* snow  */ {{DDV_POCKED, DDV_SCORCH, -1, -1}, {DDV_POCKED, -1, -1, -1}, {DDV_CHIPPED, -1, -1, -1}},
};

/* A variant for the material and the weapon, from r in 0..1. */
static DD_INLINE int DD_PickVariant(int mat, int hit, float r) {
    const signed char* set;
    int n = 0;

    if (mat < 0 || mat >= DD_NUM_MATS) {
        mat = DD_MAT_STONE;
    }
    if (hit < 0 || hit >= DD_NUM_HITS) {
        hit = DD_HIT_EXPLOSIVE;
    }
    set = ddVariantSets[mat][hit];
    while (n < 4 && set[n] >= 0) {
        n++;
    }
    n = (int)(r * n) < n ? (int)(r * n) : n - 1;
    return set[n < 0 ? 0 : n];
}

/* The radius of a decal (units) from r in 0..1: 0.75..1.3 of the weapon's own. */
static DD_INLINE float DD_Radius(int hit, float r) {
    static const float base[DD_NUM_HITS] = {26.0f, 10.0f, 4.0f};

    if (hit < 0 || hit >= DD_NUM_HITS) {
        hit = DD_HIT_EXPLOSIVE;
    }
    return base[hit] * (0.75f + 0.55f * r);
}

/* The atlas texture coordinates of (s, t) in 0..1 of a decal's own tile. */
static DD_INLINE void DD_TileST(int variant, int azimuth, float s, float t, float* out) {
    s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    out[0] = (variant + s) / (float)DD_VARIANTS;
    out[1] = (azimuth + t) / (float)DD_AZIMUTHS;
}

#endif
