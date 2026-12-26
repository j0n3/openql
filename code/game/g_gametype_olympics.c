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

#define OLY_MAX_ENTRIES   128
#define OLY_MAX_PLAYLIST  16
#define OLY_STILL_SPEED   5.0f
#define OLY_STILL_TIME    500
#define OLY_RJ_GROUND_GRACE 400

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

static const struct {
    vmCvar_t *vmCvar;
    const char *name;
    const char *def;
    int flags;
} olyCvars[] = {
    {&oly_enable, "oly_enable", "0", CVAR_ARCHIVE | CVAR_LATCH | CVAR_SERVERINFO},
    {&oly_playlist, "oly_playlist", "longjump strafe rjhigh", CVAR_ARCHIVE},
    {&oly_introTime, "oly_introTime", "10", CVAR_ARCHIVE},
    {&oly_roundTime, "oly_roundTime", "120", CVAR_ARCHIVE},
    {&oly_podiumTime, "oly_podiumTime", "10", CVAR_ARCHIVE},
    {&oly_requireSteamAuth, "oly_requireSteamAuth", "1", CVAR_ARCHIVE},
    {&oly_minMedalPlayers, "oly_minMedalPlayers", "2", CVAR_ARCHIVE},
    {&oly_strafeTime, "oly_strafeTime", "5", CVAR_ARCHIVE},
    {&oly_runUp, "oly_runUp", "256", CVAR_ARCHIVE},
    {&oly_rotation, "oly_rotation", "category", CVAR_ARCHIVE},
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

typedef enum {
    OLY_PHASE_IDLE,
    OLY_PHASE_INTRO,
    OLY_PHASE_ACTIVE,
    OLY_PHASE_PODIUM
} olyPhase_t;

typedef enum {
    ATT_IDLE,      // waiting for the player to stand still
    ATT_ARMED,     // standing still, ready to start
    ATT_RUNNING,   // attempt under way, on the ground or in the air
    ATT_AIRBORNE   // long jump: between take-off and landing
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
    float runDist;        // long jump: distance moved since arming
    qboolean warnedUnverified;
} olyClient_t;

struct olyEvent_s;
typedef void (*olyFrameFunc_t)(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);

typedef struct olyEvent_s {
    const char *name;     // playlist and record key name
    const char *category; // rotation alternates categories (oly_rotation "category")
    const char *title;
    const char *rules;
    int version;          // bump when the event's own rules change
    qboolean higherIsBetter;
    qboolean mapScoped;   // false: valid on any map (key uses "*")
    weapon_t weapon;
    const char *unit;
    olyFrameFunc_t frame;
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
    olyPool_t pool;
} olyEntry_t;

static olyClient_t olyClients[MAX_CLIENTS];

static struct {
    olyPhase_t phase;
    int phaseEnd;
    int lastCountdown;
    const olyEvent_t *event;
    char key[OLY_KEY_LEN];
    char rulesHash[16];
    int runUp;            // event parameters, fixed for the whole round
    int strafeTime;
    qboolean forcedNoPlayerClip;
    int playlistPos;
    olyEntry_t entries[OLY_MAX_ENTRIES];
    int numEntries;
} oly;

static void OLY_Strafe(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_LongJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
static void OLY_RocketHigh(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);

static const olyEvent_t olyEvents[] = {
    {"longjump", "jump", "Long jump", "From standing, run up (max %d u) and jump once. Land at take-off height.", 1, qtrue,
     qtrue, WP_GAUNTLET, "m", OLY_LongJump},
    {"strafe", "movement", "Strafe speed", "From standing, reach the top speed you can in %d seconds.", 1, qtrue, qtrue,
     WP_GAUNTLET, "m/s", OLY_Strafe},
    {"rjhigh", "rocket", "Rocket high jump", "One rocket from the ground. Highest point above take-off counts.", 1, qtrue,
     qtrue, WP_ROCKET_LAUNCHER, "m", OLY_RocketHigh},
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
    } else {
        Com_sprintf(out, sizeof(buf[0]), "%d.%02d %s", score / 1000, (score % 1000) / 10, ev ? ev->unit : "");
    }
    return out;
}

static const char *OLY_Rules(const olyEvent_t *ev) {
    static char buf[256];

    if (!strcmp(ev->name, "longjump")) {
        Com_sprintf(buf, sizeof(buf), ev->rules, oly.runUp);
        return buf;
    }
    if (!strcmp(ev->name, "strafe")) {
        Com_sprintf(buf, sizeof(buf), ev->rules, oly.strafeTime);
        return buf;
    }
    return ev->rules;
}

static void OLY_CenterPrint(int clientNum, const char *msg) {
    trap_SendServerCommand(clientNum, va("cp \"%s\"", msg));
}

static void OLY_Print(int clientNum, const char *msg) {
    trap_SendServerCommand(clientNum, va("print \"%s\n\"", msg));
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

static void OLY_BuildKey(const olyEvent_t *ev, char *out, int size) {
    char mapname[MAX_QPATH];

    trap_Cvar_VariableStringBuffer("mapname", mapname, sizeof(mapname));
    Q_strlwr(mapname);
    Com_sprintf(out, size, "%s@%s#r%d-%s", ev->name, ev->mapScoped ? mapname : "*", ev->version, oly.rulesHash);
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

// The pool a client's marks go to, or -1 when they are not saved.
static int OLY_ClientPool(int clientNum, uint64_t steamId) {
    if (!steamId) {
        return -1;
    }
    if (trap_IsSteamAuthenticated(clientNum)) {
        return OLY_POOL_VERIFIED;
    }
    return oly_requireSteamAuth.integer ? -1 : OLY_POOL_UNVERIFIED;
}

static void OLY_Result(gentity_t *ent, olyClient_t *oc, int score) {
    gclient_t *cl = ent->client;
    int clientNum = ent - g_entities;
    uint64_t steamId = trap_GetSteamID(clientNum);
    olyEntry_t *e;
    const char *name = oly.event->name;
    char msg[512];
    int pool, flags = 0;

    OLY_ResetAttempt(oc);
    if (oly.phase != OLY_PHASE_ACTIVE || score == OLY_NO_SCORE) {
        return;
    }

    e = OLY_FindEntry(clientNum, steamId, qtrue);
    if (!e) {
        return;
    }
    Q_strncpyz(e->name, cl->pers.netname, sizeof(e->name));
    e->clientNum = clientNum;
    e->attempts++;

    Com_sprintf(msg, sizeof(msg), "%s: ^3%s^7", oly.event->title, OLY_FormatScore(name, score));

    if (!OLY_Better(score, e->score)) {
        Q_strcat(msg, sizeof(msg), va("\nRound best: %s", OLY_FormatScore(name, e->score)));
        OLY_CenterPrint(clientNum, msg);
        return;
    }

    e->score = score;
    e->scoreTime = level.time;
    cl->ps.persistant[PERS_SCORE] = score;
    CalculateRanks();

    pool = OLY_ClientPool(clientNum, steamId);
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
        flags = OLYR_Submit((olyPool_t)pool, steamId, cl->pers.netname, oly.key, score);
    } else if (steamId && !oc->warnedUnverified) {
        oc->warnedUnverified = qtrue;
        OLY_Print(clientNum, "^3Olympics:^7 your Steam id is not verified, so your marks are not saved.");
    }

    if (flags & OLYR_NEW_RECORD) {
        Q_strcat(msg, sizeof(msg), "\n^2NEW SERVER RECORD!");
        PrintMsg(NULL, "^2New server record%s!^7 %s^7: %s in %s\n",
                 pool == OLY_POOL_UNVERIFIED ? " (unverified)" : "", cl->pers.netname,
                 OLY_FormatScore(name, score), oly.event->title);
    } else if (flags & OLYR_NEW_PB) {
        Q_strcat(msg, sizeof(msg), "\n^2Personal best!");
    } else {
        Q_strcat(msg, sizeof(msg), "\nRound best!");
    }
    OLY_CenterPrint(clientNum, msg);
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

// Long jump: arm by standing still, run up within oly_runUp units, one jump,
// land at the take-off height. Distance is take-off to landing.
static void OLY_LongJump(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    gclient_t *cl = ent->client;

    switch (oc->state) {
    case ATT_IDLE:
        if (oc->stillSince && level.time - oc->stillSince >= OLY_STILL_TIME) {
            oc->state = ATT_ARMED;
            VectorCopy(cl->ps.origin, oc->armOrigin);
            oc->runDist = 0;
            OLY_CenterPrint(ent - g_entities, va("Ready: run up (max %d u) and jump", oly.runUp));
        }
        break;
    case ATT_ARMED:
        // the run-up counts every unit moved, so circling in place builds no extra speed
        oc->runDist += OLY_Dist2D(cl->ps.origin, oc->prevOrigin);
        if (oc->runDist > oly.runUp) {
            OLY_Foul(ent, oc, "run-up too long, stop and try again");
        } else if (!onGround) {
            if (oc->wasOnGround && cl->ps.velocity[2] > 0) {
                oc->state = ATT_AIRBORNE;
                oc->startTime = level.time;
                VectorCopy(oc->lastGroundOrigin, oc->takeoff);
            } else {
                OLY_Foul(ent, oc, "you left the ground without jumping");
            }
        }
        break;
    case ATT_AIRBORNE:
        if (onGround) {
            if (fabs(cl->ps.origin[2] - oc->takeoff[2]) > 1.0f) {
                OLY_Foul(ent, oc, "landed at a different height");
            } else {
                OLY_Result(ent, oc, OLY_UnitsToScore(OLY_Dist2D(cl->ps.origin, oc->takeoff)));
            }
        } else if (oc->prevVelZ <= 0 && cl->ps.velocity[2] > 0) {
            // landed and jumped again in the same frame (auto hop)
            OLY_Foul(ent, oc, "one jump only: release jump before landing");
        } else if (level.time - oc->startTime > 5000) {
            OLY_Foul(ent, oc, "too long in the air");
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

void OLY_WeaponFired(gentity_t *ent) {
    olyClient_t *oc;

    if (!OLY_Enabled() || !ent->client || oly.phase != OLY_PHASE_ACTIVE || !oly.event ||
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

    if (!OLY_Enabled() || !targ || !targ->client || oly.phase != OLY_PHASE_ACTIVE) {
        return;
    }
    oc = &olyClients[targ - g_entities];
    if (oc->state == ATT_IDLE) {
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

    // joining a round already under way: watch until the next event starts
    if (oly.phase == OLY_PHASE_ACTIVE && ent->client->sess.sessionTeam != TEAM_SPECTATOR) {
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
        }

        if (tbit != oc->teleportBit) {
            OLY_Foul(ent, oc, "teleported");
        } else if (cl->ps.jumppad_ent) {
            OLY_Foul(ent, oc, "used a jump pad");
        } else if (ent->waterlevel > 0) {
            OLY_Foul(ent, oc, oc->state >= ATT_RUNNING ? "touched water" : NULL);
        } else if (oly.phase == OLY_PHASE_ACTIVE && oly.event) {
            oly.event->frame(ent, oc, onGround, hspeed);
        } else {
            OLY_ResetAttempt(oc);
        }
    }

    oc->teleportBit = tbit;
    oc->wasOnGround = onGround;
    VectorCopy(cl->ps.origin, oc->prevOrigin);
    oc->prevVelZ = cl->ps.velocity[2];
    if (onGround) {
        oc->lastGroundTime = level.time;
        VectorCopy(cl->ps.origin, oc->lastGroundOrigin);
    }
}

qboolean OLY_AbsorbSelfDamage(gentity_t *targ, gentity_t *attacker) {
    return OLY_Enabled() && targ && targ->client && targ == attacker;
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

static const olyEvent_t *OLY_NextEvent(void) {
    const olyEvent_t *rotation[OLY_MAX_PLAYLIST];
    int count = OLY_BuildRotation(rotation, OLY_MAX_PLAYLIST);

    if (!count) {
        return &olyEvents[0];
    }
    return rotation[oly.playlistPos++ % count];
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
    uint64_t steamId = trap_GetSteamID(clientNum);
    int count, pb, pool;

    Com_sprintf(msg, sizeof(msg), "^3%s^7\n%s", oly.event->title, OLY_Rules(oly.event));
    count = OLYR_Board(OLY_POOL_VERIFIED, oly.key, &recs);
    if (count) {
        Q_strcat(msg, sizeof(msg), va("\nRecord: %s (%s^7)", OLY_FormatScore(oly.event->name, recs[0].score),
                                      recs[0].name));
    } else {
        Q_strcat(msg, sizeof(msg), "\nNo record yet");
    }
    pool = OLY_ClientPool(clientNum, steamId);
    if (pool >= 0 && OLYR_PersonalBest((olyPool_t)pool, steamId, oly.key, &pb)) {
        Q_strcat(msg, sizeof(msg), va("\nYour best: %s", OLY_FormatScore(oly.event->name, pb)));
    }
    OLY_CenterPrint(clientNum, msg);
}

static void OLY_StartIntro(void) {
    int i;

    oly.event = OLY_NextEvent();
    oly.runUp = oly_runUp.integer;
    oly.strafeTime = oly_strafeTime.integer;
    OLY_ComputeRulesHash(oly.rulesHash, sizeof(oly.rulesHash));
    OLY_BuildKey(oly.event, oly.key, sizeof(oly.key));
    oly.numEntries = 0;
    oly.phase = OLY_PHASE_INTRO;
    oly.phaseEnd = level.time + oly_introTime.integer * 1000;
    oly.lastCountdown = 0;

    G_LogPrintf("Olympics: intro %s (%s)\n", oly.event->name, oly.key);
    PrintMsg(NULL, "^3Olympics:^7 next event is %s. %s\n", oly.event->title, OLY_Rules(oly.event));

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        if (!ent->inuse || !ent->client || ent->client->pers.connected != CON_CONNECTED) {
            continue;
        }
        ent->client->ps.persistant[PERS_SCORE] = OLY_NO_SCORE;
        olyClients[i].warnedUnverified = qfalse;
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
}

static void OLY_StartActive(void) {
    int i;

    oly.phase = OLY_PHASE_ACTIVE;
    oly.phaseEnd = level.time + oly_roundTime.integer * 1000;
    for (i = 0; i < level.maxclients; i++) {
        OLY_ResetAttempt(&olyClients[i]);
    }
    trap_SendServerCommand(-1, va("cp \"^2GO!^7 %s\n%d seconds, best attempt counts\"", oly.event->title,
                                  oly_roundTime.integer));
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
    char podium[512];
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
            int pool = OLY_ClientPool(e->clientNum, e->steamId);

            OLY_ComputeRulesHash(hash, sizeof(hash));
            if (pool >= 0 && !strcmp(hash, oly.rulesHash)) {
                e->storable = qtrue;
                e->pool = (olyPool_t)pool;
                OLYR_Submit(e->pool, e->steamId, e->name, oly.key, e->score);
            }
        }
        ranked[n++] = *e;
    }
    qsort(ranked, n, sizeof(ranked[0]), OLY_SortEntries);
    medals = complete && (n >= oly_minMedalPlayers.integer);

    G_LogPrintf("Olympics: results %s, %d players\n", oly.key, n);
    if (!n) {
        PrintMsg(NULL, "^3Olympics:^7 %s ended with no valid marks.\n", oly.event->title);
        trap_SendServerCommand(-1, va("cp \"%s\nNo valid marks\"", oly.event->title));
        return;
    }

    PrintMsg(NULL, "^3Olympics: results for %s%s^7\n", oly.event->title,
             medals ? "" : (complete ? " (no medals: too few players)" : " (round cut short: no medals)"));
    Com_sprintf(podium, sizeof(podium), "^3%s^7", oly.event->title);
    for (i = 0; i < n; i++) {
        olyEntry_t *e = &ranked[i];
        olyMedal_t medal = (medals && i < 3) ? (olyMedal_t)(OLY_MEDAL_GOLD + i) : OLY_MEDAL_NONE;
        const char *score = OLY_FormatScore(oly.event->name, e->score);

        if (i < 10) {
            PrintMsg(NULL, "  %2d. %s^7  %s  (%d attempts)%s\n", i + 1, e->name, score, e->attempts,
                     e->clientNum < 0 ? "  (left)" : "");
        }
        if (i < 3) {
            Q_strcat(podium, sizeof(podium), va("\n%s %s^7  %s", places[i], e->name, score));
        }
        G_LogPrintf("Olympics: %d %llu %s %d\n", i + 1, (unsigned long long)e->steamId, e->name, e->score);
        if (e->storable) {
            OLYR_RoundResult(e->pool, e->steamId, e->name, oly.key, e->attempts, medal);
        }
    }
    trap_SendServerCommand(-1, va("cp \"%s\"", podium));
}

void OLY_RunFrame(void) {
    int i, left;

    for (i = 0; i < (int)ARRAY_LEN(olyCvars); i++) {
        trap_Cvar_Update(olyCvars[i].vmCvar);
    }
    if (!OLY_Enabled()) {
        return;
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
        if (level.time >= oly.phaseEnd) {
            OLY_StartActive();
        }
        break;
    case OLY_PHASE_ACTIVE:
        left = (oly.phaseEnd - level.time + 999) / 1000;
        if ((left == 30 || left == 10) && left != oly.lastCountdown && oly_roundTime.integer > left) {
            oly.lastCountdown = left;
            PrintMsg(NULL, "^3Olympics:^7 %d seconds left in %s\n", left, oly.event->title);
        }
        if (level.time >= oly.phaseEnd) {
            OLY_EndRound(qtrue);
            oly.phase = OLY_PHASE_PODIUM;
            oly.phaseEnd = level.time + oly_podiumTime.integer * 1000;
        }
        break;
    case OLY_PHASE_PODIUM:
        if (level.time >= oly.phaseEnd) {
            if (OLY_NumPlaying() > 0) {
                OLY_StartIntro();
            } else {
                oly.phase = OLY_PHASE_IDLE;
            }
        }
        break;
    }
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
    Com_Memset(&oly, 0, sizeof(oly));
    Com_Memset(olyClients, 0, sizeof(olyClients));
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
    OLYR_Init();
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
            OLY_Print(clientNum, "Unknown event. Events: longjump, strafe, rjhigh.");
            return;
        }
    }
    if (!ev) {
        ev = &olyEvents[0];
    }
    OLY_BuildKey(ev, key, sizeof(key));
    for (pool = 0; pool < OLY_NUM_POOLS; pool++) {
        count = OLYR_Board((olyPool_t)pool, key, &recs);
        if (pool == OLY_POOL_UNVERIFIED && !count) {
            continue;
        }
        OLY_Print(clientNum, va("Server top %d, %s%s (%s):", OLYR_TOP, ev->title,
                                pool == OLY_POOL_UNVERIFIED ? ", unverified" : "", key));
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
    int pool = OLY_ClientPool(clientNum, steamId);

    if (pool < 0) {
        OLY_Print(clientNum, "Your Steam id is not verified, so no marks are saved for you.");
        return;
    }
    trap_Argv(1, arg, sizeof(arg));
    OLYR_PrintPersonalBests(ent, (olyPool_t)pool, steamId, arg);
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
        if (OLY_IsPlaying(ent)) {
            ClientSpawn(ent);
        }
    } else {
        OLY_Print(ent - g_entities, "Olympics commands: oly_top [event], oly_pb [event], oly_reset");
    }
    return qtrue;
}

qboolean OLY_ConsoleCommand(const char *cmd) {
    if (!Q_stricmp(cmd, "oly_next")) {
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
        } else if (oly.phase == OLY_PHASE_IDLE) {
            OLY_StartIntro();
        } else {
            oly.phaseEnd = level.time;  // end the current phase now
        }
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_status")) {
        static const char *phases[] = {"idle", "intro", "active", "podium"};

        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        G_Printf("olympics: %s, event %s, key %s, %d s left, %d marks\n", phases[oly.phase],
                 oly.event ? oly.event->name : "-", oly.key[0] ? oly.key : "-",
                 oly.phase == OLY_PHASE_IDLE ? 0 : (oly.phaseEnd - level.time) / 1000, oly.numEntries);
        return qtrue;
    }
    return qfalse;
}
