// Olympics, jump events: long jump, jump pad long jump, strafe speed, strafe
// jump and rocket high jump. New jump events (O-30) go here too: their frame
// function, their bot pilot if any, and a line in olyEventsJump[] at the end.

#include "g_olympics_local.h"

/*
==============================================================================
Events
==============================================================================
*/

// Strafe speed: from standing, the top horizontal speed within oly_strafeTime.
static void OLY_Strafe(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    switch (oc->state) {
    case ATT_IDLE:
        if (oc->stillSince && level.time - oc->stillSince >= OLY_STILL_TIME) {
            oc->state = ATT_ARMED;
            OLY_CenterPrint(ent - g_entities, va("Ready: %d seconds start when you move", oly.strafeTime));
        }
        break;
    case ATT_ARMED:
        if (hspeed > 20.0f) {
            oc->state = ATT_RUNNING;
            oc->startTime = level.time;
            oc->peak = hspeed;
        }
        break;
    case ATT_RUNNING:
        if (hspeed > oc->peak) {
            oc->peak = hspeed;
        }
        if (level.time - oc->startTime >= oly.strafeTime * 1000) {
            OLY_Result(ent, oc, OLY_UnitsToScore(oc->peak));
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// How far a long jump has come: past the line with a station, else from the take-off.
static float OLY_JumpDistance(const olyClient_t *oc, const vec3_t p) {
    return oly.hasStation ? OLY_LineDist(&oly.station.mark, p) : OLY_Dist2D(p, oc->takeoff);
}

// A long jump foul, announced to everyone. dist: how far the jump went, shown
// when it can be measured (above 0); landed: mark the spot where it came down.
static void OLY_JumpFoul(gentity_t *ent, olyClient_t *oc, const char *reason, float dist, qboolean landed) {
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
        OLY_LandMark(oc, ent->client->ps.origin, oly.hasStation ? oly.station.mark.yaw : ent->client->ps.viewangles[YAW]);
    }
    OLY_ResetAttempt(oc);
}

// Long jump: arm by standing still, run up, one jump, land at the take-off
// height. Without a station the run-up is limited to oly_runUp units, the
// first time the player leaves the ground is the jump, and the distance is
// take-off to landing. With one (athletics style, O-23) the run-up is free:
// hops and strafe jumps before the line are part of it. The measured jump is
// the one in the air as the player goes over the take-off line on the runway;
// touching the ground on or past the line before that is a foul. The
// distance is measured from the line, along its direction, to the landing
// inside the pit. Every jump is announced to everyone, and its landing is
// marked with a flag.
static void OLY_LongJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;
    const olyPoint_t *line = &oly.station.mark;

    switch (oc->state) {
    case ATT_IDLE:
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            VectorCopy(cl->ps.origin, oc->armOrigin);
            oc->runDist = 0;
            oc->hops = 0;
            OLY_ClearLandMark(oc);  // a new attempt: the last landing goes
            if (oly.hasStation && !strcmp(oly.event->name, "padjump")) {
                OLY_CenterPrint(ent - g_entities, "Ready: run onto the jump pad and air strafe");
            } else if (oly.hasStation) {
                OLY_CenterPrint(ent - g_entities, "Ready: run up (hops are fine) and jump over the line");
            } else {
                OLY_CenterPrint(ent - g_entities, va("Ready: run up (max %d u) and jump", oly.runUp));
            }
        }
        break;
    case ATT_ARMED:
        if (oly.hasStation && OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");  // O-24
            break;
        }
        if (oly.hasStation) {
            float d0 = OLY_LineDist(line, oc->prevOrigin), d1 = OLY_LineDist(line, cl->ps.origin);
            qboolean wide = qfalse;

            if (d0 < 0 && d1 >= 0) {
                // where it went over the line: on the runway? Not how high:
                // the jump pad throws players well above it, and the landing
                // height is checked anyway
                float frac = d0 / (d0 - d1);
                vec3_t p;

                p[0] = oc->prevOrigin[0] + (cl->ps.origin[0] - oc->prevOrigin[0]) * frac;
                p[1] = oc->prevOrigin[1] + (cl->ps.origin[1] - oc->prevOrigin[1]) * frac;
                p[2] = 0;
                wide = fabs(OLY_LineSide(line, p)) > oly.station.width;
            }
            if (onGround && !oc->wasOnGround) {
                oc->hops++;  // landed before the line: part of the run-up
            }
            switch (OLY_LongJumpRunUp(d0, d1, onGround, wide)) {
            case OLY_RUNUP_STEPPED:
                OLY_JumpFoul(ent, oc, "stepped on the line", 0, qfalse);
                break;
            case OLY_RUNUP_WIDE:
                OLY_JumpFoul(ent, oc, "jump over the line on the runway, in line with the pit", 0, qfalse);
                break;
            case OLY_RUNUP_JUMP:
                oc->state = ATT_AIRBORNE;
                oc->startTime = oc->lastGroundTime;  // the flight started at the take-off
                VectorCopy(oc->lastGroundOrigin, oc->takeoff);
                G_LogPrintf("Olympics: takeoff %s %s %d %s\n", oly.event->name, olyPhaseNames[oly.phase], oc->hops,
                            cl->pers.netname);
                break;
            default:
                break;
            }
            break;
        }
        // the run-up counts every unit moved, so circling in place builds no extra speed
        oc->runDist += OLY_Dist2D(cl->ps.origin, oc->prevOrigin);
        if (oc->runDist > oly.runUp) {
            OLY_Foul(ent, oc, "run-up too long, stop and try again");
        } else if (!onGround) {
            if (!oc->wasOnGround || cl->ps.velocity[2] <= 0) {
                OLY_Foul(ent, oc, "you left the ground without jumping");
            } else {
                oc->state = ATT_AIRBORNE;
                oc->startTime = level.time;
                VectorCopy(oc->lastGroundOrigin, oc->takeoff);
            }
        }
        break;
    case ATT_AIRBORNE: {
        float dist = OLY_JumpDistance(oc, cl->ps.origin);

        if (onGround) {
            if (fabs(cl->ps.origin[2] - oc->takeoff[2]) > 1.0f) {
                OLY_JumpFoul(ent, oc, "landed at a different height", dist, qtrue);
            } else if (oly.hasStation && fabs(OLY_LineSide(line, cl->ps.origin)) > oly.station.width) {
                OLY_JumpFoul(ent, oc, "landed outside the pit", dist, qtrue);
            } else if (dist <= 0) {
                OLY_JumpFoul(ent, oc, "landed before the line", 0, qtrue);
            } else {
                int score = OLY_UnitsToScore(dist);
                int flags;

                OLY_LandMark(oc, cl->ps.origin, oly.hasStation ? line->yaw : cl->ps.viewangles[YAW]);
                flags = OLY_Result(ent, oc, score);
                OLY_AnnounceJump(ent,
                                 va("^3%s^7%s", OLY_FormatScore(oly.event->name, score),
                                    (flags & OLYR_NEW_RECORD) ? "  ^2NEW RECORD" :
                                    (flags & OLYR_NEW_PB) ? "  ^2NEW PB" : ""),
                                 score, NULL);
            }
        } else if (oc->prevVelZ <= 0 && cl->ps.velocity[2] > 0) {
            // landed and jumped again in the same frame (auto hop)
            OLY_JumpFoul(ent, oc, "one jump only: release jump before landing", dist, qtrue);
        } else if (level.time - oc->startTime > OLY_JUMP_AIR_TIME) {
            OLY_JumpFoul(ent, oc, "too long in the air", dist, qfalse);
        }
        break;
    }
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// Strafe jump: from standing at the start, any technique on foot, through the
// gate. The mark is the horizontal speed going through it.
static void OLY_StrafeJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    float frac;

    switch (oc->state) {
    case ATT_IDLE:
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            OLY_CenterPrint(ent - g_entities, "Ready: build speed and go through the gate");
        }
        break;
    case ATT_ARMED:
        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");  // O-24
        } else if (hspeed > 20.0f) {
            oc->state = ATT_RUNNING;
            oc->startTime = level.time;
        }
        break;
    case ATT_RUNNING:
        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");  // O-24
            break;
        }
        switch (OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, ent->client->ps.origin, &frac)) {
        case CROSS_HIT:
            OLY_Result(ent, oc, OLY_UnitsToScore(hspeed));
            break;
        case CROSS_MISS:
            OLY_Foul(ent, oc, "missed the gate");
            break;
        default:
            if (level.time - oc->startTime > 15000) {
                OLY_Foul(ent, oc, "too slow: 15 seconds to reach the gate");
            }
            break;
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// Rocket high jump: the attempt starts with the rocket (see OLY_WeaponFired)
// and ends on landing; the mark is the peak above the take-off ground.
static void OLY_RocketHigh(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;

    if (oc->state != ATT_RUNNING) {
        oc->state = ATT_IDLE;
        return;
    }
    if (cl->ps.origin[2] > oc->peak) {
        oc->peak = cl->ps.origin[2];
    }
    if (!onGround) {
        oc->leftGround = qtrue;
    } else if (oc->leftGround) {
        float height = oc->peak - oc->startZ;

        if (!oc->rocketLift || height <= 0) {
            OLY_Foul(ent, oc, "the rocket did not lift you");
        } else {
            OLY_Result(ent, oc, OLY_UnitsToScore(height));
        }
        return;
    }
    if (!oc->leftGround && level.time - oc->startTime > 1500) {
        OLY_ResetAttempt(oc);  // the rocket never lifted the player
    } else if (level.time - oc->startTime > 10000) {
        OLY_Foul(ent, oc, "too long in the air");
    }
}

// Rocket high jump: the attempt starts with the rocket.
static void OLY_RocketHighFired(gentity_t *ent, olyClient_t *oc) {
    if (ent->s.weapon != WP_ROCKET_LAUNCHER) {
        return;
    }
    if (oc->state == ATT_RUNNING) {
        OLY_Foul(ent, oc, "one rocket per attempt");
        return;
    }
    if (ent->client->ps.groundEntityNum == ENTITYNUM_NONE && level.time - oc->lastGroundTime > OLY_RJ_GROUND_GRACE) {
        OLY_CenterPrint(ent - g_entities, "Fire from the ground (or right after jumping)");
        return;
    }
    oc->state = ATT_RUNNING;
    oc->startTime = level.time;
    oc->startZ = oc->lastGroundOrigin[2];
    oc->peak = ent->client->ps.origin[2];
    oc->leftGround = (ent->client->ps.groundEntityNum == ENTITYNUM_NONE);
    oc->rocketLift = qfalse;
}

// Rocket high jump: the attempt's own rocket is the only push allowed.
static qboolean OLY_RocketHighPush(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker) {
    if (oc->state == ATT_RUNNING && attacker == targ && inflictor && inflictor != targ &&
        inflictor->s.weapon == WP_ROCKET_LAUNCHER &&
        inflictor->s.pos.trTime + 100 >= oc->startTime  /* fired by this attempt (pre-step < 100 ms) */) {
        oc->rocketLift = qtrue;
        return qtrue;
    }
    return qfalse;
}

/*
==============================================================================
Bot pilots
==============================================================================
*/

// How far a bot standing at o can go at yaw (up to maxDist) on flat ground:
// nothing in the way that it cannot step over, and the floor at its own
// height all along, so a jump there lands at the take-off height.
static float OLY_BotClearAhead(gentity_t *ent, float yaw, float maxDist) {
    const float *o = ent->client->ps.origin;
    vec3_t dir, end, mins, down;
    trace_t tr;
    float d, clear;

    VectorSet(dir, cos(DEG2RAD(yaw)), sin(DEG2RAD(yaw)), 0);
    VectorCopy(ent->r.mins, mins);
    mins[2] += 19;  // above step height: what a run steps over is no wall
    VectorMA(o, maxDist, dir, end);
    trap_Trace(&tr, o, mins, ent->r.maxs, end, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    if (tr.startsolid || tr.allsolid) {
        return 0;
    }
    clear = tr.fraction * maxDist;
    for (d = 16; d <= clear; d += 16) {
        VectorMA(o, d, dir, end);
        VectorCopy(end, down);
        down[2] -= 64;
        trap_Trace(&tr, end, ent->r.mins, ent->r.maxs, down, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
        if (tr.startsolid || tr.fraction == 1.0f || fabs(tr.endpos[2] - o[2]) > 0.5f ||
            (trap_PointContents(tr.endpos, -1) & MASK_WATER)) {
            return d - 16;
        }
    }
    return clear;
}

// Long jump without a station: the bot looks around for the way with the
// most room (flat, clear, for the run-up and the jump) and takes as much of
// oly_runUp as fits. With no room it stays put, and goes back to a spawn.
static void OLY_BotAimRunUp(gentity_t *ent, olyClient_t *oc) {
    float flight = OLY_BotFlight(g_speed.value, OLY_BOT_JUMP_VEL, ent->client->ps.gravity) + 48;
    float yaw0 = ent->client->ps.viewangles[YAW];
    int k;

    oc->botAimed = qtrue;
    oc->botRunUp = 0;
    oc->botYaw = yaw0;
    for (k = 0; k < 16; k++) {
        float yaw = yaw0 + k * 22.5f;
        float run = OLY_BotRunUpFor(OLY_BotClearAhead(ent, yaw, oly.runUp + flight), oly.runUp, flight);

        if (run > oc->botRunUp) {
            oc->botRunUp = run;
            oc->botYaw = yaw;
            if (run >= oly.runUp) {
                break;
            }
        }
    }
}

// Long jump and jump pad long jump: stand at the start until the attempt is
// armed (the same still rule as players), hop down the runway, run the last
// stretch and jump just before the line; at the jump pad run onto the pad, and the pad does the
// rest. Without a station, run where there is room, within oly_runUp.
static void OLY_BotLongJump(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin;
    const float *v = ent->client->ps.velocity;
    float frameSec = level.frametime / 1000.0f;  // the coming move is as long as the last frame
    float speed = sqrt(v[0] * v[0] + v[1] * v[1]);
    qboolean onGround = ent->client->ps.groundEntityNum != ENTITYNUM_NONE;
    qboolean pad = !strcmp(oly.event->name, "padjump");

    if (frameSec <= 0) {
        frameSec = 0.05f;
    }
    if (oc->state != ATT_ARMED && oc->state != ATT_AIRBORNE) {
        oc->botDrawn = oc->botAimed = qfalse;  // the next attempt draws and aims again
    }
    if (!oly.hasStation) {
        switch (oc->state) {
        case ATT_ARMED:
            if (!oc->botAimed) {
                OLY_BotAimRunUp(ent, oc);
            }
            *yaw = oc->botYaw;
            if (oc->botRunUp <= 0) {
                OLY_BotBackToStart(ent, oc);  // no room to jump here: to a spawn point
                break;
            }
            ucmd->forwardmove = 127;
            if (onGround && OLY_BotRunUpJumpNow(oc->runDist + OLY_BotErr(ent, oc, OLY_BOT_JUMP_ERROR, qtrue),
                                                oc->botRunUp, speed, frameSec)) {
                ucmd->upmove = 127;
            }
            break;
        case ATT_AIRBORNE:
            *yaw = oc->botYaw;
            ucmd->forwardmove = 127;
            break;
        default:
            break;  // stand still: the attempt arms where the bot is
        }
        return;
    }
    *yaw = oly.station.mark.yaw;
    switch (oc->state) {
    case ATT_ARMED:
        ucmd->forwardmove = 127;
        if (!pad && onGround) {
            float lineDist = OLY_LineDist(&oly.station.mark, o);

            // hops down the runway (O-23), then the jump over the line
            if (OLY_BotJumpNow(lineDist + OLY_BotErr(ent, oc, OLY_BOT_JUMP_ERROR, qtrue), speed, frameSec) ||
                OLY_BotHopNow(lineDist, speed, OLY_BotFlight(speed, OLY_BOT_JUMP_VEL, ent->client->ps.gravity))) {
                ucmd->upmove = 127;  // one frame only: holding it would hop again on landing
            }
        }
        break;
    case ATT_AIRBORNE:
        ucmd->forwardmove = 127;
        break;
    default:
        if (!OLY_AtStart(ent)) {
            OLY_BotBackToStart(ent, oc);
        }
        break;
    }
}

/*
==============================================================================
Rules and briefs that depend on the round
==============================================================================
*/

static const char *OLY_LongJumpRules(const olyEvent_t *ev) {
    static char buf[256];

    if (oly.hasStation) {
        return "Stand at the start flag and run up: hops are fine. The jump that goes over the line counts, from "
               "the line to where you land. Touching the ground on or past the line is a foul. Land at take-off "
               "height, inside the pit.";
    }
    Com_sprintf(buf, sizeof(buf), ev->rules, oly.runUp);
    return buf;
}

static const char *OLY_LongJumpBrief(const olyEvent_t *ev) {
    return oly.hasStation ? ev->brief : "Run up and jump once; land at take-off height.";
}

static const char *OLY_StrafeRules(const olyEvent_t *ev) {
    static char buf[256];

    Com_sprintf(buf, sizeof(buf), ev->rules, oly.strafeTime);
    return buf;
}

static const char *OLY_StrafeBrief(const olyEvent_t *ev) {
    static char buf[128];

    Com_sprintf(buf, sizeof(buf), ev->brief, oly.strafeTime);
    return buf;
}

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsJump[] = {
    {.name = "longjump", .category = "jump", .title = "Long jump",
     .brief = "Run up (hops are fine), jump over the line, land in the pit.",
     .rules = "From standing, run up (max %d u) and jump once. Land at take-off height.", .version = 2,
     .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m", .frame = OLY_LongJump,
     .markName = "line", .station = OLY_STATION_OPTIONAL, .decimals = 2, .bot = OLY_BotLongJump,
     .rulesText = OLY_LongJumpRules, .briefText = OLY_LongJumpBrief},
    {.name = "strafe", .category = "movement", .title = "Strafe speed",
     .brief = "From standing, strafe to top speed in %d seconds.",
     .rules = "From standing, reach the top speed you can in %d seconds.", .version = 1, .higherIsBetter = qtrue,
     .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m/s", .frame = OLY_Strafe, .decimals = 2,
     .rulesText = OLY_StrafeRules, .briefText = OLY_StrafeBrief},
    {.name = "rjhigh", .category = "rocket", .title = "Rocket high jump",
     .brief = "One rocket from the ground; the highest point counts.",
     .rules = "One rocket from the ground. Highest point above take-off counts.", .version = 1,
     .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_ROCKET_LAUNCHER, .unit = "m",
     .frame = OLY_RocketHigh, .decimals = 2, .fired = OLY_RocketHighFired, .pushOk = OLY_RocketHighPush},
    {.name = "strafejump", .category = "movement", .title = "Strafe jump",
     .brief = "From the flag, build speed; your gate speed counts.",
     .rules = "Stand at the start flag, then build speed and go through the gate. Your speed through the gate counts. "
              "Going back behind the start ends the attempt.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m/s",
     .frame = OLY_StrafeJump, .markName = "gate", .station = OLY_STATION_REQUIRED, .decimals = 2},
    {.name = "padjump", .category = "jump", .title = "Jump pad long jump",
     .brief = "Hit the jump pad, air strafe, land in the pit.",
     .rules = "Stand at the start flag, run onto the jump pad and air strafe as far as you can. The distance from "
              "the line to where you land counts. Land inside the pit.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m",
     .frame = OLY_LongJump, .markName = "line", .station = OLY_STATION_REQUIRED, .courseRules = qtrue,
     .decimals = 2, .bot = OLY_BotLongJump},
    OLY_EVENTS_END
};
