#ifndef CG_OLYMPICS_H
#define CG_OLYMPICS_H

// Olympics is a server mode on top of race (code/game/g_gametype_olympics.c).
// The server publishes oly_enable in the serverinfo, so the cgame needs no
// extra protocol: Olympics is on when the gametype is race and oly_enable is
// set, the same test as OLY_Enabled() in the game.
// Needs q_shared.h and bg_public.h.

static ID_INLINE qboolean CG_OlympicsFromServerinfo(const char *info) {
    return atoi(Info_ValueForKey(info, "g_gametype")) == GT_RACE &&
           atoi(Info_ValueForKey(info, "oly_enable")) != 0;
}

// The physics an Olympics server runs (O-26): oly_physics in the serverinfo,
// as players see it ("VQ3", "CPM"); empty from a server that does not say
// (before O-26) or says something this cgame does not know.
static ID_INLINE void CG_OlympicsPhysicsFromServerinfo(const char *info, char *buf, int size) {
    const char *value = Info_ValueForKey(info, "oly_physics");

    if (!Q_stricmp(value, "vq3")) {
        Q_strncpyz(buf, "VQ3", size);
    } else if (!Q_stricmp(value, "cpm")) {
        Q_strncpyz(buf, "CPM", size);
    } else {
        Q_strncpyz(buf, "", size);
    }
}

// The race box in the stock HUD menus (hud, min_hud, comp_hud) is drawn by
// items named raceBackground1..3, raceStatus and raceTimes. Olympics hides them.
static ID_INLINE qboolean CG_OlympicsHidesHudItem(const char *name) {
    return name && !Q_stricmpn(name, "race", 4) ? qtrue : qfalse;
}

// Ready-up only ends the warmup and starts a match. Olympics rounds start on
// their own, so the cgame shows no "Press F3 to ready yourself" and no ready
// arrows on the scoreboard there.
static ID_INLINE qboolean CG_ReadyUpShown(qboolean olympics) {
    return olympics ? qfalse : qtrue;
}

// In Olympics the race score is the player's best mark of the round, in
// thousandths of the event's unit (metres, m/s, seconds or platforms), and
// 0x7fffffff (-1 in scores_race) when there is none. The cgame does not know
// the event, so it prints the plain number without trailing zeros:
// 8123 -> "8.123", 8100 -> "8.1", 7000 -> "7", no mark -> "".
static ID_INLINE void CG_OlympicsFormatMark(int score, char *buf, int size) {
    int frac, digits;

    if (score < 0 || score == 0x7fffffff) {
        Com_sprintf(buf, size, "%s", "");
        return;
    }
    frac = score % 1000;
    if (!frac) {
        Com_sprintf(buf, size, "%d", score / 1000);
        return;
    }
    for (digits = 3; frac % 10 == 0; digits--) {
        frac /= 10;
    }
    Com_sprintf(buf, size, "%d.%0*d", score / 1000, digits, frac);
}

// The current event, from the CS_OLY_CUR configstring the server sets on each
// phase change: "event\unit\decimals\higherIsBetter\phase\title\end\heat"
// (the game writes it with OLY_FormatCur, g_olympics_marks.h). The title, the
// end and the heat are optional (servers before O-40 send no end); the first
// five fields are not.
typedef struct {
    char event[32];
    char unit[16];
    int decimals;  // 0..3: marks are thousandths, shown cut to this
    qboolean higherIsBetter;
    char phase[16];  // idle, intro, practice, active, podium
    char title[48];
    int end;       // O-40: the phase's end on the server clock (cg.time); 0 none; < 0 paused, minus the time left
    int heat, heats;      // O-40: heats competition: heat (1..) of heats; 0 otherwise
    qboolean heatRunning; // ... after GO (else the countdown to GO)
} cgOlympicsCur_t;

// Copies the field that starts at s into out (cut to size) and returns where
// the next one starts, or NULL after the last one.
static ID_INLINE const char *CG_OlympicsCurField(const char *s, char *out, int size) {
    int n = 0;

    while (*s && *s != '\\') {
        if (n < size - 1) {
            out[n++] = *s;
        }
        s++;
    }
    out[n] = '\0';
    return *s ? s + 1 : NULL;
}

// Reads oly_cur into cur. qfalse, and cur cleared, when it is empty or bad.
static ID_INLINE qboolean CG_OlympicsParseCur(const char *s, cgOlympicsCur_t *cur) {
    char dec[8], hib[8];

    memset(cur, 0, sizeof(*cur));
    if (!s || !*s) {
        return qfalse;
    }
    s = CG_OlympicsCurField(s, cur->event, sizeof(cur->event));
    if (s) {
        s = CG_OlympicsCurField(s, cur->unit, sizeof(cur->unit));
    }
    if (s) {
        s = CG_OlympicsCurField(s, dec, sizeof(dec));
    }
    if (s) {
        s = CG_OlympicsCurField(s, hib, sizeof(hib));
    }
    if (!s || !cur->event[0] || dec[0] < '0' || dec[0] > '3' || dec[1] || (strcmp(hib, "0") && strcmp(hib, "1"))) {
        memset(cur, 0, sizeof(*cur));
        return qfalse;
    }
    s = CG_OlympicsCurField(s, cur->phase, sizeof(cur->phase));
    if (s) {
        s = CG_OlympicsCurField(s, cur->title, sizeof(cur->title));
    }
    if (s) {
        char end[16], heat[24];

        s = CG_OlympicsCurField(s, end, sizeof(end));
        cur->end = atoi(end);
        if (s) {
            int h = 0, n = 0, r = 0;

            CG_OlympicsCurField(s, heat, sizeof(heat));
            if (sscanf(heat, "%d/%d/%d", &h, &n, &r) == 3 && h > 0 && n >= h) {
                cur->heat = h;
                cur->heats = n;
                cur->heatRunning = r ? qtrue : qfalse;
            }
        }
    }
    cur->decimals = dec[0] - '0';
    cur->higherIsBetter = hib[0] == '1' ? qtrue : qfalse;
    return qtrue;
}

// A mark with the event's unit and decimals, cut as the server shows it
// (OLY_FormatScore): 8123 in metres with 2 decimals -> "8.12 m". With no
// event (cur NULL or empty) it is CG_OlympicsFormatMark's plain number.
// No mark -> "".
static ID_INLINE void CG_OlympicsFormatCurMark(int score, const cgOlympicsCur_t *cur, char *buf, int size) {
    char num[24];

    if (!cur || !cur->event[0]) {
        CG_OlympicsFormatMark(score, buf, size);
        return;
    }
    if (score < 0 || score == 0x7fffffff) {
        Com_sprintf(buf, size, "%s", "");
        return;
    }
    switch (cur->decimals) {
    case 0:
        Com_sprintf(num, sizeof(num), "%d", score / 1000);
        break;
    case 1:
        Com_sprintf(num, sizeof(num), "%d.%01d", score / 1000, (score % 1000) / 100);
        break;
    case 2:
        Com_sprintf(num, sizeof(num), "%d.%02d", score / 1000, (score % 1000) / 10);
        break;
    default:
        Com_sprintf(num, sizeof(num), "%d.%03d", score / 1000, score % 1000);
        break;
    }
    if (cur->unit[0]) {
        Com_sprintf(buf, size, "%s %s", num, cur->unit);
    } else {
        Com_sprintf(buf, size, "%s", num);
    }
}

// The scoreboard header: "Olympics: Long jump", "Olympics: Long jump
// (practice)" while marks do not count, or "Olympics" with no event.
static ID_INLINE void CG_OlympicsHeader(const cgOlympicsCur_t *cur, char *buf, int size) {
    if (!cur || !cur->event[0]) {
        Com_sprintf(buf, size, "%s", "Olympics");
        return;
    }
    Com_sprintf(buf, size, "Olympics: %s%s", cur->title[0] ? cur->title : cur->event,
                !strcmp(cur->phase, "practice") ? " (practice)" : "");
}

// The loading screen's gametype name: "Olympics" on an Olympics server,
// else the gametype's own (name).
static ID_INLINE const char *CG_OlympicsGametypeName(qboolean olympics, const char *name) {
    return olympics ? "Olympics" : name;
}

// The join menu's "gametype - map" line (intro.menu, CG_GAME_TYPE_MAP):
// "Olympics CPM - Olympics Stadium" on an Olympics server, with the physics
// it runs (O-26) when it says.
static ID_INLINE void CG_OlympicsGametypeMap(qboolean olympics, const char *physics, const char *name,
                                             const char *map, char *buf, int size) {
    if (olympics && physics && physics[0]) {
        Com_sprintf(buf, size, "%s %s - %s", CG_OlympicsGametypeName(olympics, name), physics, map);
    } else {
        Com_sprintf(buf, size, "%s - %s", CG_OlympicsGametypeName(olympics, name), map);
    }
}

// The HUD line: the event's title (or name) and its phase, "Long jump -
// practice", then the physics when the server says (O-26): "Long jump -
// practice (CPM)". Empty between rounds (idle) and with no event. A phase
// this cgame does not know shows the title alone.
static ID_INLINE void CG_OlympicsHudLine(const cgOlympicsCur_t *cur, const char *physics, char *buf, int size) {
    static const char *const phases[][2] = {
        {"intro", "intro"}, {"practice", "practice"}, {"active", "competition"}, {"podium", "podium"},
    };
    const char *title, *phase = NULL;
    int i;

    if (!cur || !cur->event[0] || !strcmp(cur->phase, "idle")) {
        Com_sprintf(buf, size, "%s", "");
        return;
    }
    title = cur->title[0] ? cur->title : cur->event;
    for (i = 0; i < (int)(sizeof(phases) / sizeof(phases[0])); i++) {
        if (!strcmp(cur->phase, phases[i][0])) {
            phase = phases[i][1];
        }
    }
    if (phase) {
        Com_sprintf(buf, size, "%s - %s", title, phase);
    } else {
        Com_sprintf(buf, size, "%s", title);
    }
    if (physics && physics[0]) {
        Q_strcat(buf, size, va(" (%s)", physics));
    }
}

// An Olympics flag (generic1 tagged OLY_FLAG_STATIC by the game): drawn at
// its own yaw, not spun, bobbed or hidden as a race checkpoint flag.
static ID_INLINE qboolean CG_OlympicsStaticFlag(qboolean olympics, int generic1) {
    return olympics && (generic1 & OLY_FLAG_STATIC) ? qtrue : qfalse;
}

// O-34: an Olympics target (generic1 tagged OLY_FLAG_TARGET) is drawn as a
// sprite of its hit size when the map ships the target shader.
static ID_INLINE qboolean CG_OlympicsTargetSprite(qboolean olympics, int generic1, qhandle_t shader) {
    return olympics && (generic1 & OLY_FLAG_TARGET) && shader ? qtrue : qfalse;
}

// The custom shader for an Olympics flag: the map's opaque flag shaders
// (from the map pk3), red (OLY_FLAG_SHADER) for flags tagged OLY_FLAG_OPAQUE,
// white (OLY_FLAG_WHITE_SHADER) for flags tagged OLY_FLAG_WHITE.
// 0 keeps the model's own shader: other flags, or a map without the shader
// (trap_R_RegisterShader returns 0 then).
static ID_INLINE qhandle_t CG_OlympicsFlagShader(qboolean olympics, int generic1, qhandle_t red, qhandle_t white) {
    if (!olympics) {
        return 0;
    }
    if (generic1 & OLY_FLAG_OPAQUE) {
        return red;
    }
    return generic1 & OLY_FLAG_WHITE ? white : 0;
}

// O-40: the countdown in the HUD's top box, for the phase under way:
// "INTRO 0:12", "PRACTICE 0:42", "COMPETITION 1:30", "PODIUM 0:08"; in a
// heats competition the heat's own clock, "HEAT 2/3 0:14", and "HEAT 2/3 GO
// IN 0:03" before its GO; " (PAUSED)" while the game is paused. now is
// cg.time. Empty with no end (between rounds, or a server before O-40) or a
// phase this cgame does not know. Returns the seconds left (rounded up), or
// -1 when there is no countdown.
static ID_INLINE int CG_OlympicsCountdown(const cgOlympicsCur_t *cur, int now, char *buf, int size) {
    static const char *const labels[][2] = {
        {"intro", "INTRO"}, {"practice", "PRACTICE"}, {"active", "COMPETITION"}, {"podium", "PODIUM"},
    };
    const char *label = NULL;
    char what[32];
    int i, left, secs;

    buf[0] = '\0';
    if (!cur || !cur->event[0] || !cur->end) {
        return -1;
    }
    for (i = 0; i < (int)(sizeof(labels) / sizeof(labels[0])); i++) {
        if (!strcmp(cur->phase, labels[i][0])) {
            label = labels[i][1];
        }
    }
    if (!label) {
        return -1;
    }
    left = cur->end < 0 ? -cur->end : cur->end - now;
    secs = left > 0 ? (left + 999) / 1000 : 0;
    if (cur->heat && !strcmp(cur->phase, "active")) {
        Com_sprintf(what, sizeof(what), "HEAT %d/%d%s", cur->heat, cur->heats, cur->heatRunning ? "" : " GO IN");
    } else {
        Q_strncpyz(what, label, sizeof(what));
    }
    Com_sprintf(buf, size, "%s %d:%02d%s", what, secs / 60, secs % 60, cur->end < 0 ? " (PAUSED)" : "");
    return secs;
}

// O-40: the Olympics scoreboard, from the olyboard server command (the game
// writes it with OLY_FormatBoardHeader and OLY_AppendBoardRow,
// g_olympics_marks.h): the round's ranking, best first.
#define CG_OLY_BOARD_ROWS   32
#define CG_OLY_BOARD_LEGS   5
#define CG_OLY_BOARD_TEAMS      1  // a team event: rows have their team; no PBs
#define CG_OLY_BOARD_UNVERIFIED 2  // the record is from the unverified stores
#define CG_OLY_BOARD_REVIEW     4  // O-53: the record is under review
#define CG_OLY_NO_MARK 0x7fffffff

typedef struct {
    int place;   // 1..; 0: no mark yet
    int client;  // -1: left (name says who)
    int mark;    // thousandths, CG_OLY_NO_MARK for none
    int pb;
    int team;
    int medal;   // 0, 1 gold, 2 silver, 3 bronze
    int points[CG_OLY_BOARD_LEGS];
    char name[40];
} cgOlympicsRow_t;

typedef struct {
    int flags;
    int record;  // CG_OLY_NO_MARK for none
    char recordName[40];
    int legs;    // a combined event's legs, 0 for none
    int curLeg;  // the leg under way (0-based), legs at its own podium
    int numRows;
    cgOlympicsRow_t rows[CG_OLY_BOARD_ROWS];
} cgOlympicsBoard_t;

static ID_INLINE int CG_OlympicsBoardNum(const char *s) {
    return s[0] == '-' && !s[1] ? CG_OLY_NO_MARK : atoi(s);
}

// Reads a board; qfalse, and the board cleared, when it is empty, from a
// newer version or bad.
static ID_INLINE qboolean CG_OlympicsParseBoard(const char *s, cgOlympicsBoard_t *b) {
    char field[200], tok[24];
    int i;

    memset(b, 0, sizeof(*b));
    b->record = CG_OLY_NO_MARK;
    if (!s || !*s) {
        return qfalse;
    }
    s = CG_OlympicsCurField(s, field, sizeof(field));
    if (strcmp(field, "1") || !s) {
        memset(b, 0, sizeof(*b));
        return qfalse;
    }
    s = CG_OlympicsCurField(s, field, sizeof(field));
    b->flags = atoi(field);
    if (s) {
        s = CG_OlympicsCurField(s, field, sizeof(field));
        b->record = CG_OlympicsBoardNum(field);
    }
    if (s) {
        s = CG_OlympicsCurField(s, b->recordName, sizeof(b->recordName));
    }
    if (s) {
        s = CG_OlympicsCurField(s, field, sizeof(field));
        b->legs = atoi(field);
        if (b->legs < 0 || b->legs > CG_OLY_BOARD_LEGS) {
            b->legs = 0;
        }
    }
    if (!s) {
        memset(b, 0, sizeof(*b));
        b->record = CG_OLY_NO_MARK;
        return qfalse;
    }
    s = CG_OlympicsCurField(s, field, sizeof(field));
    b->curLeg = atoi(field);
    while (s && b->numRows < CG_OLY_BOARD_ROWS) {
        cgOlympicsRow_t *r = &b->rows[b->numRows];
        const char *p;
        int vals[6 + CG_OLY_BOARD_LEGS], want = 6 + b->legs, got = 0;

        s = CG_OlympicsCurField(s, field, sizeof(field));
        p = field;
        while (got < want) {
            int n = 0;

            while (*p == ' ') {
                p++;
            }
            while (*p && *p != ' ' && n < (int)sizeof(tok) - 1) {
                tok[n++] = *p++;
            }
            tok[n] = '\0';
            if (!n) {
                break;
            }
            vals[got++] = CG_OlympicsBoardNum(tok);
        }
        if (got < want) {
            continue;  // a bad row: skipped
        }
        memset(r, 0, sizeof(*r));
        r->place = vals[0];
        r->client = vals[1] < 0 || vals[1] >= MAX_CLIENTS ? -1 : vals[1];
        r->mark = vals[2];
        r->pb = vals[3];
        r->team = vals[4];
        r->medal = vals[5] >= 1 && vals[5] <= 3 ? vals[5] : 0;
        for (i = 0; i < b->legs; i++) {
            r->points[i] = vals[6 + i];
        }
        if (r->client < 0) {
            while (*p == ' ') {
                p++;
            }
            Q_strncpyz(r->name, p, sizeof(r->name));
        }
        b->numRows++;
    }
    return qtrue;
}

// A combined event's total for a row: the sum of its points.
static ID_INLINE int CG_OlympicsBoardTotal(const cgOlympicsBoard_t *b, const cgOlympicsRow_t *r) {
    int i, sum = 0;

    for (i = 0; i < b->legs; i++) {
        sum += r->points[i];
    }
    return sum;
}

// A place as the board shows it: "1st", "2nd", "3rd", "4th"..., "11th",
// "12th", "13th", "21st"; "-" with no mark (0).
static ID_INLINE void CG_OlympicsPlaceText(int place, char *buf, int size) {
    const char *suffix = "th";

    if (place <= 0) {
        Q_strncpyz(buf, "-", size);
        return;
    }
    if (place % 100 < 11 || place % 100 > 13) {
        switch (place % 10) {
        case 1: suffix = "st"; break;
        case 2: suffix = "nd"; break;
        case 3: suffix = "rd"; break;
        default: break;
        }
    }
    Com_sprintf(buf, size, "%d%s", place, suffix);
}

// The mark column's heading: "MARK (m)", "TIME (s)" for seconds, "MARK" with
// no unit; a combined event's "POINTS" (its marks are points).
static ID_INLINE void CG_OlympicsMarkHeading(const cgOlympicsCur_t *cur, char *buf, int size) {
    if (!cur || !cur->unit[0]) {
        Q_strncpyz(buf, "MARK", size);
    } else if (!Q_stricmp(cur->unit, "s")) {
        Q_strncpyz(buf, "TIME (s)", size);
    } else if (!Q_stricmp(cur->unit, "points")) {
        Q_strncpyz(buf, "POINTS", size);
    } else {
        Com_sprintf(buf, size, "MARK (%s)", cur->unit);
    }
}

// The record line under the scoreboard's title: "Record 8.12 m  Ann",
// "Record 8.12 m  Ann (unverified)", "... (under review)" when flagged
// (O-53), or "No record yet" (empty in a team
// event, which keeps none).
static ID_INLINE void CG_OlympicsRecordLine(const cgOlympicsBoard_t *b, const cgOlympicsCur_t *cur, char *buf,
                                            int size) {
    char mark[32];

    if (b->flags & CG_OLY_BOARD_TEAMS) {
        Q_strncpyz(buf, "", size);
        return;
    }
    if (b->record == CG_OLY_NO_MARK) {
        Q_strncpyz(buf, "No record yet", size);
        return;
    }
    CG_OlympicsFormatCurMark(b->record, cur, mark, sizeof(mark));
    Com_sprintf(buf, size, "Record %s  %s^7%s%s", mark, b->recordName,
                (b->flags & CG_OLY_BOARD_UNVERIFIED) ? " (unverified)" : "",
                (b->flags & CG_OLY_BOARD_REVIEW) ? " ^3(under review)" : "");
}

/*
O-48: the Olympics announcer. The server sends "olyann <phrase> [<phrase>...]"
(g_gametype_olympics.c OLY_Announce); each phrase is a clip,
sound/oly/announcer/<cg_olyAnnouncerLang>/<phrase>.wav (English when the
language has no such clip, else silence). The cgame queues the phrases and
plays one at a time on the announcer channel, so they never overlap; a
phrase heard a moment ago, or already waiting, is dropped, and so is one that
waited too long (old news). The countdown ("three", "two", "one", "go") is
urgent: it clears what is still waiting, so it is never late.
*/
#define CG_OLY_ANN_QUEUE   8
#define CG_OLY_ANN_TOKEN   32
#define CG_OLY_ANN_MAX_AGE 4000   // ms a phrase may wait before it is dropped
#define CG_OLY_ANN_REPEAT  2500   // ms within which the same phrase again is dropped
#define CG_OLY_ANN_GAP     120    // ms of quiet between two phrases

typedef struct {
    char token[CG_OLY_ANN_QUEUE][CG_OLY_ANN_TOKEN];
    int queued[CG_OLY_ANN_QUEUE];  // when each phrase came
    int head, count;
    int busyUntil;                 // the phrase playing ends then (plus the gap)
    char last[CG_OLY_ANN_TOKEN];   // the last phrase taken in, and when
    int lastTime;
} cgOlyAnnQueue_t;

// A phrase the server may name: [a-z0-9_], 1 to 31 characters (it becomes a file name).
static ID_INLINE qboolean CG_OlyAnnValidToken(const char *t) {
    int n;

    for (n = 0; t[n]; n++) {
        char c = t[n];

        if (n >= CG_OLY_ANN_TOKEN - 1 || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            return qfalse;
        }
    }
    return n > 0;
}

static ID_INLINE qboolean CG_OlyAnnUrgent(const char *t) {
    return !strcmp(t, "three") || !strcmp(t, "two") || !strcmp(t, "one") || !strcmp(t, "go");
}

// cg_olyAnnouncerLang as a directory name: its leading letters, lower case
// ("es", "ES", "es_ES" -> "es"); "en" when it has fewer than 2 or more than 8.
static ID_INLINE void CG_OlyAnnLang(const char *cvar, char *out, int size) {
    char buf[16];
    int n = 0;

    while (cvar && n < (int)sizeof(buf) - 1 && ((cvar[n] >= 'a' && cvar[n] <= 'z') || (cvar[n] >= 'A' && cvar[n] <= 'Z'))) {
        buf[n] = (char)(cvar[n] | 0x20);
        n++;
    }
    buf[n] = '\0';
    if (n < 2 || n > 8 || (cvar[n] >= 'a' && cvar[n] <= 'z') || (cvar[n] >= 'A' && cvar[n] <= 'Z')) {
        Q_strncpyz(out, "en", size);
    } else {
        Q_strncpyz(out, buf, size);
    }
}

// Takes a phrase in at time now; qfalse when it is dropped (invalid, a
// repeat, or the queue is full).
static ID_INLINE qboolean CG_OlyAnnPush(cgOlyAnnQueue_t *q, const char *t, int now) {
    int i, k;

    if (!CG_OlyAnnValidToken(t)) {
        return qfalse;
    }
    if (!strcmp(q->last, t) && now - q->lastTime >= 0 && now - q->lastTime < CG_OLY_ANN_REPEAT) {
        return qfalse;
    }
    if (CG_OlyAnnUrgent(t)) {
        q->count = 0;  // the countdown is never late: what still waits is old news
    }
    for (i = 0; i < q->count; i++) {
        if (!strcmp(q->token[(q->head + i) % CG_OLY_ANN_QUEUE], t)) {
            return qfalse;
        }
    }
    if (q->count >= CG_OLY_ANN_QUEUE) {
        return qfalse;
    }
    k = (q->head + q->count) % CG_OLY_ANN_QUEUE;
    Q_strncpyz(q->token[k], t, CG_OLY_ANN_TOKEN);
    q->queued[k] = now;
    q->count++;
    Q_strncpyz(q->last, t, sizeof(q->last));
    q->lastTime = now;
    return qtrue;
}

// The phrase to play now, into out; qfalse while one plays or none waits.
// The caller plays it and calls CG_OlyAnnPlaying with its length.
static ID_INLINE qboolean CG_OlyAnnPop(cgOlyAnnQueue_t *q, int now, char *out, int size) {
    if (q->busyUntil - now > 30000) {
        q->busyUntil = now;  // the clock went back (a map restart, a demo)
    }
    while (q->count > 0 && now >= q->busyUntil) {
        int k = q->head;

        q->head = (q->head + 1) % CG_OLY_ANN_QUEUE;
        q->count--;
        if (now - q->queued[k] > CG_OLY_ANN_MAX_AGE || now - q->queued[k] < -1000) {
            continue;  // waited too long
        }
        Q_strncpyz(out, q->token[k], size);
        return qtrue;
    }
    return qfalse;
}

static ID_INLINE void CG_OlyAnnPlaying(cgOlyAnnQueue_t *q, int now, int msec) {
    q->busyUntil = now + msec + CG_OLY_ANN_GAP;
}

static ID_INLINE int CG_OlyLE32(const unsigned char *p) {
    return (int)((unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24));
}

// How long a WAV plays, in ms, from its first len bytes (buf) and its size
// (fileLen); -1 when it is no WAV this can read. A data chunk past the bytes
// read is taken to run to the end of the file.
static ID_INLINE int CG_OlyWavMsec(const unsigned char *buf, int len, int fileLen) {
    int pos = 12, byteRate = 0;

    if (len < 12 || memcmp(buf, "RIFF", 4) || memcmp(buf + 8, "WAVE", 4)) {
        return -1;
    }
    while (pos + 8 <= len) {
        int size = CG_OlyLE32(buf + pos + 4);

        if (size < 0) {
            return -1;
        }
        if (!memcmp(buf + pos, "fmt ", 4) && pos + 8 + 16 <= len) {
            byteRate = CG_OlyLE32(buf + pos + 8 + 8);
        } else if (!memcmp(buf + pos, "data", 4)) {
            if (byteRate <= 0) {
                return -1;
            }
            if (size > fileLen - pos - 8) {
                size = fileLen - pos - 8;
            }
            return (int)((long long)size * 1000 / byteRate);
        }
        pos += 8 + size + (size & 1);
    }
    if (byteRate <= 0 || fileLen <= pos) {
        return -1;
    }
    return (int)((long long)(fileLen - pos - 8) * 1000 / byteRate);
}

#endif
