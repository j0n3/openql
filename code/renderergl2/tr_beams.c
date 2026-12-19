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
// tr_beams.c -- the light tricks of the maps
//
// The maps fake light with additive, unlightmapped world surfaces.  Each
// family is found by one rule for every map (Beam_ShaderFamily):
//
// - beams: a cone of light under a lamp (brushes, patches or a misc_model
//   of one: textures/sfx/beam, beam_dusty2, models/mapobjects/spotlamp/beam),
//   a shaft, a god ray plane, an autosprite2 ray ribbon;
// - flares: a halo, corona or bulb sprite at a lamp (autosprite: proto2/flare,
//   gratelamp_flare, slamp3, lightbulb2);
// - glows: a lamp's glow card (its image dark at its border: bot_flare2,
//   glow_orange) or the glowing shell of a lamp shade (slamp2).
//
// Drawn as they are they are hard edged: a cone is a hollow shell with an
// outline and a hard line where it goes into the floor, a card is a flat card
// edge on, a halo cuts into its lamp and fills the view near it.  When the
// map loads, the surfaces of such shaders are joined into pieces by their
// shared vertices, and each piece gets a shape: a cone or a shaft (axis,
// length, radius at both ends), a sheet, a ribbon, a sprite.  Then:
//
// - r_softBeams (0 off, 1 always, 2 demos only): the generic program fades
//   each by its shape (volumes towards their silhouette and along their
//   length, sheets and cards as they turn edge on, ray ribbons across their
//   width, flares as the eye comes into them) and all where they meet the scene
//   (the soft sprites' depth copy).  Beams get an optional slow dust.  The
//   middle keeps its brightness.
//
// - r_beamLights (0 off, 1 always, 2 demos only): each cone, and each shaft
//   or ray that falls down, also gets a spot light along its axis with the
//   angle, the reach and the colour of the beam and its image.  It lights
//   models (folded into their light grid light, as the dynamic lights are)
//   and the smoke, never the world: the lightmap already holds the lamp.
//   With cg_occludedFx culling (live play by default) a lamp the viewer
//   cannot see lights nothing.  Flares and glows light the smoke only, a
//   little: the light grid already holds their lamp for the models.
//
// beamList lists them for the loaded map.

#include "tr_local.h"

void R_LoadImage(const char* name, byte** pic, int* width, int* height, GLenum* picFormat, int* numMips);

cvar_t* r_softBeams;
cvar_t* r_beamLights;
static cvar_t* r_softBeamsEdge;
static cvar_t* r_softBeamsFalloff;
static cvar_t* r_softBeamsDepth;
static cvar_t* r_softBeamsDust;
cvar_t* r_beamLightsScale;

static const char* beamKindNames[BEAM_KINDS] = {"cone", "shaft", "sheet", "ribbon", "sprite", "thin"};
static const char* beamFamilyNames[BF_FAMILIES] = {"beam", "flare", "glow"};
static const char* beamLightNames[] = {"-", "spot", "smoke"};

// the lights of the last world scene, for beamList active
static struct {
    int num;
    short beams[MAX_BEAM_LIGHTS];
    float fade[MAX_BEAM_LIGHTS];
    vec3_t vieworg;
    qboolean culls;
} lastScene;

static void R_BeamList_f(void);

void R_BeamsInit(void) {
    r_softBeams = ri.Cvar_Get("r_softBeams", "0", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_softBeams, "Light tricks of the maps (light cones and shafts, god ray planes, lamp flares and glow cards): fade them out by their shape (cones towards their outline and along their length, cards as they turn edge on, flares as the eye comes into them) and where they meet the walls and the floor, instead of hard edges. 0 off, 1 always, 2 only while a demo plays, 3 debug: green what is kept, red what the outline and length fade take, blue what the depth fade takes.");
    ri.Cvar_CheckRange(r_softBeams, 0, 3, qtrue);

    r_softBeamsEdge = ri.Cvar_Get("r_softBeamsEdge", "0.7", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_softBeamsEdge, "Soft beams: how far in from its outline a beam fades, as the part of its thickness an eye ray crosses there, 0.05 (a thin rim) to 1 (all of it but the middle).");
    ri.Cvar_CheckRange(r_softBeamsEdge, 0.05f, 1.0f, qfalse);

    r_softBeamsFalloff = ri.Cvar_Get("r_softBeamsFalloff", "0", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_softBeamsFalloff, "Soft beams: how much more a beam thins out towards its far end than its own image does, 0 (no more) to 1 (to nothing). Above 0 it also dims the middle of the beam.");
    ri.Cvar_CheckRange(r_softBeamsFalloff, 0.0f, 1.0f, qfalse);

    r_softBeamsDepth = ri.Cvar_Get("r_softBeamsDepth", "24", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_softBeamsDepth, "Soft beams: the length in units over which a beam fades out to its far end, where it meets the floor or the wall it points at, 2 to 128. Where something else cuts into a beam it fades over a quarter of its radius there, so a wall behind a beam does not dim it.");
    ri.Cvar_CheckRange(r_softBeamsDepth, 2.0f, 128.0f, qfalse);

    r_softBeamsDust = ri.Cvar_Get("r_softBeamsDust", "0.12", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_softBeamsDust, "Soft beams: slow dust drifting through the beams, as a part of their brightness, 0 (none) to 0.5.");
    ri.Cvar_CheckRange(r_softBeamsDust, 0.0f, 0.5f, qfalse);

    r_beamLights = ri.Cvar_Get("r_beamLights", "0", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_beamLights, "Light cones and falling light shafts of the maps light the players, the models and the smoke in them, as a spot light at the lamp (the world already has it in its lightmap); lamp flares and glows light the smoke a little. 0 off, 1 always, 2 only while a demo plays. A lamp the viewer cannot see lights nothing where cg_occludedFx culls.");
    ri.Cvar_CheckRange(r_beamLights, 0, 2, qtrue);

    r_beamLightsScale = ri.Cvar_Get("r_beamLightsScale", "1", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_beamLightsScale, "Beam lights: their strength, 0 to 2.");
    ri.Cvar_CheckRange(r_beamLightsScale, 0.0f, 2.0f, qfalse);

    ri.Cmd_AddCommand("beamList", R_BeamList_f);
}

/*
===============================================================================
Detection
===============================================================================
*/

static qboolean Beam_NameHas(const char* name, const char** words, int numWords) {
    char lower[MAX_QPATH];
    int i;

    Q_strncpyz(lower, name, sizeof(lower));
    Q_strlwr(lower);
    for (i = 0; i < numWords; i++) {
        if (strstr(lower, words[i]))
            return qtrue;
    }
    return qfalse;
}

// the words of each family, in the name of the shader or of its first image
static const char* beamWords[] = {"beam", "lightray", "light_ray", "godray", "god_ray", "sunray", "sun_ray", "lightcone", "light_cone", "spotlight",
                                  "lightshaft", "light_shaft", "volumetric"};
static const char* lampWords[] = {"flare", "corona", "halo", "glow", "bulb", "lamp", "light"};
// additive effects that are no light: fire, water and air, markers and pads
// (substrings: none of them may hide in a light's name, as dust does in beam_dusty2
// and arrow in beam_narrow)
static const char* notWords[] = {"flame", "fire", "smoke", "steam", "mist", "bubble", "rain", "snow", "lava", "spark", "tele", "jump",
                                 "accel", "pad", "spawn", "target", "item", "screen", "cobweb", "portal", "swirl", "zap", "tesla"};

#define BEAM_NAMES(sh, st, words) \
    (Beam_NameHas((sh)->name, words, ARRAY_LEN(words)) || ((st)->bundle[0].image[0] && Beam_NameHas((st)->bundle[0].image[0]->imgName, words, ARRAY_LEN(words))))

static int Beam_Deform(const shader_t* sh) {
    int i;

    for (i = 0; i < sh->numDeforms; i++)
        if (sh->deforms[i].deformation == DEFORM_AUTOSPRITE || sh->deforms[i].deformation == DEFORM_AUTOSPRITE2)
            return sh->deforms[i].deformation;
    return DEFORM_NONE;
}

/*
The family of a shader, -1 for none.  All of them are drawn (not sky, portal
or nodraw) with every stage additive (one one, or src_alpha one), writing no
depth, with no lightmap and no environment map first (a lamp's glass).  Then by
name, of the shader or of its first image, with no word of fire, water or
air, of a marker or a pad in it:
- a beam word: a beam (cones, shafts, god ray planes and ribbons);
- a lamp word and an autosprite: a flare;
- a lamp word otherwise: a glow, kept for a piece that is a card with an
  image dark at its border (Beam_ShaderImage) or a short shell round a lamp
  (a lamp shade); a glowing panel is neither.
Opaque wooden beams and support beams fail the blend test.
*/
static int Beam_ShaderFamily(const shader_t* sh) {
    const shaderStage_t* first = sh->stages[0];
    int i;

    if (sh->isSky || sh->isPortal || sh->numUnfoggedPasses < 1 || sh->numUnfoggedPasses > 3 || sh->defaultShader || !first)
        return -1;
    for (i = 0; i < sh->numUnfoggedPasses; i++) {
        const shaderStage_t* st = sh->stages[i];
        unsigned int src, dst;

        if (!st || !st->active)
            return -1;
        // a lightmap; an environment map as the first stage is a lamp's glass (a shine over a glow is fine)
        if (st->bundle[0].isLightmap || st->bundle[1].isLightmap || (i == 0 && st->bundle[0].tcGen == TCGEN_ENVIRONMENT_MAPPED))
            return -1;
        src = st->stateBits & GLS_SRCBLEND_BITS;
        dst = st->stateBits & GLS_DSTBLEND_BITS;
        if (dst != GLS_DSTBLEND_ONE || (src != GLS_SRCBLEND_ONE && src != GLS_SRCBLEND_SRC_ALPHA))
            return -1;
        if (st->stateBits & (GLS_DEPTHMASK_TRUE | GLS_ATEST_BITS))
            return -1;
    }
    if (BEAM_NAMES(sh, first, notWords))
        return -1;
    if (BEAM_NAMES(sh, first, beamWords))
        return BF_BEAM;
    if (BEAM_NAMES(sh, first, lampWords))
        return Beam_Deform(sh) != DEFORM_NONE ? BF_FLARE : BF_GLOW;
    return -1;
}

/*
The colour of a shader as drawn: the mean colour of its first image (the
brightest channel scaled to 1), times a constant rgbGen; how bright the
bright part of it is (the mean of its brightest quarter); and whether it
fades out to its border (the mean of its outer eighth under 0.3 of that), as
a glow does.
*/
static void Beam_ShaderImage(const shader_t* sh, vec3_t color, float* brightness, qboolean* darkBorder) {
    const shaderStage_t* st = sh->stages[0];
    byte* pic = NULL;
    int width = 0, height = 0, numMips = 0, i, n;
    GLenum format = 0;
    double sum[3] = {0, 0, 0};
    int hist[256];
    float m, bright = 0.35f;

    VectorSet(color, 1.0f, 1.0f, 1.0f);
    *darkBorder = qfalse;
    if (st && st->bundle[0].image[0] && st->bundle[0].image[0]->imgName[0] != '*')
        R_LoadImage(st->bundle[0].image[0]->imgName, &pic, &width, &height, &format, &numMips);

    if (pic && format == GL_RGBA8 && width > 0 && height > 0) {
        double top = 0.0, border = 0.0;
        int want, got = 0, l, numBorder = 0, bw = MAX(width / 8, 1), bh = MAX(height / 8, 1);

        Com_Memset(hist, 0, sizeof(hist));
        n = width * height;
        for (i = 0; i < n; i++) {
            const byte* p = pic + i * 4;
            int x = i % width, y = i / width, v = MAX(p[0], MAX(p[1], p[2]));
            sum[0] += p[0];
            sum[1] += p[1];
            sum[2] += p[2];
            hist[v]++;
            if (x < bw || x >= width - bw || y < bh || y >= height - bh) {
                border += v;
                numBorder++;
            }
        }
        // the mean of the brightest quarter of the texels
        want = MAX(n / 4, 1);
        for (l = 255; l >= 0 && got < want; l--) {
            int take = MIN(hist[l], want - got);
            top += (double)take * l;
            got += take;
        }
        bright = (float)(top / got / 255.0);
        *darkBorder = bright > 0.05f && border / MAX(numBorder, 1) / 255.0 < 0.3 * bright;
        VectorSet(color, (float)(sum[0] / n), (float)(sum[1] / n), (float)(sum[2] / n));
    }
    if (pic)
        ri.Free(pic);

    if (st && st->rgbGen == CGEN_CONST) {
        for (i = 0; i < 3; i++)
            color[i] *= st->constantColor[i] / 255.0f;
        bright *= MAX(st->constantColor[0], MAX(st->constantColor[1], st->constantColor[2])) / 255.0f;
    }
    m = MAX(color[0], MAX(color[1], color[2]));
    if (m > 0.0f)
        VectorScale(color, 1.0f / m, color);
    else
        VectorSet(color, 1.0f, 1.0f, 1.0f);
    *brightness = Com_Clamp(0.0f, 1.0f, bright);
}

/* the eigen vectors of a symmetric 3x3 matrix, Jacobi rotations; values in d, vectors in the columns of v */
static void Beam_Eigen(double a[3][3], double d[3], double v[3][3]) {
    int i, j, sweep;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            v[i][j] = (i == j);
    for (sweep = 0; sweep < 32; sweep++) {
        double off = fabs(a[0][1]) + fabs(a[0][2]) + fabs(a[1][2]);
        int p, q;

        if (off < 1e-9)
            break;
        for (p = 0; p < 2; p++) {
            for (q = p + 1; q < 3; q++) {
                double theta, t, c, s;
                int k;

                if (fabs(a[p][q]) < 1e-12)
                    continue;
                theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
                t = (theta >= 0 ? 1.0 : -1.0) / (fabs(theta) + sqrt(theta * theta + 1.0));
                c = 1.0 / sqrt(t * t + 1.0);
                s = t * c;
                for (k = 0; k < 3; k++) {
                    double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (k = 0; k < 3; k++) {
                    double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (k = 0; k < 3; k++) {
                    double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    for (i = 0; i < 3; i++)
        d[i] = a[i][i];
}

typedef struct {
    srfBspSurface_t* srf;
    msurface_t* surf;
    int parent;
} beamCand_t;

static int Beam_Find(beamCand_t* c, int i) {
    while (c[i].parent != i) {
        c[i].parent = c[c[i].parent].parent;
        i = c[i].parent;
    }
    return i;
}

static unsigned int Beam_HashPoint(const int q[3], const shader_t* sh) {
    unsigned int h = (unsigned int)(q[0] * 73856093) ^ (unsigned int)(q[1] * 19349663) ^ (unsigned int)(q[2] * 83492791);
    return h ^ (unsigned int)(((uintptr_t)sh) >> 4) * 2654435761u;
}

static srfBspSurface_t* Beam_SurfaceData(msurface_t* surf) {
    if (!surf->data)
        return NULL;
    switch (*surf->data) {
        case SF_FACE:
        case SF_GRID:
        case SF_TRIANGLES:
            return (srfBspSurface_t*)surf->data;
        default:
            return NULL;
    }
}

typedef struct {
    vec3_t axis;     // from end 0 to end 1
    vec3_t c0, c1;   // the centres of the two ends, on the axis
    float length, r0, r1;
    float flat;      // how far the ends are from flat rings square to the axis: 0 for a perfect fit
} beamFit_t;

#define BEAM_FOR_VERTS(cand, members, numMembers, v)                    \
    for (int bi_ = 0; bi_ < (numMembers); bi_++)                        \
        for (int bj_ = 0; bj_ < (cand)[(members)[bi_]].srf->numVerts; bj_++) \
            if (((v) = (cand)[(members)[bi_]].srf->verts[bj_].xyz), 1)

/*
A cone along one axis, refined from a first guess: the vertices of each end
(the last fifth of the length) have a centre, and the line through the two
centres is the next guess.  A cone whose wide end is not centred on the
spread of its vertices (the spot lamp model's beam) still comes out along its
true axis.
*/
static void Beam_RingFit(beamCand_t* cand, const int* members, int numMembers, const vec3_t center, const vec3_t seed, beamFit_t* f) {
    const float* v;
    vec3_t axis, s0, s1;
    float tmin = 0.0f, tmax = 0.0f, d0, d1, var0, var1;
    int it, n0, n1;

    VectorCopy(seed, axis);
    for (it = 0; it < 5; it++) {
        vec3_t e, d;

        tmin = 1e30f;
        tmax = -1e30f;
        BEAM_FOR_VERTS(cand, members, numMembers, v) {
            float t;
            VectorSubtract(v, center, e);
            t = DotProduct(e, axis);
            tmin = MIN(tmin, t);
            tmax = MAX(tmax, t);
        }
        VectorClear(s0);
        VectorClear(s1);
        n0 = n1 = 0;
        var0 = var1 = 0.0f;
        BEAM_FOR_VERTS(cand, members, numMembers, v) {
            float t;
            VectorSubtract(v, center, e);
            t = DotProduct(e, axis);
            if (t < tmin + 0.2f * (tmax - tmin)) {
                VectorAdd(s0, v, s0);
                n0++;
            }
            if (t > tmax - 0.2f * (tmax - tmin)) {
                VectorAdd(s1, v, s1);
                n1++;
            }
        }
        if (!n0 || !n1)
            break;
        VectorScale(s0, 1.0f / n0, s0);
        VectorScale(s1, 1.0f / n1, s1);
        if (it == 4)
            break;
        VectorSubtract(s1, s0, d);
        if (VectorNormalize(d) < 0.001f)
            break;
        VectorCopy(d, axis);
    }

    VectorCopy(axis, f->axis);
    f->length = tmax - tmin;
    // how much the ends wander along the axis, and their radii about the axis
    d0 = d1 = 0.0f;
    f->r0 = f->r1 = 0.0f;
    var0 = var1 = 0.0f;
    n0 = n1 = 0;
    BEAM_FOR_VERTS(cand, members, numMembers, v) {
        vec3_t e;
        float t;
        VectorSubtract(v, center, e);
        t = DotProduct(e, axis);
        if (t < tmin + 0.2f * f->length) {
            float a;
            VectorSubtract(v, s0, e);
            a = DotProduct(e, axis);
            var0 += a * a;
            VectorMA(e, -a, axis, e);
            f->r0 += VectorLength(e);
            n0++;
        }
        if (t > tmax - 0.2f * f->length) {
            float a;
            VectorSubtract(v, s1, e);
            a = DotProduct(e, axis);
            var1 += a * a;
            VectorMA(e, -a, axis, e);
            f->r1 += VectorLength(e);
            n1++;
        }
    }
    if (n0) {
        f->r0 /= n0;
        d0 = sqrtf(var0 / n0);
    }
    if (n1) {
        f->r1 /= n1;
        d1 = sqrtf(var1 / n1);
    }
    f->flat = (d0 + d1) / MAX(f->length, 0.001f);
    // the end centres moved out to the ends
    {
        vec3_t e;
        VectorSubtract(s0, center, e);
        VectorMA(s0, tmin - DotProduct(e, axis), axis, f->c0);
        VectorSubtract(s1, center, e);
        VectorMA(s1, tmax - DotProduct(e, axis), axis, f->c1);
    }
}

/*
Fits a cone to the vertices of one piece.  Each axis of their spread is
tried as the first guess of Beam_RingFit; the fit whose ends are the
flattest rings wins.  A piece whose spread has no thickness is a flat sheet.
*/
static void Beam_Fit(beam_t* b, beamCand_t* cand, const int* members, int numMembers) {
    double mean[3] = {0, 0, 0}, cov[3][3], d[3], v[3][3];
    vec3_t center;
    beamFit_t best, fit;
    const float* p;
    int total = 0, i, k, order[3];

    ClearBounds(b->mins, b->maxs);
    BEAM_FOR_VERTS(cand, members, numMembers, p) {
        for (k = 0; k < 3; k++)
            mean[k] += p[k];
        AddPointToBounds(p, b->mins, b->maxs);
        total++;
    }
    for (k = 0; k < 3; k++)
        mean[k] /= MAX(total, 1);
    Com_Memset(cov, 0, sizeof(cov));
    BEAM_FOR_VERTS(cand, members, numMembers, p) {
        double e[3];
        int a, c;
        for (k = 0; k < 3; k++)
            e[k] = p[k] - mean[k];
        for (a = 0; a < 3; a++)
            for (c = 0; c < 3; c++)
                cov[a][c] += e[a] * e[c];
    }
    Beam_Eigen(cov, d, v);

    // largest first
    order[0] = 0;
    order[1] = 1;
    order[2] = 2;
    for (i = 0; i < 2; i++)
        for (k = i + 1; k < 3; k++)
            if (d[order[k]] > d[order[i]]) {
                int t = order[i];
                order[i] = order[k];
                order[k] = t;
            }
    VectorSet(center, (float)mean[0], (float)mean[1], (float)mean[2]);

    if (d[order[2]] < 0.02 * d[order[1]]) {
        // a flat sheet: its normal is the axis of the fade
        vec3_t axis;
        float rmax = 0.0f;

        b->kind = BEAM_SHEET;
        VectorSet(axis, (float)v[0][order[0]], (float)v[1][order[0]], (float)v[2][order[0]]);
        Beam_RingFit(cand, members, numMembers, center, axis, &best);
        BEAM_FOR_VERTS(cand, members, numMembers, p) {
            vec3_t e;
            VectorSubtract(p, center, e);
            rmax = MAX(rmax, VectorLength(e));
        }
        b->length = best.length;
        b->r0 = b->r1 = rmax;
        b->halfAngle = 0.0f;
        VectorCopy(center, b->apex);
        VectorSet(b->axis, (float)v[0][order[2]], (float)v[1][order[2]], (float)v[2][order[2]]);
        VectorNormalize(b->axis);
        return;
    }

    best.flat = 1e30f;
    best.length = 0.0f;
    for (i = 0; i < 3; i++) {
        vec3_t seed;
        VectorSet(seed, (float)v[0][order[i]], (float)v[1][order[i]], (float)v[2][order[i]]);
        VectorNormalize(seed);
        Beam_RingFit(cand, members, numMembers, center, seed, &fit);
        if (fit.length >= 8.0f && fit.flat < best.flat)
            best = fit;
    }
    if (best.length <= 0.0f)
        Beam_RingFit(cand, members, numMembers, center, (vec3_t){(float)v[0][order[0]], (float)v[1][order[0]], (float)v[2][order[0]]}, &best);

    // narrow end first; a shaft points down (a ray of light comes from above)
    if (best.r0 > best.r1 + 0.5f || (fabsf(best.r0 - best.r1) <= 0.5f && best.axis[2] > 0.0f)) {
        vec3_t t;
        float r = best.r0;
        best.r0 = best.r1;
        best.r1 = r;
        VectorCopy(best.c0, t);
        VectorCopy(best.c1, best.c0);
        VectorCopy(t, best.c1);
        VectorNegate(best.axis, best.axis);
    }
    VectorCopy(best.axis, b->axis);
    VectorCopy(best.c0, b->apex);
    b->length = best.length;
    b->r0 = best.r0;
    b->r1 = best.r1;

    b->kind = BEAM_SHAFT;
    b->halfAngle = 0.0f;
    if (MAX(b->r0, b->r1) < 6.0f) {
        b->kind = BEAM_THIN;
    } else if (b->length >= 24.0f && b->r1 >= 1.25f * b->r0 + 2.0f) {
        b->halfAngle = RAD2DEG(atan2f(b->r1 - b->r0, b->length));
        if (b->halfAngle >= 2.0f && b->halfAngle <= 65.0f)
            b->kind = BEAM_CONE;
        else
            b->halfAngle = 0.0f;
    }
}

static mnode_t* Beam_PointInLeaf(world_t* w, const vec3_t p) {
    mnode_t* node = w->nodes;

    while (node->contents == CONTENTS_NODE)
        node = node->children[DotProduct(p, node->plane->normal) - node->plane->dist > 0 ? 0 : 1];
    return node;
}

/*
A piece of an autosprite shader is one quad, turned to face the eye when
drawn.  A sprite (autosprite): its centre and its radius.  A ribbon
(autosprite2, turned about its long axis): that axis, pointing down (rays
come from above), its top as the apex and its half width.
*/
static void Beam_FitSprite(beam_t* b, beamCand_t* cand, const int* members, int numMembers, int deform) {
    double mean[3] = {0, 0, 0}, cov[3][3], d[3], v[3][3];
    vec3_t center, ax, side;
    const float* p;
    float tmin = 1e30f, tmax = -1e30f, smax = 0.0f, rmax = 0.0f;
    int total = 0, k, big = 0, mid;

    ClearBounds(b->mins, b->maxs);
    BEAM_FOR_VERTS(cand, members, numMembers, p) {
        for (k = 0; k < 3; k++)
            mean[k] += p[k];
        AddPointToBounds(p, b->mins, b->maxs);
        total++;
    }
    for (k = 0; k < 3; k++)
        mean[k] /= MAX(total, 1);
    VectorSet(center, (float)mean[0], (float)mean[1], (float)mean[2]);
    b->halfAngle = 0.0f;

    if (deform == DEFORM_AUTOSPRITE) {
        BEAM_FOR_VERTS(cand, members, numMembers, p) {
            vec3_t e;
            VectorSubtract(p, center, e);
            rmax = MAX(rmax, VectorLength(e));
        }
        b->kind = BEAM_SPRITE;
        VectorCopy(center, b->apex);
        VectorSet(b->axis, 0.0f, 0.0f, -1.0f);
        b->length = 0.0f;
        // a square's corner is sqrt(2) its half side out
        b->r0 = b->r1 = rmax * 0.7071f;
        return;
    }

    Com_Memset(cov, 0, sizeof(cov));
    BEAM_FOR_VERTS(cand, members, numMembers, p) {
        double e[3];
        int i, j;
        for (k = 0; k < 3; k++)
            e[k] = p[k] - mean[k];
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++)
                cov[i][j] += e[i] * e[j];
    }
    Beam_Eigen(cov, d, v);
    for (k = 1; k < 3; k++)
        if (d[k] > d[big])
            big = k;
    mid = (big + 1) % 3;
    if (d[(big + 2) % 3] > d[mid])
        mid = (big + 2) % 3;
    VectorSet(ax, (float)v[0][big], (float)v[1][big], (float)v[2][big]);
    VectorNormalize(ax);
    if (ax[2] > 0.0f)
        VectorNegate(ax, ax);
    VectorSet(side, (float)v[0][mid], (float)v[1][mid], (float)v[2][mid]);
    VectorNormalize(side);
    BEAM_FOR_VERTS(cand, members, numMembers, p) {
        vec3_t e;
        float t;
        VectorSubtract(p, center, e);
        t = DotProduct(e, ax);
        tmin = MIN(tmin, t);
        tmax = MAX(tmax, t);
        smax = MAX(smax, fabsf(DotProduct(e, side)));
    }
    b->kind = BEAM_RIBBON;
    VectorCopy(ax, b->axis);
    VectorMA(center, tmin, ax, b->apex);
    b->length = tmax - tmin;
    b->r0 = b->r1 = smax;
}

/*
Where a beam ends, as a part of its length: at its far end, or before it where
its axis runs into the world's structural solids (many cones go into the
floor).  A hit in the near half is something in its way, not its end.
*/
static float Beam_EndOfAxis(world_t* w, const beam_t* b) {
    const int steps = 64;
    int i;

    for (i = steps / 2; i <= steps; i++) {
        vec3_t p;
        VectorMA(b->apex, b->length * i / steps, b->axis, p);
        if (Beam_PointInLeaf(w, p)->cluster < 0) {
            // solid from the first step on: the axis says nothing of this beam
            return i == steps / 2 ? 1.0f : (i - 0.5f) / steps;
        }
    }
    return 1.0f;
}

/* the point a light is tested from: just out of the lamp */
static void Beam_LightPoint(const beam_t* b, vec3_t p) {
    if (b->light == BL_SMOKE)
        VectorCopy(b->lightOrigin, p);
    else
        VectorMA(b->apex, MIN(8.0f, 0.1f * b->length), b->axis, p);
}

/*
The light of a beam, by family and shape:
- a beam cone: a spot light at the tip of the cone, its angle a little wider
  than the cone's, as far as the cone reaches;
- a beam shaft or ribbon, falling within 35 degrees of straight down, at
  least 48 long and 8 wide: a narrow spot light from twice its length behind
  its top, so it fills the shaft and widens by half down it;
- a flare or a glow: a small point light at the lamp, for the smoke only.  The
  lamp is in the light grid already, which lights the models; around a lamp
  the smoke scatters more than one grid sample a cloud gets shows;
- a sheet, a thin beam, a beam sprite: none.  A plane of light says which way
  it lies, not which way its light goes.
*/
/* the pieces that fade by their size alone, alike for a shader: every flare, and the beam sprites */
static qboolean Beam_BySize(const beam_t* b) {
    return b->family == BF_FLARE || b->kind == BEAM_SPRITE;
}

static void Beam_SetupLight(world_t* w, beam_t* b) {
    float tanHalf, back, outer, r;
    vec3_t p;

    b->light = BL_NONE;
    if (b->family == BF_BEAM && b->kind == BEAM_CONE && b->length >= 32.0f) {
        tanHalf = tanf(DEG2RAD(b->halfAngle));
        back = b->r0 / MAX(tanHalf, 0.01f);
        back = MIN(back, 2.0f * b->length);
        VectorMA(b->apex, -back, b->axis, b->lightOrigin);
        // the light fills the cone and fades out over a few degrees past it
        outer = MIN(b->halfAngle * 1.15f + 2.0f, 75.0f);
        b->cosOuter = cosf(DEG2RAD(outer));
        b->cosInner = cosf(DEG2RAD(b->halfAngle * 0.6f));
        b->lightRadius = MIN(b->length * 1.1f, 768.0f);
        b->intensity = 400.0f * b->brightness;
        b->light = BL_SPOT;
    } else if (b->family == BF_BEAM && (b->kind == BEAM_SHAFT || b->kind == BEAM_RIBBON) && b->length >= 48.0f && MAX(b->r0, b->r1) >= 8.0f &&
               b->axis[2] <= -0.819f) {
        back = 2.0f * b->length;
        VectorMA(b->apex, -back, b->axis, b->lightOrigin);
        outer = RAD2DEG(atanf(MAX(b->r0, b->r1) * 1.15f / back));
        b->cosOuter = cosf(DEG2RAD(outer));
        b->cosInner = cosf(DEG2RAD(outer * 0.6f));
        b->lightRadius = MIN(b->length * 1.1f, 768.0f);
        b->intensity = 400.0f * b->brightness;
        b->light = BL_SPOT;
    } else if ((b->family == BF_FLARE || b->family == BF_GLOW) && b->kind != BEAM_THIN) {
        r = b->kind == BEAM_SPRITE ? b->r0 : 0.5f * Distance(b->mins, b->maxs);
        VectorAdd(b->mins, b->maxs, b->lightOrigin);
        VectorScale(b->lightOrigin, 0.5f, b->lightOrigin);
        b->lightRadius = Com_Clamp(64.0f, 256.0f, 6.0f * r);
        b->cosOuter = -2.0f;
        b->cosInner = -2.0f;
        b->intensity = 0.0f;
        b->light = BL_SMOKE;
    }
    if (b->light) {
        Beam_LightPoint(b, p);
        b->cluster = Beam_PointInLeaf(w, p)->cluster;
    }
}

// what detection knows of a shader, by shader index
typedef struct {
    signed char family;  // -2 not looked at, -1 none
    qboolean imaged;
    qboolean darkBorder;
    vec3_t color;
    float brightness;
} beamShaderInfo_t;

static void Beam_Image(beamShaderInfo_t* info, const shader_t* sh) {
    if (!info->imaged) {
        Beam_ShaderImage(sh, info->color, &info->brightness, &info->darkBorder);
        info->imaged = qtrue;
    }
}

static int Beam_Classify(beamShaderInfo_t* infos, const shader_t* sh) {
    beamShaderInfo_t* info = &infos[sh->index];

    if (info->family == -2) {
        info->family = (signed char)Beam_ShaderFamily(sh);
        if (info->family == BF_GLOW)
            Beam_Image(info, sh);
    }
    return info->family;
}

void R_BeamsDetect(world_t* w) {
    beamCand_t* cand;
    beamShaderInfo_t* infos;
    int* table;
    int* members;
    int numCand = 0, i, j, tableSize, numVerts = 0, numBeams = 0;
    beam_t* beams;
    int64_t start = ri.Microseconds();

    w->numBeams = 0;
    w->beams = NULL;

    infos = ri.Malloc(tr.numShaders * sizeof(*infos));
    Com_Memset(infos, 0, tr.numShaders * sizeof(*infos));
    for (i = 0; i < tr.numShaders; i++)
        infos[i].family = -2;

    for (i = 0; i < w->numWorldSurfaces; i++) {
        msurface_t* surf = w->surfaces + i;
        srfBspSurface_t* s = Beam_SurfaceData(surf);
        if (s && surf->shader && s->numVerts > 0 && Beam_Classify(infos, surf->shader) >= 0) {
            numCand++;
            numVerts += s->numVerts;
        }
    }
    if (!numCand) {
        ri.Free(infos);
        return;
    }

    cand = ri.Malloc(numCand * sizeof(*cand));
    numCand = 0;
    for (i = 0; i < w->numWorldSurfaces; i++) {
        msurface_t* surf = w->surfaces + i;
        srfBspSurface_t* s = Beam_SurfaceData(surf);
        if (s && surf->shader && s->numVerts > 0 && Beam_Classify(infos, surf->shader) >= 0) {
            cand[numCand].srf = s;
            cand[numCand].surf = surf;
            cand[numCand].parent = numCand;
            numCand++;
        }
    }

    // join the surfaces of one shader that share a vertex (to the unit); an
    // autosprite surface is a sprite of its own
    for (tableSize = 64; tableSize < numVerts * 2; tableSize <<= 1) {
    }
    table = ri.Malloc(tableSize * 2 * sizeof(int));  // candidate, vertex
    for (i = 0; i < tableSize; i++)
        table[i * 2] = -1;
    for (i = 0; i < numCand; i++) {
        srfBspSurface_t* s = cand[i].srf;
        if (Beam_Deform(cand[i].surf->shader) != DEFORM_NONE)
            continue;
        for (j = 0; j < s->numVerts; j++) {
            int q[3], k;
            unsigned int h;

            for (k = 0; k < 3; k++)
                q[k] = (int)floorf(s->verts[j].xyz[k] + 0.5f);
            h = Beam_HashPoint(q, cand[i].surf->shader) & (tableSize - 1);
            while (table[h * 2] >= 0) {
                int oc = table[h * 2];
                const float* o = cand[oc].srf->verts[table[h * 2 + 1]].xyz;
                if (cand[oc].surf->shader == cand[i].surf->shader && (int)floorf(o[0] + 0.5f) == q[0] && (int)floorf(o[1] + 0.5f) == q[1] &&
                    (int)floorf(o[2] + 0.5f) == q[2]) {
                    int a = Beam_Find(cand, oc), b = Beam_Find(cand, i);
                    if (a != b)
                        cand[b].parent = a;
                    break;
                }
                h = (h + 1) & (tableSize - 1);
            }
            if (table[h * 2] < 0) {
                table[h * 2] = i;
                table[h * 2 + 1] = j;
            }
        }
    }
    ri.Free(table);

    // one beam per root
    for (i = 0; i < numCand; i++)
        if (Beam_Find(cand, i) == i)
            numBeams++;
    beams = ri.Hunk_Alloc(numBeams * sizeof(*beams), h_low);
    members = ri.Malloc(numCand * sizeof(int));
    numBeams = 0;
    for (i = 0; i < numCand; i++) {
        shader_t* sh = cand[i].surf->shader;
        beamShaderInfo_t* info = &infos[sh->index];
        beam_t* b;
        int numMembers = 0, deform = Beam_Deform(sh), surfBeam;

        if (Beam_Find(cand, i) != i)
            continue;
        for (j = i; j < numCand; j++)
            if (Beam_Find(cand, j) == i)
                members[numMembers++] = j;

        b = &beams[numBeams];
        Com_Memset(b, 0, sizeof(*b));
        b->shader = sh;
        b->family = (beamFamily_t)info->family;
        b->numSurfaces = numMembers;
        b->cluster = -1;
        if (deform != DEFORM_NONE)
            Beam_FitSprite(b, cand, members, numMembers, deform);
        else
            Beam_Fit(b, cand, members, numMembers);
        // a glow is a card with a glow image (dark at its border) or a shell
        // round its lamp (a cone or a shaft at most 128 long: a lamp shade);
        // a glowing panel or a wall is neither, and anything larger than a
        // lamp's glow is not one
        if (b->family == BF_GLOW && (Distance(b->mins, b->maxs) > 512.0f ||
                                     (!info->darkBorder && !((b->kind == BEAM_CONE || b->kind == BEAM_SHAFT) && b->length <= 128.0f)))) {
            ri.Printf(PRINT_DEVELOPER, "beams: not a glow: %s, a %s %.0f across, its image %s at its border\n", sh->name, beamKindNames[b->kind],
                      Distance(b->mins, b->maxs), info->darkBorder ? "dark" : "bright");
            continue;
        }
        Beam_Image(info, sh);
        VectorCopy(info->color, b->color);
        b->brightness = info->brightness;
        sh->beam = qtrue;
        Beam_SetupLight(w, b);
        b->end = b->kind == BEAM_SHEET || b->kind == BEAM_SPRITE ? 1.0f : Beam_EndOfAxis(w, b);

        // what the surfaces draw with: the beam itself; the flares and
        // sprites of a shader share its first one (they fade alike, by their
        // mean size, in one batch)
        surfBeam = numBeams + 1;
        if (b->kind == BEAM_THIN) {
            surfBeam = 0;
        } else if (Beam_BySize(b)) {
            for (j = 0; j < numBeams; j++)
                if (beams[j].shader == sh && Beam_BySize(&beams[j]))
                    break;
            surfBeam = j + 1;
        }
        for (j = 0; j < numMembers; j++)
            cand[members[j]].srf->beam = surfBeam;
        numBeams++;
    }
    ri.Free(members);
    ri.Free(cand);

    // the flares and sprites of a shader fade by their mean size
    for (i = 0; i < numBeams; i++) {
        float sum = 0.0f;
        int n = 0;

        if (!Beam_BySize(&beams[i]) || beams[i].spriteSize > 0.0f)
            continue;
        for (j = i; j < numBeams; j++)
            if (beams[j].shader == beams[i].shader && Beam_BySize(&beams[j])) {
                sum += beams[j].r0;
                n++;
            }
        for (j = i; j < numBeams; j++)
            if (beams[j].shader == beams[i].shader && Beam_BySize(&beams[j]))
                beams[j].spriteSize = MAX(sum / n, 1.0f);
    }
    ri.Free(infos);

    w->beams = beams;
    w->numBeams = numBeams;
    ri.Printf(PRINT_DEVELOPER, "...%d light beams (%.1f ms)\n", numBeams, (ri.Microseconds() - start) / 1000.0);
}

static void R_BeamList_f(void) {
    world_t* w = tr.world;
    int counts[BEAM_KINDS], families[BF_FAMILIES], lights = 0, smokeLights = 0, shaders = 0, i, j;
    qboolean verbose = ri.Cmd_Argc() < 2 || Q_stricmp(ri.Cmd_Argv(1), "short");

    if (!w) {
        ri.Printf(PRINT_ALL, "beamList: no map loaded\n");
        return;
    }
    if (ri.Cmd_Argc() >= 5 && !Q_stricmp(ri.Cmd_Argv(1), "at")) {
        // what the lights of the last scene give at a point (a model's lighting origin)
        vec3_t p, toLight;
        float sum = 0.0f;

        VectorSet(p, atof(ri.Cmd_Argv(2)), atof(ri.Cmd_Argv(3)), atof(ri.Cmd_Argv(4)));
        for (i = 0; i < lastScene.num; i++) {
            const beam_t* b = &w->beams[lastScene.beams[i]];
            float v = R_BeamLightAt(b, lastScene.fade[i], p, toLight);
            if (v > 0.0f)
                ri.Printf(PRINT_ALL, "  beam %3d gives %.1f from (%.2f %.2f %.2f)\n", lastScene.beams[i], v, toLight[0], toLight[1], toLight[2]);
            sum += v;
        }
        ri.Printf(PRINT_ALL, "beamList at (%.0f %.0f %.0f): %.1f from %d lights (before the cap of %.0f)\n", p[0], p[1], p[2], sum, lastScene.num,
                  128.0f * r_beamLightsScale->value);
        if (w->lightGridData) {
            // what a model has there without it
            vec3_t ambient, directed, dir;
            R_LightForPoint(p, ambient, directed, dir);
            ri.Printf(PRINT_ALL, "  light grid: ambient (%.0f %.0f %.0f) directed (%.0f %.0f %.0f) from (%.2f %.2f %.2f)\n", ambient[0], ambient[1], ambient[2],
                      directed[0], directed[1], directed[2], dir[0], dir[1], dir[2]);
        }
        return;
    }
    if (ri.Cmd_Argc() >= 2 && !Q_stricmp(ri.Cmd_Argv(1), "active")) {
        ri.Printf(PRINT_ALL, "beamList active: %d lights from (%.0f %.0f %.0f), r_beamLights %d, %s\n", lastScene.num, lastScene.vieworg[0],
                  lastScene.vieworg[1], lastScene.vieworg[2], r_beamLights->integer,
                  lastScene.culls ? "lamps out of sight light nothing (cg_occludedFx)" : "no line of sight test");
        for (i = 0; i < lastScene.num; i++) {
            const beam_t* b = &w->beams[lastScene.beams[i]];
            ri.Printf(PRINT_ALL, "  beam %3d %-5s %-6s fade %.2f seen %d intensity %.0f radius %.0f dist %.0f\n", lastScene.beams[i], beamLightNames[b->light],
                      beamKindNames[b->kind], lastScene.fade[i], b->seen, b->intensity * r_beamLightsScale->value, b->lightRadius,
                      Distance(b->lightOrigin, lastScene.vieworg));
        }
        return;
    }
    Com_Memset(counts, 0, sizeof(counts));
    Com_Memset(families, 0, sizeof(families));
    for (i = 0; i < w->numBeams; i++) {
        const beam_t* b = &w->beams[i];
        if (b->family == BF_BEAM)
            counts[b->kind]++;
        families[b->family]++;
        lights += b->light == BL_SPOT;
        smokeLights += b->light == BL_SMOKE;
    }
    if (verbose) {
        ri.Printf(PRINT_ALL, "  # family kind   surfs   len    r0    r1 angle  end  apex                  far end               axis                 colour          bright light  shader\n");
        for (i = 0; i < w->numBeams; i++) {
            const beam_t* b = &w->beams[i];
            vec3_t end;

            VectorMA(b->apex, b->length, b->axis, end);
            ri.Printf(PRINT_ALL, "%3d %-6s %-6s %5d %5.0f %5.0f %5.0f %5.1f %4.2f  %6.0f %6.0f %6.0f  %6.0f %6.0f %6.0f  %5.2f %5.2f %5.2f  %4.2f %4.2f %4.2f  %5.2f  %-5s %s\n", i,
                      beamFamilyNames[b->family], beamKindNames[b->kind], b->numSurfaces, b->length, b->r0, b->r1, b->halfAngle, b->end, b->apex[0], b->apex[1],
                      b->apex[2], end[0], end[1], end[2], b->axis[0], b->axis[1], b->axis[2], b->color[0], b->color[1], b->color[2], b->brightness,
                      beamLightNames[b->light], b->shader->name);
        }
    }
    // per shader
    for (i = 0; i < w->numBeams; i++) {
        int n = 0, nl = 0, ns = 0, kinds[BEAM_KINDS];
        for (j = 0; j < i; j++)
            if (w->beams[j].shader == w->beams[i].shader)
                break;
        if (j < i)
            continue;
        shaders++;
        Com_Memset(kinds, 0, sizeof(kinds));
        for (j = i; j < w->numBeams; j++) {
            if (w->beams[j].shader != w->beams[i].shader)
                continue;
            n++;
            nl += w->beams[j].light == BL_SPOT;
            ns += w->beams[j].light == BL_SMOKE;
            kinds[w->beams[j].kind]++;
        }
        ri.Printf(PRINT_ALL, "beamShader %s %s %s: %d (%d cones, %d shafts, %d sheets, %d ribbons, %d sprites, %d thin), %d spot lights, %d smoke lights\n",
                  w->baseName, beamFamilyNames[w->beams[i].family], w->beams[i].shader->name, n, kinds[BEAM_CONE], kinds[BEAM_SHAFT], kinds[BEAM_SHEET],
                  kinds[BEAM_RIBBON], kinds[BEAM_SPRITE], kinds[BEAM_THIN], nl, ns);
    }
    ri.Printf(PRINT_ALL,
              "beamList %s: %d beams (%d cones, %d shafts, %d sheets, %d ribbons, %d sprites, %d thin), %d flares, %d glows, %d spot lights, %d smoke lights, %d shaders\n",
              w->baseName, families[BF_BEAM], counts[BEAM_CONE], counts[BEAM_SHAFT], counts[BEAM_SHEET], counts[BEAM_RIBBON], counts[BEAM_SPRITE],
              counts[BEAM_THIN], families[BF_FLARE], families[BF_GLOW], lights, smokeLights, shaders);
}

/*
===============================================================================
Soft beams (back end)
===============================================================================
*/

qboolean R_SoftBeamsActive(void) {
    return tr.world && tr.world->numBeams && (R_EffectActive(r_softBeams) || r_softBeams->integer == 3);
}

/* 1 + the beam a surface of the main view belongs to when it is drawn soft, else 0 */
int RB_BeamOfSurface(const drawSurf_t* drawSurf, int entityNum, const shader_t* shader) {
    if (!backEnd.softBeams || !shader || !shader->beam || entityNum != REFENTITYNUM_WORLD || backEnd.depthFill)
        return 0;
    switch (*drawSurf->surface) {
        case SF_FACE:
        case SF_GRID:
        case SF_TRIANGLES:
            return ((const srfBspSurface_t*)drawSurf->surface)->beam;
        default:
            return 0;
    }
}

/*
Like RB_SoftSpritesOpaqueSurfs: the surfaces of this view before the first
beam surface, -1 when no beam is drawn soft.  The beam shaders sort before
the blended ones (sort 7 for textures/sfx/beam), so the depth copy the fade
reads is made there.
*/
int RB_BeamsOpaqueSurfs(const drawSurf_t* drawSurfs, int numDrawSurfs) {
    int i;

    if (!R_SoftBeamsActive() || !tr.softDepthFbo || !tr.renderFbo || glState.currentFBO != tr.renderFbo || (backEnd.refdef.rdflags & RDF_NOWORLDMODEL) ||
        backEnd.viewParms.isPortal || backEnd.viewParms.targetFbo || (backEnd.viewParms.flags & (VPF_SHADOWMAP | VPF_DEPTHSHADOW | VPF_ORTHOGRAPHIC))) {
        return -1;
    }
    // few beam surfaces, all after the opaque ones: a scan from the first sort past opaque
    for (i = 0; i < numDrawSurfs; i++) {
        int entityNum, fogNum, dlighted, pshadowed;
        shader_t* shader;

        R_DecomposeSort(drawSurfs[i].sort, &entityNum, &shader, &fogNum, &dlighted, &pshadowed);
        if (shader->sort <= SS_OPAQUE)
            continue;
        if (shader->beam)
            return i;
        if (shader->sort >= SS_BLEND0)
            break;
    }
    return -1;
}

/*
The depth fade of a soft beam stage, with the soft sprites' program inputs:
params x 1 / fade distance, y how it fades (additive: its colour).
*/
qboolean RB_SetBeamSoftParams(vec4_t params, unsigned int stateBits) {
    unsigned int dst = stateBits & GLS_DSTBLEND_BITS;

    const beam_t* b;
    float depth;

    if (!tess.beam || !backEnd.softSprites || dst != GLS_DSTBLEND_ONE || !tr.world || tess.beam > tr.world->numBeams)
        return qfalse;
    b = &tr.world->beams[tess.beam - 1];
    // a beam over r_softBeamsDepth; a flare or a glow over a quarter of its
    // size, 2 to 8 units: it is set in its lamp or against its wall, and only
    // the line where it cuts into them goes
    depth = r_softBeamsDepth->value;
    if (Beam_BySize(b))
        depth = Com_Clamp(2.0f, MIN(8.0f, depth), 0.25f * b->spriteSize);
    else if (b->family == BF_GLOW)
        depth = Com_Clamp(2.0f, MIN(8.0f, depth), 0.125f * Distance(b->mins, b->maxs));
    params[0] = 1.0f / depth;
    params[1] = 1.0f;
    return qtrue;
}

void RB_SetBeamParams(shaderProgram_t* sp) {
    vec4_t apex = {0.0f, 0.0f, 0.0f, 0.0f};

    if (sp->uniforms[UNIFORM_BEAMAPEX] == -1)
        return;
    if (tess.beam && tr.world && tess.beam <= tr.world->numBeams) {
        const beam_t* b = &tr.world->beams[tess.beam - 1];
        vec4_t axis, shape, params;

        // the fade by shape: 1 a volume, 2 a sheet, 3 a ribbon, 4 a sprite;
        // only a beam fades along its length and has dust in it
        float mode = Beam_BySize(b) ? 4.0f : b->kind == BEAM_SHEET ? 2.0f : b->kind == BEAM_RIBBON ? 3.0f : 1.0f;
        qboolean beam = b->family == BF_BEAM && b->kind != BEAM_SHEET && b->kind != BEAM_SPRITE;

        VectorCopy(b->apex, apex);
        apex[3] = 1.0f / MAX(b->length, 1.0f);
        VectorCopy(b->axis, axis);
        axis[3] = mode;
        VectorSet4(shape, Beam_BySize(b) ? b->spriteSize : b->r0, b->r1, r_softBeamsEdge->value, beam ? r_softBeamsFalloff->value : 0.0f);
        VectorSet4(params, b->family == BF_BEAM && b->kind != BEAM_SPRITE ? r_softBeamsDust->value : 0.0f, backEnd.refdef.floatTime,
                   r_softBeams->integer == 3 ? 1.0f : 0.0f, beam ? b->end : 0.0f);
        GLSL_SetUniformVec4(sp, UNIFORM_BEAMAXIS, axis);
        GLSL_SetUniformVec4(sp, UNIFORM_BEAMSHAPE, shape);
        GLSL_SetUniformVec4(sp, UNIFORM_BEAMPARAMS, params);
    }
    GLSL_SetUniformVec4(sp, UNIFORM_BEAMAPEX, apex);
}

/*
===============================================================================
Beam lights (front end)
===============================================================================
*/

/* a segment through the world's structural solids: qfalse when one is in the way */
static qboolean Beam_SegmentClear(mnode_t* node, const vec3_t p1, const vec3_t p2, int depth) {
    while (node->contents == CONTENTS_NODE) {
        float d1 = DotProduct(p1, node->plane->normal) - node->plane->dist;
        float d2 = DotProduct(p2, node->plane->normal) - node->plane->dist;
        vec3_t mid;
        int side;

        if (d1 >= 0.0f && d2 >= 0.0f) {
            node = node->children[0];
            continue;
        }
        if (d1 < 0.0f && d2 < 0.0f) {
            node = node->children[1];
            continue;
        }
        if (depth > 64)
            return qtrue;
        side = d1 < 0.0f;
        {
            float f = d1 / (d1 - d2);
            mid[0] = p1[0] + f * (p2[0] - p1[0]);
            mid[1] = p1[1] + f * (p2[1] - p1[1]);
            mid[2] = p1[2] + f * (p2[2] - p1[2]);
        }
        return Beam_SegmentClear(node->children[side], p1, mid, depth + 1) && Beam_SegmentClear(node->children[!side], mid, p2, depth + 1);
    }
    return node->cluster >= 0;
}

/* whether hidden sources lose their lights now (cg_occludedFx: 0 never shown, 1 always, 2 in demos) */
static qboolean Beam_OcclusionCulls(void) {
    int mode = ri.Cvar_VariableIntegerValue("cg_occludedFx");

    return mode == 0 || (mode == 2 && !ri.Cvar_VariableIntegerValue("cl_demoPlaying"));
}

/*
Once a scene, before its views: the beams that light models and smoke, at
most MAX_BEAM_LIGHTS, the nearest first.  A light whose lamp is out of the
view's PVS, out of reach, or (where cg_occludedFx culls) out of the view's
sight fades out over a quarter second, and back in the same way.
*/
void R_BeamsSceneLights(trRefdef_t* refdef) {
    static int lastTime;
    world_t* w = tr.world;
    const byte* vis = NULL;
    float dt, step, dist[MAX_BEAM_LIGHTS];
    qboolean active, culls;
    mnode_t* viewLeaf;
    int i, j, n = 0;

    refdef->numBeamLights = 0;
    if (!w || !w->numBeams || (refdef->rdflags & RDF_NOWORLDMODEL))
        return;

    dt = (refdef->time - lastTime) * 0.001f;
    if (dt < 0.0f || dt > 0.25f)
        dt = 0.25f;  // a seek or a new map: straight to the target
    lastTime = refdef->time;
    step = dt * 4.0f;

    active = R_EffectActive(r_beamLights) && r_beamLightsScale->value > 0.0f;
    culls = active && Beam_OcclusionCulls();
    viewLeaf = Beam_PointInLeaf(w, refdef->vieworg);
    if (w->vis && viewLeaf->cluster >= 0 && viewLeaf->cluster < w->numClusters)
        vis = w->vis + viewLeaf->cluster * w->clusterBytes;

    for (i = 0; i < w->numBeams; i++) {
        beam_t* b = &w->beams[i];
        float target = 0.0f, d;
        vec3_t p, delta;

        if (!b->light)
            continue;
        Beam_LightPoint(b, p);
        VectorSubtract(p, refdef->vieworg, delta);
        d = VectorLength(delta);
        if (active && d < b->lightRadius + 1024.0f && b->cluster >= 0 && (!vis || (vis[b->cluster >> 3] & (1 << (b->cluster & 7))))) {
            target = 1.0f;
            if (culls && b->light == BL_SPOT) {
                // line of sight, again when the view moved or every 100 ms
                if (DistanceSquared(b->seenFrom, refdef->vieworg) > 16.0f || refdef->time - b->seenTime > 100 || refdef->time < b->seenTime) {
                    b->seen = viewLeaf->cluster < 0 || Beam_SegmentClear(w->nodes, refdef->vieworg, p, 0);
                    VectorCopy(refdef->vieworg, b->seenFrom);
                    b->seenTime = refdef->time;
                }
                if (!b->seen)
                    target = 0.0f;
            }
        }
        if (b->fade < target)
            b->fade = MIN(target, b->fade + step);
        else if (b->fade > target)
            b->fade = MAX(target, b->fade - step);
        if (b->fade <= 0.0f)
            continue;

        // the nearest MAX_BEAM_LIGHTS; a smoke light counts twice as far
        if (b->light == BL_SMOKE)
            d *= 2.0f;
        for (j = n; j > 0 && dist[j - 1] > d; j--) {
            if (j < MAX_BEAM_LIGHTS) {
                dist[j] = dist[j - 1];
                refdef->beamLights[j] = refdef->beamLights[j - 1];
                refdef->beamLightFade[j] = refdef->beamLightFade[j - 1];
            }
        }
        if (j < MAX_BEAM_LIGHTS) {
            dist[j] = d;
            refdef->beamLights[j] = (short)i;
            refdef->beamLightFade[j] = b->fade;
            if (n < MAX_BEAM_LIGHTS)
                n++;
        }
    }
    refdef->numBeamLights = n;
    lastScene.num = n;
    Com_Memcpy(lastScene.beams, refdef->beamLights, sizeof(lastScene.beams));
    Com_Memcpy(lastScene.fade, refdef->beamLightFade, sizeof(lastScene.fade));
    VectorCopy(refdef->vieworg, lastScene.vieworg);
    lastScene.culls = culls;
}

/*
How much of a cone's light reaches a point, in light grid units, and the
direction towards it.  It fills the cone (soft at its edge), starts at the
lamp, falls to a half at its far end and to nothing just past it.  The hook for
any model lighting: per vertex here, per pixel elsewhere.
*/
float R_BeamLightAt(const beam_t* b, float fade, const vec3_t point, vec3_t toLight) {
    vec3_t fromTip, fromApex;
    float along, d, c, spot, reach;

    if (b->light != BL_SPOT)
        return 0.0f;
    VectorSubtract(point, b->apex, fromApex);
    along = DotProduct(fromApex, b->axis);
    if (along < -16.0f || along > b->lightRadius)
        return 0.0f;
    VectorSubtract(point, b->lightOrigin, fromTip);
    d = VectorNormalize(fromTip);
    if (d < 1.0f)
        return 0.0f;
    c = DotProduct(fromTip, b->axis);
    if (c <= b->cosOuter)
        return 0.0f;
    spot = Com_Clamp(0.0f, 1.0f, (c - b->cosOuter) / MAX(b->cosInner - b->cosOuter, 0.001f));
    spot = spot * spot * (3.0f - 2.0f * spot);
    // full at the lamp, half at the end of the beam (the floor, where the
    // players stand), gone at the reach past it
    reach = Com_Clamp(0.0f, 1.0f, along / b->length);
    reach = 1.0f - 0.5f * reach * reach;
    if (along > b->length)
        reach *= Com_Clamp(0.0f, 1.0f, (b->lightRadius - along) / MAX(b->lightRadius - b->length, 1.0f));
    reach *= Com_Clamp(0.0f, 1.0f, (along + 16.0f) / 24.0f);
    VectorNegate(fromTip, toLight);
    return b->intensity * r_beamLightsScale->value * fade * spot * reach;
}

/*
R_SetupEntityLighting: the beam lights a model stands in.  A model has one
directed light and an ambient one; the dynamic lights turn the direction
towards themselves, which takes light off the side that faced the old one
(a face lit from the front darkens under a lamp).  A beam light only adds:
its part along the light grid's direction goes to the directed light, and a
fraction of the rest to the ambient, the light the lamp spills around (the
top of the head gets less than a real down light would give it, the front
a little more).  The light grid under a lamp already holds some of the
lamp, but averaged over its 64 unit cells, wider than most cones: in the
middle of a cone the lamp is brighter than that.  So the sum is held under a
cap, and under what is left below a ceiling over the model's own directed
light.  The grid gives up to 255, and right under the lamps of the stock maps
often nearly that: the ceiling leaves it some room (at 280 a player under a
lamp got next to nothing) and stays well under what an explosion may give
(r_dlightModelMax).  The spill is lost where the grid's ambient is saturated
already, as it is nearly everywhere with the default r_ambientScale.
*/
#define BEAM_MODEL_CEILING 400.0f
#define BEAM_MODEL_SPILL 0.35f

void R_BeamLightsEntity(const trRefdef_t* refdef, const vec3_t origin, const vec3_t gridDir, vec3_t ambient, vec3_t directed) {
    float total = 0.0f, cap = 128.0f * r_beamLightsScale->value, room, scale;
    vec3_t along = {0.0f, 0.0f, 0.0f}, spill = {0.0f, 0.0f, 0.0f};
    int i;

    if (!tr.world || !refdef->numBeamLights)
        return;
    for (i = 0; i < refdef->numBeamLights; i++) {
        const beam_t* b = &tr.world->beams[refdef->beamLights[i]];
        vec3_t toLight;
        float v = R_BeamLightAt(b, refdef->beamLightFade[i], origin, toLight);
        float c;

        if (v <= 0.0f)
            continue;
        c = Com_Clamp(0.0f, 1.0f, DotProduct(toLight, gridDir));
        VectorMA(along, v * c, b->color, along);
        VectorMA(spill, v * (1.0f - c) * BEAM_MODEL_SPILL, b->color, spill);
        total += v;
    }
    if (total <= 0.0f)
        return;
    room = BEAM_MODEL_CEILING - MAX(directed[0], MAX(directed[1], directed[2]));
    cap = MIN(cap, room);
    if (cap <= 0.0f)
        return;
    scale = total > cap ? cap / total : 1.0f;
    VectorMA(directed, scale, along, directed);
    VectorMA(ambient, scale, spill, ambient);
}

/* r_effectsStatus: the beams of the loaded map, and how many of them are cones with a light */
int R_BeamsCount(int* lights) {
    int i;

    *lights = 0;
    if (!tr.world)
        return 0;
    for (i = 0; i < tr.world->numBeams; i++)
        *lights += tr.world->beams[i].light == BL_SPOT;
    return tr.world->numBeams;
}

qboolean R_BeamsOcclusionCulls(void) {
    return Beam_OcclusionCulls();
}

/*
The lamps of the map, for the cgame (cg_lampInsects): where a light cone or
a falling shaft starts (its lamp is there), a flare, a glow.  Lamps closer
than 48 units are one (the flare, the glow and the cone of one fixture), and
lamps in the void (a sky flare) are none.  MAP_LAMP_FLOATS floats each:
origin, size, the direction of its light (0 0 0 for all round), brightness.
*/
int R_MapLamps(float* lamps, int maxLamps) {
    world_t* w = tr.world;
    int i, j, n = 0;

    if (!w || !lamps || maxLamps <= 0)
        return 0;
    for (i = 0; i < w->numBeams && n < maxLamps; i++) {
        const beam_t* b = &w->beams[i];
        vec3_t org, dir = {0.0f, 0.0f, 0.0f};
        float size, *l;

        if (!b->light || b->cluster < 0)
            continue;
        if (b->light == BL_SPOT) {
            VectorCopy(b->apex, org);
            VectorCopy(b->axis, dir);
            size = MAX(b->r0, 4.0f);
        } else {
            VectorCopy(b->lightOrigin, org);
            size = b->kind == BEAM_SPRITE || b->kind == BEAM_RIBBON ? b->r0 : 0.25f * Distance(b->mins, b->maxs);
        }
        for (j = 0; j < n; j++) {
            l = lamps + j * MAP_LAMP_FLOATS;
            if (DistanceSquared(l, org) < 48.0f * 48.0f)
                break;
        }
        if (j < n) {
            // one fixture: the largest size, a cone's direction, the brightest
            l = lamps + j * MAP_LAMP_FLOATS;
            l[3] = MAX(l[3], size);
            if (b->light == BL_SPOT && VectorLengthSquared(&l[4]) == 0.0f)
                VectorCopy(dir, &l[4]);
            l[7] = MAX(l[7], b->brightness);
            continue;
        }
        l = lamps + n * MAP_LAMP_FLOATS;
        VectorCopy(org, l);
        l[3] = Com_Clamp(2.0f, 64.0f, size);
        VectorCopy(dir, &l[4]);
        l[7] = b->brightness;
        n++;
    }
    return n;
}
