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
Lamp insects (FX-57): two or three moths or flies at every lamp of the map,
black and tiny, fluttering round its light.

The lamps come from the renderer (trap_R_MapLamps): where its light cones and
falling shafts start, its flares and its glows, one per fixture
(renderergl2/tr_beams.c).  Each lamp gets a home just out of it into the
open (along its cone, or away from the wall it hangs on: a few traces at
load), and its insects stay round it.

How an insect moves is a function of the lamp, of the insect and of the time
alone, never a state carried from frame to frame: a demo seek or a rewind
shows the same insect at the same place.  Its path is a chain of legs of
about 0.4 s between points round the lamp (an integer hash of the lamp, the
insect and the leg).  The nearer the end of a leg is to the light, the more
hops the leg is broken into, so the insect goes faster and more erratically
there; now and then a leg is one straight dart across the light.  On top a
fast jitter, stronger near the light, and the wings flicker its size.  It is
kept in the sphere of open air round the home (traces at load), so no trace
is made while it flies.

cg_lampInsects: 0 off, 1 always, 2 only while a demo plays.  Only lamps in the
PVS within 500 units of the view, the nearest LI_MAX_NEAR (16) of them, are
flown: a few dozen quads a frame, in one call.
*/

#include "cg_local.h"

#define LI_MAX_LAMPS 1024
#define LI_MAX_NEAR 16
#define LI_VIEW_DIST 500.0f
#define LI_LEG_TIME 0.42f

typedef struct {
    vec3_t origin;   // the lamp
    float size;      // its fixture's radius
    vec3_t open;     // unit, where the open air is from it (its light's way for a cone)
    vec3_t home;     // the middle of its insects' cloud
    float roam;      // how far from the lamp they go
    float free;      // how far from the home the air is open every way (traces at load)
    unsigned int seed;
    int count;       // 2 or 3
} liLamp_t;

static liLamp_t liLamps[LI_MAX_LAMPS];
static int liNumLamps;
static float liBuffer[LI_MAX_LAMPS * MAP_LAMP_FLOATS];
static vmCvar_t cg_lampInsects;
static qboolean liRegistered;
static qhandle_t liShader;
static polyVert_t liVerts[LI_MAX_NEAR * 3 * 4];

static unsigned int LI_Hash(unsigned int x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/* 0 to 1 from a seed and a stream */
static float LI_Rand(unsigned int seed, unsigned int i) {
    return (LI_Hash(seed * 0x9e3779b9u + i * 0x85ebca6bu + 0x27d4eb2fu) >> 8) * (1.0f / 16777216.0f);
}

static void LI_RandDir(unsigned int seed, unsigned int i, vec3_t out) {
    float z = LI_Rand(seed, i) * 2.0f - 1.0f;
    float a = LI_Rand(seed, i + 1) * 2.0f * M_PI;
    float r = sqrtf(MAX(0.0f, 1.0f - z * z));

    VectorSet(out, r * cosf(a), r * sinf(a), z);
}

static void LI_Register(void) {
    if (!liRegistered) {
        trap_Cvar_Register(&cg_lampInsects, "cg_lampInsects", "0", CVAR_ARCHIVE);
        liRegistered = qtrue;
    }
    trap_Cvar_Update(&cg_lampInsects);
}

/*
Where the air is open round a lamp: of a few directions, the mean of those a
trace can go 48 units along, each by how far it goes.  A cone's lamp has it
given: the way its light goes.
*/
static const float liDirs[14][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
                                      {0.577f, 0.577f, 0.577f}, {-0.577f, 0.577f, 0.577f}, {0.577f, -0.577f, 0.577f}, {-0.577f, -0.577f, 0.577f},
                                      {0.577f, 0.577f, -0.577f}, {-0.577f, 0.577f, -0.577f}, {0.577f, -0.577f, -0.577f}, {-0.577f, -0.577f, -0.577f}};

static void LI_OpenDir(liLamp_t* l, const vec3_t lightDir) {
    vec3_t sum = {0.0f, 0.0f, 0.0f}, end;
    trace_t tr;
    int i;

    if (VectorLengthSquared(lightDir) > 0.5f) {
        VectorCopy(lightDir, l->open);
        return;
    }
    for (i = 0; i < 14; i++) {
        VectorMA(l->origin, 48.0f, liDirs[i], end);
        trap_CM_BoxTrace(&tr, l->origin, end, NULL, NULL, 0, CONTENTS_SOLID);
        if (!tr.startsolid)
            VectorMA(sum, tr.fraction, liDirs[i], sum);
    }
    if (VectorNormalize(sum) < 0.01f)
        VectorSet(sum, 0.0f, 0.0f, -1.0f);
    VectorCopy(sum, l->open);
}

/*
A lamp's origin is often in its fixture (a cone starts at the ceiling, a
flare is set in its lamp): moved out into the air, along its light first,
then down, up and to the sides, up to 24 units.  qfalse when it is buried.
*/
static qboolean LI_OutOfSolid(vec3_t origin, const vec3_t lightDir) {
    static const float dirs[6][3] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    vec3_t p;
    int i, step;

    if (!(trap_CM_PointContents(origin, 0) & CONTENTS_SOLID))
        return qtrue;
    for (step = 2; step <= 24; step += 2) {
        for (i = -1; i < 6; i++) {
            const float* d = i < 0 ? lightDir : dirs[i];
            if (i < 0 && VectorLengthSquared(lightDir) < 0.5f)
                continue;
            VectorMA(origin, (float)step, d, p);
            if (!(trap_CM_PointContents(p, 0) & CONTENTS_SOLID)) {
                VectorCopy(p, origin);
                return qtrue;
            }
        }
    }
    return qfalse;
}

/* how far the air is open from a point every way, up to max: the shortest of a few traces */
static float LI_FreeRadius(const vec3_t p, float max) {
    float r = max;
    vec3_t end;
    trace_t tr;
    int i;

    for (i = 0; i < 14; i++) {
        VectorMA(p, max, liDirs[i], end);
        trap_CM_BoxTrace(&tr, p, end, NULL, NULL, 0, CONTENTS_SOLID);
        if (tr.startsolid)
            return 0.0f;
        r = MIN(r, tr.fraction * max);
    }
    return r;
}

void CG_LampInsectsInit(void) {
    int n, i;

    LI_Register();
    liNumLamps = 0;
    liShader = trap_R_RegisterShader("ioqlLampInsect");
    n = trap_R_MapLamps(liBuffer, LI_MAX_LAMPS);
    for (i = 0; i < n && liNumLamps < LI_MAX_LAMPS; i++) {
        const float* b = liBuffer + i * MAP_LAMP_FLOATS;
        liLamp_t* l = &liLamps[liNumLamps];
        trace_t tr;
        vec3_t end;

        VectorCopy(b, l->origin);
        l->size = b[3];
        if (!LI_OutOfSolid(l->origin, &b[4]))
            continue;
        LI_OpenDir(l, &b[4]);
        // the home: out of the fixture, where they can be (a trace keeps it in the open)
        l->roam = Com_Clamp(16.0f, 40.0f, l->size * 1.2f + 14.0f);
        VectorMA(l->origin, l->size * 0.5f + l->roam * 0.6f, l->open, end);
        trap_CM_BoxTrace(&tr, l->origin, end, NULL, NULL, 0, CONTENTS_SOLID);
        if (tr.startsolid)
            continue;
        VectorMA(tr.endpos, -1.0f, l->open, l->home);
        // the open sphere round the home: the insects are kept in it, with
        // no trace while they fly
        l->free = LI_FreeRadius(l->home, l->size + l->roam * 1.5f + 4.0f);
        if (l->free < 6.0f)
            continue;
        l->seed = LI_Hash((unsigned int)(int)floorf(l->origin[0]) * 73856093u ^ (unsigned int)(int)floorf(l->origin[1]) * 19349663u ^
                          (unsigned int)(int)floorf(l->origin[2]) * 83492791u);
        l->count = 2 + (int)(LI_Rand(l->seed, 99) * 2.0f);
        liNumLamps++;
    }
    if (trap_Cvar_VariableValue("developer"))
        CG_Printf("lamp insects: %d lamps of %d from the renderer\n", liNumLamps, n);
}

/* a point the insect passes, round the lamp: more of them near it, and on its open side */
static void LI_Anchor(const liLamp_t* l, unsigned int s, int leg, vec3_t out) {
    unsigned int k = s ^ LI_Hash((unsigned int)leg);
    vec3_t d, centre;
    float r;

    LI_RandDir(k, 1, d);
    if (DotProduct(d, l->open) < -0.1f)
        VectorMA(d, -2.0f * DotProduct(d, l->open), l->open, d);  // to the open side
    r = l->size * 0.5f + 3.0f + l->roam * powf(LI_Rand(k, 3), 1.5f);
    VectorAdd(l->origin, l->home, centre);
    VectorScale(centre, 0.5f, centre);
    VectorMA(centre, r, d, out);
}

/* how near the light a point is: 1 at the fixture, 0 at the edge of the cloud */
static float LI_Closeness(const liLamp_t* l, const vec3_t p) {
    return 1.0f - Com_Clamp(0.0f, 1.0f, (Distance(p, l->origin) - l->size * 0.5f) / l->roam);
}

static void LI_Position(const liLamp_t* l, int insect, double t, vec3_t out, float* wing) {
    unsigned int s = LI_Hash(l->seed + (unsigned int)insect * 7919u);
    float legTime = LI_LEG_TIME * (0.8f + 0.45f * LI_Rand(s, 1));
    double u = t / legTime + LI_Rand(s, 2) * 1000.0;
    int leg = (int)floor(u), hops, h, j;
    float f = (float)(u - leg), c, g, e, amp;
    vec3_t a, b, p[2];
    qboolean dart;

    LI_Anchor(l, s, leg, a);
    LI_Anchor(l, s, leg + 1, b);
    c = LI_Closeness(l, b);
    dart = LI_Rand(s ^ LI_Hash((unsigned int)leg), 4) < 0.12f;
    // near the light a leg breaks into more hops: faster, more erratic
    hops = dart ? 1 : 1 + (int)(c * 3.0f + LI_Rand(s ^ LI_Hash((unsigned int)leg), 5) * 0.99f);
    g = f * hops;
    h = MIN((int)g, hops - 1);
    g -= h;
    for (j = 0; j < 2; j++) {
        int k = h + j;
        float w = (float)k / hops;

        VectorScale(a, 1.0f - w, p[j]);
        VectorMA(p[j], w, b, p[j]);
        if (k > 0 && k < hops) {
            vec3_t d;
            LI_RandDir(s ^ LI_Hash((unsigned int)leg * 16u + (unsigned int)k), 6, d);
            VectorMA(p[j], l->roam * (0.2f + 0.25f * c), d, p[j]);
        }
    }
    // a dart eases in and out hard: a flick across the light
    e = dart ? g * g * g * (g * (g * 6.0f - 15.0f) + 10.0f) : g * g * (3.0f - 2.0f * g);
    VectorScale(p[0], 1.0f - e, out);
    VectorMA(out, e, p[1], out);

    // a fast jitter, stronger near the light
    c = LI_Closeness(l, out);
    amp = 0.5f + 1.8f * c;
    out[0] += amp * sinf((float)fmod(t * (23.0 + 9.0 * LI_Rand(s, 7)), 2.0 * M_PI) + LI_Rand(s, 8) * 6.28f);
    out[1] += amp * sinf((float)fmod(t * (27.0 + 9.0 * LI_Rand(s, 9)), 2.0 * M_PI) + LI_Rand(s, 10) * 6.28f);
    out[2] += amp * 0.7f * sinf((float)fmod(t * (19.0 + 9.0 * LI_Rand(s, 11)), 2.0 * M_PI) + LI_Rand(s, 12) * 6.28f);
    // the wings beat
    *wing = fabsf(sinf((float)fmod(t * (60.0 + 20.0 * LI_Rand(s, 13)), 2.0 * M_PI)));
}

void CG_AddLampInsects(void) {
    int nearLamp[LI_MAX_NEAR];
    float nearDist[LI_MAX_NEAR];
    int numNear = 0, i, j, numQuads = 0;
    qboolean viewHasPVS;
    float projScale;
    double t;

    LI_Register();
    if (!liNumLamps || !liShader || !(cg_lampInsects.integer == 1 || (cg_lampInsects.integer == 2 && cg.demoPlayback)))
        return;
    if (cg.refdef.rdflags & RDF_NOWORLDMODEL)
        return;

    // Outside a visibility cluster the renderer draws the world without PVS culling.
    viewHasPVS = trap_R_inPVS(cg.refdef.vieworg, cg.refdef.vieworg);
    // the nearest lamps the view can see into
    for (i = 0; i < liNumLamps; i++) {
        const liLamp_t* l = &liLamps[i];
        vec3_t d;
        float dist;

        VectorSubtract(l->home, cg.refdef.vieworg, d);
        dist = VectorLength(d);
        if (dist > LI_VIEW_DIST || DotProduct(d, cg.refdef.viewaxis[0]) < -l->roam)
            continue;
        if (numNear == LI_MAX_NEAR && dist >= nearDist[numNear - 1])
            continue;
        if (viewHasPVS && !trap_R_inPVS(cg.refdef.vieworg, l->home))
            continue;
        for (j = MIN(numNear, LI_MAX_NEAR - 1); j > 0 && nearDist[j - 1] > dist; j--) {
            nearDist[j] = nearDist[j - 1];
            nearLamp[j] = nearLamp[j - 1];
        }
        nearDist[j] = dist;
        nearLamp[j] = i;
        if (numNear < LI_MAX_NEAR)
            numNear++;
    }
    if (!numNear)
        return;

    // pixels per unit at a distance of 1
    projScale = cg.refdef.width / (2.0f * tanf(DEG2RAD(cg.refdef.fov_x) * 0.5f));
    t = cg.time * 0.001;
    for (i = 0; i < numNear; i++) {
        const liLamp_t* l = &liLamps[nearLamp[i]];

        for (j = 0; j < l->count && numQuads < ARRAY_LEN(liVerts) / 4; j++) {
            vec3_t pos, d;
            float wing, size, dist, alpha, w, hgt;
            polyVert_t* v = &liVerts[numQuads * 4];
            int k;

            LI_Position(l, j, t, pos, &wing);
            // into the open sphere round the home (the walls are out of it)
            VectorSubtract(pos, l->home, d);
            dist = VectorLength(d);
            if (dist > l->free - 1.0f)
                VectorMA(l->home, (l->free - 1.0f) / dist, d, pos);
            VectorSubtract(pos, cg.refdef.vieworg, d);
            dist = VectorLength(d);
            if (DotProduct(d, cg.refdef.viewaxis[0]) < 4.0f)
                continue;
            // a moth half a unit across, a speck of at least a pixel far off
            size = 0.35f + 0.25f * LI_Rand(l->seed, 20 + j);
            size = MAX(size, 0.6f * dist / projScale);
            alpha = 1.0f - Com_Clamp(0.0f, 1.0f, (dist - LI_VIEW_DIST * 0.7f) / (LI_VIEW_DIST * 0.3f));
            w = size * (0.45f + 0.55f * wing);
            hgt = size * 0.75f;
            for (k = 0; k < 4; k++) {
                float sx = (k == 0 || k == 3) ? -1.0f : 1.0f, sy = k < 2 ? -1.0f : 1.0f;
                VectorMA(pos, sx * w, cg.refdef.viewaxis[1], v[k].xyz);
                VectorMA(v[k].xyz, sy * hgt, cg.refdef.viewaxis[2], v[k].xyz);
                v[k].st[0] = sx < 0.0f ? 0.0f : 1.0f;
                v[k].st[1] = sy < 0.0f ? 1.0f : 0.0f;
                // premultiplied: black, as opaque as it is there
                v[k].modulate[0] = v[k].modulate[1] = v[k].modulate[2] = (byte)(6.0f * alpha);
                v[k].modulate[3] = (byte)(255.0f * alpha);
            }
            numQuads++;
        }
    }
    if (numQuads)
        trap_R_AddPolysToScene(liShader, 4, liVerts, numQuads);
}
