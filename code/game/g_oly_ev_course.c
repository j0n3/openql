// Olympics, course events: time trial, sprint final, hurdles and the colour
// platforms. New course events (O-29) go here too: their frame function,
// their bot pilot if any, and a line in olyEventsCourse[] at the end.

#include "g_olympics_local.h"

/*
==============================================================================
Events
==============================================================================
*/

// Time trial between a station's start and finish lines. A run is armed
// standing still in the start box (O-24: at most the station's "back" behind
// the start line, within its width), and the clock starts on the way out of
// the box over the line: no flying start from further back. Leaving the box
// any other way, or coming back behind the start line during a run, disarms.
// Times come from the client's command clock, interpolated to the moment
// each line was crossed. On a map's race course the race points time it
// instead (OLY_RaceFinished).
static void OLY_TimeTrial(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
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
        } else if (!inBox) {
            oc->state = ATT_IDLE;
            oc->hinted = qfalse;
            OLY_CenterPrint(clientNum, "Out of the start box\nStand still in it to start again");
        }
        break;
    case ATT_RUNNING:
        if (OLY_LineDist(start, origin) < 0) {
            // back behind the start line: the run is off, arm again in the box
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(clientNum, "Back behind the start\nStand still in the start box to go again");
        } else if (OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, origin, &frac) == CROSS_HIT) {
            int finish = oc->prevCmdTime + (int)((cmdTime - oc->prevCmdTime) * frac);

            OLY_Result(ent, oc, finish - oc->startTime);  // thousandths of a second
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
     .frame = OLY_Platforms, .station = OLY_STATION_SERIES, .courseRules = qtrue, .decimals = 0},
    {.name = "hurdles", .category = "course", .title = "100 m hurdles",
     .brief = "Clear the hurdles and reach the finish, fast.",
     .rules = "Stand still in the start box behind the line, then clear the hurdles and reach the finish as fast as "
              "you can.",
     .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_TimeTrial,
     .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .spawnBack = 48, .bot = OLY_BotRun},
    OLY_EVENTS_END
};
