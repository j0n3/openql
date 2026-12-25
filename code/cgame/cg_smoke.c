/*
===========================================================================
Copyright (C) 2026 ioquakelive contributors

This file is part of ioquakelive source code.

ioquakelive source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

ioquakelive source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with ioquakelive source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// Missile smoke modes (cg_smoke).
//
// 0 keeps the classic flat sprites.  1 and 2 hand every trail puff to the
// renderer as an RT_SMOKE event and let it light, soften and (in 2) simulate
// the smoke; see code/renderergl2/tr_smoke.c.  The renderer says what it can
// do through r_smokeCaps, so with another renderer, or without compute
// shaders for mode 2, the mode drops to what works.
//
// In mode 2 the smoke is also told what moves through it, so it can react:
// players and missiles every frame (CG_SmokeAddInteractions), explosions and
// rail shots when they happen.  These ride the same RT_SMOKE entity with
// their own types; see tr_types.h.

#include "cg_local.h"

int CG_SmokeMode(void) {
    static int frame = -1;
    static int mode;
    int caps;

    if (frame == cg.clientFrame)
        return mode;
    frame = cg.clientFrame;

    mode = cg_smoke.integer;
    if (mode <= 0) {
        mode = 0;
        return mode;
    }

    caps = (int)trap_Cvar_VariableValue("r_smokeCaps");
    if (mode > caps)
        mode = caps;
    return mode;
}

void CG_SmokeTrailPuff(const vec3_t origin, const vec3_t velocity, int time, int life, float radius, int trail, smokeTrailType_t type) {
    refEntity_t re;

    memset(&re, 0, sizeof(re));
    re.reType = RT_SMOKE;
    VectorCopy(origin, re.origin);
    VectorCopy(velocity, re.oldorigin);
    re.radius = radius;
    re.frame = time;
    re.oldframe = life;
    re.skinNum = trail;
    re.hModel = type;
    trap_R_AddRefEntityToScene(&re);
}

// Players and missiles of this frame, for the volumetric smoke to push around.
static void CG_SmokeMover(int id, smokeTrailType_t type, const vec3_t origin, const vec3_t velocity,
                          const vec3_t mins, const vec3_t maxs, float radius, int weapon) {
    refEntity_t re;

    memset(&re, 0, sizeof(re));
    re.reType = RT_SMOKE;
    VectorCopy(origin, re.origin);
    VectorCopy(velocity, re.oldorigin);
    if (mins)
        VectorCopy(mins, re.axis[0]);
    if (maxs)
        VectorCopy(maxs, re.axis[1]);
    re.radius = radius;
    re.frame = cg.time;
    re.oldframe = weapon;
    re.skinNum = id;
    re.hModel = type;
    trap_R_AddRefEntityToScene(&re);
}

static void CG_SmokePlayerBox(const entityState_t* es, vec3_t mins, vec3_t maxs) {
    int x, zd, zu;

    if (es->solid && es->solid != SOLID_BMODEL) {
        x = es->solid & 255;
        zd = (es->solid >> 8) & 255;
        zu = ((es->solid >> 16) & 255) - 32;
    } else {
        x = 15;
        zd = 24;
        zu = (es->eFlags & EF_DEAD) ? -8 : 32;
    }
    VectorSet(mins, -x, -x, -zd);
    VectorSet(maxs, x, x, zu);
}

void CG_SmokeAddInteractions(void) {
    int i;
    vec3_t mins, maxs;

    if (CG_SmokeMode() < 2 || !cg.snap)
        return;

    for (i = 0; i < cg.snap->numEntities; i++) {
        centity_t* cent = &cg_entities[cg.snap->entities[i].number];
        const entityState_t* es = &cent->currentState;

        if (!cent->currentValid || (es->eFlags & EF_NODRAW))
            continue;

        if (es->eType == ET_PLAYER) {
            if (es->clientNum == cg.snap->ps.clientNum)
                continue;   // the predicted entity below stands for it
            CG_SmokePlayerBox(es, mins, maxs);
            CG_SmokeMover(es->number, SMOKE_MOVER_PLAYER, cent->lerpOrigin, es->pos.trDelta, mins, maxs, 0.0f, 0);
        } else if (es->eType == ET_MISSILE) {
            float radius;
            vec3_t velocity;

            switch (es->weapon) {
                case WP_ROCKET_LAUNCHER:
                    radius = 12.0f;
                    break;
                case WP_GRENADE_LAUNCHER:
                case WP_PROX_LAUNCHER:
                    radius = 10.0f;
                    break;
                case WP_PLASMAGUN:
                    radius = 9.0f;
                    break;
                case WP_BFG:
                    radius = 18.0f;
                    break;
                default:
                    radius = 6.0f;
                    break;
            }
            BG_EvaluateTrajectoryDelta(&es->pos, cg.time, velocity);
            CG_SmokeMover(0x20000 + es->number, SMOKE_MOVER_MISSILE, cent->lerpOrigin, velocity, NULL, NULL, radius, es->weapon);
        }
    }

    // the player the camera follows is not among the snapshot entities
    if (cg.snap->ps.pm_type != PM_SPECTATOR && cg.snap->ps.pm_type != PM_INTERMISSION) {
        const centity_t* cent = &cg.predictedPlayerEntity;
        CG_SmokePlayerBox(&cent->currentState, mins, maxs);
        if (cg.predictedPlayerState.pm_flags & PMF_DUCKED)
            maxs[2] = 16;
        CG_SmokeMover(cg.snap->ps.clientNum, SMOKE_MOVER_PLAYER, cg.predictedPlayerState.origin, cg.predictedPlayerState.velocity, mins, maxs, 0.0f, 0);
    }
}

// A missile went off: a pulse of expanding hot air through the smoke.
void CG_SmokeExplosion(int weapon, const vec3_t origin) {
    vec3_t zero = {0, 0, 0};
    float radius;

    if (CG_SmokeMode() < 2)
        return;

    switch (weapon) {
        case WP_ROCKET_LAUNCHER:
        case WP_GRENADE_LAUNCHER:
        case WP_PROX_LAUNCHER:
            radius = 120.0f;
            break;
        case WP_BFG:
            radius = 160.0f;
            break;
        case WP_PLASMAGUN:
            radius = 40.0f;
            break;
        default:
            return;
    }
    CG_SmokeMover(0, SMOKE_EVENT_EXPLOSION, origin, zero, NULL, NULL, radius, weapon);
}

// A rail slug cuts a thin line through the smoke.
void CG_SmokeRail(const vec3_t start, const vec3_t end) {
    if (CG_SmokeMode() < 2)
        return;
    CG_SmokeMover(0, SMOKE_EVENT_RAIL, start, end, NULL, NULL, 8.0f, WP_RAILGUN);
}

enum {
    SHOT_KIND_SHOTGUN = 1,
    SHOT_KIND_MACHINEGUN,
    SHOT_KIND_HEAVY
};

#define SHOT_VIEW 0x100

// Last drawn origin of each gun, in third person and first person.
static struct {
    int time;
    vec3_t origin;
} cg_shotOrigins[MAX_CLIENTS][2];

void CG_RecordShotOrigin(int client, const refEntity_t* gun, const refEntity_t* barrel, int weapon, qboolean view) {
    const refEntity_t* frame = gun;
    vec3_t local, origin;
    int slot = view ? 1 : 0;

    if (cg_shotSmoke.value <= 0.0f || CG_SmokeMode() <= 0 || client < 0 || client >= MAX_CLIENTS ||
        (!view && (gun->renderfx & RF_THIRD_PERSON)))
        return;

    switch (weapon) {
        case WP_SHOTGUN:
            VectorSet(local, 18.6f, -0.335f, 2.25f);
            break;
        case WP_MACHINEGUN:
            VectorSet(local, 24.9f, -0.31f, 0.17f);
            break;
        case WP_HMG:
            VectorSet(local, 20.4f, -0.03f, 0.73f);
            break;
        case WP_CHAINGUN: {
            float bestUp = -2.0f;
            int k;
            if (!barrel)
                return;
            frame = barrel;
            VectorSet(local, 12.9f, 0.0f, 2.0f);
            // The six rotating barrels contribute the origin of the uppermost one.
            for (k = 0; k < 6; k++) {
                float angle = k * 2.0f * M_PI / 6;
                float y = sin(angle), z = cos(angle);
                float up = y * DotProduct(barrel->axis[1], gun->axis[2]) + z * DotProduct(barrel->axis[2], gun->axis[2]);
                if (up > bestUp) {
                    bestUp = up;
                    VectorSet(local, 12.9f, y * 2.0f, z * 2.0f);
                }
            }
            break;
        }
        default:
            return;
    }

    VectorMA(frame->origin, local[0], frame->axis[0], origin);
    VectorMA(origin, local[1], frame->axis[1], origin);
    VectorMA(origin, local[2], frame->axis[2], cg_shotOrigins[client][slot].origin);
    cg_shotOrigins[client][slot].time = cg.time;
}

/*
Where a shot of this entity left its gun: the opening of the gun as it is
drawn (the first person one when the camera is in that player), else the
point the game fires from.
*/
static void CG_ShotStart(int entityNum, const vec3_t fallback, vec3_t start, qboolean *view) {
    int slot;

    *view = qfalse;
    VectorCopy(fallback, start);
    if (entityNum < 0 || entityNum >= MAX_CLIENTS)
        return;
    *view = entityNum == cg.snap->ps.clientNum && !cg.renderingThirdPerson;
    slot = *view ? 1 : 0;
    if (cg_shotOrigins[entityNum][slot].time && cg.time - cg_shotOrigins[entityNum][slot].time >= 0 &&
        cg.time - cg_shotOrigins[entityNum][slot].time < 250)
        VectorCopy(cg_shotOrigins[entityNum][slot].origin, start);
}

/*
A shot's smoke trail: from the gun of entityNum (or from 'from' when its gun
is not known) to where it hit.
*/
void CG_ShotSmoke(int entityNum, int weapon, const vec3_t from, const vec3_t end) {
    refEntity_t re;
    vec3_t start;
    qboolean view;
    int kind;
    static int serial;

    if (cg_shotSmoke.value <= 0.0f || CG_SmokeMode() <= 0)
        return;
    switch (weapon) {
        case WP_SHOTGUN:
            kind = SHOT_KIND_SHOTGUN;
            break;
        case WP_MACHINEGUN:
            kind = SHOT_KIND_MACHINEGUN;
            break;
        case WP_HMG:
        case WP_CHAINGUN:
            kind = SHOT_KIND_HEAVY;
            break;
        default:
            return;
    }
    CG_ShotStart(entityNum, from, start, &view);
    if (Distance(start, end) < 8.0f)
        return;

    memset(&re, 0, sizeof(re));
    re.reType = RT_SMOKE;
    VectorCopy(start, re.origin);
    VectorCopy(end, re.oldorigin);
    re.radius = Com_Clamp(0.0f, 2.0f, cg_shotSmoke.value);
    re.frame = cg.time;
    re.oldframe = kind | (view ? SHOT_VIEW : 0);
    re.skinNum = (++serial) & 0xFFFF;
    re.hModel = SMOKE_SHOT;
    trap_R_AddRefEntityToScene(&re);
}
