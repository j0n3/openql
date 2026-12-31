// Olympics, course events: time trial, sprint final, hurdles and the colour
// platforms; and O-29's: the 200 m run, the bunny hop curve, the slalom, the
// obstacle course and the two ice races. Each is a frame function, its bot
// pilot if any, and a line in olyEventsCourse[] at the end.

#include "g_olympics_local.h"

/*
==============================================================================
Events
==============================================================================
*/

// Time trial and hurdles: the generic timed course between the station's
// start and finish (g_oly_generic.c), with its gates if the station has any.
static void OLY_TimeTrial(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    OLY_CourseFrame(ent, oc);
}

// Sprint final: practice is a free time trial; in the heats the clock starts
// on GO for everyone and each player gets one run per heat.
static void OLY_Sprint(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    int cmdTime = ent->client->ps.commandTime;
    float frac;

    if (oly.phase == OLY_PHASE_PRACTICE) {
        OLY_TimeTrial(ent, oc, onGround, hspeed);
        return;
    }
    if (oc->state != ATT_RUNNING || !oly.hasStation) {
        return;
    }
    if (oc->startTime < 0) {
        // first move after GO: the clock starts where the frozen commands ended
        oc->startTime = (oc->prevCmdTime > 0 && oc->prevCmdTime <= cmdTime) ? oc->prevCmdTime : cmdTime;
        oc->prevCmdTime = oc->startTime;
    }
    if (OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, ent->client->ps.origin, &frac) ==
        CROSS_HIT) {
        int finish = oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac);

        OLY_RecordMark(ent, oc, finish - oc->startTime, qtrue);
        oc->state = ATT_DONE;
    }
}

// Platforms cleared before this point: earlier colours count in full.
static int OLY_PlatformScore(int series, int progress) {
    int s, n = progress;

    for (s = 0; s < series && s < oly.station.numSeries; s++) {
        n += oly.station.series[s].numPlats;
    }
    return n * 1000;
}

// Colour platforms: the player's colour is a row of platforms, each jump
// longer than the last. Landing on one counts it and every one before it;
// clearing the row unlocks the next colour. Liquid sends the player back to
// the start of their colour.
static void OLY_Platforms(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    const float *o = ent->client->ps.origin;
    const olySeries_t *se;
    int clientNum = ent - g_entities;
    int i;

    if (!oly.hasStation || oc->series >= oly.station.numSeries) {
        return;
    }
    se = &oly.station.series[oc->series];
    if (ent->waterlevel > 0) {
        if (oc->platProgress > 0) {
            OLY_CenterPrint(clientNum, va("^1Back to the start^7 (%d of %d)", oc->platProgress, se->numPlats));
        }
        ClientSpawn(ent);
        return;
    }
    if (!onGround) {
        return;
    }
    // a player's box is 32 wide: standing on the edge still counts
    for (i = se->numPlats - 1; i >= oc->platProgress; i--) {
        if (o[0] >= se->mins[i][0] - 16 && o[0] <= se->maxs[i][0] + 16 && o[1] >= se->mins[i][1] - 16 &&
            o[1] <= se->maxs[i][1] + 16 && o[2] >= se->maxs[i][2] && o[2] <= se->maxs[i][2] + 48) {
            break;
        }
    }
    if (i < oc->platProgress) {
        return;  // not on a platform ahead
    }
    {
        qboolean firstOfTry = (oc->platProgress == 0);  // a try of a colour is one attempt

        oc->platProgress = i + 1;
        OLY_RecordMark(ent, oc, OLY_PlatformScore(oc->series, oc->platProgress), firstOfTry);
    }
    if (oc->platProgress < se->numPlats) {
        return;
    }
    oc->series++;
    if (oc->series < oly.station.numSeries) {
        const char *next = oly.station.series[oc->series].name;

        OLY_CenterPrint(clientNum, va("^2Level %d cleared!^7\nLevel %d%s%s%s unlocked", oc->series, oc->series + 1,
                                      next[0] ? " (" : "", next, next[0] ? ")" : ""));
        ClientSpawn(ent);  // to the start of the next level
    } else {
        OLY_CenterPrint(clientNum, "^2Every level cleared!");
    }
}

/*
==============================================================================
O-29: run, bunny hop curve, slalom, obstacle course, ice races
==============================================================================
*/

// 200 m run: the timed course with its gates (lanes 1 to 4 round the bend),
// on foot only. A jump ends the run, and so does one in the start box.
static void OLY_Run(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    if (oc->state >= ATT_ARMED && OLY_RunJumped(onGround, ent->client->ps.velocity[2])) {
        OLY_Foul(ent, oc, "jumped: keep your feet on the ground");
        return;
    }
    OLY_CourseFrame(ent, oc);
}

// Slalom: whether the player touches a pole. A box a little wider than the
// player, from above step height up, finds anything solid beside them (the
// lane has nothing else to touch).
static qboolean OLY_TouchingPole(gentity_t *ent) {
    vec3_t mins, maxs;
    trace_t tr;

    VectorCopy(ent->r.mins, mins);
    VectorCopy(ent->r.maxs, maxs);
    mins[0] -= 2;
    mins[1] -= 2;
    maxs[0] += 2;
    maxs[1] += 2;
    mins[2] += 20;
    trap_Trace(&tr, ent->client->ps.origin, mins, maxs, ent->client->ps.origin, ent->s.number,
               MASK_PLAYERSOLID & ~CONTENTS_BODY);
    return tr.startsolid || tr.allsolid;
}

// Slalom: the timed course; each gate is the side of a pole to pass on
// (a miss adds .gatePenalty), and each touch of a pole adds 2 s.
static void OLY_Slalom(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    if (oc->state == ATT_RUNNING) {
        qboolean touching = OLY_TouchingPole(ent);

        if (OLY_TouchBegins(touching, oc->measure > 0)) {
            oc->counter++;
            oc->penalty += OLY_SLALOM_PENALTY;
            OLY_CenterPrint(ent - g_entities, va("^1Touched a pole^7: +%d.%d s", OLY_SLALOM_PENALTY / 1000,
                                                 OLY_SLALOM_PENALTY % 1000 / 100));
        }
        oc->measure = touching ? 1 : 0;
    }
    OLY_CourseFrame(ent, oc);
}

// Puts a player at a standing point, still, facing yaw: a teleport without
// the telefrag (another runner may be standing there).
static void OLY_MoveTo(gentity_t *ent, const vec3_t origin, float yaw) {
    gclient_t *cl = ent->client;
    vec3_t angles;

    trap_UnlinkEntity(ent);
    VectorCopy(origin, cl->ps.origin);
    cl->ps.origin[2] += 1;
    VectorClear(cl->ps.velocity);
    cl->ps.eFlags ^= EF_TELEPORT_BIT;
    VectorSet(angles, 0, yaw, 0);
    SetClientViewAngle(ent, angles);
    BG_PlayerStateToEntityState(&cl->ps, &ent->s, qtrue);
    VectorCopy(cl->ps.origin, ent->r.currentOrigin);
    HAX_Clear(ent);
    trap_LinkEntity(ent);
}

// Obstacle course: the timed course; its gates are the checkpoints. Standing
// below the last one passed (in the pit) is a fall: back to that checkpoint,
// still, and the clock runs on.
static void OLY_Obstacles(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    int cp = OLY_LastCheckpoint(oc->nextGate);

    if (oc->state == ATT_RUNNING && oly.hasStation && cp >= 0 && cp < oly.station.numGates &&
        OLY_FellOff(onGround, ent->client->ps.origin[2], oly.station.gates[cp].origin[2])) {
        oc->counter++;
        OLY_MoveTo(ent, oly.station.gates[cp].origin, oly.station.gates[cp].yaw);
        OLY_CenterPrint(ent - g_entities, va("^1Fell off^7: back to checkpoint %d", cp + 1));
        return;
    }
    OLY_CourseFrame(ent, oc);
}

// O-57, bobsleigh: the timed chute; its gates are the checkpoints. Into the
// lava (a hole in the ice) is back to the last checkpoint passed (the start
// line before the first), pushed off down the chute at OLY_BOB_RESTART so
// the ice carries the rider on, and the clock runs on. Out of a run the lava
// is a respawn.
static void OLY_Bobsleigh(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;
    int cp = OLY_LastCheckpoint(oc->nextGate);

    if (ent->waterlevel > 0 && oly.hasStation) {
        qboolean atGate = cp >= 0 && cp < oly.station.numGates;
        const float *origin = atGate ? oly.station.gates[cp].origin : oly.station.start.origin;
        float yaw = atGate ? oly.station.gates[cp].yaw : oly.station.start.yaw;

        if (oc->state != ATT_RUNNING) {
            ClientSpawn(ent);
            return;
        }
        oc->counter++;
        OLY_MoveTo(ent, origin, yaw);
        cl->ps.velocity[0] = cos(DEG2RAD(yaw)) * OLY_BOB_RESTART;
        cl->ps.velocity[1] = sin(DEG2RAD(yaw)) * OLY_BOB_RESTART;
        ent->waterlevel = 0;
        ent->watertype = 0;
        OLY_CenterPrint(ent - g_entities, cp >= 0 ? va("^1Into the lava^7: back to checkpoint %d", cp + 1)
                                                  : "^1Into the lava^7: back to the start");
        return;
    }
    OLY_CourseFrame(ent, oc);
}

/*
==============================================================================
Bot pilots
==============================================================================
*/

// Hurdles: the next hurdle ahead, as the distance to its centre (0: none
// within range). A box like the player's, from above step height up, finds
// whatever a run cannot step over.
static float OLY_BotHurdleAhead(gentity_t *ent, float yaw, float range) {
    const float *o = ent->client->ps.origin;
    vec3_t dir, end, mins;
    trace_t tr;

    VectorSet(dir, cos(DEG2RAD(yaw)), sin(DEG2RAD(yaw)), 0);
    VectorCopy(ent->r.mins, mins);
    mins[2] += 19;
    VectorMA(o, range, dir, end);
    trap_Trace(&tr, o, mins, ent->r.maxs, end, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    if (tr.startsolid || tr.allsolid || tr.fraction == 1.0f) {
        return 0;
    }
    return tr.fraction * range + ent->r.maxs[0] + 3;  // box front to centre, and half a hurdle bar
}

// Hurdles, on the run: jump each hurdle so the top of the jump is over it.
static void OLY_BotHurdles(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float yaw) {
    const float *v = ent->client->ps.velocity;
    float frameSec = level.frametime > 0 ? level.frametime / 1000.0f : 0.05f;
    float dist;

    if (ent->client->ps.groundEntityNum == ENTITYNUM_NONE) {
        oc->botDrawn = qfalse;  // in the air: the next hurdle draws its own error
        return;
    }
    dist = OLY_BotHurdleAhead(ent, yaw, 400);
    if (dist > 0 && OLY_BotHurdleJumpNow(dist + OLY_BotErr(ent, oc, OLY_BOT_HURDLE_ERROR, qfalse),
                                         sqrt(v[0] * v[0] + v[1] * v[1]), frameSec, OLY_BOT_JUMP_VEL,
                                         ent->client->ps.gravity)) {
        ucmd->upmove = 127;
    }
}

// Time trial and sprint: from behind the start, run through the finish. In
// the heats the bot is held like everyone and runs from GO.
static void OLY_BotRun(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    *yaw = oly.station.start.yaw;
    if (oly.event->format == OLY_FMT_HEATS && oly.phase == OLY_PHASE_ACTIVE) {
        if (oc->state == ATT_RUNNING) {
            ucmd->forwardmove = 127;
        }
        return;
    }
    if (oc->state == ATT_RUNNING) {
        ucmd->forwardmove = 127;
        if (!strcmp(oly.event->name, "hurdles")) {
            OLY_BotHurdles(ent, oc, ucmd, *yaw);
        }
    } else if (OLY_LineDist(&oly.station.start, ent->client->ps.origin) < 0) {
        // in the start box: stand until the run is armed (O-24), then go
        if (oc->botRun || oc->state == ATT_ARMED) {
            oc->botRun = qtrue;
            ucmd->forwardmove = 127;
        }
        if (oc->botRun && oc->state == ATT_IDLE) {
            oc->botRun = qfalse;  // disarmed: stand again
        }
    } else {
        // past the start and not timed: finished, fouled or wide of the line
        oc->botRun = qfalse;
        OLY_BotBackToStart(ent, oc);
    }
}

// O-29 courses with gates: as the time trial, and on the run the bot heads
// for the next gate's centre, then the finish. It never jumps (the 200 m
// fouls a jump) and needs no technique: a slow but valid time.
static void OLY_BotCourse(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *to;

    OLY_BotRun(ent, oc, ucmd, yaw);
    if (oc->state != ATT_RUNNING || !oly.hasStation) {
        return;
    }
    to = oc->nextGate < oly.station.numGates ? oly.station.gates[oc->nextGate].origin : oly.station.mark.origin;
    *yaw = RAD2DEG(atan2(to[1] - o[1], to[0] - o[0]));
}

/*
==============================================================================
O-44: the slide lap
==============================================================================
*/

#define OLY_SLIDE_ACCEL       4.0f   // O-44b: the slide floor's accel (pmove_SlickAccel; slick is 1)
#define OLY_SLIDE_ACCEL_SPEED 2000   // ... up to this speed (pmove_SlickAccelSpeed); keys have both
#define OLY_BOT_SLIDE_SPEED 1100.0f  // the lap bot strafes up to this speed: it can still turn round the bends
#define OLY_BOT_SLIDE_AHEAD  768.0f  // this close to its next gate, the bot already heads for the one after
#define OLY_BOT_SLIDE_MAT    512.0f  // behind the start box, this far (the run-off): walk back into the box

// The slide lap's bot, on the run: the floor is slick, with no friction,
// and (O-44b) accelerates OLY_SLIDE_ACCEL times as hard as the air, the same
// under VQ3 and CPM, so running straight at a gate would leave the speed at
// 320 and every sideways drift in place. Instead the bot strafes as it slides: it
// wishes at an angle to its velocity, on the side of the way it wants to go
// (the next gate, or the one after when close), as a player strafes on a
// slick floor. Up to OLY_BOT_SLIDE_SPEED the angle gains speed; past it the
// bot only turns. It never jumps.
static void OLY_BotSlideSteer(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *v = ent->client->ps.velocity;
    const float *to;
    float speed = sqrt(v[0] * v[0] + v[1] * v[1]), want, err;
    int k = oc->nextGate;

    if (k < oly.station.numGates) {
        const float *g = oly.station.gates[k].origin;

        if ((g[0] - o[0]) * (g[0] - o[0]) + (g[1] - o[1]) * (g[1] - o[1]) <
            OLY_BOT_SLIDE_AHEAD * OLY_BOT_SLIDE_AHEAD) {
            k++;
        }
    }
    to = k < oly.station.numGates ? oly.station.gates[k].origin : oly.station.mark.origin;
    want = RAD2DEG(atan2(to[1] - o[1], to[0] - o[0]));
    ucmd->forwardmove = 127;
    if (speed < 280.0f) {
        *yaw = want;  // off the start: run at it
        return;
    }
    err = AngleNormalize180(want - RAD2DEG(atan2(v[1], v[0])));
    *yaw = RAD2DEG(atan2(v[1], v[0])) +
           (err >= 0 ? 1 : -1) * OLY_SlickStrafeAngle(speed, ent->client->ps.speed, OLY_BOT_SLIDE_SPEED);
}

// The slide lap's bot: armed standing in the start box like the time
// trial's, then the strafing run round the gates. After a lap it walks back
// from the run-off into the box and goes again; stopped anywhere else (a
// run that ended early) it brakes to a stand and goes back to the start.
// Not running, within mat units behind the start line: into the box,
// stand until armed, then go. qfalse elsewhere.
static qboolean OLY_BotStartBox(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw, float mat) {
    const float *o = ent->client->ps.origin;
    const olyPoint_t *start = &oly.station.start;
    float dist = OLY_LineDist(start, o);

    if (dist < 0 && dist > -(OLY_StartBack() + mat) && fabs(OLY_LineSide(start, o)) <= oly.station.width) {
        // on the concrete: into the box, stand until armed, then go
        *yaw = start->yaw;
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
        return qtrue;
    }
    return qfalse;
}

static void OLY_BotSlideLap(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *v = ent->client->ps.velocity;
    float speed = sqrt(v[0] * v[0] + v[1] * v[1]);

    if (oc->state == ATT_RUNNING) {
        OLY_BotSlideSteer(ent, oc, ucmd, yaw);
        return;
    }
    if (OLY_BotStartBox(ent, oc, ucmd, yaw, OLY_BOT_SLIDE_MAT)) {
        return;
    }
    // on the slick floor and not timed: brake (wish against the velocity, as
    // much as this frame can take off), then back to the start once still
    oc->botRun = qfalse;
    if (speed > 1.0f) {
        float frameSec = level.frametime > 0 ? level.frametime / 1000.0f : 0.05f;

        // O-44b: the slide floor takes OLY_SLIDE_ACCEL times a slick step off (bg_pmove.c pm_slickAccel)
        float accel = speed < OLY_SLIDE_ACCEL_SPEED ? OLY_SLIDE_ACCEL : 1.0f;

        *yaw = RAD2DEG(atan2(-v[1], -v[0]));
        ucmd->forwardmove = OLY_SlickBrakeMove(speed, frameSec, ent->client->ps.speed * accel);
    }
    OLY_BotBackToStart(ent, oc);
}

/*
==============================================================================
O-57: the bobsleigh
==============================================================================
*/

#define OLY_BOT_BOB_SPEED 1100.0f  // the bobsleigh bot strafes for speed up to this, then only steers

// The bobsleigh's bot: armed standing in the tower's start box, then down
// the chute along the station's path (the chute's line, round the holes and
// bumps): it aims a little ahead on the path and steers its sideways drift
// back to it (OLY_BobWishYaw), strafing for speed on the line up to
// OLY_BOT_BOB_SPEED. After the run (the run-off has grip) it stands and goes
// back to the start. Numbers from misc/olympics/stadium/bobsim.c.
static void OLY_BotBobsleigh(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *v = ent->client->ps.velocity;
    float speed = sqrt(v[0] * v[0] + v[1] * v[1]), aim[3], dir[2], side = 0, sideVel = 0, aimYaw;
    int forward;

    if (oc->state != ATT_RUNNING || !oly.hasStation) {
        if (!oly.hasStation || !OLY_BotStartBox(ent, oc, ucmd, yaw, 64)) {
            oc->botRun = qfalse;
            OLY_BotBackToStart(ent, oc);
        }
        return;
    }
    if (OLY_PathAim((const float(*)[3])oly.station.path, oly.station.numPath, o, OLY_BobLookahead(speed), aim) < 0) {
        VectorCopy(oly.station.mark.origin, aim);
    }
    aimYaw = RAD2DEG(atan2(aim[1] - o[1], aim[0] - o[0]));
    OLY_PathBeside((const float(*)[3])oly.station.path, oly.station.numPath, o, v, dir, &side, &sideVel);
    *yaw = OLY_BobWishYaw(RAD2DEG(atan2(v[1], v[0])), aimYaw, speed, side, sideVel, ent->client->ps.speed,
                          OLY_BOT_BOB_SPEED, &forward);
    ucmd->forwardmove = forward;
}

/*
==============================================================================
O-51: colour platforms, obstacle course and ice circuit
==============================================================================
*/

#define OLY_BOT_PLAT_EDGE   10.0f  // platforms: no floor this far ahead of the feet is the edge: jump
#define OLY_BOT_PLAT_HOP   300.0f  // ... on landing at least this fast, jump at once (a bunny hop)
#define OLY_BOT_PLAT_SLACK  12.0f  // ... a landing this close to its aim is good enough: no keys
#define OLY_BOT_OBS_AHEAD  192.0f  // obstacles: steer for the lane's middle this far ahead
#define OLY_BOT_OBS_STEP    96.0f  // ... a step face this close to the box: jump onto it
#define OLY_BOT_OBS_ROOF    48.0f  // ... a roof this close, or over the head: crouch
#define OLY_BOT_OBS_STAND   32.0f  // a standing player's box top (a crouching one's is 16)
#define OLY_BOT_ICE_SPEED  300.0f  // ice circuit: the slide toward the next gate, at most this fast
#define OLY_BOT_ICE_SLOW   200.0f  // ... and at least this fast however close it is
#define OLY_BOT_ICE_STILL   10.0f  // ... off the start mat, slower than this is still

// The frame's length in seconds.
static float OLY_BotFrameSec(void) {
    return level.frametime > 0 ? level.frametime / 1000.0f : 0.05f;
}

// Whether there is floor under the point dist along yaw from p, down to
// drop below the feet (p is a standing origin).
static qboolean OLY_BotFloorAt(gentity_t *ent, const float *p, float yaw, float dist, float drop) {
    vec3_t start, end;
    trace_t tr;

    VectorSet(start, p[0] + dist * cos(DEG2RAD(yaw)), p[1] + dist * sin(DEG2RAD(yaw)), p[2]);
    VectorSet(end, start[0], start[1], p[2] + ent->r.mins[2] - drop);
    trap_Trace(&tr, start, NULL, NULL, end, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    return tr.fraction < 1.0f && !tr.startsolid;
}

// How far along yaw a player's box, cut to the band lo..hi over the feet, is
// free (range at most; 0 when it starts in something).
static float OLY_BotBandAhead(gentity_t *ent, float yaw, float range, float lo, float hi) {
    const float *o = ent->client->ps.origin;
    vec3_t dir, end, mins, maxs;
    trace_t tr;

    VectorSet(dir, cos(DEG2RAD(yaw)), sin(DEG2RAD(yaw)), 0);
    VectorSet(mins, ent->r.mins[0], ent->r.mins[1], ent->r.mins[2] + lo);
    VectorSet(maxs, ent->r.maxs[0], ent->r.maxs[1], ent->r.mins[2] + hi);
    VectorMA(o, range, dir, end);
    trap_Trace(&tr, o, mins, maxs, end, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    return tr.startsolid ? 0 : tr.fraction * range;
}

// Colour platforms: bunny hops from platform to platform. On the ledge (or
// slow) the bot runs at the next platform and jumps at the edge; landing
// fast on a platform, it jumps again at once. In the air it steers where it will come
// down: short of the next platform it strafes for speed, long it brakes
// (wishes against its velocity), close enough it lets go, and sideways it
// keeps to the platform's middle.
static void OLY_BotPlatforms(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    gclient_t *cl = ent->client;
    const float *o = cl->ps.origin, *v = cl->ps.velocity;
    const olySeries_t *se;
    float cx, cy, half, top, speed = sqrt(v[0] * v[0] + v[1] * v[1]), dir[2], aim, along, land[2];
    qboolean onGround = cl->ps.groundEntityNum != ENTITYNUM_NONE;
    int next;

    if (!oly.hasStation || oc->series >= oly.station.numSeries) {
        return;  // every level cleared: stand
    }
    se = &oly.station.series[oc->series];
    next = oc->platProgress < se->numPlats ? oc->platProgress : se->numPlats - 1;
    cx = (se->mins[next][0] + se->maxs[next][0]) / 2;
    cy = (se->mins[next][1] + se->maxs[next][1]) / 2;
    half = (se->maxs[next][0] - se->mins[next][0]) / 2;
    top = se->maxs[next][2] - ent->r.mins[2];  // a standing origin's height on it
    dir[0] = cos(DEG2RAD(se->start.yaw));
    dir[1] = sin(DEG2RAD(se->start.yaw));
    *yaw = RAD2DEG(atan2(cy - o[1], cx - o[0]));
    if (onGround) {
        ucmd->forwardmove = 127;
        if ((oc->platProgress > 0 && speed >= OLY_BOT_PLAT_HOP) ||
            !OLY_BotFloorAt(ent, o, se->start.yaw, OLY_BOT_PLAT_EDGE, 32)) {
            ucmd->upmove = 127;
        }
        return;
    }
    if (!OLY_LandingPoint(o, v, top, cl->ps.gravity, land)) {
        return;  // already below it: the lava
    }
    // aim past the middle (the next hop is shorter from there), well inside the far edge
    aim = (cx - o[0]) * dir[0] + (cy - o[1]) * dir[1] + half / 2;
    along = (land[0] - o[0]) * dir[0] + (land[1] - o[1]) * dir[1];
    if (along < aim - OLY_BOT_PLAT_SLACK) {
        olyBotKeys_t k;
        float aimYaw = RAD2DEG(atan2(cy + dir[1] * half / 2 - o[1], cx + dir[0] * half / 2 - o[0]));

        OLY_BotStrafeHop(v, qfalse, aimYaw, 100000.0f, cl->ps.speed, OLY_BotFrameSec(),
                         level.time / (level.frametime > 0 ? level.frametime : 50), &k);
        ucmd->forwardmove = k.forward;
        ucmd->rightmove = k.right;
        *yaw = k.yaw;
        return;
    }
    // facing along the lane: back brakes, the side keys keep to the middle
    *yaw = se->start.yaw;
    if (along > aim + OLY_BOT_PLAT_SLACK) {
        ucmd->forwardmove = -127;
    }
    {
        float off = (land[0] - cx) * -dir[1] + (land[1] - cy) * dir[0];  // to the left of the middle

        if (fabs(off) > OLY_BOT_PLAT_SLACK) {
            ucmd->rightmove = off > 0 ? 127 : -127;
        }
    }
}

// Obstacle course: from the start box like the time trial, along the lane's
// middle (the beam is there). On the ground it jumps at a step face close
// ahead (a box low over the feet hits it) and where the floor ends ahead on
// the middle line (a gap); it crouches under a low roof ahead or overhead
// (the tunnel). A fall puts it back on a checkpoint and it runs on.
static void OLY_BotObstacles(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const olyPoint_t *start = &oly.station.start;
    const float *o = ent->client->ps.origin;
    float along, lineYaw = start->yaw, d;
    vec3_t dir, to, mid, mins, maxs;
    trace_t tr;

    OLY_BotRun(ent, oc, ucmd, yaw);
    if (oc->state != ATT_RUNNING || !oly.hasStation) {
        return;
    }
    OLY_PointDir(start, dir);
    along = OLY_LineDist(start, o);
    VectorMA(start->origin, along + OLY_BOT_OBS_AHEAD, dir, to);
    *yaw = RAD2DEG(atan2(to[1] - o[1], to[0] - o[0]));
    ucmd->forwardmove = 127;
    // a standing box here: under a roof it does not fit
    VectorSet(mins, ent->r.mins[0], ent->r.mins[1], ent->r.mins[2]);
    VectorSet(maxs, ent->r.maxs[0], ent->r.maxs[1], OLY_BOT_OBS_STAND);
    trap_Trace(&tr, o, mins, maxs, o, ent->s.number, MASK_PLAYERSOLID & ~CONTENTS_BODY);
    if (tr.startsolid || tr.allsolid ||
        OLY_BotBandAhead(ent, lineYaw, OLY_BOT_OBS_ROOF, OLY_BOT_OBS_STAND - ent->r.mins[2] - 12,
                         OLY_BOT_OBS_STAND - ent->r.mins[2]) < OLY_BOT_OBS_ROOF) {
        ucmd->upmove = -127;
        return;
    }
    if (ent->client->ps.groundEntityNum == ENTITYNUM_NONE) {
        return;
    }
    // the middle line's floor just ahead
    VectorMA(start->origin, along, dir, mid);
    mid[2] = o[2];
    d = OLY_BotBandAhead(ent, lineYaw, OLY_BOT_OBS_STEP, 19, OLY_BOT_OBS_STAND - ent->r.mins[2] - 12);
    if (d < OLY_BOT_OBS_STEP || !OLY_BotFloorAt(ent, mid, lineYaw, OLY_BOT_PLAT_EDGE, 32)) {
        ucmd->upmove = 127;
    }
}

// Ice circuit: from the start mat like the time trial, then it slides for
// the next gate's middle (the finish after the last). Ice has no grip and
// pushes as the air does, so the bot wishes along the difference between
// the velocity it has and the one it wants (that way, OLY_BOT_ICE_SPEED, a
// little slower close to it): it turns as early as the ice lets it. Off the
// mat and not timed it brakes to a stand, then goes back to the start.
static void OLY_BotIceCircuit(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *v = ent->client->ps.velocity, *to;
    float want[2] = {0, 0}, dx, dy, dist, speed;

    if (oc->state != ATT_RUNNING) {
        if (oly.hasStation && OLY_LineDist(&oly.station.start, o) >= 0 &&
            v[0] * v[0] + v[1] * v[1] > OLY_BOT_ICE_STILL * OLY_BOT_ICE_STILL) {
            ucmd->forwardmove = OLY_BotSlickSteer(v, want, ent->client->ps.speed, OLY_BotFrameSec(), yaw);
            return;
        }
        OLY_BotRun(ent, oc, ucmd, yaw);
        return;
    }
    if (!oly.hasStation) {
        return;
    }
    to = oc->nextGate < oly.station.numGates ? oly.station.gates[oc->nextGate].origin : oly.station.mark.origin;
    dx = to[0] - o[0];
    dy = to[1] - o[1];
    dist = sqrt(dx * dx + dy * dy);
    if (dist < 1.0f) {
        return;
    }
    speed = dist < OLY_BOT_ICE_SLOW ? OLY_BOT_ICE_SLOW : (dist > OLY_BOT_ICE_SPEED ? OLY_BOT_ICE_SPEED : dist);
    want[0] = dx / dist * speed;
    want[1] = dy / dist * speed;
    *yaw = RAD2DEG(atan2(dy, dx));
    ucmd->forwardmove = OLY_BotSlickSteer(v, want, ent->client->ps.speed, OLY_BotFrameSec(), yaw);
}

/*
==============================================================================
Rules and briefs that depend on the round
==============================================================================
*/

static const char *OLY_TimeTrialRules(const olyEvent_t *ev) {
    return oly.useRaceCourse ? "Run the map's race course: start to finish, as fast as you can." : ev->rules;
}

static const char *OLY_TimeTrialBrief(const olyEvent_t *ev) {
    return oly.useRaceCourse ? "Run the map's race course as fast as you can." : ev->brief;
}

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsCourse[] = {
    {.name = "timetrial", .category = "course", .title = "Time trial",
     .brief = "From the start box to the finish line, as fast as you can.",
     .rules = "Stand still in the start box behind the line, then cross it and reach the finish as fast as you can.",
     .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_TimeTrial,
     .markName = "finish", .station = OLY_STATION_COURSE, .courseRules = qtrue, .decimals = 3, .spawnBack = 48,
     .bot = OLY_BotRun, .rulesText = OLY_TimeTrialRules, .briefText = OLY_TimeTrialBrief},
    {.name = "sprint", .category = "course", .title = "Sprint final",
     .brief = "All start on GO; your best time to the finish counts.",
     .rules = "%d heats. Everyone starts together on GO; your best time to the finish counts.", .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_Sprint,
     .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .format = OLY_FMT_HEATS, .heats = 3,
     .heatTime = 20, .stationName = "timetrial", .spawnBack = 48, .bot = OLY_BotRun},
    {.name = "platforms", .category = "jump", .title = "Colour platforms",
     .brief = "Clear each colour's platforms; lava sends you back.",
     .rules = "No weapons. Each level is a colour with its platforms, each jump longer than the last: clear a level "
              "to unlock the next. The lava sends you back to the start of your level.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "platforms",
     .frame = OLY_Platforms, .station = OLY_STATION_SERIES, .courseRules = qtrue, .decimals = 0,
     .bot = OLY_BotPlatforms},
    {.name = "hurdles", .category = "course", .title = "100 m hurdles",
     .brief = "Clear the hurdles and reach the finish, fast.",
     .rules = "Stand still in the start box behind the line, then clear the hurdles and reach the finish as fast as "
              "you can.",
     .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_TimeTrial,
     .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .spawnBack = 48, .bot = OLY_BotRun},
    // O-29: numbers in docs/olympics/BACKLOG.md (O-29), venues in circuit.py and rink.py
    {.name = "run", .category = "course", .title = "200 m run",
     .brief = "Round the bend in lanes 1 to 4, then the straight; no jumps.",
     .rules = "Stand still in the start box on the east bend, then run round the bend in lanes 1 to 4 and down "
              "the north straight to the finish. Feet on the ground: a jump is a foul, and so is leaving lanes "
              "1 to 4 (a missed gate). Time counts.",
     .howto = "Hug the inside of lane 1 round the bend: it is the shortest way.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_Run, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .spawnBack = 48,
     .bot = OLY_BotCourse},
    {.name = "bhopcurve", .category = "course", .title = "Bunny hop curve",
     .brief = "An S of three lanes and two bends; any technique goes.",
     .rules = "Stand still in the start box, then go up the first lane, round the north bend, down the middle "
              "lane, round the south bend and up the last lane to the finish. Any movement goes: strafe jumps, "
              "bunny hops. Each bend has 5 gates: missing one is a foul. Time counts.",
     .howto = "Keep jumping through the bends and turn with the mouse while you strafe.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_TimeTrial, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 180, .bot = OLY_BotCourse},
    {.name = "slalom", .category = "course", .title = "Slalom",
     .brief = "Pass each pole on its white line's side; a miss or touch: +2 s.",
     .rules = "Stand still in the start box, then pass the 10 poles, each on the side of its white line (the "
              "first on your left, then the right, and so on), and cross the finish. A pole passed on the wrong "
              "side adds 2 s, and so does each touch of a pole. Time counts.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_Slalom, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .spawnBack = 48,
     .gatePenalty = OLY_SLALOM_PENALTY, .bot = OLY_BotCourse},
    {.name = "obstacles", .category = "course", .title = "Obstacle course",
     .brief = "Steps, gaps, beam, low tunnel; a fall sends you back.",
     .rules = "Stand still in the start box, then jump up the steps, jump the three gaps, cross the beam, crouch "
              "through the tunnel and reach the finish. Fall off and you go back to the last checkpoint, and "
              "the clock runs on. Time counts.",
     .howto = "Hold crouch in the tunnel: standing up you do not fit.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_Obstacles, .markName = "finish", .station = OLY_STATION_REQUIRED, .courseRules = qtrue,
     .decimals = 3, .spawnBack = 48, .roundTime = 180, .bot = OLY_BotObstacles},
    {.name = "iceline", .category = "course", .title = "100 m on ice",
     .brief = "100 m straight on slippery ice, from a standing start.",
     .rules = "Stand still on the start mat, then cross the line and go 100 m down the ice to the finish. "
              "Anything goes: run, strafe or jump. Ice has no grip: you speed up and turn slowly, and you do "
              "not stop by yourself. Time counts.",
     .howto = "On ice strafing works as in the air: strafe left and right to speed up.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_TimeTrial, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .bot = OLY_BotCourse},
    {.name = "icecircuit", .category = "course", .title = "Ice circuit",
     .brief = "Three lanes, two hairpins on ice; a missed gate is a foul.",
     .rules = "Stand still on the start mat, then go up the first lane, round the hairpin, down the middle "
              "lane, round the second hairpin and up the last lane to the finish. Missing a gate is a foul. "
              "Time counts.",
     .howto = "Turn early: on ice you turn slowly. A board can turn you too.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_TimeTrial, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 180, .bot = OLY_BotIceCircuit},
    // O-44: venue in misc/olympics/stadium/venues/slide.py, numbers in docs/olympics/BACKLOG.md (O-44, O-44b)
    // O-44b: a slide floor, not ice: on the slick track strafing accelerates 4 times as hard (pmove_SlickAccel)
    // up to 2000 u/s, then as on any slick floor; version 2, so the slow slick's records start again
    {.name = "slidelap", .category = "course", .title = "Slide lap",
     .brief = "Round the stadium; strafe on the slide floor to gain speed.",
     .rules = "Stand still in the start box, then slide once round the stadium through every checkpoint to the "
              "finish. The slide floor is slippery but fast: strafe on it and you gain speed quickly, no jumping "
              "needed. Back over the start voids the run; a missed checkpoint is a foul. Time counts.",
     .howto = "Holding forward alone does nothing: strafe, mouse and A/D together.",
     .version = 2, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_TimeTrial, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 240, .lap = qtrue, .bot = OLY_BotSlideLap,
     .slickAccel = OLY_SLIDE_ACCEL, .slickAccelSpeed = OLY_SLIDE_ACCEL_SPEED},
    // O-57: venue in misc/olympics/stadium/venues/bobsleigh.py, numbers in docs/olympics/BACKLOG.md (O-57).
    // A lap: the chute winds west of its start tower, behind the start line, before the finish.
    {.name = "bobsleigh", .category = "course", .title = "Bobsleigh",
     .brief = "Down the ice chute from the tower; dodge the holes and bumps.",
     .rules = "Stand still in the start box, then slide down the ice chute through every "
              "checkpoint to the finish. Into a lava hole: back to the last checkpoint, the clock runs on. A "
              "missed checkpoint is a foul. Time counts.",
     .howto = "Steer with A and D: on ice you turn slowly. Strafe to go faster.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_Bobsleigh, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .spawnBack = 48, .roundTime = 180, .lap = qtrue, .bot = OLY_BotBobsleigh},
    OLY_EVENTS_END
};
