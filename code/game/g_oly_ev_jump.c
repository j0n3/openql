// Olympics, jump events: long jump, jump pad long jump, strafe speed, strafe
// jump and rocket high jump; and the movement jumps of O-30 (circle jump,
// ramp jump, trampolines, controlled fall), in the park's jump venue
// (misc/olympics/stadium/venues/jumps.py). Each event: its frame function,
// its bot pilot if any, and a line in olyEventsJump[] at the end.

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
        inflictor->spawnTime >= oc->startTime  /* fired by this attempt (O-36: trTime is 0 once it explodes) */) {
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
O-51: strafe speed, strafe jump and rocket high jump. The strafe pilots run
OLY_BotStrafeHop (g_olympics_marks.h): a jump at every landing and the
strafe angle in the air, so the speed grows hop by hop as a player's does.
==============================================================================
*/

#define OLY_BOT_STRAFE_ROOM   4096.0f  // strafe: the way with the most flat room, looked for this far
#define OLY_BOT_STRAFE_TURN   60.0f    // ... and this far off it once a wall comes near
#define OLY_BOT_SJ_AHEAD      512.0f   // strafe jump: steer to the lane's middle this far ahead
#define OLY_BOT_RJH_PITCH     89.0f    // rocket high jump: the rocket straight down at the feet
#define OLY_BOT_RJH_ROOM      1024.0f  // ... with this much sky above

// How far the way along yaw is free of walls, from step height up (range at most).
static float OLY_BotWallAhead(gentity_t *ent, float yaw, float range) {
    vec3_t dir, end, mins;
    trace_t tr;

    VectorSet(dir, cos(DEG2RAD(yaw)), sin(DEG2RAD(yaw)), 0);
    VectorCopy(ent->r.mins, mins);
    mins[2] += 19;
    VectorMA(ent->client->ps.origin, range, dir, end);
    trap_Trace(&tr, ent->client->ps.origin, mins, ent->r.maxs, end, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    return tr.startsolid ? 0 : tr.fraction * range;
}

// A strafe-jump command toward wantYaw, up to cap units a second. The angle
// is worked out for the server frame (25 ms), not the 8 ms movement slice
// (O-53, pmove_msec): the command keeps its view for the whole frame, three
// or four slices, while the velocity turns toward the wish, so an angle for
// one slice is too small by the second. A flat-floor run of this pilot on the
// game's bg_pmove (124 m from standing) reaches 792 u/s VQ3, 804 CPM with the
// frame's angle; 542 and 550 with the slice's; at most 2 % more with any other
// scale of it. Before O-53 (one 25 ms slice a command) it reached 1042-1047:
// with 8 ms slices each gains a third as much and SnapVector truncates the
// velocity after every one, so the speed tops out lower (as a 125 fps
// player's does). smoke.sh's strafe and strafejump bands follow that.
static void OLY_BotStrafeKeys(gentity_t *ent, usercmd_t *ucmd, float *yaw, float wantYaw, float cap) {
    gclient_t *cl = ent->client;
    olyBotKeys_t k;

    OLY_BotStrafeHop(cl->ps.velocity, cl->ps.groundEntityNum != ENTITYNUM_NONE, wantYaw, cap, cl->ps.speed,
                     level.frametime > 0 ? level.frametime / 1000.0f : 0.05f,
                     level.time / (level.frametime > 0 ? level.frametime : 50), &k);
    ucmd->forwardmove = k.forward;
    ucmd->rightmove = k.right;
    ucmd->upmove = k.up;
    *yaw = k.yaw;
}

// Strafe speed: stand still where it is (that arms it), pick the way with the
// most flat room, then strafe jump along it for the whole time; a wall
// coming near turns the run aside. Only the top speed counts.
static void OLY_BotStrafe(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *v = ent->client->ps.velocity;
    float speed = sqrt(v[0] * v[0] + v[1] * v[1]), want, k;

    if (oc->state != ATT_ARMED && oc->state != ATT_RUNNING) {
        oc->botAimed = qfalse;  // stand: the next attempt arms and looks again
        return;
    }
    if (!oc->botAimed) {
        oc->botAimed = qtrue;
        oc->botYaw = ent->client->ps.viewangles[YAW];
        for (k = 0, oc->botRunUp = 0; k < 360; k += 22.5f) {
            float room = OLY_BotClearAhead(ent, k, OLY_BOT_STRAFE_ROOM);

            if (room > oc->botRunUp) {
                oc->botRunUp = room;
                oc->botYaw = k;
            }
        }
    }
    want = oc->botYaw;
    if (speed > 100 && OLY_BotWallAhead(ent, RAD2DEG(atan2(v[1], v[0])), speed + 128) < speed + 128) {
        // a wall within a second: turn aside, and keep the new way
        want = oc->botYaw = AngleNormalize360(RAD2DEG(atan2(v[1], v[0])) + OLY_BOT_STRAFE_TURN);
    }
    OLY_BotStrafeKeys(ent, ucmd, yaw, want, 100000);
}

// Strafe jump: to the flag, stand still there, then strafe jump down the
// lane's middle and through the gate.
static void OLY_BotStrafeJump(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const olyPoint_t *start = &oly.station.start;
    const float *o = ent->client->ps.origin;
    float along, a = DEG2RAD(start->yaw), d;
    vec3_t ahead;

    if (oc->state == ATT_ARMED || oc->state == ATT_RUNNING) {
        along = (o[0] - start->origin[0]) * cos(a) + (o[1] - start->origin[1]) * sin(a) + OLY_BOT_SJ_AHEAD;
        ahead[0] = start->origin[0] + cos(a) * along;
        ahead[1] = start->origin[1] + sin(a) * along;
        OLY_BotStrafeKeys(ent, ucmd, yaw, OLY_AimYawTo(o, ahead), 100000);
        return;
    }
    // idle: to the flag and stand still there; past it after a try, back to the start
    d = OLY_Dist2D(o, start->origin);
    if (d > 512) {
        OLY_BotBackToStart(ent, oc);
    } else if (d > OLY_START_RADIUS / 2) {
        *yaw = OLY_AimYawTo(o, start->origin);
        ucmd->forwardmove = d > 96 ? 127 : 48;
    } else {
        *yaw = start->yaw;
    }
}

// Rocket high jump: standing still with sky above, jump and fire straight
// down at the feet; in the air nothing more. Under a roof it walks on first.
static void OLY_BotRocketHigh(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    vec3_t up;
    trace_t tr;

    if (oc->state == ATT_RUNNING || cl->ps.groundEntityNum == ENTITYNUM_NONE) {
        return;
    }
    VectorCopy(cl->ps.origin, up);
    up[2] += OLY_BOT_RJH_ROOM;
    trap_Trace(&tr, cl->ps.origin, ent->r.mins, ent->r.maxs, up, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    if (tr.fraction < 1.0f) {
        ucmd->forwardmove = 127;  // a roof: on along the view
        return;
    }
    if (cl->ps.weapon == WP_ROCKET_LAUNCHER && cl->ps.weaponstate == WEAPON_READY && cl->ps.weaponTime <= 0 &&
        VectorLength(cl->ps.velocity) < OLY_STILL_SPEED) {
        oc->botPitch = OLY_BOT_RJH_PITCH;
        ucmd->upmove = 127;
        ucmd->buttons |= BUTTON_ATTACK;
    }
    (void)yaw;
}

/*
==============================================================================
O-30, movement jumps: circle jump, ramp jump, trampolines, controlled fall
==============================================================================
*/

// The numbers are in docs/olympics/BACKLOG.md (O-30); the pure rules
// (OLY_CircleJumpStep, OLY_RampStep, OLY_PadStep, OLY_TrampolinePoints,
// OLY_DropLanding) in g_olympics_marks.h. The trampoline pads and the drop
// platforms are the station's gates: a point on top (standing height) and
// half the side as the width.
#define MJ_BACK_WAIT    2000   // after a try, ms standing still far from the start before going back to it
#define MJ_BACK_FAR     256.0f // ... far: this much away from the start, or 32 below it (the spawns are nearer)
#define MJ_TRAMP_AIR    10000  // trampolines: ms from the first pad to the landing, at most
#define MJ_DROP_STOP    5000   // drop: ms standing still on a dome that end the try there
#define MJ_DROP_TRY     60000  // drop: ms a try may take
#define MJ_PAD_MARGIN   48.0f  // trampolines: how far past a pad's side a touch still names that pad
#define OLY_BOT_DROP_SPEED 320.0f  // drop: the bot's run off each dome (the domes are set for it, O-59)

// What a movement jump keeps besides olyClient_t.
typedef struct {
    int prevPad;      // trampolines: the jump pad touched last frame (entity number, 0: none)
    int nextPad;      // trampolines: the pad due next (0 to the station's gates)
    int level;        // drop: the dome stood on (0: the top)
    int dropStart;    // drop: command time the fall from the top began (O-59: the clock)
} mjClient_t;

static mjClient_t mjClients[MAX_CLIENTS];

static mjClient_t *MJ_Client(const gentity_t *ent) {
    return &mjClients[ent - g_entities];
}

// After a try (or arriving anywhere), standing still away from the start
// for a moment takes the player back to it: the pits and the bottom of the
// tower are a long walk from the start. Returns qtrue when it did.
static qboolean MJ_BackToStart(gentity_t *ent, olyClient_t *oc) {
    const float *o = ent->client->ps.origin;

    if (oc->state != ATT_IDLE || !oc->stillSince || level.time - oc->stillSince < MJ_BACK_WAIT ||
        (OLY_Dist2D(o, oly.station.start.origin) <= MJ_BACK_FAR && o[2] > oly.station.start.origin[2] - 32)) {
        return qfalse;
    }
    ClientSpawn(ent);
    return qtrue;
}

// A mark: the landing flag (when there is a landing), a line for everyone.
static void MJ_Mark(gentity_t *ent, olyClient_t *oc, int score, const vec3_t landing, const char *extra) {
    char what[128];
    int flags;

    if (landing) {
        OLY_LandMark(oc, landing, oly.station.mark.yaw);
    }
    flags = OLY_Result(ent, oc, score);
    Com_sprintf(what, sizeof(what), "^3%s^7%s%s", OLY_FormatScore(oly.event->name, score), extra ? extra : "",
                (flags & OLYR_NEW_RECORD) ? "  ^2NEW RECORD" : (flags & OLYR_NEW_PB) ? "  ^2NEW PB" : "");
    OLY_AnnounceJump(ent, what, score, NULL);
}

// The landing of a circle jump or a ramp jump: past the line (the station's
// mark), inside the pit (its width either side), at landZ. One jump only.
static void MJ_Airborne(gentity_t *ent, olyClient_t *oc, qboolean onGround, float landZ, const char *before) {
    gclient_t *cl = ent->client;
    const olyPoint_t *line = &oly.station.mark;
    float dist = OLY_LineDist(line, cl->ps.origin);

    if (onGround) {
        if (dist <= 0) {
            OLY_JumpFoul(ent, oc, before, 0, qtrue);
        } else if (fabs(OLY_LineSide(line, cl->ps.origin)) > oly.station.width ||
                   fabs(cl->ps.origin[2] - landZ) > 1.0f) {
            OLY_JumpFoul(ent, oc, "landed outside the pit", dist, qtrue);
        } else {
            MJ_Mark(ent, oc, OLY_UnitsToScore(dist), cl->ps.origin, NULL);
        }
    } else if (oc->prevVelZ <= 0 && cl->ps.velocity[2] > 0) {
        OLY_JumpFoul(ent, oc, "one jump only: release jump before landing", dist, qtrue);
    } else if (level.time - oc->startTime > OLY_JUMP_AIR_TIME) {
        OLY_JumpFoul(ent, oc, "too long in the air", dist, qfalse);
    }
}

// Circle jump: stand still at the start flag (just behind the line, a wall
// behind), then one jump. The first time the player leaves the ground is
// the jump; it must be a jump, from behind the line, after at most
// OLY_CJ_RUNUP units of movement. The distance is from the line to the
// landing, in the pit at the take-off height.
static void MJ_CircleJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;

    switch (oc->state) {
    case ATT_IDLE:
        if (MJ_BackToStart(ent, oc)) {
            break;
        }
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            oc->runDist = 0;
            OLY_ClearLandMark(oc);
            OLY_CenterPrint(ent - g_entities, "Ready: one circle jump over the line\n(8 m of movement at most)");
        }
        break;
    case ATT_ARMED:
        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");
            break;
        }
        oc->runDist += OLY_Dist2D(cl->ps.origin, oc->prevOrigin);
        switch (OLY_CircleJumpStep(oc->runDist, OLY_LineDist(&oly.station.mark, cl->ps.origin), onGround,
                                   oc->wasOnGround, cl->ps.velocity[2])) {
        case OLY_CJ_STEPPED:
            OLY_JumpFoul(ent, oc, "stepped on the line", 0, qfalse);
            break;
        case OLY_CJ_LONG:
            OLY_Foul(ent, oc, "more than 8 m of run-up: stand still and try again");
            break;
        case OLY_CJ_NOJUMP:
            OLY_Foul(ent, oc, "you left the ground without jumping");
            break;
        case OLY_CJ_JUMP:
            oc->state = ATT_AIRBORNE;
            oc->startTime = oc->lastGroundTime;
            VectorCopy(oc->lastGroundOrigin, oc->takeoff);
            break;
        default:
            break;
        }
        break;
    case ATT_AIRBORNE:
        MJ_Airborne(ent, oc, onGround, oc->takeoff[2], "landed before the line");
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// Ramp jump: stand at the start flag, run up (hops are fine), up the ramp
// and off its top edge (the station's mark). The flight that goes past the
// edge must start on the ramp; the distance is from the edge to the landing
// in the pit below, at the runway's height.
static void MJ_RampJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;
    const olyPoint_t *edge = &oly.station.mark;
    float rise;

    switch (oc->state) {
    case ATT_IDLE:
        if (MJ_BackToStart(ent, oc)) {
            break;
        }
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            OLY_ClearLandMark(oc);
            OLY_CenterPrint(ent - g_entities, "Ready: run up the ramp and jump off its top edge");
        }
        break;
    case ATT_ARMED:
        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");
            break;
        }
        rise = (onGround ? cl->ps.origin[2] : oc->lastGroundOrigin[2]) - oly.station.start.origin[2];
        switch (OLY_RampStep(OLY_LineDist(edge, cl->ps.origin), onGround, rise,
                             fabs(OLY_LineSide(edge, cl->ps.origin)) > oly.station.width)) {
        case OLY_RAMP_JUMP:
            oc->state = ATT_AIRBORNE;
            oc->startTime = oc->lastGroundTime;
            VectorCopy(oc->lastGroundOrigin, oc->takeoff);
            break;
        case OLY_RAMP_NOTRAMP:
            OLY_JumpFoul(ent, oc, "take off from the ramp, not the runway", 0, qfalse);
            break;
        case OLY_RAMP_WIDE:
            OLY_JumpFoul(ent, oc, "go off the ramp's top edge, not beside it", 0, qfalse);
            break;
        case OLY_RAMP_AROUND:
            OLY_Foul(ent, oc, "go up the ramp, not round it");
            break;
        default:
            break;
        }
        break;
    case ATT_AIRBORNE:
        MJ_Airborne(ent, oc, onGround, oly.station.start.origin[2], "landed before the edge");
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// Trampolines: stand at the start flag and run onto the first pad. Each pad
// throws the player a little off the next one, so every hop needs steering
// in the air. Every pad in order, then the landing on the target (the
// station's mark): points by its distance to the centre. Touching the
// ground before, or a pad out of order, is a foul.
static void MJ_Trampoline(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;
    mjClient_t *mc = MJ_Client(ent);
    int padEnt = cl->ps.jumppad_ent;
    int numPads = oly.station.numGates;
    int pad = -1, step = 0;
    char why[64];

    if (padEnt && padEnt != mc->prevPad) {
        pad = OLY_PadUnder(oly.station.gates, numPads, cl->ps.origin, MJ_PAD_MARGIN);
        step = OLY_PadStep(pad, oc->state == ATT_RUNNING ? mc->nextPad : 0);
    }
    mc->prevPad = padEnt;

    switch (oc->state) {
    case ATT_IDLE:
        if (MJ_BackToStart(ent, oc)) {
            break;
        }
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            OLY_ClearLandMark(oc);
            OLY_CenterPrint(ent - g_entities, va("Ready: run onto the first pad\n%d pads, then the target", numPads));
        }
        break;
    case ATT_ARMED:
        if (OLY_BehindStart(ent)) {
            OLY_Foul(ent, oc, "back behind the start: stand at the start flag again");
        } else if (step > 0) {
            oc->state = ATT_RUNNING;
            oc->startTime = level.time;
            mc->nextPad = 1;
        } else if (step < 0) {
            OLY_Foul(ent, oc, "start on the first pad");
        }
        break;
    case ATT_RUNNING:
        if (step > 0) {
            mc->nextPad++;
            OLY_CenterPrint(ent - g_entities, mc->nextPad < numPads ? va("Pad %d of %d", mc->nextPad, numPads) :
                                                                       "Now the target!");
        } else if (step < 0) {
            Com_sprintf(why, sizeof(why), "skipped pad %d", mc->nextPad + 1);
            OLY_JumpFoul(ent, oc, why, 0, qtrue);
        } else if (onGround && !padEnt) {
            if (mc->nextPad < numPads) {
                Com_sprintf(why, sizeof(why), "missed pad %d", mc->nextPad + 1);
                OLY_JumpFoul(ent, oc, why, 0, qtrue);
            } else {
                float dist = OLY_Dist2D(cl->ps.origin, oly.station.mark.origin);
                int points = fabs(cl->ps.origin[2] - oly.station.mark.origin[2]) <= 2 ?
                             OLY_TrampolinePoints(dist) : 0;

                if (points > 0) {
                    Com_sprintf(why, sizeof(why), "  (%.1f m from the centre)", dist / OLY_UNITS_PER_METER);
                    MJ_Mark(ent, oc, points, cl->ps.origin, why);
                } else {
                    OLY_JumpFoul(ent, oc, "landed outside the rings", 0, qtrue);
                }
            }
        } else if (level.time - oc->startTime > MJ_TRAMP_AIR) {
            OLY_JumpFoul(ent, oc, "too long in the air", 0, qfalse);
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// Controlled fall: a try that ended before the bottom: no mark (O-59).
static void MJ_DropFoul(gentity_t *ent, olyClient_t *oc, const char *why) {
    mjClient_t *mc = MJ_Client(ent);
    char extra[128];

    Com_sprintf(extra, sizeof(extra), "^1No mark:^7 %s\n(%d of %d domes)", why, mc->level > 0 ? mc->level : 0,
                oly.station.numGates);
    OLY_CenterPrint(ent - g_entities, extra);
    Com_sprintf(extra, sizeof(extra), "^1foul^7 (%s, %d of %d domes)", why, mc->level > 0 ? mc->level : 0,
                oly.station.numGates);
    OLY_AnnounceJump(ent, extra, OLY_NO_SCORE, why);
    OLY_ResetAttempt(oc);
}

// Controlled fall: stand at the start flag on top of the tower and step off
// onto the dome below, then the next, down the tower. O-59: the mark is the
// time from stepping off the top to landing on the last dome; until then the
// levels were the mark, and every finisher got the same 8. The domes are the
// station's gates, top to bottom. Falls hurt here (the loadout): a landing
// that costs health, one anywhere but on the next dome (a landing on a
// dome's steep side slides off it), standing still too long or running out
// of time ends the try with no mark.
static void MJ_Drop(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;
    mjClient_t *mc = MJ_Client(ent);
    int n = oly.station.numGates, cmdTime = cl->ps.commandTime;
    qboolean hurt;
    char why[64];

    switch (oc->state) {
    case ATT_IDLE:
        if (MJ_BackToStart(ent, oc)) {
            break;
        }
        if (OLY_ReadyToArm(ent, oc)) {
            oc->state = ATT_ARMED;
            OLY_CenterPrint(ent - g_entities, "Ready: run off onto the dome below\nThe clock starts as you leave");
        }
        break;
    case ATT_ARMED:
        if (!onGround) {
            oc->state = ATT_RUNNING;
            oc->startTime = level.time;
            // the step off happened during this command: the clock starts where it began
            mc->dropStart = (oc->prevCmdTime > 0 && oc->prevCmdTime <= cmdTime) ? oc->prevCmdTime : cmdTime;
            mc->level = 0;
        }
        break;
    case ATT_RUNNING:
        // a fall that cost health during this try (not health dropping: with a
        // handicap it ticks down to the lower maximum on its own)
        hurt = cl->lasthurt_mod[0] == MOD_FALLING && cl->lasthurt_time[0] >= oc->startTime;
        if (onGround && !oc->wasOnGround) {
            switch (OLY_DropLanding(oly.station.gates, n, mc->level, cl->ps.origin, oly.station.start.origin[2])) {
            case OLY_DROP_NEXT:
                if (hurt) {
                    Com_sprintf(why, sizeof(why), "the landing on dome %d hurt you", mc->level + 1);
                    MJ_DropFoul(ent, oc, why);
                } else if (++mc->level >= n) {
                    MJ_Mark(ent, oc, cmdTime - mc->dropStart, NULL, NULL);
                } else {
                    OLY_CenterPrint(ent - g_entities, va("Dome %d of %d  ^3%.2f s", mc->level, n,
                                                         (cmdTime - mc->dropStart) / 1000.0f));
                }
                return;
            case OLY_DROP_SAME:
                if (hurt) {
                    MJ_DropFoul(ent, oc, "the landing hurt you");
                } else if (mc->level == 0) {
                    oc->state = ATT_ARMED;  // a hop on the top: not started yet
                }
                return;
            default:
                Com_sprintf(why, sizeof(why), "missed dome %d", mc->level + 1);
                MJ_DropFoul(ent, oc, why);
                return;
            }
        }
        if (hurt) {
            MJ_DropFoul(ent, oc, "the fall hurt you");
        } else if (onGround && oc->stillSince && level.time - oc->stillSince >= MJ_DROP_STOP) {
            MJ_DropFoul(ent, oc, "stopped");
        } else if (level.time - oc->startTime > MJ_DROP_TRY) {
            MJ_DropFoul(ent, oc, "time is up");
        }
        break;
    default:
        OLY_ResetAttempt(oc);
        break;
    }
}

// Bot pilots of the movement jumps: walk from a spawn to the start flag.
// Further away (in a pit, below the tower) stand still: MJ_BackToStart
// takes the bot back.
static void MJ_BotToStart(gentity_t *ent, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin;
    const float *s = oly.station.start.origin;
    float d = OLY_Dist2D(o, s);

    if (d > 24 && d <= MJ_BACK_FAR && fabs(o[2] - s[2]) < 32) {
        *yaw = OLY_AimYawTo(o, s);
        ucmd->forwardmove = 64;
    } else {
        *yaw = oly.station.start.yaw;
    }
}

// In the air: push toward aim, so the landing at height z comes down on it.
static void MJ_BotSteer(gentity_t *ent, const vec3_t aim, float z, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    float land[2], dx, dy;

    if (!OLY_LandingPoint(cl->ps.origin, cl->ps.velocity, z, cl->ps.gravity, land)) {
        return;
    }
    dx = aim[0] - land[0];
    dy = aim[1] - land[1];
    if (dx * dx + dy * dy > 8 * 8) {
        *yaw = (float)(atan2(dy, dx) * 180.0 / M_PI);
        ucmd->forwardmove = 127;
    }
}

// Circle jump and ramp jump: run straight down the station (no circle: a
// plain standing jump at the line, or a jump near the ramp's top) and jump
// just before the line or the edge, early by the bot's skill (at the circle
// jump's line by less: the start is only 2 m behind it).
static void MJ_BotJump(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const float *v = cl->ps.velocity;
    float frameSec = level.frametime > 0 ? level.frametime / 1000.0f : 0.05f;
    float speed = sqrt(v[0] * v[0] + v[1] * v[1]);
    qboolean onGround = cl->ps.groundEntityNum != ENTITYNUM_NONE;
    qboolean ramp = !strcmp(oly.event->name, "rampjump");

    if (oc->state != ATT_ARMED && oc->state != ATT_AIRBORNE) {
        oc->botDrawn = qfalse;
        MJ_BotToStart(ent, ucmd, yaw);
        return;
    }
    *yaw = oly.station.start.yaw;
    ucmd->forwardmove = 127;
    if (oc->state == ATT_ARMED && onGround &&
        (!ramp || cl->ps.origin[2] - oly.station.start.origin[2] >= OLY_RAMP_MIN_RISE) &&
        OLY_BotJumpNow(OLY_LineDist(&oly.station.mark, cl->ps.origin) +
                           OLY_BotErr(ent, oc, ramp ? OLY_BOT_JUMP_ERROR : 24.0f, qtrue),
                       speed, frameSec)) {
        ucmd->upmove = 127;
    }
}

// Trampolines: run onto the first pad, then steer each hop onto the next
// pad, and the last onto the target's centre.
static void MJ_BotTrampoline(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    mjClient_t *mc = MJ_Client(ent);
    vec3_t aim;

    switch (oc->state) {
    case ATT_ARMED:
        *yaw = oly.station.start.yaw;
        ucmd->forwardmove = 127;
        break;
    case ATT_RUNNING:
        if (mc->nextPad < oly.station.numGates) {
            VectorCopy(oly.station.gates[mc->nextPad].origin, aim);
            MJ_BotSteer(ent, aim, aim[2] + 16, ucmd, yaw);  // the pad's trigger takes the player 16 above it
        } else {
            VectorCopy(oly.station.mark.origin, aim);
            MJ_BotSteer(ent, aim, aim[2], ucmd, yaw);
        }
        break;
    default:
        MJ_BotToStart(ent, ucmd, yaw);
        break;
    }
}

// Controlled fall (O-59, the line jumpsim.c's drop mode flies): on a dome,
// run at the next dome's top at full speed, pushing toward the velocity that
// is missing (a landing's leftover speed turned or braked first, so it does
// not carry the bot off the cap's side); in the air, steer the fall onto
// that top. Never a jump.
static void MJ_BotDrop(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    mjClient_t *mc = MJ_Client(ent);
    const olyGate_t *next;
    int level = oc->state == ATT_RUNNING ? mc->level : 0;

    if ((oc->state != ATT_ARMED && oc->state != ATT_RUNNING) || level >= oly.station.numGates) {
        MJ_BotToStart(ent, ucmd, yaw);
        return;
    }
    next = &oly.station.gates[level];
    if (cl->ps.groundEntityNum != ENTITYNUM_NONE) {
        const float *o = cl->ps.origin, *v = cl->ps.velocity;
        float gx = next->origin[0] - o[0], gy = next->origin[1] - o[1], gd = sqrt(gx * gx + gy * gy);
        float wx = gd > 0.1f ? gx / gd * OLY_BOT_DROP_SPEED - v[0] : -v[0];
        float wy = gd > 0.1f ? gy / gd * OLY_BOT_DROP_SPEED - v[1] : -v[1];

        *yaw = wx * wx + wy * wy > 40 * 40 ? (float)(atan2(wy, wx) * 180.0 / M_PI) : OLY_AimYawTo(o, next->origin);
        ucmd->forwardmove = 127;
    } else {
        MJ_BotSteer(ent, next->origin, next->origin[2], ucmd, yaw);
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
     .rulesText = OLY_StrafeRules, .briefText = OLY_StrafeBrief, .bot = OLY_BotStrafe},
    {.name = "rjhigh", .category = "rocket", .title = "Rocket high jump",
     .brief = "One rocket from the ground; the highest point counts.",
     .rules = "One rocket from the ground. Highest point above take-off counts.", .version = 1,
     .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_ROCKET_LAUNCHER, .unit = "m",
     .frame = OLY_RocketHigh, .decimals = 2, .fired = OLY_RocketHighFired, .pushOk = OLY_RocketHighPush,
     .bot = OLY_BotRocketHigh},
    {.name = "strafejump", .category = "movement", .title = "Strafe jump",
     .brief = "From the flag, build speed; your gate speed counts.",
     .rules = "Stand at the start flag, then build speed and go through the gate. Your speed through the gate counts. "
              "Going back behind the start ends the attempt.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m/s",
     .frame = OLY_StrafeJump, .markName = "gate", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .bot = OLY_BotStrafeJump},
    {.name = "padjump", .category = "jump", .title = "Jump pad long jump",
     .brief = "Hit the jump pad, air strafe, land in the pit.",
     .rules = "Stand at the start flag, run onto the jump pad and air strafe as far as you can. The distance from "
              "the line to where you land counts. Land inside the pit.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m",
     .frame = OLY_LongJump, .markName = "line", .station = OLY_STATION_REQUIRED, .courseRules = qtrue,
     .decimals = 2, .bot = OLY_BotLongJump},
    // O-30, movement jumps
    {.name = "circlejump", .category = "jump", .title = "Circle jump",
     .brief = "From standing, one circle jump over the line.",
     .rules = "Stand still at the start flag, then one jump: the first time you leave the ground. Take off behind "
              "the line after at most 8 m of movement; the distance from the line to where you land counts. Land "
              "in the pit, at take-off height.",
     .howto = "Start side-on: forward+strafe, turn 90 degrees to the line, jump.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m",
     .frame = MJ_CircleJump, .markName = "line", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .bot = MJ_BotJump},
    {.name = "rampjump", .category = "jump", .title = "Ramp jump",
     .brief = "Run up the ramp, jump off its top edge, land in the pit.",
     .rules = "Stand at the start flag and run up (hops are fine), up the ramp and off its top edge. The flight "
              "must start on the ramp; the distance from the edge to where you land in the pit counts. Going "
              "round the ramp or past the side of its edge is a foul.",
     .howto = "Jump near the top of the ramp: with CPM the slope adds to the jump.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m",
     .frame = MJ_RampJump, .markName = "edge", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .bot = MJ_BotJump},
    {.name = "trampoline", .category = "jump", .title = "Trampolines",
     .brief = "Bounce from pad to pad, then land on the target's centre.",
     .rules = "Stand at the start flag and run onto the first pad. Each pad throws you a little off the next: "
              "steer in the air to land on all 5 in order. On the target, the middle ring scores 10 points, one "
              "less each ring out. Touching the ground before is a foul.",
     .howto = "In the air, hold a move key toward the pad: you drift that way.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "points",
     .frame = MJ_Trampoline, .markName = "target", .station = OLY_STATION_REQUIRED, .courseRules = qtrue,
     .decimals = 0, .bot = MJ_BotTrampoline},
    {.name = "drop", .category = "movement", .title = "Controlled fall",
     .brief = "Down the tower dome to dome against the clock, unhurt.",
     .rules = "From the start flag on the tower's top, run off onto the 8 domes below, one by one. Only a "
              "dome's yellow cap holds you; its sides slide you off. Falls hurt: the further from a top you land, "
              "the harder. A hurt landing or a missed dome ends the try. Time from the top to the last dome.",
     .howto = "Land near each top and keep running at the next one. Never jump.",
     .version = 2, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = MJ_Drop, .markName = "bottom", .station = OLY_STATION_REQUIRED, .decimals = 2,
     .bot = MJ_BotDrop, .loadout = {.fallDamage = qtrue}},
    OLY_EVENTS_END
};
