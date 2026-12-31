// Olympics, rocket, plasma and grenade events (O-31): rocket long jump,
// double rocket high jump, three plasma climbs, two grenade jumps, the rocket
// and plasma circuit and the rocket speed tunnel. Their venue is the climbing
// tower and rocket field in the Olympic park (misc/olympics/stadium/venues/
// tower.py). Self damage is on in all of them (the loadout), so health and
// armour are part of each event's budget; they are full again at every
// attempt. The pure rules are in g_olympics_marks.h (O-31 block).
//
// Bots (O-36): rjlong and rjtunnel have a pilot (O-34 lets a pilot look
// down), pcledges one since O-43, and every other event one since O-51.
// Under VQ3 the bot cannot climb rpcombo's wall (the launcher's refire holds
// the plasma gun back until the rocket jump is spent; see BACKLOG O-51).

#include "g_olympics_local.h"

#define OLY_WPN_LIFT_WAIT   1500    // a rocket that has not lifted the player by then never will
#define OLY_WPN_AIR_TIME    8000    // rocket jumps: longest flight, in ms
#define OLY_PC_WINDOW       5000    // plasma climb, height: the climb lasts this long
#define OLY_PC_WANDER       384.0f  // plasma climb, height: how far from the flag before the climb starts
#define OLY_CLIMB_TIME      120000  // timed climbs: time limit
#define OLY_COURSE_TIME     60000   // rocket and plasma circuit, rocket tunnel: time limit
#define OLY_MOVE_OFF        16.0f   // timed climbs: the clock starts after moving this far from where it armed
// Rocket and plasma circuit: the striped strip, in units past the start line
// (tower.py RP_STRIP): 23 m of run-up, then 16 m that only a rocket jump crosses.
#define OLY_RP_STRIP_FROM   736.0f
#define OLY_RP_STRIP_TO     1248.0f

/*
==============================================================================
Shared parts
==============================================================================
*/

static int OLY_WpnTime(gentity_t *ent) {
    return ent->client->ps.commandTime;
}

// A push from one of the player's own missiles of these weapons (bit mask).
static qboolean OLY_WpnOwnPush(gentity_t *targ, gentity_t *inflictor, gentity_t *attacker, int weapons) {
    return attacker == targ && inflictor && inflictor != targ && inflictor->s.weapon > WP_NONE &&
           inflictor->s.weapon < WP_NUM_WEAPONS && (weapons & (1 << inflictor->s.weapon));
}

// The attempt's own rocket: fired after it started. Not by its trTime: an
// exploding missile's G_SetOrigin clears that before the splash (O-36).
static qboolean OLY_WpnAttemptRocket(olyClient_t *oc, gentity_t *targ, gentity_t *inflictor, gentity_t *attacker) {
    return oc->state == ATT_RUNNING && OLY_WpnOwnPush(targ, inflictor, attacker, 1 << WP_ROCKET_LAUNCHER) &&
           inflictor->spawnTime >= oc->startTime;
}

// A jump measured from the line: a foul everyone hears about, with the distance when it went past the line.
static void OLY_WpnJumpFoul(gentity_t *ent, olyClient_t *oc, const char *reason, float dist, qboolean landed) {
    int clientNum = ent - g_entities;

    if (dist > 0) {
        const char *shown = OLY_FormatScore(oly.event->name, OLY_UnitsToScore(dist));

        OLY_CenterPrint(clientNum, va("^1No mark:^7 %s\n(%s)", reason, shown));
        OLY_AnnounceJump(ent, va("^1foul^7 (%s, %s)", reason, shown), OLY_UnitsToScore(dist), reason);
    } else {
        OLY_CenterPrint(clientNum, va("^1No mark:^7 %s", reason));
        OLY_AnnounceJump(ent, va("^1foul^7 (%s)", reason), OLY_NO_SCORE, reason);
    }
    if (landed) {
        OLY_LandMark(oc, ent->client->ps.origin, oly.station.mark.yaw);
    }
    OLY_ResetAttempt(oc);
}

// A mark everyone hears about (jumps and heights), with the record or PB.
static void OLY_WpnAnnounce(gentity_t *ent, olyClient_t *oc, int score) {
    int flags = OLY_Result(ent, oc, score);

    OLY_AnnounceJump(ent,
                     va("^3%s^7%s", OLY_FormatScore(oly.event->name, score),
                        (flags & OLYR_NEW_RECORD) ? "  ^2NEW RECORD" : (flags & OLYR_NEW_PB) ? "  ^2NEW PB" : ""),
                     score, NULL);
}

// A landing after a jump measured from the line: at take-off height, inside
// the field, past the line.
static void OLY_WpnLanding(gentity_t *ent, olyClient_t *oc, qboolean boosted, const char *noBoost) {
    const float *o = ent->client->ps.origin;
    const olyPoint_t *line = &oly.station.mark;
    float dist = OLY_LineDist(line, o);

    if (!boosted) {
        OLY_WpnJumpFoul(ent, oc, noBoost, dist, qtrue);
    } else if (fabs(o[2] - oc->takeoff[2]) > 1.0f) {
        OLY_WpnJumpFoul(ent, oc, "landed at a different height", dist, qtrue);
    } else if (fabs(OLY_LineSide(line, o)) > oly.station.width) {
        OLY_WpnJumpFoul(ent, oc, "landed outside the field", dist, qtrue);
    } else if (dist <= 0) {
        OLY_WpnJumpFoul(ent, oc, "landed before the line", 0, qtrue);
    } else {
        OLY_LandMark(oc, o, line->yaw);
        OLY_WpnAnnounce(ent, oc, OLY_UnitsToScore(dist));
    }
}

// Rocket jumps from the flag: standing still there arms the attempt; leaving
// the start circle on foot or going behind the start disarms it.
static void OLY_WpnArmAtFlag(gentity_t *ent, olyClient_t *oc, qboolean onGround, const char *ready) {
    if (oc->state == ATT_IDLE) {
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            VectorCopy(ent->client->ps.origin, oc->armOrigin);
            OLY_ClearLandMark(oc);
            OLY_CenterPrint(ent - g_entities, ready);
        }
    } else if (oc->state == ATT_ARMED) {
        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");
        } else if (onGround && OLY_Dist2D(ent->client->ps.origin, oly.station.start.origin) > OLY_WPN_START_RADIUS) {
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(ent - g_entities, "Out of the start circle\nStand still at the flag again");
        }
    }
}

// From standing: the player is on the ground, or jumped at most
// OLY_RJ_GROUND_GRACE ms ago.
static qboolean OLY_WpnFromGround(gentity_t *ent, olyClient_t *oc) {
    return ent->client->ps.groundEntityNum != ENTITYNUM_NONE || level.time - oc->lastGroundTime <= OLY_RJ_GROUND_GRACE;
}

// The attempt starts with a rocket (rjlong, rjdouble): where it took off from.
static void OLY_WpnRocketStart(gentity_t *ent, olyClient_t *oc) {
    gclient_t *cl = ent->client;

    oc->state = ATT_RUNNING;
    oc->startTime = level.time;
    if (cl->ps.groundEntityNum != ENTITYNUM_NONE) {
        VectorCopy(cl->ps.origin, oc->takeoff);
    } else {
        VectorCopy(oc->lastGroundOrigin, oc->takeoff);
    }
    oc->startZ = oc->takeoff[2];
    oc->peak = cl->ps.origin[2];
    oc->leftGround = (cl->ps.groundEntityNum == ENTITYNUM_NONE);
    oc->rocketLift = qfalse;
}

static void OLY_WpnHintFlag(gentity_t *ent, olyClient_t *oc) {
    if (!oc->hinted) {
        oc->hinted = qtrue;
        OLY_CenterPrint(ent - g_entities, "Stand still at the start flag first");
    }
}

/*
==============================================================================
Rocket long jump (rjlong)
==============================================================================
*/

// One rocket from standing at the flag; the distance from the line to the
// landing counts. The attempt starts with the rocket (OLY_RocketLongFired).
static void OLY_RocketLong(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    if (oc->state != ATT_RUNNING) {
        OLY_WpnArmAtFlag(ent, oc, onGround, "Ready: one rocket, no run-up\nJump and fire behind your feet");
        return;
    }
    if (!onGround) {
        oc->leftGround = qtrue;
        if (level.time - oc->startTime > OLY_WPN_AIR_TIME) {
            OLY_WpnJumpFoul(ent, oc, "too long in the air", 0, qfalse);
        }
    } else if (oc->leftGround) {
        OLY_WpnLanding(ent, oc, oc->rocketLift, "the rocket did not push you");
    } else if (OLY_LineDist(&oly.station.mark, ent->client->ps.origin) >= 0) {
        // walked over the line waiting for the rocket: no run-up past it
        OLY_WpnJumpFoul(ent, oc, "stepped on the line", 0, qfalse);
    } else if (level.time - oc->startTime > OLY_WPN_LIFT_WAIT) {
        OLY_ResetAttempt(oc);
        OLY_CenterPrint(ent - g_entities, "The rocket did not lift you\nStand still at the flag again");
    }
    (void)hspeed;
}

static void OLY_RocketLongFired(gentity_t *ent, olyClient_t *oc) {
    gclient_t *cl = ent->client;
    float hspeed;

    if (ent->s.weapon != WP_ROCKET_LAUNCHER) {
        return;
    }
    if (oc->state == ATT_RUNNING) {
        OLY_WpnJumpFoul(ent, oc, "one rocket per attempt", 0, qfalse);
        return;
    }
    if (oc->state != ATT_ARMED) {
        OLY_WpnHintFlag(ent, oc);
        return;
    }
    if (!OLY_WpnFromGround(ent, oc)) {
        OLY_Foul(ent, oc, "fire from the ground or right after jumping");
        return;
    }
    hspeed = sqrt(cl->ps.velocity[0] * cl->ps.velocity[0] + cl->ps.velocity[1] * cl->ps.velocity[1]);
    switch (OLY_WpnStandingFire(OLY_Dist2D(cl->ps.origin, oly.station.start.origin),
                                OLY_LineDist(&oly.station.mark, cl->ps.origin), hspeed)) {
    case OLY_WPN_FIRE_PAST_LINE:
        OLY_Foul(ent, oc, "fire from behind the line");
        return;
    case OLY_WPN_FIRE_AWAY:
        OLY_Foul(ent, oc, "fire from the start circle, at the flag");
        return;
    case OLY_WPN_FIRE_MOVING:
        OLY_Foul(ent, oc, va("no run-up: %.1f m/s when you fired, 5 max", hspeed / OLY_UNITS_PER_METER));
        return;
    default:
        break;
    }
    OLY_WpnRocketStart(ent, oc);
}

static qboolean OLY_RocketLongPush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    if (OLY_WpnAttemptRocket(oc, targ, inflictor, attacker)) {
        oc->rocketLift = qtrue;
        return qtrue;
    }
    return qfalse;
}

/*
==============================================================================
Double rocket high jump (rjdouble)
==============================================================================
*/

// Two rockets: the first from the flag, from the ground or right after a
// jump, the second in the air. The highest point above take-off counts;
// oc->counter is the rockets fired.
static void OLY_RocketDouble(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    if (oc->state != ATT_RUNNING) {
        OLY_WpnArmAtFlag(ent, oc, onGround, "Ready: two rockets, the second in the air");
        return;
    }
    OLY_TrackPeak(oc, ent->client->ps.origin);
    if (!onGround) {
        oc->leftGround = qtrue;
        if (level.time - oc->startTime > OLY_WPN_AIR_TIME) {
            OLY_Foul(ent, oc, "too long in the air");
        }
    } else if (oc->leftGround) {
        float height = oc->peak - oc->startZ;

        if (oc->counter < 2) {
            OLY_WpnJumpFoul(ent, oc, "fire the second rocket in the air", 0, qfalse);
        } else if (!oc->rocketLift || height <= 0) {
            OLY_WpnJumpFoul(ent, oc, "the rockets did not lift you", 0, qfalse);
        } else {
            OLY_WpnAnnounce(ent, oc, OLY_UnitsToScore(height));
        }
    } else if (level.time - oc->startTime > OLY_WPN_LIFT_WAIT) {
        OLY_ResetAttempt(oc);
        OLY_CenterPrint(ent - g_entities, "The rocket did not lift you\nStand still at the flag again");
    }
    (void)hspeed;
}

static void OLY_RocketDoubleFired(gentity_t *ent, olyClient_t *oc) {
    qboolean onGround = ent->client->ps.groundEntityNum != ENTITYNUM_NONE;

    if (ent->s.weapon != WP_ROCKET_LAUNCHER) {
        return;
    }
    if (oc->state != ATT_RUNNING && oc->state != ATT_ARMED) {
        OLY_WpnHintFlag(ent, oc);
        return;
    }
    switch (OLY_DoubleRocketFire(oc->state == ATT_RUNNING ? oc->counter : 0, onGround,
                                 level.time - oc->lastGroundTime, OLY_RJ_GROUND_GRACE)) {
    case OLY_RJ2_FIRST:
        OLY_WpnRocketStart(ent, oc);
        oc->counter = 1;
        break;
    case OLY_RJ2_SECOND:
        oc->counter = 2;
        break;
    case OLY_RJ2_NOT_FROM_GROUND:
        OLY_Foul(ent, oc, "fire the first rocket from the ground or right after jumping");
        break;
    case OLY_RJ2_SECOND_ON_GROUND:
        OLY_Foul(ent, oc, "fire the second rocket in the air");
        break;
    default:
        OLY_Foul(ent, oc, "two rockets per attempt");
        break;
    }
}

static qboolean OLY_RocketDoublePush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    if (OLY_WpnAttemptRocket(oc, targ, inflictor, attacker)) {
        oc->rocketLift = qtrue;
        return qtrue;
    }
    return qfalse;
}

/*
==============================================================================
Plasma climb, height (pcheight)
==============================================================================
*/

// Standing still at the flag arms it; the first shot or jump starts the
// OLY_PC_WINDOW ms climb. The highest point above the floor in it counts;
// touching the ground ends it early.
static void OLY_PlasmaStart(gentity_t *ent, olyClient_t *oc) {
    oc->state = ATT_RUNNING;
    oc->startTime = level.time;
    oc->startZ = oc->armOrigin[2];
    oc->peak = ent->client->ps.origin[2];
    oc->leftGround = ent->client->ps.groundEntityNum == ENTITYNUM_NONE;
    OLY_CenterPrint(ent - g_entities, "^2Climb!^7 5 seconds");
}

static void OLY_PlasmaHeightEnd(gentity_t *ent, olyClient_t *oc) {
    float height = oc->peak - oc->startZ;

    if (height < 1) {
        OLY_Foul(ent, oc, "you did not climb");
    } else {
        OLY_WpnAnnounce(ent, oc, OLY_UnitsToScore(height));
    }
}

static void OLY_PlasmaHeight(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    switch (oc->state) {
    case ATT_IDLE:
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            VectorCopy(ent->client->ps.origin, oc->armOrigin);
            OLY_CenterPrint(ent - g_entities, "Ready: 5 seconds start at your first shot or jump");
        }
        break;
    case ATT_ARMED:
        if (!onGround) {
            OLY_PlasmaStart(ent, oc);
        } else if (OLY_Dist2D(ent->client->ps.origin, oly.station.start.origin) > OLY_PC_WANDER) {
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(ent - g_entities, "Too far from the flag\nStand still at it again");
        }
        break;
    case ATT_RUNNING:
        OLY_TrackPeak(oc, ent->client->ps.origin);
        if (!onGround) {
            oc->leftGround = qtrue;
        }
        if ((onGround && oc->leftGround) || level.time - oc->startTime >= OLY_PC_WINDOW) {
            OLY_PlasmaHeightEnd(ent, oc);
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
    (void)hspeed;
}

static void OLY_PlasmaHeightFired(gentity_t *ent, olyClient_t *oc) {
    if (ent->s.weapon != WP_PLASMAGUN) {
        return;
    }
    if (oc->state == ATT_ARMED) {
        OLY_PlasmaStart(ent, oc);
    } else if (oc->state == ATT_IDLE) {
        OLY_WpnHintFlag(ent, oc);
    }
}

/*
==============================================================================
Timed climbs: plasma climb time (pctime), ledges (pcledges), grenade
platform (gjplatform)
==============================================================================
*/

// Standing still at the flag arms it; the clock starts when the player moves,
// jumps or fires. It stops standing on the top (the station's mark, a
// standing height); back on the floor after getting off it is a foul.
static void OLY_ClimbStart(gentity_t *ent, olyClient_t *oc) {
    oc->state = ATT_RUNNING;
    oc->startTime = OLY_WpnTime(ent);
    oc->startZ = oc->armOrigin[2];
    oc->peak = ent->client->ps.origin[2];
    OLY_CenterPrint(ent - g_entities, "^2Go!");
}

static void OLY_ClimbTimed(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    const float *o = ent->client->ps.origin;

    switch (oc->state) {
    case ATT_IDLE:
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            VectorCopy(o, oc->armOrigin);
            OLY_CenterPrint(ent - g_entities, "Ready: the clock starts when you move, jump or fire");
        }
        break;
    case ATT_ARMED:
        if (!onGround || OLY_Dist2D(o, oc->armOrigin) > OLY_MOVE_OFF) {
            OLY_ClimbStart(ent, oc);
        }
        break;
    case ATT_RUNNING:
        OLY_TrackPeak(oc, o);
        switch (OLY_ClimbCheck(onGround, o[2], oc->startZ, oc->peak, oly.station.mark.origin[2])) {
        case OLY_CLIMB_TOP:
            OLY_Result(ent, oc, OLY_TimedMark(oc, OLY_WpnTime(ent) - oc->startTime));
            break;
        case OLY_CLIMB_FELL:
            OLY_Foul(ent, oc, "back on the floor: stand still at the flag again");
            break;
        default:
            if (OLY_WpnTime(ent) - oc->startTime > OLY_CLIMB_TIME) {
                OLY_Foul(ent, oc, "time limit: 2 minutes");
            }
            break;
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
    (void)hspeed;
}

static void OLY_ClimbFired(gentity_t *ent, olyClient_t *oc) {
    if (oc->state == ATT_ARMED) {
        OLY_ClimbStart(ent, oc);
    } else if (oc->state == ATT_IDLE) {
        OLY_WpnHintFlag(ent, oc);
    }
}

// Own plasma bolts, grenades and rockets push as they like during a climb or a course.
static qboolean OLY_WpnAnyOwnPush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    (void)oc;
    return OLY_WpnOwnPush(targ, inflictor, attacker,
                          (1 << WP_ROCKET_LAUNCHER) | (1 << WP_PLASMAGUN) | (1 << WP_GRENADE_LAUNCHER));
}

/*
==============================================================================
Grenade long jump (gjlong)
==============================================================================
*/

// The long jump's runway (O-23 rules: hops in the run-up are fine, the jump
// in the air over the line is measured, touching the ground on or past the
// line first is a foul), but the jump over the line needs a grenade's push.
// oc->counter is the level time of the player's last grenade push.
static void OLY_GrenadeLong(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;
    const olyPoint_t *line = &oly.station.mark;

    switch (oc->state) {
    case ATT_IDLE:
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            OLY_ClearLandMark(oc);
            OLY_CenterPrint(ent - g_entities, "Ready: run up and grenade jump over the line");
        }
        break;
    case ATT_ARMED: {
        float d0 = OLY_LineDist(line, oc->prevOrigin), d1 = OLY_LineDist(line, cl->ps.origin);
        qboolean wide = qfalse;

        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");
            break;
        }
        if (d0 < 0 && d1 >= 0) {
            float frac = d0 / (d0 - d1);
            vec3_t p;

            p[0] = oc->prevOrigin[0] + (cl->ps.origin[0] - oc->prevOrigin[0]) * frac;
            p[1] = oc->prevOrigin[1] + (cl->ps.origin[1] - oc->prevOrigin[1]) * frac;
            p[2] = 0;
            wide = fabs(OLY_LineSide(line, p)) > oly.station.width;
        }
        switch (OLY_LongJumpRunUp(d0, d1, onGround, wide)) {
        case OLY_RUNUP_STEPPED:
            OLY_WpnJumpFoul(ent, oc, "stepped on the line", 0, qfalse);
            break;
        case OLY_RUNUP_WIDE:
            OLY_WpnJumpFoul(ent, oc, "jump over the line on the runway", 0, qfalse);
            break;
        case OLY_RUNUP_JUMP:
            oc->state = ATT_AIRBORNE;
            oc->startTime = oc->lastGroundTime;  // the flight started at the take-off
            VectorCopy(oc->lastGroundOrigin, oc->takeoff);
            break;
        default:
            break;
        }
        break;
    }
    case ATT_AIRBORNE:
        if (onGround) {
            OLY_WpnLanding(ent, oc, OLY_BoostedJump(oc->counter, oc->startTime),
                           "no grenade boost on the jump over the line");
        } else if (level.time - oc->startTime > OLY_WPN_AIR_TIME) {
            OLY_WpnJumpFoul(ent, oc, "too long in the air", OLY_LineDist(line, cl->ps.origin), qfalse);
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
    (void)hspeed;
}

static qboolean OLY_GrenadeLongPush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    if (OLY_WpnOwnPush(targ, inflictor, attacker, 1 << WP_GRENADE_LAUNCHER)) {
        oc->counter = level.time;
        return qtrue;
    }
    return qfalse;
}

/*
==============================================================================
Courses from a start box: rocket and plasma circuit (rpcombo), rocket
tunnel (rjtunnel)
==============================================================================
*/

// Where the move a -> b went over pt's line (forward, within width of its
// centre, at any height: the venue's walls and lid keep players in), as the
// fraction of the move. qfalse when it did not.
static qboolean OLY_WpnCross(const olyPoint_t *pt, float width, const vec3_t a, const vec3_t b, float *frac) {
    float d0 = OLY_LineDist(pt, a), d1 = OLY_LineDist(pt, b);
    vec3_t p;

    if (!(d0 < 0 && d1 >= 0)) {
        return qfalse;
    }
    *frac = d0 / (d0 - d1);
    p[0] = a[0] + (b[0] - a[0]) * *frac;
    p[1] = a[1] + (b[1] - a[1]) * *frac;
    p[2] = 0;
    return fabs(OLY_LineSide(pt, p)) <= width;
}

// Armed standing still in the start box (O-24), the clock starts over the
// start line. qtrue while a run is on (the event's frame goes on with it).
static qboolean OLY_WpnBoxRun(gentity_t *ent, olyClient_t *oc) {
    const olyPoint_t *start = &oly.station.start;
    const float *o = ent->client->ps.origin;
    int clientNum = ent - g_entities, cmdTime = OLY_WpnTime(ent);
    float frac;
    qboolean inBox;

    if (oc->prevCmdTime <= 0 || oc->prevCmdTime > cmdTime) {
        oc->prevCmdTime = cmdTime;  // first command after a spawn
    }
    inBox = OLY_InStartBox(OLY_LineDist(start, o), OLY_LineSide(start, o), OLY_StartBack(), oly.station.width);
    switch (oc->state) {
    case ATT_IDLE:
        if (oc->stillSince && level.time - oc->stillSince >= OLY_STILL_TIME && inBox) {
            oc->state = ATT_ARMED;
            OLY_CenterPrint(clientNum, "Ready: the clock starts at the line");
        } else if (oc->stillSince && !oc->hinted && !inBox) {
            oc->hinted = qtrue;
            OLY_CenterPrint(clientNum, "Stand still in the start box, just behind the line");
        }
        return qfalse;
    case ATT_ARMED:
        if (OLY_WpnCross(start, oly.station.width, oc->prevOrigin, o, &frac)) {
            OLY_CenterPrint(clientNum, "^2Go!");
            oc->state = ATT_RUNNING;
            oc->startTime = oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac);
            return qtrue;
        }
        if (!inBox) {
            oc->state = ATT_IDLE;
            oc->hinted = qfalse;
            OLY_CenterPrint(clientNum, "Out of the start box\nStand still in it to start again");
        }
        return qfalse;
    case ATT_RUNNING:
        if (OLY_LineDist(start, o) < 0) {
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(clientNum, "Back behind the start\nStand still in the start box to go again");
            return qfalse;
        }
        if (cmdTime - oc->startTime > OLY_COURSE_TIME) {
            OLY_Foul(ent, oc, "time limit: 1 minute");
            return qfalse;
        }
        return qtrue;
    default:
        OLY_ResetAttempt(oc);
        return qfalse;
    }
}

// The moment the move crossed the station's finish line (command time).
static int OLY_WpnFinishTime(gentity_t *ent, olyClient_t *oc, float frac) {
    int cmdTime = OLY_WpnTime(ent);

    return oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac);
}

// Rocket and plasma circuit: over the striped strip without touching it,
// then up the wall to the finish line on its top.
static void OLY_RocketPlasma(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    const float *o = ent->client->ps.origin;
    float frac;

    if (!OLY_WpnBoxRun(ent, oc)) {
        return;
    }
    if (OLY_InStrip(onGround, OLY_LineDist(&oly.station.start, o), OLY_RP_STRIP_FROM, OLY_RP_STRIP_TO)) {
        OLY_Foul(ent, oc, "touched the striped strip: rocket jump over it");
    } else if (OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, o, &frac) == CROSS_HIT) {
        OLY_Result(ent, oc, OLY_TimedMark(oc, OLY_WpnFinishTime(ent, oc, frac) - oc->startTime));
    }
    (void)hspeed;
}

// Rocket tunnel: from the start line to the exit line; the mark is the
// tunnel's length over the time.
static void OLY_RocketTunnel(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    float frac;

    if (!OLY_WpnBoxRun(ent, oc)) {
        return;
    }
    if (OLY_WpnCross(&oly.station.mark, oly.station.width, oc->prevOrigin, ent->client->ps.origin, &frac)) {
        float length = -OLY_LineDist(&oly.station.mark, oly.station.start.origin);
        int score = OLY_AverageSpeedScore(length, OLY_WpnFinishTime(ent, oc, frac) - oc->startTime);

        if (score > 0) {
            OLY_WpnAnnounce(ent, oc, score);
        } else {
            OLY_ResetAttempt(oc);
        }
    }
    (void)onGround;
    (void)hspeed;
}

/*
==============================================================================
Bot pilots (O-36). A rocket jump: in one command the bot turns its back to
the way it goes, looks down at the floor behind it (oc->botPitch, O-34),
jumps and fires; the next command it faces the way again. Nothing is timed:
the bots fire when they stand still (rjlong) or land (rjtunnel) with the
launcher ready, so a change of the rocket's numbers changes the marks, not
whether there is one.
==============================================================================
*/

#define WPN_BOT_RJL_PITCH  60.0f   // rjlong: degrees down, back to the field
#define WPN_BOT_RT_PITCH   50.0f   // rjtunnel: lower, for a flatter push under the lid
#define WPN_BOT_AHEAD      512.0f  // steering: the point on the centre line this far ahead

// The yaw to a point WPN_BOT_AHEAD ahead on pt's centre line, from where the
// bot is: the bot keeps to the middle of its lane or field.
static float WPN_BotLaneYaw(gentity_t *ent, const olyPoint_t *pt) {
    const float *o = ent->client->ps.origin;
    float a = DEG2RAD(pt->yaw), along;
    vec2_t dir, to;

    dir[0] = cos(a);
    dir[1] = sin(a);
    along = (o[0] - pt->origin[0]) * dir[0] + (o[1] - pt->origin[1]) * dir[1] + WPN_BOT_AHEAD;
    to[0] = pt->origin[0] + dir[0] * along - o[0];
    to[1] = pt->origin[1] + dir[1] * along - o[1];
    return RAD2DEG(atan2(to[1], to[0]));
}

static qboolean WPN_BotLauncherReady(gentity_t *ent) {
    const playerState_t *ps = &ent->client->ps;

    return ps->weapon == WP_ROCKET_LAUNCHER && ps->weaponstate == WEAPON_READY && ps->weaponTime <= 0 &&
           ps->ammo[WP_ROCKET_LAUNCHER] != 0;
}

// This command: back to the way (travelYaw), look down pitch degrees, jump
// and fire. run: hold the run on (backwards, facing back).
static void WPN_BotRocketJump(olyClient_t *oc, usercmd_t *ucmd, float *yaw, float travelYaw, float pitch,
                              qboolean run) {
    *yaw = AngleNormalize180(travelYaw + 180);
    oc->botPitch = pitch;
    ucmd->forwardmove = run ? -127 : 0;
    ucmd->upmove = 127;
    ucmd->buttons |= BUTTON_ATTACK;
}

// Walks to the station's start flag; qtrue once on it.
static qboolean WPN_BotToFlag(gentity_t *ent, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *s = oly.station.start.origin;
    float d = OLY_Dist2D(o, s);

    if (d <= OLY_START_RADIUS / 2) {
        return qtrue;
    }
    *yaw = RAD2DEG(atan2(s[1] - o[1], s[0] - o[0]));
    ucmd->forwardmove = d > 96 ? 127 : 48;
    return qfalse;
}

// Rocket long jump: to the flag, stand still to arm, then one rocket jump
// from standing; in the air it faces the field and holds forward.
static void OLY_BotRocketLong(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *line = &oly.station.mark;

    switch (oc->state) {
    case ATT_RUNNING:
        *yaw = WPN_BotLaneYaw(ent, line);
        if (cl->ps.groundEntityNum == ENTITYNUM_NONE) {
            ucmd->forwardmove = 127;
        }
        break;
    case ATT_ARMED:
        *yaw = line->yaw;
        if (cl->ps.groundEntityNum != ENTITYNUM_NONE && WPN_BotLauncherReady(ent) &&
            VectorLength(cl->ps.velocity) < OLY_STILL_SPEED) {
            WPN_BotRocketJump(oc, ucmd, yaw, line->yaw, WPN_BOT_RJL_PITCH, qfalse);
        }
        break;
    default:
        // idle: back to the flag and stand still there (that arms it)
        if (WPN_BotToFlag(ent, ucmd, yaw)) {
            *yaw = line->yaw;
        }
        break;
    }
}

// Rocket tunnel: armed standing still in the start box, run over the line;
// in the tunnel a rocket jump at every landing while rockets last, a run
// after that.
static void OLY_BotRocketTunnel(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *start = &oly.station.start;

    *yaw = start->yaw;
    if (oc->state == ATT_RUNNING) {
        float travel = WPN_BotLaneYaw(ent, start);

        *yaw = travel;
        ucmd->forwardmove = 127;
        if (cl->ps.groundEntityNum != ENTITYNUM_NONE && WPN_BotLauncherReady(ent)) {
            WPN_BotRocketJump(oc, ucmd, yaw, travel, WPN_BOT_RT_PITCH, qtrue);
        }
    } else if (OLY_LineDist(start, cl->ps.origin) < 0) {
        // in the start box: stand until the run is armed, then go
        if (oc->botRun || oc->state == ATT_ARMED) {
            oc->botRun = qtrue;
            ucmd->forwardmove = 127;
        }
        if (oc->botRun && oc->state == ATT_IDLE) {
            oc->botRun = qfalse;
        }
    } else {
        // past the exit (or back from a reset): stand, then back to the start
        oc->botRun = qfalse;
        OLY_BotBackToStart(ent, oc);
    }
}

/*
==============================================================================
Plasma climb, ledges (O-43): a pilot that climbs the whole course. On a floor
(or the ground) it walks to the wall under the next hole, just inside the
hole's edge on the side of the hole after it. There it faces the wall, looks
down, jumps and holds fire and forward, keeping to that spot. Once its feet
are over the next floor it stops firing and turns to the next hole's side
and runs onto the floor (forward: in the air CPM's sideways strafe alone is
too slow to get off the hole before it falls back through). Off the spot it
never fires, so a late bolt that lifts it off a floor does not start a climb
in the wrong place. A climb that falls short lands on the floor it left, and
it tries again. Nothing is timed: other plasma numbers change the time, not
whether it gets up.
==============================================================================
*/

#define OLY_PCL_LEVELS     6        // tower.py PCL_LEVELS: floors, the top one flush with the wall's top
#define OLY_PCL_STEP       160.0f   // PCL_STEP: a floor every 5 m
#define OLY_PCL_HOLE_X     96.0f    // PCL_HOLE_X: hole centres this far west or east of the middle
#define OLY_PCL_MARK_IN    32.0f    // the station's mark stands this far past the face, on the top
#define WPN_BOT_PCL_PITCH  70.0f    // degrees down at the wall by the feet
#define WPN_BOT_PCL_EDGE   32.0f    // climbs this far from the hole's centre, towards the next hole
#define WPN_BOT_PCL_FACE   16.0f    // a standing player's origin this far from the face touches it
#define WPN_BOT_PCL_STILL  40.0f    // jumps at the spot once slower than this

static void OLY_BotPlasmaLedges(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const float *o = cl->ps.origin;
    const olyPoint_t *start = &oly.station.start;
    float face = oly.station.mark.origin[1] - OLY_PCL_MARK_IN, x, dx, dy, near;
    qboolean onGround = cl->ps.groundEntityNum != ENTITYNUM_NONE;
    int side;

    if (oc->state == ATT_IDLE) {
        if (o[2] > start->origin[2] + 32) {
            OLY_BotBackToStart(ent, oc);  // on the floors after a climb: stand, then a spawn point
        } else if (WPN_BotToFlag(ent, ucmd, yaw)) {
            *yaw = start->yaw;
        }
        return;
    }
    // armed or climbing: oc->counter is the floor the bot stands on (or last stood on)
    if (onGround) {
        oc->counter = OLY_LedgeFloor(o[2], start->origin[2], OLY_PCL_STEP, OLY_PCL_LEVELS);
    }
    *yaw = start->yaw;
    if (oc->counter >= OLY_PCL_LEVELS) {
        return;  // on the top: the frame takes the time
    }
    side = OLY_LedgeHoleSide(oc->counter);
    if (!onGround && o[2] >= start->origin[2] + (oc->counter + 1) * OLY_PCL_STEP + 8) {
        *yaw = side > 0 ? 180 : 0;  // feet over the next floor: off the hole, towards the next one
        ucmd->forwardmove = 127;
        return;
    }
    x = start->origin[0] + side * (OLY_PCL_HOLE_X - WPN_BOT_PCL_EDGE);
    dx = x - o[0];
    dy = face - WPN_BOT_PCL_FACE - o[1];
    near = onGround ? 8 : 40;
    if (fabs(dx) > near || dy > near) {
        // not at the spot: walk there, slowing down near it (or steer there in the air), no firing
        *yaw = RAD2DEG(atan2(dy, dx));
        ucmd->forwardmove = Com_Clamp(24, 127, sqrt(dx * dx + dy * dy) * 2);
        return;
    }
    if (onGround && VectorLength(cl->ps.velocity) > WPN_BOT_PCL_STILL) {
        return;  // at the spot: stop first (VQ3 has no air control to stop a drift)
    }
    oc->botPitch = WPN_BOT_PCL_PITCH;
    ucmd->forwardmove = 127;
    ucmd->rightmove = Com_Clamp(-127, 127, dx * 8);
    ucmd->buttons |= BUTTON_ATTACK;
    if (onGround) {
        ucmd->upmove = 127;
    }
}

/*
==============================================================================
O-51: pilots for the other weapon events. The same moves as above: a rocket
jump (back turned or straight down), a plasma climb at a wall (pcledges':
facing it, looking down at it by the feet, jumping, firing and holding
forward) and, new, a grenade jump: the bot leaves a grenade at its feet and
jumps in the frame before it goes off, so the push adds to the jump. Only
the bot's own grenade's fuse is read; nothing else is timed.
==============================================================================
*/

#define WPN_BOT_UP_PITCH    89.0f   // a rocket (or grenade) straight down at the feet
#define WPN_BOT_RJD_FACE    40.0f   // rjdouble: the first jump this far from the wall (its origin)
#define WPN_BOT_RJD_BELOW   48.0f   // ... the second rocket at the wall this far below the origin
#define WPN_BOT_RJD_APEX    150.0f  // ... fired once going up slower than this
#define WPN_BOT_FACE        16.0f   // plasma climbs: a standing origin this far from a wall touches it
#define WPN_BOT_GJ_FACE     24.0f   // gjplatform: the grenade jump this far from a platform's face
#define WPN_BOT_GJ_NEAR     16.0f   // grenade jumps: standing within this of where the grenade goes off
#define WPN_BOT_GJ_RUN_NEAR 24.0f   // ... running
#define WPN_BOT_GJ_ABOVE    32.0f   // ... the origin this far above it as it goes off: the push goes up
#define OLY_BOT_GJ_JUMP_VEL 270.0f  // pmove_JumpVelocity in both presets
#define WPN_BOT_GJL_SPOT    160.0f  // gjlong: the grenade this far before the line
#define WPN_BOT_GJL_BACK    224.0f  // ... the run to it from this far back
#define WPN_BOT_GJL_PAST    16.0f   // ... to be this far past it as it goes off
#define WPN_BOT_RP_TAKEOFF  96.0f   // rpcombo: the rocket jump this far before the strip
#define OLY_GJP_DEPTH       256.0f  // tower.py GJP_LOW, GJP_HIGH: each platform 8 m deep, the high one behind
#define OLY_GJP_RISE        256.0f  // ... and 8 m above the one before

// What a weapon pilot keeps besides olyClient_t.
typedef struct {
    int phase;      // gjlong: 0 to the spot, 1 back for the run, 2 waiting, 3 running
    float spot[2];  // gjlong: where the grenade was left
} wpnBot_t;

static wpnBot_t wpnBots[MAX_CLIENTS];

static qboolean WPN_BotWeaponReady(gentity_t *ent, int weapon) {
    const playerState_t *ps = &ent->client->ps;

    return ps->weapon == weapon && ps->weaponstate == WEAPON_READY && ps->weaponTime <= 0 && ps->ammo[weapon] != 0;
}

// The bot's own grenade still to go off (the one going off first), or NULL.
static gentity_t *WPN_BotGrenade(gentity_t *ent) {
    gentity_t *best = NULL;
    int i;

    for (i = MAX_CLIENTS; i < level.num_entities; i++) {
        gentity_t *t = &g_entities[i];

        if (t->inuse && t->s.eType == ET_MISSILE && t->s.weapon == WP_GRENADE_LAUNCHER &&
            t->r.ownerNum == ent->s.number && t->nextthink > level.time && (!best || t->nextthink < best->nextthink)) {
            best = t;
        }
    }
    return best;
}

// Where the bot's own grenade g will be as it goes off (out: its fuse ends
// there, bounces on the bot's floor and all), and in how many ms.
static int WPN_BotGrenadeBoom(gentity_t *ent, gentity_t *g, vec3_t out) {
    vec3_t v;
    float t = (g->nextthink - level.time) / 1000.0f;

    BG_EvaluateTrajectory(&g->s.pos, level.time, out);
    if (g->s.pos.trType == TR_GRAVITY) {
        BG_EvaluateTrajectoryDelta(&g->s.pos, level.time, v);
        out[2] = OLY_BotBounceZ(out[2], v[2], ent->client->ps.origin[2] + ent->r.mins[2] - g->r.mins[2],
                                DEFAULT_GRAVITY, t);
    }
    return g->nextthink - level.time;
}

// A grenade jump on the bot's own grenade: once it is within near (2D) of
// where it goes off, jump so the bot is WPN_BOT_GJ_ABOVE over it then (the
// jump first, so the push adds to it). qtrue when it jumps.
static qboolean WPN_BotGrenadeJump(gentity_t *ent, usercmd_t *ucmd, float near) {
    gclient_t *cl = ent->client;
    gentity_t *g = WPN_BotGrenade(ent);
    int frame = level.frametime > 0 ? level.frametime : 50, left;
    float lead;
    vec3_t boom;

    if (!g || cl->ps.groundEntityNum == ENTITYNUM_NONE) {
        return qfalse;
    }
    left = WPN_BotGrenadeBoom(ent, g, boom);
    if (OLY_Dist2D(boom, cl->ps.origin) > near) {
        return qfalse;
    }
    lead = OLY_BotJumpLead(boom[2] + WPN_BOT_GJ_ABOVE - cl->ps.origin[2], OLY_BOT_GJ_JUMP_VEL, cl->ps.gravity);
    if (lead < 0 || left > lead * 1000 + frame) {
        return qfalse;  // out of reach (it goes off high in a bounce), or not yet
    }
    ucmd->upmove = 127;
    return qtrue;
}

// Walks to a point and stops on it; qtrue once there and still.
static qboolean WPN_BotWalkTo(gentity_t *ent, usercmd_t *ucmd, float *yaw, float x, float y, float near) {
    const float *o = ent->client->ps.origin;
    float dx = x - o[0], dy = y - o[1], d = sqrt(dx * dx + dy * dy);

    if (d > near) {
        *yaw = RAD2DEG(atan2(dy, dx));
        ucmd->forwardmove = Com_Clamp(24, 127, d * 2);
        return qfalse;
    }
    return VectorLength(ent->client->ps.velocity) < 40;
}

// A plasma climb, this command: facing yaw (the wall), looking down at it by
// the feet, firing and holding forward; jumping from the ground.
static void WPN_BotClimb(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw, float wallYaw) {
    *yaw = wallYaw;
    oc->botPitch = WPN_BOT_PCL_PITCH;
    ucmd->forwardmove = 127;
    ucmd->buttons |= BUTTON_ATTACK;
    if (ent->client->ps.groundEntityNum != ENTITYNUM_NONE) {
        ucmd->upmove = 127;
    }
}

// Double rocket jump: at the flag, stand still to arm, step up to the wall,
// jump and fire straight down; near the top of that jump, the second rocket
// at the wall just under the feet.
static void OLY_BotRocketDouble(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *start = &oly.station.start;
    const float *o = cl->ps.origin;
    float face = oly.station.mark.origin[1] - 32, d;

    *yaw = start->yaw;
    switch (oc->state) {
    case ATT_RUNNING:
        ucmd->weapon = WP_ROCKET_LAUNCHER;
        if (oc->counter == 1 && cl->ps.groundEntityNum == ENTITYNUM_NONE && cl->ps.velocity[2] < WPN_BOT_RJD_APEX &&
            WPN_BotLauncherReady(ent)) {
            d = face - o[1];
            oc->botPitch = RAD2DEG(atan2(cl->ps.viewheight + WPN_BOT_RJD_BELOW, d > 1 ? d : 1));
            ucmd->buttons |= BUTTON_ATTACK;
        }
        break;
    case ATT_ARMED:
        // up to the wall, inside the start circle (leaving it on foot disarms)
        if (WPN_BotWalkTo(ent, ucmd, yaw, start->origin[0], face - WPN_BOT_RJD_FACE, 8)) {
            *yaw = start->yaw;
            if (cl->ps.groundEntityNum != ENTITYNUM_NONE && WPN_BotLauncherReady(ent)) {
                oc->botPitch = WPN_BOT_UP_PITCH;
                ucmd->upmove = 127;
                ucmd->buttons |= BUTTON_ATTACK;
            }
        }
        break;
    default:
        if (WPN_BotToFlag(ent, ucmd, yaw)) {
            *yaw = start->yaw;
        }
        break;
    }
}

// Plasma climbs from a flag at a wall's foot (pcheight, pctime): stand still
// at the flag, walk up to the wall and climb it. On the top (pctime) it
// stops firing and walks on; a climb that falls back starts again.
static void OLY_BotPlasmaWall(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *start = &oly.station.start;
    const float *o = cl->ps.origin;
    float face = oly.station.mark.origin[1] - 32;

    *yaw = start->yaw;
    if (oc->state == ATT_IDLE) {
        if (o[2] > start->origin[2] + 32) {
            OLY_BotBackToStart(ent, oc);  // on the top after a climb: stand, then a spawn point
        } else if (WPN_BotToFlag(ent, ucmd, yaw)) {
            *yaw = start->yaw;
        }
        return;
    }
    if (o[2] >= oly.station.mark.origin[2] + 8) {
        ucmd->forwardmove = 127;  // feet over the top: onto it
        return;
    }
    if (oc->state == ATT_ARMED || cl->ps.groundEntityNum != ENTITYNUM_NONE) {
        // to the wall's foot, then stop: VQ3 has no air control to stop a drift
        if (face - WPN_BOT_FACE - o[1] > 8 || fabs(start->origin[0] - o[0]) > 8) {
            WPN_BotWalkTo(ent, ucmd, yaw, start->origin[0], face - WPN_BOT_FACE, 8);
            return;
        }
        if (VectorLength(cl->ps.velocity) > WPN_BOT_PCL_STILL) {
            return;
        }
    }
    WPN_BotClimb(ent, oc, ucmd, yaw, start->yaw);
}

// Grenade platforms: to the flag, stand still, then for each platform: to
// its face, a grenade at the feet, a grenade jump just before it goes off,
// and forward onto the top.
static void OLY_BotGrenadePlatform(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *start = &oly.station.start, *top = &oly.station.mark;
    const float *o = cl->ps.origin;
    gentity_t *g;
    vec3_t boom;
    float face;

    *yaw = start->yaw;
    if (oc->state == ATT_IDLE) {
        if (o[2] > start->origin[2] + 32) {
            OLY_BotBackToStart(ent, oc);
        } else if (WPN_BotToFlag(ent, ucmd, yaw)) {
            *yaw = start->yaw;
        }
        return;
    }
    if (cl->ps.groundEntityNum == ENTITYNUM_NONE) {
        ucmd->forwardmove = 127;  // on over the face, onto the top
        return;
    }
    // the face ahead: the low platform's from the floor, the high one's from the low one
    face = top->origin[1] - OLY_GJP_DEPTH / 2 - (o[2] < top->origin[2] - OLY_GJP_RISE * 1.5f ? OLY_GJP_DEPTH : 0);
    g = WPN_BotGrenade(ent);
    if (g) {
        // over the grenade (it drifts to the face), and the jump as it goes off
        WPN_BotGrenadeBoom(ent, g, boom);
        WPN_BotWalkTo(ent, ucmd, yaw, boom[0], boom[1], 4);
        if (WPN_BotGrenadeJump(ent, ucmd, WPN_BOT_GJ_NEAR)) {
            *yaw = start->yaw;
            ucmd->forwardmove = 127;
        }
        return;
    }
    if (WPN_BotWalkTo(ent, ucmd, yaw, start->origin[0], face - WPN_BOT_GJ_FACE, 8) &&
        WPN_BotWeaponReady(ent, WP_GRENADE_LAUNCHER)) {
        *yaw = start->yaw;  // a grenade at the feet; it rolls on to the face
        oc->botPitch = WPN_BOT_UP_PITCH;
        ucmd->buttons |= BUTTON_ATTACK;
    }
}

// Grenade long jump: armed at the flag, the bot leaves a grenade on the
// runway WPN_BOT_GJL_SPOT before the line, backs off WPN_BOT_GJL_BACK, and
// runs at it, its speed set so it gets there as the fuse ends: the jump
// over it as it goes off (WPN_BotGrenadeJump), over the line, holding
// forward. There too soon, it stops short of the line and tries again.
static void OLY_BotGrenadeLong(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    wpnBot_t *wb = &wpnBots[ent - g_entities];
    const olyPoint_t *line = &oly.station.mark;
    const float *o = cl->ps.origin;
    gentity_t *g;
    vec3_t boom;
    float a = DEG2RAD(line->yaw), ahead, need;
    int left;

    *yaw = line->yaw;
    if (oc->state == ATT_AIRBORNE || (oc->state == ATT_ARMED && cl->ps.groundEntityNum == ENTITYNUM_NONE)) {
        ucmd->forwardmove = 127;
        return;
    }
    if (oc->state != ATT_ARMED) {
        wb->phase = 0;
        if (OLY_Dist2D(o, oly.station.start.origin) > 512 || OLY_LineDist(line, o) > 0) {
            OLY_BotBackToStart(ent, oc);  // in the field after a try: stand, then a spawn point
        } else if (WPN_BotToFlag(ent, ucmd, yaw)) {
            *yaw = line->yaw;
        }
        return;
    }
    g = WPN_BotGrenade(ent);
    switch (wb->phase) {
    case 0:  // to the spot and stop there, then the grenade at the feet
        wb->spot[0] = line->origin[0] - cos(a) * WPN_BOT_GJL_SPOT;
        wb->spot[1] = line->origin[1] - sin(a) * WPN_BOT_GJL_SPOT;
        if (WPN_BotWalkTo(ent, ucmd, yaw, wb->spot[0], wb->spot[1], 8) && !g &&
            WPN_BotWeaponReady(ent, WP_GRENADE_LAUNCHER)) {
            *yaw = line->yaw;
            oc->botPitch = WPN_BOT_UP_PITCH;
            ucmd->buttons |= BUTTON_ATTACK;
            wb->phase = 1;
        }
        break;
    case 1:  // back off down the runway, facing the line
        ucmd->forwardmove = -127;
        if (OLY_Dist2D(o, wb->spot) >= WPN_BOT_GJL_BACK) {
            wb->phase = 2;
        }
        break;
    default:  // stop; run when a run gets there as the fuse ends, at the speed that does
        if (!g) {
            wb->phase = 0;  // gone off without the bot: again
            break;
        }
        left = WPN_BotGrenadeBoom(ent, g, boom);
        // to just past it, down the runway: it goes off a little behind the feet, so the push goes on
        ahead = OLY_LineDist(line, boom) + WPN_BOT_GJL_PAST - OLY_LineDist(line, o);
        need = ahead / (left > 50 ? left / 1000.0f : 0.05f);
        if (wb->phase == 2 && need < cl->ps.speed * 0.85f) {
            break;
        }
        wb->phase = 3;
        if (ahead < -WPN_BOT_GJ_RUN_NEAR) {
            break;  // past it: stop short of the line, and again
        }
        if (ahead > WPN_BOT_GJ_RUN_NEAR) {
            vec3_t to;

            VectorSet(to, boom[0] + cos(a) * WPN_BOT_GJL_PAST, boom[1] + sin(a) * WPN_BOT_GJL_PAST, boom[2]);
            *yaw = OLY_AimYawTo(o, to);
        }
        ucmd->forwardmove = (int)Com_Clamp(0, 127, 127 * need / cl->ps.speed);
        if (WPN_BotGrenadeJump(ent, ucmd, WPN_BOT_GJ_RUN_NEAR)) {
            *yaw = line->yaw;
            ucmd->forwardmove = 127;
        }
        break;
    }
}

// Rocket and plasma circuit: armed in the start box, run over the line; a
// rocket jump (rjtunnel's) just before the strip, over it; on to the wall,
// a rocket straight down at its foot and a plasma climb up it, and over the
// top to the finish line.
static void OLY_BotRocketPlasma(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *start = &oly.station.start, *finish = &oly.station.mark;
    const float *o = cl->ps.origin;
    float dist = OLY_LineDist(start, o), face = finish->origin[1] - 64;
    qboolean onGround = cl->ps.groundEntityNum != ENTITYNUM_NONE;

    *yaw = start->yaw;
    if (oc->state != ATT_RUNNING) {
        ucmd->weapon = WP_ROCKET_LAUNCHER;
        if (dist < 0 && dist > -(OLY_StartBack() + 256)) {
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
    if (dist < OLY_RP_STRIP_TO + 64) {
        // the run-up, the rocket jump and the flight over the strip
        ucmd->weapon = WP_ROCKET_LAUNCHER;
        *yaw = WPN_BotLaneYaw(ent, start);
        ucmd->forwardmove = 127;
        if (onGround && dist >= OLY_RP_STRIP_FROM - WPN_BOT_RP_TAKEOFF && WPN_BotLauncherReady(ent)) {
            WPN_BotRocketJump(oc, ucmd, yaw, *yaw, WPN_BOT_RJL_PITCH, qtrue);
        }
        return;
    }
    if (o[2] >= finish->origin[2] + 8) {
        ucmd->forwardmove = 127;  // feet over the top: on to the finish
        return;
    }
    if (onGround) {
        // on the floor: to the wall, then a rocket straight down there
        ucmd->weapon = WP_ROCKET_LAUNCHER;
        if (face - WPN_BOT_FACE - o[1] > 8 || fabs(start->origin[0] - o[0]) > 8) {
            WPN_BotWalkTo(ent, ucmd, yaw, start->origin[0], face - WPN_BOT_FACE, 8);
        } else if (VectorLength(cl->ps.velocity) < WPN_BOT_PCL_STILL && WPN_BotLauncherReady(ent)) {
            oc->botPitch = WPN_BOT_UP_PITCH;
            ucmd->upmove = 127;
            ucmd->buttons |= BUTTON_ATTACK;
        }
        return;
    }
    // in the air at the wall: the plasma climb
    ucmd->weapon = WP_PLASMAGUN;
    if (face - o[1] > 64) {
        ucmd->forwardmove = 127;  // still on the way to it
        return;
    }
    WPN_BotClimb(ent, oc, ucmd, yaw, start->yaw);
}

/*
==============================================================================
Tunnel races (O-45): one lap of the tunnel under the slide lap (misc/olympics/
stadium/venues/tunnel.py) with the plasma gun, the rocket launcher or the
BFG. The slide lap's course rules (O-44): armed standing still in the start
box, the ordered checkpoints round the lap, the finish just behind the
start. Four raised sections, 4 m up, need the weapon: a jump alone does not
reach their tops. Ammo is infinite and own shots cost no health (no self
damage in the loadout), so nothing kills; only own shots of the event's
weapon may push.
==============================================================================
*/

#define TUN_BOT_AHEAD      768.0f  // this close to its next gate, the bot already heads for the one after
#define TUN_BOT_MAT        512.0f  // behind the start box this far (the run-off): walk back into the box
#define TUN_BOT_STEP_SEE   256.0f  // looks this far ahead for a step's face
#define TUN_BOT_STEP_UP    112.0f  // rocket, BFG: a face this close: a jump straight up instead of along
#define TUN_BOT_RJ_PITCH   50.0f   // rocket, BFG: along the tunnel, back turned (rjtunnel's)
#define TUN_BOT_UP_PITCH   89.0f   // rocket, BFG: up a step, the shot at its feet
#define TUN_BOT_PC_PITCH   70.0f   // plasma: up a step's face, at the wall by its feet (pcledges')
#define TUN_BOT_PC_FACE    24.0f   // plasma: a face this close is touched
#define TUN_BOT_PB_PITCH   85.0f   // plasma: the boost along the tunnel, at the floor behind (80-88 alike)

static void OLY_Tunnel(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    OLY_CourseFrame(ent, oc);
    (void)onGround;
    (void)hspeed;
}

static qboolean OLY_TunnelPush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    (void)oc;
    return OLY_WpnOwnPush(targ, inflictor, attacker, 1 << oly.event->weapon);
}

// The face of a step ahead, along yaw: its distance from the bot's centre,
// 0 when there is none within range. A box like the player's, from above
// step height up, finds what a run cannot step onto; only a face across the
// way counts (the tunnel's walls along it do not).
static float OLY_TunnelStepAhead(gentity_t *ent, float yaw, float range) {
    const float *o = ent->client->ps.origin;
    vec3_t dir, end, mins;
    trace_t tr;

    VectorSet(dir, cos(DEG2RAD(yaw)), sin(DEG2RAD(yaw)), 0);
    VectorCopy(ent->r.mins, mins);
    mins[2] += 19;
    VectorMA(o, range, dir, end);
    trap_Trace(&tr, o, mins, ent->r.maxs, end, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    if (tr.startsolid || tr.allsolid || tr.fraction == 1.0f || fabs(tr.plane.normal[2]) > 0.1f ||
        DotProduct(tr.plane.normal, dir) > -0.7f) {
        return 0;
    }
    return tr.fraction * range + ent->r.maxs[0];
}

static qboolean OLY_TunnelWeaponReady(gentity_t *ent) {
    const playerState_t *ps = &ent->client->ps;

    return ps->weapon == oly.event->weapon && ps->weaponstate == WEAPON_READY && ps->weaponTime <= 0 &&
           ps->ammo[ps->weapon] != 0;
}

// The tunnel bots on the run. The way is the next gate, or the one after
// when close. Rocket and BFG: a rocket jump along the way at every landing
// (rjtunnel's: back turned, looking down), and before a step's face a jump
// straight up with the shot at its feet, holding forward onto the top.
// Plasma: a boost along the way, its back turned, running backwards and
// firing at the floor behind its feet without jumping (each bolt pushes it
// on: about twice a run's speed under CPM, a half more under VQ3); at a
// step's face a plasma climb (pcledges'): facing the face, looking down at
// the wall by its feet, jumping, firing and holding forward until it is up.
// Nothing is timed: other weapon numbers change the time, not whether the
// bot gets round.
static void OLY_BotTunnelRun(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const float *o = cl->ps.origin, *to;
    qboolean onGround = cl->ps.groundEntityNum != ENTITYNUM_NONE;
    float travel, step;
    int k = oc->nextGate;

    if (k < oly.station.numGates && OLY_Dist2D(oly.station.gates[k].origin, o) < TUN_BOT_AHEAD) {
        k++;
    }
    to = k < oly.station.numGates ? oly.station.gates[k].origin : oly.station.mark.origin;
    travel = RAD2DEG(atan2(to[1] - o[1], to[0] - o[0]));
    *yaw = travel;
    ucmd->forwardmove = 127;
    step = OLY_TunnelStepAhead(ent, travel, TUN_BOT_STEP_SEE);
    if (oly.event->weapon == WP_PLASMAGUN) {
        // climbing: oc->counter is set from touching the face to landing on top
        if (step > 0 && step <= ent->r.maxs[0] + TUN_BOT_PC_FACE) {
            oc->counter = 1;
        } else if (onGround) {
            oc->counter = 0;
        }
        if (oc->counter) {
            oc->botPitch = TUN_BOT_PC_PITCH;
            ucmd->buttons |= BUTTON_ATTACK;
            if (onGround) {
                ucmd->upmove = 127;
            }
        } else if (step == 0 || step > TUN_BOT_STEP_UP * 2) {
            // the boost: back turned, running backwards along the way, firing at the floor behind its feet
            *yaw = AngleNormalize180(travel + 180);
            oc->botPitch = TUN_BOT_PB_PITCH;
            ucmd->forwardmove = -127;
            ucmd->buttons |= BUTTON_ATTACK;
        }
        return;  // a step between the two: run on to its face
    }
    if (!onGround || !OLY_TunnelWeaponReady(ent)) {
        return;  // in the air, or waiting for the weapon: on along the way
    }
    if (step > 0 && step <= TUN_BOT_STEP_UP) {
        oc->botPitch = TUN_BOT_UP_PITCH;
        ucmd->upmove = 127;
        ucmd->buttons |= BUTTON_ATTACK;
    } else if (step == 0 || step > TUN_BOT_STEP_UP * 2) {
        WPN_BotRocketJump(oc, ucmd, yaw, travel, TUN_BOT_RJ_PITCH, qtrue);
    }
    // a step between the two: run on to it
}

// O-58, the BFG tube on the run: along the centre line, the next gate, or
// the one after once this close to it (gates stand every 18 m, closer
// than the tunnel's, so the way bends less between them), a BFG jump along
// it at every landing (back turned, looking down) and forward in the air.
// The tube has no steps: nothing else to look for.
#define TUBE_BOT_AHEAD 320.0f

static void OLY_BotTubeRun(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *to;
    float travel;
    int k = oc->nextGate;

    if (k < oly.station.numGates && OLY_Dist2D(oly.station.gates[k].origin, o) < TUBE_BOT_AHEAD) {
        k++;
    }
    to = k < oly.station.numGates ? oly.station.gates[k].origin : oly.station.mark.origin;
    travel = RAD2DEG(atan2(to[1] - o[1], to[0] - o[0]));
    *yaw = travel;
    ucmd->forwardmove = 127;
    if (ent->client->ps.groundEntityNum != ENTITYNUM_NONE && OLY_TunnelWeaponReady(ent)) {
        WPN_BotRocketJump(oc, ucmd, yaw, travel, TUN_BOT_RJ_PITCH, qtrue);
    }
}

// The tunnel bots (and the tube's): armed standing in the start box like
// the slide lap's bot, then the lap. After a lap it walks back from the
// run-off into the box and goes again; stopped anywhere else, it goes back
// to the start.
static void OLY_BotTunnelWith(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw,
                              void (*run)(gentity_t *, olyClient_t *, usercmd_t *, float *)) {
    const float *o = ent->client->ps.origin;
    const olyPoint_t *start = &oly.station.start;
    float dist = OLY_LineDist(start, o);

    if (oc->state == ATT_RUNNING) {
        run(ent, oc, ucmd, yaw);
        return;
    }
    oc->counter = 0;
    *yaw = start->yaw;
    if (dist < 0 && dist > -(OLY_StartBack() + TUN_BOT_MAT) && fabs(OLY_LineSide(start, o)) <= oly.station.width) {
        if (dist < -OLY_StartBack() + 32) {
            ucmd->forwardmove = 64;  // walking, so it stops inside the box
            oc->botRun = qfalse;
        } else if (oc->botRun || oc->state == ATT_ARMED) {
            oc->botRun = qtrue;
            ucmd->forwardmove = 127;
        }
        if (oc->botRun && oc->state == ATT_IDLE) {
            oc->botRun = qfalse;  // disarmed: stand again
        }
        return;
    }
    oc->botRun = qfalse;
    OLY_BotBackToStart(ent, oc);
}

static void OLY_BotTunnel(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    OLY_BotTunnelWith(ent, oc, ucmd, yaw, OLY_BotTunnelRun);
}

static void OLY_BotTube(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    OLY_BotTunnelWith(ent, oc, ucmd, yaw, OLY_BotTubeRun);
}

/*
==============================================================================
O-56: rocket stacking (stackwall, stackramp)
==============================================================================

Two lanes in the park's second row (misc/olympics/stadium/venues/stack.py),
each a long slide floor that ends at a wall (stackwall) or at a 45 degree
ramp (stackramp). The slide floor accelerates while the player is slower
than a rocket (.slickAccelSpeed OLY_SLICK_ROCKET_SPEED: g_velocity_rl, 900
under VQ3, 1000 under CPM): at that speed the rockets a player fires ahead
travel with them, so every rocket of the run stays together in front of
their face and all of them go off at once at the end. Nothing before the
stack zone (OLY_STACK_ZONE, painted before the wall or the ramp's foot) is
measured: the first push of one of the player's own rockets while inside it
starts the measure. The wall: the top horizontal speed away from the wall
within OLY_STACK_WINDOW. The ramp: the highest point of the feet above the
lane's floor (the ramp's foot) until the player starts to fall. Rockets
fired after that first push are a foul; the rest of the stack counts.
OLY_STACK_ROCKETS a run, no self damage, no fall damage. oc->counter is the
phase (0 run-up, 2 measuring), oc->shots the rockets fired, oc->hits the
pushes measured.
*/

#define OLY_STACK_ZONE      384.0f  // venues/stack.py ZONE: the stack zone ends this far past the station's mark
#define OLY_STACK_WINDOW    400     // stackwall: the exit speed is the top within this long after the first hit
#define OLY_STACK_RUN_TIME  30000   // a run with no hit in the zone ends after this long
#define OLY_STACK_AIR_TIME  20000   // stackramp: longest flight after the first hit
#define OLY_STACK_RISE_WAIT 100     // stackramp: the climb is over when falling at least this long after the hit
#define OLY_STACK_ROCKETS   8       // rockets a run (the loadout)

#define OLY_STACK_MEASURING 2

static qboolean OLY_StackRamp(void) {
    return oly.event && !strcmp(oly.event->name, "stackramp");
}

static void OLY_StackEnd(gentity_t *ent, olyClient_t *oc, float value) {
    G_LogPrintf("Olympics: stack %s %d fired %d hits %d value %.1f\n", oly.event->name, (int)(ent - g_entities),
                oc->shots, oc->hits, value);
    if (value <= 0) {
        OLY_WpnJumpFoul(ent, oc, OLY_StackRamp() ? "the rockets did not lift you" : "the rockets did not push you back",
                        0, qfalse);
        return;
    }
    OLY_WpnAnnounce(ent, oc, OLY_UnitsToScore(value));
}

static void OLY_Stack(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    const olyPoint_t *start = &oly.station.start;
    const float *o = ent->client->ps.origin, *v = ent->client->ps.velocity;
    int clientNum = ent - g_entities;
    float d = OLY_LineDist(start, o);

    switch (oc->state) {
    case ATT_ARMED:
        if (d >= 0) {
            oc->state = ATT_RUNNING;
            oc->startTime = level.time;
            oc->counter = oc->shots = oc->hits = 0;
            OLY_CenterPrint(clientNum, va("^2Go!^7 Slide up to %d u/s, fire your %d rockets ahead",
                                          g_velocity_rl.integer, OLY_STACK_ROCKETS));
        } else if (!OLY_InStartBox(d, OLY_LineSide(start, o), OLY_StartBack(), oly.station.width)) {
            oc->state = ATT_IDLE;
            oc->hinted = qfalse;
            OLY_CenterPrint(clientNum, "Out of the start box\nStand still in it to start again");
        }
        break;
    case ATT_RUNNING:
        if (oc->counter != OLY_STACK_MEASURING) {
            if (d < 0) {
                OLY_ResetAttempt(oc);
                OLY_CenterPrint(clientNum, "Back behind the start\nStand still in the start box to go again");
            } else if (level.time - oc->startTime > OLY_STACK_RUN_TIME) {
                OLY_Foul(ent, oc, "no rocket hit you in the stack zone");
            }
            break;
        }
        if (OLY_StackRamp()) {
            OLY_TrackPeak(oc, o);
            if (!onGround) {
                oc->leftGround = qtrue;
            }
            if ((v[2] < 0 && level.time - oc->startTime >= OLY_STACK_RISE_WAIT) ||
                (onGround && oc->leftGround) || level.time - oc->startTime > OLY_STACK_AIR_TIME) {
                OLY_StackEnd(ent, oc, oc->peak - oc->startZ);
            }
        } else {
            float a = DEG2RAD(start->yaw), back = -(v[0] * cos(a) + v[1] * sin(a));

            if (back > oc->measure) {
                oc->measure = back;
            }
            if (level.time - oc->startTime >= OLY_STACK_WINDOW) {
                OLY_StackEnd(ent, oc, oc->measure);
            }
        }
        break;
    default:
        oc->state = ATT_IDLE;
        if (!oc->stillSince || level.time - oc->stillSince < OLY_STILL_TIME) {
            break;
        }
        if (OLY_InStartBox(d, OLY_LineSide(start, o), OLY_StartBack(), oly.station.width)) {
            oc->state = ATT_ARMED;
            OLY_CenterPrint(clientNum, "Ready: slide up to rocket speed, then fire ahead");
        } else if (!oc->hinted && d < 0) {
            oc->hinted = qtrue;
            OLY_CenterPrint(clientNum, "Stand still in the start box, just behind the line");
        }
        break;
    }
    (void)hspeed;
}

static void OLY_StackFired(gentity_t *ent, olyClient_t *oc) {
    if (ent->s.weapon == WP_ROCKET_LAUNCHER && oc->state == ATT_RUNNING && oc->counter != OLY_STACK_MEASURING) {
        oc->shots++;
    }
}

// Only the player's own rockets push. Before the zone they are part of the
// run-up; the first one inside it starts the measure; after that only the
// rockets fired before it count.
static qboolean OLY_StackPush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    const float *o = targ->client->ps.origin;

    if (!OLY_WpnOwnPush(targ, inflictor, attacker, 1 << WP_ROCKET_LAUNCHER)) {
        return qfalse;
    }
    if (oc->state != ATT_RUNNING) {
        return qtrue;
    }
    if (oc->counter == OLY_STACK_MEASURING) {
        if (inflictor->spawnTime > oc->startTime) {
            OLY_Foul(targ, oc, "a rocket fired after the stack hit");
        } else {
            oc->hits++;
        }
        return qtrue;
    }
    if (OLY_LineDist(&oly.station.mark, o) >= 0) {
        oc->counter = OLY_STACK_MEASURING;
        oc->startTime = level.time;
        oc->hits = 1;
        oc->measure = 0;
        oc->startZ = oly.station.start.origin[2];
        oc->peak = o[2];
        oc->leftGround = targ->client->ps.groundEntityNum == ENTITYNUM_NONE;
    }
    return qtrue;
}

#define STK_BOT_MATCH     2.0f    // within this of the rocket's speed the bot stops strafing and fires
#define STK_BOT_CENTRE    2.0f    // ... steering back to the lane's middle at this many u/s per unit off it
#define STK_BOT_DRIFT     40.0f   // ... at most this fast sideways
#define STK_BOT_LAST      64.0f   // ... and fires no rocket closer than this to the zone
#define STK_BOT_RAMP_PITCH 0.0f   // stackramp: degrees down while firing

// The bot's pitch at the stack (degrees down): level at the wall; at the
// ramp, slightly down so the stack goes off at the ramp's foot.
static float OLY_BotStackPitch(void) {
    return OLY_StackRamp() ? STK_BOT_RAMP_PITCH : 0.0f;
}

// On the run: strafe on the slide floor up to the rocket's speed (as the
// slide lap's bot, toward a point ahead on the lane's middle), then face
// down the lane, keep the velocity on it with the forward and side keys,
// and fire every rocket as soon as the launcher is ready. In the zone and
// after the hit it lets go of every key.
static void OLY_BotStackRun(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const olyPoint_t *start = &oly.station.start;
    const float *o = cl->ps.origin, *v = cl->ps.velocity;
    float cap = g_velocity_rl.value, a = DEG2RAD(start->yaw);
    float dir[2], left[2], speed = sqrt(v[0] * v[0] + v[1] * v[1]), along, off, want[3], wishYaw, phi;
    float frameSec = level.frametime > 0 ? level.frametime / 1000.0f : 0.025f;
    int move;

    dir[0] = cos(a);
    dir[1] = sin(a);
    left[0] = -dir[1];
    left[1] = dir[0];
    *yaw = start->yaw;
    if (oc->counter == OLY_STACK_MEASURING || OLY_LineDist(&oly.station.mark, o) >= 0) {
        oc->botPitch = OLY_BotStackPitch();
        return;
    }
    if (!oc->botAimed && speed < cap - STK_BOT_MATCH) {
        float lane = WPN_BotLaneYaw(ent, start), velYaw = RAD2DEG(atan2(v[1], v[0]));

        ucmd->forwardmove = 127;
        if (speed < 280.0f) {
            *yaw = lane;
            return;
        }
        *yaw = velYaw + (AngleNormalize180(lane - velYaw) >= 0 ? 1 : -1) *
                            OLY_SlickStrafeAngle(speed, cl->ps.speed, cap);
        return;
    }
    oc->botAimed = qtrue;
    oc->botPitch = OLY_BotStackPitch();
    along = v[0] * dir[0] + v[1] * dir[1];
    off = (o[0] - start->origin[0]) * left[0] + (o[1] - start->origin[1]) * left[1];
    if (along < cap) {
        along = cap;
    }
    off = -off * STK_BOT_CENTRE;
    off = off > STK_BOT_DRIFT ? STK_BOT_DRIFT : (off < -STK_BOT_DRIFT ? -STK_BOT_DRIFT : off);
    want[0] = dir[0] * along + left[0] * off;
    want[1] = dir[1] * along + left[1] * off;
    want[2] = 0;
    move = OLY_BotSlickSteer(v, want, cl->ps.speed * (speed < cap ? 4.0f : 1.0f), frameSec, &wishYaw);
    phi = DEG2RAD(wishYaw - start->yaw);
    ucmd->forwardmove = (signed char)(move * cos(phi));
    ucmd->rightmove = (signed char)(-move * sin(phi));
    if (WPN_BotLauncherReady(ent) && OLY_LineDist(&oly.station.mark, o) < -STK_BOT_LAST) {
        ucmd->buttons |= BUTTON_ATTACK;
    }
}

// The stack bots: armed standing in the start box like the slide lap's bot,
// then the run. Stopped anywhere else, it brakes and goes back to the start.
static void OLY_BotStack(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *v = ent->client->ps.velocity;
    const olyPoint_t *start = &oly.station.start;
    float dist = OLY_LineDist(start, o), speed = sqrt(v[0] * v[0] + v[1] * v[1]);

    if (oc->state == ATT_RUNNING) {
        OLY_BotStackRun(ent, oc, ucmd, yaw);
        return;
    }
    oc->botAimed = qfalse;
    oc->botPitch = 0;
    *yaw = start->yaw;
    if (dist < 0 && dist > -(OLY_StartBack() + TUN_BOT_MAT) && fabs(OLY_LineSide(start, o)) <= oly.station.width) {
        if (dist < -OLY_StartBack() + 32) {
            ucmd->forwardmove = 64;  // walking, so it stops inside the box
            oc->botRun = qfalse;
        } else if (oc->botRun || oc->state == ATT_ARMED) {
            oc->botRun = qtrue;
            ucmd->forwardmove = 127;
        }
        if (oc->botRun && oc->state == ATT_IDLE) {
            oc->botRun = qfalse;  // disarmed: stand again
        }
        return;
    }
    oc->botRun = qfalse;
    if (speed > 1.0f && ent->client->ps.groundEntityNum != ENTITYNUM_NONE) {
        float frameSec = level.frametime > 0 ? level.frametime / 1000.0f : 0.025f;

        *yaw = RAD2DEG(atan2(-v[1], -v[0]));
        ucmd->forwardmove = OLY_SlickBrakeMove(speed, frameSec,
                                               ent->client->ps.speed * (speed < g_velocity_rl.value ? 4.0f : 1.0f));
    }
    OLY_BotBackToStart(ent, oc);
}

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsWeapon[] = {
    {.name = "rjlong", .category = "rocket", .title = "Rocket long jump",
     .brief = "One rocket from the flag; land far past the line.",
     .rules = "Stand still at the flag. Fire one rocket from the ground or right after a jump, in the start "
              "circle and under 5 m/s: no run-up. The distance from the line to where you land counts. Land "
              "in the field, at take-off height.",
     .howto = "Face the field, look down, jump and fire at the floor behind your feet.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "m",
     .frame = OLY_RocketLong, .markName = "line", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .fired = OLY_RocketLongFired, .pushOk = OLY_RocketLongPush, .bot = OLY_BotRocketLong,
     .loadout = {.health = 100, .selfDamage = qtrue}},
    {.name = "rjdouble", .category = "rocket", .title = "Double rocket jump",
     .brief = "Two rockets, the 2nd in the air; the top counts.",
     .rules = "Stand still at the flag. Fire the first rocket from the ground or right after a jump, the second "
              "in the air. Your highest point above take-off counts, read on the wall. Two rockets only; the "
              "attempt ends when you land.",
     .howto = "Jump by the wall; near the top, fire the 2nd at the wall by your feet.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "m",
     .frame = OLY_RocketDouble, .markName = "top", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .fired = OLY_RocketDoubleFired, .pushOk = OLY_RocketDoublePush, .bot = OLY_BotRocketDouble,
     .loadout = {.health = 100, .armor = 100, .selfDamage = qtrue}},
    {.name = "pcheight", .category = "plasma", .title = "Plasma climb, height",
     .brief = "Plasma climb the wall; 5 seconds, the top counts.",
     .rules = "Stand still at the flag. The 5 seconds start at your first shot or jump. Climb the wall with the "
              "plasma gun: your highest point above the floor in those 5 seconds counts. Touching the ground "
              "ends the climb.",
     .howto = "Face the wall, jump, fire at the wall under your feet, hold forward.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_PLASMAGUN, .unit = "m",
     .frame = OLY_PlasmaHeight, .markName = "top", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .fired = OLY_PlasmaHeightFired, .pushOk = OLY_WpnAnyOwnPush, .bot = OLY_BotPlasmaWall, .roundTime = 150,
     .loadout = {.health = 100, .armor = 200, .selfDamage = qtrue}},
    {.name = "pctime", .category = "plasma", .title = "Plasma climb, time",
     .brief = "Plasma climb to the top of the 24 m wall.",
     .rules = "Stand still at the flag. The clock starts when you move, jump or fire. Climb the wall with the "
              "plasma gun and stand on its top. Back on the floor ends the attempt. Time counts.",
     .howto = "Face the wall, jump, fire at the wall under your feet, hold forward.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_PLASMAGUN, .unit = "s",
     .frame = OLY_ClimbTimed, .markName = "top", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .fired = OLY_ClimbFired, .pushOk = OLY_WpnAnyOwnPush, .bot = OLY_BotPlasmaWall, .roundTime = 180,
     .loadout = {.health = 100, .armor = 200, .selfDamage = qtrue},
     // VQ3 plasma pushes less than gravity: the climb levels off near 13.5 m, under the 24 m top
     .physics = "cpm"},
    {.name = "pcledges", .category = "plasma", .title = "Plasma climb, ledges",
     .brief = "Climb up through the holes, weaving to the top.",
     .rules = "Stand still at the flag. The clock starts when you move, jump or fire. Six floors, 5 m apart, "
              "each with one hole by the wall: west, east, west... Plasma climb up through every hole and "
              "stand on the 30 m top. Back on the ground ends the attempt. Time counts.",
     .howto = "Plasma up the face through a hole, then slide sideways to the next one.",
     // O-43: a wall with holes, not ledges and overhangs (version 1 had a full width ledge in the way)
     .version = 2, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_PLASMAGUN, .unit = "s",
     .frame = OLY_ClimbTimed, .markName = "top", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .fired = OLY_ClimbFired, .pushOk = OLY_WpnAnyOwnPush, .bot = OLY_BotPlasmaLedges, .roundTime = 240,
     .loadout = {.health = 100, .armor = 200, .selfDamage = qtrue}},
    {.name = "gjlong", .category = "grenade", .title = "Grenade long jump",
     .brief = "Run up, grenade jump over the line, land far.",
     .rules = "Stand at the flag, then run up: 20 m, hops are fine. The jump that goes over the line must get a "
              "grenade's push; its distance from the line counts. Touching the ground on or past the line "
              "first is a foul. Land in the field, at take-off height.",
     .howto = "Throw a grenade at your feet ahead, run onto it, jump as it blows.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_GRENADE_LAUNCHER, .unit = "m",
     .frame = OLY_GrenadeLong, .markName = "line", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .pushOk = OLY_GrenadeLongPush, .bot = OLY_BotGrenadeLong, .roundTime = 150,
     .loadout = {.health = 100, .armor = 100, .selfDamage = qtrue}},
    {.name = "gjplatform", .category = "grenade", .title = "Grenade platforms",
     .brief = "Grenade jump up to the top platform; time counts.",
     .rules = "Stand still at the flag. The clock starts when you move, jump or fire. Grenade jump onto the 8 m "
              "platform, then onto the 16 m one, and stand on it. Back on the floor ends the attempt.",
     .howto = "Drop a grenade at your feet and jump just as it explodes.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_GRENADE_LAUNCHER, .unit = "s",
     .frame = OLY_ClimbTimed, .markName = "top", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .fired = OLY_ClimbFired, .pushOk = OLY_WpnAnyOwnPush, .bot = OLY_BotGrenadePlatform, .roundTime = 180,
     .loadout = {.health = 100, .armor = 150, .selfDamage = qtrue}},
    {.name = "rpcombo", .category = "rocket", .title = "Rocket and plasma",
     .brief = "Rocket over the strip, plasma up the wall.",
     .rules = "Stand still in the start box; the clock starts at the line. Cross the 16 m striped strip without "
              "touching it, then climb the 20 m wall to the finish line on its top. Touching the strip is a "
              "foul. Time counts.",
     .howto = "Rocket jump just before the strip; at the wall, plasma climb.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "s",
     .frame = OLY_RocketPlasma, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .pushOk = OLY_WpnAnyOwnPush, .bot = OLY_BotRocketPlasma, .roundTime = 240,
     .loadout = {.weapons = 1 << WP_PLASMAGUN, .health = 100, .armor = 200, .selfDamage = qtrue}},
    {.name = "rjtunnel", .category = "rocket", .title = "Rocket tunnel",
     .brief = "Through the 128 m tunnel; average speed counts.",
     .rules = "Stand still in the start box; the clock starts at the line. Go through the tunnel to the exit "
              "line as fast as you can, with 5 rockets to keep your speed up. Its length over your time is "
              "the mark. Going back behind the start ends the attempt.",
     .howto = "Jump and fire at the floor behind you; strafe jump between rockets.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "m/s",
     .frame = OLY_RocketTunnel, .markName = "exit", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .pushOk = OLY_WpnAnyOwnPush, .bot = OLY_BotRocketTunnel, .roundTime = 180,
     .loadout = {.ammo = 5, .health = 100, .armor = 150, .selfDamage = qtrue}},
    // O-45: venue in misc/olympics/stadium/venues/tunnel.py, numbers in docs/olympics/BACKLOG.md (O-45)
    {.name = "tunnelplasma", .category = "tunnel", .title = "Plasma tunnel race",
     .brief = "One lap underground; plasma climb up the steps.",
     .rules = "Stand still in the start box, then go once round the tunnel through every checkpoint to the "
              "finish. Plasma climb up the four 4 m steps. Infinite plasma, no self damage. Back over the "
              "start voids the run; a missed checkpoint is a foul. Time counts.",
     .howto = "At a step, jump and fire at its face by your feet, hold forward.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_PLASMAGUN, .unit = "s",
     .frame = OLY_Tunnel, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .stationName = "tunnelrocket", .spawnBack = 48, .roundTime = 300, .lap = qtrue,
     .pushOk = OLY_TunnelPush, .bot = OLY_BotTunnel},
    {.name = "tunnelrocket", .category = "tunnel", .title = "Rocket tunnel race",
     .brief = "One lap underground, rocket jumping up the steps.",
     .rules = "Stand still in the start box, then go once round the tunnel through every checkpoint to the "
              "finish. Rocket jump up the four 4 m steps. Infinite rockets, no self damage. Back over the "
              "start voids the run; a missed checkpoint is a foul. Time counts.",
     .howto = "Jump and fire at the floor behind you at every landing.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "s",
     .frame = OLY_Tunnel, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 240, .lap = qtrue, .pushOk = OLY_TunnelPush, .bot = OLY_BotTunnel},
    {.name = "tunnelbfg", .category = "tunnel", .title = "BFG tunnel race",
     .brief = "One lap underground, BFG jumping up the steps.",
     .rules = "Stand still in the start box, then go once round the tunnel through every checkpoint to the "
              "finish. BFG jump up the four 4 m steps. Infinite BFG shots, no self damage. Back over the "
              "start voids the run; a missed checkpoint is a foul. Time counts.",
     .howto = "Jump and fire at the floor behind you; the BFG fires fast.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_BFG, .unit = "s",
     .frame = OLY_Tunnel, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .stationName = "tunnelrocket", .spawnBack = 48, .roundTime = 240, .lap = qtrue,
     .pushOk = OLY_TunnelPush, .bot = OLY_BotTunnel},
    // O-58: venue in misc/olympics/stadium/venues/bfgtube.py. A lap in the rules' sense: the tube coils
    // back past its start line, so only the gates keep the order once the first is passed.
    {.name = "bfgtube", .category = "tunnel", .title = "BFG tube race",
     .brief = "A coiled tube in the air; BFG jump to its end.",
     .rules = "Stand still in the start box, then go through the tube past every checkpoint to the finish: "
              "758 m of S-bends, a two-turn helix up and a long fall back. Infinite BFG shots, no self "
              "damage. Back over the start voids the run; a missed checkpoint is a foul. Time counts.",
     .howto = "Jump and fire at the floor behind you; ride the curves high.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_BFG, .unit = "s",
     .frame = OLY_Tunnel, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 240, .lap = qtrue, .pushOk = OLY_TunnelPush, .bot = OLY_BotTube},
    // O-56: venue in misc/olympics/stadium/venues/stack.py, numbers in docs/olympics/BACKLOG.md (O-56)
    {.name = "stackwall", .category = "rocket", .title = "Rocket stack, wall",
     .brief = "Slide to rocket speed, stack rockets on the wall.",
     .rules = "Stand still in the start box, then slide down the lane. 8 rockets, no self damage. The first "
              "hit of your own rockets in the striped zone starts the measure: your top speed back away from "
              "the wall in the next 0.4 s counts. Rockets fired after that hit are a foul.",
     .howto = "At rocket speed look ahead and fire them all: they fly with you.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "m/s",
     .frame = OLY_Stack, .markName = "zone", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .spawnBack = 48, .roundTime = 240, .fired = OLY_StackFired, .pushOk = OLY_StackPush, .bot = OLY_BotStack,
     .loadout = {.ammo = OLY_STACK_ROCKETS},
     .slickAccel = 4.0f, .slickAccelSpeed = OLY_SLICK_ROCKET_SPEED},
    {.name = "stackramp", .category = "rocket", .title = "Rocket stack, ramp",
     .brief = "Slide to rocket speed, stack rockets on the ramp.",
     .rules = "Stand still in the start box, then slide down the lane. 8 rockets, no self damage. The first "
              "hit of your own rockets in the striped zone starts the measure: your feet's highest point "
              "above the lane, until you fall, counts. Rockets fired after that hit are a foul.",
     .howto = "At rocket speed fire them all ahead; they go off with you at the ramp.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue,
     .view = OLY_VIEW_SOLO, .weapon = WP_ROCKET_LAUNCHER, .unit = "m",
     .frame = OLY_Stack, .markName = "zone", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .spawnBack = 48, .roundTime = 240, .fired = OLY_StackFired, .pushOk = OLY_StackPush, .bot = OLY_BotStack,
     .loadout = {.ammo = OLY_STACK_ROCKETS},
     .slickAccel = 4.0f, .slickAccelSpeed = OLY_SLICK_ROCKET_SPEED},
    OLY_EVENTS_END
};
