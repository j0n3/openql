// Olympics, aim events on targets (O-32): flick rail, run and rail, skeet,
// lightning tracking, rockets at a moving target, long rail and the flying
// target. g_oly_generic.c spawns the targets from the station file and
// tests the shots; the events here decide what a hit, a miss or a target
// let go means. The numbers are in docs/olympics/BACKLOG.md (O-32) and
// the pure rules (penalties, points, shares) in g_olympics_marks.h.
//
// Every event but run and rail is shot from a spot (the station's start):
// stand still on it to start, and leaving it ends the try with no mark.
// The clock or the count starts with the first target, so standing longer
// gains nothing.

#include "g_olympics_local.h"

#define AIM_LEAD        1000   // ms from arming to the first target
#define AIM_SKEET_LEAD  2000   // skeet: ms from arming to the first disc's own delay
#define AIM_FLICK_COUNT 10     // flick rail: targets per try
#define AIM_FLICK_GAP   300    // flick rail: ms from a hit to the next target
#define AIM_FLICK_APART 40.0f  // flick rail: degrees at least between one target and the next
#define AIM_RAIL_GAP    500    // long rail: ms from a hit to the next target
#define AIM_ROCKETS     10     // rockets at a moving target: rockets per try
#define AIM_ROCKET_WAIT 4000   // ... ms after the last one is fired before the try ends anyway
#define AIM_MAX_TRY     90000  // any try: ms before it is called off (a target system gone wrong)

// What an aim try keeps besides olyClient_t (cleared when a try starts).
typedef struct {
    int used;          // flick rail: targets of the station already drawn (bits)
    int prev;          // flick rail: the last one drawn (-1: none); long rail: the one up
    int done;          // targets dealt with: hit, let go, or rockets gone off
    int misses;        // shots that hit nothing
    int letGo;         // targets that hid again unhit
    int firstPop;      // level.time the first target shows
    int upSince;       // long rail: level.time the target up now shows
    int fired;         // rockets fired in this try
    int lastFire;      // level.time of the last one
    float best;        // long rail: the farthest hit, in units down the range
    int botTarget;     // bot pilot: the target entity aimed at (-1: none)
    int botSince;      // ... since when
} aimClient_t;

static aimClient_t aimClients[MAX_CLIENTS];

static aimClient_t *AIM_Client(const gentity_t *ent) {
    return &aimClients[ent - g_entities];
}

/*
==============================================================================
Shared parts
==============================================================================
*/

// A mark, said to everyone like a long jump's (O-14: a log line, and chat).
static void AIM_Mark(gentity_t *ent, olyClient_t *oc, int score, const char *extra) {
    char what[128];

    Com_sprintf(what, sizeof(what), "^3%s^7%s", OLY_FormatScore(oly.event->name, score), extra ? extra : "");
    OLY_AnnounceJump(ent, what, score, NULL);
    OLY_TargetsClear(ent - g_entities);
    OLY_Result(ent, oc, score);
}

// A try that ends with no mark.
static void AIM_Foul(gentity_t *ent, olyClient_t *oc, const char *reason) {
    if (oc->state >= ATT_RUNNING) {
        OLY_AnnounceJump(ent, va("^1foul^7 (%s)", reason), OLY_NO_SCORE, reason);
    }
    OLY_TargetsClear(ent - g_entities);
    OLY_Foul(ent, oc, reason);
}

// A try begins: the player's targets are cleared and the counts with them.
static void AIM_Begin(gentity_t *ent, olyClient_t *oc, int firstPop) {
    aimClient_t *ac = AIM_Client(ent);
    int botTarget = ac->botTarget, botSince = ac->botSince;

    OLY_TargetsClear(ent - g_entities);
    Com_Memset(ac, 0, sizeof(*ac));
    ac->prev = -1;
    ac->firstPop = ac->upSince = firstPop;
    ac->botTarget = botTarget;
    ac->botSince = botSince;
    oc->state = ATT_RUNNING;
    oc->startTime = level.time;
    oc->shots = oc->hits = oc->counter = oc->penalty = 0;
    oc->measure = 0;
}

// Whether a shot or a target belongs to a try under way.
static qboolean AIM_Running(const olyClient_t *oc) {
    return OLY_Live() && oly.hasStation && oc->state == ATT_RUNNING;
}

// The events shot from a spot: arm standing still on it, foul when leaving
// it. start() spawns the try's first targets; it runs when the try starts.
static void AIM_SpotFrame(gentity_t *ent, olyClient_t *oc, void (*start)(gentity_t *ent, olyClient_t *oc)) {
    int clientNum = ent - g_entities;

    if (!oly.hasStation) {
        return;
    }
    switch (oc->state) {
    case ATT_RUNNING:
        if (!OLY_AtStart(ent)) {
            AIM_Foul(ent, oc, "left the shooting spot");
        } else if (level.time - oc->startTime > AIM_MAX_TRY) {
            AIM_Foul(ent, oc, "took too long");
        }
        break;
    default:
        oc->state = ATT_IDLE;
        if (OLY_TargetsLeft(clientNum)) {
            OLY_TargetsClear(clientNum);  // a try that ended some other way (a respawn, a push)
        }
        if (OLY_ReadyToArm(ent, oc)) {
            start(ent, oc);
            OLY_CenterPrint(clientNum, va("%s\n^3Get ready...", oly.event->title));
        }
        break;
    }
}

// Down the range: how far p is from the station's start along its yaw.
static float AIM_RangeDist(const vec3_t p) {
    return OLY_AimRangeDist(oly.station.start.origin, oly.station.start.yaw, p);
}

/*
==============================================================================
Flick rail: 10 targets one by one around the spot; time plus penalties
==============================================================================
*/

static void AIM_FlickNext(gentity_t *ent, aimClient_t *ac, int delay) {
    float yaws[OLYS_MAX_TARGETS];
    int i, n = oly.station.numTargets;
    unsigned rnd;

    for (i = 0; i < n; i++) {
        yaws[i] = OLY_AimYawTo(oly.station.start.origin, oly.station.targets[i].origin);
    }
    // O-49: the round's draw, the same for everyone in it (the next round, another)
    rnd = OLY_SeedFor(oly.targetSeed, 0xf11c0u + (unsigned)ac->done);
    i = OLY_AimFlickNext(yaws, n, ac->used, ac->prev, AIM_FLICK_APART,
                         oly.targetSeed ? OLY_RandFloat(&rnd) : random());
    if (i < 0) {
        return;
    }
    ac->used |= 1 << i;
    ac->prev = i;
    OLY_TargetSpawn(ent - g_entities, i, delay);
}

static void AIM_FlickStart(gentity_t *ent, olyClient_t *oc) {
    AIM_Begin(ent, oc, level.time + AIM_LEAD);
    AIM_FlickNext(ent, AIM_Client(ent), AIM_LEAD);
}

static void AIM_Flick(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    AIM_SpotFrame(ent, oc, AIM_FlickStart);
}

// A target hit or let go: the next one, or the time.
static void AIM_FlickDone(gentity_t *ent, olyClient_t *oc) {
    aimClient_t *ac = AIM_Client(ent);
    int count = AIM_FLICK_COUNT < oly.station.numTargets ? AIM_FLICK_COUNT : oly.station.numTargets;

    ac->done++;
    if (ac->done < count) {
        AIM_FlickNext(ent, ac, AIM_FLICK_GAP);
        return;
    }
    oc->penalty = OLY_AimFlickPenalty(ac->misses, ac->letGo);
    AIM_Mark(ent, oc, OLY_TimedMark(oc, level.time - ac->firstPop),
             ac->misses || ac->letGo ? va("  (%d missed shots, %d let go)", ac->misses, ac->letGo) : NULL);
}

static void AIM_FlickHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
    if (!AIM_Running(oc)) {
        return;
    }
    OLY_TargetHide(target);
    AIM_FlickDone(ent, oc);
}

static void AIM_FlickTimeout(gentity_t *ent, olyClient_t *oc, gentity_t *target) {
    if (!AIM_Running(oc)) {
        return;
    }
    AIM_Client(ent)->letGo++;
    OLY_CenterPrint(ent - g_entities, va("^1Let go:^7 +%d s", OLY_AIM_FLICK_LETGO / 1000));
    AIM_FlickDone(ent, oc);
}

static void AIM_FlickMiss(gentity_t *ent, olyClient_t *oc, int weapon) {
    aimClient_t *ac = AIM_Client(ent);

    if (AIM_Running(oc) && level.time >= ac->firstPop) {
        ac->misses++;
    }
}

/*
==============================================================================
Run and rail: the start box, the targets on the way, the finish
==============================================================================
*/

// The time trial's course (OLY_CourseFrame: the start box, the clock at the
// line, the finish) with the targets: they show when the clock starts, and
// on the frame the runner crosses the finish every one still up adds its
// penalty to oc->penalty, which OLY_CourseFrame adds to the time.
static void AIM_RunRail(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    int clientNum = ent - g_entities, cmdTime = ent->client->ps.commandTime, score = OLY_NO_SCORE, left = 0;
    olyAttempt_t before = oc->state;
    const float *origin = ent->client->ps.origin;
    float frac;

    if (!oly.hasStation) {
        return;
    }
    if (before == ATT_RUNNING && OLY_LineDist(&oly.station.start, origin) >= 0 &&
        OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, origin, &frac) == CROSS_HIT) {
        left = OLY_TargetsLeft(clientNum);
        oc->penalty += OLY_AimRunRailPenalty(left);
        score = OLY_TimedMark(oc, oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac) - oc->startTime);
    }
    OLY_CourseFrame(ent, oc);
    if (before == ATT_ARMED && oc->state == ATT_RUNNING) {
        AIM_Client(ent)->done = 0;
        OLY_TargetsClear(clientNum);
        OLY_TargetsSpawnAll(clientNum, 0);
    } else if (oc->state != ATT_RUNNING && OLY_TargetsLeft(clientNum)) {
        OLY_TargetsClear(clientNum);
    }
    if (score != OLY_NO_SCORE && oc->state != ATT_RUNNING) {
        char what[128];

        Com_sprintf(what, sizeof(what), "^3%s^7", OLY_FormatScore(oly.event->name, score));
        if (left) {
            Q_strcat(what, sizeof(what), va("  (%d target%s left, +%d s)", left, left == 1 ? "" : "s",
                                            OLY_AimRunRailPenalty(left) / 1000));
        }
        OLY_AnnounceJump(ent, what, score, NULL);
    }
}

static void AIM_RunRailHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
    aimClient_t *ac = AIM_Client(ent);
    int total = oly.station.numTargets;

    if (!AIM_Running(oc)) {
        return;
    }
    OLY_TargetHide(target);
    ac->done++;
    OLY_CenterPrint(ent - g_entities, va("^2Hit^7 %d of %d", ac->done, total));
}

/*
==============================================================================
Skeet: 20 discs from two houses; hits count
==============================================================================
*/

static void AIM_SkeetStart(gentity_t *ent, olyClient_t *oc) {
    AIM_Begin(ent, oc, level.time + AIM_SKEET_LEAD);
    OLY_TargetsSpawnAll(ent - g_entities, AIM_SKEET_LEAD);
}

static void AIM_Skeet(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    AIM_SpotFrame(ent, oc, AIM_SkeetStart);
}

static void AIM_SkeetDone(gentity_t *ent, olyClient_t *oc) {
    aimClient_t *ac = AIM_Client(ent);

    ac->done++;
    if (ac->done >= oly.station.numTargets) {
        AIM_Mark(ent, oc, oc->counter * 1000, va("  of %d", oly.station.numTargets));
    }
}

static void AIM_SkeetHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
    if (!AIM_Running(oc)) {
        return;
    }
    OLY_TargetHide(target);
    oc->counter++;
    OLY_CenterPrint(ent - g_entities, va("^2Hit!^7 %d", oc->counter));
    AIM_SkeetDone(ent, oc);
}

static void AIM_SkeetTimeout(gentity_t *ent, olyClient_t *oc, gentity_t *target) {
    if (AIM_Running(oc)) {
        AIM_SkeetDone(ent, oc);
    }
}

/*
==============================================================================
Lightning tracking: 10 s on a moving target; the share of it on target
==============================================================================
*/

static void AIM_TrackStart(gentity_t *ent, olyClient_t *oc) {
    AIM_Begin(ent, oc, level.time + AIM_LEAD);
    OLY_TargetSpawn(ent - g_entities, 0, AIM_LEAD);
}

static void AIM_Track(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    AIM_SpotFrame(ent, oc, AIM_TrackStart);
}

// The beam only counts while the target is up: generic counts oc->hits.
static void AIM_TrackHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
}

static void AIM_TrackTimeout(gentity_t *ent, olyClient_t *oc, gentity_t *target) {
    int up = oly.station.numTargets ? oly.station.targets[0].up : 0;

    if (!AIM_Running(oc) || up <= 0) {
        return;
    }
    AIM_Mark(ent, oc, OLY_AimTrackShare(oc->hits, up, bg_weaponReloadTime[WP_LIGHTNING]),
             va("  (%d of %d cells)", oc->hits, up / bg_weaponReloadTime[WP_LIGHTNING]));
}

/*
==============================================================================
Rockets at a moving target: 10 rockets, points by how close each goes off
==============================================================================
*/

static void AIM_RocketsStart(gentity_t *ent, olyClient_t *oc) {
    AIM_Begin(ent, oc, level.time + AIM_LEAD);
    OLY_TargetSpawn(ent - g_entities, 0, AIM_LEAD);
}

static void AIM_RocketsEnd(gentity_t *ent, olyClient_t *oc) {
    AIM_Mark(ent, oc, (int)oc->measure, va("  (%d rockets)", AIM_Client(ent)->fired));
}

static void AIM_Rockets(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    aimClient_t *ac = AIM_Client(ent);

    if (oc->state == ATT_RUNNING && oly.hasStation && OLY_AtStart(ent) &&
        (ac->done >= AIM_ROCKETS || (ac->fired >= AIM_ROCKETS && level.time - ac->lastFire > AIM_ROCKET_WAIT))) {
        AIM_RocketsEnd(ent, oc);
        return;
    }
    AIM_SpotFrame(ent, oc, AIM_RocketsStart);
}

static void AIM_RocketsFired(gentity_t *ent, olyClient_t *oc) {
    aimClient_t *ac = AIM_Client(ent);

    if (AIM_Running(oc) && ent->s.weapon == WP_ROCKET_LAUNCHER) {
        ac->fired++;
        ac->lastFire = level.time;
    }
}

// One rocket went off: count it only if it was fired in this try.
static qboolean AIM_RocketCounts(gentity_t *ent, olyClient_t *oc) {
    aimClient_t *ac = AIM_Client(ent);

    if (!AIM_Running(oc) || ac->done >= ac->fired) {
        return qfalse;
    }
    ac->done++;
    return qtrue;
}

static void AIM_RocketsHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
    int points;

    if (!AIM_RocketCounts(ent, oc)) {
        return;
    }
    points = OLY_AimRocketPoints(hit->dist);
    oc->measure += points;
    OLY_CenterPrint(ent - g_entities, va("^2+%d.%d^7  (%d of %d)", points / 1000, points % 1000 / 100,
                                         AIM_Client(ent)->done, AIM_ROCKETS));
}

static void AIM_RocketsMiss(gentity_t *ent, olyClient_t *oc, int weapon) {
    if (AIM_RocketCounts(ent, oc)) {
        OLY_CenterPrint(ent - g_entities, va("^1Wide^7  (%d of %d)", AIM_Client(ent)->done, AIM_ROCKETS));
    }
}

/*
==============================================================================
Long rail: each target further; the first miss ends it; the farthest hit
==============================================================================
*/

static void AIM_LongStart(gentity_t *ent, olyClient_t *oc) {
    aimClient_t *ac;

    AIM_Begin(ent, oc, level.time + AIM_LEAD);
    ac = AIM_Client(ent);
    ac->prev = 0;
    OLY_TargetSpawn(ent - g_entities, 0, AIM_LEAD);
}

static void AIM_Long(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    AIM_SpotFrame(ent, oc, AIM_LongStart);
}

// A miss or a target let go: the try ends with the farthest hit.
static void AIM_LongOut(gentity_t *ent, olyClient_t *oc, const char *why) {
    aimClient_t *ac = AIM_Client(ent);

    if (ac->best <= 0) {
        AIM_Foul(ent, oc, va("%s the first target", why));
        return;
    }
    AIM_Mark(ent, oc, OLY_UnitsToScore(ac->best), va("  (%s target %d)", why, ac->prev + 1));
}

static void AIM_LongHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
    aimClient_t *ac = AIM_Client(ent);
    int index = OLY_TargetIndex(target);

    if (!AIM_Running(oc) || index < 0) {
        return;
    }
    OLY_TargetHide(target);
    ac->best = AIM_RangeDist(oly.station.targets[index].origin);
    ac->prev = index + 1;
    if (ac->prev >= oly.station.numTargets) {
        AIM_Mark(ent, oc, OLY_UnitsToScore(ac->best), "  (every target)");
        return;
    }
    OLY_CenterPrint(ent - g_entities,
                    va("^2Hit^7 %s\nNext: %s", OLY_FormatScore(oly.event->name, OLY_UnitsToScore(ac->best)),
                       OLY_FormatScore(oly.event->name,
                                       OLY_UnitsToScore(AIM_RangeDist(oly.station.targets[ac->prev].origin)))));
    ac->upSince = level.time + AIM_RAIL_GAP + oly.station.targets[ac->prev].delay;
    OLY_TargetSpawn(ent - g_entities, ac->prev, AIM_RAIL_GAP);
}

static void AIM_LongMiss(gentity_t *ent, olyClient_t *oc, int weapon) {
    if (AIM_Running(oc) && level.time >= AIM_Client(ent)->upSince) {
        AIM_LongOut(ent, oc, "missed");
    }
}

static void AIM_LongTimeout(gentity_t *ent, olyClient_t *oc, gentity_t *target) {
    if (AIM_Running(oc)) {
        AIM_LongOut(ent, oc, "let go");
    }
}

/*
==============================================================================
Flying target: 30 s; every rail hit, or rocket on it, counts
==============================================================================
*/

static void AIM_FlyStart(gentity_t *ent, olyClient_t *oc) {
    AIM_Begin(ent, oc, level.time + AIM_LEAD);
    OLY_TargetSpawn(ent - g_entities, 0, AIM_LEAD);
}

static void AIM_Fly(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    AIM_SpotFrame(ent, oc, AIM_FlyStart);
}

// A rail hit, or a rocket gone off on it (the fuse puts the blast on its
// surface: a splash that only reaches it is a near miss).
#define AIM_FLY_DIRECT 2.0f

static void AIM_FlyHit(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit) {
    if (AIM_Running(oc) && (hit->weapon == WP_RAILGUN || hit->dist <= AIM_FLY_DIRECT)) {
        oc->counter++;
        OLY_CenterPrint(ent - g_entities, va("^2Hit!^7 %d", oc->counter));
    }
}

static void AIM_FlyTimeout(gentity_t *ent, olyClient_t *oc, gentity_t *target) {
    if (AIM_Running(oc)) {
        AIM_Mark(ent, oc, oc->counter * 1000, va("  (%d shots)", oc->shots));
    }
}

/*
==============================================================================
Bot pilots: a bot turns to the target and looks up or down at it (O-34:
oc->botPitch), and shoots once it has seen it long enough
==============================================================================
*/

#define AIM_BOT_REACT   350    // ms a bot looks at a new target before it shoots
#define AIM_BOT_ERROR   0.5f   // degrees of yaw error at skill 1 (drawn per target)
#define AIM_BOT_AIMED   0.25f  // degrees: close enough to the yaw it wants to shoot (a still target)

// The bot's own target that is up and needs the least turn (NULL: none).
static gentity_t *AIM_BotTarget(gentity_t *ent, vec3_t eye) {
    gentity_t *best = NULL;
    float bestTurn = 0;
    int i, clientNum = ent - g_entities;

    for (i = MAX_CLIENTS; i < level.num_entities; i++) {
        gentity_t *t = &g_entities[i];
        float turn;

        if (!t->inuse || (t->r.svFlags & SVF_NOCLIENT) || OLY_TargetOwner(t) != clientNum) {
            continue;
        }
        turn = fabs(AngleDelta(OLY_AimYawTo(eye, t->r.currentOrigin), ent->client->ps.viewangles[YAW]));
        if (!best || turn < bestTurn) {
            best = t;
            bestTurn = turn;
        }
    }
    return best;
}

// Walks a bot onto the middle of the spot; qtrue once it is there (or in a
// try: it stays where it is).
static qboolean AIM_BotToSpot(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *s = oly.station.start.origin;
    float d = OLY_Dist2D(o, s);

    if (oc->state == ATT_RUNNING || d <= OLY_START_RADIUS / 2) {
        return qtrue;
    }
    *yaw = OLY_AimYawTo(o, s);
    ucmd->forwardmove = d > 96 ? 127 : 48;
    return qfalse;
}

// On the spot: turn to the nearest target up and shoot it once aimed.
// track: hold the trigger on it (the lightning gun). missile: the speed of
// the missile it shoots (0: a hitscan weapon), to lead the target by its
// flight time.
static void AIM_BotSpot(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw, qboolean track,
                        float missile) {
    aimClient_t *ac = AIM_Client(ent);
    gentity_t *t;
    vec3_t eye, at, dir, angles;
    float want, flight = 0;
    int k, frame = level.frametime > 0 ? level.frametime : 50;

    if (!AIM_BotToSpot(ent, oc, ucmd, yaw)) {
        return;
    }
    *yaw = oly.station.start.yaw;
    if (oc->state != ATT_RUNNING) {
        return;  // standing still arms the next try
    }
    VectorCopy(ent->client->ps.origin, eye);
    eye[2] += ent->client->ps.viewheight;
    t = AIM_BotTarget(ent, eye);
    if (!t) {
        ac->botTarget = -1;
        return;
    }
    if (ac->botTarget != t->s.number) {
        ac->botTarget = t->s.number;
        ac->botSince = level.time;
        oc->botDrawn = qfalse;  // a new aim error for each target
    }
    // where the target will be when the command runs, a frame from now (and,
    // for a missile, when it gets there)
    for (k = 0; k < (missile > 0 ? 4 : 1); k++) {
        BG_EvaluateTrajectory(&t->s.pos, level.time + frame + (int)(flight * 1000), at);
        flight = missile > 0 ? Distance(eye, at) / missile : 0;
    }
    VectorSubtract(at, eye, dir);
    vectoangles(dir, angles);
    want = angles[YAW];
    if (!track) {
        want += OLY_BotErr(ent, oc, AIM_BOT_ERROR, qfalse);
    }
    *yaw = want;
    oc->botPitch = AngleNormalize180(angles[PITCH]);
    if (level.time - ac->botSince < AIM_BOT_REACT) {
        return;  // not seen long enough
    }
    if (track || t->s.pos.trType != TR_STATIONARY ||
        (fabs(AngleDelta(ent->client->ps.viewangles[YAW], want)) < AIM_BOT_AIMED &&
         fabs(AngleDelta(ent->client->ps.viewangles[PITCH], oc->botPitch)) < AIM_BOT_AIMED)) {
        ucmd->buttons |= BUTTON_ATTACK;
    }
}

static void AIM_BotShoot(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    AIM_BotSpot(ent, oc, ucmd, yaw, qfalse, 0);
}

static void AIM_BotTrack(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    AIM_BotSpot(ent, oc, ucmd, yaw, qtrue, 0);
}

// Flying target and (O-51) the moving target: rockets, led by their flight
// time (the smoke test's use of the proximity fuse).
static void AIM_BotRockets(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    ucmd->weapon = WP_ROCKET_LAUNCHER;
    AIM_BotSpot(ent, oc, ucmd, yaw, qfalse, g_velocity_rl.value > 0 ? g_velocity_rl.value : 1000);
}

// Run and rail (O-42): the bot runs down the middle of the lane, turned to
// one of its targets it can see and shoot (in reach, nothing solid in the
// way: the glass cases hide theirs until it is past them), the one furthest
// back first, since it is getting away. It aims from where it will
// be when the command runs and shoots once it has looked at the target long
// enough; the run goes on whichever way it looks (forward and side moves
// set from the angle between its view and the lane).
#define AIM_BOT_RUN_REACH 1536.0f  // units: farther targets wait (the aim error grows with the distance)
#define AIM_BOT_RUN_AHEAD 512.0f   // it steers to the lane's middle this far ahead

static gentity_t *AIM_BotRunTarget(gentity_t *ent, const vec3_t eye) {
    gentity_t *best = NULL;
    float bestDist = 0;
    int i, clientNum = ent - g_entities;

    for (i = MAX_CLIENTS; i < level.num_entities; i++) {
        gentity_t *t = &g_entities[i];
        trace_t tr;
        float d;

        if (!t->inuse || (t->r.svFlags & SVF_NOCLIENT) || OLY_TargetOwner(t) != clientNum ||
            Distance(eye, t->r.currentOrigin) > AIM_BOT_RUN_REACH) {
            continue;
        }
        trap_Trace(&tr, eye, NULL, NULL, t->r.currentOrigin, ent->s.number, MASK_SOLID);
        if (tr.fraction < 1.0f) {
            continue;  // behind glass, from here
        }
        d = AIM_RangeDist(t->r.currentOrigin);
        if (!best || d < bestDist) {
            best = t;
            bestDist = d;
        }
    }
    return best;
}

static void AIM_BotRun(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    aimClient_t *ac = AIM_Client(ent);
    const olyPoint_t *start = &oly.station.start;
    gentity_t *t;
    vec3_t eye, dir, angles, ahead;
    float lane = start->yaw, run, a, f, r, m, along, frame;

    *yaw = lane;
    if (oc->state != ATT_RUNNING) {
        ac->botTarget = -1;
        if (OLY_LineDist(start, ent->client->ps.origin) < 0) {
            if (oc->botRun || oc->state == ATT_ARMED) {
                oc->botRun = qtrue;
                ucmd->forwardmove = 127;
            }
            if (oc->botRun && oc->state == ATT_IDLE) {
                oc->botRun = qfalse;
            }
        } else {
            oc->botRun = qfalse;
            OLY_BotBackToStart(ent, oc);
        }
        return;
    }
    // the way to run: to the lane's middle a little ahead
    along = OLY_AimRangeDist(start->origin, lane, ent->client->ps.origin);
    ahead[0] = start->origin[0] + cos(DEG2RAD(lane)) * (along + AIM_BOT_RUN_AHEAD);
    ahead[1] = start->origin[1] + sin(DEG2RAD(lane)) * (along + AIM_BOT_RUN_AHEAD);
    ahead[2] = ent->client->ps.origin[2];
    run = OLY_AimYawTo(ent->client->ps.origin, ahead);

    // where its eye will be when the command runs
    frame = (level.frametime > 0 ? level.frametime : 50) / 1000.0f;
    VectorMA(ent->client->ps.origin, frame, ent->client->ps.velocity, eye);
    eye[2] += ent->client->ps.viewheight;
    t = AIM_BotRunTarget(ent, eye);
    if (!t) {
        ac->botTarget = -1;
        *yaw = run;
    } else {
        if (ac->botTarget != t->s.number) {
            ac->botTarget = t->s.number;
            ac->botSince = level.time;
            oc->botDrawn = qfalse;  // a new aim error for each target
        }
        VectorSubtract(t->r.currentOrigin, eye, dir);
        vectoangles(dir, angles);
        *yaw = angles[YAW] + OLY_BotErr(ent, oc, AIM_BOT_ERROR, qfalse);
        oc->botPitch = AngleNormalize180(angles[PITCH]);
        if (level.time - ac->botSince >= AIM_BOT_REACT) {
            ucmd->buttons |= BUTTON_ATTACK;  // the view turns at once: the shot goes where it looks now
        }
    }
    // full speed along run whichever way it looks: the larger move 127
    a = DEG2RAD(AngleDelta(run, *yaw));
    f = cos(a);
    r = -sin(a);
    m = fabs(f) > fabs(r) ? fabs(f) : fabs(r);
    ucmd->forwardmove = (signed char)(127 * f / m);
    ucmd->rightmove = (signed char)(127 * r / m);
}

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsAim[] = {
    {.name = "flickrail", .category = "aim", .title = "Flick rail",
     .brief = "Rail 10 targets that pop up one by one around you, fast.",
     .rules = "Stand still on the shooting spot. 10 targets pop up one at a time around you, 3 s each; the clock "
              "runs from the first to the last. A shot that hits nothing adds 0.5 s, a target let go 1 s. "
              "Leaving the spot is a foul.",
     .howto = "Flick onto the target and fire at once: the railgun reloads in 1.5 s.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_RAILGUN, .unit = "s",
     .frame = AIM_Flick, .startFlag = qtrue, .station = OLY_STATION_REQUIRED, .decimals = 2,
     .bot = AIM_BotShoot, .targetHit = AIM_FlickHit, .targetTimeout = AIM_FlickTimeout,
     .targetMiss = AIM_FlickMiss},
    {.name = "runrail", .category = "aim", .title = "Run and rail",
     .brief = "Run 200 m, rail the 18 targets; 6 are behind glass.",
     .rules = "Stand still in the start box; the clock runs from the line to the finish, 200 m on. Each of "
              "the 18 targets still up at the finish adds 3 s. Six sit in glass cases open at the back: glass "
              "stops rails, so pass them and shoot back. Back behind the start line calls the run off.",
     .howto = "Turn round past a glass case to hit it. A target left costs 3 s.",
     .version = 2, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_RAILGUN, .unit = "s",
     .frame = AIM_RunRail, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 180, .bot = AIM_BotRun, .targetHit = AIM_RunRailHit},
    {.name = "skeet", .category = "aim", .title = "Skeet",
     .brief = "Shoot the 20 discs thrown from the two houses.",
     .rules = "Stand still on the shooting spot: 20 discs fly, one every 2.5 s, from the left and the right "
              "house. Railgun or shotgun, as you like; every disc hit counts. Leaving the spot is a foul.",
     .howto = "Shoot ahead of the disc. The shotgun spreads; the rail reaches far.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_RAILGUN, .unit = "hits",
     .frame = AIM_Skeet, .startFlag = qtrue, .station = OLY_STATION_REQUIRED, .decimals = 0, .roundTime = 180,
     .loadout = {.weapons = 1 << WP_SHOTGUN}, .bot = AIM_BotShoot, .targetHit = AIM_SkeetHit,
     .targetTimeout = AIM_SkeetTimeout},
    {.name = "lgtrack", .category = "aim", .title = "Lightning tracking",
     .brief = "Keep the lightning on the moving target for 10 s.",
     .rules = "Stand still on the shooting spot. The target moves for 10 s; your mark is the share of that time "
              "your beam was on it, so not firing counts as off target. Leaving the spot is a foul.",
     .howto = "Hold fire the whole time and follow the target, don't chase it.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_LIGHTNING, .unit = "%",
     .frame = AIM_Track, .startFlag = qtrue, .station = OLY_STATION_REQUIRED, .decimals = 1,
     .bot = AIM_BotTrack, .targetHit = AIM_TrackHit, .targetTimeout = AIM_TrackTimeout},
    {.name = "rocketmove", .category = "aim", .title = "Moving target",
     .brief = "10 rockets at the rolling ball; closer blasts score more.",
     .rules = "Stand still on the shooting spot; you get 10 rockets. Each scores up to 10 points by how close to "
              "the ball it goes off: 10 on it, none 120 units away or more. A rocket that reaches the ball goes "
              "off on it. Leaving the spot is a foul.",
     .howto = "Lead the ball: rockets take a second. The floor next to it scores too.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "points",
     .frame = AIM_Rockets, .startFlag = qtrue, .station = OLY_STATION_REQUIRED, .decimals = 1,
     .fired = AIM_RocketsFired, .loadout = {.ammo = AIM_ROCKETS}, .bot = AIM_BotRockets,
     .targetHit = AIM_RocketsHit, .targetMiss = AIM_RocketsMiss},
    {.name = "raildist", .category = "aim", .title = "Long rail",
     .brief = "Rail targets further away each time; one miss ends it.",
     .rules = "Stand still on the shooting spot. Targets show one at a time, each 16 m further (24 m to 200 m) "
              "and a little bigger, 4 s each. One shot each: a miss or a target let go ends the try, and your "
              "farthest hit counts. Leaving the spot is a foul.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_RAILGUN, .unit = "m",
     .frame = AIM_Long, .startFlag = qtrue, .station = OLY_STATION_REQUIRED, .decimals = 0,
     .bot = AIM_BotShoot, .targetHit = AIM_LongHit, .targetTimeout = AIM_LongTimeout, .targetMiss = AIM_LongMiss},
    {.name = "flyingtarget", .category = "aim", .title = "Flying target",
     .brief = "Hit the flying target as many times as you can in 30 s.",
     .rules = "Stand still on the shooting spot. A target flies loops above the field for 30 s; every hit "
              "counts, railgun or rocket (a rocket that reaches it goes off on it; a near miss does not count). "
              "Leaving the spot is a foul.",
     .howto = "Rail it, or lead it with rockets: they reload faster.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_RAILGUN, .unit = "hits",
     .frame = AIM_Fly, .startFlag = qtrue, .station = OLY_STATION_REQUIRED, .decimals = 0,
     .loadout = {.weapons = 1 << WP_ROCKET_LAUNCHER}, .bot = AIM_BotRockets, .targetHit = AIM_FlyHit,
     .targetTimeout = AIM_FlyTimeout},
    OLY_EVENTS_END
};
