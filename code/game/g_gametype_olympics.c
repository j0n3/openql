// Olympics: rounds of short events on top of the Race gametype.
//
// Each round is one event: an intro, a window where everyone makes as many
// attempts as they like (the best counts), and a podium. Nothing carries over
// between rounds except records and personal bests (g_olympics_records.c).
// Every mark is measured here, on the server, from the player state.
//
// Enable with g_gametype 2 (race) and oly_enable 1.

#include "g_olympics_local.h"
#include "g_olympics_ghost.h"  // O-52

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
vmCvar_t oly_adminPassword;
vmCvar_t oly_targetSeed;
vmCvar_t oly_allowVote;
vmCvar_t oly_voteEvents;
vmCvar_t oly_voteBots;

static const struct {
    vmCvar_t *vmCvar;
    const char *name;
    const char *def;
    int flags;
} olyCvars[] = {
    {&oly_enable, "oly_enable", "0", CVAR_ARCHIVE | CVAR_LATCH | CVAR_SERVERINFO},
    {&oly_playlist, "oly_playlist", "all", CVAR_ARCHIVE},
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
    // O-47: "oly_login <password>" with it makes a player an admin for the session
    // (as addadmin, without writing access.txt); empty: no login
    {&oly_adminPassword, "oly_adminPassword", "", 0},
    // O-49: the moving targets' shape (OLY_TargetsVary); 0: a new one each round
    // (practice and competition apart), else that one every round (a replay, a test)
    {&oly_targetSeed, "oly_targetSeed", "0", 0},
    // O-50: players vote the next event in chat (!vote <event>); 0: no votes
    {&oly_allowVote, "oly_allowVote", "1", CVAR_ARCHIVE},
    // O-50: the events open to votes, names separated by spaces; "all": every event the map can run
    {&oly_voteEvents, "oly_voteEvents", "all", CVAR_ARCHIVE},
    // O-50, for tests: bots vote and count as voters (0: only people do)
    {&oly_voteBots, "oly_voteBots", "0", CVAR_TEMP},
};

// The rule cvars that key records, and the physics presets: g_olympics_physics.c

const char *olyPhaseNames[] = {"idle", "intro", "practice", "active", "podium"};

olyClient_t olyClients[MAX_CLIENTS];
olyState_t oly;

static void OLY_ResetRings(void);
static void OLY_EndRound(qboolean complete);
static int OLY_NumPlaying(void);

/*
==============================================================================
Events: the family tables (g_oly_ev_*.c), joined at init
==============================================================================
*/

static const olyEvent_t *const olyFamilies[] = {olyEventsJump, olyEventsCourse, olyEventsArena,
                                                olyEventsWeapon, olyEventsAim, olyEventsTeam};
static const olyEvent_t *olyEvents[OLY_MAX_EVENTS];
static int olyNumEvents;

// Every family's events, in family order. Run before anything looks an event up.
static void OLY_JoinEvents(void) {
    int f;
    const olyEvent_t *ev;

    olyNumEvents = 0;
    for (f = 0; f < (int)ARRAY_LEN(olyFamilies); f++) {
        for (ev = olyFamilies[f]; ev->name; ev++) {
            if (olyNumEvents == OLY_MAX_EVENTS) {
                G_Printf("olympics: more than %d events, %s and the rest left out\n", OLY_MAX_EVENTS, ev->name);
                return;
            }
            olyEvents[olyNumEvents++] = ev;
        }
    }
}

/*
==============================================================================
Helpers
==============================================================================
*/

qboolean OLY_Enabled(void) {
    return oly_enable.integer && g_gametype.integer == GT_RACE;
}

// Attempts are measured in practice and in competition.
qboolean OLY_Live(void) {
    return oly.phase == OLY_PHASE_PRACTICE || oly.phase == OLY_PHASE_ACTIVE;
}

static int OLY_RoundTime(const olyEvent_t *ev) {
    return ev->roundTime > 0 ? ev->roundTime : oly_roundTime.integer;
}

const olyEvent_t *OLY_FindEvent(const char *name) {
    int i;

    for (i = 0; i < olyNumEvents; i++) {
        if (!Q_stricmp(olyEvents[i]->name, name)) {
            return olyEvents[i];
        }
    }
    return NULL;
}

// O-50: the event table, for the chat commands (and oly_review, O-53)
int OLY_NumEvents(void) {
    return olyNumEvents;
}

const olyEvent_t *OLY_EventAt(int i) {
    return i >= 0 && i < olyNumEvents ? olyEvents[i] : NULL;
}

qboolean OLY_EventHigherIsBetter(const char *eventName) {
    const olyEvent_t *ev = OLY_FindEvent(eventName);

    return ev ? ev->higherIsBetter : qtrue;
}

// Marks are stored in thousandths of the display unit (metres or m/s).
int OLY_UnitsToScore(float units) {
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

// The full rules as this round plays them, for the banner and oly_rules.
const char *OLY_Rules(const olyEvent_t *ev) {
    static char buf[256];
    const char *text = ev->rulesText ? ev->rulesText(ev) : NULL;

    if (text) {
        return text;
    }
    if (ev->format == OLY_FMT_HEATS) {
        Com_sprintf(buf, sizeof(buf), ev->rules, ev->heats);
        return buf;
    }
    return ev->rules;
}

// The rules in one chat line; OLY_Rules has them in full for the banner.
static const char *OLY_Brief(const olyEvent_t *ev) {
    const char *text = ev->briefText ? ev->briefText(ev) : NULL;

    return text ? text : ev->brief;
}

// Centre prints show at most 50 characters a line: wrap longer lines at spaces.
#define OLY_CP_LINE 46

void OLY_CenterPrint(int clientNum, const char *msg) {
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

void OLY_Print(int clientNum, const char *msg) {
    trap_SendServerCommand(clientNum, va("print \"%s\n\"", msg));
}

// Prints text to everyone's chat, one line per '\n'.
// Sent to each client rather than broadcast: a dedicated server echoes every
// broadcast to its console, and each message sent this way has its own log
// line there (O-10, O-14). The text is copied first: it may come from va(),
// whose buffers PrintMsg reuses.
void OLY_ChatLines(const char *msg) {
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

/*
O-48: the announcer. "olyann <phrase> [<phrase>...]" asks the cgame to speak
these phrases in order: each names a clip, sound/oly/announcer/<lang>/<phrase>.wav
(misc/olympics/announcer/ has the list and makes them; an event's title is
"ev_<name>"). The cgame queues them, drops repeats and plays them one at a
time; a client without the clips, or with cg_olyAnnouncer 0, stays silent.
What goes to everyone is logged ("Olympics: announce <phrases>", for smoke.sh).
*/
void OLY_Announce(int clientNum, const char *phrases) {
    if (clientNum >= 0 && (g_entities[clientNum].r.svFlags & SVF_BOT)) {
        return;
    }
    trap_SendServerCommand(clientNum, va("olyann %s", phrases));
    if (clientNum < 0) {
        G_LogPrintf("Olympics: announce %s\n", phrases);
    }
}

qboolean OLY_IsPlaying(const gentity_t *ent) {
    return ent->inuse && ent->client && ent->client->pers.connected == CON_CONNECTED &&
           ent->client->sess.sessionTeam != TEAM_SPECTATOR;
}

float OLY_Dist2D(const vec3_t a, const vec3_t b) {
    float dx = a[0] - b[0];
    float dy = a[1] - b[1];

    return sqrt(dx * dx + dy * dy);
}

// The rules as the server has them now (O-26: "<physics>-<hash>"), with
// O-44b's round rules (the slide floor) as they are set now.
static void OLY_ComputeRulesHash(char *out, int size) {
    OLYP_LiveRulesHash(out, size);
}

// The rules part of an event's key: the rules now, with the round rules its
// own round sets (O-44b), whatever round is live.
static void OLY_EventRulesHash(const olyEvent_t *ev, char *out, int size) {
    OLYP_RulesHash(out, size, ev ? ev->slickAccel : 0, ev ? OLY_SlickAccelSpeed(ev) : 0);
}

// O-56: an event's slide floor speed limit, OLY_SLICK_ROCKET_SPEED resolved
// to the rocket's speed under the physics now (g_velocity_rl, a rule cvar).
int OLY_SlickAccelSpeed(const olyEvent_t *ev) {
    return ev->slickAccelSpeed == OLY_SLICK_ROCKET_SPEED ? g_velocity_rl.integer : ev->slickAccelSpeed;
}

// The key of an event's records: event, where (any map, the map, or a station
// or race course on it), rule version and physics. st and raceCourse say how
// the event is (or would be) played.
static void OLY_BuildKey(const olyEvent_t *ev, const olyStation_t *st, qboolean raceCourse, char *out, int size) {
    char mapname[MAX_QPATH];
    char scope[MAX_QPATH + 16];
    char rules[32];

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
    OLY_EventRulesHash(ev, rules, sizeof(rules));
    Com_sprintf(out, size, "%s@%s#r%d-%s", ev->name, scope, ev->version, rules);
}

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
        if (!st->mark.set || (ev->lap ? st->numGates < 2 : OLY_StationLength(st) < OLY_MIN_STATION_LENGTH)) {
            st = NULL;  // unfinished or misplaced: oly_place warns about it (a lap needs its checkpoints)
        }
    }

    *raceCourse = !st && ev->station == OLY_STATION_COURSE && level.numRacePoints > 0;
    return st;
}

qboolean OLY_EventAvailable(const olyEvent_t *ev) {
    qboolean raceCourse;
    const olyStation_t *st;

    if (ev->legs) {
        // a combined event (O-33): every leg must be playable here
        int i, n = OLY_ComboNumLegs(ev);

        for (i = 0; i < n; i++) {
            const olyEvent_t *leg = OLY_ComboLeg(ev, i);

            if (!leg || leg->legs || !OLY_EventAvailable(leg)) {
                return qfalse;
            }
        }
        return n > 0;
    }
    st = OLY_EventStation(ev, &raceCourse);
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

// O-33, combined events: leg `leg` (0-based) of a combined event, or NULL.
const olyEvent_t *OLY_ComboLeg(const olyEvent_t *combo, int leg) {
    char list[256];
    char *p;
    int i = 0;

    if (!combo || !combo->legs || leg < 0) {
        return NULL;
    }
    Q_strncpyz(list, combo->legs, sizeof(list));
    for (p = strtok(list, " "); p; p = strtok(NULL, " "), i++) {
        if (i == leg) {
            return OLY_FindEvent(p);
        }
    }
    return NULL;
}

int OLY_ComboNumLegs(const olyEvent_t *combo) {
    const char *p;
    int n = 0;
    qboolean word = qfalse;

    if (!combo || !combo->legs) {
        return 0;
    }
    for (p = combo->legs; *p; p++) {
        if (*p != ' ' && !word) {
            n++;
        }
        word = *p != ' ';
    }
    return n;
}

// The round's title: the event's, or "Pentathlon 2/5: 100 m hurdles" in a
// leg of a combined event.
const char *OLY_RoundTitle(void) {
    static char buf[96];

    if (!oly.event) {
        return "";
    }
    if (oly.combo && oly.event != oly.combo) {
        Com_sprintf(buf, sizeof(buf), "%s %d/%d: %s", oly.combo->title, oly.comboLeg + 1,
                    OLY_ComboNumLegs(oly.combo), oly.event->title);
        return buf;
    }
    return oly.event->title;
}

/*
==============================================================================
Station geometry
==============================================================================
*/

void OLY_PointDir(const olyPoint_t *pt, vec3_t dir) {
    float a = DEG2RAD(pt->yaw);

    dir[0] = cos(a);
    dir[1] = sin(a);
    dir[2] = 0;
}

// Distance of p past the line at pt, along the direction of travel.
float OLY_LineDist(const olyPoint_t *pt, const vec3_t p) {
    vec3_t dir;

    OLY_PointDir(pt, dir);
    return (p[0] - pt->origin[0]) * dir[0] + (p[1] - pt->origin[1]) * dir[1];
}

// Sideways offset of p from the point, across the direction of travel.
float OLY_LineSide(const olyPoint_t *pt, const vec3_t p) {
    vec3_t dir;

    OLY_PointDir(pt, dir);
    return (p[1] - pt->origin[1]) * dir[0] - (p[0] - pt->origin[0]) * dir[1];
}

// Whether the move from a to b went forward over the line at pt, and where
// (frac, 0..1 along the move). CROSS_MISS: over the line's plane, but wide of it.
olyCross_t OLY_CrossLine(const olyPoint_t *pt, float width, const vec3_t a, const vec3_t b, float *frac) {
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

qboolean OLY_AtStart(const gentity_t *ent) {
    const float *o = ent->client->ps.origin;

    return OLY_Dist2D(o, oly.station.start.origin) <= OLY_START_RADIUS &&
           fabs(o[2] - oly.station.start.origin[2]) < OLY_START_RADIUS;
}

// O-24: how far behind its start the station's start area reaches. The
// stadium's stations say (gen_stadium.py: a wall stands there); stations
// placed in game get the arming radius.
float OLY_StartBack(void) {
    return oly.station.back > 0 ? oly.station.back : OLY_START_RADIUS;
}

// O-24: gone back behind the start area (round a wall, or where there is
// none): a run-up from there would be longer than the station's.
qboolean OLY_BehindStart(const gentity_t *ent) {
    return OLY_BehindStartArea(OLY_LineDist(&oly.station.start, ent->client->ps.origin), OLY_StartBack());
}

// Stood still long enough to arm. With a station, only at its start.
qboolean OLY_ReadyToArm(gentity_t *ent, olyClient_t *oc) {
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
void OLY_ClearLandMark(olyClient_t *oc) {
    gentity_t *m = oc->landMark;

    if (m && m->inuse && m->classname && !strcmp(m->classname, "oly_landmark")) {
        G_FreeEntity(m);
    }
    oc->landMark = NULL;
}

void OLY_LandMark(olyClient_t *oc, const vec3_t landing, float yaw) {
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

qboolean OLY_Better(int a, int b) {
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

void OLY_ResetAttempt(olyClient_t *oc) {
    oc->state = ATT_IDLE;
    oc->stillSince = 0;
    oc->rocketLift = qfalse;
    oc->runDist = 0;
    oc->nextGate = oc->gatesMissed = oc->penalty = 0;
    oc->shots = oc->hits = oc->targetsDone = oc->counter = 0;
    oc->measure = 0;
}

void OLY_Foul(gentity_t *ent, olyClient_t *oc, const char *reason) {
    if (reason && oc->state >= ATT_ARMED) {
        OLY_CenterPrint(ent - g_entities, va("^1No mark:^7 %s", reason));
        OLY_Announce(ent - g_entities, "foul");
    }
    OLY_ResetAttempt(oc);
}

// Where a client's marks are saved: the pool, and the id in it (*id), or -1
// when they are not saved. A client with no Steam id is keyed by its cl_guid.
int OLY_ClientStore(int clientNum, uint64_t steamId, uint64_t *id) {
    *id = steamId;
    if (oly_testMarks.integer && (g_entities[clientNum].r.svFlags & SVF_BOT)) {
        // O-53, tests only: a bot's marks go to the guid pool, keyed by its name
        const char *n = g_entities[clientNum].client->pers.netname;
        uint64_t h = 1469598103934665603ULL;

        for (; *n; n++) {
            h = (h ^ (unsigned char)*n) * 1099511628211ULL;
        }
        *id = h | 1;
        return OLY_POOL_GUID;
    }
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
const char *OLY_StoreProblem(uint64_t steamId) {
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

// O-33: a player's personal best in another event as this map plays it
// (team balance), or OLY_NO_SCORE.
int OLY_EventPB(int clientNum, const olyEvent_t *ev) {
    char key[OLY_KEY_LEN];
    qboolean raceCourse;
    const olyStation_t *st;
    uint64_t id;
    int pool = OLY_ClientStore(clientNum, trap_GetSteamID(clientNum), &id);
    int pb = OLY_NO_SCORE;

    if (pool < 0 || !ev || ev->noRecords || ev->legs) {
        return OLY_NO_SCORE;
    }
    st = OLY_EventStation(ev, &raceCourse);
    OLY_BuildKey(ev, st, raceCourse, key, sizeof(key));
    OLYR_PersonalBest((olyPool_t)pool, id, key, &pb);
    return pb;
}

// O-50: the key of an event's records as this map plays it now: this round's
// key for the event under way, else the one its next round would have.
void OLY_EventKey(const olyEvent_t *ev, char *key, int size) {
    qboolean raceCourse;
    const olyStation_t *st;

    if (ev == oly.event && oly.phase != OLY_PHASE_IDLE && oly.key[0]) {
        Q_strncpyz(key, oly.key, size);
        return;
    }
    st = OLY_EventStation(ev, &raceCourse);
    OLY_BuildKey(ev, st, raceCourse, key, size);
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

// One line for everyone's chat, what: "^37.42 m^7" or "^1foul^7 (...)". The
// console gets a log line instead (O-14), with the mark in score units and the
// foul's reason: "Olympics: mark longjump active 7420 Name", "Olympics: foul
// longjump practice - Name: landed before the line" (the score is the
// distance measured, or "-").
void OLY_AnnounceJump(gentity_t *ent, const char *what, int score, const char *foul) {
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

// O-53: whether the verified board's record is at least as good as score.
static qboolean OLY_VerifiedBeats(int score) {
    const olyRecord_t *recs;

    return OLYR_Board(OLY_POOL_VERIFIED, oly.key, &recs) > 0 && !OLY_Better(score, recs[0].score);
}

// A measured mark. In practice it is only shown; in competition it becomes
// the player's round best if it beats it, and is saved as a personal best
// and server record where it qualifies. newAttempt: count it as an attempt.
// Returns OLYR_NEW_PB and OLYR_NEW_RECORD flags for the mark.
int OLY_RecordMark(gentity_t *ent, olyClient_t *oc, int score, qboolean newAttempt) {
    gclient_t *cl = ent->client;
    int clientNum = ent - g_entities;
    uint64_t steamId = trap_GetSteamID(clientNum);
    uint64_t id;
    olyEntry_t *e;
    const char *name = oly.event->name;
    char msg[512];
    int pool, pb, flags = 0, markFlags = 0;

    if (!OLY_Live() || score == OLY_NO_SCORE) {
        return 0;
    }
    pb = OLY_ClientPB(clientNum);  // before this mark is saved: the PB it is up against
    if (oly.phase == OLY_PHASE_PRACTICE) {
        OLYG_Mark(ent, score, -1);  // O-52: a bot's run can be the event's demo
        OLY_CenterPrint(clientNum, va("%s\n%s\n(practice: marks count from GO)", oly.event->title,
                                      OLY_MarkAgainstPB(score, pb)));
        return 0;
    }

    e = OLY_FindEntry(clientNum, steamId, qtrue);
    if (!e) {
        OLYG_Mark(ent, score, -1);
        return 0;
    }
    Q_strncpyz(e->name, cl->pers.netname, sizeof(e->name));
    e->clientNum = clientNum;
    e->bot = (ent->r.svFlags & SVF_BOT) ? qtrue : qfalse;
    e->team = olyClients[clientNum].team;
    if (newAttempt) {
        e->attempts++;
    }

    Com_sprintf(msg, sizeof(msg), "%s\n%s", oly.event->title, OLY_MarkAgainstPB(score, pb));

    if (!OLY_Better(score, e->score)) {
        Q_strcat(msg, sizeof(msg), va("\nRound best: %s", OLY_FormatScore(name, e->score)));
        OLY_CenterPrint(clientNum, msg);
        OLYG_Mark(ent, score, -1);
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
            int pos;

            // O-53: flagged marks are saved and ranked like any other; the
            // flags only ask an admin to look (oly_review)
            markFlags = OLYF_MarkFlags(clientNum, (olyPool_t)pool, score,
                                       oly.hasStation && oly.station.mark.set ? OLY_StationLength(&oly.station) : 0);
            flags = OLYR_SubmitFlagged((olyPool_t)pool, id, cl->pers.netname, oly.key, score, markFlags, &pos);
            if (flags & OLYR_NEW_PB) {
                char list[256];

                OLYF_FlagList(markFlags, qfalse, list, sizeof(list));
                G_LogPrintf("OlyReview: saved %s %s %d %s^7 rank %d flags %s\n", oly.key, olyPoolWords[pool], score,
                            cl->pers.netname, pos + 1, (markFlags & OLYF_REVIEW) ? list : "-");
                if (pos >= 0 || (markFlags & OLYF_REVIEW)) {
                    OLYF_SaveRun(clientNum, (olyPool_t)pool, id, oly.key, score, markFlags);
                }
            }
        }
        if (pool == OLY_POOL_GUID) {
            flags &= ~OLYR_NEW_RECORD;  // no Steam id: personal bests only
        }
    } else if (!oc->warnedUnverified && !oly.event->noRecords && !(ent->r.svFlags & SVF_BOT)) {
        oc->warnedUnverified = qtrue;
        OLY_Print(clientNum, va("^3Olympics:^7 %s", OLY_StoreProblem(steamId)));
    }

    if ((flags & OLYR_NEW_RECORD) && pool == OLY_POOL_UNVERIFIED && OLY_VerifiedBeats(score)) {
        // O-53: the server record is the verified one: an unverified mark
        // behind it is the best of its own board, not a server record
        Q_strcat(msg, sizeof(msg), "\n^2NEW PB!^7 (best unverified)");
        G_LogPrintf("Olympics: unverified best %s %d %s\n", oly.key, score, cl->pers.netname);
        OLY_Announce(clientNum, "new_pb");
    } else if (flags & OLYR_NEW_RECORD) {
        const char *review = (markFlags & OLYF_REVIEW) ? " (pending review)" : "";

        Q_strcat(msg, sizeof(msg), va("\n^2NEW SERVER RECORD!%s", review));
        G_LogPrintf("Olympics: record %s %s %d %s%s\n", oly.key,
                    pool == OLY_POOL_UNVERIFIED ? "unverified" : "verified", score, cl->pers.netname, review);
        OLY_ChatLines(va("^2New server record%s%s!^7 %s^7: %s in %s", pool == OLY_POOL_UNVERIFIED ? " (unverified)" : "",
                         review, cl->pers.netname, OLY_FormatScore(name, score), oly.event->title));
        OLY_Announce(-1, "new_record");
    } else if (flags & OLYR_NEW_PB) {
        Q_strcat(msg, sizeof(msg), "\n^2NEW PB!");
        OLY_Announce(clientNum, "new_pb");
    } else {
        Q_strcat(msg, sizeof(msg), "\nRound best!");
    }
    OLY_CenterPrint(clientNum, msg);
    // O-52: the run of a new record (or a bot's run) is kept as the event's ghost
    OLYG_Mark(ent, score, (flags & OLYR_NEW_RECORD) ? pool : -1);
    return flags;
}

// The end of an attempt with a mark.
int OLY_Result(gentity_t *ent, olyClient_t *oc, int score) {
    OLY_ResetAttempt(oc);
    return OLY_RecordMark(ent, oc, score, qtrue);
}


int OLY_NumAlive(void) {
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
void OLY_Eliminate(gentity_t *ent, olyClient_t *oc) {
    int clientNum = ent - g_entities;

    oc->out = qtrue;
    OLY_RecordMark(ent, oc, level.time - oly.activeStart, qtrue);
    ent->client->ps.pm_type = PM_SPECTATOR;
    ClientSpawn(ent);
    OLY_CenterPrint(clientNum, "^1Out!^7\nYou play again next round");
    OLY_Announce(clientNum, "eliminated");
    G_LogPrintf("Olympics: out %s %d left %s\n", oly.event->name, OLY_NumAlive(), ent->client->pers.netname);
    OLY_ChatLines(va("^3Olympics:^7 %s^7 is out, %d left", ent->client->pers.netname, OLY_NumAlive()));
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
    if (oly.event->station != OLY_STATION_SERIES && oly.station.numSpawns > 0) {
        // the station's own spawn points (O-28): one each, round the list
        start = &oly.station.spawns[clientNum % oly.station.numSpawns];
        VectorCopy(start->origin, origin);
        origin[2] += 1;
        VectorSet(angles, 0, start->yaw, 0);
        return;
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

// The player fired: the event decides what it means.
void OLY_WeaponFired(gentity_t *ent) {
    if (!OLY_Enabled() || !ent->client || !OLY_Live() || !oly.event || !OLY_IsPlaying(ent)) {
        return;
    }
    OLY_TargetsFired(ent, &olyClients[ent - g_entities]);  // events with targets (O-28)
    if (oly.event->fired) {
        oly.event->fired(ent, &olyClients[ent - g_entities]);
    }
}

// Any push during an attempt voids it, except what the event allows (the
// attempt's own rocket in the rocket high jump). Called from G_Damage (after
// knockback) and target_push.
void OLY_ClientPushed(gentity_t *targ, gentity_t *inflictor, gentity_t *attacker) {
    olyClient_t *oc;

    if (!OLY_Enabled() || !targ || !targ->client || !OLY_Live()) {
        return;
    }
    oc = &olyClients[targ - g_entities];
    if (oc->state == ATT_IDLE || (oly.event && oly.event->courseRules)) {
        return;
    }
    if (oly.event && oly.event->pushOk && oly.event->pushOk(targ, oc, inflictor, attacker)) {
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

    OLY_ApplyLoadout(ent);  // the event's weapons, ammo, health and armour (O-28)
}

// Joining a round already under way: free attempts take anyone until the
// time is up (O-21: a bot added back mid-round must play, as players do);
// heats and eliminations have started for everyone, so watch until the next
// event starts. ClientBegin asks before the client's one spawn (R-05).
qboolean OLY_JoinsToWatch(gentity_t *ent) {
    return OLY_Enabled() && ent->client && oly.phase == OLY_PHASE_ACTIVE && oly.event &&
           oly.event->format != OLY_FMT_FREE && ent->client->sess.sessionTeam != TEAM_SPECTATOR;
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
                         "Commands: oly_pb, oly_top, oly_rules, oly_reset. Say ^3!h^7 in chat for help.");
    if (oly.event && oly.phase != OLY_PHASE_IDLE) {
        OLY_Print(clientNum, va("Now: %s. %s", oly.event->title, OLY_Rules(oly.event)));
    }

    // joining a round already under way to watch: ClientBegin has already
    // spawned the client as a spectator (OLY_JoinsToWatch); a second spawn
    // here, in the same frame, was R-05
    if (OLY_JoinsToWatch(ent)) {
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
    OLY_TargetsClear(clientNum);
    OLY_ViewClientGone(ent);  // O-39: the slot is shown again before someone else takes it
    OLY_ChatClientGone(clientNum);  // O-50
    OLYG_ClientGone(clientNum);  // O-52
    OLYF_ClientGone(clientNum);  // O-53: the run log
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
        OLY_KeepLoadout(ent, oc);  // full between attempts; during one, as the event says (O-28)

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
void OLY_BotBackToStart(gentity_t *ent, olyClient_t *oc) {
    if (oc->stillSince && level.time - oc->stillSince >= OLY_BOT_RESET_WAIT &&
        !(oly.phase == OLY_PHASE_ACTIVE && oly.event->format != OLY_FMT_FREE)) {
        ClientSpawn(ent);
    }
}

// This jump's take-off error for a bot (O-22), drawn once per jump: units
// early (the long jump, oneWay) or early or late (the hurdles), larger the
// lower the bot's skill, scaled by oly_botError.
float OLY_BotErr(gentity_t *ent, olyClient_t *oc, float maxErr, qboolean oneWay) {
    if (!oc->botDrawn) {
        oc->botDrawn = qtrue;
        oc->botErr = OLY_BotSkillError(BotGetSkill(ent - g_entities), maxErr * oly_botError.value,
                                       oneWay ? random() : crandom());
    }
    return oc->botErr;
}

// Called for every bot command (ai_main.c): while Olympics is on, a playing
// bot's command comes from here instead of the bot AI. Events with a pilot
// (.bot) are run through the same rules as players' commands (the frame
// functions judge them; nothing here makes a mark); a pilot runs when the
// event has its station, or needs none. In the other events, and between
// rounds, the bot stands still facing down the station, out of everyone's
// way (players pass through each other in Olympics). The pilot turns with
// *yaw and looks up or down with oc->botPitch (O-34; level otherwise).
// Returns qfalse when the bot AI keeps the command: spectators, or
// oly_botPilot 0.
qboolean OLY_BotCommand(int clientNum, usercmd_t *ucmd) {
    gentity_t *ent = &g_entities[clientNum];
    gclient_t *cl = ent->client;
    const olyEvent_t *ev = oly.event;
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
    oc->botPitch = 0;  // level, unless the pilot looks up or down (O-34)

    if (ev && OLY_Live() && cl->ps.pm_type == PM_NORMAL && ev->bot &&
        (oly.hasStation || ev->station == OLY_STATION_NONE || ev->station == OLY_STATION_OPTIONAL)) {
        ev->bot(ent, oc, ucmd, &yaw);
    } else if (ev && oly.hasStation && OLY_Live() && cl->ps.pm_type == PM_NORMAL) {
        // no pilot: stand where the bot is
    } else if (ev && oly.hasStation && ev->station != OLY_STATION_SERIES) {
        yaw = oly.station.start.yaw;
    }
    // after a reset ClientSpawn has set new delta angles: use the current ones
    ucmd->angles[PITCH] = (short)(ANGLE2SHORT(oc->botPitch) - cl->ps.delta_angles[PITCH]);
    ucmd->angles[YAW] = (short)(ANGLE2SHORT(yaw) - cl->ps.delta_angles[YAW]);
    ucmd->angles[ROLL] = (short)(0 - cl->ps.delta_angles[ROLL]);
    return qtrue;
}

// Rocket jumps and pushes keep their knockback but cost no health, unless
// the event's loadout has self damage on (O-28).
qboolean OLY_AbsorbSelfDamage(gentity_t *targ, gentity_t *attacker) {
    if (!OLY_Enabled() || !targ || !targ->client || !attacker) {
        return qfalse;
    }
    if (targ == attacker) {
        return !(oly.event && oly.event->loadout.selfDamage && OLY_Live());
    }
    return attacker->client != NULL;
}

/*
==============================================================================
Rounds
==============================================================================
*/

// Adds an event to the playlist once.
static void OLY_PlaylistAdd(const olyEvent_t **events, int *numEvents, const olyEvent_t *ev) {
    int i;

    for (i = 0; i < *numEvents; i++) {
        if (events[i] == ev) {
            return;
        }
    }
    if (*numEvents < OLY_MAX_PLAYLIST) {
        events[(*numEvents)++] = ev;
    }
}

// The playlist order. Each word of oly_playlist is an event, a category (its
// events, in table order) or "all" (every event); an event named twice plays
// once. With oly_rotation "category" the events are interleaved by category:
// the first event of each category, then the second of each, and so on
// (categories in order of first appearance in the playlist).
static int OLY_BuildRotation(const olyEvent_t **out, int max) {
    char list[MAX_CVAR_VALUE_STRING];
    const olyEvent_t *events[OLY_MAX_PLAYLIST];
    const char *categories[OLY_MAX_PLAYLIST];
    qboolean taken[OLY_MAX_PLAYLIST];
    char *p;
    int numEvents = 0, numCategories = 0, n = 0, i, c;

    Q_strncpyz(list, oly_playlist.string, sizeof(list));
    for (p = strtok(list, " ,"); p; p = strtok(NULL, " ,")) {
        const olyEvent_t *ev = OLY_FindEvent(p);
        qboolean all = !Q_stricmp(p, "all");
        qboolean found = qfalse;

        if (ev) {
            OLY_PlaylistAdd(events, &numEvents, ev);
            continue;
        }
        for (i = 0; i < olyNumEvents; i++) {
            if (all || !Q_stricmp(olyEvents[i]->category, p)) {
                OLY_PlaylistAdd(events, &numEvents, olyEvents[i]);
                found = qtrue;
            }
        }
        if (!found) {
            G_Printf("olympics: unknown event or category '%s' in oly_playlist\n", p);
        }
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

        if (OLY_EventAvailable(ev) && OLY_NumPlaying() >= ev->minPlayers &&
            (!ev->physics || !Q_stricmp(ev->physics, OLYP_Name()))) {
            return ev;
        }
    }
    for (i = 0; i < olyNumEvents; i++) {
        if (OLY_EventAvailable(olyEvents[i])) {
            if (count) {
                G_Printf("olympics: no event in oly_playlist can be played on this map, playing %s\n",
                         olyEvents[i]->name);
            }
            return olyEvents[i];
        }
    }
    return olyEvents[0];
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

    Com_sprintf(msg, sizeof(msg), "^3%s^7 (%s physics)\n%s", OLY_RoundTitle(), OLYP_Title(),
                OLY_Rules(oly.event));
    if (oly.event->howto) {
        Q_strcat(msg, sizeof(msg), va("\n^5How:^7 %s", oly.event->howto));
    }
    count = OLYR_Board(OLY_POOL_VERIFIED, oly.key, &recs);
    if (count) {
        Q_strcat(msg, sizeof(msg), va("\nRecord: %s (%s^7)%s", OLY_FormatScore(oly.event->name, recs[0].score),
                                      recs[0].name, (recs[0].flags & OLYF_REVIEW) ? " ^3under review" : ""));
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
    OLY_IntroChat(OLY_RoundTitle(), OLY_Brief(oly.event), how, pbs, OLY_CHAT_LINE, text, sizeof(text));
    OLY_ChatLines(text);
}

// oly_event: the event the next intro starts, instead of the playlist's
static const olyEvent_t *olyForcedEvent;
// O-50: the event a vote chose for the next round (after a combined event's
// legs, and after an admin's oly_event), or NULL
static const olyEvent_t *olyVotedEvent;
// O-33: the next intro is the next leg of the combined event under way
static qboolean olyComboContinue;

// A phase of the round starts: the event's hook (O-33: team events form teams).
/*
O-39: the round settings. What an event changes for the length of its round
(intro, practice and competition) is set here when its round starts and
undone at its podium, so everyone is seen on the podium. The round can also
go without a podium (another oly_event, oly_next to idle, nobody left, the
intermission, a map change): OLY_RunFrame calls this every frame with the
event whose round is live (NULL when none is), so whatever ends a round
undoes its settings in the same frame. Per-round tweaks for later events go
here too: apply them from ev, undo them when ev changes.
- view: the solo view (.view, OLY_VIEW_*; g_oly_generic.c). A player who
  joins mid-round gets it on the next frame (OLY_ViewFrame).
- slide floor (O-44b): .slickAccel and .slickAccelSpeed set pmove_SlickAccel
  and pmove_SlickAccelSpeed (OLYP_RoundSlick), back to the preset's 0 after.
  They are rule cvars (olyRoundRuleCvars): the event's key has its own values
  (OLY_EventRulesHash), and a mark is saved only while the server's match
  them (OLY_ComputeRulesHash).
*/
static const olyEvent_t *olyRoundSettings;  // the event whose settings are applied, or NULL

static void OLY_RoundSettings(const olyEvent_t *ev) {
    if (ev == olyRoundSettings) {
        return;
    }
    if (olyRoundSettings && olyRoundSettings->view) {
        OLY_ViewSet(0);
        G_LogPrintf("Olympics: view off %s\n", olyRoundSettings->name);
    }
    if (olyRoundSettings && olyRoundSettings->slickAccel > 0) {
        OLYP_RoundSlick(0, 0);
        G_LogPrintf("Olympics: slide floor off %s\n", olyRoundSettings->name);
    }
    olyRoundSettings = ev;
    if (ev && ev->slickAccel > 0) {
        OLYP_RoundSlick(ev->slickAccel, OLY_SlickAccelSpeed(ev));
        G_LogPrintf("Olympics: slide floor on %s (accel %g up to %d u/s)\n", ev->name, ev->slickAccel,
                    OLY_SlickAccelSpeed(ev));
    }
    if (ev && ev->view) {
        OLY_ViewSet(ev->view);
        G_LogPrintf("Olympics: view %s on %s\n", ev->view == OLY_VIEW_SOLO ? "solo" : va("%d", ev->view), ev->name);
    }
}

// The event whose round is live now (its settings apply), or NULL.
static const olyEvent_t *OLY_RoundLive(void) {
    if (level.intermissionTime || level.intermissionQueued) {
        return NULL;
    }
    switch (oly.phase) {
    case OLY_PHASE_INTRO:
    case OLY_PHASE_PRACTICE:
    case OLY_PHASE_ACTIVE:
        return oly.event;
    default:
        return NULL;
    }
}

static void OLY_PhaseStart(void) {
    if (oly.event && oly.event->phaseStart) {
        oly.event->phaseStart(oly.phase);
    }
}

// O-49: the round's targets take a new shape (OLY_TargetsVary) for practice
// (and the intro) and another for the competition, so practising does not
// show the competition's: one seed for everyone in that part of the round,
// heats and all. The station's own targets stay in oly.baseTargets, and the
// record key is the station's (the same difficulty, OLY_PathFair).
static void OLY_RoundTargets(qboolean competition) {
    static unsigned drawn;
    unsigned seed;

    if (oly_targetSeed.integer) {
        seed = (unsigned)oly_targetSeed.integer;
        seed = competition ? seed : OLY_SeedFor(seed, 0x9ac7u);
    } else {
        seed = (unsigned)trap_Milliseconds() * 2654435761u ^ (unsigned)trap_RealTime(NULL) * 0x85ebca6bu ^
               (unsigned)level.time * 0xc2b2ae35u ^ oly.targetSeed ^ ++drawn * 0x27d4eb2fu;
        seed = OLY_RandNext(&seed);
    }
    oly.targetSeed = seed ? seed : 1;
    if (!oly.hasStation || !oly.station.numTargets) {
        return;
    }
    OLY_TargetsVary(oly.baseTargets, oly.station.targets, oly.station.numTargets, oly.station.start.origin,
                    oly.station.start.yaw, oly.targetSeed);
    G_LogPrintf("Olympics: targets %s %s seed %08x\n", oly.event->name, competition ? "competition" : "practice",
                oly.targetSeed);
}

static void OLY_StartIntro(void) {
    int i;

    const olyStation_t *st;

    OLY_TeamsClear();  // O-33: last round's teams (and their HUD line) go
    if (olyComboContinue && oly.combo) {
        oly.event = OLY_ComboLeg(oly.combo, oly.comboLeg);
    } else {
        if (olyForcedEvent) {
            oly.event = olyForcedEvent;
        } else if (olyVotedEvent && OLY_EventAvailable(olyVotedEvent)) {
            oly.event = olyVotedEvent;  // O-50
            olyVotedEvent = NULL;
            G_LogPrintf("OlyVote: playing %s\n", oly.event->name);
        } else {
            olyVotedEvent = NULL;
            oly.event = OLY_NextEvent();
        }
        oly.combo = NULL;
        if (oly.event->legs) {
            // a combined event (O-33): its legs are the rounds, one after another
            oly.combo = oly.event;
            oly.comboLeg = 0;
            OLY_ComboStart();
            oly.event = OLY_ComboLeg(oly.combo, 0);
            G_LogPrintf("Olympics: intro %s (leg 1 of %d, %s)\n", oly.combo->name, OLY_ComboNumLegs(oly.combo),
                        oly.event->name);
        }
    }
    olyComboContinue = qfalse;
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
    Com_Memcpy(oly.baseTargets, oly.station.targets, sizeof(oly.baseTargets));
    OLY_RoundTargets(qfalse);
    OLY_EventRulesHash(oly.event, oly.rulesHash, sizeof(oly.rulesHash));  // O-44b: the round's rules
    OLY_BuildKey(oly.event, st, oly.useRaceCourse, oly.key, sizeof(oly.key));

    OLY_FreeMarkers();
    OLY_ResetRings();
    OLY_TargetsClear(-1);
    if (oly.hasStation && oly.event->markName) {
        if (oly.event->station == OLY_STATION_COURSE) {
            OLY_LineMarkers(&oly.station.start, oly.station.width);
        } else {
            OLY_Marker(&oly.station.start, 0);  // where to stand
        }
        OLY_LineMarkers(&oly.station.mark, oly.station.width);
    } else if (oly.hasStation && oly.event->startFlag) {
        OLY_Marker(&oly.station.start, 0);  // where to stand, a station with no second point (O-34)
    }
    oly.numEntries = 0;
    oly.phase = OLY_PHASE_INTRO;
    OLY_RoundSettings(oly.event);  // O-39: before the respawns (their spawn flash)
    oly.phaseEnd = level.time + oly_introTime.integer * 1000;
    oly.introReprint = level.time + OLY_INTRO_REPRINT;
    oly.lastCountdown = 0;

    G_LogPrintf("Olympics: intro %s (%s)\n", oly.event->name, oly.key);
    if (oly.combo && oly.comboLeg == 0) {
        // a combined event starts: its name, then its first leg's
        OLY_Announce(-1, va("next_event ev_%s ev_%s", oly.combo->name, oly.event->name));
    } else {
        OLY_Announce(-1, va("next_event ev_%s", oly.event->name));
    }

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
    OLY_PhaseStart();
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
// spawn: qfalse when the caller spawns them itself in this frame (heats: R-05,
// a second spawn in one frame made the client resend commands until kicked).
static void OLY_RespawnPlayers(qboolean spawn) {
    int i;

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];

        OLY_ResetAttempt(&olyClients[i]);
        olyClients[i].series = 0;
        olyClients[i].out = qfalse;
        if (spawn && OLY_IsPlaying(ent) && ent->client->ps.pm_type != PM_SPECTATOR) {
            ent->client->ps.pm_type = PM_NORMAL;
            ClientSpawn(ent);
        }
    }
}

static void OLY_StartPractice(void) {
    oly.phase = OLY_PHASE_PRACTICE;
    oly.phaseEnd = level.time + oly_practiceTime.integer * 1000;
    G_LogPrintf("Olympics: practice %s (%s)\n", oly.event->name, oly.key);
    OLY_Announce(-1, "practice");
    trap_SendServerCommand(-1, va("cp \"^3PRACTICE^7 %d seconds\n%s\nMarks count from GO\"", oly_practiceTime.integer,
                                  OLY_RoundTitle()));
    OLY_PhaseStart();
}

// Heats: everyone back behind the start, frozen, and a countdown to GO.
static void OLY_StartHeat(void) {
    int i;

    oly.heat++;
    oly.heatRunning = qfalse;
    oly.heatEnd = level.time + 3000;
    oly.heatCount = 0;
    // 3 s to GO: the heat in a word, then GO (no spoken 3, 2, 1)
    OLY_Announce(-1, oly.heat == 1 ? "get_ready" : oly.heat >= oly.event->heats ? "final_heat" : "next_heat");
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
    OLY_Announce(-1, "go");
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

    OLY_TargetsClear(-1);  // practice targets go; the event spawns its own
    OLY_RoundTargets(qtrue);
    OLY_RespawnPlayers(oly.event->format != OLY_FMT_HEATS);  // heats: OLY_StartHeat spawns them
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
        OLY_Announce(-1, "go last_standing");
        break;
    default:
        oly.phaseEnd = level.time + roundTime * 1000;
        trap_SendServerCommand(-1, va("cp \"^2GO!^7 %s\n%d seconds, best attempt counts\"", OLY_RoundTitle(),
                                      roundTime));
        OLY_Announce(-1, "go");
        break;
    }
    OLY_PhaseStart();
}

// The competition is over: survivors of an elimination get their mark, then results.
static void OLY_FinishActive(void) {
    int i;

    if (oly.event->format != OLY_FMT_HEATS && level.time >= oly.phaseEnd) {
        OLY_Announce(-1, "time_up");
    }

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
    OLY_TargetsClear(-1);
    OLY_EndRound(qtrue);
    OLY_ChatPBs();  // with this round's new bests
    oly.phase = OLY_PHASE_PODIUM;
    OLY_RoundSettings(NULL);  // O-39: everyone is seen on the podium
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
            OLY_Announce(-1, "platform_shrinks");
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
    int medalOf[OLY_MAX_ENTRIES], teams[OLY_MAX_ENTRIES];
    char podium[512], table[2048];
    int i, n = 0;
    qboolean medals, anyTeam = qfalse;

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
                    // O-53: the run is long gone: only who made it is flagged
                    OLYR_SubmitFlagged(e->pool, e->recordId, e->name, oly.key, e->score,
                                       e->pool == OLY_POOL_UNVERIFIED ? OLYF_UNVERIFIED :
                                       e->pool == OLY_POOL_GUID ? OLYF_GUID : 0, NULL);
                }
            }
        }
        ranked[n++] = *e;
    }
    qsort(ranked, n, sizeof(ranked[0]), OLY_SortEntries);
    for (i = 0; i < n; i++) {
        bots[i] = ranked[i].bot;
        teams[i] = ranked[i].team;
        anyTeam |= teams[i] > 0;
    }
    // bots are ranked with everyone, but neither take a medal nor count for
    // the minimum; in a team round each member of a team on the podium gets its medal
    if (anyTeam) {
        medals = OLY_AssignTeamMedals(teams, bots, n, complete, oly_minMedalPlayers.integer, medalOf);
    } else {
        medals = OLY_AssignMedals(bots, n, complete, oly_minMedalPlayers.integer, medalOf);
    }
    if (complete && oly.combo && oly.event != oly.combo) {
        OLY_ComboLegResults(ranked, n);  // O-33: the leg's points
    }

    // the chat gets the table per client (OLY_ChatLines): a dedicated console
    // shows the round's results once, as the log lines below
    G_LogPrintf("Olympics: results %s, %d players\n", oly.key, n);
    if (!n) {
        OLY_ChatLines(va("^3Olympics:^7 %s ended with no valid marks.", oly.event->title));
        if (complete) {
            OLY_Announce(-1, "no_marks");
        }
        trap_SendServerCommand(-1, va("cp \"%s\nNo valid marks\"", oly.event->title));
        return;
    }

    Com_sprintf(table, sizeof(table), "^3Olympics: results for %s%s^7\n", OLY_RoundTitle(),
                medals ? "" : (complete ? (anyTeam ? " (no medals: too few players or teams)" : " (no medals: too few players)") : " (round cut short: no medals)"));
    Com_sprintf(podium, sizeof(podium), "^3%s^7", OLY_RoundTitle());
    if (complete) {
        OLY_Announce(-1, oly.combo && oly.event == oly.combo ? "final_results" : "results");
    }
    for (i = 0; i < n; i++) {
        olyEntry_t *e = &ranked[i];
        olyMedal_t medal = (olyMedal_t)medalOf[i];
        const char *score = OLY_FormatScore(oly.event->name, e->score);

        if (i < 10) {
            Q_strcat(table, sizeof(table), va("  %2d. %s^7  %s  (%d attempts)%s%s%s\n", i + 1, e->name, score,
                                              e->attempts, e->team ? va("  team %d", e->team) : "",
                                              e->bot ? "  (bot)" : "", e->clientNum < 0 ? "  (left)" : ""));
        }
        if (complete && e->clientNum >= 0 && !e->bot) {
            // O-48: each winner hears their medal (or, with no medals given, the winner that they won)
            if (medal != OLY_MEDAL_NONE) {
                OLY_Announce(e->clientNum, medal == OLY_MEDAL_GOLD ? "gold_medal"
                                           : medal == OLY_MEDAL_SILVER ? "silver_medal" : "bronze_medal");
            } else if (!medals && i == 0) {
                OLY_Announce(e->clientNum, "you_win");
            }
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

// O-33: after the last leg, the combined event's own results: each player's
// total points is their mark (saved as a personal best and record, like any
// mark), then its podium.
static void OLY_ComboPodium(void) {
    oly.event = oly.combo;
    oly.hasStation = qfalse;
    oly.useRaceCourse = qfalse;
    Com_Memset(&oly.station, 0, sizeof(oly.station));
    OLY_EventRulesHash(oly.event, oly.rulesHash, sizeof(oly.rulesHash));
    OLY_BuildKey(oly.event, NULL, qfalse, oly.key, sizeof(oly.key));
    OLY_FreeMarkers();
    oly.numEntries = 0;
    oly.phase = OLY_PHASE_ACTIVE;  // the marks are taken as a competition's
    oly.activeStart = level.time;
    G_LogPrintf("Olympics: active %s (%s)\n", oly.event->name, oly.key);
    OLY_ComboFinalMarks();
    OLY_EndRound(qtrue);
    OLY_ChatPBs();
    oly.phase = OLY_PHASE_PODIUM;
    oly.phaseEnd = level.time + oly_podiumTime.integer * 1000;
    G_LogPrintf("Olympics: podium %s (%s)\n", oly.event->name, oly.key);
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
        if (OLY_NumPlaying() <= 0) {
            oly.combo = NULL;  // nobody left: a combined event under way is dropped
            oly.phase = OLY_PHASE_IDLE;
        } else if (oly.combo && oly.event != oly.combo) {
            // O-33: a leg is over; the next leg, or the combined event's podium
            if (oly.comboLeg + 1 < OLY_ComboNumLegs(oly.combo)) {
                oly.comboLeg++;
                olyComboContinue = qtrue;
                OLY_StartIntro();
            } else {
                OLY_ComboPodium();
            }
        } else {
            oly.combo = NULL;
            OLY_StartIntro();
        }
        break;
    }
}

// oly_cur (CS_OLY_CUR): the event and phase, for the cgame to show marks with
// their unit and the event's title, and (O-40) when the phase ends, for the
// HUD's countdown. A configstring of its own rather than a serverinfo key: it
// changes a few times a round, and each serverinfo change resends the whole
// serverinfo to every client (and to server browsers). Sent only when it
// changes: the end is fixed for a phase (a heat, in heats), and a pause sends
// the time left once, as it stands still. The frame publishes it, and so do
// the commands that change the phase (oly_next, oly_event).
static char olyCurSent[MAX_STRING_CHARS];

static void OLY_PublishCur(void) {
    char cur[MAX_STRING_CHARS], heat[16];
    const olyEvent_t *ev = oly.event;
    int end = 0;

    heat[0] = '\0';
    if (ev && oly.phase != OLY_PHASE_IDLE) {
        end = oly.phaseEnd;
        if (oly.phase == OLY_PHASE_ACTIVE && ev->format == OLY_FMT_HEATS && oly.heat > 0) {
            // the heat's own clock: to GO, then to the heat's end
            end = oly.heatEnd;
            Com_sprintf(heat, sizeof(heat), "%d/%d/%d", oly.heat, ev->heats, oly.heatRunning ? 1 : 0);
        }
        if (level.timePauseBegin) {
            end = -(end - level.time > 0 ? end - level.time : 1);
        }
    }
    if (ev) {
        OLY_FormatCur(cur, sizeof(cur), ev->name, ev->unit, ev->decimals, ev->higherIsBetter,
                      olyPhaseNames[oly.phase], OLY_RoundTitle(), end, heat);
    } else {
        cur[0] = '\0';
    }
    if (strcmp(cur, olyCurSent)) {
        Q_strncpyz(olyCurSent, cur, sizeof(olyCurSent));
        trap_SetConfigstring(CS_OLY_CUR, cur);
    }
}

// O-47: the events this map can run, space separated (oly_event lists them,
// CS_OLY_EVENTS gives them to the console's completion)
static void OLY_EventList(char *out, int size) {
    int i;

    out[0] = '\0';
    for (i = 0; i < olyNumEvents; i++) {
        if (OLY_EventAvailable(olyEvents[i])) {
            Q_strcat(out, size, va("%s%s", out[0] ? " " : "", olyEvents[i]->name));
        }
    }
}

// CS_OLY_EVENTS, checked once a second: oly_place and oly_remove change what
// the map can run, and the map's race course spawns after OLY_Init
static char olyEventsSent[MAX_STRING_CHARS];
static int olyEventsTime;

static void OLY_PublishEvents(void) {
    char list[MAX_STRING_CHARS];

    if (olyEventsTime && level.time < olyEventsTime) {
        return;
    }
    olyEventsTime = level.time + 1000;
    OLY_EventList(list, sizeof(list));
    if (strcmp(list, olyEventsSent)) {
        Q_strncpyz(olyEventsSent, list, sizeof(olyEventsSent));
        trap_SetConfigstring(CS_OLY_EVENTS, list);
    }
}

/*
==============================================================================
O-40: the Olympics scoreboard (olyboard, OLY_FormatBoardHeader in
g_olympics_marks.h): this round's ranking with each player's PB and the
record, a team event's teams, a combined event's points per leg
==============================================================================
*/

typedef struct {
    uint64_t steamId;
    int client;        // -1: left the server
    const char *name;
    int mark;
    int scoreTime;
    int team;
    qboolean bot;
    int points[OLY_BOARD_MAX_LEGS];
    int total;
} olyBoardCand_t;

static qboolean olyBoardCombo;  // the sort: by the combined event's total points first

static int QDECL OLY_SortBoard(const void *a, const void *b) {
    const olyBoardCand_t *ca = (const olyBoardCand_t *)a;
    const olyBoardCand_t *cb = (const olyBoardCand_t *)b;
    int c;

    if (olyBoardCombo && ca->total != cb->total) {
        return cb->total - ca->total;
    }
    c = OLY_CompareScores(ca->mark, cb->mark);
    if (c) {
        return c;
    }
    if (ca->mark != OLY_NO_SCORE && ca->scoreTime != cb->scoreTime) {
        return ca->scoreTime - cb->scoreTime;
    }
    return ca->client - cb->client;
}

// A player's PB in this round's event, cached: OLY_ClientPB reads the
// player's file, and an open scoreboard asks every second. The PB only
// changes with the player's own marks, so the cache holds while the round's
// key, the player and their round mark stay the same.
typedef struct {
    char key[OLY_KEY_LEN];
    uint64_t id;
    int pool;
    int mark;
    int pb;
} olyPBCache_t;

static olyPBCache_t olyPBCache[MAX_CLIENTS];

static int OLY_BoardPB(int clientNum, int mark) {
    olyPBCache_t *c = &olyPBCache[clientNum];
    uint64_t id = 0;
    int pool = OLY_ClientStore(clientNum, trap_GetSteamID(clientNum), &id);

    if (pool < 0) {
        return OLY_NO_SCORE;
    }
    if (c->pool != pool || c->id != id || c->mark != mark || strcmp(c->key, oly.key)) {
        Q_strncpyz(c->key, oly.key, sizeof(c->key));
        c->id = id;
        c->pool = pool;
        c->mark = mark;
        c->pb = OLY_ClientPB(clientNum);
    }
    return c->pb;
}

// The server record of this round's event: the verified one, or else the
// best unverified one (a LAN server without Steam has only those).
static int OLY_BoardRecord(const char **name, qboolean *unverified, qboolean *review) {
    const olyRecord_t *recs;
    int pool, best = OLY_NO_SCORE;

    *name = "";
    *unverified = qfalse;
    *review = qfalse;
    if (!oly.event || oly.event->noRecords || !oly.key[0]) {
        return OLY_NO_SCORE;
    }
    if (OLYR_Board(OLY_POOL_VERIFIED, oly.key, &recs) > 0) {
        *name = recs[0].name;
        *review = (recs[0].flags & OLYF_REVIEW) != 0;  // O-53
        return recs[0].score;
    }
    for (pool = 0; pool < OLY_NUM_POOLS; pool++) {
        if (pool != OLY_POOL_VERIFIED && OLYR_Board((olyPool_t)pool, oly.key, &recs) > 0 &&
            OLY_Better(recs[0].score, best)) {
            best = recs[0].score;
            *name = recs[0].name;
            *unverified = qtrue;
            *review = (recs[0].flags & OLYF_REVIEW) != 0;
        }
    }
    return best;
}

// The board as olyboard sends it, into board (OLY_BOARD_SIZE); qfalse, and
// board empty, between rounds.
static qboolean OLY_BuildBoard(char *board, int size) {
    static olyBoardCand_t cands[OLY_MAX_ENTRIES + MAX_CLIENTS];
    static int marks[OLY_MAX_ENTRIES + MAX_CLIENTS], teams[OLY_MAX_ENTRIES + MAX_CLIENTS],
        places[OLY_MAX_ENTRIES + MAX_CLIENTS], medals[OLY_MAX_ENTRIES + MAX_CLIENTS];
    static qboolean bots[OLY_MAX_ENTRIES + MAX_CLIENTS];
    int order[OLY_BOARD_MAX_ROWS * 4], medalOf[OLY_BOARD_MAX_ROWS * 4];
    const olyPointsRow_t *legRow = NULL;
    const char *recName;
    qboolean unverified, review, anyTeam = qfalse;
    int i, j, k, n = 0, legs = 0, curLeg = 0, ranked = 0, record, max = (int)ARRAY_LEN(cands);

    board[0] = '\0';
    if (!oly.event || oly.phase == OLY_PHASE_IDLE) {
        return qfalse;  // between rounds: nothing to rank
    }
    // this round's marks, kept for those who left
    for (i = 0; i < oly.numEntries && n < max; i++) {
        const olyEntry_t *e = &oly.entries[i];
        olyBoardCand_t *c = &cands[n];

        if (e->clientNum < 0 && e->score == OLY_NO_SCORE) {
            continue;
        }
        Com_Memset(c, 0, sizeof(*c));
        c->steamId = e->steamId;
        c->client = e->clientNum;
        c->name = e->name;
        c->mark = e->score;
        c->scoreTime = e->scoreTime;
        c->team = e->team;
        c->bot = e->bot;
        n++;
    }
    // everyone playing, with a mark or not
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *pl = &g_entities[i];

        if (!OLY_IsPlaying(pl)) {
            continue;
        }
        for (j = 0; j < n && cands[j].client != i; j++) {
        }
        if (j == n) {
            if (n == max) {
                continue;
            }
            Com_Memset(&cands[n], 0, sizeof(cands[n]));
            cands[n].steamId = trap_GetSteamID(i);
            cands[n].client = i;
            cands[n].name = pl->client->pers.netname;
            cands[n].mark = OLY_NO_SCORE;
            cands[n].bot = (pl->r.svFlags & SVF_BOT) ? qtrue : qfalse;
            n++;
        }
        if (olyClients[i].team) {
            cands[j].team = olyClients[i].team;
        }
    }
    // a combined event: each athlete's points so far, and the leg under way's
    // points from the round's marks as they stand
    olyBoardCombo = qfalse;
    if (oly.combo) {
        uint64_t sid;
        int cn, pts[OLY_PENTATHLON_NUM];
        const char *name;

        legs = OLY_ComboNumLegs(oly.combo);
        if (legs > OLY_BOARD_MAX_LEGS) {
            legs = OLY_BOARD_MAX_LEGS;
        }
        if (legs > OLY_PENTATHLON_NUM) {
            legs = OLY_PENTATHLON_NUM;
        }
        curLeg = oly.event == oly.combo ? legs : oly.comboLeg;
        for (k = 0; (name = OLY_ComboAthlete(k, &sid, &cn, pts)) != NULL; k++) {
            for (j = 0; j < n; j++) {
                if (sid ? cands[j].steamId == sid : (!cands[j].steamId && cands[j].client == cn)) {
                    break;
                }
            }
            if (j == n) {
                if (n == max) {
                    continue;
                }
                // not playing now: the athlete left
                Com_Memset(&cands[n], 0, sizeof(cands[n]));
                cands[n].steamId = sid;
                cands[n].client = -1;
                cands[n].name = name;
                cands[n].mark = OLY_NO_SCORE;
                n++;
            }
            for (i = 0; i < legs; i++) {
                cands[j].points[i] = pts[i];
            }
        }
        if (curLeg < legs) {
            legRow = OLY_PentathlonRow(oly.event->name);
        }
        for (j = 0; j < n; j++) {
            if (legRow) {
                cands[j].points[curLeg] = OLY_Points(legRow, cands[j].mark);
            }
            for (i = 0; i < legs; i++) {
                cands[j].total += cands[j].points[i];
            }
        }
        olyBoardCombo = qtrue;
    }
    qsort(cands, n, sizeof(cands[0]), OLY_SortBoard);
    for (i = 0; i < n; i++) {
        const olyBoardCand_t *c = &cands[i];

        marks[i] = olyBoardCombo ? (c->total > 0 || c->mark != OLY_NO_SCORE ? c->total : OLY_NO_SCORE) : c->mark;
        teams[i] = c->team;
        bots[i] = c->bot;
        medals[i] = 0;
        anyTeam |= c->team > 0;
    }
    OLY_BoardPlaces(marks, teams, n, places);
    // the podium's medals, given as the round's results gave them: to the
    // rows with a mark, in order
    if (oly.phase == OLY_PHASE_PODIUM) {
        qboolean rankedBots[OLY_BOARD_MAX_ROWS * 4];
        int rankedTeams[OLY_BOARD_MAX_ROWS * 4];

        for (i = 0; i < n && ranked < (int)ARRAY_LEN(order); i++) {
            if (cands[i].mark != OLY_NO_SCORE) {
                order[ranked] = i;
                rankedBots[ranked] = cands[i].bot;
                rankedTeams[ranked] = cands[i].team;
                ranked++;
            }
        }
        if (anyTeam) {
            OLY_AssignTeamMedals(rankedTeams, rankedBots, ranked, qtrue, oly_minMedalPlayers.integer, medalOf);
        } else {
            OLY_AssignMedals(rankedBots, ranked, qtrue, oly_minMedalPlayers.integer, medalOf);
        }
        for (i = 0; i < ranked; i++) {
            medals[order[i]] = medalOf[i];
        }
    }
    record = OLY_BoardRecord(&recName, &unverified, &review);
    OLY_FormatBoardHeader(board, size, (anyTeam ? OLY_BOARD_TEAMS : 0) | (unverified ? OLY_BOARD_UNVERIFIED : 0) |
                                           (review ? OLY_BOARD_REVIEW : 0),
                          record, recName, legs, curLeg);
    for (i = 0; i < n && i < OLY_BOARD_MAX_ROWS; i++) {
        const olyBoardCand_t *c = &cands[i];
        olyBoardRow_t row;

        Com_Memset(&row, 0, sizeof(row));
        row.place = places[i];
        row.client = c->client;
        row.mark = c->mark;
        row.pb = c->client >= 0 && !c->bot && !anyTeam ? OLY_BoardPB(c->client, c->mark) : OLY_NO_SCORE;
        row.team = c->team;
        row.medal = medals[i];
        for (k = 0; k < legs; k++) {
            row.points[k] = c->points[k];
        }
        row.name = c->name;
        if (!OLY_AppendBoardRow(board, size, &row, legs)) {
            break;
        }
    }
    return qtrue;
}

void OLY_SendBoard(gentity_t *ent) {
    char board[OLY_BOARD_SIZE];

    if (!ent || !ent->client) {
        return;
    }
    OLY_BuildBoard(board, sizeof(board));
    trap_SendServerCommand(ent - g_entities, va("olyboard \"%s\"", board));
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
            OLY_Announce(-1, left == 3 ? "three" : left == 2 ? "two" : "one");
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
                OLY_Announce(-1, left == 30 ? "thirty_seconds" : "ten_seconds");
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
    OLYF_UpdateCvars();
}

void OLY_RunFrame(void) {
    OLY_UpdateCvars();
    if (!OLY_Enabled()) {
        return;
    }
    OLY_RunPhases();
    OLY_RoundSettings(OLY_RoundLive());  // O-39: whatever ended a round undoes its settings
    OLY_ViewFrame();
    OLY_TargetsRunFrame();
    OLY_ChatFrame();  // O-50: a vote's time
    OLYG_Frame();  // O-52: ghost runs recorded and played
    OLY_PublishCur();
    OLY_PublishEvents();
    OLYF_RunFrame();  // O-53: run logs being replayed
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
    OLYP_RegisterCvars();
    OLYG_RegisterCvars();  // O-52
    OLYF_RegisterCvars();
}

// O-28: every event explains itself and has its station, and (O-51) has a
// bot pilot, but a combined one (its legs have theirs). Text problems are
// "olympics: bad event ..." lines (the smoke test fails on them); an event
// whose station the map's station file lacks is named too, when the map
// has a station file at all (check.sh fails on that for the stadium).
static void OLY_CheckEvents(void) {
    int i, bad = 0, missing = 0;

    for (i = 0; i < olyNumEvents; i++) {
        const olyEvent_t *ev = olyEvents[i];
        const char *problem = OLY_TextProblem(ev->title, ev->brief, ev->rules, ev->howto, OLY_CHAT_LINE);

        if (!problem && (ev->version < 1 || !ev->unit || !ev->frame || !ev->category)) {
            problem = "no version, unit, category or frame function";
        }
        if (!problem && OLY_FindEvent(ev->name) != ev) {
            problem = "its name is taken by another event";
        }
        if (!problem && !ev->legs && !ev->bot) {
            problem = "no bot pilot (O-51: bots play every event)";
        }
        if (!problem && ev->legs) {
            int k, legs = OLY_ComboNumLegs(ev);

            for (k = 0; k < legs && !problem; k++) {
                const olyEvent_t *leg = OLY_ComboLeg(ev, k);

                if (!leg || leg->legs) {
                    problem = "a leg is not an event, or is itself combined";
                }
            }
            if (!legs) {
                problem = "a combined event with no legs";
            }
        }
        if (problem) {
            G_Printf("olympics: bad event %s: %s\n", ev->name, problem);
            bad++;
        }
        if (OLYS_Count() > 0 && !OLY_EventAvailable(ev) && ev->station != OLY_STATION_NONE &&
            ev->station != OLY_STATION_OPTIONAL) {
            G_Printf("olympics: event %s has no station on this map\n", ev->name);
            missing++;
        }
    }
    G_Printf("olympics: %d events checked, %d with bad texts, %d without a station here\n", olyNumEvents, bad,
             missing);
}

void OLY_Init(void) {
    int i;

    Com_Memset(&oly, 0, sizeof(oly));
    Com_Memset(olyClients, 0, sizeof(olyClients));
    olyRoundSettings = NULL;  // O-39: a new map starts with nothing applied
    olyForcedEvent = NULL;
    olyVotedEvent = NULL;  // O-50
    OLY_ChatInit();
    OLY_ViewReset();
    OLYF_Init();  // O-53
    OLY_JoinEvents();
    // a map_restart keeps the configstrings: start from no event
    olyCurSent[0] = '\0';
    trap_SetConfigstring(CS_OLY_CUR, "");
    olyEventsSent[0] = '\0';
    olyEventsTime = 0;
    trap_SetConfigstring(CS_OLY_EVENTS, "");
    OLYG_Init();  // O-52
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
    OLYP_Apply(oly.rulesHash, sizeof(oly.rulesHash));  // the physics preset (O-26), before the records load
    oly.markerModel = G_ModelIndex(OLY_MARKER_MODEL);
    oly.landMarkModel = G_ModelIndex(OLY_LANDMARK_MODEL);
    OLYS_Load();
    OLYR_Init();
    OLY_CheckEvents();
    G_Printf("olympics: enabled, playlist \"%s\", physics hash %s\n", oly_playlist.string, oly.rulesHash);
}

void OLY_Shutdown(void) {
    if (OLY_Enabled() && oly.phase == OLY_PHASE_ACTIVE && !level.intermissionTime) {
        // map change mid-round: credit attempts, no medals
        OLY_EndRound(qfalse);
    }
    oly.phase = OLY_PHASE_IDLE;
    OLYG_Shutdown();  // O-52
    OLY_RoundSettings(NULL);  // O-39
    if (oly.forcedNoPlayerClip) {
        // the next map may not run Olympics; it sets this again if it does
        trap_Cvar_Set("pmove_noPlayerClip", "0");
        oly.forcedNoPlayerClip = qfalse;
    }
    OLYP_Restore();  // the physics preset's cvars get their values back (O-26)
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
            char list[1024];
            int k;

            Q_strncpyz(list, "Unknown event. Events:", sizeof(list));
            for (k = 0; k < olyNumEvents; k++) {
                Q_strcat(list, sizeof(list), va("%s %s", k ? "," : "", olyEvents[k]->name));
            }
            OLY_Print(clientNum, list);
            return;
        }
    }
    if (!ev) {
        ev = olyEvents[0];
    }
    OLY_EventKeyNow(ev, key, sizeof(key));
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
            OLY_Print(clientNum, va("  %2d. %s^7  %s  %.10s%s", i + 1, recs[i].name,
                                    OLY_FormatScore(ev->name, recs[i].score), recs[i].date,
                                    (recs[i].flags & OLYF_REVIEW) ? "  ^3(under review)" : ""));
        }
    }
}

// The key of an event's marks on this map: the round's, or as the event
// would be played here now (O-53: oly_review uses it too).
void OLY_EventKeyNow(const olyEvent_t *ev, char *key, int size) {
    if (ev == oly.event && oly.phase != OLY_PHASE_IDLE) {
        Q_strncpyz(key, oly.key, size);
    } else {
        qboolean raceCourse;
        const olyStation_t *st = OLY_EventStation(ev, &raceCourse);

        OLY_BuildKey(ev, st, raceCourse, key, size);
    }
}

// oly_rules [event]: the rules in full, to the asking player's chat.
static void OLY_Cmd_Rules(gentity_t *ent) {
    char arg[MAX_TOKEN_CHARS], text[1024];
    const olyEvent_t *ev = oly.event;
    const char *line;

    trap_Argv(1, arg, sizeof(arg));
    if (arg[0]) {
        ev = OLY_FindEvent(arg);
    }
    if (!ev) {
        OLY_Print(ent - g_entities, "No event now. oly_rules <event>; the events: oly_top lists them.");
        return;
    }
    OLY_WrapText(va("^3%s:^7 %s", ev->title, ev == oly.event ? OLY_Rules(ev) : ev->rules), OLY_CHAT_LINE, text,
                 sizeof(text));
    if (ev->howto) {
        Q_strcat(text, sizeof(text), va("\n^5How:^7 %s", ev->howto));
    }
    for (line = text; *line;) {
        const char *end = strchr(line, '\n');
        int n = end ? (int)(end - line) : (int)strlen(line);

        PrintMsg(ent, "%.*s\n", n, line);
        line += n + (end ? 1 : 0);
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

qboolean OLY_IsAdmin(const gentity_t *ent) {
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
        for (i = 0; i < olyNumEvents; i++) {
            const olyEvent_t *e = olyEvents[i];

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
    if (ev->lap && st->start.set && st->mark.set) {
        // O-44: the finish of a lap is at or behind its start; its gates make it a lap
        OLY_Print(clientNum, st->numGates < 2 ? "^3A lap needs at least 2 gates round it (the station file's "
                                                "\"gates\"); the station is not used until then."
                                              : va("A lap with %d gates. Used from the next %s round; oly_save "
                                                   "keeps it.", st->numGates, ev->name));
    } else if (ev->markName && st->start.set && st->mark.set) {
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

char *ConcatArgs(int start);  // g_cmds.c

// clientNum -1 prints to the server console
static void OLY_Reply(int clientNum, const char *msg) {
    if (clientNum < 0) {
        G_Printf("%s\n", msg);
    } else {
        OLY_Print(clientNum, msg);
    }
}

// O-47: oly_next and oly_event, from the server console (clientNum -1) or an
// admin's client. One path for both: the checks, the change and the log line.
static void OLY_AdminCommand(int clientNum, const char *cmd, const char *arg) {
    char list[MAX_STRING_CHARS];
    const olyEvent_t *ev;

    if (clientNum >= 0) {
        G_LogPrintf("OlyAdmin: %d \"%s^7\": %s%s%s\n", clientNum, level.clients[clientNum].pers.netname, cmd,
                    arg[0] ? " " : "", arg);
    }
    if (!Q_stricmp(cmd, "oly_next")) {
        if (level.intermissionTime || level.intermissionQueued) {
            OLY_Reply(clientNum, "olympics: intermission, no phase to end");
        } else if (level.timePauseBegin) {
            OLY_Reply(clientNum, "olympics: the game is paused, unpause it first");
        } else {
            OLY_NextPhase();  // at once, not on the next frame
            OLY_PublishCur();
        }
        return;
    }
    // oly_event: jump straight to an event; the current round ends without medals
    OLY_EventList(list, sizeof(list));
    if (!arg[0]) {
        OLY_Reply(clientNum, va("oly_event <name>, events on this map: %s", list));
        return;
    }
    ev = OLY_FindEvent(arg);
    if (!ev || !OLY_EventAvailable(ev)) {
        OLY_Reply(clientNum, va("usage: oly_event <name>; on this map: %s", list));
        return;
    }
    if (oly.phase == OLY_PHASE_ACTIVE) {
        OLY_EndRound(qfalse);
    }
    olyForcedEvent = ev;
    OLY_StartIntro();
    OLY_PublishCur();
}

// O-50: a vote can start its event at once while the round under way has no
// mark that counts yet (its intro or practice, not a combined event's leg),
// and the game runs (no pause, no intermission). Else it waits for the next round.
qboolean OLY_VoteNow(void) {
    return (oly.phase == OLY_PHASE_INTRO || oly.phase == OLY_PHASE_PRACTICE) && !oly.combo && !olyComboContinue &&
           !level.intermissionTime && !level.intermissionQueued && !level.timePauseBegin;
}

const olyEvent_t *OLY_VoteQueued(void) {
    return olyVotedEvent;
}

void OLY_VoteClearQueued(void) {
    olyVotedEvent = NULL;
}

// O-50: what a passed vote does, and nothing else: ev (NULL: the playlist's
// next event, "!vote next") starts now if OLY_VoteNow, else ev waits for the
// next round. No round with marks that count is ever cut short.
int OLY_VoteApply(const olyEvent_t *ev) {
    if (ev && !OLY_EventAvailable(ev)) {
        return OLY_VOTE_VOID;
    }
    if (OLY_VoteNow()) {
        olyForcedEvent = ev;  // NULL: OLY_StartIntro takes the next one
        if (!ev) {
            olyVotedEvent = NULL;
        }
        OLY_StartIntro();
        OLY_PublishCur();
        return OLY_VOTE_STARTED;
    }
    if (!ev) {
        return OLY_VOTE_VOID;
    }
    olyVotedEvent = ev;
    return OLY_VOTE_QUEUED;
}

// O-47: oly_login <password>, with oly_adminPassword set, makes the player an
// admin for the session: privileges 2, as addadmin, but not saved in access.txt
static void OLY_Cmd_Login(gentity_t *ent) {
    char pass[MAX_TOKEN_CHARS];
    int clientNum = ent - g_entities;
    olyClient_t *oc = &olyClients[clientNum];

    if (OLY_IsAdmin(ent)) {
        OLY_Print(clientNum, "You are already an Olympics admin.");
        return;
    }
    if (!oly_adminPassword.string[0]) {
        OLY_Print(clientNum, "This server has no Olympics admin password (oly_adminPassword).");
        return;
    }
    if (oc->loginWait && level.time < oc->loginWait) {
        OLY_Print(clientNum, "Wait a moment before trying again.");
        return;
    }
    trap_Argv(1, pass, sizeof(pass));
    if (strcmp(pass, oly_adminPassword.string)) {
        oc->loginWait = level.time + 2000;
        G_LogPrintf("OlyAdmin: %d \"%s^7\" refused: wrong oly_login password\n", clientNum, ent->client->pers.netname);
        OLY_Print(clientNum, "^1Wrong password.");
        return;
    }
    ent->client->sess.privileges = 2;
    trap_SendServerCommand(clientNum, va("priv %i", ent->client->sess.privileges));
    G_LogPrintf("OlyAdmin: %d \"%s^7\" logged in with oly_login\n", clientNum, ent->client->pers.netname);
    OLY_Print(clientNum, "You are an Olympics admin until you leave: oly_event, oly_next, oly_place, oly_remove, oly_save.");
}

static const char *const olyHelp =
    "Olympics commands: oly_top [event], oly_pb [event], oly_rules [event], oly_reset, oly_stations, oly_help. "
    "Admins: oly_event [name], oly_next, oly_place, oly_remove, oly_save, oly_review, oly_ghost_clear <event>; "
    "oly_login <password> to become one.";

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
    } else if (!Q_stricmp(cmd, "oly_rules")) {
        OLY_Cmd_Rules(ent);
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
    } else if (!Q_stricmp(cmd, "oly_event") || !Q_stricmp(cmd, "oly_next")) {
        // O-47: an admin's client runs them as the server console does
        char arg[64];

        trap_Argv(1, arg, sizeof(arg));
        if (OLY_IsAdmin(ent)) {
            OLY_AdminCommand(ent - g_entities, cmd, arg);
        } else {
            G_LogPrintf("OlyAdmin: %d \"%s^7\" refused: %s%s%s, not an admin\n", (int)(ent - g_entities),
                        ent->client->pers.netname, cmd, arg[0] ? " " : "", arg);
            OLY_Print(ent - g_entities, va("Only admins can run %s. An admin is the listen server's host, an "
                                           "admin in access.txt, or a player who ran oly_login <password>.", cmd));
        }
    } else if (!Q_stricmp(cmd, "oly_ghost_clear")) {
        // O-52: an admin empties an event's ghost files
        char arg[64];

        trap_Argv(1, arg, sizeof(arg));
        if (OLY_IsAdmin(ent)) {
            G_LogPrintf("OlyAdmin: %d \"%s^7\": %s %s\n", (int)(ent - g_entities), ent->client->pers.netname, cmd, arg);
            OLYG_AdminClear(ent - g_entities, arg);
        } else {
            OLY_Print(ent - g_entities, "Only admins can clear ghosts.");
        }
    } else if (!Q_stricmp(cmd, "oly_login")) {
        OLY_Cmd_Login(ent);
    } else if (!Q_stricmp(cmd, "oly_review")) {
        // O-53: flagged marks, for admins
        if (OLY_IsAdmin(ent)) {
            OLYF_ReviewCommand(ent - g_entities);
        } else {
            G_LogPrintf("OlyReview: %d \"%s^7\" refused: oly_review, not an admin\n", (int)(ent - g_entities),
                        ent->client->pers.netname);
            OLY_Print(ent - g_entities, "Only admins can review marks.");
        }
    } else {
        OLY_Print(ent - g_entities, olyHelp);
    }
    return qtrue;
}

qboolean OLY_ConsoleCommand(const char *cmd) {
    // "set oly_introTime 5; oly_event longjump" in one go: the intro must see
    // the new value, not the one from the last frame
    OLY_UpdateCvars();
    if (!Q_stricmpn(cmd, "oly_ghost_", 10)) {
        return OLYG_ConsoleCommand(cmd);  // O-52
    }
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
    if (!Q_stricmp(cmd, "oly_next") || !Q_stricmp(cmd, "oly_event")) {
        char arg[64];

        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        trap_Argv(1, arg, sizeof(arg));
        OLY_AdminCommand(-1, cmd, arg);
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_botcmd")) {
        // O-47, for the smoke test: a bot runs a client command, through the
        // path a player's command takes (oly_botcmd <clientNum> <command...>)
        char num[16];
        int clientNum;

        trap_Argv(1, num, sizeof(num));
        clientNum = atoi(num);
        if (trap_Argc() < 3 || clientNum < 0 || clientNum >= level.maxclients ||
            g_entities[clientNum].client == NULL || g_entities[clientNum].client->pers.connected != CON_CONNECTED ||
            !(g_entities[clientNum].r.svFlags & SVF_BOT)) {
            G_Printf("usage: oly_botcmd <bot's client number> <command...>\n");
            return qtrue;
        }
        trap_EA_Command(clientNum, (char *)ConcatArgs(2));
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_review")) {
        // O-53: flagged marks: list, clear, set aside, restore
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
        } else {
            OLYF_ReviewCommand(-1);
        }
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_board")) {
        // O-40: the scoreboard a client gets with "score" (olyboard)
        char board[OLY_BOARD_SIZE];

        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        OLY_BuildBoard(board, sizeof(board));
        G_Printf("olympics: board \"%s\"\n", board);
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_status")) {
        char view[64] = "";

        if (OLY_View() == OLY_VIEW_SOLO) {
            Com_sprintf(view, sizeof(view), ", view solo, %d hidden", OLY_ViewHidden());  // O-39
        } else if (OLY_View()) {
            Com_sprintf(view, sizeof(view), ", view %d, %d hidden", OLY_View(), OLY_ViewHidden());
        }
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        G_Printf("olympics: %s, event %s%s, key %s, %d s left, %d marks%s\n", olyPhaseNames[oly.phase],
                 oly.event ? oly.event->name : "-",
                 oly.combo && oly.event != oly.combo ? va(" (%s %d/%d)", oly.combo->name, oly.comboLeg + 1,
                                                          OLY_ComboNumLegs(oly.combo)) : "",
                 oly.key[0] ? oly.key : "-",
                 oly.phase == OLY_PHASE_IDLE ? 0 : (oly.phaseEnd - level.time) / 1000, oly.numEntries, view);
        // O-40: what the clients have (CS_OLY_CUR, with the phase's end) and the clock it is on
        OLY_PublishCur();
        G_Printf("olympics: oly_cur \"%s\" at %d\n", olyCurSent, level.time);
        return qtrue;
    }
    return qfalse;
}
