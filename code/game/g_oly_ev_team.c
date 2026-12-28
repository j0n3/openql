// Olympics, combined and team events (O-33): the pentathlon, the relay and
// the team time trial. Design and numbers in docs/olympics/BACKLOG.md (O-33).
//
// Teams are the game's own (olyClients[i].team), not the engine's red and
// blue: formed at the start of each team round from who plays, balanced by
// personal bests in the event's course (OLY_FormTeams), shown in the chat,
// in a centre print and on the HUD (the olyteam server command). A team
// makes as many tries as fit in the round; its best counts for each member.
//
// The pentathlon is a combined event: the core plays its legs as rounds of
// their own (g_gametype_olympics.c, oly.combo); here each leg's results turn
// into points (OLY_Points, g_olympics_marks.h) and the totals into marks.

#include "g_olympics_local.h"

#define TM_TRY_TIME    180000  // a team try is called off after 3 minutes
#define TM_START_GRACE 10000   // team trial: the others must cross the start line within 10 s of the first

typedef enum {
    TM_WAIT,  // in this try, not started yet (relay: legs still to run)
    TM_RUN,   // running
    TM_DONE,  // finished (relay: this leg; team trial: in)
    TM_OUT    // team trial: out of this try (a missed gate, back behind the start, too late)
} tmStatus_t;

typedef struct {
    int members[OLY_TEAM_MAX * 2];  // client numbers, in leg order
    int size;
    qboolean running;   // a try under way
    int tryStart;       // server time of the try's start line crossing
    int leg;            // relay: the leg under way, or the next to start (0-based)
    qboolean legStarted;  // relay: its runner has crossed the start line
    int finished;       // team trial: members in
} tmTeam_t;

static struct {
    tmTeam_t teams[OLY_MAX_TEAMS];
    int numTeams;
    int legs;                      // relay: legs per try (the biggest team's size)
    int counted;                   // team trial: the time counts at this member in (the smallest team's size)
    qboolean formedWith[MAX_CLIENTS];  // who played when the teams were formed
    tmStatus_t status[MAX_CLIENTS];
    qboolean told[MAX_CLIENTS];    // a player with no team was told why
    int tickTime;
} tm;

static qboolean TM_IsRelay(void) {
    return oly.event && !strcmp(oly.event->name, "relay");
}

static qboolean TM_Plays(int clientNum) {
    gentity_t *ent = &g_entities[clientNum];

    return OLY_IsPlaying(ent) && ent->client->ps.pm_type != PM_SPECTATOR;
}

static tmTeam_t *TM_TeamOf(int clientNum) {
    int t = olyClients[clientNum].team;

    return t > 0 && t <= tm.numTeams ? &tm.teams[t - 1] : NULL;
}

static const char *TM_Name(int clientNum) {
    return g_entities[clientNum].client->pers.netname;
}

// "Ann, Bob, Cid": a team's names
static const char *TM_Names(const tmTeam_t *team) {
    static char buf[256];
    int i;

    buf[0] = '\0';
    for (i = 0; i < team->size; i++) {
        Q_strcat(buf, sizeof(buf), va("%s%s^7", i ? ", " : "", TM_Name(team->members[i])));
    }
    return buf;
}

static void TM_TeamPrint(const tmTeam_t *team, const char *msg) {
    int i;

    for (i = 0; i < team->size; i++) {
        OLY_CenterPrint(team->members[i], msg);
    }
}

// Last round's teams go, and their HUD line with them (the core, at every intro).
void OLY_TeamsClear(void) {
    int i;

    for (i = 0; i < MAX_CLIENTS; i++) {
        if (olyClients[i].team && g_entities[i].inuse && g_entities[i].client) {
            trap_SendServerCommand(i, "olyteam \"\"");
        }
        olyClients[i].team = 0;
    }
    Com_Memset(&tm, 0, sizeof(tm));
}

/*
==============================================================================
Teams
==============================================================================
*/

// Every team back to the start of a try: nobody running, everyone waiting.
static void TM_ResetTries(void) {
    int t, i;

    for (t = 0; t < tm.numTeams; t++) {
        tmTeam_t *team = &tm.teams[t];

        team->running = team->legStarted = qfalse;
        team->leg = team->finished = 0;
        for (i = 0; i < team->size; i++) {
            tm.status[team->members[i]] = TM_WAIT;
        }
    }
}

static void TM_Form(void) {
    const olyEvent_t *course = OLY_FindEvent(oly.event->stationName ? oly.event->stationName : oly.event->name);
    int clients[MAX_CLIENTS], pb[MAX_CLIENTS], teamOf[MAX_CLIENTS];
    float rnd[MAX_CLIENTS];
    char line[1024], wrapped[2048];
    int i, t, n = 0, k, biggest = 0, smallest = OLY_TEAM_MAX * 2;

    OLY_TeamsClear();
    for (i = 0; i < level.maxclients && n < 64; i++) {
        if (TM_Plays(i)) {
            clients[n] = i;
            pb[n] = OLY_EventPB(i, course);
            rnd[n] = random();
            tm.formedWith[i] = qtrue;
            n++;
        }
    }
    k = OLY_FormTeams(pb, rnd, n, course ? course->higherIsBetter : qfalse, teamOf);
    if (!k) {
        if (n) {
            OLY_ChatLines(va("^3Olympics:^7 %s is a team event and needs 2 players: nobody plays this round.",
                             oly.event->title));
        }
        G_LogPrintf("Olympics: teams %s none, %d players\n", oly.event->name, n);
        return;
    }
    tm.numTeams = k;
    for (i = 0; i < n; i++) {
        tmTeam_t *team = &tm.teams[teamOf[i] - 1];

        team->members[team->size++] = clients[i];
        olyClients[clients[i]].team = teamOf[i];
    }
    Q_strncpyz(line, "^3Teams:^7", sizeof(line));
    for (t = 0; t < k; t++) {
        tmTeam_t *team = &tm.teams[t];

        biggest = team->size > biggest ? team->size : biggest;
        smallest = team->size < smallest ? team->size : smallest;
        Q_strcat(line, sizeof(line), va("%s %d: %s", t ? " |" : "", t + 1, TM_Names(team)));
        {
            char clean[256];

            Q_strncpyz(clean, TM_Names(team), sizeof(clean));
            Q_CleanStr(clean);  // the log line without colour codes
            G_LogPrintf("Olympics: team %s %d %s\n", oly.event->name, t + 1, clean);
        }
    }
    tm.legs = biggest;
    tm.counted = smallest;
    OLY_WrapText(line, OLY_CHAT_LINE, wrapped, sizeof(wrapped));
    OLY_ChatLines(wrapped);
    for (t = 0; t < k; t++) {
        tmTeam_t *team = &tm.teams[t];
        const char *names = TM_Names(team);

        for (i = 0; i < team->size; i++) {
            int c = team->members[i];

            trap_SendServerCommand(c, va("olyteam \"Team %d: %s\"", t + 1, names));
            if (TM_IsRelay()) {
                OLY_CenterPrint(c, va("^3Team %d^7: %s\nYou run leg %d%s of %d", t + 1, names, i + 1,
                                      i + team->size < tm.legs ? va(" and %d", i + 1 + team->size) : "",
                                      tm.legs));
            } else {
                OLY_CenterPrint(c, va("^3Team %d^7: %s\nThe time counts at your %s in", t + 1, names,
                                      tm.counted == team->size ? "last one" : va("member %d", tm.counted)));
            }
        }
    }
    TM_ResetTries();
}

// The core: a phase of the round starts (after the respawns). Teams are
// formed at the intro, and again at GO if someone joined or left.
static void TM_PhaseStart(int phase) {
    int i;
    qboolean changed = qfalse;

    if (phase == OLY_PHASE_INTRO) {
        TM_Form();
        return;
    }
    for (i = 0; i < level.maxclients; i++) {
        if (TM_Plays(i) != tm.formedWith[i]) {
            changed = qtrue;
        }
    }
    if (phase == OLY_PHASE_ACTIVE && changed) {
        OLY_ChatLines(va("^3Olympics:^7 players came or went: new teams for %s.", oly.event->title));
        TM_Form();
        return;
    }
    TM_ResetTries();
}

// A player with no team (joined during the competition, or too few
// players): stands, and is told why once.
static void TM_NoTeam(gentity_t *ent, olyClient_t *oc) {
    int c = ent - g_entities;

    OLY_ResetAttempt(oc);
    if (!tm.told[c]) {
        tm.told[c] = qtrue;
        OLY_CenterPrint(c, va("%s is a team event\n%s", oly.event->title,
                              tm.numTeams ? "Teams are made: you play from the next round"
                                          : "It needs 2 players: no teams this round"));
    }
}

/*
==============================================================================
A team's tries
==============================================================================
*/

// After a try (a mark or a foul): everyone waits again, and who is out on
// the course goes back to the start box.
static void TM_EndTry(tmTeam_t *team) {
    int i;

    team->running = team->legStarted = qfalse;
    team->leg = team->finished = 0;
    for (i = 0; i < team->size; i++) {
        int c = team->members[i];
        gentity_t *ent = &g_entities[c];

        tm.status[c] = TM_WAIT;
        OLY_ResetAttempt(&olyClients[c]);
        if (TM_Plays(c) && OLY_LineDist(&oly.station.start, ent->client->ps.origin) >= 0) {
            ClientSpawn(ent);
        }
    }
}

static int TM_TeamNum(const tmTeam_t *team) {
    return (int)(team - tm.teams) + 1;
}

static void TM_TeamMark(tmTeam_t *team, int msec) {
    int i;

    OLY_ChatLines(va("Team %d (%s)  ^3%s^7%s", TM_TeamNum(team), TM_Names(team),
                     OLY_FormatScore(oly.event->name, msec), oly.phase == OLY_PHASE_PRACTICE ? "  ^7(practice)" : ""));
    for (i = 0; i < team->size; i++) {
        int c = team->members[i];

        G_LogPrintf("Olympics: mark %s %s %d %s\n", oly.event->name, olyPhaseNames[oly.phase], msec, TM_Name(c));
        OLY_RecordMark(&g_entities[c], &olyClients[c], msec, qtrue);
    }
    TM_EndTry(team);
}

static void TM_TeamFoul(tmTeam_t *team, int culprit, const char *reason) {
    int i;

    OLY_ChatLines(va("Team %d (%s)  ^1foul^7 (%s)%s", TM_TeamNum(team), TM_Names(team), reason,
                     oly.phase == OLY_PHASE_PRACTICE ? "  ^7(practice)" : ""));
    G_LogPrintf("Olympics: foul %s %s - %s: %s\n", oly.event->name, olyPhaseNames[oly.phase],
                culprit >= 0 ? TM_Name(culprit) : va("team %d", TM_TeamNum(team)), reason);
    for (i = 0; i < team->size; i++) {
        OLY_CenterPrint(team->members[i], va("^1No mark for the team:^7 %s", reason));
    }
    TM_EndTry(team);
}

// Members who left (or went to spectate) leave their team. Relay: the
// runner of the leg under way leaving voids the try.
static void TM_Prune(tmTeam_t *team) {
    int i, j;

    for (i = 0; i < team->size;) {
        int c = team->members[i];

        if (TM_Plays(c) && olyClients[c].team == TM_TeamNum(team)) {
            i++;
            continue;
        }
        if (team->running && TM_IsRelay() && team->legStarted &&
            OLY_RelayRunner(team->leg, team->size) == i) {
            team->running = qfalse;  // nobody is left to finish the leg
            OLY_ChatLines(va("Team %d: the runner left, the try is off.", TM_TeamNum(team)));
            for (j = 0; j < team->size; j++) {
                tm.status[team->members[j]] = TM_WAIT;
            }
            team->leg = 0;
            team->legStarted = qfalse;
        }
        for (j = i; j + 1 < team->size; j++) {
            team->members[j] = team->members[j + 1];
        }
        team->size--;
    }
}

// Team trial: how many can still finish this try.
static int TM_TrialAble(const tmTeam_t *team) {
    int i, able = 0;

    for (i = 0; i < team->size; i++) {
        tmStatus_t s = tm.status[team->members[i]];

        able += s == TM_RUN || (s == TM_WAIT && level.time - team->tryStart <= TM_START_GRACE);
    }
    return able;
}

static int TM_Counted(const tmTeam_t *team) {
    return tm.counted < team->size ? tm.counted : team->size;
}

// Once a frame (from the first player's frame): leavers, the try's time
// limit, and the team trial's start window.
static void TM_Tick(void) {
    int t, i;

    if (tm.tickTime == level.time) {
        return;
    }
    tm.tickTime = level.time;
    for (t = 0; t < tm.numTeams; t++) {
        tmTeam_t *team = &tm.teams[t];

        TM_Prune(team);
        if (!team->running || !team->size) {
            continue;
        }
        if (level.time - team->tryStart > TM_TRY_TIME) {
            TM_TeamFoul(team, -1, "time limit: 3 minutes");
            continue;
        }
        if (TM_IsRelay()) {
            continue;
        }
        for (i = 0; i < team->size; i++) {
            int c = team->members[i];

            if (tm.status[c] == TM_WAIT && level.time - team->tryStart > TM_START_GRACE) {
                tm.status[c] = TM_OUT;
                OLY_CenterPrint(c, "^1Too late:^7 you had 10 s after your team's start\nOut of this try");
            }
        }
        if (!OLY_TeamTrialAlive(team->finished, TM_TrialAble(team), TM_Counted(team))) {
            TM_TeamFoul(team, -1, va("fewer than %d can finish", TM_Counted(team)));
        }
    }
}

/*
==============================================================================
The course: start box, start line, gates, finish (as OLY_CourseFrame, but
the crossings go to the team instead of making a mark)
==============================================================================
*/

typedef enum {
    TMC_NONE,
    TMC_STARTED,   // crossed the start line from the box
    TMC_FINISHED,  // crossed the finish line
    TMC_OFF        // the run ended without a finish: a missed gate, or back behind the start
} tmCourse_t;

// A crossing's server time: the command clock places it within the frame.
static int TM_CrossTime(gentity_t *ent, olyClient_t *oc, float frac) {
    int cmdTime = ent->client->ps.commandTime;
    int prev = oc->prevCmdTime > 0 && oc->prevCmdTime <= cmdTime ? oc->prevCmdTime : cmdTime;

    return level.time - (int)((cmdTime - prev) * (1.0f - frac));
}

static tmCourse_t TM_Course(gentity_t *ent, olyClient_t *oc, int *when, const char **why) {
    const olyPoint_t *start = &oly.station.start;
    const float *origin = ent->client->ps.origin;
    int c = ent - g_entities;
    float frac;
    qboolean inBox;

    *why = NULL;
    if (!oly.hasStation) {
        return TMC_NONE;
    }
    inBox = OLY_InStartBox(OLY_LineDist(start, origin), OLY_LineSide(start, origin), OLY_StartBack(),
                           oly.station.width);
    switch (oc->state) {
    case ATT_ARMED:
        if (OLY_CrossLine(start, oly.station.width, oc->prevOrigin, origin, &frac) == CROSS_HIT) {
            oc->state = ATT_RUNNING;
            oc->nextGate = oc->gatesMissed = oc->penalty = 0;
            *when = TM_CrossTime(ent, oc, frac);
            return TMC_STARTED;
        }
        if (!inBox) {
            oc->state = ATT_IDLE;
            oc->hinted = qfalse;
            OLY_CenterPrint(c, "Out of the start box\nStand still in it to be ready");
        }
        return TMC_NONE;
    case ATT_RUNNING:
        if (OLY_LineDist(start, origin) < 0) {
            OLY_ResetAttempt(oc);
            *why = "back behind the start";
            return TMC_OFF;
        }
        if (OLY_CourseGates(ent, oc, oc->prevOrigin, origin) < 0) {
            *why = "missed a gate";  // the gate's own foul has reset the attempt
            return TMC_OFF;
        }
        if (OLY_CrossLine(&oly.station.mark, oly.station.width, oc->prevOrigin, origin, &frac) == CROSS_HIT) {
            if (OLY_CourseMissedAtFinish(ent, oc)) {
                *why = "missed a gate";
                return TMC_OFF;
            }
            *when = TM_CrossTime(ent, oc, frac);
            OLY_ResetAttempt(oc);
            return TMC_FINISHED;
        }
        return TMC_NONE;
    default:
        oc->state = ATT_IDLE;
        if (!oc->stillSince || level.time - oc->stillSince < OLY_STILL_TIME) {
            return TMC_NONE;
        }
        if (inBox) {
            oc->state = ATT_ARMED;
        } else if (!oc->hinted && OLY_LineDist(start, origin) < 0) {
            oc->hinted = qtrue;
            OLY_CenterPrint(c, "Stand still in the start box, just behind the line");
        }
        return TMC_NONE;
    }
}

/*
==============================================================================
Relay
==============================================================================
*/

static int TM_Runner(const tmTeam_t *team, int leg) {
    int i = OLY_RelayRunner(leg, team->size);

    return i >= 0 ? team->members[i] : -1;
}

// Whether c still has a leg to run in this try.
static qboolean TM_LegLeft(const tmTeam_t *team, int c) {
    int leg;

    for (leg = team->leg + (team->legStarted ? 1 : 0); leg < tm.legs; leg++) {
        if (TM_Runner(team, leg) == c) {
            return qtrue;
        }
    }
    return qfalse;
}

// Whether c may cross the start line now: the runner of the next leg, once
// released (leg 1 is released when the team is ready: any time).
static qboolean TM_RelayMayGo(const tmTeam_t *team, int c) {
    return !team->legStarted && TM_Runner(team, team->leg) == c;
}

static void TM_Relay(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    int c = ent - g_entities, when = 0, next;
    tmTeam_t *team;
    const char *why;

    TM_Tick();
    team = TM_TeamOf(c);
    if (!team) {
        TM_NoTeam(ent, oc);
        return;
    }
    switch (TM_Course(ent, oc, &when, &why)) {
    case TMC_STARTED:
        if (TM_RelayMayGo(team, c)) {
            if (!team->running) {
                team->running = qtrue;
                team->tryStart = when;
            }
            team->legStarted = qtrue;
            tm.status[c] = TM_RUN;
            OLY_CenterPrint(c, va("^2Go!^7 Leg %d of %d", team->leg + 1, tm.legs));
        } else if (team->running && TM_LegLeft(team, c)) {
            TM_TeamFoul(team, c, va("false start: %s^7 went before the handover", TM_Name(c)));
        } else {
            OLY_ResetAttempt(oc);
            if (TM_LegLeft(team, c)) {
                OLY_CenterPrint(c, va("Not your leg yet: %s^7 runs leg %d", TM_Name(TM_Runner(team, team->leg)),
                                      team->leg + 1));
            } else {
                OLY_CenterPrint(c, "Your legs are run: wait for your team");
            }
        }
        break;
    case TMC_FINISHED:
        if (!team->running || !team->legStarted || TM_Runner(team, team->leg) != c || tm.status[c] != TM_RUN) {
            break;
        }
        if (team->leg + 1 >= tm.legs) {
            TM_TeamMark(team, when - team->tryStart);
            break;
        }
        // the handover: the next runner is released
        tm.status[c] = TM_DONE;
        team->leg++;
        team->legStarted = qfalse;
        next = TM_Runner(team, team->leg);
        OLY_CenterPrint(next, va("^2GO!^7 Leg %d of %d: your turn", team->leg + 1, tm.legs));
        if (next != c) {
            OLY_CenterPrint(c, va("Leg done: %s^7 takes over", TM_Name(next)));
        }
        if (TM_LegLeft(team, c)) {
            tm.status[c] = TM_WAIT;
            ClientSpawn(ent);  // runs again later in this try: back to the box
        }
        break;
    case TMC_OFF:
        if (team->running && team->legStarted && TM_Runner(team, team->leg) == c) {
            TM_TeamFoul(team, c, why ? why : "the leg ended");
        }
        break;
    default:
        break;
    }
}

/*
==============================================================================
Team time trial
==============================================================================
*/

static void TM_TeamTrial(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    int c = ent - g_entities, when = 0;
    tmTeam_t *team;
    const char *why;

    TM_Tick();
    team = TM_TeamOf(c);
    if (!team) {
        TM_NoTeam(ent, oc);
        return;
    }
    switch (TM_Course(ent, oc, &when, &why)) {
    case TMC_STARTED:
        if (tm.status[c] != TM_WAIT) {
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(c, "Wait for your team's next try");
        } else if (!team->running) {
            int i;

            team->running = qtrue;
            team->tryStart = when;
            team->finished = 0;
            tm.status[c] = TM_RUN;
            for (i = 0; i < team->size; i++) {
                OLY_CenterPrint(team->members[i], team->members[i] == c ? "^2Go!^7 The team's clock is running"
                                                                        : va("^2Go!^7 %s^7 started: 10 s to follow",
                                                                             TM_Name(c)));
            }
        } else if (when - team->tryStart <= TM_START_GRACE) {
            tm.status[c] = TM_RUN;
            OLY_CenterPrint(c, "^2Go!");
        } else {
            tm.status[c] = TM_OUT;
            OLY_ResetAttempt(oc);
            OLY_CenterPrint(c, "^1Too late:^7 you had 10 s after your team's start");
        }
        break;
    case TMC_FINISHED:
        if (!team->running || tm.status[c] != TM_RUN) {
            break;
        }
        tm.status[c] = TM_DONE;
        team->finished++;
        if (team->finished >= TM_Counted(team)) {
            TM_TeamMark(team, when - team->tryStart);
        } else {
            TM_TeamPrint(team, va("%s^7 is in: %d of %d", TM_Name(c), team->finished, TM_Counted(team)));
        }
        break;
    case TMC_OFF:
        if (team->running && tm.status[c] == TM_RUN) {
            tm.status[c] = TM_OUT;
            OLY_CenterPrint(c, va("^1Out of this try:^7 %s", why ? why : "the run ended"));
            if (!OLY_TeamTrialAlive(team->finished, TM_TrialAble(team), TM_Counted(team))) {
                TM_TeamFoul(team, c, va("%s^7: %s", TM_Name(c), why ? why : "the run ended"));
            }
        }
        break;
    default:
        break;
    }
}

/*
==============================================================================
Bot pilot: the course pilot's way (g_oly_ev_course.c), going on its turn
==============================================================================
*/

static void TM_Bot(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *to;
    int c = ent - g_entities;
    tmTeam_t *team = TM_TeamOf(c);
    qboolean myTurn;

    *yaw = oly.station.start.yaw;
    if (!team) {
        return;
    }
    if (TM_IsRelay()) {
        myTurn = TM_RelayMayGo(team, c);
    } else {
        myTurn = tm.status[c] == TM_WAIT && (!team->running || level.time - team->tryStart <= TM_START_GRACE);
    }
    if (oc->state == ATT_RUNNING) {
        ucmd->forwardmove = 127;
        to = oc->nextGate < oly.station.numGates ? oly.station.gates[oc->nextGate].origin : oly.station.mark.origin;
        *yaw = RAD2DEG(atan2(to[1] - o[1], to[0] - o[0]));
    } else if (OLY_LineDist(&oly.station.start, o) < 0) {
        // in the start box: stand until armed, go on the bot's turn
        if (oc->state == ATT_ARMED && myTurn) {
            ucmd->forwardmove = 127;
        }
    } else {
        OLY_BotBackToStart(ent, oc);  // past the start and not running: finished or out
    }
}

/*
==============================================================================
Pentathlon: points per leg, the totals as marks
==============================================================================
*/

typedef struct {
    uint64_t steamId;
    int clientNum;
    char name[MAX_NETNAME];
    int points[OLY_PENTATHLON_NUM];
} tmAthlete_t;

static tmAthlete_t tmAthletes[OLY_MAX_ENTRIES];
static int tmNumAthletes;

void OLY_ComboStart(void) {
    tmNumAthletes = 0;
    Com_Memset(tmAthletes, 0, sizeof(tmAthletes));
}

static int TM_Total(const tmAthlete_t *a) {
    int i, sum = 0;

    for (i = 0; i < OLY_PENTATHLON_NUM; i++) {
        sum += a->points[i];
    }
    return sum;
}

static tmAthlete_t *TM_Athlete(uint64_t steamId, int clientNum) {
    int i;

    for (i = 0; i < tmNumAthletes; i++) {
        if (steamId ? tmAthletes[i].steamId == steamId : (!tmAthletes[i].steamId && tmAthletes[i].clientNum == clientNum)) {
            return &tmAthletes[i];
        }
    }
    if (tmNumAthletes == OLY_MAX_ENTRIES) {
        return NULL;
    }
    tmAthletes[tmNumAthletes].steamId = steamId;
    tmAthletes[tmNumAthletes].clientNum = clientNum;
    return &tmAthletes[tmNumAthletes++];
}

// The core: a leg's results (ranked best first) give each its points; the
// chat gets the standings.
void OLY_ComboLegResults(const olyEntry_t *ranked, int n) {
    const olyPointsRow_t *row = OLY_PentathlonRow(oly.event->name);
    const char *items[OLY_MAX_ENTRIES];
    char texts[OLY_MAX_ENTRIES][MAX_NETNAME + 16], line[1024];
    int order[OLY_MAX_ENTRIES], totals[OLY_MAX_ENTRIES];
    int i, leg = oly.comboLeg;

    if (leg < 0 || leg >= OLY_PENTATHLON_NUM) {
        return;
    }
    for (i = 0; i < n; i++) {
        tmAthlete_t *a = TM_Athlete(ranked[i].steamId, ranked[i].clientNum);

        if (!a) {
            continue;
        }
        if (ranked[i].clientNum >= 0) {
            a->clientNum = ranked[i].clientNum;
        }
        Q_strncpyz(a->name, ranked[i].name, sizeof(a->name));
        a->points[leg] = OLY_Points(row, ranked[i].score);
        G_LogPrintf("Olympics: points %s %s %d %d %s\n", oly.combo->name, oly.event->name, a->points[leg],
                    TM_Total(a), a->name);
    }
    for (i = 0; i < tmNumAthletes; i++) {
        totals[i] = TM_Total(&tmAthletes[i]);
    }
    OLY_SortPBs(order, totals, tmNumAthletes, qtrue);
    for (i = 0; i < tmNumAthletes; i++) {
        Com_sprintf(texts[i], sizeof(texts[i]), "%s^7 %d", tmAthletes[order[i]].name, totals[order[i]]);
        items[i] = texts[i];
    }
    if (tmNumAthletes) {
        OLY_JoinListLine(va("^3%s after %d/%d:^7", oly.combo->title, leg + 1, OLY_ComboNumLegs(oly.combo)), items,
                         tmNumAthletes, OLY_CHAT_LINE, line, sizeof(line));
        OLY_ChatLines(line);
    }
}

// O-40, the scoreboard: athlete i of the combined event so far, its ids and
// points per leg (OLY_PENTATHLON_NUM of them); returns its name, or NULL
// past the last.
const char *OLY_ComboAthlete(int i, uint64_t *steamId, int *clientNum, int *points) {
    int k;

    if (i < 0 || i >= tmNumAthletes) {
        return NULL;
    }
    *steamId = tmAthletes[i].steamId;
    *clientNum = tmAthletes[i].clientNum;
    for (k = 0; k < OLY_PENTATHLON_NUM; k++) {
        points[k] = tmAthletes[i].points[k];
    }
    return tmAthletes[i].name;
}

// The core, after the last leg (the phase is the competition's): each
// athlete still here gets the total as a mark.
void OLY_ComboFinalMarks(void) {
    int i, c;

    for (i = 0; i < tmNumAthletes; i++) {
        tmAthlete_t *a = &tmAthletes[i];

        for (c = 0; c < level.maxclients; c++) {
            gentity_t *ent = &g_entities[c];

            if (!ent->inuse || !ent->client || ent->client->pers.connected != CON_CONNECTED) {
                continue;
            }
            if (a->steamId ? trap_GetSteamID(c) == a->steamId : c == a->clientNum) {
                break;
            }
        }
        if (c == level.maxclients) {
            G_LogPrintf("Olympics: points %s left %d %s\n", oly.event->name, TM_Total(a), a->name);
            continue;
        }
        G_LogPrintf("Olympics: mark %s active %d %s\n", oly.event->name, TM_Total(a) * 1000,
                    g_entities[c].client->pers.netname);
        OLY_RecordMark(&g_entities[c], &olyClients[c], TM_Total(a) * 1000, qtrue);
    }
}

// Never played: the core plays the legs instead.
static void TM_Combined(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    OLY_ResetAttempt(oc);
}

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsTeam[] = {
    {.name = "pentathlon", .category = "combined", .title = "Pentathlon",
     .brief = "Five events in a row; marks give points and the sum counts.",
     .rules = "Five rounds in a row: long jump, 100 m hurdles, circle jump, flick rail, rocket long jump, each "
              "with its own rules. Your best mark in each gives points from a table (1000 for a very good "
              "mark, 0 for none). The sum of the five is your mark.",
     .howto = "Play every leg: a leg with no mark gives 0 points.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "points",
     .frame = TM_Combined, .station = OLY_STATION_NONE, .decimals = 0, .legs = OLY_PENTATHLON_LEGS},
    {.name = "relay", .category = "team", .title = "Relay",
     .brief = "Teams of 2 to 4 run the 100 m in turn; team time counts.",
     .rules = "The game makes the teams. Wait in the start box. Leg 1 runs from the box to the finish; that "
              "releases the next runner, who goes from the box. Going before your release is a false start: "
              "the try is void. Team time: first start to last finish. Best try counts.",
     .howto = "Stand still in the box, so you can go the moment your teammate finishes.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = TM_Relay, .markName = "finish", .station = OLY_STATION_REQUIRED, .courseRules = qtrue,
     .decimals = 3, .stationName = "timetrial", .spawnBack = 48, .noRecords = qtrue, .bot = TM_Bot,
     .minPlayers = 2, .phaseStart = TM_PhaseStart},
    {.name = "teamtrial", .category = "team", .title = "Team time trial",
     .brief = "Race the S as a team; your last one in sets the time.",
     .rules = "The game makes the teams. Stand in the start box; the clock starts when the first one crosses "
              "the line, the rest have 10 s to follow. Run the bunny hop curve through its gates (a miss puts "
              "you out of the try). The time is your last one in. Best try counts.",
     .howto = "Go together: the clock runs from your team's first start.",
     .version = 1, .higherIsBetter = qfalse, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = TM_TeamTrial, .markName = "finish", .station = OLY_STATION_REQUIRED, .decimals = 3,
     .stationName = "bhopcurve", .spawnBack = 48, .roundTime = 180, .noRecords = qtrue, .bot = TM_Bot,
     .minPlayers = 2, .phaseStart = TM_PhaseStart},
    OLY_EVENTS_END
};
