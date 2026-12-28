// Olympics: rounds of short events on top of the Race gametype.
//
// Each round is one event: an intro, a window where everyone makes as many
// attempts as they like (the best counts), and a podium. Nothing carries over
// between rounds except records and personal bests (g_olympics_records.c).
// Every mark is measured here, on the server, from the player state.
//
// Enable with g_gametype 2 (race) and oly_enable 1.

#include "g_local.h"
#include "g_olympics.h"
#include "g_olympics_marks.h"

#define OLY_MAX_ENTRIES   128
#define OLY_MAX_PLAYLIST  16
#define OLY_STILL_SPEED   5.0f
#define OLY_STILL_TIME    500
#define OLY_RJ_GROUND_GRACE 400
#define OLY_START_RADIUS  64.0f   // how close to a station's start a player must stand
#define OLY_LINE_HEIGHT   128.0f  // a line counts this far above and below its point
#define OLY_MAX_MARKERS   4
#define OLY_MARKER_MODEL  "models/flag3/d_flag3.md3"
#define OLY_LANDMARK_MODEL "models/flag3/r_flag3.md3"  // long jump: where a player landed
#define OLY_JUMP_AIR_TIME 5000    // long jump: longest flight, in ms
#define OLY_CHAT_LINE     72      // visible characters per chat line we print
#define OLY_INTRO_REPRINT 2500    // ms between intro banners: a centre print lasts 3 s (cg_centertime)
#define OLY_BOT_RESET_WAIT 1000   // bots: ms standing still after an attempt before going back to the start

vmCvar_t oly_enable;
vmCvar_t oly_playlist;
vmCvar_t oly_introTime;
vmCvar_t oly_roundTime;
vmCvar_t oly_podiumTime;
vmCvar_t oly_requireSteamAuth;
vmCvar_t oly_minMedalPlayers;
vmCvar_t oly_strafeTime;
vmCvar_t oly_runUp;
vmCvar_t oly_rotation;
vmCvar_t oly_practiceTime;
vmCvar_t oly_landMarkTime;
vmCvar_t oly_botPilot;
vmCvar_t oly_botError;

static const struct {
    vmCvar_t *vmCvar;
    const char *name;
    const char *def;
    int flags;
} olyCvars[] = {
    {&oly_enable, "oly_enable", "0", CVAR_ARCHIVE | CVAR_LATCH | CVAR_SERVERINFO},
    {&oly_playlist, "oly_playlist", "longjump strafe rjhigh strafejump timetrial sprint platforms icefall hurdles padjump", CVAR_ARCHIVE},
    {&oly_introTime, "oly_introTime", "15", CVAR_ARCHIVE},
    {&oly_roundTime, "oly_roundTime", "120", CVAR_ARCHIVE},
    {&oly_podiumTime, "oly_podiumTime", "10", CVAR_ARCHIVE},
    {&oly_requireSteamAuth, "oly_requireSteamAuth", "1", CVAR_ARCHIVE},
    {&oly_minMedalPlayers, "oly_minMedalPlayers", "2", CVAR_ARCHIVE},
    {&oly_strafeTime, "oly_strafeTime", "5", CVAR_ARCHIVE},
    {&oly_runUp, "oly_runUp", "256", CVAR_ARCHIVE},
    {&oly_rotation, "oly_rotation", "category", CVAR_ARCHIVE},
    {&oly_practiceTime, "oly_practiceTime", "30", CVAR_ARCHIVE},
    // seconds a long jump landing stays marked (0: no marks); the next attempt clears it sooner
    {&oly_landMarkTime, "oly_landMarkTime", "8", CVAR_ARCHIVE},
    // bots run the events that have a pilot (OLY_BotCommand); 0: the bot AI as in race, standing still
    {&oly_botPilot, "oly_botPilot", "1", CVAR_ARCHIVE},
    // scale of the bots' take-off error, which grows as their skill drops (0: every bot is perfect)
    {&oly_botError, "oly_botError", "1", CVAR_ARCHIVE},
};

// Physics that change what a mark is worth. Their values form the hash in
// every record key, so marks made under other physics never mix.
static const char *olyRuleCvars[] = {
    "g_speed", "g_gravity", "sv_fps", "g_knockback", "g_knockback_rl_self", "g_knockback_z_self",
    "g_max_knockback", "g_velocity_rl", "g_splashradius_rl", "weapon_reload_rl", "g_gauntletSpeedFactor",
    "pmove_AirAccel", "pmove_AirControl", "pmove_AirStepFriction", "pmove_AirSteps", "pmove_AirStopAccel",
    "pmove_AutoHop", "pmove_BunnyHop", "pmove_ChainJump", "pmove_ChainJumpVelocity",
    "pmove_CircleStrafeFriction", "pmove_CrouchSlide", "pmove_CrouchSlideFriction", "pmove_CrouchSlideTime",
    "pmove_CrouchStepJump", "pmove_DoubleJump", "pmove_JumpTimeDeltaMin", "pmove_JumpVelocity",
    "pmove_JumpVelocityMax", "pmove_JumpVelocityScaleAdd", "pmove_JumpVelocityTimeThreshold",
    "pmove_JumpVelocityTimeThresholdOffset", "pmove_RampJump", "pmove_RampJumpScale", "pmove_StepHeight",
    "pmove_StepJump", "pmove_StepJumpVelocity", "pmove_StrafeAccel", "pmove_WalkAccel", "pmove_WalkFriction",
    "pmove_WaterSwimScale", "pmove_WaterWadeScale", "pmove_WishSpeed", "pmove_noPlayerClip",
    // event parameters
    "oly_runUp", "oly_strafeTime",
};

// A round: intro (the event's banner; arrivals still play) -> practice (marks
// do not count; arrivals still play) -> competition (arrivals wait for the
// next round) -> podium.
typedef enum {
    OLY_PHASE_IDLE,
    OLY_PHASE_INTRO,
    OLY_PHASE_PRACTICE,
    OLY_PHASE_ACTIVE,
    OLY_PHASE_PODIUM
} olyPhase_t;

// as oly_status prints them and oly_cur publishes them
static const char *olyPhaseNames[] = {"idle", "intro", "practice", "active", "podium"};

// How the competition part of a round is played.
typedef enum {
    OLY_FMT_FREE,   // as many attempts as you like in the time; the best counts
    OLY_FMT_HEATS,  // everyone at once on a countdown, one attempt per heat; the best counts
    OLY_FMT_ELIM    // last one standing; ranked by how long each player lasted
} olyFormat_t;

typedef enum {
    ATT_IDLE,      // waiting for the player to stand still
    ATT_ARMED,     // standing still, ready to start
    ATT_RUNNING,   // attempt under way, on the ground or in the air
    ATT_AIRBORNE,  // long jump: between take-off and landing
    ATT_DONE       // heats: this heat's attempt is over
} olyAttempt_t;

typedef struct {
    olyAttempt_t state;
    int stillSince;
    qboolean wasOnGround;
    int lastGroundTime;
    vec3_t lastGroundOrigin;
    float prevVelZ;
    int teleportBit;
    vec3_t armOrigin;
    vec3_t takeoff;
    float startZ;
    float peak;
    int startTime;
    qboolean leftGround;
    qboolean rocketLift;  // rjhigh: pushed by this attempt's own rocket
    vec3_t prevOrigin;
    int prevCmdTime;
    int raceStartCmd;     // time trial on the map's race course: command time at the start
    float runDist;        // long jump: distance moved since arming
    int hops;             // long jump with a station: landings in the run-up, before the line (O-23)
    qboolean hinted;      // told to go to the start during this stop
    int series;           // platforms: the colour this player is on (earlier ones cleared)
    int platProgress;     // platforms: platforms cleared in that colour this try
    qboolean out;         // elimination: out of this round
    qboolean held;        // heats: lined up and frozen until GO
    qboolean warnedUnverified;
    gentity_t *landMark;  // long jump: where the last attempt landed
    int landMarkEnd;
    qboolean botRun;      // bot pilot, time trial: left the start, running to the finish
    qboolean botDrawn;    // bot pilot: botErr is drawn for this jump
    float botErr;         // bot pilot: this jump's take-off error, in units (O-22)
    qboolean botAimed;    // bot pilot, long jump without a station: way and run-up picked
    float botYaw;         // ... the way to run
    float botRunUp;       // ... and how much run-up (0: no room here)
} olyClient_t;

struct olyEvent_s;
typedef void (*olyFrameFunc_t)(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);

typedef enum {
    OLY_STATION_NONE,      // played anywhere
    OLY_STATION_OPTIONAL,  // a station changes the rules (and the records)
    OLY_STATION_REQUIRED,  // skipped on maps without one
    OLY_STATION_COURSE,    // a station, or else the map's race course
    OLY_STATION_SERIES     // platform series from the map's station file
} olyStationNeed_t;

typedef struct olyEvent_s {
    const char *name;     // playlist and record key name
    const char *category; // rotation alternates categories (oly_rotation "category")
    const char *title;
    const char *brief;    // the rules in one chat line (title + brief fit OLY_CHAT_LINE); the banner has the rest
    const char *rules;
    int version;          // bump when the event's own rules change
    qboolean higherIsBetter;
    qboolean mapScoped;   // false: valid on any map (key uses "*")
    weapon_t weapon;
    const char *unit;
    olyFrameFunc_t frame;
    const char *markName;     // name of the station's second point in oly_place
    olyStationNeed_t station;
    qboolean courseRules;     // teleports, jump pads, water and pushes are part of it (or the frame handles them)
    int decimals;
    olyFormat_t format;
    int heats;                // heats: how many
    int heatTime;             // heats: seconds each heat lasts after GO
    int roundTime;            // seconds of competition, 0: oly_roundTime
    const char *stationName;  // play on another event's station (NULL: its own)
    int spawnBack;            // spawn this far behind the start, spread across the line
    qboolean noRecords;       // only the round counts (medals still do)
} olyEvent_t;

typedef struct {
    qboolean used;
    uint64_t steamId;
    int clientNum;        // -1 once the player has left
    char name[MAX_NETNAME];
    int score;
    int scoreTime;
    int attempts;
    qboolean storable;
    qboolean bot;         // a bot's mark: ranked, but never saved and never a medal
    olyPool_t pool;
    uint64_t recordId;    // the id in that pool: the Steam id, or the cl_guid id
} olyEntry_t;

static olyClient_t olyClients[MAX_CLIENTS];

static struct {
    olyPhase_t phase;
    int phaseEnd;
    int lastCountdown;
    int introReprint;     // intro: when the banner is sent again
    const olyEvent_t *event;
    char key[OLY_KEY_LEN];
    char rulesHash[16];
    int runUp;            // event parameters, fixed for the whole round
    int strafeTime;
    qboolean hasStation;  // the event's station, fixed for the whole round
    olyStation_t station;
    qboolean useRaceCourse;
    gentity_t *markers[OLY_MAX_MARKERS];
    int numMarkers;
    int markerModel;
    int landMarkModel;
    int activeStart;      // when the competition started
    int heat;             // heats: current heat (1-based), 0 before the first
    qboolean heatRunning; // heats: after GO
    int heatEnd;          // heats: end of the countdown, or of the heat
    int heatCount;        // heats: last countdown number shown
    int ringsDropped;     // elimination: platform rings already dropped
    int aliveAtStart;     // elimination: players when it started
    qboolean heatRestart; // heats: a pause stopped the heat; run it again
    qboolean forcedNoPlayerClip;
    int playlistPos;
    olyEntry_t entries[OLY_MAX_ENTRIES];
    int numEntries;
} oly;

static void OLY_Strafe(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_LongJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_RocketHigh(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_StrafeJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_TimeTrial(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);

static void OLY_ResetRings(void);
static void OLY_EndRound(qboolean complete);
static void OLY_Sprint(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_Platforms(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_IceFall(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);

static const olyEvent_t olyEvents[] = {
    {.name = "longjump", .category = "jump", .title = "Long jump",
     .brief = "Run up (hops are fine), jump over the line, land in the pit.",
     .rules = "From standing, run up (max %d u) and jump once. Land at take-off height.", .version = 2,
     .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m", .frame = OLY_LongJump,
     .markName = "line", .station = OLY_STATION_OPTIONAL, .decimals = 2},
    {.name = "strafe", .category = "movement", .title = "Strafe speed",
     .brief = "From standing, strafe to top speed in %d seconds.",
     .rules = "From standing, reach the top speed you can in %d seconds.", .version = 1, .higherIsBetter = qtrue,
     .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m/s", .frame = OLY_Strafe, .decimals = 2},
    {.name = "rjhigh", .category = "rocket", .title = "Rocket high jump",
     .brief = "One rocket from the ground; the highest point counts.",
     .rules = "One rocket from the ground. Highest point above take-off counts.", .version = 1,
     .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_ROCKET_LAUNCHER, .unit = "m",
     .frame = OLY_RocketHigh, .decimals = 2},
    {.name = "strafejump", .category = "movement", .title = "Strafe jump",
     .brief = "From the flag, build speed; your gate speed counts.",
     .rules = "Stand at the start flag, then build speed and go through the gate. Your speed through the gate counts. "
              "Going back behind the start ends the attempt.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m/s",
     .frame = OLY_StrafeJump, .markName = "gate", .station = OLY_STATION_REQUIRED, .decimals = 2},
    {.name = "timetrial", .category = "course", .title = "Time trial",
     .brief = "From the start box to the finish line, as fast as you can.",
     .rules = "Stand still in the start box behind the line, then cross it and reach the finish as fast as you can.",
     .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_TimeTrial,
     .markName = "finish", .station = OLY_STATION_COURSE, .courseRules = qtrue, .decimals = 3, .spawnBack = 48},
    {.name = "sprint", .category = "course", .title = "Sprint final",
     .brief = "All start on GO; your best time to the finish counts.",
     .rules = "%d heats. Everyone starts together on GO; your best time to the finish counts.", .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_Sprint,
     .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .format = OLY_FMT_HEATS, .heats = 3,
     .heatTime = 20, .stationName = "timetrial", .spawnBack = 48},
    {.name = "platforms", .category = "jump", .title = "Colour platforms",
     .brief = "Clear each colour's platforms; lava sends you back.",
     .rules = "No weapons. Each level is a colour with its platforms, each jump longer than the last: clear a level "
              "to unlock the next. The lava sends you back to the start of your level.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "platforms",
     .frame = OLY_Platforms, .station = OLY_STATION_SERIES, .courseRules = qtrue, .decimals = 0},
    {.name = "icefall", .category = "arena", .title = "Ice platform",
     .brief = "Last one standing: push the others into the lava.",
     .rules = "Last one standing. Push the others into the lava with the gauntlet; the platform shrinks.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_IceFall, .station = OLY_STATION_REQUIRED, .courseRules = qtrue, .decimals = 1,
     .format = OLY_FMT_ELIM, .roundTime = 90, .noRecords = qtrue},
    {.name = "hurdles", .category = "course", .title = "100 m hurdles",
     .brief = "Clear the hurdles and reach the finish, fast.",
     .rules = "Stand still in the start box behind the line, then clear the hurdles and reach the finish as fast as "
              "you can.",
     .version = 2,
     .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s", .frame = OLY_TimeTrial,
     .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3, .spawnBack = 48},
    {.name = "padjump", .category = "jump", .title = "Jump pad long jump",
     .brief = "Hit the jump pad, air strafe, land in the pit.",
     .rules = "Stand at the start flag, run onto the jump pad and air strafe as far as you can. The distance from "
              "the line to where you land counts. Land inside the pit.",
     .version = 2, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "m",
     .frame = OLY_LongJump, .markName = "line", .station = OLY_STATION_REQUIRED, .courseRules = qtrue,
     .decimals = 2},
};
#define OLY_NUM_EVENTS ((int)ARRAY_LEN(olyEvents))

/*
==============================================================================
Helpers
==============================================================================
*/

qboolean OLY_Enabled(void) {
    return oly_enable.integer && g_gametype.integer == GT_RACE;
}

// Attempts are measured in practice and in competition.
static qboolean OLY_Live(void) {
    return oly.phase == OLY_PHASE_PRACTICE || oly.phase == OLY_PHASE_ACTIVE;
}

static int OLY_RoundTime(const olyEvent_t *ev) {
    return ev->roundTime > 0 ? ev->roundTime : oly_roundTime.integer;
}

static const olyEvent_t *OLY_FindEvent(const char *name) {
    int i;

    for (i = 0; i < OLY_NUM_EVENTS; i++) {
        if (!Q_stricmp(olyEvents[i].name, name)) {
            return &olyEvents[i];
        }
    }
    return NULL;
}

qboolean OLY_EventHigherIsBetter(const char *eventName) {
    const olyEvent_t *ev = OLY_FindEvent(eventName);

    return ev ? ev->higherIsBetter : qtrue;
}

// Marks are stored in thousandths of the display unit (metres or m/s).
static int OLY_UnitsToScore(float units) {
    return (int)(units * 1000.0f / OLY_UNITS_PER_METER + 0.5f);
}

const char *OLY_FormatScore(const char *eventName, int score) {
    static char buf[4][32];
    static int idx;
    const olyEvent_t *ev = OLY_FindEvent(eventName);
    char *out = buf[idx++ & 3];

    if (score == OLY_NO_SCORE) {
        Q_strncpyz(out, "-", sizeof(buf[0]));
    } else if (ev && ev->decimals == 0) {
        Com_sprintf(out, sizeof(buf[0]), "%d %s", score / 1000, ev->unit);
    } else if (ev && ev->decimals == 1) {
        Com_sprintf(out, sizeof(buf[0]), "%d.%01d %s", score / 1000, (score % 1000) / 100, ev->unit);
    } else if (ev && ev->decimals == 3) {
        Com_sprintf(out, sizeof(buf[0]), "%d.%03d %s", score / 1000, score % 1000, ev->unit);
    } else {
        Com_sprintf(out, sizeof(buf[0]), "%d.%02d %s", score / 1000, (score % 1000) / 10, ev ? ev->unit : "");
    }
    return out;
}

static const char *OLY_Rules(const olyEvent_t *ev) {
    static char buf[256];

    if (!strcmp(ev->name, "longjump") && oly.hasStation) {
        return "Stand at the start flag and run up: hops are fine. The jump that goes over the line counts, from "
               "the line to where you land. Touching the ground on or past the line is a foul. Land at take-off "
               "height, inside the pit.";
    }
    if (!strcmp(ev->name, "timetrial") && oly.useRaceCourse) {
        return "Run the map's race course: start to finish, as fast as you can.";
    }
    if (!strcmp(ev->name, "longjump")) {
        Com_sprintf(buf, sizeof(buf), ev->rules, oly.runUp);
        return buf;
    }
    if (!strcmp(ev->name, "strafe")) {
        Com_sprintf(buf, sizeof(buf), ev->rules, oly.strafeTime);
        return buf;
    }
    if (ev->format == OLY_FMT_HEATS) {
        Com_sprintf(buf, sizeof(buf), ev->rules, ev->heats);
        return buf;
    }
    return ev->rules;
}

// The rules in one chat line; OLY_Rules has them in full for the banner.
static const char *OLY_Brief(const olyEvent_t *ev) {
    static char buf[128];

    if (!strcmp(ev->name, "longjump") && !oly.hasStation) {
        return "Run up and jump once; land at take-off height.";
    }
    if (!strcmp(ev->name, "timetrial") && oly.useRaceCourse) {
        return "Run the map's race course as fast as you can.";
    }
    if (!strcmp(ev->name, "strafe")) {
        Com_sprintf(buf, sizeof(buf), ev->brief, oly.strafeTime);
        return buf;
    }
    return ev->brief;
}

// Centre prints show at most 50 characters a line: wrap longer lines at spaces.
#define OLY_CP_LINE 46

static void OLY_CenterPrint(int clientNum, const char *msg) {
    char buf[1024];
    char *p, *lastSpace = NULL;
    int len = 0;

    Q_strncpyz(buf, msg, sizeof(buf));
    for (p = buf; *p; p++) {
        if (Q_IsColorString(p)) {
            p++;  // colour codes take no room
            continue;
        }
        if (*p == '\n') {
            len = 0;
            lastSpace = NULL;
            continue;
        }
        if (*p == ' ') {
            lastSpace = p;
        }
        if (++len > OLY_CP_LINE && lastSpace) {
            *lastSpace = '\n';
            len = (int)(p - lastSpace);
            lastSpace = NULL;
        }
    }
    trap_SendServerCommand(clientNum, va("cp \"%s\"", buf));
}

static void OLY_Print(int clientNum, const char *msg) {
    trap_SendServerCommand(clientNum, va("print \"%s\n\"", msg));
}

// Prints text to everyone's chat, one line per '\n'.
// Sent to each client rather than broadcast: a dedicated server echoes every
// broadcast to its console, and each message sent this way has its own log
// line there (O-10, O-14). The text is copied first: it may come from va(),
// whose buffers PrintMsg reuses.
static void OLY_ChatLines(const char *msg) {
    char copy[2048];  // as big as the results table
    char line[MAX_SAY_TEXT];
    const char *text = copy;
    int i;

    Q_strncpyz(copy, msg, sizeof(copy));
    while (*text) {
        int n = 0;

        while (*text && *text != '\n') {
            if (n < (int)sizeof(line) - 1) {
                line[n++] = *text;
            }
            text++;
        }
        line[n] = '\0';
        if (*text) {
            text++;
        }
        if (!n) {
            continue;
        }
        for (i = 0; i < level.maxclients; i++) {
            if (g_entities[i].inuse && g_entities[i].client &&
                g_entities[i].client->pers.connected != CON_DISCONNECTED) {
                PrintMsg(&g_entities[i], "%s\n", line);
            }
        }
    }
}

static qboolean OLY_IsPlaying(const gentity_t *ent) {
    return ent->inuse && ent->client && ent->client->pers.connected == CON_CONNECTED &&
           ent->client->sess.sessionTeam != TEAM_SPECTATOR;
}

static float OLY_Dist2D(const vec3_t a, const vec3_t b) {
    float dx = a[0] - b[0];
    float dy = a[1] - b[1];

    return sqrt(dx * dx + dy * dy);
}

static void OLY_ComputeRulesHash(char *out, int size) {
    char value[MAX_CVAR_VALUE_STRING];
    unsigned int h = 2166136261u;
    int i;
    const char *p;

    for (i = 0; i < (int)ARRAY_LEN(olyRuleCvars); i++) {
        trap_Cvar_VariableStringBuffer(olyRuleCvars[i], value, sizeof(value));
        for (p = olyRuleCvars[i]; *p; p++) {
            h = (h ^ (unsigned char)*p) * 16777619u;
        }
        h = (h ^ '=') * 16777619u;
        for (p = value; *p; p++) {
            h = (h ^ (unsigned char)*p) * 16777619u;
        }
        h = (h ^ ';') * 16777619u;
    }
    Com_sprintf(out, size, "%08x", h);
}

// The key of an event's records: event, where (any map, the map, or a station
// or race course on it), rule version and physics. st and raceCourse say how
// the event is (or would be) played.
static void OLY_BuildKey(const olyEvent_t *ev, const olyStation_t *st, qboolean raceCourse, char *out, int size) {
    char mapname[MAX_QPATH];
    char scope[MAX_QPATH + 16];

    trap_Cvar_VariableStringBuffer("mapname", mapname, sizeof(mapname));
    Q_strlwr(mapname);
    if (st) {
        char hash[16];

        OLYS_Hash(st, hash, sizeof(hash));
        Com_sprintf(scope, sizeof(scope), "%s~%s", mapname, hash);
    } else if (raceCourse) {
        Com_sprintf(scope, sizeof(scope), "%s~race", mapname);
    } else {
        Q_strncpyz(scope, ev->mapScoped ? mapname : "*", sizeof(scope));
    }
    Com_sprintf(out, size, "%s@%s#r%d-%s", ev->name, scope, ev->version, oly.rulesHash);
}

// How an event would be played on this map right now.
static float OLY_LineDist(const olyPoint_t *pt, const vec3_t p);

#define OLY_MIN_STATION_LENGTH 64.0f

// How far the station's second point is ahead of its start.
static float OLY_StationLength(const olyStation_t *st) {
    return -OLY_LineDist(&st->mark, st->start.origin);
}

static const char *OLY_StationName(const olyEvent_t *ev) {
    return ev->stationName ? ev->stationName : ev->name;
}

static const olyStation_t *OLY_EventStation(const olyEvent_t *ev, qboolean *raceCourse) {
    const olyStation_t *st = ev->station != OLY_STATION_NONE ? OLYS_Get(OLY_StationName(ev)) : NULL;

    if (st && ev->station == OLY_STATION_SERIES) {
        if (!st->numSeries) {
            st = NULL;
        }
    } else if (st && ev->markName) {
        if (!st->mark.set || OLY_StationLength(st) < OLY_MIN_STATION_LENGTH) {
            st = NULL;  // unfinished or misplaced: oly_place warns about it
        }
    }

    *raceCourse = !st && ev->station == OLY_STATION_COURSE && level.numRacePoints > 0;
    return st;
}

static qboolean OLY_EventAvailable(const olyEvent_t *ev) {
    qboolean raceCourse;
    const olyStation_t *st = OLY_EventStation(ev, &raceCourse);

    switch (ev->station) {
    case OLY_STATION_REQUIRED:
    case OLY_STATION_SERIES:
        return st != NULL;
    case OLY_STATION_COURSE:
        return st != NULL || raceCourse;
    default:
        return qtrue;
    }
}

/*
==============================================================================
Station geometry
==============================================================================
*/

static void OLY_PointDir(const olyPoint_t *pt, vec3_t dir) {
    float a = DEG2RAD(pt->yaw);

    dir[0] = cos(a);
    dir[1] = sin(a);
    dir[2] = 0;
}

// Distance of p past the line at pt, along the direction of travel.
static float OLY_LineDist(const olyPoint_t *pt, const vec3_t p) {
    vec3_t dir;

    OLY_PointDir(pt, dir);
    return (p[0] - pt->origin[0]) * dir[0] + (p[1] - pt->origin[1]) * dir[1];
}

// Sideways offset of p from the point, across the direction of travel.
static float OLY_LineSide(const olyPoint_t *pt, const vec3_t p) {
    vec3_t dir;

    OLY_PointDir(pt, dir);
    return (p[1] - pt->origin[1]) * dir[0] - (p[0] - pt->origin[0]) * dir[1];
}

typedef enum { CROSS_NONE, CROSS_HIT, CROSS_MISS } olyCross_t;

// Whether the move from a to b went forward over the line at pt, and where
// (frac, 0..1 along the move). CROSS_MISS: over the line's plane, but wide of it.
static olyCross_t OLY_CrossLine(const olyPoint_t *pt, float width, const vec3_t a, const vec3_t b, float *frac) {
    float d0 = OLY_LineDist(pt, a);
    float d1 = OLY_LineDist(pt, b);
    vec3_t p;
    int i;

    if (!(d0 < 0 && d1 >= 0)) {
        return CROSS_NONE;
    }
    *frac = d0 / (d0 - d1);
    for (i = 0; i < 3; i++) {
        p[i] = a[i] + (b[i] - a[i]) * *frac;
    }
    if (fabs(OLY_LineSide(pt, p)) > width || fabs(p[2] - pt->origin[2]) > OLY_LINE_HEIGHT) {
        return CROSS_MISS;
    }
    return CROSS_HIT;
}

static qboolean OLY_AtStart(const gentity_t *ent) {
    const float *o = ent->client->ps.origin;

    return OLY_Dist2D(o, oly.station.start.origin) <= OLY_START_RADIUS &&
           fabs(o[2] - oly.station.start.origin[2]) < OLY_START_RADIUS;
}

// O-24: how far behind its start the station's start area reaches. The
// stadium's stations say (gen_stadium.py: a wall stands there); stations
// placed in game get the arming radius.
static float OLY_StartBack(void) {
    return oly.station.back > 0 ? oly.station.back : OLY_START_RADIUS;
}

// O-24: gone back behind the start area (round a wall, or where there is
// none): a run-up from there would be longer than the station's.
static qboolean OLY_BehindStart(const gentity_t *ent) {
    return OLY_BehindStartArea(OLY_LineDist(&oly.station.start, ent->client->ps.origin), OLY_StartBack());
}

// Stood still long enough to arm. With a station, only at its start.
static qboolean OLY_ReadyToArm(gentity_t *ent, olyClient_t *oc) {
    if (!oc->stillSince || level.time - oc->stillSince < OLY_STILL_TIME) {
        return qfalse;
    }
    if (oly.hasStation && (!OLY_AtStart(ent) || OLY_BehindStart(ent))) {
        if (!oc->hinted) {
            oc->hinted = qtrue;
            OLY_CenterPrint(ent - g_entities, "Stand at the start flag to begin");
        }
        return qfalse;
    }
    return qtrue;
}

static void OLY_FreeMarkers(void) {
    int i;

    for (i = 0; i < oly.numMarkers; i++) {
        if (oly.markers[i] && oly.markers[i]->inuse && oly.markers[i]->classname &&
            !strcmp(oly.markers[i]->classname, "oly_marker")) {
            G_FreeEntity(oly.markers[i]);
        }
    }
    oly.numMarkers = 0;
}

// A flag post on the floor, offset sideways from a station point.
static void OLY_Marker(const olyPoint_t *pt, float offset) {
    gentity_t *m;
    vec3_t dir, side, org;

    if (oly.numMarkers >= OLY_MAX_MARKERS) {
        return;
    }
    OLY_PointDir(pt, dir);
    side[0] = -dir[1];
    side[1] = dir[0];
    side[2] = 0;
    VectorMA(pt->origin, offset, side, org);
    org[2] -= 24;  // a player's origin is 24 units above the floor
    m = G_Spawn();
    m->classname = "oly_marker";
    m->s.eType = ET_GENERAL;
    m->s.modelindex = oly.markerModel;
    m->r.contents = 0;
    // the same flat quad as the landing flag: turned to face the runway, and
    // tagged so a race cgame does not spin it as a checkpoint flag; opaque
    // white with the map's shader, if it has one
    m->s.generic1 = OLY_FLAG_GENERIC1;
    m->s.apos.trBase[YAW] = OLY_FlagYaw(pt->yaw);
    G_SetOrigin(m, org);
    trap_LinkEntity(m);
    oly.markers[oly.numMarkers++] = m;
}

// Posts at both ends of a station line, so players can see it.
static void OLY_LineMarkers(const olyPoint_t *pt, float width) {
    OLY_Marker(pt, -width);
    OLY_Marker(pt, width);
}

// Long jump: a red flag where a player's attempt landed, for everyone to see.
// It goes at the player's next attempt or after oly_landMarkTime seconds.
static void OLY_ClearLandMark(olyClient_t *oc) {
    gentity_t *m = oc->landMark;

    if (m && m->inuse && m->classname && !strcmp(m->classname, "oly_landmark")) {
        G_FreeEntity(m);
    }
    oc->landMark = NULL;
}

static void OLY_LandMark(olyClient_t *oc, const vec3_t landing, float yaw) {
    gentity_t *m = oc->landMark;
    vec3_t org;

    if (oly_landMarkTime.integer <= 0) {
        return;
    }
    if (!m || !m->inuse || !m->classname || strcmp(m->classname, "oly_landmark")) {
        m = G_Spawn();
        m->classname = "oly_landmark";
        m->s.eType = ET_GENERAL;
        m->s.modelindex = oly.landMarkModel;
        m->r.contents = 0;  // nothing touches it
        m->s.generic1 = OLY_LANDMARK_GENERIC1;  // the map's opaque flag shader, if it has one
        oc->landMark = m;
    }
    VectorCopy(landing, org);
    org[2] -= 24;  // a player's origin is 24 units above the floor
    // the flag is a flat quad in the model's XZ plane: at the run's own yaw it
    // is edge-on to the jumper looking down the runway, so it turns to face them
    m->s.apos.trBase[YAW] = OLY_FlagYaw(yaw);
    G_SetOrigin(m, org);
    trap_LinkEntity(m);
    oc->landMarkEnd = level.time + oly_landMarkTime.integer * 1000;
}

int OLY_CompareScores(int a, int b) {
    if (a == b) {
        return 0;
    }
    if (a == OLY_NO_SCORE) {
        return 1;
    }
    if (b == OLY_NO_SCORE) {
        return -1;
    }
    if (oly.event && oly.event->higherIsBetter) {
        return a > b ? -1 : 1;
    }
    return a < b ? -1 : 1;
}

static qboolean OLY_Better(int a, int b) {
    return OLY_CompareScores(a, b) < 0;
}

/*
==============================================================================
Round entries: a player's best mark this round, kept after they leave
==============================================================================
*/

static olyEntry_t *OLY_FindEntry(int clientNum, uint64_t steamId, qboolean create) {
    olyEntry_t *e;
    int i;

    for (i = 0; i < oly.numEntries; i++) {
        e = &oly.entries[i];
        if (steamId ? (e->steamId == steamId) : (e->clientNum == clientNum && !e->steamId)) {
            return e;
        }
    }
    if (!create) {
        return NULL;
    }
    if (oly.numEntries < OLY_MAX_ENTRIES) {
        e = &oly.entries[oly.numEntries++];
    } else {
        // full: reuse a slot of someone who left without a mark
        for (i = 0; i < oly.numEntries; i++) {
            if (oly.entries[i].clientNum < 0 && oly.entries[i].score == OLY_NO_SCORE) {
                break;
            }
        }
        if (i == oly.numEntries) {
            return NULL;
        }
        e = &oly.entries[i];
    }
    Com_Memset(e, 0, sizeof(*e));
    e->used = qtrue;
    e->steamId = steamId;
    e->clientNum = clientNum;
    e->score = OLY_NO_SCORE;
    return e;
}

static void OLY_ResetAttempt(olyClient_t *oc) {
    oc->state = ATT_IDLE;
    oc->stillSince = 0;
    oc->rocketLift = qfalse;
    oc->runDist = 0;
}

static void OLY_Foul(gentity_t *ent, olyClient_t *oc, const char *reason) {
    if (reason && oc->state >= ATT_ARMED) {
        OLY_CenterPrint(ent - g_entities, va("^1No mark:^7 %s", reason));
    }
    OLY_ResetAttempt(oc);
}

// Where a client's marks are saved: the pool, and the id in it (*id), or -1
// when they are not saved. A client with no Steam id is keyed by its cl_guid.
static int OLY_ClientStore(int clientNum, uint64_t steamId, uint64_t *id) {
    *id = steamId;
    if (g_cheats.integer || (g_entities[clientNum].r.svFlags & SVF_BOT)) {
        return -1;  // bots: no records, no personal bests, no medals
    }
    if (!steamId) {
        char userinfo[MAX_INFO_STRING];

        trap_GetUserinfo(clientNum, userinfo, sizeof(userinfo));
        *id = OLY_GuidId(Info_ValueForKey(userinfo, "cl_guid"));
        return *id ? OLY_POOL_GUID : -1;
    }
    if (trap_IsSteamAuthenticated(clientNum)) {
        return OLY_POOL_VERIFIED;
    }
    return oly_requireSteamAuth.integer ? -1 : OLY_POOL_UNVERIFIED;
}

// Why OLY_ClientStore saves nothing for this client.
static const char *OLY_StoreProblem(uint64_t steamId) {
    if (g_cheats.integer) {
        return "cheats are on, so marks are not saved.";
    }
    if (!steamId) {
        return "you have no Steam id and your client sent no valid cl_guid, so your marks and personal bests are "
               "not saved.";
    }
    return "your Steam id is not verified, so your marks are not saved.";
}

// The player's personal best for this round's event, or OLY_NO_SCORE.
static int OLY_ClientPB(int clientNum) {
    uint64_t id;
    int pool = OLY_ClientStore(clientNum, trap_GetSteamID(clientNum), &id);
    int pb = OLY_NO_SCORE;

    if (pool >= 0 && oly.event && !oly.event->noRecords) {
        OLYR_PersonalBest((olyPool_t)pool, id, oly.key, &pb);
    }
    return pb;
}

// "^37.42 m^7  PB 7.10 m  ^2+0.32^7": a mark next to the personal best it is up against.
static const char *OLY_MarkAgainstPB(int score, int pb) {
    static char buf[128];
    const char *name = oly.event->name;
    char delta[32];

    Com_sprintf(buf, sizeof(buf), "^3%s^7", OLY_FormatScore(name, score));
    if (pb != OLY_NO_SCORE) {
        int shown = OLY_ShownScore(score, oly.event->decimals), shownPB = OLY_ShownScore(pb, oly.event->decimals);

        OLY_FormatDelta(score, pb, oly.event->decimals, delta, sizeof(delta));
        Q_strcat(buf, sizeof(buf), va("  PB %s  %s%s^7", OLY_FormatScore(name, pb),
                                      shown == shownPB ? "" : OLY_Better(shown, shownPB) ? "^2" : "^1", delta));
    }
    return buf;
}

// Long jumps: every attempt is announced to everyone.
static qboolean OLY_IsJumpEvent(void) {
    return oly.event && oly.event->frame == OLY_LongJump;
}

// One line for everyone's chat, what: "^37.42 m^7" or "^1foul^7 (...)". The
// console gets a log line instead (O-14), with the mark in score units and the
// foul's reason: "Olympics: mark longjump active 7420 Name", "Olympics: foul
// longjump practice - Name: landed before the line" (the score is the
// distance measured, or "-").
static void OLY_AnnounceJump(gentity_t *ent, const char *what, int score, const char *foul) {
    const char *name = ent->client->pers.netname;
    char line[MAX_SAY_TEXT];
    char shownScore[16];

    if (score == OLY_NO_SCORE) {
        Q_strncpyz(shownScore, "-", sizeof(shownScore));
    } else {
        Com_sprintf(shownScore, sizeof(shownScore), "%d", score);
    }
    if (foul) {
        G_LogPrintf("Olympics: foul %s %s %s %s: %s\n", oly.event->name, olyPhaseNames[oly.phase], shownScore, name,
                    foul);
    } else {
        G_LogPrintf("Olympics: mark %s %s %s %s\n", oly.event->name, olyPhaseNames[oly.phase], shownScore, name);
    }
    Com_sprintf(line, sizeof(line), "%s^7  %s%s", name, what, oly.phase == OLY_PHASE_PRACTICE ? "  ^7(practice)" : "");
    OLY_ChatLines(line);
}

// A measured mark. In practice it is only shown; in competition it becomes
// the player's round best if it beats it, and is saved as a personal best
// and server record where it qualifies. newAttempt: count it as an attempt.
// Returns OLYR_NEW_PB and OLYR_NEW_RECORD flags for the mark.
static int OLY_RecordMark(gentity_t *ent, olyClient_t *oc, int score, qboolean newAttempt) {
    gclient_t *cl = ent->client;
    int clientNum = ent - g_entities;
    uint64_t steamId = trap_GetSteamID(clientNum);
    uint64_t id;
    olyEntry_t *e;
    const char *name = oly.event->name;
    char msg[512];
    int pool, pb, flags = 0;

    if (!OLY_Live() || score == OLY_NO_SCORE) {
        return 0;
    }
    pb = OLY_ClientPB(clientNum);  // before this mark is saved: the PB it is up against
    if (oly.phase == OLY_PHASE_PRACTICE) {
        OLY_CenterPrint(clientNum, va("%s\n%s\n(practice: marks count from GO)", oly.event->title,
                                      OLY_MarkAgainstPB(score, pb)));
        return 0;
    }

    e = OLY_FindEntry(clientNum, steamId, qtrue);
    if (!e) {
        return 0;
    }
    Q_strncpyz(e->name, cl->pers.netname, sizeof(e->name));
    e->clientNum = clientNum;
    e->bot = (ent->r.svFlags & SVF_BOT) ? qtrue : qfalse;
    if (newAttempt) {
        e->attempts++;
    }

    Com_sprintf(msg, sizeof(msg), "%s\n%s", oly.event->title, OLY_MarkAgainstPB(score, pb));

    if (!OLY_Better(score, e->score)) {
        Q_strcat(msg, sizeof(msg), va("\nRound best: %s", OLY_FormatScore(name, e->score)));
        OLY_CenterPrint(clientNum, msg);
        return 0;
    }

    e->score = score;
    e->scoreTime = level.time;
    cl->ps.persistant[PERS_SCORE] = score;
    CalculateRanks();

    pool = OLY_ClientStore(clientNum, steamId, &id);
    {
        char hash[16];

        OLY_ComputeRulesHash(hash, sizeof(hash));
        if (strcmp(hash, oly.rulesHash)) {
            // physics changed during the round: the mark no longer matches its key
            pool = -1;
            OLY_Print(clientNum, "^3Olympics:^7 server physics changed during this round, marks are not saved.");
        }
    }
    e->storable = (pool >= 0);
    if (pool >= 0) {
        e->pool = (olyPool_t)pool;
        e->recordId = id;
        if (!oly.event->noRecords) {
            flags = OLYR_Submit((olyPool_t)pool, id, cl->pers.netname, oly.key, score);
        }
        if (pool == OLY_POOL_GUID) {
            flags &= ~OLYR_NEW_RECORD;  // no Steam id: personal bests only
        }
    } else if (!oc->warnedUnverified && !oly.event->noRecords && !(ent->r.svFlags & SVF_BOT)) {
        oc->warnedUnverified = qtrue;
        OLY_Print(clientNum, va("^3Olympics:^7 %s", OLY_StoreProblem(steamId)));
    }

    if (flags & OLYR_NEW_RECORD) {
        Q_strcat(msg, sizeof(msg), "\n^2NEW SERVER RECORD!");
        G_LogPrintf("Olympics: record %s %s %d %s\n", oly.key,
                    pool == OLY_POOL_UNVERIFIED ? "unverified" : "verified", score, cl->pers.netname);
        OLY_ChatLines(va("^2New server record%s!^7 %s^7: %s in %s", pool == OLY_POOL_UNVERIFIED ? " (unverified)" : "",
                         cl->pers.netname, OLY_FormatScore(name, score), oly.event->title));
    } else if (flags & OLYR_NEW_PB) {
        Q_strcat(msg, sizeof(msg), "\n^2NEW PB!");
    } else {
        Q_strcat(msg, sizeof(msg), "\nRound best!");
    }
    OLY_CenterPrint(clientNum, msg);
    return flags;
}

// The end of an attempt with a mark.
static int OLY_Result(gentity_t *ent, olyClient_t *oc, int score) {
    OLY_ResetAttempt(oc);
    return OLY_RecordMark(ent, oc, score, qtrue);
}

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

static int OLY_NumAlive(void) {
    int i, n = 0;

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        if (OLY_IsPlaying(ent) && ent->client->ps.pm_type == PM_NORMAL && !olyClients[i].out) {
            n++;
        }
    }
    return n;
}

// Elimination: out of the round; the mark is how long the player lasted.
static void OLY_Eliminate(gentity_t *ent, olyClient_t *oc) {
    int clientNum = ent - g_entities;

    oc->out = qtrue;
    OLY_RecordMark(ent, oc, level.time - oly.activeStart, qtrue);
    ent->client->ps.pm_type = PM_SPECTATOR;
    ClientSpawn(ent);
    OLY_CenterPrint(clientNum, "^1Out!^7\nYou play again next round");
    G_LogPrintf("Olympics: out %s %d left %s\n", oly.event->name, OLY_NumAlive(), ent->client->pers.netname);
    OLY_ChatLines(va("^3Olympics:^7 %s^7 is out, %d left", ent->client->pers.netname, OLY_NumAlive()));
}

// Ice platform: falling into the lava (or off the platform) is out; in
// practice it only puts the player back on the platform.
static void OLY_IceFall(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    if (!oly.hasStation || oc->out) {
        return;
    }
    if (ent->waterlevel > 0 || ent->client->ps.origin[2] < oly.station.start.origin[2] - 160) {
        if (oly.phase == OLY_PHASE_ACTIVE) {
            OLY_Eliminate(ent, oc);
        } else {
            ClientSpawn(ent);
        }
    }
}

// Players may hit each other only where pushing is the game.
qboolean OLY_PlayersCanHit(void) {
    return OLY_Enabled() && OLY_Live() && oly.event && oly.event->format == OLY_FMT_ELIM;
}

qboolean OLY_AllowPlayerHit(gentity_t *targ, gentity_t *attacker) {
    return OLY_PlayersCanHit() && targ && attacker && targ->client && attacker->client;
}

// Heats: held still behind the start until GO (set again on every command).
qboolean OLY_HoldPlayer(gentity_t *ent) {
    return OLY_Enabled() && ent->client && oly.phase == OLY_PHASE_ACTIVE && oly.event &&
           oly.event->format == OLY_FMT_HEATS && !oly.heatRunning && olyClients[ent - g_entities].held;
}

// No /kill to skip the wait for the next round, or to get back on the
// platform: while waiting, and during heats and eliminations.
qboolean OLY_BlockKill(gentity_t *ent) {
    if (!OLY_Enabled() || !ent->client) {
        return qfalse;
    }
    if (ent->client->ps.pm_type == PM_SPECTATOR || olyClients[ent - g_entities].out ||
        (oly.phase == OLY_PHASE_ACTIVE && oly.event && oly.event->format != OLY_FMT_FREE)) {
        OLY_Print(ent - g_entities, "No /kill during heats, eliminations or while waiting for the next round.");
        return qtrue;
    }
    return qfalse;
}

qboolean OLY_RaceCourseActive(void) {
    return OLY_Enabled() && OLY_Live() && oly.useRaceCourse;
}

// Race course times come from the client's command clock, like the station
// time trial: the server's own race timer stops counting while a client holds
// back its packets, but the movement it simulates afterwards does not.
void OLY_RaceStarted(gentity_t *ent) {
    if (OLY_Enabled() && ent->client) {
        olyClients[ent - g_entities].raceStartCmd = ent->client->ps.commandTime;
    }
}

int OLY_RaceFinished(gentity_t *ent) {
    int msec = ent->client->ps.commandTime - olyClients[ent - g_entities].raceStartCmd;

    if (OLY_RaceCourseActive() && OLY_IsPlaying(ent)) {
        OLY_Result(ent, &olyClients[ent - g_entities], msec);
    }
    return msec;
}

void OLY_SpawnPoint(gentity_t *ent, vec3_t origin, vec3_t angles) {
    const olyPoint_t *start = &oly.station.start;
    int clientNum = ent - g_entities;
    vec3_t dir, side;

    if (!OLY_Enabled() || !ent->client || !oly.event || !oly.hasStation || oly.phase == OLY_PHASE_IDLE ||
        ent->client->sess.sessionTeam == TEAM_SPECTATOR) {
        return;
    }
    if (oly.event->station == OLY_STATION_SERIES) {
        int s = olyClients[clientNum].series;

        start = &oly.station.series[s < oly.station.numSeries ? s : oly.station.numSeries - 1].start;
    }
    VectorCopy(start->origin, origin);
    origin[2] += 1;
    OLY_PointDir(start, dir);
    side[0] = -dir[1];
    side[1] = dir[0];
    side[2] = 0;
    if (oly.event->spawnBack) {
        // behind the start line, spread across it so a field of runners does not stack
        float step = oly.station.width / 4 < 64 ? oly.station.width / 4 : 64;

        VectorMA(origin, -oly.event->spawnBack, dir, origin);
        VectorMA(origin, ((clientNum % 7) - 3) * step, side, origin);
    } else if (oly.event->format == OLY_FMT_ELIM) {
        // scattered around the middle of the arena
        VectorMA(origin, crandom() * 96, dir, origin);
        VectorMA(origin, crandom() * 96, side, origin);
    }
    VectorSet(angles, 0, start->yaw, 0);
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

void OLY_WeaponFired(gentity_t *ent) {
    olyClient_t *oc;

    if (!OLY_Enabled() || !ent->client || !OLY_Live() || !oly.event ||
        strcmp(oly.event->name, "rjhigh") || ent->s.weapon != WP_ROCKET_LAUNCHER) {
        return;
    }
    oc = &olyClients[ent - g_entities];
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

// Any push during an attempt voids it, except the attempt's own rocket in
// the rocket high jump. Called from G_Damage (after knockback) and target_push.
void OLY_ClientPushed(gentity_t *targ, gentity_t *inflictor, gentity_t *attacker) {
    olyClient_t *oc;

    if (!OLY_Enabled() || !targ || !targ->client || !OLY_Live()) {
        return;
    }
    oc = &olyClients[targ - g_entities];
    if (oc->state == ATT_IDLE || (oly.event && oly.event->courseRules)) {
        return;
    }
    if (oly.event && !strcmp(oly.event->name, "rjhigh") && oc->state == ATT_RUNNING && attacker == targ &&
        inflictor && inflictor != targ && inflictor->s.weapon == WP_ROCKET_LAUNCHER &&
        inflictor->s.pos.trTime + 100 >= oc->startTime  /* fired by this attempt (pre-step < 100 ms) */) {
        oc->rocketLift = qtrue;
        return;
    }
    OLY_Foul(targ, oc, "pushed by something else");
}

/*
==============================================================================
Per-client hooks
==============================================================================
*/

void OLY_ClientSpawn(gentity_t *ent) {
    gclient_t *cl = ent->client;
    olyClient_t *oc;
    weapon_t weapon;
    int i;

    if (!OLY_Enabled() || !cl) {
        return;
    }
    oc = &olyClients[ent - g_entities];
    OLY_ResetAttempt(oc);
    oc->teleportBit = cl->ps.eFlags & EF_TELEPORT_BIT;
    oc->wasOnGround = qfalse;
    VectorCopy(cl->ps.origin, oc->prevOrigin);
    oc->prevCmdTime = cl->ps.commandTime;
    oc->platProgress = 0;  // platforms: a respawn restarts the colour
    oc->botRun = qfalse;
    oc->botDrawn = qfalse;
    oc->botAimed = qfalse;

    if (cl->ps.pm_type == PM_SPECTATOR || level.intermissionTime) {
        return;
    }

    weapon = oly.event ? oly.event->weapon : WP_GAUNTLET;
    cl->ps.stats[STAT_WEAPONS] = 1 << WP_GAUNTLET;
    for (i = 0; i < MAX_WEAPONS; i++) {
        cl->ps.ammo[i] = 0;
    }
    cl->ps.ammo[WP_GAUNTLET] = -1;
    if (weapon != WP_GAUNTLET) {
        cl->ps.stats[STAT_WEAPONS] |= 1 << weapon;
        cl->ps.ammo[weapon] = -1;
    }
    cl->ps.weapon = weapon;
    cl->ps.weaponstate = WEAPON_READY;
    for (i = 0; i < MAX_POWERUPS; i++) {
        cl->ps.powerups[i] = 0;
    }
    ent->health = cl->ps.stats[STAT_HEALTH] = 100;
    ent->s.armor = cl->ps.stats[STAT_ARMOR] = 0;
}

void OLY_ClientBegin(gentity_t *ent) {
    olyEntry_t *e;
    int clientNum = ent - g_entities;

    if (!OLY_Enabled() || !ent->client) {
        return;
    }
    olyClients[clientNum].warnedUnverified = qfalse;

    // back in the same round: keep the mark already made
    e = OLY_FindEntry(clientNum, trap_GetSteamID(clientNum), qfalse);
    if (e) {
        e->clientNum = clientNum;
        ent->client->ps.persistant[PERS_SCORE] = e->score;
    } else {
        ent->client->ps.persistant[PERS_SCORE] = OLY_NO_SCORE;
    }

    OLY_Print(clientNum, "^3Olympics:^7 short events in rounds; your best attempt in each round counts. "
                         "Commands: oly_pb, oly_top, oly_reset.");
    if (oly.event && oly.phase != OLY_PHASE_IDLE) {
        OLY_Print(clientNum, va("Now: %s. %s", oly.event->title, OLY_Rules(oly.event)));
    }

    // joining a round already under way: free attempts take anyone until the
    // time is up (O-21: a bot added back mid-round must play, as players
    // do); heats and eliminations have started for everyone, so watch until
    // the next event starts
    if (oly.phase == OLY_PHASE_ACTIVE && oly.event->format != OLY_FMT_FREE &&
        ent->client->sess.sessionTeam != TEAM_SPECTATOR) {
        ent->client->ps.pm_type = PM_SPECTATOR;
        ClientSpawn(ent);
        OLY_CenterPrint(clientNum, va("%s is under way\nYou play from the next event", oly.event->title));
    }
}

void OLY_ClientDisconnect(gentity_t *ent) {
    olyEntry_t *e;
    int i, clientNum = ent - g_entities;

    if (!OLY_Enabled()) {
        return;
    }
    for (i = 0; i < oly.numEntries; i++) {
        e = &oly.entries[i];
        if (e->clientNum == clientNum) {
            e->clientNum = -1;
        }
    }
    OLY_ClearLandMark(&olyClients[clientNum]);
    Com_Memset(&olyClients[clientNum], 0, sizeof(olyClients[clientNum]));
}

void OLY_ClientPostThink(gentity_t *ent) {
    gclient_t *cl = ent->client;
    olyClient_t *oc;
    qboolean onGround;
    float hspeed;
    int tbit;

    if (!OLY_Enabled() || !cl) {
        return;
    }
    oc = &olyClients[ent - g_entities];
    onGround = (cl->ps.groundEntityNum != ENTITYNUM_NONE);
    hspeed = sqrt(cl->ps.velocity[0] * cl->ps.velocity[0] + cl->ps.velocity[1] * cl->ps.velocity[1]);
    tbit = cl->ps.eFlags & EF_TELEPORT_BIT;

    if (!OLY_IsPlaying(ent) || cl->ps.pm_type != PM_NORMAL || cl->ps.stats[STAT_HEALTH] <= 0) {
        OLY_ResetAttempt(oc);
    } else {
        if (cl->ps.stats[STAT_HEALTH] < 100) {
            ent->health = cl->ps.stats[STAT_HEALTH] = 100;
        }

        if (onGround && hspeed < OLY_STILL_SPEED && fabs(cl->ps.velocity[2]) < 1.0f) {
            if (!oc->stillSince) {
                oc->stillSince = level.time;
            }
        } else {
            oc->stillSince = 0;
            oc->hinted = qfalse;
        }

        if (oly.event && oly.event->courseRules) {
            // anything goes on a course; a teleport only skips the line checks
            // for the frame that jumped across the map
            if (!OLY_Live()) {
                OLY_ResetAttempt(oc);
                if (ent->waterlevel > 0 && oly.hasStation && oly.phase != OLY_PHASE_IDLE &&
                    (oly.event->station == OLY_STATION_SERIES || oly.event->format == OLY_FMT_ELIM)) {
                    ClientSpawn(ent);  // out of the lava while the round is not live
                }
            } else if (tbit == oc->teleportBit) {
                oly.event->frame(ent, oc, onGround, hspeed);
            }
        } else if (tbit != oc->teleportBit) {
            OLY_Foul(ent, oc, "teleported");
        } else if (cl->ps.jumppad_ent) {
            OLY_Foul(ent, oc, "used a jump pad");
        } else if (ent->waterlevel > 0) {
            OLY_Foul(ent, oc, oc->state >= ATT_RUNNING ? "touched water" : NULL);
        } else if (OLY_Live() && oly.event) {
            oly.event->frame(ent, oc, onGround, hspeed);
        } else {
            OLY_ResetAttempt(oc);
        }
    }

    oc->teleportBit = tbit;
    oc->wasOnGround = onGround;
    VectorCopy(cl->ps.origin, oc->prevOrigin);
    oc->prevCmdTime = cl->ps.commandTime;
    oc->prevVelZ = cl->ps.velocity[2];
    if (onGround) {
        oc->lastGroundTime = level.time;
        VectorCopy(cl->ps.origin, oc->lastGroundOrigin);
    }
}

/*
==============================================================================
Bot pilot (O-13): bots run some events
==============================================================================
*/

// A bot that is still after an attempt, away from the start, goes back the
// way oly_reset takes a player back.
static void OLY_BotBackToStart(gentity_t *ent, olyClient_t *oc) {
    if (oc->stillSince && level.time - oc->stillSince >= OLY_BOT_RESET_WAIT &&
        !(oly.phase == OLY_PHASE_ACTIVE && oly.event->format != OLY_FMT_FREE)) {
        ClientSpawn(ent);
    }
}

// This jump's take-off error for a bot (O-22), drawn once per jump: units
// early (the long jump, oneWay) or early or late (the hurdles), larger the
// lower the bot's skill, scaled by oly_botError.
static float OLY_BotErr(gentity_t *ent, olyClient_t *oc, float maxErr, qboolean oneWay) {
    if (!oc->botDrawn) {
        oc->botDrawn = qtrue;
        oc->botErr = OLY_BotSkillError(BotGetSkill(ent - g_entities), maxErr * oly_botError.value,
                                       oneWay ? random() : crandom());
    }
    return oc->botErr;
}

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

// Called for every bot command (ai_main.c): while Olympics is on, a playing
// bot's command comes from here instead of the bot AI. Events with a pilot
// are run through the same rules as players' commands (the frame functions
// judge them; nothing here makes a mark); in the others, and between
// rounds, the bot stands still facing down the station, out of everyone's
// way (players pass through each other in Olympics). Returns qfalse when the
// bot AI keeps the command: spectators, or oly_botPilot 0.
qboolean OLY_BotCommand(int clientNum, usercmd_t *ucmd) {
    gentity_t *ent = &g_entities[clientNum];
    gclient_t *cl = ent->client;
    olyClient_t *oc;
    float yaw;

    if (!OLY_Enabled() || !oly_botPilot.integer || !cl || !(ent->r.svFlags & SVF_BOT) || !OLY_IsPlaying(ent) ||
        cl->ps.pm_type == PM_SPECTATOR) {
        return qfalse;
    }
    oc = &olyClients[clientNum];
    ucmd->forwardmove = ucmd->rightmove = ucmd->upmove = 0;
    ucmd->buttons = 0;
    ucmd->weapon = cl->ps.weapon;
    yaw = cl->ps.viewangles[YAW];

    if (oly.event && OLY_Live() && cl->ps.pm_type == PM_NORMAL && !strcmp(oly.event->name, "longjump")) {
        OLY_BotLongJump(ent, oc, ucmd, &yaw);  // with a station or without one
    } else if (oly.event && oly.hasStation && OLY_Live() && cl->ps.pm_type == PM_NORMAL) {
        if (!strcmp(oly.event->name, "padjump")) {
            OLY_BotLongJump(ent, oc, ucmd, &yaw);
        } else if (!strcmp(oly.event->name, "timetrial") || !strcmp(oly.event->name, "sprint") ||
                   !strcmp(oly.event->name, "hurdles")) {
            OLY_BotRun(ent, oc, ucmd, &yaw);
        }
    } else if (oly.event && oly.hasStation && oly.event->station != OLY_STATION_SERIES) {
        yaw = oly.station.start.yaw;
    }
    // after a reset ClientSpawn has set new delta angles: use the current ones
    ucmd->angles[PITCH] = (short)(0 - cl->ps.delta_angles[PITCH]);
    ucmd->angles[YAW] = (short)(ANGLE2SHORT(yaw) - cl->ps.delta_angles[YAW]);
    ucmd->angles[ROLL] = (short)(0 - cl->ps.delta_angles[ROLL]);
    return qtrue;
}

// Rocket jumps and pushes keep their knockback but cost no health.
qboolean OLY_AbsorbSelfDamage(gentity_t *targ, gentity_t *attacker) {
    return OLY_Enabled() && targ && targ->client && attacker && (targ == attacker || attacker->client);
}

/*
==============================================================================
Rounds
==============================================================================
*/

// The playlist order. With oly_rotation "category" the events are interleaved
// by category: the first event of each category, then the second of each,
// and so on (categories in order of first appearance in oly_playlist).
static int OLY_BuildRotation(const olyEvent_t **out, int max) {
    char list[MAX_CVAR_VALUE_STRING];
    const olyEvent_t *events[OLY_MAX_PLAYLIST];
    const char *categories[OLY_MAX_PLAYLIST];
    qboolean taken[OLY_MAX_PLAYLIST];
    char *p;
    int numEvents = 0, numCategories = 0, n = 0, i, c;

    Q_strncpyz(list, oly_playlist.string, sizeof(list));
    for (p = strtok(list, " ,"); p && numEvents < OLY_MAX_PLAYLIST; p = strtok(NULL, " ,")) {
        const olyEvent_t *ev = OLY_FindEvent(p);

        if (!ev) {
            G_Printf("olympics: unknown event '%s' in oly_playlist\n", p);
            continue;
        }
        events[numEvents++] = ev;
    }

    if (Q_stricmp(oly_rotation.string, "category")) {
        for (i = 0; i < numEvents && n < max; i++) {
            out[n++] = events[i];
        }
        return n;
    }

    for (i = 0; i < numEvents; i++) {
        taken[i] = qfalse;
        for (c = 0; c < numCategories && strcmp(categories[c], events[i]->category); c++) {
        }
        if (c == numCategories) {
            categories[numCategories++] = events[i]->category;
        }
    }
    while (n < numEvents && n < max) {
        for (c = 0; c < numCategories && n < max; c++) {
            for (i = 0; i < numEvents; i++) {
                if (!taken[i] && !strcmp(events[i]->category, categories[c])) {
                    taken[i] = qtrue;
                    out[n++] = events[i];
                    break;
                }
            }
        }
    }
    return n;
}

// The next playable event: events that need a station this map lacks are skipped.
static const olyEvent_t *OLY_NextEvent(void) {
    const olyEvent_t *rotation[OLY_MAX_PLAYLIST];
    int count = OLY_BuildRotation(rotation, OLY_MAX_PLAYLIST);
    int i;

    for (i = 0; i < count; i++) {
        const olyEvent_t *ev = rotation[oly.playlistPos++ % count];

        if (OLY_EventAvailable(ev)) {
            return ev;
        }
    }
    for (i = 0; i < OLY_NUM_EVENTS; i++) {
        if (OLY_EventAvailable(&olyEvents[i])) {
            if (count) {
                G_Printf("olympics: no event in oly_playlist can be played on this map, playing %s\n",
                         olyEvents[i].name);
            }
            return &olyEvents[i];
        }
    }
    return &olyEvents[0];
}

static int OLY_NumPlaying(void) {
    int i, n = 0;

    for (i = 0; i < level.maxclients; i++) {
        if (OLY_IsPlaying(&g_entities[i])) {
            n++;
        }
    }
    return n;
}

static void OLY_IntroMessage(int clientNum) {
    const olyRecord_t *recs;
    char msg[512];
    int count, pb;

    Com_sprintf(msg, sizeof(msg), "^3%s^7\n%s", oly.event->title, OLY_Rules(oly.event));
    count = OLYR_Board(OLY_POOL_VERIFIED, oly.key, &recs);
    if (count) {
        Q_strcat(msg, sizeof(msg), va("\nRecord: %s (%s^7)", OLY_FormatScore(oly.event->name, recs[0].score),
                                      recs[0].name));
    } else {
        Q_strcat(msg, sizeof(msg), "\nNo record yet");
    }
    pb = OLY_ClientPB(clientNum);
    if (pb != OLY_NO_SCORE) {
        Q_strcat(msg, sizeof(msg), va("\nYour PB: %s", OLY_FormatScore(oly.event->name, pb)));
    }
    OLY_CenterPrint(clientNum, msg);
}

// Everyone's personal best for this event, best first, on one chat line
// ("PBs: a 7.42 m, b none +3 more"). Empty when the event keeps none or
// nobody plays.
static void OLY_PBsLine(char *out, int size) {
    char names[MAX_CLIENTS][MAX_NETNAME + 32];
    const char *items[MAX_CLIENTS];
    int scores[MAX_CLIENTS], order[MAX_CLIENTS];
    int i, n = 0;

    out[0] = '\0';
    if (!oly.event || oly.event->noRecords) {
        return;  // no personal bests in this event
    }
    for (i = 0; i < level.maxclients && n < MAX_CLIENTS; i++) {
        if (OLY_IsPlaying(&g_entities[i])) {
            scores[n] = OLY_ClientPB(i);
            Q_strncpyz(names[n], g_entities[i].client->pers.netname, MAX_NETNAME);
            n++;
        }
    }
    OLY_SortPBs(order, scores, n, oly.event->higherIsBetter);
    for (i = 0; i < n; i++) {
        int k = order[i];
        char *name = names[k];

        Q_strcat(name, sizeof(names[0]), va("^7 %s", scores[k] == OLY_NO_SCORE ? "none"
                                                        : OLY_FormatScore(oly.event->name, scores[k])));
        items[i] = name;
    }
    OLY_JoinListLine("^3PBs:^7", items, n, OLY_CHAT_LINE, out, size);
}

// The PBs line alone (the podium, with the round's new bests).
static void OLY_ChatPBs(void) {
    char text[1024];

    OLY_PBsLine(text, sizeof(text));
    OLY_ChatLines(text);
}

// The intro in the chat, where it stays after the banner goes: at most three
// lines, as a client keeps only the last few for a couple of seconds. The
// rules in one line, the format and the PBs; the banner has the full rules.
static void OLY_ChatIntro(void) {
    char text[1024], how[128], pbs[1024];

    switch (oly.event->format) {
    case OLY_FMT_HEATS:
        Com_sprintf(how, sizeof(how), "^3Format:^7 %d heats of %d seconds, everyone starts on GO; your best counts.",
                    oly.event->heats, oly.event->heatTime);
        break;
    case OLY_FMT_ELIM:
        Com_sprintf(how, sizeof(how), "^3Format:^7 elimination, %d seconds; the longer you last, the better.",
                    OLY_RoundTime(oly.event));
        break;
    default:
        Com_sprintf(how, sizeof(how), "^3Format:^7 %d seconds, as many attempts as you like; your best counts.",
                    OLY_RoundTime(oly.event));
        break;
    }
    OLY_PBsLine(pbs, sizeof(pbs));
    OLY_IntroChat(oly.event->title, OLY_Brief(oly.event), how, pbs, OLY_CHAT_LINE, text, sizeof(text));
    OLY_ChatLines(text);
}

// oly_event: the event the next intro starts, instead of the playlist's
static const olyEvent_t *olyForcedEvent;

static void OLY_StartIntro(void) {
    int i;

    const olyStation_t *st;

    oly.event = olyForcedEvent ? olyForcedEvent : OLY_NextEvent();
    olyForcedEvent = NULL;
    oly.runUp = oly_runUp.integer;
    oly.strafeTime = oly_strafeTime.integer;
    st = OLY_EventStation(oly.event, &oly.useRaceCourse);
    oly.hasStation = (st != NULL);
    if (st) {
        oly.station = *st;
    } else {
        Com_Memset(&oly.station, 0, sizeof(oly.station));
    }
    OLY_ComputeRulesHash(oly.rulesHash, sizeof(oly.rulesHash));
    OLY_BuildKey(oly.event, st, oly.useRaceCourse, oly.key, sizeof(oly.key));

    OLY_FreeMarkers();
    OLY_ResetRings();
    if (oly.hasStation && oly.event->markName) {
        if (oly.event->station == OLY_STATION_COURSE) {
            OLY_LineMarkers(&oly.station.start, oly.station.width);
        } else {
            OLY_Marker(&oly.station.start, 0);  // where to stand
        }
        OLY_LineMarkers(&oly.station.mark, oly.station.width);
    }
    oly.numEntries = 0;
    oly.phase = OLY_PHASE_INTRO;
    oly.phaseEnd = level.time + oly_introTime.integer * 1000;
    oly.introReprint = level.time + OLY_INTRO_REPRINT;
    oly.lastCountdown = 0;

    G_LogPrintf("Olympics: intro %s (%s)\n", oly.event->name, oly.key);

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        if (!ent->inuse || !ent->client || ent->client->pers.connected != CON_CONNECTED) {
            continue;
        }
        ent->client->ps.persistant[PERS_SCORE] = OLY_NO_SCORE;
        OLY_ClearLandMark(&olyClients[i]);
        olyClients[i].warnedUnverified = qfalse;
        olyClients[i].series = 0;
        olyClients[i].out = qfalse;
        olyClients[i].held = qfalse;
        if (OLY_IsPlaying(ent)) {
            // players who waited out the last round join now; everyone gets
            // a fresh start with this event's loadout
            if (ent->client->ps.pm_flags & PMF_FOLLOW) {
                StopFollowing(ent);
            }
            ent->client->ps.pm_type = PM_NORMAL;
            ClientSpawn(ent);
        }
        if (!(ent->r.svFlags & SVF_BOT)) {
            OLY_IntroMessage(i);
        }
    }
    CalculateRanks();
    OLY_ChatIntro();  // after the respawns: the PBs line lists who plays now
}

// The intro banner stays up for the whole intro: a centre print fades after
// cg_centertime, so it is sent again before that.
static void OLY_RepeatIntro(void) {
    int i;

    if (level.time < oly.introReprint || oly.phaseEnd - level.time < 500) {
        return;
    }
    oly.introReprint = level.time + OLY_INTRO_REPRINT;
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        if (ent->inuse && ent->client && ent->client->pers.connected == CON_CONNECTED &&
            !(ent->r.svFlags & SVF_BOT)) {
            OLY_IntroMessage(i);
        }
    }
}

// Everyone who plays this round, back to the start with a clean slate.
static void OLY_RespawnPlayers(void) {
    int i;

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        OLY_ResetAttempt(&olyClients[i]);
        olyClients[i].series = 0;
        olyClients[i].out = qfalse;
        if (OLY_IsPlaying(ent) && ent->client->ps.pm_type != PM_SPECTATOR) {
            ent->client->ps.pm_type = PM_NORMAL;
            ClientSpawn(ent);
        }
    }
}

static void OLY_StartPractice(void) {
    oly.phase = OLY_PHASE_PRACTICE;
    oly.phaseEnd = level.time + oly_practiceTime.integer * 1000;
    G_LogPrintf("Olympics: practice %s (%s)\n", oly.event->name, oly.key);
    trap_SendServerCommand(-1, va("cp \"^3PRACTICE^7 %d seconds\n%s\nMarks count from GO\"", oly_practiceTime.integer,
                                  oly.event->title));
}

// Heats: everyone back behind the start, frozen, and a countdown to GO.
static void OLY_StartHeat(void) {
    int i;

    oly.heat++;
    oly.heatRunning = qfalse;
    oly.heatEnd = level.time + 3000;
    oly.heatCount = 0;
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        OLY_ResetAttempt(&olyClients[i]);
        olyClients[i].held = qfalse;
        if (OLY_IsPlaying(ent) && ent->client->ps.pm_type != PM_SPECTATOR) {
            ent->client->ps.pm_type = PM_NORMAL;
            ClientSpawn(ent);
            ent->client->ps.pm_type = PM_FREEZE;
            olyClients[i].held = qtrue;
        }
    }
}

static void OLY_HeatGo(void) {
    int i;

    oly.heatRunning = qtrue;
    oly.heatEnd = level.time + oly.event->heatTime * 1000;
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        if (olyClients[i].held && OLY_IsPlaying(ent) && ent->client->ps.pm_type != PM_SPECTATOR) {
            ent->client->ps.pm_type = PM_NORMAL;
            olyClients[i].state = ATT_RUNNING;
            olyClients[i].startTime = -1;  // set on the player's first move
        }
        olyClients[i].held = qfalse;
    }
    trap_SendServerCommand(-1, va("cp \"^2GO!^7\nHeat %d of %d\"", oly.heat, oly.event->heats));
}

static qboolean OLY_AnyRunning(void) {
    int i;

    for (i = 0; i < level.maxclients; i++) {
        if (OLY_IsPlaying(&g_entities[i]) && olyClients[i].state == ATT_RUNNING) {
            return qtrue;
        }
    }
    return qfalse;
}

// Elimination: the platform pieces an arena map marks with targetname
// oly_shrink1, oly_shrink2... (movers such as func_door, outermost first).
#define OLY_MAX_RINGS 8

void Use_BinaryMover(gentity_t *ent, gentity_t *other, gentity_t *activator);
void SetMoverState(gentity_t *ent, moverState_t moverState, int time);

static int OLY_NumRings(void) {
    int k;

    for (k = 0; k < OLY_MAX_RINGS && G_Find(NULL, FOFS(targetname), va("oly_shrink%d", k + 1)); k++) {
    }
    return k;
}

static void OLY_DropRing(int k) {
    gentity_t *m = NULL;
    char name[32];

    Com_sprintf(name, sizeof(name), "oly_shrink%d", k);
    while ((m = G_Find(m, FOFS(targetname), name)) != NULL) {
        if (m->s.eType == ET_MOVER && m->moverState == MOVER_POS1) {
            Use_BinaryMover(m, m, m);
        }
    }
}

// Every ring back in place at once, with no return pending.
static void OLY_ResetRings(void) {
    gentity_t *m;
    char name[32];
    int k;

    for (k = 1; k <= OLY_MAX_RINGS; k++) {
        Com_sprintf(name, sizeof(name), "oly_shrink%d", k);
        for (m = NULL; (m = G_Find(m, FOFS(targetname), name)) != NULL;) {
            if (m->s.eType == ET_MOVER && m->moverState != MOVER_POS1) {
                SetMoverState(m, MOVER_POS1, level.time);
                m->nextthink = 0;
            }
        }
    }
    oly.ringsDropped = 0;
}

static void OLY_StartActive(void) {
    int roundTime = OLY_RoundTime(oly.event);

    OLY_RespawnPlayers();
    OLY_ResetRings();
    oly.phase = OLY_PHASE_ACTIVE;
    oly.activeStart = level.time;
    oly.lastCountdown = 0;
    G_LogPrintf("Olympics: active %s (%s)\n", oly.event->name, oly.key);
    switch (oly.event->format) {
    case OLY_FMT_HEATS:
        oly.heat = 0;
        oly.phaseEnd = level.time + oly.event->heats * (3 + oly.event->heatTime) * 1000;  // for oly_status
        OLY_StartHeat();
        break;
    case OLY_FMT_ELIM:
        oly.phaseEnd = level.time + roundTime * 1000;
        oly.aliveAtStart = OLY_NumAlive();
        trap_SendServerCommand(-1, va("cp \"^2GO!^7 %s\nLast one standing\"", oly.event->title));
        break;
    default:
        oly.phaseEnd = level.time + roundTime * 1000;
        trap_SendServerCommand(-1, va("cp \"^2GO!^7 %s\n%d seconds, best attempt counts\"", oly.event->title,
                                      roundTime));
        break;
    }
}

// The competition is over: survivors of an elimination get their mark, then results.
static void OLY_FinishActive(void) {
    int i;

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        olyClients[i].held = qfalse;
        if (!OLY_IsPlaying(ent)) {
            continue;
        }
        if (ent->client->ps.pm_type == PM_FREEZE) {
            ent->client->ps.pm_type = PM_NORMAL;
        }
        if (oly.event->format == OLY_FMT_ELIM && ent->client->ps.pm_type == PM_NORMAL && !olyClients[i].out) {
            // lasted to the end: ahead of anyone who fell at the same moment
            OLY_RecordMark(ent, &olyClients[i], level.time - oly.activeStart + 1, qtrue);
        }
    }
    OLY_EndRound(qtrue);
    OLY_ChatPBs();  // with this round's new bests
    oly.phase = OLY_PHASE_PODIUM;
    oly.phaseEnd = level.time + oly_podiumTime.integer * 1000;
    G_LogPrintf("Olympics: podium %s (%s)\n", oly.event->name, oly.key);
}

// Heats and eliminations run on their own clock inside the competition.
// Returns qtrue when the competition is over.
static qboolean OLY_RunFormat(void) {
    int left;

    switch (oly.event->format) {
    case OLY_FMT_HEATS:
        if (level.time >= oly.phaseEnd) {
            return qtrue;  // the time for all heats is up
        }
        if (oly.heatRestart) {
            oly.heatRestart = qfalse;
            oly.heat--;
            oly.phaseEnd += (3 + oly.event->heatTime) * 1000;
            G_LogPrintf("Olympics: heat again %s %d\n", oly.event->name, oly.heat + 1);
            OLY_ChatLines("Olympics: the heat is run again after the pause.");
            OLY_StartHeat();
            return qfalse;
        }
        if (!oly.heatRunning) {
            left = (oly.heatEnd - level.time + 999) / 1000;
            if (left > 0 && left != oly.heatCount) {
                oly.heatCount = left;
                trap_SendServerCommand(-1, va("cp \"Heat %d of %d\n^3%d\"", oly.heat, oly.event->heats, left));
            }
            if (level.time >= oly.heatEnd) {
                OLY_HeatGo();
            }
            return qfalse;
        }
        if (level.time < oly.heatEnd && OLY_AnyRunning()) {
            return qfalse;
        }
        if (oly.heat < oly.event->heats) {
            OLY_StartHeat();
            return qfalse;
        }
        return qtrue;
    case OLY_FMT_ELIM: {
        int rings = OLY_NumRings();
        int period = OLY_RoundTime(oly.event) * 1000 / (rings + 1);
        int alive = OLY_NumAlive();

        // the platform shrinks in steps over the round
        while (oly.ringsDropped < rings && level.time - oly.activeStart >= (oly.ringsDropped + 1) * period) {
            OLY_DropRing(++oly.ringsDropped);
            trap_SendServerCommand(-1, "cp \"^1The platform shrinks!\"");
        }
        if (OLY_ElimOver(oly.aliveAtStart, alive)) {
            return qtrue;
        }
        return level.time >= oly.phaseEnd;
    }
    default:
        return level.time >= oly.phaseEnd;
    }
}

static int QDECL OLY_SortEntries(const void *a, const void *b) {
    const olyEntry_t *ea = (const olyEntry_t *)a;
    const olyEntry_t *eb = (const olyEntry_t *)b;
    int c = OLY_CompareScores(ea->score, eb->score);

    if (c) {
        return c;
    }
    return ea->scoreTime - eb->scoreTime;
}

// complete: the round ran its full time. A round cut short (map change or
// restart) credits attempts but gives no medals, so restarts cannot farm them.
static void OLY_EndRound(qboolean complete) {
    static const char *places[] = {"^31st^7", "^72nd^7", "^13rd^7"};
    olyEntry_t ranked[OLY_MAX_ENTRIES];
    qboolean bots[OLY_MAX_ENTRIES];
    int medalOf[OLY_MAX_ENTRIES];
    char podium[512], table[2048];
    int i, n = 0;
    qboolean medals;

    for (i = 0; i < oly.numEntries; i++) {
        olyEntry_t *e = &oly.entries[i];

        if (e->score == OLY_NO_SCORE) {
            continue;
        }
        // Steam may have confirmed the player after their best mark
        if (!e->storable && e->clientNum >= 0 && e->steamId) {
            char hash[16];
            uint64_t id;
            int pool = OLY_ClientStore(e->clientNum, e->steamId, &id);

            OLY_ComputeRulesHash(hash, sizeof(hash));
            if (pool >= 0 && !strcmp(hash, oly.rulesHash)) {
                e->storable = qtrue;
                e->pool = (olyPool_t)pool;
                e->recordId = id;
                if (!oly.event->noRecords) {
                    OLYR_Submit(e->pool, e->recordId, e->name, oly.key, e->score);
                }
            }
        }
        ranked[n++] = *e;
    }
    qsort(ranked, n, sizeof(ranked[0]), OLY_SortEntries);
    for (i = 0; i < n; i++) {
        bots[i] = ranked[i].bot;
    }
    // bots are ranked with everyone, but neither take a medal nor count for the minimum
    medals = OLY_AssignMedals(bots, n, complete, oly_minMedalPlayers.integer, medalOf);

    // the chat gets the table per client (OLY_ChatLines): a dedicated console
    // shows the round's results once, as the log lines below
    G_LogPrintf("Olympics: results %s, %d players\n", oly.key, n);
    if (!n) {
        OLY_ChatLines(va("^3Olympics:^7 %s ended with no valid marks.", oly.event->title));
        trap_SendServerCommand(-1, va("cp \"%s\nNo valid marks\"", oly.event->title));
        return;
    }

    Com_sprintf(table, sizeof(table), "^3Olympics: results for %s%s^7\n", oly.event->title,
                medals ? "" : (complete ? " (no medals: too few players)" : " (round cut short: no medals)"));
    Com_sprintf(podium, sizeof(podium), "^3%s^7", oly.event->title);
    for (i = 0; i < n; i++) {
        olyEntry_t *e = &ranked[i];
        olyMedal_t medal = (olyMedal_t)medalOf[i];
        const char *score = OLY_FormatScore(oly.event->name, e->score);

        if (i < 10) {
            Q_strcat(table, sizeof(table), va("  %2d. %s^7  %s  (%d attempts)%s%s\n", i + 1, e->name, score,
                                              e->attempts, e->bot ? "  (bot)" : "",
                                              e->clientNum < 0 ? "  (left)" : ""));
        }
        if (medal != OLY_MEDAL_NONE) {
            Q_strcat(podium, sizeof(podium), va("\n%s %s^7  %s", places[medal - OLY_MEDAL_GOLD], e->name, score));
        } else if (!medals && i < 3) {
            Q_strcat(podium, sizeof(podium), va("\n%s %s^7  %s", places[i], e->name, score));
        }
        G_LogPrintf("Olympics: %d %llu %s %d\n", i + 1, (unsigned long long)e->steamId, e->name, e->score);
        if (e->storable) {
            OLYR_RoundResult(e->pool, e->recordId, e->name, oly.key, e->attempts, medal);
        }
    }
    OLY_ChatLines(table);
    trap_SendServerCommand(-1, va("cp \"%s\"", podium));
}

// Ends the current phase and starts the next one. The frame calls it when a
// phase's time is up; oly_next calls it at once, so quick calls step one phase
// each and none is lost or skipped.
static void OLY_NextPhase(void) {
    switch (oly.phase) {
    case OLY_PHASE_IDLE:
        OLY_StartIntro();
        break;
    case OLY_PHASE_INTRO:
        if (oly_practiceTime.integer > 0) {
            OLY_StartPractice();
        } else {
            OLY_StartActive();
        }
        break;
    case OLY_PHASE_PRACTICE:
        OLY_StartActive();
        break;
    case OLY_PHASE_ACTIVE:
        OLY_FinishActive();
        break;
    case OLY_PHASE_PODIUM:
        if (OLY_NumPlaying() > 0) {
            OLY_StartIntro();
        } else {
            oly.phase = OLY_PHASE_IDLE;
        }
        break;
    }
}

// oly_cur (CS_OLY_CUR): the event and phase, for the cgame to show marks with
// their unit and the event's title. A configstring of its own rather than a
// serverinfo key: it changes a few times a round, and each serverinfo change
// resends the whole serverinfo to every client (and to server browsers).
// Sent only when it changes; commands that change the phase (oly_next,
// oly_event) are published on the next frame.
static char olyCurSent[MAX_STRING_CHARS];

static void OLY_PublishCur(void) {
    char cur[MAX_STRING_CHARS];
    const olyEvent_t *ev = oly.event;

    if (ev) {
        OLY_FormatCur(cur, sizeof(cur), ev->name, ev->unit, ev->decimals, ev->higherIsBetter,
                      olyPhaseNames[oly.phase], ev->title);
    } else {
        cur[0] = '\0';
    }
    if (strcmp(cur, olyCurSent)) {
        Q_strncpyz(olyCurSent, cur, sizeof(olyCurSent));
        trap_SetConfigstring(CS_OLY_CUR, cur);
    }
}

static void OLY_RunPhases(void) {
    int i, left;


    for (i = 0; i < level.maxclients; i++) {
        if (olyClients[i].landMark && level.time >= olyClients[i].landMarkEnd) {
            OLY_ClearLandMark(&olyClients[i]);
        }
    }

    if (level.intermissionTime || level.intermissionQueued) {
        if (oly.phase == OLY_PHASE_ACTIVE) {
            OLY_EndRound(qfalse);
        }
        oly.phase = OLY_PHASE_IDLE;
        return;
    }
    if (level.timePauseBegin) {
        // attempts in progress are dropped: their timers do not stop
        oly.phaseEnd += level.frametime;
        oly.heatEnd += level.frametime;
        oly.activeStart += level.frametime;
        if (oly.phase == OLY_PHASE_ACTIVE && oly.event && oly.event->format == OLY_FMT_HEATS && oly.heatRunning) {
            oly.heatRestart = qtrue;  // runners' clocks kept going: the heat starts over
        }
        for (i = 0; i < level.maxclients; i++) {
            OLY_ResetAttempt(&olyClients[i]);
        }
        return;
    }

    switch (oly.phase) {
    case OLY_PHASE_IDLE:
        if (OLY_NumPlaying() > 0) {
            OLY_StartIntro();
        }
        break;
    case OLY_PHASE_INTRO:
        OLY_RepeatIntro();
        if (level.time >= oly.phaseEnd) {
            OLY_NextPhase();
        }
        break;
    case OLY_PHASE_PRACTICE:
        left = (oly.phaseEnd - level.time + 999) / 1000;
        if (left <= 3 && left > 0 && left != oly.lastCountdown) {
            oly.lastCountdown = left;
            trap_SendServerCommand(-1, va("cp \"%s starts in\n^3%d\"", oly.event->title, left));
        }
        if (level.time >= oly.phaseEnd) {
            OLY_NextPhase();
        }
        break;
    case OLY_PHASE_ACTIVE:
        if (oly.event->format != OLY_FMT_HEATS) {
            left = (oly.phaseEnd - level.time + 999) / 1000;
            if ((left == 30 || left == 10) && left != oly.lastCountdown && OLY_RoundTime(oly.event) > left) {
                oly.lastCountdown = left;
                G_LogPrintf("Olympics: left %s %d\n", oly.event->name, left);
                OLY_ChatLines(va("^3Olympics:^7 %d seconds left in %s", left, oly.event->title));
            }
        }
        if (OLY_RunFormat()) {
            OLY_NextPhase();
        }
        break;
    case OLY_PHASE_PODIUM:
        if (level.time >= oly.phaseEnd) {
            OLY_NextPhase();
        }
        break;
    }
}

static void OLY_UpdateCvars(void) {
    int i;

    for (i = 0; i < (int)ARRAY_LEN(olyCvars); i++) {
        trap_Cvar_Update(olyCvars[i].vmCvar);
    }
}

void OLY_RunFrame(void) {
    OLY_UpdateCvars();
    if (!OLY_Enabled()) {
        return;
    }
    OLY_RunPhases();
    OLY_PublishCur();
}

/*
==============================================================================
Setup and commands
==============================================================================
*/

void OLY_RegisterCvars(void) {
    int i;

    for (i = 0; i < (int)ARRAY_LEN(olyCvars); i++) {
        trap_Cvar_Register(olyCvars[i].vmCvar, olyCvars[i].name, olyCvars[i].def, olyCvars[i].flags);
    }
}

void OLY_Init(void) {
    int i;

    Com_Memset(&oly, 0, sizeof(oly));
    Com_Memset(olyClients, 0, sizeof(olyClients));
    // a map_restart keeps the configstrings: start from no event
    olyCurSent[0] = '\0';
    trap_SetConfigstring(CS_OLY_CUR, "");
    if (!oly_enable.integer) {
        return;
    }
    if (g_gametype.integer != GT_RACE) {
        G_Printf("olympics: oly_enable needs g_gametype %d (race); disabled\n", GT_RACE);
        return;
    }
    if (!pmove_NoPlayerClip.integer) {
        trap_Cvar_Set("pmove_noPlayerClip", "1");
        oly.forcedNoPlayerClip = qtrue;  // restored on shutdown
        G_Printf("olympics: set pmove_noPlayerClip 1 so players pass through each other\n");
    }
    if (g_engineApiVersion < GAME_API_STEAM_AUTH) {
        G_Printf("olympics: this engine cannot confirm Steam ids; marks are %s\n",
                 oly_requireSteamAuth.integer ? "not saved" : "saved as unverified");
    }
    OLY_ComputeRulesHash(oly.rulesHash, sizeof(oly.rulesHash));
    oly.markerModel = G_ModelIndex(OLY_MARKER_MODEL);
    oly.landMarkModel = G_ModelIndex(OLY_LANDMARK_MODEL);
    OLYS_Load();
    OLYR_Init();
    for (i = 0; i < OLY_NUM_EVENTS; i++) {
        // the intro's first chat line is "Title: brief" (OLY_IntroChat cuts it)
        if (Q_PrintStrlen(olyEvents[i].title) + 2 + (int)strlen(olyEvents[i].brief) > OLY_CHAT_LINE) {
            G_Printf("olympics: brief of %s is too long for one chat line\n", olyEvents[i].name);
        }
    }
    G_Printf("olympics: enabled, playlist \"%s\", physics hash %s\n", oly_playlist.string, oly.rulesHash);
}

void OLY_Shutdown(void) {
    if (OLY_Enabled() && oly.phase == OLY_PHASE_ACTIVE && !level.intermissionTime) {
        // map change mid-round: credit attempts, no medals
        OLY_EndRound(qfalse);
    }
    oly.phase = OLY_PHASE_IDLE;
    if (oly.forcedNoPlayerClip) {
        // the next map may not run Olympics; it sets this again if it does
        trap_Cvar_Set("pmove_noPlayerClip", "0");
        oly.forcedNoPlayerClip = qfalse;
    }
}

static void OLY_Cmd_Top(gentity_t *ent) {
    char arg[MAX_TOKEN_CHARS];
    char key[OLY_KEY_LEN];
    const olyEvent_t *ev = oly.event;
    const olyRecord_t *recs;
    int clientNum = ent - g_entities;
    int pool, count, i;

    trap_Argv(1, arg, sizeof(arg));
    if (arg[0]) {
        ev = OLY_FindEvent(arg);
        if (!ev) {
            OLY_Print(clientNum, "Unknown event. Events: longjump, padjump, strafe, strafejump, rjhigh, timetrial, hurdles, sprint, platforms, icefall.");
            return;
        }
    }
    if (!ev) {
        ev = &olyEvents[0];
    }
    if (ev == oly.event && oly.phase != OLY_PHASE_IDLE) {
        Q_strncpyz(key, oly.key, sizeof(key));
    } else {
        qboolean raceCourse;
        const olyStation_t *st = OLY_EventStation(ev, &raceCourse);

        OLY_BuildKey(ev, st, raceCourse, key, sizeof(key));
    }
    for (pool = 0; pool < OLY_NUM_POOLS; pool++) {
        count = OLYR_Board((olyPool_t)pool, key, &recs);
        if (pool != OLY_POOL_VERIFIED && !count) {
            continue;
        }
        OLY_Print(clientNum, va("Server top %d, %s%s (%s):", OLYR_TOP, ev->title,
                                pool == OLY_POOL_UNVERIFIED ? ", unverified" :
                                pool == OLY_POOL_GUID ? ", no Steam id" : "", key));
        if (!count) {
            OLY_Print(clientNum, "  (no marks yet)");
        }
        for (i = 0; i < count; i++) {
            OLY_Print(clientNum, va("  %2d. %s^7  %s  %.10s", i + 1, recs[i].name,
                                    OLY_FormatScore(ev->name, recs[i].score), recs[i].date));
        }
    }
}

static void OLY_Cmd_PB(gentity_t *ent) {
    char arg[MAX_TOKEN_CHARS];
    int clientNum = ent - g_entities;
    uint64_t steamId = trap_GetSteamID(clientNum);
    uint64_t id;
    int pool = OLY_ClientStore(clientNum, steamId, &id);

    if (pool < 0) {
        OLY_Print(clientNum, va("No personal bests: %s", OLY_StoreProblem(steamId)));
        return;
    }
    trap_Argv(1, arg, sizeof(arg));
    OLYR_PrintPersonalBests(ent, (olyPool_t)pool, id, arg);
}

/*
==============================================================================
Stations: placed in game by an admin, kept per map
==============================================================================
*/

static qboolean OLY_IsAdmin(const gentity_t *ent) {
    return ent->client->pers.localClient || ent->client->sess.privileges >= 2;
}

static void OLY_FormatPoint(const olyPoint_t *pt, char *out, int size) {
    if (pt->set) {
        Com_sprintf(out, size, "(%.0f %.0f %.0f) facing %.0f", pt->origin[0], pt->origin[1], pt->origin[2], pt->yaw);
    } else {
        Q_strncpyz(out, "not set", size);
    }
}

// clientNum -1 prints to the server console
static void OLY_PrintStation(int clientNum, const olyStation_t *st) {
    const olyEvent_t *ev = OLY_FindEvent(st->event);
    char start[64], mark[64], line[256];

    OLY_FormatPoint(&st->start, start, sizeof(start));
    OLY_FormatPoint(&st->mark, mark, sizeof(mark));
    if (st->numSeries) {
        Com_sprintf(line, sizeof(line), "  %s: %d platform series, first start %s", st->event, st->numSeries, start);
    } else if (ev && !ev->markName) {
        Com_sprintf(line, sizeof(line), "  %s: start %s", st->event, start);
    } else {
        Com_sprintf(line, sizeof(line), "  %s: start %s, %s %s, width %.0f%s", st->event, start,
                    ev && ev->markName ? ev->markName : "mark", mark, st->width,
                    st->start.set && st->mark.set ? "" : " ^3(incomplete)^7");
    }
    if (clientNum < 0) {
        G_Printf("%s\n", line);
    } else {
        OLY_Print(clientNum, line);
    }
}

static void OLY_ListStations(int clientNum) {
    char mapname[MAX_QPATH];
    char line[128];
    int i;

    trap_Cvar_VariableStringBuffer("mapname", mapname, sizeof(mapname));
    Com_sprintf(line, sizeof(line), "Olympics stations on %s: %d%s", mapname, OLYS_Count(),
                OLYS_Dirty() ? " (changed, not saved: oly_save)" : "");
    if (clientNum < 0) {
        G_Printf("%s\n", line);
    } else {
        OLY_Print(clientNum, line);
    }
    for (i = 0; i < OLYS_Count(); i++) {
        OLY_PrintStation(clientNum, OLYS_At(i));
    }
    if (level.numRacePoints > 0) {
        if (clientNum < 0) {
            G_Printf("  (the map's race course can host the time trial)\n");
        } else {
            OLY_Print(clientNum, "  (the map's race course can host the time trial)");
        }
    }
}

// Lines snap to the nearest 45 degrees when placed within 3 of it.
static float OLY_PlaceYaw(float yaw) {
    float snapped;

    yaw = AngleNormalize360((float)floor(yaw + 0.5f));
    snapped = 45.0f * (float)floor(yaw / 45.0f + 0.5f);
    if (fabs(yaw - snapped) <= 3.0f) {
        yaw = AngleNormalize360(snapped);
    }
    return yaw;
}

static void OLY_Cmd_Place(gentity_t *ent) {
    char evName[MAX_TOKEN_CHARS], what[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];
    int clientNum = ent - g_entities;
    gclient_t *cl = ent->client;
    const olyEvent_t *ev;
    olyStation_t *st;
    olyPoint_t *pt = NULL;
    float width = 0;
    int i;

    if (!OLY_IsAdmin(ent)) {
        OLY_Print(clientNum, "Only admins can place Olympics stations.");
        return;
    }
    trap_Argv(1, evName, sizeof(evName));
    trap_Argv(2, what, sizeof(what));
    trap_Argv(3, value, sizeof(value));
    ev = OLY_FindEvent(evName);
    if (ev && ev->stationName) {
        OLY_Print(clientNum, va("%s is played on the %s station: place that one.", ev->name, ev->stationName));
        return;
    }
    if (ev && ev->station == OLY_STATION_SERIES) {
        OLY_Print(clientNum, va("The %s series come with the map's station file (olympics/maps/<map>.json).",
                                ev->name));
        return;
    }
    if (!ev || ev->station == OLY_STATION_NONE) {
        OLY_Print(clientNum, "Usage: oly_place <event> <point>, standing where the point goes and facing the "
                             "direction of travel. Events with stations:");
        for (i = 0; i < OLY_NUM_EVENTS; i++) {
            const olyEvent_t *e = &olyEvents[i];

            if (e->station == OLY_STATION_NONE || e->station == OLY_STATION_SERIES || e->stationName) {
                continue;
            }
            if (e->markName) {
                OLY_Print(clientNum, va("  %s: start, %s, width <units>", e->name, e->markName));
            } else {
                OLY_Print(clientNum, va("  %s: start", e->name));
            }
        }
        return;
    }
    if (!ev->markName && Q_stricmp(what, "start")) {
        OLY_Print(clientNum, va("Usage: oly_place %s start", ev->name));
        return;
    }
    if (!Q_stricmp(what, "width")) {
        width = atof(value);
        if (width < 16 || width > 2048) {
            OLY_Print(clientNum, "Width (half the line's length) must be 16 to 2048 units.");
            return;
        }
    } else if (Q_stricmp(what, "start") && (!ev->markName || Q_stricmp(what, ev->markName))) {
        OLY_Print(clientNum, va("Usage: oly_place %s start|%s|width <units>", ev->name, ev->markName));
        return;
    } else if (cl->ps.groundEntityNum == ENTITYNUM_NONE || cl->ps.pm_type != PM_NORMAL) {
        OLY_Print(clientNum, "Stand on the floor (not spectating) to place a point.");
        return;
    }

    st = OLYS_Edit(ev->name, qtrue);
    if (!st) {
        OLY_Print(clientNum, "This map has too many stations.");
        return;
    }
    if (width > 0) {
        st->width = width;
    } else {
        pt = !Q_stricmp(what, "start") ? &st->start : &st->mark;
        for (i = 0; i < 3; i++) {
            pt->origin[i] = (float)floor(cl->ps.origin[i] + 0.5f);
        }
        pt->yaw = OLY_PlaceYaw(cl->ps.viewangles[YAW]);
        pt->set = qtrue;
    }
    OLY_PrintStation(clientNum, st);
    if (ev->markName && st->start.set && st->mark.set) {
        float length = OLY_StationLength(st);

        if (length < OLY_MIN_STATION_LENGTH) {
            OLY_Print(clientNum, va("^3The %s must be at least %.0f units ahead of the start (now %.0f), facing the "
                                    "same way; the station is not used until then.",
                                    ev->markName, OLY_MIN_STATION_LENGTH, length));
        } else {
            OLY_Print(clientNum, va("Start to %s: %.0f units. Used from the next %s round; oly_save keeps it.",
                                    ev->markName, length, ev->name));
        }
    }
}

static void OLY_Cmd_Remove(gentity_t *ent) {
    char evName[MAX_TOKEN_CHARS];
    int clientNum = ent - g_entities;

    if (!OLY_IsAdmin(ent)) {
        OLY_Print(clientNum, "Only admins can remove Olympics stations.");
        return;
    }
    trap_Argv(1, evName, sizeof(evName));
    if (OLYS_Remove(evName)) {
        OLY_Print(clientNum, va("Station %s removed; oly_save to keep the change.", evName));
    } else {
        OLY_Print(clientNum, "No such station. oly_stations lists them.");
    }
}

static void OLY_Cmd_Save(int clientNum) {
    const char *msg = OLYS_Save() ? "Olympics stations saved." : "^1Could not save the Olympics stations.";

    if (clientNum < 0) {
        G_Printf("%s\n", msg);
    } else {
        OLY_Print(clientNum, msg);
    }
}

qboolean OLY_ClientCommand(gentity_t *ent, const char *cmd) {
    if (Q_stricmpn(cmd, "oly_", 4)) {
        return qfalse;
    }
    if (!OLY_Enabled()) {
        OLY_Print(ent - g_entities, "Olympics is not enabled on this server.");
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_top")) {
        OLY_Cmd_Top(ent);
    } else if (!Q_stricmp(cmd, "oly_pb")) {
        OLY_Cmd_PB(ent);
    } else if (!Q_stricmp(cmd, "oly_reset")) {
        if (oly.phase == OLY_PHASE_ACTIVE && oly.event && oly.event->format != OLY_FMT_FREE) {
            OLY_Print(ent - g_entities, "No restarts during heats or an elimination.");
        } else if (OLY_IsPlaying(ent)) {
            ClientSpawn(ent);
        }
    } else if (!Q_stricmp(cmd, "oly_stations")) {
        OLY_ListStations(ent - g_entities);
    } else if (!Q_stricmp(cmd, "oly_place")) {
        OLY_Cmd_Place(ent);
    } else if (!Q_stricmp(cmd, "oly_remove")) {
        OLY_Cmd_Remove(ent);
    } else if (!Q_stricmp(cmd, "oly_save")) {
        if (OLY_IsAdmin(ent)) {
            OLY_Cmd_Save(ent - g_entities);
        } else {
            OLY_Print(ent - g_entities, "Only admins can save Olympics stations.");
        }
    } else {
        OLY_Print(ent - g_entities, "Olympics commands: oly_top [event], oly_pb [event], oly_reset, oly_stations. "
                                    "Admins: oly_place, oly_remove, oly_save");
    }
    return qtrue;
}

qboolean OLY_ConsoleCommand(const char *cmd) {
    // "set oly_introTime 5; oly_event longjump" in one go: the intro must see
    // the new value, not the one from the last frame
    OLY_UpdateCvars();
    if (!Q_stricmp(cmd, "oly_save") || !Q_stricmp(cmd, "oly_stations")) {
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
        } else if (!Q_stricmp(cmd, "oly_save")) {
            OLY_Cmd_Save(-1);
        } else {
            OLY_ListStations(-1);
        }
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_next")) {
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
        } else if (level.intermissionTime || level.intermissionQueued) {
            G_Printf("olympics: intermission, no phase to end\n");
        } else if (level.timePauseBegin) {
            G_Printf("olympics: the game is paused, unpause it first\n");
        } else {
            OLY_NextPhase();  // at once, not on the next frame
        }
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_event")) {
        // jump straight to an event: the current round ends without medals
        char arg[64];
        const olyEvent_t *ev;
        int i;

        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        trap_Argv(1, arg, sizeof(arg));
        ev = OLY_FindEvent(arg);
        if (!ev || !OLY_EventAvailable(ev)) {
            G_Printf("usage: oly_event <name>; on this map:");
            for (i = 0; i < OLY_NUM_EVENTS; i++) {
                if (OLY_EventAvailable(&olyEvents[i])) {
                    G_Printf(" %s", olyEvents[i].name);
                }
            }
            G_Printf("\n");
            return qtrue;
        }
        if (oly.phase == OLY_PHASE_ACTIVE) {
            OLY_EndRound(qfalse);
        }
        olyForcedEvent = ev;
        OLY_StartIntro();
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_status")) {
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        G_Printf("olympics: %s, event %s, key %s, %d s left, %d marks\n", olyPhaseNames[oly.phase],
                 oly.event ? oly.event->name : "-", oly.key[0] ? oly.key : "-",
                 oly.phase == OLY_PHASE_IDLE ? 0 : (oly.phaseEnd - level.time) / 1000, oly.numEntries);
        return qtrue;
    }
    return qfalse;
}
