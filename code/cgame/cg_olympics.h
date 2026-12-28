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
// phase change: "event\unit\decimals\higherIsBetter\phase\title" (the
// game writes it with OLY_FormatCur, g_olympics_marks.h). The title is
// optional; the first five fields are not.
typedef struct {
    char event[32];
    char unit[16];
    int decimals;  // 0..3: marks are thousandths, shown cut to this
    qboolean higherIsBetter;
    char phase[16];  // idle, intro, practice, active, podium
    char title[48];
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
        CG_OlympicsCurField(s, cur->title, sizeof(cur->title));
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

#endif
