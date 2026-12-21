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
Damage decals (FX-70): shallow dents, cracks, scrapes, gouges, scorches and
stains where rockets, grenades, prox and rails (and, with
cg_damageDecalsBullets, bullets and pellets) hit floors, walls and ceilings.
Purely cosmetic and client side.

  cg_damageDecals          0 off (default), 1 on, 2 only during demo playback
  cg_damageDecalsBullets   0; 1: machinegun, heavy machinegun, chaingun and
                           shotgun impacts leave small pits too
  cg_damageDecalsTime      9000: how long a mark lasts (ms, 1000..60000); it
                           is at full strength for two thirds of that and
                           fades out over the last third
  cg_damageDecalsMax       256: marks at most (16..1024); a full pool drops
                           its oldest
  cg_damageDecalsStrength  1: how deep the relief and how dark the soot (0..2)
  cg_damageDecalsProfile   1: measure them; damageDecalsProfile prints it

How a mark looks: one of eight variants (gfx/impact/dmg_*.png, made by
code/tools/gen_impact_assets.py), chosen at random from the set of the
surface's material and the weapon (cg_damagedecal_logic.h), turned to a
random angle, scaled 0.75..1.3 and mirrored half of the time.  It is
projected on the world like the stock marks (trap_CM_MarkFragments, and
MARKF_OPAQUE where r_markCaps has it: not on glass, water or energy) and
drawn as two passes that multiply what is under it, already lit by its
lightmap and by the dynamic lights:

  impact/dmgDark   dst * (1 - D)  the cavity, the shadow side of the relief,
                                  soot, stains
  impact/dmgLight  dst * (1 + H)  the lit side of the relief, bare metal

so a mark is as dark as its place, and takes the colour of the light there.
The relief of every variant is a height field (dents 2..6 units deep, cracks,
gouges, scratches) lit at bake time from eight directions round the decal,
with self shadows; the decal uses the one lit from where the light grid's
directed light comes (projected on the surface, in its own turned and
mirrored frame) and scales the relief by how directional the light is there.
That gives the light and the shadow inside a shallow dent (the look of a
parallax decal 2..6 units deep) with plain shader stages, in every renderer.

With cg_damageDecals on, rockets, grenades and prox no longer add the stock
burn mark (their marks bring their own scorches).

Determinism: every random choice hashes the impact's position, the time it
is keyed on (the snapshot's in demos) and the weapon, so a demo shows the
same marks on every playback; a seek back clears them (a seek forward lands
with the marks of the last r_smokePrewarm seconds, like the stock marks).
*/

#include "cg_local.h"
#include "cg_damagedecal_logic.h"

#include <time.h>

#define DD_MAX_FRAGS 8      // polygons a mark may be cut into
#define DD_MAX_POINTS 64    // and their corners
#define DD_DEFAULT_TIME 9000
#define DD_DEFAULT_MAX 256

typedef struct {
    byte variant, azimuth, numFrags;
    byte fragPoints[DD_MAX_FRAGS];
    float dark, light;      // strength of each pass at full life (0..1)
    vec3_t xyz[DD_MAX_POINTS];
    float st[DD_MAX_POINTS][2];
} ddDecal_t;

static ddAge_t ddAges[DD_POOL_MAX];
static ddDecal_t ddDecals[DD_POOL_MAX];
static int ddLastTime, ddLastPool;

static vmCvar_t cg_damageDecals;
static vmCvar_t cg_damageDecalsBullets;
static vmCvar_t cg_damageDecalsTime;
static vmCvar_t cg_damageDecalsMax;
static vmCvar_t cg_damageDecalsStrength;
static vmCvar_t cg_damageDecalsProfile;
static qboolean ddRegistered;
static int ddUpdateTime = -1;
static qhandle_t ddDarkShader, ddLightShader;
static int ddCaps, ddCapsTime;

static struct {
    double cpuUs, spawnUs;
    int frames, live, polys, spawns, evicted, unplaced, maxLive;
} ddProf;

static void DD_Register(void) {
    if (!ddRegistered) {
        trap_Cvar_Register(&cg_damageDecals, "cg_damageDecals", "0", CVAR_ARCHIVE);
        trap_Cvar_Register(&cg_damageDecalsBullets, "cg_damageDecalsBullets", "0", CVAR_ARCHIVE);
        trap_Cvar_Register(&cg_damageDecalsTime, "cg_damageDecalsTime", XSTRING(DD_DEFAULT_TIME), CVAR_ARCHIVE);
        trap_Cvar_Register(&cg_damageDecalsMax, "cg_damageDecalsMax", XSTRING(DD_DEFAULT_MAX), CVAR_ARCHIVE);
        trap_Cvar_Register(&cg_damageDecalsStrength, "cg_damageDecalsStrength", "1", CVAR_ARCHIVE);
        trap_Cvar_Register(&cg_damageDecalsProfile, "cg_damageDecalsProfile", "0", 0);
        trap_Cvar_SetDescription("cg_damageDecals",
                                 "Damage marks: shallow dents, cracks, scrapes, scorches and stains where rockets, "
                                 "grenades, prox and rails hit, lit by the surface under them; they fade after "
                                 "cg_damageDecalsTime. 0 off, 1 on, 2 only during demo playback.");
        trap_Cvar_SetDescription("cg_damageDecalsBullets",
                                 "With cg_damageDecals on: machinegun, heavy machinegun, chaingun and shotgun impacts "
                                 "leave small pits too. 0 or 1.");
        trap_Cvar_SetDescription("cg_damageDecalsTime",
                                 "How long a damage mark lasts, in ms (1000..60000): full for two thirds of it, then "
                                 "it fades out.");
        trap_Cvar_SetDescription("cg_damageDecalsMax", "Damage marks at most (16..1024); a full pool drops its oldest.");
        trap_Cvar_SetDescription("cg_damageDecalsStrength",
                                 "How deep the relief and how dark the soot of the damage marks look, 0..2.");
        trap_Cvar_SetDescription("cg_damageDecalsProfile",
                                 "1: measure the damage marks; damageDecalsProfile prints the counts and the CPU time.");
        ddRegistered = qtrue;
    }
    if (ddUpdateTime == cg.time && cg.time) {
        return;
    }
    ddUpdateTime = cg.time;
    trap_Cvar_Update(&cg_damageDecals);
    trap_Cvar_Update(&cg_damageDecalsBullets);
    trap_Cvar_Update(&cg_damageDecalsTime);
    trap_Cvar_Update(&cg_damageDecalsMax);
    trap_Cvar_Update(&cg_damageDecalsStrength);
    trap_Cvar_Update(&cg_damageDecalsProfile);
}

static qboolean DD_On(void) {
    return (qboolean)(cg_damageDecals.integer == 1 || (cg_damageDecals.integer == 2 && cg.demoPlayback));
}

static double DD_Clock(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e6 + ts.tv_nsec * 1e-3;
}

static float DD_Rand(unsigned* s) {
    *s = *s * 1664525u + 1013904223u;
    return (float)((*s >> 8) & 0xFFFFFF) * (1.0f / 16777216.0f);
}

static int DD_Pool(void) {
    int n = cg_damageDecalsMax.integer;

    return n < DD_POOL_MIN ? DD_POOL_MIN : (n > DD_POOL_MAX ? DD_POOL_MAX : n);
}

static int DD_Life(void) {
    int n = cg_damageDecalsTime.integer;

    return n < 1000 ? 1000 : (n > 60000 ? 60000 : n);
}

static float DD_Strength(void) {
    float f = cg_damageDecalsStrength.value;

    return f < 0.0f ? 0.0f : (f > 2.0f ? 2.0f : f);
}

static void DD_Clear(void) {
    memset(ddAges, 0, sizeof(ddAges));
}

/* A seek back in a demo or a restart clears every mark; so does a smaller pool. */
static void DD_CheckRewind(void) {
    int pool = DD_Pool();

    if (cg.time < ddLastTime - 1) {
        DD_Clear();
    }
    if (pool < ddLastPool) {
        memset(&ddAges[pool], 0, sizeof(ddAges[0]) * (DD_POOL_MAX - pool));
    }
    ddLastTime = cg.time;
    ddLastPool = pool;
}

/* The time impacts are keyed on: the snapshot's in demos (as the impact debris). */
static int DD_EventTime(void) {
    if (!cg.demoPlayback) {
        return cg.time;
    }
    if (cg.snap && cg.snap->serverTime <= cg.time && cg.time - cg.snap->serverTime < 250) {
        return cg.snap->serverTime;
    }
    return cg.time;
}

static int DD_HitClass(int weapon) {
    switch (weapon) {
        case WP_ROCKET_LAUNCHER:
        case WP_GRENADE_LAUNCHER:
        case WP_PROX_LAUNCHER:
            return DD_HIT_EXPLOSIVE;
        case WP_RAILGUN:
            return DD_HIT_RAIL;
        case WP_MACHINEGUN:
        case WP_HMG:
        case WP_CHAINGUN:
        case WP_SHOTGUN:
            return cg_damageDecalsBullets.integer ? DD_HIT_BULLET : -1;
        default:
            return -1;
    }
}

static int DD_MarkFlags(void) {
    if (ddCapsTime != cg.time || !ddCapsTime) {
        ddCapsTime = cg.time;
        ddCaps = (int)trap_Cvar_VariableValue("r_markCaps");
    }
    return (ddCaps & 1) ? MARKF_OPAQUE : 0;
}

/*
From CG_MissileHitWall (and the bullet impacts): leaves a mark where weapon
hit origin, dir the surface normal.  qtrue when the mark brings its own
scorch, so the stock burn mark is not added.
*/
qboolean CG_DamageDecal(int weapon, const vec3_t origin, const vec3_t dir, int soundType) {
    vec3_t n, axis[3], corners[4], projection, lp, amb, dirColor, ldir, lt;
    vec3_t points[DD_MAX_POINTS * 2];
    markFragment_t frags[DD_MAX_FRAGS * 2];
    ddDecal_t* d;
    int hit, mat, slot, now, numFrags, i, j, total = 0;
    float radius, orientation, ambLum, dirLum, directional, lx, ly, scale, strength;
    unsigned seed;
    qboolean mirror;
    double c0 = 0.0;

    DD_Register();
    DD_CheckRewind();
    if (!DD_On() || soundType == IMPACTSOUND_FLESH) {
        return qfalse;
    }
    hit = DD_HitClass(weapon);
    if (hit < 0) {
        return qfalse;
    }
    if (!ddDarkShader) {
        ddDarkShader = trap_R_RegisterShader("impact/dmgDark");
        ddLightShader = trap_R_RegisterShader("impact/dmgLight");
        if (!ddDarkShader || !ddLightShader) {
            ddDarkShader = -1;
        }
    }
    if (ddDarkShader < 0) {
        return qfalse; // the pak without the shaders: the stock marks stay
    }
    if (cg_damageDecalsProfile.integer) {
        c0 = DD_Clock();
    }
    VectorCopy(dir, n);
    if (VectorNormalize(n) < 0.5f) {
        return qfalse;
    }
    mat = CG_ImpactMaterial(origin, n, soundType);
    if (mat < 0) {
        return qfalse; // sky, no impact
    }
    now = DD_EventTime();
    seed = CG_WfxHash(CG_WfxHash((unsigned)(int)(origin[0] * 4.0f), (unsigned)(int)(origin[1] * 4.0f),
                                 (unsigned)(int)(origin[2] * 4.0f)),
                      (unsigned)now, (unsigned)weapon * 31u + 0xDECAu);

    // the frame of the mark, as CG_ImpactMark makes it, turned at random
    radius = DD_Radius(hit, DD_Rand(&seed));
    orientation = DD_Rand(&seed) * 360.0f;
    mirror = (qboolean)(DD_Rand(&seed) < 0.5f);
    VectorCopy(n, axis[0]);
    PerpendicularVector(axis[1], axis[0]);
    RotatePointAroundVector(axis[2], axis[0], axis[1], orientation);
    CrossProduct(axis[0], axis[2], axis[1]);
    if (mirror) {
        VectorNegate(axis[1], axis[1]); // the s axis: the texture mirrored
    }
    for (i = 0; i < 3; i++) {
        corners[0][i] = origin[i] - radius * axis[1][i] - radius * axis[2][i];
        corners[1][i] = origin[i] + radius * axis[1][i] - radius * axis[2][i];
        corners[2][i] = origin[i] + radius * axis[1][i] + radius * axis[2][i];
        corners[3][i] = origin[i] - radius * axis[1][i] + radius * axis[2][i];
    }
    VectorScale(n, -20.0f, projection);
    numFrags = trap_CM_MarkFragments(4 | DD_MarkFlags(), (void*)corners, projection, DD_MAX_POINTS * 2, points[0],
                                     DD_MAX_FRAGS * 2, frags);
    if (numFrags <= 0) {
        ddProf.unplaced++;
        return qfalse;
    }

    slot = DD_PickSlot(ddAges, DD_Pool(), now);
    if (!DD_SlotFree(&ddAges[slot], now)) {
        ddProf.evicted++;
    }
    d = &ddDecals[slot];
    d->variant = (byte)DD_PickVariant(mat, hit, DD_Rand(&seed));

    // the light: which baked direction, and how much relief
    VectorMA(origin, 8.0f, n, lp);
    if (!trap_R_LightForPoint(lp, amb, dirColor, ldir)) {
        VectorSet(amb, 100.0f, 100.0f, 100.0f);
        VectorClear(dirColor);
        VectorCopy(n, ldir);
    }
    VectorNormalize(ldir);
    VectorMA(ldir, -DotProduct(ldir, n), n, lt);
    lx = DotProduct(lt, axis[1]);
    ly = DotProduct(lt, axis[2]);
    d->azimuth = (byte)DD_AzimuthBin((float)atan2(ly, lx));
    ambLum = amb[0] + amb[1] + amb[2];
    dirLum = (dirColor[0] + dirColor[1] + dirColor[2]) * (DotProduct(ldir, n) > 0.0f ? 1.0f : 0.3f);
    directional = dirLum / (ambLum + dirLum + 1.0f);
    // light straight down a surface lights a dent all round: less relief
    scale = (float)sqrt(lx * lx + ly * ly);
    directional *= scale < 0.25f ? 0.4f + 2.4f * scale : 1.0f;
    strength = DD_Strength();
    d->dark = strength * (0.6f + 0.4f * directional);
    d->light = strength * (0.25f + 0.75f * directional) * (mat == DD_MAT_METAL ? 1.35f : 1.0f);
    d->dark = d->dark > 1.0f ? 1.0f : d->dark;
    d->light = d->light > 1.0f ? 1.0f : d->light;

    // the fragments, in the decal's tile of the atlas
    d->numFrags = 0;
    for (i = 0; i < numFrags && d->numFrags < DD_MAX_FRAGS; i++) {
        int np = frags[i].numPoints;

        if (np < 3 || total + np > DD_MAX_POINTS) {
            continue;
        }
        for (j = 0; j < np; j++) {
            vec3_t delta;

            VectorCopy(points[frags[i].firstPoint + j], d->xyz[total + j]);
            VectorSubtract(d->xyz[total + j], origin, delta);
            DD_TileST(d->variant, d->azimuth, 0.5f + DotProduct(delta, axis[1]) * 0.5f / radius,
                      0.5f + DotProduct(delta, axis[2]) * 0.5f / radius, d->st[total + j]);
        }
        d->fragPoints[d->numFrags++] = (byte)np;
        total += np;
    }
    if (!d->numFrags) {
        ddAges[slot].life = 0;
        ddProf.unplaced++;
        return qfalse;
    }
    ddAges[slot].born = now;
    ddAges[slot].life = DD_Life();
    ddProf.spawns++;
    if (cg_damageDecalsProfile.integer) {
        ddProf.spawnUs += DD_Clock() - c0;
    }
    return (qboolean)(hit == DD_HIT_EXPLOSIVE);
}

/* Once a frame, from CG_AddMarks: every live mark, both passes. */
void CG_DamageDecalsDraw(void) {
    polyVert_t verts[DD_MAX_POINTS];
    int i, j, k, pool, live = 0, polys = 0;
    double c0 = 0.0;

    DD_Register();
    DD_CheckRewind();
    if (cg_damageDecalsProfile.integer) {
        c0 = DD_Clock();
    }
    pool = DD_Pool();
    for (i = 0; i < pool && ddDarkShader > 0; i++) {
        const ddDecal_t* d = &ddDecals[i];
        float f;
        byte dark, light;
        int first = 0;

        if (ddAges[i].life <= 0) {
            continue;
        }
        f = DD_FadeAt(cg.time - ddAges[i].born, ddAges[i].life);
        if (f <= 0.0f) {
            if (cg.time - ddAges[i].born >= ddAges[i].life) {
                ddAges[i].life = 0; // over: the slot is free
            }
            continue;
        }
        live++;
        if (CG_WfxHiddenFrame()) {
            continue; // cg_weaponFxProfile 2 leaves this frame out: the marks too
        }
        dark = (byte)(d->dark * f * 255.0f);
        light = (byte)(d->light * f * 255.0f);
        for (j = 0; j < d->numFrags; j++) {
            int np = d->fragPoints[j];

            for (k = 0; k < np; k++) {
                VectorCopy(d->xyz[first + k], verts[k].xyz);
                verts[k].st[0] = d->st[first + k][0];
                verts[k].st[1] = d->st[first + k][1];
                verts[k].modulate[0] = verts[k].modulate[1] = verts[k].modulate[2] = dark;
                verts[k].modulate[3] = 255;
            }
            if (dark) {
                trap_R_AddPolyToScene(ddDarkShader, np, verts);
                polys++;
            }
            if (light) {
                for (k = 0; k < np; k++) {
                    verts[k].modulate[0] = verts[k].modulate[1] = verts[k].modulate[2] = light;
                }
                trap_R_AddPolyToScene(ddLightShader, np, verts);
                polys++;
            }
            first += np;
        }
    }
    if (cg_damageDecalsProfile.integer) {
        ddProf.cpuUs += DD_Clock() - c0;
        ddProf.frames++;
        ddProf.live += live;
        ddProf.polys += polys;
        if (live > ddProf.maxLive) {
            ddProf.maxLive = live;
        }
    }
}

/* damageDecalsProfile [reset] */
void CG_DamageDecalsProfile_f(void) {
    int f = ddProf.frames ? ddProf.frames : 1;

    DD_Register();
    CG_Printf("damagedecals (cg_damageDecals %d, pool %d, life %d ms): %d frames, cpu %.4f ms/frame drawing, %.1f marks "
              "alive (max %d), %.1f polys/frame; %d made (%.1f us each), %d dropped for a full pool, %d found no "
              "surface\n",
              cg_damageDecals.integer, DD_Pool(), DD_Life(), ddProf.frames, ddProf.cpuUs / 1000.0 / f,
              (float)ddProf.live / f, ddProf.maxLive, (float)ddProf.polys / f, ddProf.spawns,
              ddProf.spawns ? ddProf.spawnUs / ddProf.spawns : 0.0, ddProf.evicted, ddProf.unplaced);
    if (trap_Argc() > 1 && !Q_stricmp(CG_Argv(1), "reset")) {
        memset(&ddProf, 0, sizeof(ddProf));
    }
}

void CG_DamageDecalsInit(void) {
    DD_Register();
    DD_Clear();
    memset(&ddProf, 0, sizeof(ddProf));
    ddDarkShader = ddLightShader = 0;
    if (cg_damageDecals.integer) {
        // load the atlas with the map, not on the first impact
        ddDarkShader = trap_R_RegisterShader("impact/dmgDark");
        ddLightShader = trap_R_RegisterShader("impact/dmgLight");
        if (!ddDarkShader || !ddLightShader) {
            ddDarkShader = -1;
        }
    }
    ddLastTime = 0;
    ddLastPool = DD_Pool();
    ddCapsTime = 0;
}

void CG_DamageDecalsShutdown(void) {
    if (ddRegistered && cg_damageDecalsProfile.integer && ddProf.frames) {
        CG_DamageDecalsProfile_f();
    }
}
