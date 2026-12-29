// Olympics, the generic parts the events share (O-28): the loadout of an
// attempt, timed courses with gates, targets to shoot, and measures. The
// events in g_oly_ev_*.c use them through g_olympics_local.h; the pure
// rules underneath (gates, hit tests, penalties, accuracy) are in
// g_olympics_marks.h, covered by tests/olympics_records_regression.c.

#include "g_olympics_local.h"

/*
==============================================================================
Loadout: weapons, ammo, health and armour, set for every attempt
==============================================================================
*/

static const olyLoadout_t *OLY_Loadout(void) {
    static const olyLoadout_t none;

    return oly.event ? &oly.event->loadout : &none;
}

// The weapons of this round's event, as a bit mask with the gauntlet.
static int OLY_LoadoutWeapons(void) {
    int weapons = (1 << WP_GAUNTLET) | OLY_Loadout()->weapons;

    if (oly.event) {
        weapons |= 1 << oly.event->weapon;
    }
    return weapons;
}

static void OLY_FillAmmo(gclient_t *cl) {
    int weapons = OLY_LoadoutWeapons(), ammo = OLY_Loadout()->ammo, i;

    for (i = WP_GAUNTLET; i < MAX_WEAPONS && i < WP_NUM_WEAPONS; i++) {
        if (weapons & (1 << i)) {
            cl->ps.ammo[i] = (i == WP_GAUNTLET || ammo <= 0) ? -1 : ammo;
        }
    }
}

static void OLY_FillHealth(gentity_t *ent) {
    const olyLoadout_t *lo = OLY_Loadout();
    gclient_t *cl = ent->client;
    int health = OLY_LoadoutHealth(lo->health, cl->ps.stats[STAT_MAX_HEALTH]);

    if (cl->ps.stats[STAT_HEALTH] < health) {
        ent->health = cl->ps.stats[STAT_HEALTH] = health;
    }
    if (cl->ps.stats[STAT_ARMOR] < lo->armor) {
        ent->s.armor = cl->ps.stats[STAT_ARMOR] = lo->armor;
    }
}

// At a spawn: only the event's weapons (the gauntlet too), its ammo, its
// health and armour, no powerups.
void OLY_ApplyLoadout(gentity_t *ent) {
    const olyLoadout_t *lo = OLY_Loadout();
    gclient_t *cl = ent->client;
    weapon_t weapon = oly.event ? oly.event->weapon : WP_GAUNTLET;
    int i;

    cl->ps.stats[STAT_WEAPONS] = OLY_LoadoutWeapons();
    for (i = 0; i < MAX_WEAPONS; i++) {
        cl->ps.ammo[i] = 0;
    }
    OLY_FillAmmo(cl);
    cl->ps.weapon = weapon;
    cl->ps.weaponstate = WEAPON_READY;
    for (i = 0; i < MAX_POWERUPS; i++) {
        cl->ps.powerups[i] = 0;
    }
    ent->health = cl->ps.stats[STAT_HEALTH] = OLY_LoadoutHealth(lo->health, cl->ps.stats[STAT_MAX_HEALTH]);
    ent->s.armor = cl->ps.stats[STAT_ARMOR] = lo->armor;
}

// Whether this round's event lets attempts cost health.
qboolean OLY_LoadoutHurts(void) {
    return OLY_Loadout()->selfDamage || OLY_Loadout()->fallDamage;
}

// Every frame of a playing client: between attempts (idle or armed) the
// loadout is kept full, so the next attempt starts with all of it. During
// an attempt counted ammo is not refilled, and health only when the event
// lets nothing hurt (then health never drops, as before O-28).
void OLY_KeepLoadout(gentity_t *ent, olyClient_t *oc) {
    if (oc->state <= ATT_ARMED) {
        OLY_FillAmmo(ent->client);
        OLY_FillHealth(ent);
    } else if (!OLY_LoadoutHurts()) {
        OLY_FillHealth(ent);
    }
}

// O-37: whether this client's armour over max health ticks down this
// second. During an attempt the event's loadout armour holds (between
// attempts OLY_KeepLoadout refills it anyway); outside Olympics it does.
qboolean OLY_ArmorTicksDown(gentity_t *ent) {
    qboolean attempt = OLY_Enabled() && ent && ent->client && OLY_Live() && oly.event &&
                       olyClients[ent - g_entities].state > ATT_ARMED;

    return OLY_ArmorDecays(attempt, ent->client->ps.stats[STAT_ARMOR], attempt ? OLY_Loadout()->armor : 0);
}

qboolean OLY_ForceFallDamage(gentity_t *ent) {
    return OLY_Enabled() && ent && ent->client && OLY_Live() && oly.event && oly.event->loadout.fallDamage;
}

/*
==============================================================================
Courses: start, gates in order, finish
==============================================================================
*/

// The gates the move from -> to went through or missed (the station's,
// in order). A missed gate either ends the run (the event's gatePenalty is
// 0: returns -1) or adds gatePenalty ms to its time. Returns the gates
// missed in this move.
int OLY_CourseGates(gentity_t *ent, olyClient_t *oc, const vec3_t from, const vec3_t to) {
    int missed;

    if (!oly.hasStation || !oly.station.numGates || oc->nextGate >= oly.station.numGates) {
        return 0;
    }
    missed = OLY_GateStep(oly.station.gates, oly.station.numGates, &oc->nextGate, from, to);
    if (!missed) {
        return 0;
    }
    oc->gatesMissed += missed;
    if (oly.event->gatePenalty <= 0) {
        OLY_Foul(ent, oc, va("missed gate %d", oc->nextGate));
        return -1;
    }
    oc->penalty += missed * oly.event->gatePenalty;
    OLY_CenterPrint(ent - g_entities, va("^1Missed gate %d^7: +%d.%d s", oc->nextGate,
                                         missed * oly.event->gatePenalty / 1000,
                                         missed * oly.event->gatePenalty % 1000 / 100));
    return missed;
}

// At the finish: gates never reached are missed too. qtrue when that ends
// the run (a foul).
qboolean OLY_CourseMissedAtFinish(gentity_t *ent, olyClient_t *oc) {
    int left = oly.hasStation ? oly.station.numGates - oc->nextGate : 0;

    if (left <= 0) {
        return qfalse;
    }
    oc->nextGate = oly.station.numGates;
    oc->gatesMissed += left;
    if (oly.event->gatePenalty <= 0) {
        OLY_Foul(ent, oc, va("missed gate %d", oly.station.numGates - left + 1));
        return qtrue;
    }
    oc->penalty += left * oly.event->gatePenalty;
    return qfalse;
}

// A time with the attempt's penalty seconds.
int OLY_TimedMark(const olyClient_t *oc, int msec) {
    return OLY_PenaltyTime(msec, oc->penalty);
}

// The highest point of the attempt so far (oc->peak, an origin height).
void OLY_TrackPeak(olyClient_t *oc, const vec3_t origin) {
    if (origin[2] > oc->peak) {
        oc->peak = origin[2];
    }
}

// A timed course between a station's start and finish lines (the time
// trial, the hurdles, and any course of the new events). A run is armed
// standing still in the start box (O-24: at most the station's "back" behind
// the start line, within its width), and the clock starts on the way out of
// the box over the line: no flying start from further back. Leaving the box
// any other way, or coming back behind the start line during a run, disarms.
// Times come from the client's command clock, interpolated to the moment
// each line was crossed. On a map's race course the race points time it
// instead (OLY_RaceFinished).
void OLY_CourseFrame(gentity_t *ent, olyClient_t *oc) {
    const olyPoint_t *start = &oly.station.start;
    const float *origin = ent->client->ps.origin;
    int clientNum = ent - g_entities;
    int cmdTime = ent->client->ps.commandTime;
    float frac;
    qboolean inBox;

    if (!oly.hasStation) {
        return;
    }
    if (oc->prevCmdTime <= 0 || oc->prevCmdTime > cmdTime) {
        oc->prevCmdTime = cmdTime;  // first command after a spawn
    }
    inBox = OLY_InStartBox(OLY_LineDist(start, origin), OLY_LineSide(start, origin), OLY_StartBack(),
                           oly.station.width);
    switch (oc->state) {
    case ATT_ARMED:
        if (OLY_CrossLine(start, oly.station.width, oc->prevOrigin, origin, &frac) == CROSS_HIT) {
            OLY_CenterPrint(clientNum, "^2Go!");
            oc->state = ATT_RUNNING;
            oc->startTime = oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac);
            oc->nextGate = oc->gatesMissed = oc->penalty = 0;
        } else if (!inBox) {
            oc->state = ATT_IDLE;
            oc->hinted = qfalse;
            OLY_CenterPrint(clientNum, "Out of the start box\nStand still in it to start again");
        }
        break;
    case ATT_RUNNING:
        if (OLY_LineDist(start, origin) < 0 && !(oly.event->lap && oc->nextGate > 0)) {
            // back behind the start line: the run is off, arm again in the box
            // (a lap, O-44: only before its first gate; after it the far side
            // of the lap is behind the line, and the gates keep the order)
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(clientNum, "Back behind the start\nStand still in the start box to go again");
        } else if (OLY_CourseGates(ent, oc, oc->prevOrigin, origin) < 0) {
            break;  // a missed gate ended the run
        } else if (OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, origin, &frac) == CROSS_HIT) {
            int finish = oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac);

            if (OLY_CourseMissedAtFinish(ent, oc)) {
                break;
            }
            OLY_Result(ent, oc, OLY_TimedMark(oc, finish - oc->startTime));  // thousandths of a second
        } else if (cmdTime - oc->startTime > 600000) {
            OLY_Foul(ent, oc, "time limit: 10 minutes");
        }
        break;
    default:
        oc->state = ATT_IDLE;
        if (!oc->stillSince || level.time - oc->stillSince < OLY_STILL_TIME) {
            break;
        }
        if (inBox) {
            oc->state = ATT_ARMED;
            OLY_CenterPrint(clientNum, "Ready: the clock starts at the line");
        } else if (!oc->hinted && OLY_LineDist(start, origin) < 0) {
            oc->hinted = qtrue;
            OLY_CenterPrint(clientNum, "Stand still in the start box, just behind the line");
        }
        break;
    }
}

/*
==============================================================================
Targets: spawned from the station file, hit tests per weapon
==============================================================================
*/

#define OLY_MAX_TARGETS   256
#define OLY_SG_SPREAD     0.043f   // shotgun: a target this much bigger per unit away (half the pattern)
#define OLY_TARGET_FALL   2048.0f  // a launched target that falls this far below its launcher is gone

typedef struct {
    gentity_t *ent;
    int owner;        // the client whose target it is, or -1: anyone's
    int index;        // in oly.station.targets
    int popTime;      // level.time it shows (and starts moving)
    int hideTime;     // level.time it hides by itself (0: never)
    qboolean up;
} olyTarget_t;

static olyTarget_t olyTargets[OLY_MAX_TARGETS];
static int olyBurstTime[MAX_CLIENTS];  // O-34: level.time of the last hit burst shown to each owner

#define OLY_BURST_GAP 250  // ms between two hit bursts for one owner (the lightning gun hits 20 times a second)

// O-34: who is sent an entity of owner's (a target, a hit burst): the owner
// and the spectators following them, or everyone (OLY_TargetVis).
static void OLY_TargetVisApply(gentity_t *e, int owner) {
    switch (OLY_TargetVis(owner, level.maxclients)) {
    case OLY_TVIS_MASK:
        e->r.svFlags |= SVF_CLIENTMASK;
        e->r.singleClient = 1 << owner;
        break;
    case OLY_TVIS_SINGLE:
        e->r.svFlags |= SVF_SINGLECLIENT;
        e->r.singleClient = owner;
        break;
    default:
        break;
    }
}

static olyTarget_t *OLY_TargetOf(const gentity_t *ent) {
    int i;

    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        if (olyTargets[i].ent == ent && ent) {
            return &olyTargets[i];
        }
    }
    return NULL;
}

static const olyTargetDef_t *OLY_TargetDef(const olyTarget_t *t) {
    return &oly.station.targets[t->index];
}

// Where a target is at time.
static void OLY_TargetPosAt(const olyTarget_t *t, int time, vec3_t out) {
    const olyTargetDef_t *td = OLY_TargetDef(t);

    if (td->launched) {
        OLY_LaunchPos(td->origin, td->launch, DEFAULT_GRAVITY, time - t->popTime, out);
    } else {
        OLY_PathPos(td->origin, (const float (*)[3])td->path, td->numPath, td->speed, time - t->popTime, out);
    }
}

// Moves the entity: clients interpolate it on a line (a path) or a fall (a launch).
static void OLY_TargetMove(olyTarget_t *t) {
    const olyTargetDef_t *td = OLY_TargetDef(t);
    gentity_t *e = t->ent;
    vec3_t now, next;

    if (td->launched) {
        e->s.pos.trType = TR_GRAVITY;
        e->s.pos.trTime = t->popTime;
        VectorCopy(td->origin, e->s.pos.trBase);
        VectorCopy(td->launch, e->s.pos.trDelta);
        OLY_TargetPosAt(t, level.time, now);
        VectorCopy(now, e->r.currentOrigin);
    } else if (td->numPath && td->speed > 0) {
        OLY_TargetPosAt(t, level.time, now);
        OLY_TargetPosAt(t, level.time + 50, next);
        e->s.pos.trType = TR_LINEAR;
        e->s.pos.trTime = level.time;
        VectorCopy(now, e->s.pos.trBase);
        VectorSubtract(next, now, e->s.pos.trDelta);
        VectorScale(e->s.pos.trDelta, 20.0f, e->s.pos.trDelta);
        VectorCopy(now, e->r.currentOrigin);
    } else {
        G_SetOrigin(e, (float *)td->origin);
    }
    trap_LinkEntity(e);
}

// A target of the station (index in its "targets") for owner (a client, or
// -1: anyone's), showing delay ms from now plus its own delay. Only its
// owner and whoever follows them see it (O-34). Without a model of its own
// the cgame draws it as a disc of its size facing the viewer, centred on its
// hit test (OLY_FLAG_TARGET; older cgames draw OLY_TARGET_MODEL).
gentity_t *OLY_TargetSpawn(int owner, int index, int delay) {
    const olyTargetDef_t *td;
    olyTarget_t *t = NULL;
    gentity_t *e;
    int i;

    if (!oly.hasStation || index < 0 || index >= oly.station.numTargets) {
        return NULL;
    }
    for (i = 0; i < OLY_MAX_TARGETS && !t; i++) {
        if (!olyTargets[i].ent) {
            t = &olyTargets[i];
        }
    }
    if (!t) {
        G_Printf("olympics: more than %d targets, one left out\n", OLY_MAX_TARGETS);
        return NULL;
    }
    td = &oly.station.targets[index];
    e = G_Spawn();
    e->classname = "oly_target";
    e->s.eType = ET_GENERAL;
    e->s.modelindex = G_ModelIndex((char *)(td->model[0] ? td->model : OLY_TARGET_MODEL));
    if (!td->model[0]) {
        e->s.generic1 = OLY_FLAG_TARGET;
        e->s.angles2[0] = td->size;
    }
    e->r.contents = 0;  // shots and players go through: the hit tests are ours (rockets: OLY_MissileFuse)
    e->r.svFlags |= SVF_NOCLIENT;  // until it pops up
    OLY_TargetVisApply(e, owner);
    G_SetOrigin(e, (float *)td->origin);
    t->ent = e;
    t->owner = owner;
    t->index = index;
    t->popTime = level.time + delay + td->delay;
    t->hideTime = td->up > 0 ? t->popTime + td->up : 0;
    t->up = qfalse;
    trap_LinkEntity(e);
    return e;
}

// Every target of the station for owner, delay ms from now (plus each one's own delay).
void OLY_TargetsSpawnAll(int owner, int delay) {
    int i;

    for (i = 0; oly.hasStation && i < oly.station.numTargets; i++) {
        OLY_TargetSpawn(owner, i, delay);
    }
}

static void OLY_TargetFree(olyTarget_t *t) {
    if (t->ent && t->ent->inuse && t->ent->classname && !strcmp(t->ent->classname, "oly_target")) {
        G_FreeEntity(t->ent);
    }
    Com_Memset(t, 0, sizeof(*t));
}

// A target goes (hit, or done with): the event calls it when a hit ends it.
void OLY_TargetHide(gentity_t *target) {
    olyTarget_t *t = OLY_TargetOf(target);

    if (t) {
        OLY_TargetFree(t);
    }
}

// owner's targets (-1: every target).
void OLY_TargetsClear(int owner) {
    int i;

    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        if (olyTargets[i].ent && (owner < 0 || olyTargets[i].owner == owner)) {
            OLY_TargetFree(&olyTargets[i]);
        }
    }
}

// owner's targets still to hit, shown or waiting to pop up.
int OLY_TargetsLeft(int owner) {
    int i, n = 0;

    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        n += olyTargets[i].ent && olyTargets[i].owner == owner;
    }
    return n;
}

// Whose target an entity is: a client, -1 for anyone's, -2 for no target.
int OLY_TargetOwner(const gentity_t *target) {
    const olyTarget_t *t = OLY_TargetOf(target);

    return t ? t->owner : -2;
}

// The index in the station's "targets" of a target entity (-1: not one).
int OLY_TargetIndex(const gentity_t *target) {
    const olyTarget_t *t = OLY_TargetOf(target);

    return t ? t->index : -1;
}

// Pop-ups, time outs and movement.
void OLY_TargetsRunFrame(void) {
    int i;

    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        olyTarget_t *t = &olyTargets[i];
        qboolean gone;

        if (!t->ent) {
            continue;
        }
        if (!t->ent->inuse) {
            Com_Memset(t, 0, sizeof(*t));
            continue;
        }
        if (!t->up) {
            if (level.time < t->popTime) {
                continue;
            }
            t->up = qtrue;
            t->ent->r.svFlags &= ~SVF_NOCLIENT;
        }
        OLY_TargetMove(t);
        gone = (t->hideTime && level.time >= t->hideTime) ||
               (OLY_TargetDef(t)->launched && t->ent->r.currentOrigin[2] < OLY_TargetDef(t)->origin[2] - OLY_TARGET_FALL);
        if (gone) {
            gentity_t *e = t->ent;
            int owner = t->owner;

            if (owner >= 0 && oly.event && oly.event->targetTimeout && OLY_Live() &&
                OLY_IsPlaying(&g_entities[owner])) {
                olyClients[owner].targetsDone++;
                oly.event->targetTimeout(&g_entities[owner], &olyClients[owner], e);
            }
            if (t->ent == e) {
                OLY_TargetFree(t);  // the callback may have freed it already
            }
        }
    }
}

// Whether a shot from start to point is blocked by the world.
static qboolean OLY_ShotBlocked(gentity_t *ent, const vec3_t start, const vec3_t point) {
    trace_t tr;

    trap_Trace(&tr, start, NULL, NULL, point, ent->s.number, MASK_SOLID);
    return tr.fraction < 1.0f && !tr.startsolid;
}

static qboolean OLY_IsHitscan(int weapon, float *range) {
    switch (weapon) {
    case WP_RAILGUN:
    case WP_MACHINEGUN:
    case WP_HMG:
    case WP_SHOTGUN:
        *range = 8192 * 16;
        return qtrue;
    case WP_LIGHTNING:
        *range = LIGHTNING_RANGE;
        return qtrue;
    default:
        return qfalse;
    }
}

// O-34: a hit sounds and shows, for the shooter and whoever follows them:
// the hit beep (PERS_HITS, as a hit on a player) and a small burst on the
// target (at most one each OLY_BURST_GAP).
static void OLY_HitFeedback(gentity_t *ent, const vec3_t point) {
    int owner = ent - g_entities;
    gentity_t *burst;
    vec3_t up = {0, 0, 1};

    ent->client->ps.persistant[PERS_HITS]++;
    if (olyBurstTime[owner] && level.time >= olyBurstTime[owner] && level.time - olyBurstTime[owner] < OLY_BURST_GAP) {
        return;
    }
    olyBurstTime[owner] = level.time;
    burst = G_TempEntity((float *)point, EV_MISSILE_MISS);
    burst->s.eventParm = DirToByte(up);
    burst->s.weapon = WP_PLASMAGUN;
    OLY_TargetVisApply(burst, owner);
}

// The player fired, in an event with targets: a hitscan shot is tested at
// once against the player's targets (the nearest one it reaches counts);
// a rocket or grenade counts as a shot now and hits on its explosion
// (OLY_TargetsExplosion). Other players' targets are never tested.
void OLY_TargetsFired(gentity_t *ent, olyClient_t *oc) {
    gclient_t *cl = ent->client;
    int weapon = ent->s.weapon, owner = ent - g_entities, i;
    olyTarget_t *best = NULL;
    vec3_t eye, forward, point;
    float range, bestDist = 0;
    olyHit_t hit;

    if (!oly.event || !oly.event->targetHit || weapon == WP_GAUNTLET) {
        return;
    }
    oc->shots++;
    if (!OLY_IsHitscan(weapon, &range)) {
        return;  // a missile: its explosion decides
    }
    VectorCopy(cl->ps.origin, eye);
    eye[2] += cl->ps.viewheight;
    AngleVectors(cl->ps.viewangles, forward, NULL, NULL);
    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        olyTarget_t *t = &olyTargets[i];
        const olyTargetDef_t *td;
        vec3_t pos;
        float d, size;

        if (!t->ent || !t->up || (t->owner >= 0 && t->owner != owner)) {
            continue;
        }
        td = OLY_TargetDef(t);
        OLY_TargetPosAt(t, level.time, pos);
        size = td->size;
        if (weapon == WP_SHOTGUN) {
            size += Distance(eye, pos) * OLY_SG_SPREAD;
        }
        if (!OLY_ShotHits(eye, forward, range, pos, td->shape, size, &d) || (best && d >= bestDist)) {
            continue;
        }
        VectorMA(eye, d, forward, point);
        if (OLY_ShotBlocked(ent, eye, point)) {
            continue;
        }
        best = t;
        bestDist = d;
    }
    if (!best) {
        if (oly.event->targetMiss) {
            oly.event->targetMiss(ent, oc, weapon);
        }
        return;
    }
    oc->hits++;
    hit.weapon = weapon;
    hit.dist = bestDist;
    VectorMA(eye, bestDist, forward, hit.point);
    OLY_HitFeedback(ent, hit.point);
    oly.event->targetHit(ent, oc, best->ent, &hit);
}

// A rocket or grenade of a player went off at origin: every target of the
// player's within its splash radius is hit, with the distance from the
// explosion to the target's surface (rockets at a moving target score it).
void OLY_TargetsExplosion(gentity_t *missile, const vec3_t origin) {
    int owner = missile->r.ownerNum, i, n = 0;
    gentity_t *ent;
    olyClient_t *oc;
    float radius = missile->splashRadius > 0 ? missile->splashRadius : 120;

    if (!oly.event || !oly.event->targetHit || owner < 0 || owner >= level.maxclients) {
        return;
    }
    ent = &g_entities[owner];
    if (!OLY_IsPlaying(ent)) {
        return;
    }
    oc = &olyClients[owner];
    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        olyTarget_t *t = &olyTargets[i];
        const olyTargetDef_t *td;
        vec3_t pos;
        olyHit_t hit;
        float d;

        if (!t->ent || !t->up || (t->owner >= 0 && t->owner != owner)) {
            continue;
        }
        td = OLY_TargetDef(t);
        OLY_TargetPosAt(t, level.time, pos);
        d = OLY_SplashDist(origin, pos, td->shape, td->size);
        if (d > radius) {
            continue;
        }
        n++;
        hit.weapon = missile->s.weapon;
        hit.dist = d;
        VectorCopy(origin, hit.point);
        oly.event->targetHit(ent, oc, t->ent, &hit);
    }
    if (n) {
        oc->hits++;
        ent->client->ps.persistant[PERS_HITS]++;  // the hit beep; the rocket's own blast is the burst
    } else if (oly.event->targetMiss) {
        oly.event->targetMiss(ent, oc, missile->s.weapon);
    }
}

void OLY_MissileExploded(gentity_t *missile, const vec3_t origin) {
    if (OLY_Enabled() && missile && OLY_Live()) {
        OLY_TargetsExplosion(missile, origin);
    }
}

// O-34, the proximity fuse: a player's rocket or grenade moving from `from`
// to `to` this frame goes off on the first of the player's targets it
// passes within the target's size of (OLY_FuseHit, the target's own motion
// in the frame included). qtrue with *at, where it goes off: on the
// target's surface where the target is now, so the splash test that follows
// (OLY_TargetsExplosion) finds it there.
qboolean OLY_MissileFuse(gentity_t *missile, const vec3_t from, const vec3_t to, vec3_t at) {
    int owner = missile->r.ownerNum, i, prevTime = level.time - (level.frametime > 0 ? level.frametime : 50);
    float best = 2, len;
    vec3_t bestFrom, bestTo;

    if (!OLY_Enabled() || !OLY_Live() || !oly.event || !oly.event->targetHit || missile->s.eType != ET_MISSILE ||
        (missile->s.weapon != WP_ROCKET_LAUNCHER && missile->s.weapon != WP_GRENADE_LAUNCHER) || owner < 0 ||
        owner >= level.maxclients || !OLY_IsPlaying(&g_entities[owner])) {
        return qfalse;
    }
    for (i = 0; i < OLY_MAX_TARGETS; i++) {
        olyTarget_t *t = &olyTargets[i];
        const olyTargetDef_t *td;
        vec3_t c0, c1;
        float frac;

        if (!t->ent || !t->up || (t->owner >= 0 && t->owner != owner)) {
            continue;
        }
        td = OLY_TargetDef(t);
        OLY_TargetPosAt(t, prevTime > t->popTime ? prevTime : t->popTime, c0);
        OLY_TargetPosAt(t, level.time, c1);
        if (OLY_FuseHit(from, to, c0, c1, td->shape, td->size, &frac) && frac < best) {
            best = frac;
            VectorSubtract(from, c0, bestFrom);  // the missile seen from the target
            VectorSubtract(to, c1, bestTo);
            VectorCopy(c1, at);
        }
    }
    if (best > 1) {
        return qfalse;
    }
    for (i = 0; i < 3; i++) {
        bestFrom[i] += (bestTo[i] - bestFrom[i]) * best;
    }
    // a unit inside the surface: G_ExplodeMissile snaps the point to whole units
    len = VectorNormalize(bestFrom);
    VectorMA(at, len > 1 ? len - 1 : 0, bestFrom, at);
    return qtrue;
}

/*
==============================================================================
View (O-39): the solo view of an event's round
==============================================================================

An event with .view (OLY_VIEW_SOLO_*) hides every player from every other
for the length of its round: each player sees only themselves, their shots
and their targets; a spectator following a player sees what that player
sees; a free spectator (following nobody) sees everyone. The server sends an
entity flagged SVF_CLIENTMASK to the viewers whose view (playerState
clientNum: themselves, or the player they follow) is in its mask, so a
follower needs nothing of their own; the mask has the owner's bit and the
free spectators' bits (OLY_SoloMask), refreshed every frame. Over 32 slots
the mask would stop the server (as for the targets, O-34): an entity goes
to its owner alone (SVF_SINGLECLIENT) and a player's own events to nobody.

What is hidden:
- players (OLY_VIEW_SOLO_PLAYERS): the player entities of everyone playing,
  the events the game sends the others for a player (SendPendingPredictableEvents:
  steps, jumps, fire and pain sounds; the owner and the followers play them
  from the playerState) and the spawn flash (ClientSpawn);
- shots (OLY_VIEW_SOLO_SHOTS): every temp entity and missile made while a
  player fires (FireWeapon: rail trails, bullet and LG impacts, the LG bolt,
  shotgun blasts, rockets, plasma, grenades) or while a player's missile
  runs (G_RunMissile: its bounces and explosions ride on it). Entities their
  maker already addressed (a target's hit burst, damage plums) are left as
  they are.
Players already pass through each other in the Olympics (pmove_noPlayerClip
1, OLY_Init), so hidden players never block each other.
*/

enum {
    OLY_VK_NONE,
    OLY_VK_SHOT,   // the owner's view and the free spectators: a player entity, a shot
    OLY_VK_EVENT   // a player's own event sent to the others: the free spectators only
};

typedef struct {
    byte kind;     // OLY_VK_*; 0: not ours
    byte owner;    // the client whose it is
} olyViewEnt_t;

#define OLY_VIEW_MAX_PENDING 64

static int olyView;                          // the OLY_VIEW_* flags of the round now (OLY_ViewSet)
static unsigned int olyFreeViewers;          // a bit per free spectator, this frame
static olyViewEnt_t olyViewEnts[MAX_GENTITIES];
static int olyShotOwner = -1;                // OLY_ShotBegin..OLY_ShotEnd: whose shot is running
static int olyPending[OLY_VIEW_MAX_PENDING]; // entities made during that shot
static int olyNumPending;

// Hides e from everyone but owner's view (and the free spectators).
static void OLY_ViewHide(gentity_t *e, int kind, int owner) {
    olyViewEnt_t *v = &olyViewEnts[e->s.number];

    if (!v->kind) {
        // only what nobody addressed yet; a player's event: the one the game made for the others
        if (kind == OLY_VK_EVENT) {
            if (!(e->r.svFlags & SVF_NOTSINGLECLIENT) || e->r.singleClient != owner) {
                return;
            }
        } else if (e->r.svFlags & (SVF_SINGLECLIENT | SVF_NOTSINGLECLIENT | SVF_CLIENTMASK | SVF_BROADCAST)) {
            return;
        }
    }
    v->kind = (byte)kind;
    v->owner = (byte)owner;
    e->r.svFlags &= ~(SVF_CLIENTMASK | SVF_SINGLECLIENT | SVF_NOTSINGLECLIENT);
    if (OLY_TargetVis(owner, level.maxclients) == OLY_TVIS_MASK) {
        e->r.svFlags |= SVF_CLIENTMASK;
        e->r.singleClient = (int)OLY_SoloMask(owner, olyFreeViewers, kind == OLY_VK_EVENT);
    } else if (kind == OLY_VK_EVENT) {
        e->r.svFlags |= SVF_NOCLIENT;
    } else {
        e->r.svFlags |= SVF_SINGLECLIENT;
        e->r.singleClient = owner;
    }
}

// Puts e back as it was before OLY_ViewHide.
static void OLY_ViewShow(gentity_t *e) {
    olyViewEnt_t *v = &olyViewEnts[e->s.number];

    if (!v->kind) {
        return;
    }
    e->r.svFlags &= ~(SVF_CLIENTMASK | SVF_SINGLECLIENT);
    if (v->kind == OLY_VK_EVENT) {
        e->r.svFlags &= ~SVF_NOCLIENT;
        e->r.svFlags |= SVF_NOTSINGLECLIENT;
        e->r.singleClient = v->owner;
    } else {
        e->r.singleClient = 0;
    }
    v->kind = OLY_VK_NONE;
}

// Who is a free spectator this frame: connected, watching (a spectator, or a
// player waiting out a round) and following nobody.
static unsigned int OLY_ViewFreeViewers(void) {
    unsigned int mask = 0;
    int i;

    for (i = 0; i < level.maxclients && i < OLY_TVIS_MASK_CLIENTS; i++) {
        gclient_t *cl = g_entities[i].client;

        if (!g_entities[i].inuse || !cl || cl->pers.connected != CON_CONNECTED) {
            continue;
        }
        if ((cl->sess.sessionTeam == TEAM_SPECTATOR || cl->ps.pm_type == PM_SPECTATOR) &&
            cl->sess.spectatorState != SPECTATOR_FOLLOW) {
            mask |= 1u << i;
        }
    }
    return mask;
}

// The round's view flags (OLY_VIEW_*; 0: everyone sees everyone). Turning
// it off shows everything again at once.
void OLY_ViewSet(int view) {
    int i;

    if (view == olyView) {
        return;
    }
    olyView = view;
    if (view) {
        OLY_ViewFrame();
        return;
    }
    for (i = 0; i < MAX_GENTITIES; i++) {
        if (olyViewEnts[i].kind) {
            if (g_entities[i].inuse) {
                OLY_ViewShow(&g_entities[i]);
            }
            olyViewEnts[i].kind = OLY_VK_NONE;
        }
    }
    olyShotOwner = -1;
    olyNumPending = 0;
}

// Map start: nothing is ours.
void OLY_ViewReset(void) {
    Com_Memset(olyViewEnts, 0, sizeof(olyViewEnts));
    olyView = 0;
    olyFreeViewers = 0;
    olyShotOwner = -1;
    olyNumPending = 0;
}

int OLY_View(void) {
    return olyView;
}

// Every frame: the player entities of everyone playing are hidden from the
// others, and the masks follow who is a free spectator now.
void OLY_ViewFrame(void) {
    int i;

    if (!olyView) {
        return;
    }
    olyFreeViewers = OLY_ViewFreeViewers();
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];
        qboolean hide = (olyView & OLY_VIEW_SOLO_PLAYERS) && OLY_IsPlaying(ent) &&
                        ent->client->ps.pm_type != PM_SPECTATOR;

        if (hide) {
            OLY_ViewHide(ent, OLY_VK_SHOT, i);
        } else if (olyViewEnts[i].kind) {
            OLY_ViewShow(ent);
        }
    }
    for (i = MAX_CLIENTS; i < level.num_entities; i++) {
        olyViewEnt_t *v = &olyViewEnts[i];

        if (!v->kind) {
            continue;
        }
        if (!g_entities[i].inuse) {
            v->kind = OLY_VK_NONE;
        } else {
            OLY_ViewHide(&g_entities[i], v->kind, v->owner);
        }
    }
}

// How many players are hidden from the others now (oly_status).
int OLY_ViewHidden(void) {
    int i, n = 0;

    for (i = 0; i < level.maxclients; i++) {
        n += olyViewEnts[i].kind != OLY_VK_NONE;
    }
    return n;
}

// A player leaves: their entity is shown again before the slot is reused.
void OLY_ViewClientGone(gentity_t *ent) {
    OLY_ViewShow(ent);
}

// G_InitGentity: a new entity is nobody's; one made during a player's shot
// is the shooter's (OLY_ShotEnd).
void OLY_EntitySpawned(gentity_t *e) {
    int n = e->s.number;

    if (n < 0 || n >= MAX_GENTITIES) {
        return;
    }
    if (olyViewEnts[n].kind) {
        if (n < MAX_CLIENTS) {
            OLY_ViewShow(e);  // a client slot keeps its svFlags: put them back
        }
        olyViewEnts[n].kind = OLY_VK_NONE;  // others were cleared by G_FreeEntity
    }
    if (olyShotOwner >= 0 && olyNumPending < OLY_VIEW_MAX_PENDING) {
        olyPending[olyNumPending++] = n;
    }
}

// FireWeapon and G_RunMissile: what is made between these two is clientNum's shot.
void OLY_ShotBegin(int clientNum) {
    olyNumPending = 0;
    olyShotOwner = ((olyView & OLY_VIEW_SOLO_SHOTS) && clientNum >= 0 && clientNum < MAX_CLIENTS) ? clientNum : -1;
}

void OLY_ShotEnd(void) {
    int i, owner = olyShotOwner;

    olyShotOwner = -1;
    if (owner < 0) {
        return;
    }
    for (i = 0; i < olyNumPending; i++) {
        gentity_t *e = &g_entities[olyPending[i]];

        // temp entities and missiles; a target popping up is the event's (O-34)
        if (e->inuse && (e->s.eType == ET_MISSILE || e->s.eType >= ET_EVENTS)) {
            OLY_ViewHide(e, OLY_VK_SHOT, owner);
        }
    }
    olyNumPending = 0;
}

// An event of clientNum's: event qtrue for the copy the game sends the
// others (SendPendingPredictableEvents), qfalse for one everyone gets (the
// spawn flash).
void OLY_PlayerEvent(gentity_t *e, int clientNum, qboolean event) {
    if (!(olyView & OLY_VIEW_SOLO_PLAYERS) || !e || clientNum < 0 || clientNum >= MAX_CLIENTS) {
        return;
    }
    OLY_ViewHide(e, event ? OLY_VK_EVENT : OLY_VK_SHOT, clientNum);
}
